#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/play_objects.hpp>

#include <fuhglgraphics/procedural/worldgen.hpp>

#include <algorithm>
#include <cmath>
#include <queue>
#include <set>
#include <utility>

namespace fuhgame::runtime {
namespace {
using fuhgl::math::Vec2;
using fuhgl::math::Vec3;

bool fail(std::string& error, const std::string& message) { error = message; return false; }

constexpr physics::LayerMask solid = physics::terrainLayer | physics::staticLayer;
constexpr int dx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
constexpr int dz[8] = {0, 1, 1, 1, 0, -1, -1, -1};

/// Distance of a point to a convex piece in X/Z, 0 inside. Flat pieces are lines.
float distanceTo(const std::vector<Vec2>& piece, float x, float z) {
    float nearest = 1e30f;
    bool left = false, right = false;
    for (std::size_t i = 0; i < piece.size(); ++i) {
        const Vec2 a = piece[i], b = piece[(i + 1) % piece.size()];
        const float ex = b.x - a.x, ez = b.y - a.y, px = x - a.x, pz = z - a.y, square = ex * ex + ez * ez;
        const float t = square > 1e-12f ? std::clamp((px * ex + pz * ez) / square, 0.f, 1.f) : 0.f;
        nearest = std::min(nearest, std::hypot(px - t * ex, pz - t * ez));
        const float side = ex * pz - ez * px;
        left = left || side >= 0.f;
        right = right || side <= 0.f;
    }
    return left && right ? nearest : 0.f;
}

float flatDistance(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

/// Ground under (x, z) from `top` down to `bottom`: flat enough and reached.
bool probeGround(const physics::CollisionWorld& collision, float x, float z, float top, float bottom, float& height) {
    physics::RayHit hit;
    if (!collision.raycast({x, top, z}, {x, bottom, z}, hit, solid)) return false;
    if (hit.fraction <= 0.f || std::abs(hit.normal.y) < 0.7f) return false;
    height = hit.position.y;
    return true;
}

bool blocked(const physics::CollisionWorld& collision, Vec3 a, Vec3 b) {
    physics::RayHit hit;
    return collision.raycast(a, b, hit, solid);
}
/// Big ones keep wider lanes and push harder: near a shared waypoint they never get as close to it as a small one.
float bulk(float space) { return std::max(1.f, 2.f * space - 1.f); }

} // namespace

const char* npcModeName(NpcMode mode) noexcept {
    switch (mode) {
    case NpcMode::Idle: return "idle";
    case NpcMode::Patrol: return "patrol";
    case NpcMode::Chase: return "chase";
    case NpcMode::Search: return "search";
    case NpcMode::Return: return "return";
    }
    return "idle";
}

// ---------------------------------------------------------------- NavGrid

void NavGrid::clear() {
    width_ = depth_ = 0;
    cut_ = false;
    walkable_ = 0;
    ground_.clear();
    links_.clear();
    open_.clear();
    obstacles_.clear();
    closed_.clear();
    friends_.clear();
    owner_.clear();
    solid_.clear();
    wet_.clear();
    ++revision_;
}

std::vector<float> NavGrid::waterLevels(const physics::CollisionWorld& collision) const {
    const std::size_t total = std::size_t(width_) * std::size_t(depth_);
    // Rivers, lakes and the sea: the ground below their surface is no way, a bridge deck above it is.
    const float sea = collision.terrain().waterLevelWorld;
    std::vector<float> water(total, sea > 0.f ? sea : -1e30f);
    const auto flood = [&](const std::vector<float>& vertices, const std::vector<unsigned>& indices) {
        for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
            Vec3 p[3];
            for (int i = 0; i < 3; ++i) {
                const std::size_t v = std::size_t(indices[t + std::size_t(i)]) * fuhgl::render::MeshData::kFloatsPerVertex;
                p[i] = {vertices[v], vertices[v + 1], vertices[v + 2]};
            }
            const float area = (p[1].x - p[0].x) * (p[2].z - p[0].z) - (p[2].x - p[0].x) * (p[1].z - p[0].z);
            if (std::abs(area) < 1e-9f) continue;
            const auto cellOf = [&](float v, float origin, int side) { return std::clamp(int(std::floor((v - origin) / cell)), 0, side - 1); };
            const int x0 = cellOf(std::min({p[0].x, p[1].x, p[2].x}), origin_.x, width_), x1 = cellOf(std::max({p[0].x, p[1].x, p[2].x}), origin_.x, width_);
            const int z0 = cellOf(std::min({p[0].z, p[1].z, p[2].z}), origin_.y, depth_), z1 = cellOf(std::max({p[0].z, p[1].z, p[2].z}), origin_.y, depth_);
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    const float px = origin_.x + (float(x) + 0.5f) * cell, pz = origin_.y + (float(z) + 0.5f) * cell;
                    const float b = ((px - p[0].x) * (p[2].z - p[0].z) - (p[2].x - p[0].x) * (pz - p[0].z)) / area;
                    const float c = ((p[1].x - p[0].x) * (pz - p[0].z) - (px - p[0].x) * (p[1].z - p[0].z)) / area;
                    if (b < -1e-4f || c < -1e-4f || b + c > 1.0001f) continue;
                    float& level = water[index(x, z)];
                    level = std::max(level, p[0].y + b * (p[1].y - p[0].y) + c * (p[2].y - p[0].y));
                }
        }
    };
    for (const auto& river : collision.terrain().geoRivers) flood(river.surface.vertices, river.surface.indices);
    for (const auto& lake : collision.terrain().geoLakes) flood(lake.surface.vertices, lake.surface.indices);
    return water;
}

void NavGrid::linkDiagonals() {
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x)
            for (int d = 1; d < 8; d += 2) {
                const int a = (d + 7) % 8, b = (d + 1) % 8; // the two straight neighbours
                if (!linked(x, z, a) || !linked(x, z, b)) continue;
                if (!linked(x + dx[a], z + dz[a], b) || !linked(x + dx[b], z + dz[b], a)) continue;
                links_[index(x, z)] |= std::uint8_t(1u << d);
            }
}

bool NavGrid::build(const physics::CollisionWorld& collision, Vec2 minimum, Vec2 maximum, const std::vector<Vec3>& seeds,
                    float radius, float height, std::string& error) {
    clear();
    if (!(maximum.x > minimum.x && maximum.y > minimum.y)) return fail(error, "Navigation area is empty");
    width_ = std::min(maxSide, int(std::ceil((maximum.x - minimum.x) / cell)));
    depth_ = std::min(maxSide, int(std::ceil((maximum.y - minimum.y) / cell)));
    cut_ = width_ < int(std::ceil((maximum.x - minimum.x) / cell)) || depth_ < int(std::ceil((maximum.y - minimum.y) / cell));
    // Keep the area centred when it had to be cut down to maxSide.
    const Vec2 middle{(minimum.x + maximum.x) * 0.5f, (minimum.y + maximum.y) * 0.5f};
    origin_ = {middle.x - float(width_) * cell * 0.5f, middle.y - float(depth_) * cell * 0.5f};
    const std::size_t total = std::size_t(width_) * std::size_t(depth_);
    ground_.assign(total, 0.f);
    links_.assign(total, 0);
    open_.assign(total, 0);
    closed_.assign(total, 0);
    friends_.assign(total, 0);
    wet_.assign(total, 0);
    radius_ = radius;
    height_ = height;
    std::vector<std::uint8_t> visited(total, 0);
    const auto water = waterLevels(collision);
    const auto wet = [&](std::size_t at, float ground) { return water[at] - ground > wade; };
    const float head = std::max(0.3f, height - 0.05f);
    const float wallLow = 0.5f, wallHigh = std::min(1.2f, height - 0.1f);

    auto clearAt = [&](Vec3 c) {
        if (blocked(collision, c + Vec3{0.f, 0.1f, 0.f}, c + Vec3{0.f, head, 0.f})) return false;
        for (float y : {wallLow, wallHigh}) {
            const Vec3 from = c + Vec3{0.f, y, 0.f};
            for (int d = 0; d < 8; d += 2)
                if (blocked(collision, from, from + Vec3{float(dx[d]) * radius, 0.f, float(dz[d]) * radius})) return false;
        }
        return true;
    };

    std::queue<std::pair<int, int>> pending;
    for (const auto& seed : seeds) {
        int x, z;
        if (!cellAt(seed, x, z) || visited[index(x, z)]) continue;
        const Vec3 c = center(x, z);
        float g;
        if (!probeGround(collision, c.x, c.z, seed.y + 1.0f, seed.y - 3.0f, g)) continue;
        visited[index(x, z)] = 1;
        ground_[index(x, z)] = g;
        if (wet(index(x, z), g) || !clearAt({c.x, g, c.z})) continue;
        open_[index(x, z)] = 1;
        ++walkable_;
        pending.push({x, z});
    }
    // Straight links first (flood fill), diagonals afterwards.
    while (!pending.empty()) {
        const auto [x, z] = pending.front();
        pending.pop();
        const float g = ground_[index(x, z)];
        const Vec3 here = center(x, z);
        for (int d = 0; d < 8; d += 2) {
            const int nx = x + dx[d], nz = z + dz[d];
            if (nx < 0 || nz < 0 || nx >= width_ || nz >= depth_) continue;
            const std::size_t n = index(nx, nz);
            const Vec3 there = center(nx, nz);
            float ng;
            if (visited[n]) {
                if (!open_[n]) continue;
                ng = ground_[n];
            } else {
                if (!probeGround(collision, there.x, there.z, g + maxStep + 0.15f, g - 1.5f, ng)) continue;
                if (std::abs(ng - g) > maxStep) continue; // decided from another side later, maybe
            }
            if (std::abs(ng - g) > maxStep) continue;
            bool wall = false;
            for (float y : {wallLow, wallHigh})
                if (blocked(collision, {here.x, g + y, here.z}, {there.x, ng + y, there.z})) { wall = true; break; }
            if (wall) continue;
            if (!visited[n]) {
                visited[n] = 1;
                ground_[n] = ng;
                if (wet(n, ng) || !clearAt({there.x, ng, there.z})) continue;
                open_[n] = 1;
                ++walkable_;
                pending.push({nx, nz});
            }
            links_[index(x, z)] |= std::uint8_t(1u << d);
            links_[n] |= std::uint8_t(1u << ((d + 4) % 8));
        }
    }
    linkDiagonals();
    for (std::size_t at = 0; at < total; ++at) {
        if (open_[at] || water[at] < -1e29f) continue; // open below a bridge deck: the deck is the way
        const Vec3 c = center(int(at % std::size_t(width_)), int(at / std::size_t(width_)));
        wet_[at] = wet(at, collision.terrain().heightAt(c.x, c.z));
    }
    error.clear();
    return true;
}

