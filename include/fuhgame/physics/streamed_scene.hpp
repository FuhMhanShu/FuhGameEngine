#pragma once

#include <fuhgame/physics/chunk_collision.hpp>
#include <fuhgame/physics/collision_world.hpp>
#include <fuhglgraphics/scene/scene.hpp>

#include <algorithm>
#include <chrono>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace fuhgame::physics {

/// Level of detail of a streamed landscape (1 = always full detail). Distant chunks
/// draw coarser meshes; collision always uses full detail. See docs/concepts/lod.md.
struct LandscapeLod {
    int terrain = 4; ///< grid step 1, 2, 4, 8; nearly free to build, so on by default
    int objects = 1; ///< buildings, trees, ...: up to 3; costs loading time and memory
};

/// Triangles of the resident chunks at full detail and as drawn from one eye point.
struct LandscapeTriangles { std::size_t full = 0, drawn = 0, terrainFull = 0, terrainDrawn = 0; };

/// How the chunks look: `instancedPlants` leaves trees and bushes with a shared mesh out of the
/// chunk meshes (see forEachInstances), `setup` sets the material of each new mesh.
/// `building` is an index into GeneratedWorld::buildings or -1.
struct LandscapeLook {
    bool instancedPlants = false;
    std::function<void(fuhglgraphics::scene::MeshEntry& entry, fuhglgraphics::world::ChunkMeshKind kind, int building)> setup;
    /// Runs on the worker before the upload, e.g. to split a mesh by material. A split part may carry
    /// its own number in `building`, setup() gets it back. Must be thread safe.
    std::function<void(fuhglgraphics::world::ChunkData& chunk)> prepare;
};

/// Minimal forward-renderer adapter shared by the walk-world example and the
/// project player: one CPU job in flight, one complete chunk upload per frame.
/// No GL calls on the worker. Render mesh addresses remain stable until their
/// scene node and collider have been removed. Call on the GL thread.
class StreamedScene {
public:
    StreamedScene(const fuhglgraphics::procedural::GeneratedWorld& world,
                  fuhglgraphics::scene::Node& parent, CollisionWorld& collision, int chunksPerSide = 8,
                  LandscapeLod lod = {}, LandscapeLook look = {})
        : world_(world), parent_(parent), collision_(collision), look_(std::move(look)),
          params_(settings(world, chunksPerSide, lod, look_.instancedPlants)),
          cityParts_(fuhglgraphics::world::prepareCityChunks(world, params_)) {}
    ~StreamedScene() {
        // Join before releasing references used by the CPU worker.
        if (pending_.valid()) pending_.wait();
        while (!resident_.empty()) unload(resident_.begin());
    }
    StreamedScene(const StreamedScene&) = delete;
    StreamedScene& operator=(const StreamedScene&) = delete;

    bool preload(fuhgl::math::Vec3 focus) {
        if (!collision_.configureChunks(params_.chunksPerSide)) return false;
        for (auto coord : fuhglgraphics::world::chunksInRadius(world_, params_.chunksPerSide, focus, params_.loadRadius)) {
            auto chunk = build(coord);
            if (!chunk || !attach(std::move(*chunk))) return false;
        }
        return true;
    }

    /// Synchronously attach every missing chunk around `focus` (e.g. after the
    /// player was put somewhere else by loading a save game) and around `view`.
    bool ensure(fuhgl::math::Vec3 focus, std::optional<fuhgl::math::Vec3> view = std::nullopt) {
        if (pending_.valid()) {
            auto chunk = pending_.get();
            if (!chunk) return false;
            if (!resident_.count(chunk->render.coord) && !attach(std::move(*chunk))) return false;
        }
        for (auto coord : wanted(world_, params_, focus, view)) {
            if (resident_.count(coord)) continue;
            auto chunk = build(coord);
            if (!chunk || !attach(std::move(*chunk))) return false;
        }
        return true;
    }

