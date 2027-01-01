#include <fuhgame/physics/collision_world.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace fuhgame::physics {
namespace {
using namespace fuhgl::math;

bool finite(Vec3 value) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z); }
float axis(Vec3 v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
Vec3 axisNormal(int i, float sign) { return i == 0 ? Vec3{sign, 0, 0} : i == 1 ? Vec3{0, sign, 0} : Vec3{0, 0, sign}; }

bool boxHit(const Aabb& box, Vec3 start, Vec3 direction, float& fraction, Vec3& normal) {
    float enter = 0.f, exit = 1.f;
    normal = {};
    for (int i = 0; i < 3; ++i) {
        const float origin = axis(start, i), delta = axis(direction, i);
        const float lower = axis(box.minimum, i), upper = axis(box.maximum, i);
        if (delta == 0.f) {
            if (origin < lower || origin > upper) return false;
            continue;
        }
        float first = (lower - origin) / delta, last = (upper - origin) / delta;
        if (first > last) std::swap(first, last);
        if (first > enter) { enter = first; normal = axisNormal(i, delta > 0.f ? -1.f : 1.f); }
        exit = std::min(exit, last);
        if (enter > exit) return false;
    }
    fraction = enter;
    return true;
}
}

bool Aabb::valid() const noexcept {
    return finite(minimum) && finite(maximum) && minimum.x < maximum.x && minimum.y < maximum.y && minimum.z < maximum.z;
}

float CollisionWorld::terrainSpacing() const noexcept {
    if (terrain_.gridW < 2 || terrain_.gridH < 2 || !std::isfinite(terrain_.sizeX) || !std::isfinite(terrain_.sizeZ) ||
        terrain_.sizeX <= 0.f || terrain_.sizeZ <= 0.f || !std::isfinite(terrain_.heightScale)) return 0.f;
    const auto width = static_cast<std::size_t>(terrain_.gridW), height = static_cast<std::size_t>(terrain_.gridH);
    if (height > terrain_.heightmap.size() / width) return 0.f;
    return std::min(terrain_.sizeX / static_cast<float>(terrain_.gridW - 1),
                    terrain_.sizeZ / static_cast<float>(terrain_.gridH - 1));
}

bool CollisionWorld::sampleTerrain(float x, float z, TerrainSample& sample) const noexcept {
    const float spacing = terrainSpacing();
    const float halfX = terrain_.sizeX * 0.5f, halfZ = terrain_.sizeZ * 0.5f;
    if (spacing <= 0.f || !std::isfinite(x) || !std::isfinite(z) ||
        x < -halfX || x > halfX || z < -halfZ || z > halfZ) return false;
    const float height = terrain_.heightAt(x, z);
    const float offset = spacing * 0.25f;
    const float x0 = std::max(-halfX, x - offset), x1 = std::min(halfX, x + offset);
    const float z0 = std::max(-halfZ, z - offset), z1 = std::min(halfZ, z + offset);
    if (x1 <= x0 || z1 <= z0) return false;
    // One-sided derivative at the outer boundary; bilinear height semantics
    // come directly from the generator, not the current visual mesh LOD.
    const float dx = (terrain_.heightAt(x1, z) - terrain_.heightAt(x0, z)) / (x1 - x0);
    const float dz = (terrain_.heightAt(x, z1) - terrain_.heightAt(x, z0)) / (z1 - z0);
    if (!std::isfinite(height) || !std::isfinite(dx) || !std::isfinite(dz)) return false;
    sample = {height, normalize(Vec3{-dx, 1.f, -dz}), std::max(0.f, terrain_.waterLevelWorld - height)};
    return true;
}

bool OrientedBox::valid() const noexcept {
    const auto& q = orientation;
    const float norm = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
    return std::isfinite(center.x) && std::isfinite(center.y) && std::isfinite(center.z) &&
        halfExtents.x > 0.f && halfExtents.y > 0.f && halfExtents.z > 0.f &&
        std::isfinite(halfExtents.x) && std::isfinite(halfExtents.y) && std::isfinite(halfExtents.z) &&
        std::isfinite(norm) && std::fabs(norm - 1.f) < 1e-3f;
}