bool NavGrid::buildLand(const physics::CollisionWorld& collision, float radius, float height, std::string& error) {
    clear();
    const auto& world = collision.terrain();
    constexpr float rim = 4.f; // the edge of the world is no place to stand
    if (!(world.sizeX > 4.f * rim && world.sizeZ > 4.f * rim)) return fail(error, "Navigation area is empty");
    width_ = std::min(maxLandSide, int((world.sizeX - 2.f * rim) / cell));
    depth_ = std::min(maxLandSide, int((world.sizeZ - 2.f * rim) / cell));
    origin_ = {-float(width_) * cell * 0.5f, -float(depth_) * cell * 0.5f};
    radius_ = radius;
    height_ = height;
    const std::size_t total = std::size_t(width_) * std::size_t(depth_);
    ground_.resize(total);
    links_.assign(total, 0);
    open_.assign(total, 1);
    closed_.assign(total, 0);
    friends_.assign(total, 0);
    wet_.assign(total, 0);
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x)
            ground_[index(x, z)] = world.heightAt(origin_.x + (float(x) + 0.5f) * cell, origin_.y + (float(z) + 0.5f) * cell);

    constexpr std::size_t stride = fuhgl::render::MeshData::kFloatsPerVertex;
    // Every cell whose middle lies within `grow` of the convex outline (a triangle or a box) of `points`.
    const auto cover = [&](const Vec2* points, int count, float grow, const auto& visit) {
        Vec2 low{1e30f, 1e30f}, high{-1e30f, -1e30f};
        for (int i = 0; i < count; ++i) {
            low = {std::min(low.x, points[i].x), std::min(low.y, points[i].y)};
            high = {std::max(high.x, points[i].x), std::max(high.y, points[i].y)};
        }
        const int x0 = std::max(0, int(std::floor((low.x - grow - origin_.x) / cell))), x1 = std::min(width_ - 1, int(std::floor((high.x + grow - origin_.x) / cell)));
        const int z0 = std::max(0, int(std::floor((low.y - grow - origin_.y) / cell))), z1 = std::min(depth_ - 1, int(std::floor((high.y + grow - origin_.y) / cell)));
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                const Vec2 at{origin_.x + (float(x) + 0.5f) * cell, origin_.y + (float(z) + 0.5f) * cell};
                bool left = true, right = true;
                float away = 1e30f;
                for (int i = 0; i < count; ++i) {
                    const Vec2 a = points[i], b = points[(i + 1) % count];
                    const float ex = b.x - a.x, ez = b.y - a.y, px = at.x - a.x, pz = at.y - a.y;
                    const float side = ex * pz - ez * px;
                    left = left && side >= 0.f;
                    right = right && side <= 0.f;
                    const float t = std::clamp((px * ex + pz * ez) / std::max(ex * ex + ez * ez, 1e-12f), 0.f, 1.f);
                    away = std::min(away, std::hypot(px - t * ex, pz - t * ez));
                }
                if (left || right || away <= grow) visit(index(x, z), at);
            }
    };
    // The deck of a bridge is the way, not the bed below it.
    std::vector<std::uint8_t> deck(total, 0);
    const auto& bridges = world.bridges;
    for (std::size_t t = 0; t + 2 < bridges.indices.size(); t += 3) {
        Vec3 p[3];
        for (std::size_t i = 0; i < 3; ++i) {
            const float* v = &bridges.vertices[std::size_t(bridges.indices[t + i]) * stride];
            p[i] = {v[0], v[1], v[2]};
        }
        const Vec3 normal = cross(p[1] - p[0], p[2] - p[0]);
        if (std::abs(normal.y) < 0.7f * length(normal) || normal.y == 0.f) continue;
        const Vec2 flat[3]{{p[0].x, p[0].z}, {p[1].x, p[1].z}, {p[2].x, p[2].z}};
        cover(flat, 3, 0.f, [&](std::size_t at, Vec2 c) {
            const float y = p[0].y - ((c.x - p[0].x) * normal.x + (c.y - p[0].z) * normal.z) / normal.y;
            if (y > ground_[at]) ground_[at] = y, deck[at] = 1;
        });
    }
    const auto water = waterLevels(collision);
    for (std::size_t at = 0; at < total; ++at)
        if (!deck[at] && water[at] - ground_[at] > wade) open_[at] = 0, wet_[at] = 1;

    const auto close = [&](std::size_t at, Vec2) { open_[at] = 0; };
    const auto closeMesh = [&](const fuhglgraphics::procedural::PlacedMesh& placed, const fuhgl::render::MeshData& mesh, float lowest) {
        if (mesh.vertices.empty()) return;
        Vec3 low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
        for (std::size_t v = 0; v + 2 < mesh.vertices.size(); v += stride) {
            low = {std::min(low.x, mesh.vertices[v]), std::min(low.y, mesh.vertices[v + 1]), std::min(low.z, mesh.vertices[v + 2])};
            high = {std::max(high.x, mesh.vertices[v]), std::max(high.y, mesh.vertices[v + 1]), std::max(high.z, mesh.vertices[v + 2])};
        }
        if (high.y * placed.scale < lowest) return;
        const float c = std::cos(placed.rotY), s = std::sin(placed.rotY);
        Vec2 corners[4];
        const float xs[4]{low.x, high.x, high.x, low.x}, zs[4]{low.z, low.z, high.z, high.z};
        for (int i = 0; i < 4; ++i)
            corners[i] = {placed.position.x + placed.scale * (c * xs[i] + s * zs[i]), placed.position.z + placed.scale * (c * zs[i] - s * xs[i])};
        cover(corners, 4, radius, close);
    };
    for (const auto& house : world.buildings) closeMesh(house, world.houseOf(house).mesh, 0.f);
    for (const auto& landmark : world.landmarks) closeMesh(landmark, landmark.mesh, 0.f);
    for (const auto& rock : world.rocks) closeMesh(rock, world.meshOf(rock), maxStep);
    const auto closeBody = [&](const Vec2* points, int count, float bottom, float top) {
        cover(points, count, radius, [&](std::size_t at, Vec2) {
            if (top > ground_[at] + maxStep && bottom < ground_[at] + height) open_[at] = 0;
        });
    };
    for (const auto& box : collision.boxes()) {
        if (!(box.layer & solid)) continue;
        const auto& a = box.bounds.minimum;
        const auto& b = box.bounds.maximum;
        const Vec2 corners[4]{{a.x, a.z}, {b.x, a.z}, {b.x, b.z}, {a.x, b.z}};
        closeBody(corners, 4, a.y, b.y);
    }
    for (const auto& [coord, chunk] : collision.residentChunks()) {
        if (coord.x >= 0) continue; // chunks hold the houses and rocks from above, below zero lie the meshes that are always there
        for (const auto& t : chunk.collider.triangles()) {
            const Vec2 flat[3]{{t.a.x, t.a.z}, {t.b.x, t.b.z}, {t.c.x, t.c.z}};
            closeBody(flat, 3, std::min({t.a.y, t.b.y, t.c.y}), std::max({t.a.y, t.b.y, t.c.y}));
        }
    }
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x) {
            const std::size_t at = index(x, z);
            if (!open_[at]) continue;
            ++walkable_;
            for (int d = 0; d < 4; d += 2) { // +X and +Z, the way back comes along
                const int nx = x + dx[d], nz = z + dz[d];
                if (nx >= width_ || nz >= depth_) continue;
                const std::size_t n = index(nx, nz);
                if (!open_[n] || std::abs(ground_[n] - ground_[at]) > maxStep) continue;
                links_[at] |= std::uint8_t(1u << d);
                links_[n] |= std::uint8_t(1u << (d + 4));
            }
        }
    linkDiagonals();
    error.clear();
    return true;
}

