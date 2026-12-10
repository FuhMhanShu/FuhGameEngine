#pragma once

#include <fuhgame/physics/chunk_collision.hpp>
#include <fuhgame/physics/collision_world.hpp>
#include <fuhglgraphics/scene/scene.hpp>

#include <chrono>
#include <deque>
#include <future>
#include <map>
#include <optional>

namespace walk_world {
namespace stream = fuhglgraphics::world;
namespace scene = fuhglgraphics::scene;
using fuhgame::physics::PreparedChunk;

/// Minimal forward-renderer adapter: one CPU job in flight, one complete
/// chunk upload per frame. No GL calls on the worker. Render mesh addresses
/// remain stable until their scene node and collider have been removed.
class StreamedScene {
public:
    StreamedScene(const fuhglgraphics::procedural::GeneratedWorld& world,
                  scene::Node& parent, fuhgame::physics::CollisionWorld& collision)
        : world_(world), parent_(parent), collision_(collision), params_(settings(world)),
          cityParts_(stream::prepareCityChunks(world, params_)) {}
    ~StreamedScene() {
        // Join before releasing references used by the CPU worker.
        if (pending_.valid()) pending_.wait();
        while (!resident_.empty()) unload(resident_.begin());
    }
    StreamedScene(const StreamedScene&) = delete;
    StreamedScene& operator=(const StreamedScene&) = delete;

    bool preload(fuhgl::math::Vec3 focus) {
        if (!collision_.configureChunks(params_.chunksPerSide)) return false;
        for (auto coord : stream::chunksInRadius(world_, params_.chunksPerSide, focus, params_.loadRadius)) {
            auto chunk = build(coord);
            if (!chunk || !attach(std::move(*chunk))) return false;
        }
        return true;
    }

    bool update(fuhgl::math::Vec3 focus) {
        for (auto it = resident_.begin(); it != resident_.end();) {
            if (stream::chunkDistance(world_, params_.chunksPerSide, it->first, focus) > params_.unloadRadius)
                unload(it++);
            else ++it;
        }
        if (pending_.valid()) {
            if (pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
            auto chunk = pending_.get();
            if (!chunk) return false;
            if (stream::chunkDistance(world_, params_.chunksPerSide, chunk->render.coord, focus) <= params_.loadRadius &&
                !attach(std::move(*chunk))) return false;
        }
        for (auto coord : stream::chunksInRadius(world_, params_.chunksPerSide, focus, params_.loadRadius)) {
            if (resident_.count(coord)) continue;
            pending_ = std::async(std::launch::async, [this, coord] { return build(coord); });
            break;
        }
        return true;
    }

private:
    struct Resident {
        scene::Node* node = nullptr;
        std::deque<fuhgl::render::Mesh> meshes;
    };
    static stream::StreamParams settings(const fuhglgraphics::procedural::GeneratedWorld& world) {
        stream::StreamParams params;
        params.chunksPerSide = 8;
        // A two-chunk radius includes the physics safety ring, even when
        // standing at a corner. Hysteresis avoids constant reloads.
        const float side = std::max(world.sizeX, world.sizeZ) / params.chunksPerSide;
        params.loadRadius = 2.f * side;
        params.unloadRadius = 2.5f * side;
        params.terrainLods = params.objectLods = 1;
        params.streamCities = true;
        params.includeBuildingInteriors = true;
        return params;
    }
    std::optional<PreparedChunk> build(stream::ChunkCoord coord) const {
        PreparedChunk chunk;
        if (!fuhgame::physics::prepareChunk(world_, params_, coord, chunk, &cityParts_)) return std::nullopt;
        return chunk;
    }
    bool attach(PreparedChunk&& chunk) {
        const auto coord = chunk.render.coord;
        auto [it, inserted] = resident_.try_emplace(coord);
        if (!inserted) return false;
        auto& resident = it->second;
        // Upload all the LOD0 buffers before publishing scene + physics.
        for (const auto& entry : chunk.render.meshes) {
            if (entry.lods.empty()) { resident_.erase(it); return false; }
            resident.meshes.emplace_back();
            auto& mesh = resident.meshes.back();
            mesh.setMeshData(entry.lods.front());
            if (!mesh.vaoId() || mesh.vertexCount() <= 0) { resident_.erase(it); return false; }
        }
        resident.node = &parent_.createChild("chunk");
        auto& component = resident.node->attach<scene::MeshComponent>();
        for (auto& mesh : resident.meshes) component.addMesh(&mesh);
        if (!collision_.activateChunk(coord, std::move(chunk.collision))) {
            parent_.removeChild(resident.node);
            resident_.erase(it);
            return false;
        }
        return true;
    }
    void unload(std::map<stream::ChunkCoord, Resident>::iterator it) {
        collision_.deactivateChunk(it->first);
        parent_.removeChild(it->second.node);
        resident_.erase(it);
    }

    const fuhglgraphics::procedural::GeneratedWorld& world_;
    scene::Node& parent_;
    fuhgame::physics::CollisionWorld& collision_;
    const stream::StreamParams params_;
    const std::map<stream::ChunkCoord, stream::CityChunkParts> cityParts_;
    std::map<stream::ChunkCoord, Resident> resident_;
    std::future<std::optional<PreparedChunk>> pending_;
};
} // namespace walk_world
