#include <fuhgame/runtime/play_session.hpp>
#include <fuhgame/physics/chunk_collision.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhglgraphics/world/streaming.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
namespace {
namespace stream = fuhglgraphics::world;
using fuhgl::math::Vec3;

bool fail(std::string& error, const std::string& message) { error = message; return false; }

struct Motion { float verticalVelocity = 0.f; bool grounded = true; };
} // namespace

bool findStreetSpawn(const fuhglgraphics::procedural::GeneratedWorld& world, const physics::CollisionWorld& collision,
                     const physics::CharacterController& controller, float originX, float originZ,
                     physics::CharacterState& state, Vec3& direction) {
    auto walkable = [&](float x, float z) {
        physics::TerrainSample sample;
        return collision.sampleTerrain(x, z, sample) && sample.normal.y >= 0.85f;
    };
    const bool hasRoads = world.roadDistanceAt(originX, originZ) < 1e8f;
    auto open = [&](float x, float z) { return (!hasRoads || world.roadDistanceAt(x, z) < 1.5f) && walkable(x, z); };
    for (int ring = 0; ring <= 80; ++ring) {
        for (int x = -ring; x <= ring; ++x) for (int z = -ring; z <= ring; ++z) {
            if (std::max(std::abs(x), std::abs(z)) != ring) continue;
            const float px = originX + float(x), pz = originZ + float(z);
            if (!open(px, pz)) continue;
            int best = -1;
            Vec3 heading{0, 0, -1};
            for (int index = 0; index < 16; ++index) {
                const float angle = float(index) * 3.14159265f / 8.f;
                const Vec3 candidate{std::sin(angle), 0.f, -std::cos(angle)};
                int run = 0;
                while (run < 8 && open(px + candidate.x * float(run + 1), pz + candidate.z * float(run + 1))) ++run;
                if (run > best) { best = run; heading = candidate; }
            }
            if (best >= 5 && controller.spawn(collision, px, pz, state)) { direction = heading; return true; }
        }
    }
    return false;
}

bool buildPlayWorld(const std::filesystem::path& root, const project::Manifest& manifest,
                    const project::LevelDocument& level, const std::vector<project::LevelPlacement>& placements,
                    fuhglgraphics::procedural::GeneratedWorld& output, std::string& error) {
    if (level.world) return project::generateLevelWorld(root, manifest, *level.world, output, error);
    double extent = 0;
    for (const auto& placement : placements)
        extent = std::max({extent, std::abs(placement.transform.translation[0]), std::abs(placement.transform.translation[2])});
    const float size = float(std::clamp(2.0 * (extent + 32.0), 64.0, 4096.0));
    return project::generateFlatWorld(size, output, error);
}

struct PlaySession::State {
    std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world;
    physics::CollisionWorld collision;
    stream::StreamParams params;
    std::map<stream::ChunkCoord, stream::CityChunkParts> cities;
    entity::Registry registry;
    fuhglgraphics::scene::Node graph{"play-root"};
    entity::SceneBindings bindings{registry};
    project::LevelInstance level;
    entity::Entity player;
    fuhglgraphics::scene::Node* playerNode = nullptr;
    physics::CharacterState spawn;
    Vec3 direction{0, 0, -1};
    std::uint64_t ticks = 0;
    double accumulator = 0;
    explicit State(std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> source)
        : world(std::move(source)), collision(*world) {}
};

PlaySession::PlaySession() = default;
PlaySession::~PlaySession() { stop(); }

void PlaySession::stop() {
    if (state_) {
        // Bindings reference nodes and the registry: release in reverse order.
        state_->registry.destroy(state_->level.root);
        state_->bindings.synchronize();
    }
    state_.reset();
    paused_ = false;
}

bool PlaySession::streamChunks(std::string& error) {
    auto& state = *state_;
    const auto feet = state.playerNode->translation;
    const float side = std::max(state.world->sizeX, state.world->sizeZ) / float(state.params.chunksPerSide);
    // Keep the chunk under the player and its neighbors (the collision safety ring).
    std::vector<stream::ChunkCoord> unload;
    for (int x = 0; x < state.params.chunksPerSide; ++x)
        for (int z = 0; z < state.params.chunksPerSide; ++z) {
            const stream::ChunkCoord coord{x, z};
            const float distance = stream::chunkDistance(*state.world, state.params.chunksPerSide, coord, feet);
            if (distance > 2.5f * side && state.collision.isChunkActive(coord)) unload.push_back(coord);
        }
    for (auto coord : unload) state.collision.deactivateChunk(coord);
    for (auto coord : stream::chunksInRadius(*state.world, state.params.chunksPerSide, feet, 1.5f * side)) {
        if (state.collision.isChunkActive(coord)) continue;
        physics::PreparedChunk chunk;
        if (!physics::prepareChunk(*state.world, state.params, coord, chunk, &state.cities) ||
            !state.collision.activateChunk(coord, std::move(chunk.collision)))
            return fail(error, "Cannot prepare collision chunk");
    }
    return true;
}