bool NavGrid::walkable(int x, int z, bool friendly) const noexcept {
    return x >= 0 && z >= 0 && x < width_ && z < depth_ && open_[index(x, z)] && !shut(index(x, z), friendly);
}
float NavGrid::ground(int x, int z) const noexcept { return walkable(x, z) ? ground_[index(x, z)] : 0.f; }
bool NavGrid::linked(int x, int z, int direction, bool friendly) const noexcept {
    if (x < 0 || z < 0 || x >= width_ || z >= depth_ || direction < 0 || direction >= 8 || !(links_[index(x, z)] >> direction & 1u))
        return false;
    if (obstacles_.empty()) return true;
    // Links only lead to cells inside the grid. No diagonal step around the corner of an obstacle.
    const int nx = x + dx[direction], nz = z + dz[direction];
    if (shut(index(x, z), friendly) || shut(index(nx, nz), friendly)) return false;
    return direction % 2 == 0 || (!shut(index(nx, z), friendly) && !shut(index(x, nz), friendly));
}
bool NavGrid::cellAt(Vec3 p, int& x, int& z) const noexcept {
    if (width_ == 0 || !std::isfinite(p.x) || !std::isfinite(p.z)) return false;
    x = int(std::floor((p.x - origin_.x) / cell));
    z = int(std::floor((p.z - origin_.y) / cell));
    return x >= 0 && z >= 0 && x < width_ && z < depth_;
}
Vec3 NavGrid::center(int x, int z) const noexcept {
    const float y = x >= 0 && z >= 0 && x < width_ && z < depth_ ? ground_[index(x, z)] : 0.f;
    return {origin_.x + (float(x) + 0.5f) * cell, y, origin_.y + (float(z) + 0.5f) * cell};
}
bool NavGrid::nearestWalkable(Vec3 p, int rings, int& x, int& z, bool friendly) const noexcept {
    if (width_ == 0 || !std::isfinite(p.x) || !std::isfinite(p.z)) return false;
    const int cx = int(std::floor((p.x - origin_.x) / cell)), cz = int(std::floor((p.z - origin_.y) / cell));
    float best = 1e30f;
    bool found = false;
    for (int ring = 0; ring <= rings && !found; ++ring)
        for (int oz = -ring; oz <= ring; ++oz)
            for (int ox = -ring; ox <= ring; ++ox) {
                if (std::max(std::abs(ox), std::abs(oz)) != ring || !walkable(cx + ox, cz + oz, friendly)) continue;
                const Vec3 c = center(cx + ox, cz + oz);
                const float d = flatDistance(c, p) + std::abs(c.y - p.y) * 0.5f;
                if (d < best) { best = d; x = cx + ox; z = cz + oz; found = true; }
            }
    return found;
}

bool NavGrid::straight(int ax, int az, int bx, int bz, bool friendly) const noexcept {
    // Walk the cells the segment crosses; every step must follow a link.
    int x = ax, z = az;
    const int sx = bx > ax ? 1 : -1, sz = bz > az ? 1 : -1;
    const int ddx = std::abs(bx - ax), ddz = std::abs(bz - az);
    int err = ddx - ddz;
    while (x != bx || z != bz) {
        const int e2 = 2 * err;
        int stepX = 0, stepZ = 0;
        if (e2 > -ddz) stepX = sx;
        if (e2 < ddx) stepZ = sz;
        constexpr int towards[3][3] = {{5, 4, 3}, {6, -1, 2}, {7, 0, 1}}; // [x + 1][z + 1] of dx and dz
        const int direction = towards[stepX + 1][stepZ + 1];
        if (direction < 0 || !linked(x, z, direction, friendly)) return false;
        if (stepX) err -= ddz;
        if (stepZ) err += ddx;
        x += stepX;
        z += stepZ;
    }
    return true;
}

bool NavGrid::findPath(Vec3 from, Vec3 to, std::vector<Vec3>& path, std::size_t maxExpanded, bool friendly, bool closest) const {
    path.clear();
    int sx, sz, gx, gz;
    if (!nearestWalkable(from, 4, sx, sz, friendly)) return false;
    if (!nearestWalkable(to, 4, gx, gz, friendly)) {
        if (!closest || !std::isfinite(to.x) || !std::isfinite(to.z)) return false;
        gx = int(std::clamp((to.x - origin_.x) / cell, 0.f, float(width_ - 1)));
        gz = int(std::clamp((to.z - origin_.y) / cell, 0.f, float(depth_ - 1)));
    }
    const std::size_t start = index(sx, sz);
    std::size_t goal = index(gx, gz);
    const std::size_t total = open_.size();
    // Kept between searches: clearing millions of cells would cost more than a short way does.
    struct Cell { float cost; std::uint32_t parent, search; bool closed; };
    thread_local std::vector<Cell> cells;
    thread_local std::uint32_t search = 0;
    if (cells.size() < total || ++search == 0) cells.assign(std::max(cells.size(), total), {1e30f, ~0u, 0u, false}), search = 1;
    const auto touch = [&](std::size_t at) -> Cell& {
        auto& found = cells[at];
        if (found.search != search) found = {1e30f, ~0u, search, false};
        return found;
    };
    std::vector<std::uint32_t> visited;
    auto heuristic = [&](int x, int z) {
        const float ax = float(std::abs(x - gx)), az = float(std::abs(z - gz));
        return (std::max(ax, az) + 0.41421356f * std::min(ax, az)) * cell;
    };
    using Item = std::pair<float, std::uint32_t>; // f, index (ties: lower index first)
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> frontier;
    touch(start).cost = 0.f;
    frontier.push({heuristic(sx, sz), std::uint32_t(start)});
    std::size_t expanded = 0;
    bool reached = false;
    while (!frontier.empty()) {
        const auto current = frontier.top().second;
        frontier.pop();
        auto& here = touch(current);
        if (here.closed) continue;
        here.closed = true;
        if (closest) visited.push_back(current);
        if (current == goal) { reached = true; break; }
        if (++expanded > maxExpanded) { if (closest) break; return false; }
        const int x = int(current % std::uint32_t(width_)), z = int(current / std::uint32_t(width_));
        for (int d = 0; d < 8; ++d) {
            if (!linked(x, z, d, friendly)) continue;
            const int nx = x + dx[d], nz = z + dz[d];
            const std::size_t n = index(nx, nz);
            auto& there = touch(n);
            if (there.closed) continue;
            const float step = (d % 2 ? 1.41421356f : 1.f) * cell + std::abs(ground_[n] - ground_[current]);
            if (here.cost + step < there.cost) {
                there.cost = here.cost + step;
                there.parent = current;
                frontier.push({there.cost + heuristic(nx, nz), std::uint32_t(n)});
            }
        }
    }
    if (!reached) {
        if (!closest) return false;
        float best = 1e30f;
        std::sort(visited.begin(), visited.end()); // of equally near ones the first in the grid
        for (const std::size_t i : visited) {
            const Vec3 c = center(int(i % std::size_t(width_)), int(i / std::size_t(width_)));
            if (const float away = flatDistance(c, to); away < best) { best = away; goal = i; }
        }
    }
    std::vector<std::uint32_t> way;
    for (std::uint32_t c = std::uint32_t(goal); c != ~0u; c = cells[c].parent) {
        way.push_back(c);
        if (c == start) break;
    }
    std::reverse(way.begin(), way.end());
    straighten(way, path, friendly);
    return true;
}

void NavGrid::straighten(const std::vector<std::uint32_t>& cells, std::vector<Vec3>& path, bool friendly) const {
    // Keep a cell only where the straight walk from the last kept one breaks.
    const auto cx = [&](std::size_t i) { return int(cells[i] % std::uint32_t(width_)); };
    const auto cz = [&](std::size_t i) { return int(cells[i] / std::uint32_t(width_)); };
    std::size_t anchor = 0;
    path.push_back(center(cx(0), cz(0)));
    for (std::size_t i = 2; i < cells.size(); ++i)
        if (!straight(cx(anchor), cz(anchor), cx(i), cz(i), friendly)) {
            anchor = i - 1;
            path.push_back(center(cx(anchor), cz(anchor)));
        }
    if (cells.size() > 1) path.push_back(center(cx(cells.size() - 1), cz(cells.size() - 1)));
}

void NavGrid::setObstacle(const std::string& name, Vec3 middle, float halfX, float halfZ, float turn, float toll, float gap,
                          float friendGap) {
    removeObstacle(name);
    if (width_ == 0) return;
    auto& obstacle = obstacles_[name];
    obstacle = {middle, halfX, halfZ, turn, toll, gap, friendGap, {}, {}, {}};
    auto& cells = obstacle.cells;
    const float s = std::sin(turn), c = std::cos(turn);
    const float reach = std::hypot(halfX, halfZ) + radius_;
    const int x0 = std::max(0, int(std::floor((middle.x - reach - origin_.x) / cell))), x1 = std::min(width_ - 1, int(std::floor((middle.x + reach - origin_.x) / cell)));
    const int z0 = std::max(0, int(std::floor((middle.z - reach - origin_.y) / cell))), z1 = std::min(depth_ - 1, int(std::floor((middle.z + reach - origin_.y) / cell)));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const float ox = origin_.x + (float(x) + 0.5f) * cell - middle.x, oz = origin_.y + (float(z) + 0.5f) * cell - middle.z;
            // Into the box: the inverse of the turn that maps local X to (cos, -sin).
            const float outX = std::max(0.f, std::abs(c * ox - s * oz) - halfX), outZ = std::max(0.f, std::abs(s * ox + c * oz) - halfZ);
            if (std::hypot(outX, outZ) >= std::max(radius_, 0.5f * cell)) continue;
            if (std::abs(c * ox - s * oz) < gap - radius_) continue; // the open passage
            cells.push_back(std::uint32_t(index(x, z)));
            ++closed_[index(x, z)];
            if (std::abs(c * ox - s * oz) < friendGap - radius_) {
                obstacle.passage.push_back(std::uint32_t(index(x, z)));
                ++friends_[index(x, z)];
            }
        }
    updateOwners();
    ++revision_;
}