Aabb OrientedBox::enclosing() const noexcept {
    const auto rotation = fuhgl::math::toMat3(orientation);
    fuhgl::math::Vec3 h;
    for (int row = 0; row < 3; ++row)
        h[row] = std::fabs(rotation(0, row)) * halfExtents.x + std::fabs(rotation(1, row)) * halfExtents.y +
                 std::fabs(rotation(2, row)) * halfExtents.z;
    return {center - h, center + h};
}

StaticBox orientedStaticBox(const OrientedBox& box, LayerMask layer) {
    StaticBox result;
    result.bounds = box.enclosing();
    result.layer = layer;
    const auto& q = box.orientation;
    if (std::fabs(q.x) > 1e-6f || std::fabs(q.y) > 1e-6f || std::fabs(q.z) > 1e-6f) result.oriented = box;
    else result.bounds = {box.center - box.halfExtents, box.center + box.halfExtents};
    return result;
}

bool CollisionWorld::addBox(const StaticBox& box) {
    if (box.oriented) {
        // The CPU bounds must contain the exact box (tolerance for rounding).
        const auto inner = box.oriented->valid() ? box.oriented->enclosing() : Aabb{};
        const float e = 1e-4f;
        if (!box.oriented->valid() || inner.minimum.x < box.bounds.minimum.x - e || inner.minimum.y < box.bounds.minimum.y - e ||
            inner.minimum.z < box.bounds.minimum.z - e || inner.maximum.x > box.bounds.maximum.x + e ||
            inner.maximum.y > box.bounds.maximum.y + e || inner.maximum.z > box.bounds.maximum.z + e) return false;
    }
    if (!box.bounds.valid() || box.layer == 0 || (box.layer & terrainLayer) || (box.material && !box.material->valid())) return false;
    boxes_.push_back(box);
    return true;
}

bool CollisionWorld::setBoxLayer(std::size_t index, LayerMask layer) noexcept {
    if (index >= boxes_.size() || (layer & terrainLayer)) return false;
    boxes_[index].layer = layer;
    return true;
}

bool CollisionWorld::setBoxBounds(std::size_t index, const Aabb& bounds) noexcept {
    if (index >= boxes_.size() || !bounds.valid()) return false;
    boxes_[index].bounds = bounds;
    boxes_[index].oriented.reset(); // moved: the exact rotated box no longer applies
    return true;
}

bool CollisionWorld::configureChunks(int chunksPerSide) noexcept {
    if (!chunks_.empty() || chunksPerSide < 0 || (chunksPerSide > 0 &&
        (terrainSpacing() <= 0.f || chunksPerSide > std::min(terrain_.gridW - 1, terrain_.gridH - 1)))) return false;
    chunksPerSide_ = chunksPerSide;
    return true;
}

bool CollisionWorld::activateChunk(fuhglgraphics::world::ChunkCoord coord, TriangleBvh&& collider) {
    if (coord.x < 0 || coord.z < 0 || coord.x >= chunksPerSide_ || coord.z >= chunksPerSide_) return false;
    if (chunks_.find(coord) != chunks_.end() || nextChunkRevision_ == std::numeric_limits<std::uint64_t>::max()) return false;
    chunks_.emplace(coord, ResidentChunk{std::move(collider), nextChunkRevision_++});
    return true;
}

bool CollisionWorld::addMesh(TriangleBvh&& collider) {
    if (nextChunkRevision_ == std::numeric_limits<std::uint64_t>::max()) return false;
    fuhglgraphics::world::ChunkCoord coord{-1, -1};
    while (chunks_.find(coord) != chunks_.end()) --coord.z;
    chunks_.emplace(coord, ResidentChunk{std::move(collider), nextChunkRevision_++});
    return true;
}

bool CollisionWorld::deactivateChunk(fuhglgraphics::world::ChunkCoord coord) noexcept {
    return chunks_.erase(coord) != 0;
}

bool CollisionWorld::isChunkActive(fuhglgraphics::world::ChunkCoord coord) const noexcept {
    return chunks_.find(coord) != chunks_.end();
}