bool PlaySession::start(const std::filesystem::path& root, const project::Manifest& manifest,
                        const project::LevelDocument& level, const project::LevelGenerators& generators,
                        std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world, std::string& error) {
    stop();
    std::vector<project::LevelPlacement> placements;
    if (!project::resolveLevel(level, manifest, generators, placements, error)) return false;
    if (!world) {
        if (level.world) return fail(error, "The level world has not been generated");
        auto flat = std::make_shared<fuhglgraphics::procedural::GeneratedWorld>();
        if (!buildPlayWorld(root, manifest, level, placements, *flat, error)) return false;
        world = std::move(flat);
    }
    auto state = std::make_unique<State>(std::move(world));
    project::ComponentSchemas schemas;
    project::SceneComponentFactories factories;
    fuhglgraphics::assets::AssetDatabase database;
    if (!project::registerSceneTransform(schemas, factories, error) ||
        !project::instantiateLevel(level, manifest, generators, schemas, root, database, factories,
                                   state->bindings, state->graph, state->level, error)) return false;
    float originX = 0.f, originZ = 0.f;
    for (const auto& placement : placements)
        if (placement.id == "spawn") {
            originX = float(placement.transform.translation[0]);
            originZ = float(placement.transform.translation[2]);
        }
    state->params.chunksPerSide = std::clamp(int(std::ceil(std::max(state->world->sizeX, state->world->sizeZ) / 128.f)), 2, 16);
    state->params.terrainLods = state->params.objectLods = 1;
    state->params.streamCities = true;
    if (!state->collision.configureChunks(state->params.chunksPerSide)) return fail(error, "Cannot configure collision chunks");
    state->cities = stream::prepareCityChunks(*state->world, state->params);
    // The player node lives in the session graph and goes away with the session.
    auto& node = state->graph.createChild("player");
    node.translation = {originX, state->world->heightAt(originX, originZ), originZ};
    state->playerNode = &node;
    state_ = std::move(state);
    if (!streamChunks(error) ||
        !findStreetSpawn(*state_->world, state_->collision, controller_, originX, originZ, state_->spawn, state_->direction)) {
        if (error.empty()) error = "No walkable spawn near the spawn point";
        stop();
        return false;
    }
    state_->player = state_->registry.create();
    node.translation = state_->spawn.feet;
    if (!state_->bindings.bind(state_->player, node) || !state_->registry.emplace<Motion>(state_->player, Motion{}) ||
        !streamChunks(error)) {
        if (error.empty()) error = "Cannot create the player entity";
        stop();
        return false;
    }
    return true;
}

bool PlaySession::step(double seconds, const PlayInput& input, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    if (!(seconds >= 1.0 / 240.0 && seconds <= 0.1)) return fail(error, "Tick must be 1/240 .. 0.1 s");
    auto& state = *state_;
    auto* motion = state.registry.get<Motion>(state.player);
    if (!motion) return fail(error, "Player entity is gone");
    physics::CharacterState character{state.playerNode->translation, motion->verticalVelocity, motion->grounded};
    if (!controller_.step(state.collision, character, input.move, input.jump, static_cast<float>(seconds)))
        return fail(error, "Character step failed");
    motion->verticalVelocity = character.verticalVelocity;
    motion->grounded = character.grounded;
    const entity::LocalPose pose{character.feet, state.playerNode->rotation, state.playerNode->scale};
    if (!state.bindings.applyPose(state.player, pose, pose, 1.f) || !state.bindings.synchronize())
        return fail(error, "Cannot apply the player pose");
    ++state.ticks;
    return streamChunks(error);
}

bool PlaySession::update(double seconds, const PlayInput& input, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    if (paused_) return true;
    state_->accumulator = std::min(state_->accumulator + std::max(0.0, seconds), 8 * fixedStep);
    bool jump = input.jump;
    while (state_->accumulator >= fixedStep) {
        state_->accumulator -= fixedStep;
        if (!step(fixedStep, {input.move, jump}, error)) return false;
        jump = false;
    }
    return true;
}

std::uint64_t PlaySession::ticks() const noexcept { return state_ ? state_->ticks : 0; }
Vec3 PlaySession::playerFeet() const noexcept { return state_ ? state_->playerNode->translation : Vec3{}; }
Vec3 PlaySession::spawnFeet() const noexcept { return state_ ? state_->spawn.feet : Vec3{}; }
Vec3 PlaySession::spawnDirection() const noexcept { return state_ ? state_->direction : Vec3{0, 0, -1}; }
bool PlaySession::grounded() const noexcept {
    if (!state_) return false;
    const auto* motion = state_->registry.get<Motion>(state_->player);
    return motion && motion->grounded;
}
std::size_t PlaySession::activeChunks() const noexcept { return state_ ? state_->collision.activeChunkCount() : 0; }
std::size_t PlaySession::placementCount() const noexcept { return state_ ? state_->level.placements.size() : 0; }
std::size_t PlaySession::entityCount() const noexcept { return state_ ? state_->registry.size() : 0; }
const fuhglgraphics::scene::Node* PlaySession::scene() const noexcept { return state_ ? &state_->graph : nullptr; }
const physics::CollisionWorld* PlaySession::collision() const noexcept { return state_ ? &state_->collision : nullptr; }

} // namespace fuhgame::runtime