void NavGrid::setShape(const std::string& name, std::vector<std::vector<Vec2>> pieces) {
    removeObstacle(name);
    if (width_ == 0 || pieces.empty()) return;
    auto& obstacle = obstacles_[name];
    Vec2 low{1e30f, 1e30f}, high{-1e30f, -1e30f};
    const float reach = std::max(radius_, 0.5f * cell);
    std::vector<std::uint32_t> cells;
    for (const auto& piece : pieces) {
        Vec2 a{1e30f, 1e30f}, b{-1e30f, -1e30f};
        for (const auto& p : piece) a = {std::min(a.x, p.x), std::min(a.y, p.y)}, b = {std::max(b.x, p.x), std::max(b.y, p.y)};
        low = {std::min(low.x, a.x), std::min(low.y, a.y)};
        high = {std::max(high.x, b.x), std::max(high.y, b.y)};
        const auto at = [&](float v, float origin) { return int(std::floor((v - origin) / cell)); };
        for (int z = std::max(0, at(a.y - reach, origin_.y)); z <= std::min(depth_ - 1, at(b.y + reach, origin_.y)); ++z)
            for (int x = std::max(0, at(a.x - reach, origin_.x)); x <= std::min(width_ - 1, at(b.x + reach, origin_.x)); ++x)
                if (distanceTo(piece, origin_.x + (float(x) + 0.5f) * cell, origin_.y + (float(z) + 0.5f) * cell) < reach) cells.push_back(std::uint32_t(index(x, z)));
    }
    std::sort(cells.begin(), cells.end());
    cells.erase(std::unique(cells.begin(), cells.end()), cells.end());
    for (const auto at : cells) ++closed_[at];
    obstacle.center = {(low.x + high.x) * 0.5f, 0.f, (low.y + high.y) * 0.5f};
    obstacle.halfX = (high.x - low.x) * 0.5f;
    obstacle.halfZ = (high.y - low.y) * 0.5f;
    obstacle.cells = std::move(cells);
    obstacle.pieces = std::move(pieces);
    updateOwners();
    ++revision_;
}

void NavGrid::updateOwners() {
    owner_.assign(obstacles_.empty() ? 0 : open_.size(), nullptr);
    solid_.assign(owner_.size(), 0);
    for (const auto& [name, obstacle] : obstacles_)
        for (const auto at : obstacle.cells) {
            if (obstacle.toll <= 0.f) solid_[at] = 1;
            else if (!owner_[at] || owner_[at]->toll < obstacle.toll) owner_[at] = &obstacle;
        }
}

bool NavGrid::passable(int x, int z, int direction, float& toll) const noexcept {
    toll = 0.f;
    if (owner_.empty()) return linked(x, z, direction);
    if (!(links_[index(x, z)] >> direction & 1u)) return false;
    const int nx = x + dx[direction], nz = z + dz[direction];
    const std::size_t from = index(x, z), to = index(nx, nz);
    if (solid_[from] || solid_[to]) return false;
    // Diagonally only on free ground: no slipping between two sections.
    if (direction % 2 && (closed_[from] || closed_[to] || closed_[index(nx, z)] || closed_[index(x, nz)])) return false;
    if (owner_[to] && owner_[to] != owner_[from]) toll = owner_[to]->toll;
    return true;
}

bool NavGrid::forbidden(Vec3 p, bool friendly) const noexcept {
    int x, z;
    if (!cellAt(p, x, z)) return false;
    if (wet_[index(x, z)]) {
        bool shore = false; // a straight walk may cut the corner of a cell
        for (int oz = -1; oz <= 1; ++oz)
            for (int ox = -1; ox <= 1; ++ox) shore = shore || walkable(x + ox, z + oz, friendly);
        if (!shore) return true;
    }
    for (const auto& [name, o] : obstacles_) {
        const float s = std::sin(o.turn), c = std::cos(o.turn), dX = p.x - o.center.x, dZ = p.z - o.center.z;
        if (!o.pieces.empty()) {
            if (std::abs(dX) < o.halfX && std::abs(dZ) < o.halfZ &&
                std::any_of(o.pieces.begin(), o.pieces.end(), [&](const auto& piece) { return distanceTo(piece, p.x, p.z) <= 0.f; })) return true;
            continue;
        }
        const float along = std::abs(c * dX - s * dZ);
        if (along < o.halfX && along >= (friendly ? std::max(o.gap, o.friendGap) : o.gap) && std::abs(s * dX + c * dZ) < o.halfZ) return true;
    }
    return false;
}

bool NavGrid::clearLine(Vec3 from, Vec3 to) const noexcept {
    int ax, az, bx, bz;
    return cellAt(from, ax, az) && cellAt(to, bx, bz) && walkable(ax, az) && walkable(bx, bz) && straight(ax, az, bx, bz);
}

Vec3 NavGrid::facing(const std::string& name, Vec3 from) const {
    const auto found = obstacles_.find(name);
    if (found == obstacles_.end()) return {0.f, 0.f, -1.f};
    const auto& o = found->second;
    const float s = std::sin(o.turn), c = std::cos(o.turn);
    const float side = s * (from.x - o.center.x) + c * (from.z - o.center.z) < 0.f ? 1.f : -1.f;
    return {s * side, 0.f, c * side};
}

Vec3 NavGrid::besidePoint(const std::string& name, Vec3 from, float share) const {
    const auto found = obstacles_.find(name);
    if (found == obstacles_.end()) return from;
    const auto& o = found->second;
    const float s = std::sin(o.turn), c = std::cos(o.turn);
    const float side = s * (from.x - o.center.x) + c * (from.z - o.center.z) < 0.f ? -1.f : 1.f;
    const float along = (2.f * share - 1.f) * std::max(0.f, o.halfX - 0.4f), out = side * (o.halfZ + radius_ + 0.8f * cell);
    const Vec3 point{o.center.x + c * along + s * out, from.y, o.center.z - s * along + c * out};
    int x, z;
    return cellAt(point, x, z) && walkable(x, z) ? Vec3{point.x, ground(x, z), point.z} : from;
}

float NavGrid::follow(const physics::CollisionWorld& collision, Vec3 feet) const {
    float g;
    if (probeGround(collision, feet.x, feet.z, feet.y + maxStep + 0.15f, feet.y - 1.0f, g)) return g;
    int x, z;
    return cellAt(feet, x, z) && open_[index(x, z)] ? ground_[index(x, z)] : feet.y;
}

void NavGrid::removeObstacle(const std::string& name) {
    const auto found = obstacles_.find(name);
    if (found == obstacles_.end()) return;
    for (const auto closed : found->second.cells) --closed_[closed];
    for (const auto passage : found->second.passage) --friends_[passage];
    obstacles_.erase(found);
    updateOwners();
    ++revision_;
}

bool NavGrid::startField(Vec3 to, Field& field) const {
    field.revision = revision_;
    field.goal = 0;
    field.cost.assign(open_.size(), unreachable);
    field.waiting.clear();
    field.done = 0;
    int gx, gz;
    if (!nearestWalkable(to, 4, gx, gz)) return false;
    field.goal = index(gx, gz);
    field.cost[field.goal] = 0.f;
    field.waiting.assign(1, {std::uint32_t(field.goal)});
    return true;
}

void NavGrid::growField(Field& field, std::size_t until) const {
    // Cells wait in bands as wide as the shortest step: whatever stands in the nearest band cannot get any cheaper,
    // so no sorting is needed. `done` bands are final.
    const auto reached = [&] { return until < field.cost.size() && field.cost[until] < float(field.done) * cell; };
    while (field.done < field.waiting.size() && !reached()) {
        for (std::size_t i = 0; i < field.waiting[field.done].size(); ++i) {
            const auto current = field.waiting[field.done][i];
            const float cost = field.cost[current];
            if (std::size_t(cost / cell) != field.done) continue; // came closer since
            const int x = int(current % std::uint32_t(width_)), z = int(current / std::uint32_t(width_));
            for (int d = 0; d < 8; ++d) {
                // The walker comes from the neighbour, so the toll is the one for entering this cell.
                const int nx = x + dx[d], nz = z + dz[d];
                float toll = 0.f;
                if (nx < 0 || nz < 0 || nx >= width_ || nz >= depth_ || !passable(nx, nz, (d + 4) % 8, toll)) continue;
                const std::size_t n = index(nx, nz);
                const float next = cost + toll + (d % 2 ? 1.41421356f : 1.f) * cell + std::abs(ground_[n] - ground_[current]);
                if (next >= field.cost[n]) continue;
                field.cost[n] = next;
                const auto band = std::max(field.done, std::size_t(next / cell));
                if (band >= field.waiting.size()) field.waiting.resize(band + 1);
                field.waiting[band].push_back(std::uint32_t(n));
            }
        }
        std::vector<std::uint32_t>().swap(field.waiting[field.done]);
        ++field.done;
    }
}

bool NavGrid::buildField(Vec3 to, Field& field) const {
    if (!startField(to, field)) return false;
    growField(field, field.cost.size());
    return true;
}