bool CollisionWorld::chunksReady(float x, float z, float radius) const noexcept {
    if (!chunksPerSide_) return true;
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(radius) || radius < 0.f ||
        std::abs(x) > terrain_.sizeX * 0.5f || std::abs(z) > terrain_.sizeZ * 0.5f) return false;
    // Use the upstream sample-based partition, including non-divisible grids.
    namespace stream = fuhglgraphics::world;
    const auto first = stream::chunkAt(terrain_, chunksPerSide_, x-radius, z-radius);
    const auto last = stream::chunkAt(terrain_, chunksPerSide_, x+radius, z+radius);
    for (int row = std::max(0, first.z-1); row <= std::min(chunksPerSide_-1, last.z+1); ++row)
        for (int column = std::max(0, first.x-1); column <= std::min(chunksPerSide_-1, last.x+1); ++column)
            if (!isChunkActive({column,row})) return false;
    return true;
}

bool CollisionWorld::raycastMeshes(Vec3 start, Vec3 end, RayHit& hit, LayerMask mask, float minAbsNormalY) const noexcept {
    bool found = false;
    RayHit closest;
    for (const auto& entry : chunks_) {
        RayHit candidate;
        if (entry.second.collider.raycast(start, end, candidate, mask, minAbsNormalY) && (!found || candidate.fraction < closest.fraction)) {
            closest = candidate;
            found = true;
        }
    }
    if (found) hit = closest;
    return found;
}

bool CollisionWorld::meshBlocks(const Aabb& body, float minNormalY, LayerMask mask) const noexcept {
    for (const auto& entry : chunks_) if (entry.second.collider.blocksBody(body,minNormalY,mask)) return true;
    return false;
}

bool CollisionWorld::raycast(Vec3 start, Vec3 end, RayHit& hit, LayerMask mask) const noexcept {
    if (!finite(start) || !finite(end) || mask == 0) return false;
    const Vec3 direction = end - start;
    if (!finite(direction)) return false;
    bool found = false;
    RayHit closest;
    for (const auto& box : boxes_) {
        if (!(mask & box.layer)) continue;
        float fraction;
        Vec3 normal;
        if (boxHit(box.bounds, start, direction, fraction, normal) && (!found || fraction < closest.fraction)) {
            closest = {fraction, start + direction * fraction, normal, box.layer};
            found = true;
        }
    }
    RayHit meshHit;
    if (raycastMeshes(start, end, meshHit, mask) && (!found || meshHit.fraction < closest.fraction)) {
        closest = meshHit;
        found = true;
    }
    const float spacing = terrainSpacing();
    if ((mask & terrainLayer) && spacing > 0.f && direction.x == 0.f && direction.z == 0.f) {
        // Straight up or down, e.g. the feet of every walker in every step: one height says it all.
        TerrainSample sample;
        if (sampleTerrain(start.x, start.z, sample)) {
            const float t = start.y <= sample.height ? 0.f : direction.y < 0.f ? (start.y - sample.height) / -direction.y : 2.f;
            if (t <= 1.f && (!found || t < closest.fraction)) {
                closest = {t, {start.x, t > 0.f ? sample.height : start.y, start.z}, sample.normal, terrainLayer};
                found = true;
            }
        }
    } else if ((mask & terrainLayer) && spacing > 0.f) {
        const float limit = found ? closest.fraction : 1.f;
        const double horizontalDistance = std::hypot(static_cast<double>(direction.x), static_cast<double>(direction.z)) * limit;
        const double desiredSteps = std::ceil(horizontalDistance / std::min(0.25, static_cast<double>(spacing) * 0.5));
        const int steps = static_cast<int>(std::clamp(desiredSteps, 1.0, 4096.0));
        auto below = [&](float t, TerrainSample& sample) {
            const Vec3 position = start + direction * t;
            return sampleTerrain(position.x, position.z, sample) && position.y <= sample.height;
        };
        for (int i = 0; i <= steps; ++i) {
            const float t = limit * static_cast<float>(i) / static_cast<float>(steps);
            TerrainSample sample;
            if (!below(t, sample)) continue;
            float low = i == 0 ? 0.f : limit * static_cast<float>(i - 1) / static_cast<float>(steps), high = t;
            for (int j = 0; j < 16; ++j) {
                const float mid = (low + high) * 0.5f;
                TerrainSample candidate;
                if (below(mid, candidate)) { high = mid; sample = candidate; }
                else low = mid;
            }
            if (!found || high < closest.fraction) {
                closest = {high, start + direction * high, sample.normal, terrainLayer};
                found = true;
            }
            break;
        }
    }
    if (found) hit = closest;
    return found;
}

} // namespace fuhgame::physics
