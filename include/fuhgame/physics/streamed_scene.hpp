#pragma once

#include <fuhgame/physics/chunk_collision.hpp>
#include <fuhgame/physics/collision_world.hpp>
#include <fuhglgraphics/scene/scene.hpp>

#include <algorithm>
#include <chrono>
#include <deque>
#include <future>
#include <map>
#include <optional>

namespace fuhgame::physics {

/// Minimal forward-renderer adapter shared by the walk-world example and the
/// project player: one CPU job in flight, one complete chunk upload per frame.
/// No GL calls on the worker. Render mesh addresses remain stable until their
/// scene node and collider have been removed. Call on the GL thread.
class StreamedScene {
public:
    StreamedScene(const fuhglgraphics::procedural::GeneratedWorld& world,
                  fuhglgraphics::scene::Node& parent, CollisionWorld& collision, int chunksPerSide = 8)
        : world_(world), parent_(parent), collision_(collision), params_(settings(world, chunksPerSide)),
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
    /// player was put somewhere else by loading a save game).
    bool ensure(fuhgl::math::Vec3 focus) {
        if (pending_.valid()) {
            auto chunk = pending_.get();
            if (!chunk) return false;
            if (!resident_.count(chunk->render.coord) && !attach(std::move(*chunk))) return false;
        }
        for (auto coord : fuhglgraphics::world::chunksInRadius(world_, params_.chunksPerSide, focus, params_.loadRadius)) {
            if (resident_.count(coord)) continue;
            auto chunk = build(coord);
            if (!chunk || !attach(std::move(*chunk))) return false;
        }
        return true;
    }

    bool update(fuhgl::math::Vec3 focus) {
        for (auto it = resident_.begin(); it != resident_.end();) {
            if (fuhglgraphics::world::chunkDistance(world_, params_.chunksPerSide, it->first, focus) > params_.unloadRadius)
                unload(it++);
            else ++it;
        }
        if (pending_.valid()) {
            if (pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
            auto chunk = pending_.get();
            if (!chunk) return false;
            if (fuhglgraphics::world::chunkDistance(world_, params_.chunksPerSide, chunk->render.coord, focus) <= params_.loadRadius &&
                !attach(std::move(*chunk))) return false;
        }
        for (auto coord : fuhglgraphics::world::chunksInRadius(world_, params_.chunksPerSide, focus, params_.loadRadius)) {
            if (resident_.count(coord)) continue;
            pending_ = std::async(std::launch::async, [this, coord] { return build(coord); });
            break;
        }
        return true;
    }

private:
    struct Resident {
        fuhglgraphics::scene::Node* node = nullptr;
        std::deque<fuhgl::render::Mesh> meshes;
    };
    static fuhglgraphics::world::StreamParams settings(const fuhglgraphics::procedural::GeneratedWorld& world, int chunksPerSide) {
        fuhglgraphics::world::StreamParams params;
        params.chunksPerSide = std::clamp(chunksPerSide, 1, 32);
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
    std::optional<PreparedChunk> build(fuhglgraphics::world::ChunkCoord coord) const {
        PreparedChunk chunk;
        if (!prepareChunk(world_, params_, coord, chunk, &cityParts_)) return std::nullopt;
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
        auto& component = resident.node->attach<fuhglgraphics::scene::MeshComponent>();
        for (auto& mesh : resident.meshes) component.addMesh(&mesh);
        if (!collision_.activateChunk(coord, std::move(chunk.collision))) {
            parent_.removeChild(resident.node);
            resident_.erase(it);
            return false;
        }
        return true;
    }
    void unload(std::map<fuhglgraphics::world::ChunkCoord, Resident>::iterator it) {
        collision_.deactivateChunk(it->first);
        parent_.removeChild(it->second.node);
        resident_.erase(it);
    }

    const fuhglgraphics::procedural::GeneratedWorld& world_;
    fuhglgraphics::scene::Node& parent_;
    CollisionWorld& collision_;
    const fuhglgraphics::world::StreamParams params_;
    const std::map<fuhglgraphics::world::ChunkCoord, fuhglgraphics::world::CityChunkParts> cityParts_;
    std::map<fuhglgraphics::world::ChunkCoord, Resident> resident_;
    std::future<std::optional<PreparedChunk>> pending_;
};
} // namespace fuhgame::physics