bool NavGrid::reachField(Vec3 from, Field& field) const {
    int x, z;
    if (field.cost.size() != open_.size() || !nearestWalkable(from, 4, x, z)) return false;
    growField(field, index(x, z));
    return field.cost[index(x, z)] < unreachable;
}

bool NavGrid::followField(Vec3 from, const Field& field, std::vector<Vec3>& path, std::string* block) const {
    path.clear();
    if (block) block->clear();
    int x, z;
    if (field.cost.size() != open_.size() || !nearestWalkable(from, 4, x, z) || field.cost[index(x, z)] >= unreachable) return false;
    std::vector<std::uint32_t> cells{std::uint32_t(index(x, z))};
    const int startX = x, startZ = z;
    const float toX = float(int(field.goal % std::size_t(width_)) - x), toZ = float(int(field.goal / std::size_t(width_)) - z);
    const float line = std::max(1.f, std::hypot(toX, toZ)), lineX = toX / line, lineZ = toZ / line;
    while (cells.back() != field.goal) {
        // On open ground many ways are equally short on a grid: stay close to the line to the goal.
        const std::size_t here = index(x, z);
        float best = unreachable, toll = 0.f;
        int step = -1;
        for (int d = 0; d < 8; ++d) {
            if (!passable(x, z, d, toll)) continue;
            const std::size_t n = index(x + dx[d], z + dz[d]);
            const float walk = (d % 2 ? 1.41421356f : 1.f) * cell + std::abs(ground_[n] - ground_[here]);
            if (field.cost[n] >= field.cost[here]) continue;
            const float detour = field.cost[n] + walk + toll - field.cost[here]; // 0 on every shortest way
            const float off = std::abs(float(x + dx[d] - startX) * lineZ - float(z + dz[d] - startZ) * lineX);
            const float score = (detour > 0.01f ? 1e6f + detour : 0.f) + off;
            if (score < best) { best = score; step = d; }
        }
        if (step < 0) return false; // only with an outdated field
        x += dx[step];
        z += dz[step];
        if (block && !owner_.empty() && owner_[index(x, z)]) {
            for (const auto& [name, obstacle] : obstacles_)
                if (&obstacle == owner_[index(x, z)]) *block = name;
            break;
        }
        cells.push_back(std::uint32_t(index(x, z)));
    }
    straighten(cells, path);
    return true;
}

// ------------------------------------------------------------- NpcAgents

void NpcAgents::clear() {
    spawnIdentity_.clear();
    agents_.clear();
    fields_.clear();
    grid_.clear();
    trespasses_ = 0;
    fieldsStarted_ = 0;
    hasPrey_ = false;
}

void NpcAgents::setObstacle(const std::string& name, Vec3 center, float halfX, float halfZ, float turn, float toll, float gap,
                            float friendGap) {
    grid_.setObstacle(name, center, halfX, halfZ, turn, toll, gap, friendGap);
    for (auto& agent : agents_) agent.replan = 0;
}

void NpcAgents::setShape(const std::string& name, std::vector<std::vector<Vec2>> pieces) {
    grid_.setShape(name, std::move(pieces));
    for (auto& agent : agents_) agent.replan = 0;
}

void NpcAgents::removeObstacle(const std::string& name) {
    grid_.removeObstacle(name);
    for (auto& agent : agents_) agent.replan = 0;
}

const NavGrid::Field* NpcAgents::fieldTo(Vec3 goal, Vec3 from) {
    int x, z;
    if (!grid_.nearestWalkable(goal, 4, x, z)) return nullptr;
    const std::size_t cell = std::size_t(z) * std::size_t(grid_.width()) + std::size_t(x);
    for (auto& field : fields_)
        if (field.goal == cell) {
            if (field.revision != grid_.revision()) grid_.startField(goal, field);
            grid_.reachField(from, field);
            return &field;
        }
    const std::size_t limit = fieldLimit(std::size_t(grid_.width()) * std::size_t(grid_.depth()));
    if (fields_.size() >= limit) fields_.erase(fields_.begin()); // the oldest
    ++fieldsStarted_;
    grid_.startField(goal, fields_.emplace_back());
    grid_.reachField(from, fields_.back());
    return &fields_.back();
}

bool NpcAgents::routePath(Vec3 from, const std::vector<Vec3>& route, std::vector<Vec3>& path) {
    path.clear();
    for (const Vec3& goal : route) {
        const auto* field = fieldTo(goal, from);
        std::vector<Vec3> leg;
        if (!field || !grid_.followField(from, *field, leg)) return false;
        path.insert(path.end(), leg.begin(), leg.end());
        from = goal;
    }
    return true;
}

bool NpcAgents::build(const std::vector<project::PlacedNpc>& npcs, const physics::CollisionWorld& collision,
                      std::string& error, const std::vector<Vec3>& reserved, bool centred, bool land, NavGrid* ready, NpcSpawnEpochs* epochs) {
    clear();
    if (!spawnIdentity_.begin(epochs ? *epochs : localSpawnEpochs_)) return fail(error, "NPC spawn identity epochs exhausted");
    if (npcs.empty() && reserved.empty() && !land) { error.clear(); return true; }
    Vec2 low{1e30f, 1e30f}, high{-1e30f, -1e30f};
    float radius = 0.2f, height = 0.5f;
    std::vector<Vec3> seeds;
    std::set<std::string> placements;
    for (const auto& placed : npcs) {
        if (!project::validateGameNpc(placed.npc, error)) return false;
        if (!placements.insert(placed.placement).second)
            return fail(error, "Placement " + placed.placement + " has more than one npc.agent");
        Agent agent;
        agent.placement = placed.placement;
        agent.npc = placed.npc;
        agent.home = agent.feet = placed.origin;
        agent.patrolPoint = placed.origin + placed.npc.patrol;
        agent.yaw = placed.yaw;
        agent.mode = placed.npc.behavior == "patrol" ? NpcMode::Patrol : NpcMode::Idle;
        const float reach = float(placed.npc.sight) + 6.f;
        for (const Vec3& p : {agent.home, agent.patrolPoint}) {
            low = {std::min(low.x, p.x - reach), std::min(low.y, p.z - reach)};
            high = {std::max(high.x, p.x + reach), std::max(high.y, p.z + reach)};
        }
        radius = std::max(radius, float(placed.npc.radius));
        height = std::max(height, float(placed.npc.height));
        seeds.push_back(agent.home);
        agents_.push_back(std::move(agent));
    }
    placed_ = agents_.size();
    for (const Vec3& p : reserved) {
        low = {std::min(low.x, p.x - 8.f), std::min(low.y, p.z - 8.f)};
        high = {std::max(high.x, p.x + 8.f), std::max(high.y, p.z + 8.f)};
        seeds.push_back(p);
    }
    if (land || !reserved.empty()) { radius = std::max(radius, 0.4f); height = std::max(height, 1.8f); }
    if (centred)
        for (float Vec2::*axis : {&Vec2::x, &Vec2::y}) {
            low.*axis = (std::floor(low.*axis / NavGrid::cell) - 0.5f) * NavGrid::cell;
            high.*axis = (std::ceil(high.*axis / NavGrid::cell) + 0.5f) * NavGrid::cell;
        }
    if (land && ready && ready->width() > 0 && ready->radius() == radius && ready->height() == height) grid_ = std::move(*ready);
    else if (!(land ? grid_.buildLand(collision, radius, height, error) : grid_.build(collision, low, high, seeds, radius, height, error))) return false;
    // Stand every NPC on the grid's ground.
    for (auto& agent : agents_) {
        int x, z;
        if (grid_.nearestWalkable(agent.feet, 4, x, z)) agent.feet.y = grid_.ground(x, z);
    }
    error.clear();
    return true;
}

void NpcAgents::slow(const std::string& placement, float share, float seconds) {
    for (auto& agent : agents_)
        if (!agent.removed && agent.placement == placement && (agent.slowLeft <= 0.f || share >= agent.slowed)) {
            agent.slowed = std::clamp(share, 0.f, 1.f);
            agent.slowLeft = seconds;
        }
}

void NpcAgents::setAura(std::size_t index, float radius, float speed, float strength, float armour) {
    auto& agent = agents_.at(index);
    agent.auraRadius = std::max(0.f, radius);
    agent.auraSpeed = std::max(1.f, speed);
    agent.auraStrength = std::max(1.f, strength);
    agent.auraArmour = std::clamp(armour, 0.f, 0.9f);
}

void NpcAgents::spreadAuras() {
    bool any = false;
    for (auto& agent : agents_) {
        agent.hurried = agent.spurred = 1.f;
        agent.guarded = 0.f;
        any = any || (agent.auraRadius > 0.f && !agent.removed && !agent.defeated);
    }
    if (!any) return;
    for (const auto& giver : agents_) {
        if (giver.auraRadius <= 0.f || giver.removed || giver.defeated) continue;
        for (auto& agent : agents_) {
            if (&agent == &giver || agent.removed || agent.defeated || flatDistance(agent.feet, giver.feet) > giver.auraRadius) continue;
            agent.hurried = std::max(agent.hurried, giver.auraSpeed);
            agent.spurred = std::max(agent.spurred, giver.auraStrength);
            agent.guarded = std::max(agent.guarded, giver.auraArmour);
        }
    }
}