    /// Once per frame: drop far chunks, attach a finished one, start the next. `focus` is the player
    /// figure and comes first because it needs its ground; `view` is what a free camera looks at.
    /// A second place costs up to twice the chunks in memory.
    bool update(fuhgl::math::Vec3 focus, std::optional<fuhgl::math::Vec3> view = std::nullopt) {
        for (auto it = resident_.begin(); it != resident_.end();) {
            if (!inReach(world_, params_, it->first, params_.unloadRadius, focus, view))
                unload(it++);
            else ++it;
        }
        if (pending_.valid()) {
            if (pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
            auto chunk = pending_.get();
            if (!chunk) return false;
            if (inReach(world_, params_, chunk->render.coord, params_.loadRadius, focus, view) &&
                !attach(std::move(*chunk))) return false;
        }
        for (auto coord : wanted(world_, params_, focus, view)) {
            if (resident_.count(coord)) continue;
            pending_ = std::async(std::launch::async, [this, coord] { return build(coord); });
            break;
        }
        return true;
    }

    /// What the renderers pick for this eye point (same rule as their LOD selection).
    LandscapeTriangles triangles(fuhgl::math::Vec3 eye) const {
        LandscapeTriangles sum;
        for (const auto& chunk : resident_)
            for (const auto& mesh : chunk.second.meshes) {
                const auto sphere = mesh.lod.boundingSphere();
                const int level = mesh.lod.selectLevel(length(fuhgl::math::Vec3{sphere.x, sphere.y, sphere.z} - eye));
                const auto count = [&](int i) {
                    const auto& m = mesh.lod.level(i);
                    return std::size_t(m.indexCount() > 0 ? m.indexCount() : m.vertexCount()) / 3;
                };
                sum.full += count(0); sum.drawn += count(level);
                if (mesh.terrain) { sum.terrainFull += count(0); sum.terrainDrawn += count(level); }
            }
        return sum;
    }

    /// Changes whenever a chunk was attached or removed.
    std::size_t revision() const noexcept { return revision_; }
    /// Plants of all loaded chunks, only with LandscapeLook::instancedPlants.
    template <class Visit> void forEachInstances(Visit&& visit) const {
        for (const auto& chunk : resident_)
            for (const auto& instances : chunk.second.instances) visit(instances);
    }

    /// Whether the ground at a point is loaded and drawn.
    bool loadedAt(float x, float z) const {
        for (const auto& chunk : resident_) {
            const float width = world_.sizeX / float(params_.chunksPerSide), depth = world_.sizeZ / float(params_.chunksPerSide);
            const float left = float(chunk.first.x) * width - world_.sizeX * 0.5f, top = float(chunk.first.z) * depth - world_.sizeZ * 0.5f;
            if (x >= left && x < left + width && z >= top && z < top + depth) return true;
        }
        return false;
    }
    /// Every loaded chunk mesh with the values setup() got, to change its material later.
    template <class Visit> void forEachMesh(Visit&& visit) {
        for (auto& chunk : resident_) {
            auto* component = chunk.second.node->template find<fuhglgraphics::scene::MeshComponent>();
            if (!component) continue;
            for (std::size_t i = 0; i < chunk.second.meshes.size(); ++i)
                visit(component->meshes[i], chunk.second.meshes[i].kind, chunk.second.meshes[i].building);
        }
    }

    /// Whether a chunk is within `radius` of the player or of the place a free camera looks at.
    static bool inReach(const fuhglgraphics::procedural::GeneratedWorld& world, const fuhglgraphics::world::StreamParams& params,
                     fuhglgraphics::world::ChunkCoord coord, float radius, fuhgl::math::Vec3 focus,
                     const std::optional<fuhgl::math::Vec3>& view) {
        return fuhglgraphics::world::chunkDistance(world, params.chunksPerSide, coord, focus) <= radius ||
               (view && fuhglgraphics::world::chunkDistance(world, params.chunksPerSide, coord, *view) <= radius);
    }
    /// Chunks to load in this order: around the player, then around the view, each from near to far.
    static std::vector<fuhglgraphics::world::ChunkCoord> wanted(const fuhglgraphics::procedural::GeneratedWorld& world,
                                                                const fuhglgraphics::world::StreamParams& params,
                                                                fuhgl::math::Vec3 focus,
                                                                const std::optional<fuhgl::math::Vec3>& view) {
        auto list = fuhglgraphics::world::chunksInRadius(world, params.chunksPerSide, focus, params.loadRadius);
        if (view)
            for (auto coord : fuhglgraphics::world::chunksInRadius(world, params.chunksPerSide, *view, params.loadRadius))
                if (!inReach(world, params, coord, params.loadRadius, focus, std::nullopt)) list.push_back(coord);
        return list;
    }

    /// Chunk and LOD parameters of a scene, without a graphics context.
    static fuhglgraphics::world::StreamParams settings(const fuhglgraphics::procedural::GeneratedWorld& world, int chunksPerSide,
                                                       LandscapeLod lod = {}, bool instancedPlants = false) {
        fuhglgraphics::world::StreamParams params;
        params.chunksPerSide = std::clamp(chunksPerSide, 1, 32);
        // A two-chunk radius includes the physics safety ring, even when
        // standing at a corner. Hysteresis avoids constant reloads.
        const float side = std::max(world.sizeX, world.sizeZ) / params.chunksPerSide;
        params.loadRadius = 2.f * side;
        params.unloadRadius = 2.5f * side;
        params.terrainLods = std::clamp(lod.terrain, 1, 4);
        params.objectLods = std::clamp(lod.objects, 1, 3);
        params.instancedVegetation = instancedPlants;
        params.streamCities = true;
        params.includeBuildingInteriors = true;
        return params;
    }

private:
    struct LandscapeMesh {
        fuhgl::render::LodMesh lod;
        bool terrain = false;
        fuhglgraphics::world::ChunkMeshKind kind{};
        int building = -1;
    };
    struct Resident {
        fuhglgraphics::scene::Node* node = nullptr;
        std::deque<LandscapeMesh> meshes; ///< deque: the scene keeps their addresses
        std::vector<fuhglgraphics::world::ChunkInstances> instances;
    };
    std::optional<PreparedChunk> build(fuhglgraphics::world::ChunkCoord coord) const {
        PreparedChunk chunk;
        if (!prepareChunk(world_, params_, coord, chunk, &cityParts_)) return std::nullopt;
        if (look_.prepare) look_.prepare(chunk.render);
        return chunk;
    }
    bool attach(PreparedChunk&& chunk) {
        const auto coord = chunk.render.coord;
        auto [it, inserted] = resident_.try_emplace(coord);
        if (!inserted) return false;
        auto& resident = it->second;
        // Upload all buffers of every level before publishing scene + physics.
        for (const auto& entry : chunk.render.meshes) {
            if (entry.lods.empty()) { resident_.erase(it); return false; }
            std::vector<fuhgl::render::Mesh> levels(entry.lods.size());
            bool uploaded = true;
            for (std::size_t i = 0; i < levels.size() && uploaded; ++i) {
                levels[i].setMeshData(entry.lods[i]);
                uploaded = levels[i].vaoId() && levels[i].vertexCount() > 0;
            }
            resident.meshes.emplace_back();
            resident.meshes.back().kind = entry.kind;
            resident.meshes.back().building = entry.building;
            resident.meshes.back().terrain = entry.kind == fuhglgraphics::world::ChunkMeshKind::Terrain;
            if (!uploaded || !resident.meshes.back().lod.create(std::move(levels), entry.distances)) { resident_.erase(it); return false; }
        }
        resident.node = &parent_.createChild("chunk");
        auto& component = resident.node->attach<fuhglgraphics::scene::MeshComponent>();
        for (std::size_t i = 0; i < resident.meshes.size(); ++i) {
            auto& entry = component.addLodMesh(resident.meshes[i].lod);
            if (look_.setup) look_.setup(entry, chunk.render.meshes[i].kind, chunk.render.meshes[i].building);
        }
        resident.instances = std::move(chunk.render.instances);
        if (!collision_.activateChunk(coord, std::move(chunk.collision))) {
            parent_.removeChild(resident.node);
            resident_.erase(it);
            return false;
        }
        ++revision_;
        return true;
    }
    void unload(std::map<fuhglgraphics::world::ChunkCoord, Resident>::iterator it) {
        collision_.deactivateChunk(it->first);
        parent_.removeChild(it->second.node);
        resident_.erase(it);
        ++revision_;
    }

    const fuhglgraphics::procedural::GeneratedWorld& world_;
    fuhglgraphics::scene::Node& parent_;
    CollisionWorld& collision_;
    const LandscapeLook look_;
    std::size_t revision_ = 0;
    const fuhglgraphics::world::StreamParams params_;
    const std::map<fuhglgraphics::world::ChunkCoord, fuhglgraphics::world::CityChunkParts> cityParts_;
    std::map<fuhglgraphics::world::ChunkCoord, Resident> resident_;
    std::future<std::optional<PreparedChunk>> pending_;
};
} // namespace fuhgame::physics
