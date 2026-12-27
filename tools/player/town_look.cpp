#include "town_look.hpp"

#include <algorithm>
#include <numeric>
#include <array>
#include <cmath>
#include <map>
#include <tuple>

namespace fuhgame::host {
using fuhgl::math::Vec3;
using fuhgl::render::MeshData;
using fuhglgraphics::world::ChunkMeshData;
using fuhglgraphics::world::ChunkMeshKind;

namespace {
constexpr std::size_t stride = MeshData::kFloatsPerVertex;
constexpr std::size_t maxLamps = 40; // the lighting pass takes 64 lights, effects need some

float smooth(float low, float high, float value) {
    const float t = std::clamp((value - low) / (high - low), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}
Vec3 mix(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
/// Lush and dry patches of 10 to 40 m, so the repeating relief of the ground does not show.
float drift(float x, float z) {
    return 1.f + 0.07f * std::sin(x * 0.131f + 1.7f * std::sin(z * 0.083f)) + 0.06f * std::sin(z * 0.187f + 1.3f * std::sin(x * 0.071f + 2.f)) +
           0.035f * std::sin(x * 0.61f + z * 0.47f);
}

/// Divides the triangles of `source` by `part(first index)`; shared vertices stay shared.
template <class Part> std::array<ChunkMeshData, 2> divide(const ChunkMeshData& source, const Part& part) {
    std::array<ChunkMeshData, 2> out{source, source};
    for (std::size_t level = 0; level < source.lods.size(); ++level) {
        const auto& mesh = source.lods[level];
        std::array<std::vector<unsigned>, 2> moved;
        for (std::size_t side = 0; side < 2; ++side) {
            out[side].lods[level] = {};
            moved[side].assign(mesh.vertexCount(), ~0u);
        }
        for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const std::size_t side = part(level, i) ? 1 : 0;
            auto& target = out[side].lods[level];
            for (std::size_t k = 0; k < 3; ++k) {
                const auto v = mesh.indices[i + k];
                if (moved[side][v] == ~0u) {
                    moved[side][v] = unsigned(target.vertexCount());
                    const auto from = mesh.vertices.begin() + std::ptrdiff_t(v * stride);
                    target.vertices.insert(target.vertices.end(), from, from + std::ptrdiff_t(stride));
                }
                target.indices.push_back(moved[side][v]);
            }
        }
    }
    return out;
}

bool complete(const ChunkMeshData& mesh) {
    return !mesh.lods.empty() && std::all_of(mesh.lods.begin(), mesh.lods.end(), [](const MeshData& lod) { return !lod.indices.empty(); });
}

/// Loose pieces of a mesh (panes): the smallest vertex position of each vertex's piece.
std::vector<Vec3> pieceCorners(const MeshData& mesh) {
    std::vector<std::size_t> parent(mesh.vertexCount());
    std::iota(parent.begin(), parent.end(), std::size_t(0));
    const auto root = [&](std::size_t v) { while (parent[v] != v) v = parent[v] = parent[parent[v]]; return v; };
    const auto at = [&](std::size_t v) { const float* p = &mesh.vertices[v * stride]; return Vec3{p[0], p[1], p[2]}; };
    std::map<std::array<float, 3>, std::size_t> places;
    for (std::size_t v = 0; v < mesh.vertexCount(); ++v) {
        const auto p = at(v);
        const auto [found, fresh] = places.try_emplace({p.x, p.y, p.z}, v);
        if (!fresh) parent[root(v)] = root(found->second);
    }
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        parent[root(mesh.indices[i])] = root(mesh.indices[i + 1]);
        parent[root(mesh.indices[i + 1])] = root(mesh.indices[i + 2]);
    }
    std::vector<Vec3> low(mesh.vertexCount(), Vec3{1e9f, 1e9f, 1e9f});
    for (std::size_t v = 0; v < mesh.vertexCount(); ++v) {
        auto& l = low[root(v)];
        const auto p = at(v);
        l = {std::min(l.x, p.x), std::min(l.y, p.y), std::min(l.z, p.z)};
    }
    for (std::size_t v = 0; v < mesh.vertexCount(); ++v) low[v] = low[root(v)];
    return low;
}

/// The road generator marks its surface only by colour: grey stone or asphalt against brown earth.
bool isDirt(const MeshData& mesh, std::size_t first) {
    float red = 0.f, blue = 0.f;
    for (std::size_t k = 0; k < 3; ++k) {
        red += mesh.vertices[mesh.indices[first + k] * stride + 6];
        blue += mesh.vertices[mesh.indices[first + k] * stride + 8];
    }
    return red > blue * 1.32f;
}
} // namespace

Vec3 meadowTone(const Vec3& c) {
    const float green = std::clamp((c.y - std::max(c.x, c.z)) * 8.f, 0.f, 1.f);
    return mix(c, Vec3{0.27f, 0.42f, 0.13f} * std::clamp(c.y / 0.37f, 0.75f, 1.15f), 0.7f * green);
}

std::function<Vec3(float, float)> groundColour(const fuhglgraphics::procedural::GeneratedWorld& world) {
    // As fuhglgraphics::world::chunkTerrainData() paints the ground.
    const auto range = std::minmax_element(world.heightmap.begin(), world.heightmap.end());
    const float low = *range.first * world.heightScale, span = std::max((*range.second - *range.first) * world.heightScale, 1e-4f);
    return [&world, low, span](float x, float z) {
        const float e = world.sizeX / float(world.gridW - 1), y = world.heightAt(x, z);
        const Vec3 n = normalize(Vec3{(world.heightAt(x - e, z) - world.heightAt(x + e, z)) / e, 2.f, (world.heightAt(x, z - e) - world.heightAt(x, z + e)) / e});
        const Vec3 height = mix(Vec3{0.23f, 0.35f, 0.16f}, Vec3{0.48f, 0.44f, 0.38f}, std::clamp((y - low) / span, 0.f, 1.f));
        return meadowTone(mix(height, Vec3{0.34f, 0.32f, 0.29f}, std::clamp((0.78f - n.y) / 0.28f, 0.f, 1.f))) * drift(x, z);
    };
}

void prepareTownChunk(fuhglgraphics::world::ChunkData& chunk, float pavementTile, float dirtTile) {
    std::vector<ChunkMeshData> result;
    for (auto& mesh : chunk.meshes) {
        if (mesh.kind == ChunkMeshKind::Roads) {
            auto parts = divide(mesh, [&](std::size_t level, std::size_t i) { return isDirt(mesh.lods[level], i); });
            for (int side = 0; side < 2; ++side) {
                auto& part = parts[std::size_t(side)];
                if (!complete(part)) continue;
                part.building = side == 1 ? dirtRoad : pavedRoad;
                for (auto& lod : part.lods)
                    for (std::size_t v = 0; v < lod.vertices.size(); v += stride) {
                        const float brightness = (lod.vertices[v + 6] + lod.vertices[v + 7] + lod.vertices[v + 8]) / 3.f;
                        // Keep only the wear: the texture brings the colour.
                        const float wear = std::clamp(brightness / (side == 1 ? 0.34f : 0.37f), 0.6f, 1.25f);
                        const Vec3 tint = side == 1 ? Vec3{0.95f, 0.76f, 0.55f} : Vec3{1.f, 0.97f, 0.92f};
                        lod.vertices[v + 6] = wear * tint.x; lod.vertices[v + 7] = wear * tint.y; lod.vertices[v + 8] = wear * tint.z;
                        const float tile = side == 1 ? dirtTile : pavementTile;
                        lod.vertices[v + 9] = lod.vertices[v] / tile; lod.vertices[v + 10] = lod.vertices[v + 2] / tile;
                    }
                result.push_back(std::move(part));
            }
        } else if (mesh.kind == ChunkMeshKind::Bridges) {
            // Wooden bridges stay as they are (brown); stone ones get a paved deck and masonry.
            auto parts = divide(mesh, [&](std::size_t level, std::size_t i) { return isDirt(mesh.lods[level], i); });
            if (complete(parts[1])) result.push_back(std::move(parts[1]));
            if (!complete(parts[0])) continue;
            auto stone = divide(parts[0], [&](std::size_t level, std::size_t i) {
                const auto& lod = parts[0].lods[level];
                return lod.vertices[lod.indices[i] * stride + 4] > 0.7f; });
            for (int deck = 0; deck < 2; ++deck) {
                auto& part = stone[std::size_t(deck)];
                if (!complete(part)) continue;
                part.building = deck == 1 ? pavedRoad : bridgeStone;
                if (deck == 1) part.kind = ChunkMeshKind::Roads;
                for (auto& lod : part.lods)
                    for (std::size_t v = 0; v < lod.vertices.size(); v += stride) {
                        float* p = &lod.vertices[v];
                        const float tile = deck == 1 ? pavementTile : masonryTile;
                        const bool alongZ = std::abs(p[3]) > std::abs(p[5]);
                        p[9] = (deck == 1 ? p[0] : alongZ ? p[2] : p[0]) / tile;
                        p[10] = (deck == 1 ? p[2] : p[1]) / tile;
                        for (int k = 6; k < 9; ++k) p[k] = 0.9f;
                    }
                result.push_back(std::move(part));
            }
        } else if (mesh.kind == ChunkMeshKind::Terrain) {
            // Meadows in one clear green: under a warm sun and cel steps the natural mix is khaki here, neon there.
            for (auto& lod : mesh.lods)
                for (std::size_t v = 0; v < lod.vertices.size(); v += stride) {
                    float* c = &lod.vertices[v + 6];
                    const Vec3 tone = meadowTone({c[0], c[1], c[2]}) * drift(lod.vertices[v], lod.vertices[v + 2]);
                    c[0] = tone.x; c[1] = tone.y; c[2] = tone.z;
                    lod.vertices[v + 9] = lod.vertices[v] / 3.f; // makeTurfTextures()
                    lod.vertices[v + 10] = lod.vertices[v + 2] / 3.f;
                }
            result.push_back(std::move(mesh));
        } else if (mesh.kind == ChunkMeshKind::BuildingDetail && mesh.lods.size() == 1) {
            // From far away window bars, flower boxes and beam edges are below a pixel: keep the large faces.
            auto parts = divide(mesh, [&](std::size_t, std::size_t i) {
                const auto& lod = mesh.lods.front();
                const auto at = [&](std::size_t k) { const float* p = &lod.vertices[lod.indices[i + k] * stride]; return Vec3{p[0], p[1], p[2]}; };
                return length(cross(at(1) - at(0), at(2) - at(0))) > 0.2f; // twice the area
            });
            if (complete(parts[1]) && parts[1].lods.front().indices.size() * 10 < mesh.lods.front().indices.size() * 9) {
                mesh.lods.push_back(std::move(parts[1].lods.front()));
                mesh.distances = {90.f};
            }
            result.push_back(std::move(mesh));
        } else if (mesh.kind == ChunkMeshKind::BuildingGlass) {
            // Panes are few triangles, but simplified they vanish and no window would be lit: always full detail.
            mesh.lods.resize(std::min<std::size_t>(mesh.lods.size(), 1));
            mesh.distances.clear();
            mesh.spheres.clear();
            std::vector<std::vector<Vec3>> corners;
            for (const auto& lod : mesh.lods) corners.push_back(pieceCorners(lod));
            auto parts = divide(mesh, [&](std::size_t level, std::size_t i) {
                const auto& c = corners[level][mesh.lods[level].indices[i]];
                const float noise = std::sin(std::floor(c.x * 2.f) * 12.9898f + std::floor(c.y * 2.f) * 37.719f + std::floor(c.z * 2.f) * 78.233f) * 43758.5453f;
                return noise - std::floor(noise) < 0.3f; // most people have fled or hide in the dark
            });
            if (!complete(parts[0]) || !complete(parts[1])) { result.push_back(std::move(mesh)); continue; }
            parts[1].building = litWindow;
            for (auto& part : parts) result.push_back(std::move(part));
        } else {
            result.push_back(std::move(mesh));
        }
    }
    chunk.meshes = std::move(result);
}

void joinHouses(fuhglgraphics::world::ChunkData& chunk, const fuhglgraphics::procedural::GeneratedWorld& world, float cell) {
    using Key = std::tuple<int, int, bool, int, int>; // kind, look, lit, square
    std::map<Key, std::vector<std::size_t>> groups;
    std::vector<bool> joined(chunk.meshes.size(), false);
    for (std::size_t i = 0; i < chunk.meshes.size(); ++i) {
        const auto& mesh = chunk.meshes[i];
        const bool house = mesh.building >= 0 && std::size_t(mesh.building) < world.buildings.size(), lit = mesh.building == litWindow;
        if ((!house && !lit) || !complete(mesh) || mesh.distances.size() + 1 != mesh.lods.size()) continue;
        int look = 0; // whatever makes the host choose another surface
        if (mesh.kind == ChunkMeshKind::BuildingWalls) look = int(world.buildings[std::size_t(mesh.building)].facade);
        else if (mesh.kind == ChunkMeshKind::BuildingRoof) look = int(world.buildings[std::size_t(mesh.building)].roofMaterial);
        else if (mesh.kind != ChunkMeshKind::BuildingDetail && mesh.kind != ChunkMeshKind::BuildingGlass) continue;
        const auto ball = fuhgl::render::computeBoundingSphere(mesh.lods.front());
        groups[{int(mesh.kind), look, lit, int(std::floor(ball.x / cell)), int(std::floor(ball.z / cell))}].push_back(i);
    }
    for (const auto& [key, members] : groups) {
        if (members.size() < 2) continue;
        auto& all = chunk.meshes[members.front()];
        std::size_t levels = 1;
        for (const auto i : members)
            if (chunk.meshes[i].lods.size() > levels) { levels = chunk.meshes[i].lods.size(); all.distances = chunk.meshes[i].distances; }
        std::vector<MeshData> lods(levels);
        for (std::size_t level = 0; level < levels; ++level)
            for (const auto i : members) {
                const auto& from = chunk.meshes[i].lods[std::min(level, chunk.meshes[i].lods.size() - 1)];
                const auto first = unsigned(lods[level].vertexCount());
                lods[level].vertices.insert(lods[level].vertices.end(), from.vertices.begin(), from.vertices.end());
                for (const unsigned index : from.indices) lods[level].indices.push_back(first + index);
            }
        all.lods = std::move(lods);
        all.spheres.clear();
        for (std::size_t k = 1; k < members.size(); ++k) joined[members[k]] = true;
    }
    std::vector<ChunkMeshData> kept;
    for (std::size_t i = 0; i < chunk.meshes.size(); ++i)
        if (!joined[i]) kept.push_back(std::move(chunk.meshes[i]));
    chunk.meshes = std::move(kept);
}

constexpr float flowCell = 1.5f; // metres

TownWater::TownWater(const fuhglgraphics::procedural::GeneratedWorld& world, fuhglgraphics::scene::Node& parent, bool high) {
    constexpr float tileSize = 25.f; // divides the usual chunk sizes, so few tiles cross a chunk border
    const auto addTile = [&](MeshData& data, bool curtain, float x, float z) {
        if (!high)
            for (std::size_t v = 0; v < data.vertices.size(); v += stride) {
                const float depth = std::clamp(data.vertices[v + 10], 0.f, 2.f) * 0.5f;
                const Vec3 color = mix({0.24f, 0.38f, 0.42f}, {0.07f, 0.19f, 0.27f}, depth);
                data.vertices[v + 6] = color.x; data.vertices[v + 7] = color.y; data.vertices[v + 8] = color.z;
            }
        auto& tile = tiles_.emplace_back();
        tile.x = x;
        tile.z = z;
        tile.mesh.setMeshData(data);
        auto& node = parent.createChild("water");
        if (!high) {
            tile.plain = &node.attach<fuhglgraphics::scene::MeshComponent>().addMesh(nullptr);
            tile.plain->castShadow = false;
            tile.plain->roughness = 0.15f;
            return;
        }
        tile.flowing = &node.attach<fuhglgraphics::scene::FlowWaterComponent>();
        tile.flowing->anim.curtain = curtain;
        auto& look = tile.flowing->material;
        look.shallowColor = {0.10f, 0.26f, 0.36f}; // bluer than nature: stands out from the meadow
        look.deepColor = {0.03f, 0.12f, 0.22f};
        look.extinction = {1.1f, 0.5f, 0.3f};
        look.ssrSteps = 12;
    };
    const auto add = [&](const MeshData& data, bool curtain) {
        std::map<std::pair<int, int>, MeshData> parts;
        std::map<std::pair<int, int>, std::map<unsigned, unsigned>> moved;
        for (std::size_t i = 0; i + 2 < data.indices.size(); i += 3) {
            float x = 0.f, z = 0.f;
            for (std::size_t k = 0; k < 3; ++k) {
                x += data.vertices[data.indices[i + k] * stride] / 3.f;
                z += data.vertices[data.indices[i + k] * stride + 2] / 3.f;
            }
            const std::pair<int, int> key{int(std::floor(x / tileSize)), int(std::floor(z / tileSize))};
            auto& part = parts[key];
            for (std::size_t k = 0; k < 3; ++k) {
                const auto v = data.indices[i + k];
                const auto [found, fresh] = moved[key].try_emplace(v, unsigned(part.vertexCount()));
                if (fresh) {
                    const auto from = data.vertices.begin() + std::ptrdiff_t(v * stride);
                    part.vertices.insert(part.vertices.end(), from, from + std::ptrdiff_t(stride));
                }
                part.indices.push_back(found->second);
            }
        }
        for (auto& [key, part] : parts) addTile(part, curtain, (float(key.first) + 0.5f) * tileSize, (float(key.second) + 0.5f) * tileSize);
    };
    for (const auto& river : world.geoRivers) { add(river.surface, false); add(river.curtains, true); }
    for (const auto& lake : world.geoLakes) add(lake.surface, false);

    // Current per square, from the velocities the generator wrote into the vertex colours.
    for (const auto& river : world.geoRivers)
        for (std::size_t v = 0; v + 10 < river.surface.vertices.size(); v += stride) {
            const float* p = &river.surface.vertices[v];
            const Vec3 velocity{p[6], 0.f, p[8]};
            if (length(velocity) < 0.05f || p[10] < 0.08f) continue; // the shallow edge
            const std::pair<int, int> key{int(std::floor(p[0] / flowCell)), int(std::floor(p[2] / flowCell))};
            if (flow_.emplace(key, Flow{velocity, p[1]}).second) springs_.push_back(key);
        }
    if (springs_.empty()) return;
    streaks_.resize(std::min<std::size_t>(springs_.size() * 2, 420));
    streakEntry_ = &parent.createChild("foam").attach<fuhglgraphics::scene::MeshComponent>().addMesh(nullptr);
    streakEntry_->castShadow = false;
    streakEntry_->roughness = 0.6f;
}

const TownWater::Flow* TownWater::flowAt(float x, float z) const {
    const int i = int(std::floor(x / flowCell)), k = int(std::floor(z / flowCell));
    const auto found = flow_.find({i, k});
    return found == flow_.end() ? nullptr : &found->second;
}

void TownWater::sync(const physics::StreamedScene& chunks) {
    if (chunks.revision() == revision_) return;
    revision_ = chunks.revision();
    for (auto& tile : tiles_) {
        auto* mesh = chunks.loadedAt(tile.x, tile.z) ? &tile.mesh : nullptr;
        if (tile.flowing) tile.flowing->mesh = mesh;
        else tile.plain->mesh = mesh;
    }
}

void TownWater::update(float seconds, float rain) {
    for (auto& tile : tiles_) {
        if (!tile.flowing) continue;
        tile.flowing->update(seconds);
        tile.flowing->anim.flowRate = 1.f + 0.6f * rain;
    }
    if (!streakEntry_) return;
    const auto next = [&] { random_ = random_ * 1664525u + 1013904223u; return float(random_ >> 8) / 16777216.f; };
    for (auto& streak : streaks_) {
        streak.age += seconds;
        const Flow* flow = streak.age < streak.life ? flowAt(streak.at.x, streak.at.z) : nullptr;
        if (!flow) { // a new one somewhere on the river, at a random point of its life so that none blink together
            const auto& key = springs_[std::min(std::size_t(next() * float(springs_.size())), springs_.size() - 1)];
            const auto& there = flow_.at(key);
            streak.at = {(float(key.first) + next()) * flowCell, there.height, (float(key.second) + next()) * flowCell};
            streak.life = 3.f + 4.f * next();
            streak.age = 0.f;
            continue;
        }
        streak.at.x += flow->velocity.x * seconds * (1.f + 0.6f * rain);
        streak.at.z += flow->velocity.z * seconds * (1.f + 0.6f * rain);
        streak.at.y += (flow->height - streak.at.y) * std::min(1.f, 4.f * seconds);
    }
}

void TownWater::draw() {
    if (!streakEntry_) return;
    MeshData mesh;
    for (const auto& streak : streaks_) {
        const Flow* flow = streak.age > 0.f && streak.age < streak.life ? flowAt(streak.at.x, streak.at.z) : nullptr;
        if (!flow) continue;
        const float speed = length(flow->velocity);
        const Vec3 along = flow->velocity * (1.f / speed), side{-along.z, 0.f, along.x};
        const float size = std::sin(3.1415927f * streak.age / streak.life); // grows and fades
        const Vec3 middle = streak.at + Vec3{0.f, 0.05f, 0.f}, front = along * (size * (0.5f + 0.5f * std::min(speed, 2.f))), wide = side * (0.10f * size);
        const unsigned first = unsigned(mesh.vertexCount());
        for (const Vec3& p : {middle - front, middle + wide, middle + front, middle - wide})
            for (const float value : {p.x, p.y, p.z, 0.f, 1.f, 0.f, 0.80f, 0.90f, 0.93f, 0.f, 0.f}) mesh.vertices.push_back(value);
        for (const unsigned k : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(first + k);
    }
    streakEntry_->mesh = mesh.vertices.empty() ? nullptr : &streakMesh_;
    if (streakEntry_->mesh) streakMesh_.setMeshData(mesh, fuhgl::Buffer::Usage::StreamDraw);
}

SkyLight skyLight(float day, float rain) {
    SkyLight light;
    const float clouds = 1.f - 0.35f * rain;
    const Vec3 noon = normalize(Vec3{-0.4f, 1.f, 0.3f}), sunset = normalize(Vec3{-0.85f, 0.42f, 0.35f});
    const Vec3 orange{1.f, 0.55f, 0.26f}, white{1.f, 1.f, 1.f};
    const float high = smooth(0.3f, 0.95f, day);
    if (day >= 0.2f) {
        light.toLight = normalize(mix(sunset, noon, high));
        light.color = mix(orange, white, high) * (smooth(0.2f, 0.45f, day) * (0.55f + 0.45f * high) * clouds);
    } else {
        light.toLight = normalize(Vec3{0.45f, 1.f, -0.35f});
        light.color = Vec3{0.10f, 0.14f, 0.27f} * (smooth(0.f, 1.f, (0.2f - day) * 5.f) * clouds);
    }
    const Vec3 nightSky{0.07f, 0.10f, 0.22f}, duskSky{0.72f, 0.42f, 0.38f};
    const Vec3 sky = day < 0.45f ? mix(nightSky, duskSky, smooth(0.f, 0.45f, day)) : mix(duskSky, white, smooth(0.45f, 1.f, day));
    light.sky = sky * clouds;
    const Vec3 nightFill{0.20f, 0.25f, 0.42f}, duskFill{0.62f, 0.52f, 0.60f};
    light.ambient = day < 0.45f ? mix(nightFill, duskFill, smooth(0.f, 0.45f, day)) : mix(duskFill, white, smooth(0.45f, 1.f, day));
    light.daylight = smooth(0.2f, 0.9f, day);
    light.rim = day >= 0.2f ? mix(Vec3{0.55f, 0.30f, 0.12f}, Vec3{0.24f, 0.19f, 0.11f}, high) * clouds : Vec3{0.10f, 0.15f, 0.26f};
    return light;
}

MeshData groundRing(Vec3 middle, float radius, const std::function<float(float, float)>& ground) {
    MeshData mesh;
    const int parts = std::max(24, int(radius * 6.2831853f / 1.2f));
    for (int i = 0; i <= parts; ++i) {
        const float a = 6.2831853f * float(i) / float(parts), c = std::cos(a), s = std::sin(a);
        for (const float r : {radius - 0.22f, radius}) {
            const float x = middle.x + r * c, z = middle.z + r * s;
            for (const float v : {x, ground(x, z) + 0.14f, z, 0.f, 1.f, 0.f, 0.9f, 0.9f, 0.8f, 0.f, 0.f}) mesh.vertices.push_back(v);
        }
        if (i == parts) break;
        const unsigned first = unsigned(2 * i);
        for (const unsigned k : {0u, 2u, 1u, 1u, 2u, 3u}) mesh.indices.push_back(first + k);
    }
    return mesh;
}

MeshData routeArrows(const std::vector<Vec3>& path, const std::function<float(float, float)>& ground) {
    constexpr float spacing = 3.f;
    MeshData mesh;
    float ahead = spacing * 0.5f; // metres to the next arrow
    for (std::size_t i = 1; i < path.size(); ++i) {
        const Vec3 a{path[i - 1].x, 0.f, path[i - 1].z}, b{path[i].x, 0.f, path[i].z};
        const float metres = length(b - a);
        if (metres < 1e-3f) continue;
        const Vec3 along = (b - a) * (1.f / metres), side{-along.z, 0.f, along.x};
        for (; ahead <= metres; ahead += spacing) {
            const Vec3 at = a + along * ahead;
            // A chevron of two bars; every corner lies on the ground, above kerbs, pavements and cobbles beside it.
            const auto over = [&](float x, float z) {
                float top = ground(x, z);
                for (const float r : {-0.35f, 0.35f}) top = std::max({top, ground(x + r, z), ground(x, z + r)});
                return top + 0.26f;
            };
            for (const float s : {-1.f, 1.f}) {
                const unsigned first = unsigned(mesh.vertexCount());
                for (const Vec3& p : {at + along * 0.7f, at + side * (0.75f * s), at + side * (0.75f * s) - along * 0.6f, at + along * 0.1f})
                    for (const float v : {p.x, over(p.x, p.z), p.z, 0.f, 1.f, 0.f, 0.85f, 0.12f, 0.08f, 0.f, 0.f}) mesh.vertices.push_back(v);
                for (const unsigned k : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(first + (s < 0.f ? k : (k == 0u ? 0u : 4u - k)));
            }
        }
        ahead -= metres;
    }
    return mesh;
}

std::vector<Vec3> roadTorches(const fuhglgraphics::procedural::GeneratedWorld& world) {
    std::vector<Vec3> result;
    for (const auto& prop : world.roadProps)
        for (std::size_t v = 0; v < prop.mesh.vertices.size(); v += stride) {
            const float* c = &prop.mesh.vertices[v + 6]; // the flame box of the generator's torch
            if (c[0] < 0.95f || c[1] > 0.7f || c[2] > 0.3f) continue;
            result.push_back(prop.position + Vec3{0.f, 2.2f, 0.f});
            break;
        }
    return result;
}

void appendTownLamps(std::vector<TownLamp> lamps, const Vec3& focus, float day, double seconds,
                     std::vector<fuhgl::render::Light>& lights, std::size_t most) {
    const float night = 1.f - smooth(0.25f, 0.6f, day);
    lamps.erase(std::remove_if(lamps.begin(), lamps.end(), [&](const TownLamp& lamp) {
        return lamp.nightOnly && night < 0.02f; }), lamps.end());
    const auto count = std::min({lamps.size(), maxLamps, most});
    std::partial_sort(lamps.begin(), lamps.begin() + std::ptrdiff_t(count), lamps.end(), [&](const TownLamp& a, const TownLamp& b) {
        return length(a.position - focus) < length(b.position - focus); });
    // The last places fade out toward the first lamp left out, so none pops up while the camera moves.
    const float edge = lamps.size() > count ? std::accumulate(lamps.begin() + std::ptrdiff_t(count), lamps.end(), 1e9f, [&](float nearest, const TownLamp& lamp) {
        return std::min(nearest, length(lamp.position - focus)); }) : 1e9f;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& lamp = lamps[i];
        const float phase = lamp.position.x * 1.7f + lamp.position.z * 2.3f, t = float(std::fmod(seconds, 600.0));
        const float flicker = lamp.flicker ? 0.88f + 0.07f * std::sin(t * 9.f + phase) + 0.05f * std::sin(t * 23.f + phase * 1.3f) : 1.f;
        lights.push_back(fuhgl::render::Light::point(lamp.position, lamp.color, lamp.intensity * flicker * (lamp.nightOnly ? night : 1.f) * std::clamp((edge - length(lamp.position - focus)) / 12.f, 0.f, 1.f), lamp.radius));
        lights.back().attenuationConstant = 3.f; // no glaring spot below the flame, the same light farther away
    }
}

} // namespace fuhgame::host