bool NpcAgents::ignite(std::size_t index, float seconds, float damage, float spread, int fuel, const std::string& model) {
    auto& agent = agents_.at(index);
    if (agent.removed || agent.defeated || agent.health <= 0.f || seconds <= 0.f) return false;
    if (agent.burnLeft <= 0.f) agent.burnAge = 0.f;
    agent.burnLeft = std::max(agent.burnLeft, seconds);
    agent.burnDamage = std::max(agent.burnAge > 0.f ? agent.burnDamage : 0.f, damage);
    agent.burnSpread = spread;
    agent.burnFuel = std::max(agent.burnAge > 0.f ? agent.burnFuel : 0, fuel);
    agent.burnModel = model;
    return true;
}

void NpcAgents::cool(std::size_t index, float seconds) {
    auto& agent = agents_.at(index);
    agent.burnLeft = std::max(0.f, agent.burnLeft - seconds);
    agent.burnAge += seconds;
}

void NpcAgents::shove(const std::string& placement, Vec3 way) {
    for (auto& agent : agents_)
        if (!agent.removed && !agent.defeated && agent.placement == placement) {
            agent.fling = Vec3{way.x, 0.f, way.z} * (1.f / std::pow(std::max(1.f, agent.space), 1.5f));
            return;
        }
}

Vec3 NpcAgents::landing(Vec3 from, Vec3 way, const physics::CollisionWorld& collision) const {
    for (int attempt = 0; attempt < 5; ++attempt, way = way * 0.6f) {
        Vec3 to = from + way;
        if (!grid_.clearLine(from, to) || grid_.forbidden(to)) continue;
        to.y = grid_.follow(collision, to);
        return to;
    }
    return from;
}

void NpcAgents::halt(std::size_t index, Vec3 towards) {
    auto& agent = agents_.at(index);
    agent.halted = true;
    if (flatDistance(agent.feet, towards) > 1e-3f) agent.yaw = std::atan2(agent.feet.x - towards.x, agent.feet.z - towards.z);
}

Vec3 NpcAgents::ahead(std::size_t index, float seconds) const {
    const auto& agent = agents_.at(index);
    Vec3 at = agent.feet;
    float budget = agent.striking || agent.halted ? 0.f : float(agent.npc.speed) * agent.pace * agent.hurried * (agent.slowLeft > 0.f ? 1.f - agent.slowed : 1.f) * seconds;
    for (std::size_t i = agent.next; budget > 0.f && i < agent.path.size(); ++i) {
        const float step = flatDistance(at, agent.path[i]);
        if (step > budget) return at + (agent.path[i] - at) * (budget / step);
        at = agent.path[i];
        budget -= step;
    }
    return at;
}

bool NpcAgents::damage(const std::string& placement, float amount, bool critical, float hitstopSeconds) {
    for (auto& agent : agents_)
        if (!agent.removed && !agent.defeated && agent.placement == placement && agent.health > 0.f) {
            const float previousHealth = agent.health;
            agent.health -= amount * (1.f - agent.guarded);
            if (critical && agent.health < previousHealth) ++agent.criticalHits;
            agent.defeated = agent.health <= 0.f;
            if (agent.defeated) agent.hitstop.clear();
            else if (agent.health < previousHealth) agent.hitstop.request(hitstopSeconds);
            return agent.defeated;
        }
    return false;
}

std::vector<std::string> NpcAgents::takeArrivals() {
    std::vector<std::string> out;
    out.swap(arrivals_);
    return out;
}

bool NpcAgents::add(const project::PlacedNpc& placed, std::size_t& index, std::string& error,
                    std::vector<Vec3> route) {
    if (!project::validateGameNpc(placed.npc, error)) return false;
    if (placed.placement.empty()) return fail(error, "A spawned NPC needs a name");
    for (const auto& agent : agents_)
        if (!agent.removed && agent.placement == placed.placement)
            return fail(error, "An NPC named " + placed.placement + " is already present");
    int x, z;
    if (!grid_.nearestWalkable(placed.origin, 4, x, z))
        return fail(error, "No walkable ground to spawn " + placed.placement);
    if (!spawnIdentity_.canIssue()) return fail(error, "NPC spawn identities exhausted");
    index = 0;
    for (; index < agents_.size(); ++index) {
        const auto& old = agents_[index];
        if (old.removed && old.npc.behavior == placed.npc.behavior && old.npc.speed == placed.npc.speed &&
            old.npc.radius == placed.npc.radius && old.npc.height == placed.npc.height) break;
    }
    if (index == agents_.size()) {
        if (agents_.size() >= maxAgents) return fail(error, "Too many NPCs");
        agents_.emplace_back();
    }
    Agent agent;
    agent.placement = placed.placement;
    agent.npc = placed.npc;
    agent.home = agent.feet = placed.origin;
    agent.feet.y = grid_.ground(x, z);
    agent.patrolPoint = placed.origin + placed.npc.patrol;
    agent.yaw = placed.yaw;
    agent.mode = placed.npc.behavior == "patrol" ? NpcMode::Patrol : NpcMode::Idle;
    agent.route = std::move(route);
    agent.spawnSerial = spawnIdentity_.issue();
    agents_[index] = std::move(agent);
    error.clear();
    return true;
}

std::string NpcAgents::spawnIdentity(const std::string& name) const {
    for (const auto& agent : agents_)
        if (!agent.removed && agent.placement == name && agent.spawnSerial)
            return spawnIdentity_.id(agent.spawnSerial);
    return {};
}

const NpcAgents::Agent* NpcAgents::spawnedAgent(const std::string& identity, bool& known) const noexcept {
    const auto serial = spawnIdentity_.serial(identity);
    known = serial != 0;
    if (known)
        for (const auto& agent : agents_)
            if (!agent.removed && agent.spawnSerial == serial) return &agent;
    return nullptr;
}

bool NpcAgents::remove(const std::string& placement) {
    for (auto& agent : agents_)
        if (!agent.removed && agent.placement == placement) {
            agent.removed = true;
            agent.path.clear();
            return true;
        }
    return false;
}

std::size_t NpcAgents::present() const noexcept {
    std::size_t count = 0;
    for (const auto& agent : agents_) count += agent.removed ? 0 : 1;
    return count;
}

bool NpcAgents::walk(Agent& agent, Vec3 goal, float stop, float seconds) {
    if (flatDistance(agent.feet, goal) <= stop) { agent.path.clear(); return true; }
    const bool moved = flatDistance(goal, agent.plannedGoal) > 1.f;
    if (agent.plannedRevision != grid_.revision() && agent.replan > 30) agent.replan = int(std::size_t(&agent - agents_.data()) % 30); // something was built or broken: soon, but not all at once
    // A failed plan waits a second before the next try (no A* every tick).
    if (agent.replan <= 0 || (!agent.path.empty() && moved) || (agent.path.empty() && moved && agent.replan < 45)) {
        agent.plannedGoal = goal;
        agent.plannedRevision = grid_.revision();
        agent.next = 1;
        // Walkers on a route share one field per goal; it is right for the whole horde.
        const auto* field = agent.route.empty() ? nullptr : fieldTo(goal, agent.feet);
        agent.block.clear();
        if (field ? grid_.followField(agent.feet, *field, agent.path, &agent.block) : grid_.findPath(agent.feet, goal, agent.path)) {
            // On a field the way stays right until something is built; only the crowd pushes one off it.
            agent.replan = field ? 120 + int(std::size_t(&agent - agents_.data()) % 60) : 30;
            if (agent.block.empty()) agent.path.back() = {goal.x, agent.path.back().y, goal.z};
            else {
                // Each walker has its own place along the wall, or the horde would stand in one spot.
                const float share = 0.61803399f * float(&agent - agents_.data());
                const Vec3 place = grid_.besidePoint(agent.block, agent.path.back(), share - std::floor(share));
                if (grid_.clearLine(agent.feet, place)) agent.path = {agent.feet, place};
                else agent.path.push_back(place);
            }
        } else {
            agent.path.clear();
            agent.replan = 60;
        }
    }
    --agent.replan;
    if (agent.path.empty()) return false;
    if (agent.queued > 0) return true;
    if (!agent.block.empty()) stop = 0.f; // the last point is the place at the wall, not the goal
    float budget = float(agent.npc.speed) * agent.pace * agent.hurried * (agent.slowLeft > 0.f ? 1.f - agent.slowed : 1.f) * seconds;
    const bool inside = grid_.forbidden(agent.feet); // e.g. a gate that closed on it
    while (budget > 0.f && agent.next < agent.path.size()) {
        Vec3 target = agent.path[agent.next];
        // The final point is the goal itself, but never closer than `stop`.
        const bool last = agent.next + 1 == agent.path.size();
        if (agent.space > 0.f && agent.next > 0 && agent.block.empty() && (!last || agent.routeLeg + 1 < agent.route.size())) {
            // Each of a crowd keeps to its own lane beside the shortest way, as far as there is room. Who walks alone stays on the way.
            const float share = 0.61803399f * float(&agent - agents_.data()), lane = agent.crowded * 3.f * agent.space * (2.f * (share - std::floor(share)) - 1.f);
            const Vec3 along = target - agent.path[agent.next - 1];
            const float far = std::hypot(along.x, along.z);
            if (far > 1.f && std::abs(lane) > 0.1f)
                for (const float part : {1.f, 0.5f}) {
                    const Vec3 beside = target + Vec3{-along.z, 0.f, along.x} * (part * lane / far);
                    if (!grid_.clearLine(target, beside) || !grid_.clearLine(agent.feet, beside)) continue;
                    target = beside;
                    break;
                }
        }
        const float remaining = flatDistance(agent.feet, target) - (last ? stop : 0.f);
        if (remaining <= 1e-4f) { ++agent.next; if (last) break; continue; }
        // A crowd passes a corner side by side, not one after the other over the same point.
        if (!last && remaining < 1.5f * agent.crowded * bulk(agent.space) && grid_.clearLine(agent.feet, agent.path[agent.next + 1])) { ++agent.next; continue; }
        const float stepLength = std::min(budget, remaining);
        const float length = flatDistance(agent.feet, target);
        const Vec3 direction{(target.x - agent.feet.x) / length, 0.f, (target.z - agent.feet.z) / length};
        agent.feet.x += direction.x * stepLength;
        agent.feet.z += direction.z * stepLength;
        agent.yaw = std::atan2(-direction.x, -direction.z);
        budget -= stepLength;
        if (stepLength >= remaining) ++agent.next;
    }
    if (!inside && grid_.forbidden(agent.feet)) ++trespasses_;
    agent.stepped = true;
    return true;
}

void NpcAgents::setSpace(std::size_t index, float metres) {
    auto& agent = agents_.at(index);
    agent.space = std::clamp(metres, 0.f, 5.f);
    if (agent.space <= 0.f) return;
    std::size_t company = 0;
    bool taken = false;
    for (const auto& other : agents_) {
        if (&other == &agent || other.removed || other.defeated || other.space <= 0.f) continue;
        const float distance = flatDistance(other.feet, agent.feet);
        company += distance < 14.f * agent.space; // wider than 400 places, so that none is given out twice
        taken = taken || distance < 0.5f * (agent.space + other.space);
    }
    if (!taken) return;
    // Sunflower pattern: the more are here already, the farther out.
    float out = 0.6f * agent.space * std::sqrt(float(company));
    for (int attempt = 0; attempt < 6; ++attempt, out *= 0.75f) { // houses or water beside it: nearer, on another side
        const float turn = 2.39996323f * float(company + std::size_t(attempt));
        const Vec3 place = agent.feet + Vec3{out * std::sin(turn), 0.f, out * std::cos(turn)};
        int x, z;
        if (!grid_.clearLine(agent.feet, place) || grid_.forbidden(place) || !grid_.nearestWalkable(place, 1, x, z)) continue;
        agent.feet = {place.x, grid_.ground(x, z), place.z};
        return;
    }
}

void NpcAgents::crowd() {
    // Squares as wide as the largest space: neighbours are in the same or an adjoining one.
    float widest = 0.f;
    for (auto& agent : agents_) {
        agent.push = {};
        if (!agent.removed && !agent.defeated) widest = std::max(widest, agent.space);
    }
    if (widest <= 0.f) return;
    const auto square = [&](float x, float z) {
        return std::uint64_t(std::uint32_t(std::int32_t(std::floor(x / widest)) + 0x40000000)) << 32 | std::uint32_t(std::int32_t(std::floor(z / widest)) + 0x40000000);
    };
    cells_.clear();
    for (std::size_t i = 0; i < agents_.size(); ++i)
        if (const auto& agent = agents_[i]; !agent.removed && !agent.defeated && agent.space > 0.f)
            cells_.emplace_back(square(agent.feet.x, agent.feet.z), std::uint32_t(i));
    std::sort(cells_.begin(), cells_.end());
    std::vector<int> rows(agents_.size(), 0); // all look at the rows of the last tick, so the order does not matter
    for (const auto& [unused, at] : cells_) {
        auto& agent = agents_[at];
        if (agent.striking || agent.halted) continue; // stands its ground
        Vec3 ahead{};
        if (agent.next < agent.path.size()) {
            ahead = {agent.path[agent.next].x - agent.feet.x, 0.f, agent.path[agent.next].z - agent.feet.z};
            const float far = std::hypot(ahead.x, ahead.z);
            ahead = far > 1e-4f ? ahead * (1.f / far) : Vec3{};
        }
        int row = 0, company = 0;
        for (int side = -1; side <= 1; ++side) {
            // The three squares of a column lie next to each other in the sorted list.
            const auto first = square(agent.feet.x + float(side) * widest, agent.feet.z - widest), last = square(agent.feet.x + float(side) * widest, agent.feet.z + widest);
            for (auto it = std::lower_bound(cells_.begin(), cells_.end(), std::make_pair(first, std::uint32_t(0))); it != cells_.end() && it->first <= last; ++it) {
                if (it->second == at) continue;
                ++company;
                const auto& other = agents_[it->second];
                const float room = 0.5f * (agent.space + other.space);
                Vec3 away{agent.feet.x - other.feet.x, 0.f, agent.feet.z - other.feet.z};
                float distance = std::hypot(away.x, away.z);
                if (distance >= room) continue;
                if (distance < 1e-3f) { // on one spot: each its own direction
                    const float turn = 2.39996323f * float(at);
                    away = {std::sin(turn), 0.f, std::cos(turn)};
                    distance = 1.f;
                }
                away = away * (1.f / distance);
                const bool firm = other.striking || other.halted || other.queued > 0;
                if (const float close = 0.9f * room - std::min(distance, room); close > 0.f) agent.push = agent.push + away * (close * (firm ? 1.f : 0.5f));
                // Those at a wall leave no room: wait behind them. Rows are counted from the wall, so nobody waits in a circle.
                if (!agent.block.empty() && agent.block == other.block && (other.striking || other.queued > 0) && -(away.x * ahead.x + away.z * ahead.z) > 0.4f)
                    row = row == 0 ? other.queued + 1 : std::min(row, other.queued + 1);
            }
        }
        rows[at] = row > 40 ? 0 : row;
        agent.crowded += 0.03f * (std::min(1.f, float(company) / 3.f) - agent.crowded);
    }
    for (std::size_t i = 0; i < agents_.size(); ++i) agents_[i].queued = rows[i];
}

void NpcAgents::giveWay(Agent& agent, float seconds) {
    if (agent.striking || agent.halted || agent.removed || agent.defeated) return;
    const float most = 0.8f * float(agent.npc.speed) * agent.pace * agent.hurried * seconds, wanted = std::hypot(agent.push.x, agent.push.z);
    if (wanted < 0.02f) return; // small steps would only tremble
    const Vec3 step = agent.push * std::min(1.f, most / wanted);
    // Never where it could not walk on from: the next point of its path stays in a straight line.
    for (const Vec3& by : {step, Vec3{step.x, 0.f, 0.f}, Vec3{0.f, 0.f, step.z}}) {
        const Vec3 to = agent.feet + by;
        if (grid_.forbidden(to) || !grid_.clearLine(agent.feet, to)) continue;
        if (agent.next < agent.path.size() && !grid_.clearLine(to, agent.path[agent.next])) continue;
        agent.feet = to;
        agent.stepped = true;
        return;
    }
}

bool NpcAgents::attack(std::size_t index, Vec3 at, bool close, float reach, float seconds, float& damage) {
    auto& agent = agents_.at(index);
    agent.attended = true;
    if (agent.blow < 0.f) {
        agent.blowRest = std::max(0.f, agent.blowRest - seconds);
        if (!close || agent.blowRest > 0.f || agent.halted || agent.strength <= 0.f) return false;
        agent.blow = 0.f;
    }
    // Those who hunt take a short breath, which gives a chance to strike back; those on their way go on for a moment,
    // so nobody holds them for good. That longer pause is made up for by the blow.
    const bool hunts = agent.hunt > 0.f && agent.route.empty();
    const float rest = hunts ? blowBreath : blowPause;
    const float before = agent.blow;
    agent.blow += seconds;
    agent.blowAt = at;
    const bool lands = before < blowLands && agent.blow >= blowLands && flatDistance(agent.feet, at) <= reach;
    if (lands) damage = agent.strength * agent.spurred * (blowSeconds + (hunts ? 0.f : rest));
    if (agent.blow >= blowSeconds) {
        agent.blow = -1.f;
        agent.blowRest = rest;
    }
    return lands;
}

void NpcAgents::endBlows() {
    for (auto& agent : agents_) {
        if (!agent.attended) agent.blow = -1.f;
        agent.attended = false;
    }
}

void NpcAgents::tick(const physics::CollisionWorld& collision, Vec3 player, float playerRadius, float playerHeight,
                     float seconds, const std::function<bool(const std::string&)>& hidden,
                     std::vector<LogicZoneEvent>& touches) {
    crowd();
    for (auto& agent : agents_) {
        agent.striking = false;
        agent.hitstop.advance(seconds);
        if (agent.removed || agent.defeated) continue;
        agent.slowLeft = std::max(0.f, agent.slowLeft - seconds);
        if (const float left = std::hypot(agent.fling.x, agent.fling.z); left > 0.f) {
            const float part = std::min(1.f, 11.f * seconds / left);
            const Vec3 to = agent.feet + agent.fling * part;
            const bool stopped = grid_.forbidden(to) || !grid_.clearLine(agent.feet, to);
            if (!stopped) {
                agent.feet = to;
                agent.feet.y = grid_.follow(collision, agent.feet);
            }
            agent.fling = stopped || part >= 1.f ? Vec3{} : agent.fling * (1.f - part);
            agent.replan = 0;
            agent.path.clear();
            continue;
        }
        if (agent.halted) continue;
        if (agent.blow >= 0.f) { // strikes at a figure
            agent.striking = true;
            agent.replan = 0;
            const float dx = agent.feet.x - agent.blowAt.x, dz = agent.feet.z - agent.blowAt.z;
            if (std::hypot(dx, dz) > 1e-3f) agent.yaw = std::atan2(dx, dz);
            continue;
        }
        if (hidden && hidden(agent.placement)) { agent.sees = agent.touching = false; continue; }
        const float reach = float(agent.npc.radius) + playerRadius;
        const float distance = flatDistance(agent.feet, player);
        agent.sees = false;
        if (distance <= float(agent.npc.sight) && std::abs(player.y - agent.feet.y) < 3.f) {
            const Vec3 eye = agent.feet + Vec3{0.f, float(agent.npc.height) * 0.85f, 0.f};
            agent.sees = !blocked(collision, eye, player + Vec3{0.f, std::min(1.2f, playerHeight * 0.7f), 0.f});
        }
        if (agent.sees) agent.lastSeen = player;
        const std::string& behavior = agent.npc.behavior;
        if (agent.hunt > 0.f && agent.route.empty()) {
            const bool after = hasPrey_ && flatDistance(agent.feet, prey_) <= agent.hunt && flatDistance(agent.home, prey_) <= 2.f * agent.hunt;
            agent.mode = after ? NpcMode::Chase : NpcMode::Return;
            // Each has its own place around him, so that a group surrounds him instead of standing on one spot.
            const float side = 2.4f * float(&agent - agents_.data());
            const fuhgl::math::Vec3 beside{prey_.x + 0.9f * std::sin(side), prey_.y, prey_.z + 0.9f * std::cos(side)};
            const bool close = after && flatDistance(agent.feet, prey_) <= 1.15f;
            walk(agent, after ? beside : agent.home, after ? 0.15f : 0.3f, seconds);
            if (close) {
                agent.striking = true;
                agent.yaw = std::atan2(agent.feet.x - prey_.x, agent.feet.z - prey_.z);
            }
            continue;
        }
        if (!agent.route.empty()) {
            if (agent.routeLeg < agent.route.size()) {
                const Vec3 goal = agent.route[agent.routeLeg];
                agent.mode = NpcMode::Patrol;
                walk(agent, goal, 0.25f, seconds);
                if (!agent.block.empty() && agent.next >= agent.path.size()) {
                    agent.striking = agent.strength > 0.f;
                    const Vec3 wall = grid_.facing(agent.block, agent.feet);
                    agent.yaw = std::atan2(-wall.x, -wall.z);
                }
                if (flatDistance(agent.feet, goal) <= (agent.routeLeg + 1 == agent.route.size() ? agent.arrive : 0.75f + 1.75f * agent.crowded * bulk(agent.space))) {
                    agent.replan = 0;
                    agent.path.clear();
                    if (++agent.routeLeg == agent.route.size()) {
                        arrivals_.push_back(agent.placement);
                        agent.mode = NpcMode::Idle;
                    }
                }
            }
        } else if (behavior == "guard") {
            if (agent.sees && distance > 1e-3f)
                agent.yaw = std::atan2(-(player.x - agent.feet.x), -(player.z - agent.feet.z));
            agent.mode = NpcMode::Idle;
        } else {
            if (agent.sees) agent.mode = NpcMode::Chase;
            else if (agent.mode == NpcMode::Chase) agent.mode = NpcMode::Search;
            switch (agent.mode) {
            case NpcMode::Chase:
                walk(agent, player, reach * 0.9f, seconds);
                break;
            case NpcMode::Search:
                if (!walk(agent, agent.lastSeen, 0.25f, seconds) ||
                    flatDistance(agent.feet, agent.lastSeen) <= 0.3f)
                    agent.mode = NpcMode::Return;
                break;
            case NpcMode::Return: {
                const Vec3 back = behavior == "patrol" && agent.leg == 1 ? agent.patrolPoint : agent.home;
                if (!walk(agent, back, 0.25f, seconds) || flatDistance(agent.feet, back) <= 0.3f)
                    agent.mode = behavior == "patrol" ? NpcMode::Patrol : NpcMode::Idle;
                break;
            }
            case NpcMode::Patrol: {
                const Vec3 target = agent.leg == 1 ? agent.patrolPoint : agent.home;
                const bool reachable = walk(agent, target, 0.25f, seconds);
                // Arrived, or the point cannot be reached: walk to the other one.
                if (flatDistance(agent.feet, target) <= 0.3f) { agent.leg = 1 - agent.leg; agent.replan = 0; }
                else if (!reachable) agent.leg = 1 - agent.leg;
                break;
            }
            case NpcMode::Idle:
                break;
            }
        }
        const bool overlap = player.y < agent.feet.y + float(agent.npc.height) && player.y + playerHeight > agent.feet.y;
        const bool touching = overlap && distance <= reach + 0.1f;
        if (touching && !agent.touching) touches.push_back({agent.placement, true, true});
        agent.touching = touching;
    }
    for (auto& agent : agents_)
        if (agent.push.x != 0.f || agent.push.z != 0.f) giveWay(agent, seconds);
    for (auto& agent : agents_)
        if (std::exchange(agent.stepped, false)) agent.feet.y = grid_.follow(collision, agent.feet);
}

Vec3 NpcAgents::color(const project::GameNpc& npc) {
    return npc.behavior == "chase" ? Vec3{0.78f, 0.16f, 0.14f}
         : npc.behavior == "guard" ? Vec3{0.45f, 0.25f, 0.7f} : Vec3{0.22f, 0.36f, 0.66f};
}

fuhgl::render::MeshData NpcAgents::marker(const project::GameNpc& npc) {
    physics::BodySettings body;
    body.shape = physics::BodyShape::Cylinder;
    const float r = float(npc.radius) * 1.5f, half = 0.015f;
    body.halfExtents = {r, half, r};
    auto data = PlayObjects::bodyMesh(body, color(npc));
    constexpr int stride = fuhgl::render::MeshData::kFloatsPerVertex;
    for (std::size_t v = 0; v < data.vertices.size(); v += stride) data.vertices[v + 1] += half + 0.01f;
    return data;
}

fuhgl::render::MeshData NpcAgents::mesh(const project::GameNpc& npc) {
    const Vec3 color = NpcAgents::color(npc);
    physics::BodySettings body;
    body.shape = physics::BodyShape::Capsule;
    const float r = float(npc.radius), h = float(npc.height);
    body.halfExtents = {r, h * 0.5f, r};
    auto data = PlayObjects::bodyMesh(body, color);
    constexpr int stride = fuhgl::render::MeshData::kFloatsPerVertex;
    for (std::size_t v = 0; v < data.vertices.size(); v += stride) data.vertices[v + 1] += h * 0.5f;
    // Visor: a pale band in front of the head shows where it looks.
    auto visor = fuhgl::render::shapes::boxData({r * 0.6f, std::max(0.05f, h * 0.05f), r * 0.25f}, {0.95f, 0.92f, 0.8f});
    const auto base = unsigned(data.vertexCount());
    for (std::size_t v = 0; v < visor.vertices.size(); v += stride) {
        visor.vertices[v + 1] += h * 0.82f;
        visor.vertices[v + 2] -= r * 0.85f;
    }
    if (visor.indices.empty())
        for (unsigned i = 0; i < unsigned(visor.vertexCount()); ++i) visor.indices.push_back(i);
    if (data.indices.empty())
        for (unsigned i = 0; i < base; ++i) data.indices.push_back(i);
    data.vertices.insert(data.vertices.end(), visor.vertices.begin(), visor.vertices.end());
    for (unsigned index : visor.indices) data.indices.push_back(base + index);
    return data;
}

std::vector<NpcState> NpcAgents::states() const {
    std::vector<NpcState> out;
    for (std::size_t i = 0; i < std::min(placed_, agents_.size()); ++i) {
        const auto& a = agents_[i];
        out.push_back({a.placement, a.feet, a.yaw, a.mode, a.leg, a.lastSeen, a.touching});
    }
    return out;
}

bool NpcAgents::canRestore(const std::vector<NpcState>& states, std::string& error) const {
    if (states.size() != agents_.size()) return fail(error, "The save game has a different number of NPCs");
    for (std::size_t i = 0; i < states.size(); ++i) {
        if (states[i].placement != agents_[i].placement) return fail(error, "The save game names another NPC: " + states[i].placement);
        const auto& f = states[i].feet;
        if (!std::isfinite(f.x) || !std::isfinite(f.y) || !std::isfinite(f.z) || !std::isfinite(states[i].yaw))
            return fail(error, "NPC position is not finite: " + states[i].placement);
    }
    error.clear();
    return true;
}

bool NpcAgents::restore(const std::vector<NpcState>& states, std::string& error) {
    if (!canRestore(states, error)) return false;
    for (std::size_t i = 0; i < states.size(); ++i) {
        auto& a = agents_[i];
        a.feet = states[i].feet;
        a.yaw = states[i].yaw;
        a.mode = states[i].mode;
        a.leg = states[i].leg == 0 ? 0 : 1;
        a.lastSeen = states[i].lastSeen;
        a.touching = states[i].touching;
        a.sees = false;
        a.path.clear();
        a.next = 0;
        a.replan = 0;
    }
    return true;
}

} // namespace fuhgame::runtime
