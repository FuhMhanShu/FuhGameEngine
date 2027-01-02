#include <fuhgame/runtime/siting.hpp>
#include <fuhgame/runtime/scenery_ground.hpp>
#include <fuhgame/runtime/spawn.hpp>
#include <fuhgame/runtime/play_session.hpp>
#include <fuhgame/runtime/quest_native_adapter.hpp>
#include <fuhgame/runtime/condition_native_adapter.hpp>
#include <fuhgame/physics/chunk_collision.hpp>
#include <fuhgame/project/field_mesh.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhglgraphics/world/streaming.hpp>

#include <algorithm>
#include <exception>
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
                     physics::CharacterState& state, Vec3& direction, const SpawnAccept& accept) {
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
            physics::CharacterState candidate;
            if (best >= 5 && controller.spawn(collision, px, pz, candidate) && (!accept || accept(candidate))) {
                state = candidate; direction = heading; return true;
            }
        }
    }
    return hasRoads && findOpenSpawn(collision, controller, originX, originZ, state, accept); // far from every street
}

bool findOpenSpawn(const physics::CollisionWorld& collision, const physics::CharacterController& controller,
                   float originX, float originZ, physics::CharacterState& state, const SpawnAccept& accept) {
    for (int ring = 0; ring <= 80; ++ring)
        for (int x = -ring; x <= ring; ++x) for (int z = -ring; z <= ring; ++z) {
            if (std::max(std::abs(x), std::abs(z)) != ring) continue;
            physics::TerrainSample ground;
            physics::CharacterState candidate;
            if (!collision.sampleTerrain(originX + float(x), originZ + float(z), ground) || ground.normal.y < 0.7f ||
                !controller.spawn(collision, originX + float(x), originZ + float(z), candidate) || (accept && !accept(candidate))) continue;
            state = candidate;
            return true;
        }
    return false;
}

bool buildPlayWorld(const std::filesystem::path& root, const project::Manifest& manifest,
                    const project::LevelDocument& level, const std::vector<project::LevelPlacement>& placements,
                    fuhglgraphics::procedural::GeneratedWorld& output, std::string& error) {
    if (level.world && level.world->kind == project::LevelWorldKind::Geo)
    {
        if (!project::generateLevelWorld(root, manifest, *level.world, output, error)) return false;
        if (level.world->landscape) {
            std::vector<fuhgl::math::Vec3> places;
            for (const auto& placement : placements) {
                const auto& at = placement.transform.translation;
                places.push_back({float(at[0]), float(at[1]), float(at[2])});
            }
            project::clearLandscape(output, places, float(level.world->landscape->clearRadius));
            project::clearLandscape(output, project::farmedPlaces(*level.world->landscape), 5.f);
        }
        return true;
    }
    double extent = 0;
    if (level.world) {
        // The dungeon grid spans gridWidth x gridDepth cells around the origin.
        const auto& d = level.world->dungeon;
        extent = d.cellSize * std::max(d.gridWidth, d.gridDepth);
    }
    for (const auto& placement : placements)
        extent = std::max({extent, std::abs(placement.transform.translation[0]), std::abs(placement.transform.translation[2])});
    const float size = float(std::clamp(2.0 * (extent + 32.0), 64.0, 4096.0));
    return project::generateFlatWorld(size, output, error);
}

bool buildDungeonCollision(const project::LevelDungeonContent& content, physics::CollisionWorld& collision,
                           std::string& error) {
    physics::TriangleBvh architecture;
    if (!collision.configureChunks(1) ||
        !physics::buildMeshCollision({&content.level.floors, &content.level.walls, &content.level.trim}, architecture) ||
        !collision.activateChunk({0, 0}, std::move(architecture)))
        return fail(error, "Cannot build the dungeon collision");
    for (const auto& prop : content.props) {
        if (prop.door) continue; // portals stay passable
        const physics::StaticBox box{{prop.footprint.minimum, prop.footprint.maximum}};
        if (box.bounds.valid() && !collision.addBox(box)) return fail(error, "Cannot add a dungeon prop collider");
    }
    return true;
}

bool findDungeonSpawn(const project::LevelDungeonContent& content, const physics::CollisionWorld& collision,
                      const physics::CharacterController& controller, float x, float z, bool useOrigin,
                      physics::CharacterState& state, Vec3& direction, const SpawnAccept& accept) {
    const auto& dungeon = content.level;
    direction = {0, 0, -1};
    if (!useOrigin && dungeon.entrance < dungeon.rooms.size()) {
        const auto& room = dungeon.rooms[dungeon.entrance];
        x = room.center.x; z = room.center.z;
        if (!room.portals.empty() && room.portals.front() < dungeon.portals.size()) {
            const auto& portal = dungeon.portals[room.portals.front()];
            const Vec3 toward{portal.position.x - x, 0.f, portal.position.z - z};
            if (fuhgl::math::length(toward) > 1e-3f) direction = fuhgl::math::normalize(toward);
        }
    }
    for (int ring = 0; ring <= 12; ++ring)
        for (int i = -ring; i <= ring; ++i) for (int j = -ring; j <= ring; ++j)
            if (std::max(std::abs(i), std::abs(j)) == ring &&
                controller.spawn(collision, x + 0.5f * float(i), z + 0.5f * float(j), state) &&
                (!accept || accept(state))) {
                // Face open space: keep the portal direction when it is free, else turn
                // in 45 degree steps toward the direction with the most room ahead.
                const Vec3 eye = state.feet + Vec3{0.f, 0.9f, 0.f};
                const float reach = 3.f;
                auto freeDistance = [&](Vec3 dir) {
                    float free = reach;
                    physics::RayHit hit;
                    if (collision.raycastMeshes(eye, eye + dir * reach, hit, physics::allLayers))
                        free = std::min(free, fuhgl::math::length(Vec3{hit.position.x - eye.x, 0.f, hit.position.z - eye.z}));
                    if (collision.raycast(eye, eye + dir * reach, hit, physics::allLayers))
                        free = std::min(free, fuhgl::math::length(Vec3{hit.position.x - eye.x, 0.f, hit.position.z - eye.z}));
                    return free;
                };
                Vec3 best = direction;
                float bestFree = freeDistance(direction);
                for (int step = 1; step < 8 && bestFree < reach; ++step) {
                    const float angle = 0.785398f * float(step);
                    const float c = std::cos(angle), s = std::sin(angle);
                    const Vec3 dir{direction.x * c - direction.z * s, 0.f, direction.x * s + direction.z * c};
                    const float free = freeDistance(dir);
                    if (free > bestFree + 0.01f) { best = dir; bestFree = free; }
                }
                direction = best;
                return true;
            }
    return false;
}

bool DungeonDoors::build(const project::LevelDungeonContent& content, physics::CollisionWorld& collision, std::string& error) {
    doors_.clear();
    const auto& level = content.level;
    for (std::size_t i = 0; i < level.portals.size(); ++i) {
        const auto& portal = level.portals[i];
        if (portal.door < 0) continue;
        // content.props drops cleared rooms' props but keeps every door: find it by pose.
        const auto& placement = level.props[static_cast<std::size_t>(portal.door)];
        std::size_t prop = content.props.size();
        for (std::size_t p = 0; p < content.props.size(); ++p)
            if (content.props[p].door && content.props[p].position.x == placement.position.x &&
                content.props[p].position.z == placement.position.z) { prop = p; break; }
        if (prop == content.props.size()) continue;
        Door door;
        door.prop = prop;
        door.position = placement.position;
        door.yaw = placement.yaw;
        // Box over the opening: the full portal width across, at least 0.3 thick.
        const Vec3 along = fuhgl::math::normalize(Vec3{portal.direction.x, 0.f, portal.direction.z});
        const Vec3 lateral{-along.z, 0.f, along.x};
        const float half = portal.width * 0.5f, thick = 0.15f;
        const Vec3 a = lateral * half + along * thick, b = lateral * half - along * thick;
        const Vec3 extent{std::max(std::abs(a.x), std::abs(b.x)), 0.f, std::max(std::abs(a.z), std::abs(b.z))};
        door.bounds = {{door.position.x - extent.x, door.position.y, door.position.z - extent.z},
                       {door.position.x + extent.x, door.position.y + portal.height, door.position.z + extent.z}};
        door.slide = lateral * portal.width;
        door.box = collision.boxes().size();
        if (!collision.addBox({door.bounds})) return fail(error, "Cannot add a door collider");
        doors_.push_back(door);
    }
    return true;
}

std::size_t DungeonDoors::openCount() const noexcept {
    return static_cast<std::size_t>(std::count_if(doors_.begin(), doors_.end(), [](const Door& d) { return d.open; }));
}

Vec3 DungeonDoors::position(std::size_t index) const noexcept {
    if (index >= doors_.size()) return {};
    const auto& door = doors_[index];
    return door.position + door.slide * door.openness;
}

fuhgl::math::Mat4 DungeonDoors::model(std::size_t index) const noexcept {
    if (index >= doors_.size()) return {};
    return fuhgl::math::translate(position(index)) * fuhgl::math::rotateY(doors_[index].yaw);
}

int DungeonDoors::nearest(Vec3 feet) const noexcept {
    int best = -1;
    float bestDistance = reach;
    for (std::size_t i = 0; i < doors_.size(); ++i) {
        const auto& b = doors_[i].bounds;
        const float dx = std::max({b.minimum.x - feet.x, 0.f, feet.x - b.maximum.x});
        const float dz = std::max({b.minimum.z - feet.z, 0.f, feet.z - b.maximum.z});
        const float distance = std::sqrt(dx * dx + dz * dz);
        if (distance <= bestDistance && feet.y < b.maximum.y && feet.y + 0.5f > b.minimum.y) {
            bestDistance = distance; best = static_cast<int>(i);
        }
    }
    return best;
}

bool DungeonDoors::toggleNear(Vec3 feet, float radius, float height, physics::CollisionWorld& collision) noexcept {
    return toggleNear(feet, radius, height, collision, Occupancy{});
}

bool DungeonDoors::toggleNear(Vec3 feet, float radius, float height, physics::CollisionWorld& collision,
                              const Occupancy& occupied) {
    const int index = nearest(feet);
    if (index < 0) return false;
    auto& door = doors_[static_cast<std::size_t>(index)];
    if (door.open) {
        const auto& b = door.bounds;
        const bool blocked = feet.x + radius > b.minimum.x && feet.x - radius < b.maximum.x &&
                             feet.z + radius > b.minimum.z && feet.z - radius < b.maximum.z &&
                             feet.y < b.maximum.y && feet.y + height > b.minimum.y;
        if (blocked || (occupied && occupied(b))) return false;
    }
    // Closing collides at once; opening releases the box when fully open (advance).
    if (door.open && !collision.setBoxLayer(door.box, physics::staticLayer)) return false;
    door.open = !door.open;
    return true;
}

bool DungeonDoors::setOpen(std::size_t index, bool open, physics::CollisionWorld& collision) noexcept {
    if (index >= doors_.size()) return false;
    auto& door = doors_[index];
    door.open = open;
    door.openness = open ? 1.f : 0.f;
    return collision.setBoxLayer(door.box, open ? 0 : physics::staticLayer);
}

bool DungeonDoors::advance(float seconds, physics::CollisionWorld& collision) noexcept {
    bool moved = false;
    const float delta = std::max(0.f, seconds) / slideSeconds;
    for (auto& door : doors_) {
        const float target = door.open ? 1.f : 0.f;
        if (door.openness == target) continue;
        door.openness = door.open ? std::min(1.f, door.openness + delta) : std::max(0.f, door.openness - delta);
        if (door.open && door.openness == 1.f) collision.setBoxLayer(door.box, 0);
        moved = true;
    }
    return moved;
}

struct PlaySession::State {
    std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world;
    std::shared_ptr<const project::LevelDungeonContent> dungeon;
    physics::CollisionWorld collision;
    DungeonDoors doors;
    stream::StreamParams params;
    std::map<stream::ChunkCoord, stream::CityChunkParts> cities;
    entity::Registry registry;
    project::NativeModuleRun nativeModules;
    fuhglgraphics::scene::Node graph{"play-root"};
    entity::SceneBindings bindings{registry};
    project::LevelInstance level;
    std::vector<project::PlacedPeriodProp> props;
    PlayObjects objects;
    project::AudioDefinition audioDefinition; ///< before `audio`, which refers to it
    PlayAudio audio;
    GameLogic logic;
    NpcAgents npcs;
    ModuleScene moduleScene;
    SolidProps solidProps;
    ModuleAnchors moduleAnchors;
    std::map<std::string, bool> moduleSites; // which of them came from `Site`s
    std::vector<Vec3> spawnAreas; ///< outdoors: placements where a native module may spawn NPCs
    ModuleScene::Blueprint blueprint; ///< NPC settings of a prefab, from a level with only this prefab
    std::vector<project::PlacedNpc> placedNpcs; ///< built once the collision around them exists
    std::map<std::string, Vec3> anchors; ///< placement ID -> level position (teleport targets)
    std::map<std::string, float> anchorTurns; ///< degrees around the vertical axis
    std::vector<std::pair<std::string, std::size_t>> propBoxes; ///< placement, static box (hidden props stop colliding)
    std::string projectId, levelId, fingerprint; ///< what a save game of this run belongs to
    std::filesystem::path projectRoot; ///< for loading sound/effect assets at runtime
    const project::Manifest* manifest = nullptr; ///< borrowed from the host
    void refreshHidden() {
        for (const auto& box : propBoxes) collision.setBoxLayer(box.second, logic.hidden(box.first) ? 0 : physics::staticLayer);
    }
    entity::Entity player;
    fuhglgraphics::scene::Node* playerNode = nullptr;
    physics::CharacterState spawn;
    Vec3 direction{0, 0, -1};
    std::map<std::string, std::shared_ptr<const project::ModelMesh>> markedModels; ///< asked for once; null = no marks
    std::uint64_t ticks = 0;
    double accumulator = 0;
    explicit State(std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> source)
        : world(std::move(source)), collision(*world) {}
};

PlaySession::PlaySession() = default;
PlaySession::PlaySession(project::NativeModuleCatalog modules) : modules_(std::move(modules)), meshes_(modules_) {}
PlaySession::~PlaySession() { stop(); }

void PlaySession::setGame(std::shared_ptr<const project::GameDefinition> game) {
    questHost_ = QuestHost{};
    questProject_.reset();
    game_ = std::move(game);
    queryLevels_.clear();
    gameState_ = GameState{};
    if (game_) gameState_.reset(*game_);
}

const std::string& PlaySession::levelId() const noexcept {
    static const std::string none;
    return state_ ? state_->levelId : none;
}

void PlaySession::stop() {
    stopLevel();
    questHost_ = QuestHost{};
    questProject_.reset();
}

void PlaySession::stopLevel() {
    modelMarks_.clear(), anchoredEffects_.clear();
    effects_.clearRecipes(); // notify adapters before releasing level state
    effectSounds_.setAudio(nullptr); // it belongs to the level state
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
    if (state.dungeon) return true; // one resident collider covers the dungeon
    const auto feet = state.playerNode->translation;
    const float side = std::max(state.world->sizeX, state.world->sizeZ) / float(state.params.chunksPerSide);
    // Keep the chunk under the player and its neighbors (the collision safety ring).
    // Spawned NPCs walk between the placements, wherever the player is.
    const auto needed = [&](stream::ChunkCoord coord) {
        return std::any_of(state.spawnAreas.begin(), state.spawnAreas.end(), [&](Vec3 at) {
            return stream::chunkDistance(*state.world, state.params.chunksPerSide, coord, at) <= 0.5f * side;
        });
    };
    std::vector<stream::ChunkCoord> unload;
    for (int x = 0; x < state.params.chunksPerSide; ++x)
        for (int z = 0; z < state.params.chunksPerSide; ++z) {
            const stream::ChunkCoord coord{x, z};
            const float distance = stream::chunkDistance(*state.world, state.params.chunksPerSide, coord, feet);
            if (distance > 2.5f * side && state.collision.isChunkActive(coord) && !needed(coord)) unload.push_back(coord);
        }
    for (auto coord : unload) state.collision.deactivateChunk(coord);
    auto load = stream::chunksInRadius(*state.world, state.params.chunksPerSide, feet, 1.5f * side);
    for (const auto& at : state.spawnAreas)
        for (auto coord : stream::chunksInRadius(*state.world, state.params.chunksPerSide, at, 0.5f * side)) load.push_back(coord);
    for (auto coord : load) {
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
    return start(root, manifest, level, generators, std::move(world), nullptr, error);
}

bool PlaySession::start(const std::filesystem::path& root, const project::Manifest& manifest,
                        const project::LevelDocument& level, const project::LevelGenerators& generators,
                        std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world,
                        std::shared_ptr<const project::LevelDungeonContent> dungeon, std::string& error) {
    // Keep the validated catalog and instance IDs across level launches.
    const auto projectKey = std::make_pair(root.lexically_normal(), manifest.projectId);
    if (!questProject_ || *questProject_ != projectKey) {
        project::QuestCatalog catalog;
        const bool hasQuests = std::any_of(manifest.assets.begin(), manifest.assets.end(), [](const auto& asset) {
            return project::isQuestPath(asset.path);
        });
        if (hasQuests && !game_) { stop(); return fail(error, "Quest assets require setGame before play"); }
        project::QuestNodeRegistry questNodes;
        ConditionRegistry predicates;
        std::vector<FactAddress> nativeDependencies;
        std::vector<project::NarrativeFactDefinition> narrativeDefinitions;
        std::map<std::string, project::NativeQuestStrategy> strategies;
        QuestActionHost actions;
        if ((hasQuests && (!modules_.questNodes(manifest, questNodes, error) ||
                           !project::loadQuestCatalog(root, manifest, catalog, error, questNodes))) ||
            !modules_.worldFactDependencies(manifest, nativeDependencies, error) ||
            !modules_.narrativeFacts(manifest, narrativeDefinitions, error) ||
            !buildConditionRegistry(modules_, manifest, predicates, error) ||
            !modules_.questStrategies(manifest, strategies, error)) { stop(); return false; }
        if (questCatalogActs(catalog)) { // level targets are checked against the whole game
            project::GameProject project;
            if (!project::loadGameProject(root, manifest, project, error, questNodes)) { stop(); return false; }
            actions.setProject(std::move(project));
        }
        if (!questHost_.configure(catalog, manifest, error, questNodes, narrativeDefinitions, predicates,
                                  actions.binder(modules_, manifest), questStrategies(strategies)) ||
            !questHost_.setFactDependencies("native-modules", nativeDependencies, error)) { stop(); return false; }
        questActions_ = std::move(actions);
        questProject_ = projectKey;
    }
    relaunch_ = {};
    if (!launch(root, manifest, level, generators, std::move(world), std::move(dungeon), error)) { stop(); return false; }
    // Keep existing callers with synthetic, VFX-free manifests compatible.
    if (std::any_of(manifest.assets.begin(), manifest.assets.end(), [](const auto& asset) {
            return project::isEffectPath(asset.path);
        }) && !(useImportedEffectCache_ ? effects_.loadImportedCatalog(root, manifest, error) :
                                         effects_.loadCatalog(root, manifest, error, effectAssets_))) {
        stop();
        return false;
    }
    effects_.setSink(&effectSounds_);
    effectSounds_.setAudio(&state_->audio);
    std::string resumeError; // keepLevels: a kept rule state of this level goes on
    if (state_->logic.resumeLevel(state_->levelId, resumeError)) state_->refreshHidden();
    else if (!resumeError.empty()) { stop(); return fail(error, "Cannot resume level " + level.id + ": " + resumeError); }
    if (state_->nativeModules.active()) {
        state_->registry.emplace<CurrentLevel>(state_->registry.create(), CurrentLevel{level.id, state_->dungeon != nullptr, arrivedAt_});
        if (game_ && !state_->nativeModules.load(state_->registry, gameState_.modules, error)) { stop(); return false; }
    }
    if (!state_->nativeModules.refresh(state_->registry, error)) { stop(); return false; }
    if (state_->nativeModules.active())
        relaunch_ = [this, root, &manifest, level, generators, world = state_->dungeon ? nullptr : level.world ? state_->world : nullptr,
                     dungeon = state_->dungeon](std::string& reason) { return start(root, manifest, level, generators, world, dungeon, reason); };
    return true;
}

bool PlaySession::launch(const std::filesystem::path& root, const project::Manifest& manifest,
                         const project::LevelDocument& levelSource, const project::LevelGenerators& generators,
                         std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world,
                         std::shared_ptr<const project::LevelDungeonContent> dungeon, std::string& error) {
    stopLevel();
    levelLoad_.reset();
    const std::string startAt = std::move(startPlacement_);
    startPlacement_.clear();
    arrivedAt_ = startAt;
    project::LevelDocument withSpawns;
    if (dungeon && !dungeon->spawns.empty()) { // spawn-rule placements become real instances
        withSpawns = levelSource;
        if (!project::appendDungeonSpawns(withSpawns, *dungeon, error)) return false;
    }
    const bool settles = levelSource.world && levelSource.world->landscape && levelSource.world->landscape->settle > 0 && world;
    if (settles) {
        withSpawns = levelSource;
        project::settlePlacements(withSpawns, *world);
    }
    const project::LevelDocument& level = settles || (dungeon && !dungeon->spawns.empty()) ? withSpawns : levelSource;
    std::vector<project::LevelPlacement> placements;
    if (!project::resolveLevel(level, manifest, generators, placements, error)) return false;
    const bool isDungeon = level.world && level.world->kind == project::LevelWorldKind::Dungeon;
    if (isDungeon != static_cast<bool>(dungeon)) return fail(error, "The dungeon does not match the level world");
    if (isDungeon) world = nullptr; // flat ground under the dungeon floors
    if (!world) {
        if (level.world && !isDungeon) return fail(error, "The level world has not been generated");
        auto flat = std::make_shared<fuhglgraphics::procedural::GeneratedWorld>();
        if (!buildPlayWorld(root, manifest, level, placements, *flat, error)) return false;
        world = std::move(flat);
    }
    auto state = std::make_unique<State>(std::move(world));
    state->dungeon = std::move(dungeon);
    WorldAudioSetup worldAudio; // weather sounds of the level (AUD-5)
    worldAudio.ambience = level.ambience;
    worldAudio.seed = level.world ? level.world->seed : 1u;
    worldAudio.world = state->world;
    worldAudio.dungeon = isDungeon;
    if (audioEnabled_ && !project::loadAudioDefinition(root, manifest, state->audioDefinition, error)) return false;
    worldAudio.game = &state->audioDefinition;
    if (audioEnabled_) worldAudio.sounds = project::effectSoundAssets(root, manifest);
    project::ComponentSchemas schemas;
    project::SceneComponentFactories factories;
    fuhglgraphics::assets::AssetDatabase database;
    std::vector<project::PlacedGameObject> gameObjects;
    std::vector<project::PlacedAudioSource> audioSources;
    std::vector<project::PlacedNpc> npcs;
    std::vector<std::string> meshWarnings; // the editor already shows a placeholder for a missing mesh
    if (!project::registerSceneTransform(schemas, factories, error) || !project::registerPeriodProp(schemas, error) ||
        !project::registerGameComponents(schemas, error) ||
        !modules_.activate(manifest, schemas, state->nativeModules, error) ||
        !project::instantiateLevel(level, manifest, generators, schemas, root, database, factories,
                                   state->bindings, state->graph, state->level, error) ||
        !project::bakeLevelPeriodProps(state->registry, state->level, state->props, error) ||
        !project::bakeLevelMeshes(meshes_, root, manifest, state->registry, state->level, state->props, meshWarnings, error) ||
        !project::collectGameObjects(state->registry, state->level, gameObjects, error) ||
        !project::collectAudioSources(state->registry, state->level, audioSources, error) ||
        !project::collectNpcs(state->registry, state->level, npcs, error)) return false;
    state->placedNpcs = std::move(npcs);
    // Period props block as their world-space bounds (static boxes).
    const auto addPropBoxes = [&](physics::CollisionWorld& collision) {
        for (const auto& prop : state->props) {
            const physics::StaticBox box{{prop.bounds.minimum, prop.bounds.maximum}};
            if (!box.bounds.valid()) continue;
            state->propBoxes.emplace_back(prop.placement, collision.boxes().size());
            if (!collision.addBox(box)) return fail(error, "Cannot add a prop collider");
        }
        return state->objects.build(gameObjects, collision, error, level.joints);
    };
    state->logic.build(level.logic, game_.get(), game_ ? &gameState_ : nullptr);
    state->projectId = manifest.projectId;
    state->levelId = levelSource.id;
    state->fingerprint = levelFingerprint(levelSource, manifest);
    state->projectRoot = root;
    state->manifest = &manifest;
    for (const auto& placement : placements) {
        const auto& t = placement.transform.translation;
        state->anchors[placement.id] = {float(t[0]), float(t[1]), float(t[2])};
        state->anchorTurns[placement.id] = float(placement.transform.rotationDegrees[1]);
    }
    if (state->nativeModules.active()) {
        state->moduleAnchors = moduleAnchors(placements);
        for (const auto& anchor : state->anchors) state->spawnAreas.push_back(anchor.second);
        auto single = level;
        single.authored.clear();
        single.joints.clear();
        single.logic = {};
        state->blueprint = [single, manifest, root, schemas](const std::string& asset, project::PlacedNpc& output, std::string& problem) {
            auto one = single;
            one.authored.emplace_back();
            one.authored[0].id = "blueprint";
            one.authored[0].prefabAssetId = asset;
            entity::Registry scratch;
            entity::SceneBindings scratchBindings(scratch);
            fuhglgraphics::scene::Node scratchGraph{"blueprint"};
            fuhglgraphics::assets::AssetDatabase database;
            project::ComponentSchemas unused;
            project::SceneComponentFactories factories;
            project::LevelInstance instance;
            std::vector<project::PlacedNpc> npc;
            if (!project::registerSceneTransform(unused, factories, problem) ||
                !project::instantiateLevel(one, manifest, {}, schemas, root, database, factories, scratchBindings, scratchGraph,
                                           instance, problem) ||
                !project::collectNpcs(scratch, instance, npc, problem)) return false;
            if (npc.size() != 1) return fail(problem, asset + " needs exactly one npc.agent");
            output = npc[0];
            return true;
        };
    }
    float originX = 0.f, originZ = 0.f;
    bool spawnPlacement = false;
    const bool startFound = !startAt.empty() &&
        std::any_of(placements.begin(), placements.end(), [&](const auto& p) { return p.id == startAt; });
    for (const auto& placement : placements)
        if (placement.id == (startFound ? startAt : std::string("spawn"))) {
            spawnPlacement = true;
            originX = float(placement.transform.translation[0]);
            originZ = float(placement.transform.translation[2]);
        }
    if (state->dungeon) {
        if (!buildDungeonCollision(*state->dungeon, state->collision, error) ||
            !state->doors.build(*state->dungeon, state->collision, error) || !addPropBoxes(state->collision)) return false;
        if (state->nativeModules.openDoors())
            for (std::size_t d = 0; d < state->doors.count(); ++d) state->doors.setOpen(d, true, state->collision);
        if (!state->npcs.build(state->placedNpcs, state->collision, error, state->spawnAreas, true, false, nullptr, &npcSpawnEpochs_)) return false;
        auto& node = state->graph.createChild("player");
        state->playerNode = &node;
        if (audioEnabled_ && !state->audio.build(root, manifest, audioSources, audioDevice_, error, worldAudio)) return false;
        state_ = std::move(state);
        // Every candidate must also stand on native support; blocked ones are skipped.
        const SpawnAccept align = [this](physics::CharacterState& candidate) {
            return state_->objects.alignPlayer(state_->collision, controller_, candidate);
        };
        if (!findDungeonSpawn(*state_->dungeon, state_->collision, controller_, originX, originZ, spawnPlacement,
                              state_->spawn, state_->direction, align)) {
            error = "No free floor near the dungeon spawn";
            stop();
            return false;
        }
        state_->player = state_->registry.create();
        node.translation = state_->spawn.feet;
        if (!state_->bindings.bind(state_->player, node) || !state_->registry.emplace<Motion>(state_->player, Motion{})) {
            error = "Cannot create the player entity";
            stop();
            return false;
        }
        return true;
    }
    state->params.chunksPerSide = std::clamp(int(std::ceil(std::max(state->world->sizeX, state->world->sizeZ) / 128.f)), 2, 16);
    state->params.terrainLods = state->params.objectLods = 1;
    state->params.streamCities = true;
    if (!state->collision.configureChunks(state->params.chunksPerSide)) return fail(error, "Cannot configure collision chunks");
    if (!addPropBoxes(state->collision)) return false;
    if (level.world && level.world->landscape) {
        std::size_t solid = 0;
        std::string unused;
        const auto& ground = *state->world;
        if (!addSolidScenery(*level.world->landscape, [&](float x, float z) { return ground.heightAt(x, z); },
                             [&](const std::string& name) { return meshes_.find(root, manifest, name, unused); }, state->collision, solid, error)) return false;
    }
    state->cities = stream::prepareCityChunks(*state->world, state->params);
    // The player node lives in the session graph and goes away with the session.
    auto& node = state->graph.createChild("player");
    node.translation = {originX, state->world->heightAt(originX, originZ), originZ};
    state->playerNode = &node;
    if (audioEnabled_ && !state->audio.build(root, manifest, audioSources, audioDevice_, error, worldAudio)) return false;
    state_ = std::move(state);
    const SpawnAccept align = [this](physics::CharacterState& candidate) {
        return state_->objects.alignPlayer(state_->collision, controller_, candidate);
    };
    if (!streamChunks(error) ||
        !findStreetSpawn(*state_->world, state_->collision, controller_, originX, originZ, state_->spawn, state_->direction,
                         align)) {
        if (error.empty()) error = "No walkable spawn near the spawn point";
        stop();
        return false;
    }
    state_->player = state_->registry.create();
    node.translation = state_->spawn.feet;
    if (!state_->bindings.bind(state_->player, node) || !state_->registry.emplace<Motion>(state_->player, Motion{}) ||
        !streamChunks(error) || !state_->npcs.build(state_->placedNpcs, state_->collision, error, state_->spawnAreas, false,
                                                                 level.world && level.world->landscape && level.world->landscape->walkAll, nullptr, &npcSpawnEpochs_)) {
        if (error.empty()) error = "Cannot create the player entity";
        stop();
        return false;
    }
    return true;
}

bool PlaySession::startEffect(std::string_view assetId, EffectPosition position, EffectHandle& output, std::string& error) {
    if (!state_ || levelLoad_) return fail(error, "No active level for effect");
    return effects_.start(assetId, position, output, error);
}

bool PlaySession::setWorldFactDependencies(const std::vector<FactAddress>& addresses, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    return questHost_.setFactDependencies("sdk", addresses, error);
}

bool PlaySession::applyNarrativeFacts(const std::vector<NarrativeFactWrite>& writes, std::string& error) {
    if (!state_ || levelLoad_) return fail(error, "No active level for narrative writes");
    return questHost_.applyNarrativeFacts(writes, error);
}

bool PlaySession::startQuest(const std::string& graphId, const QuestBindings& bindings, std::uint64_t& id, std::string& error) {
    if (!quests() || levelLoad_) return fail(error, "No active quest-enabled level");
    return questHost_.start(graphId, bindings, id, error);
}

bool PlaySession::signalQuestObjective(const QuestObjectiveSignal& signal, std::string& error) {
    if (!quests() || levelLoad_) return fail(error, "No active quest-enabled level");
    return questHost_.queueObjective(signal, error);
}

bool PlaySession::cancelQuest(std::uint64_t id, std::string& error) {
    if (!quests() || levelLoad_) return fail(error, "No active quest-enabled level");
    return questHost_.cancel(id, error);
}

/// What rules and quests ask of the host, in the order of LogicRequests.
bool PlaySession::carryOut(const LogicRequests& requests, physics::CharacterState& character, std::string& error) {
    auto& state = *state_;
    (void)error;
    if (requests.levelLoad) {
        levelLoad_ = requests.levelLoad;
        effects_.clear(), modelMarks_.clear(), anchoredEffects_.clear(); // release adapters even if subsequent tick work fails
        state.logic.rememberLevel(state.levelId); // keepLevels: the level goes on from here on the next visit
    }
    for (const auto& servo : requests.servos) {
        std::string ignored; // a joint that broke or has a motor simply does not follow
        state.objects.setJointServoTarget(servo.first, servo.second, ignored);
    }
    if (requests.hiddenChanged) state.refreshHidden();
    for (const auto& soundReq : requests.sounds) {
        if (!state.manifest) break;
        const auto found = soundReq.anchor.empty() ? state.anchors.end() : state.anchors.find(soundReq.anchor);
        std::string soundError; // a missing sound never stops the game
        state.audio.playSound(state.projectRoot, *state.manifest, soundReq.assetId,
                              found == state.anchors.end() ? std::nullopt : std::optional<Vec3>{found->second}, soundError);
    }
    for (const auto& effectReq : requests.effects) {
        if (effectReq.stop) {
            effects_.stopByAsset(effectReq.assetId);
        } else {
            EffectPosition pos;
            if (!effectReq.anchor.empty()) {
                const auto found = state.anchors.find(effectReq.anchor);
                if (found != state.anchors.end()) {
                    pos.x = static_cast<float>(found->second.x);
                    pos.y = static_cast<float>(found->second.y);
                    pos.z = static_cast<float>(found->second.z);
                }
            } else {
                pos.x = static_cast<float>(character.feet.x);
                pos.y = static_cast<float>(character.feet.y);
                pos.z = static_cast<float>(character.feet.z);
            }
            EffectHandle handle;
            std::string effectError;
            if (effects_.start(effectReq.assetId, pos, handle, effectError)) anchoredEffects_.add(handle, effectReq.anchor);
        }
    }
    if (requests.teleport) {
        const auto found = state.anchors.find(*requests.teleport);
        if (found != state.anchors.end()) {
            physics::CharacterState moved{found->second + Vec3{0.f, 0.05f, 0.f}, 0.f, false};
            if (state.objects.alignPlayer(state.collision, controller_, moved)) character = moved;
        }
    }
    return true;
}

bool PlaySession::decideQuest(const QuestDecision& decision, std::string& error) {
    if (!quests() || levelLoad_) return fail(error, "No active quest-enabled level");
    return questHost_.decide(decision, error);
}

bool PlaySession::postQuestEvent(QuestEvent event, std::string& error) {
    if (!quests() || levelLoad_) return fail(error, "No active quest-enabled level");
    return questHost_.post(std::move(event), error);
}

bool PlaySession::step(double seconds, const PlayInput& input, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    if (levelLoad_) return true; // waits for the host to load the next level
    if (!(seconds >= 1.0 / 240.0 && seconds <= 0.1)) return fail(error, "Tick must be 1/240 .. 0.1 s");
    auto& state = *state_;
    auto* motion = state.registry.get<Motion>(state.player);
    if (!motion) return fail(error, "Player entity is gone");
    if (input.interact && state.dungeon) {
        const auto& c = controller_.settings();
        state.doors.toggleNear(state.playerNode->translation, c.radius, c.height, state.collision,
            [&state](const physics::Aabb& box) { return state.objects.occupied(state.collision, box); });
    }
    if (state.dungeon) state.doors.advance(static_cast<float>(seconds), state.collision);
    physics::CharacterState character{state.playerNode->translation, motion->verticalVelocity, motion->grounded};
    // A finished game (won or lost) ignores the player's input; the world keeps moving.
    const bool playing = state.logic.outcome() == GameOutcome::Playing;
    const auto movementController = controller_.forSprint(playing && input.sprint);
    if (!state.objects.tickPlayer(state.collision, movementController, character, playing ? input.move : fuhgl::math::Vec2{0.f, 0.f},
                                  playing && input.jump, static_cast<float>(seconds), state.ticks + 1))
        return fail(error, "Character/body step failed (including blocked platform carry)");
    auto events = state.objects.logicZoneEvents();
    {
        const auto& c = controller_.settings();
        const GameLogic& logic = state.logic;
        state.npcs.tick(state.collision, character.feet, c.radius, c.height, static_cast<float>(seconds),
                        [&logic](const std::string& placement) { return logic.hidden(placement); }, events);
    }
    LogicInput logicInput;
    logicInput.zones = std::move(events);
    logicInput.inside = state.objects.playerZones(character.feet, controller_.settings());
    logicInput.use = input.interact && playing;
    if (playing && input.itemKey >= 1 && input.itemKey <= 9) {
        const auto usable = state.logic.usableItems();
        if (std::size_t(input.itemKey) <= usable.size()) logicInput.itemUse.push_back(usable[std::size_t(input.itemKey) - 1]);
    }
    LogicRequests requests;
    state.logic.step(state.ticks + 1, seconds, logicInput, requests);
    if (!carryOut(requests, character, error)) return false;
    motion->verticalVelocity = character.verticalVelocity;
    motion->grounded = character.grounded;
    const entity::LocalPose pose{character.feet, state.playerNode->rotation, state.playerNode->scale};
    if (!state.bindings.applyPose(state.player, pose, pose, 1.f) || !state.bindings.synchronize())
        return fail(error, "Cannot apply the player pose");
    if (state.nativeModules.active()) takePrepare(state.registry); // only the Player builds ahead
    if (!levelLoad_ && state.nativeModules.active())
        if (const auto travel = takeTravel(state.registry)) {
            if (!game_) return fail(error, "A native module cannot travel: the project has no game.json");
            if (!state.nativeModules.save(state.registry, true, gameState_.modules, error)) return false;
            levelLoad_ = LevelLoadRequest{travel->level, travel->at, travel->near};
            effects_.clear(), modelMarks_.clear(), anchoredEffects_.clear();
            state.logic.rememberLevel(state.levelId);
            if (travel->fresh) gameState_.refresh(*game_);
        }
    // The same native fixed-tick adapter as the linked desktop Player.
    if (!levelLoad_ && state.logic.outcome() == GameOutcome::Playing &&
        !state.nativeModules.step(state.registry, seconds, error)) {
        stop(); // a partially advanced native tick cannot be rolled back
        return false;
    }
    if (!levelLoad_ && state.nativeModules.active() && state.logic.outcome() == GameOutcome::Playing) {
        syncSites(state.registry, state.moduleAnchors, state.moduleSites);
        state.solidProps.update(state.registry, state.npcs, [&](const std::string& id, Vec3& at, float& yaw) {
            const auto anchor = state.moduleAnchors.find(id);
            if (anchor == state.moduleAnchors.end()) return false;
            at = anchor->second.position;
            yaw = anchor->second.yaw;
            return true;
        }, [&](const std::string& name) { std::string unused; return state.manifest ? meshes_.find(state.projectRoot, *state.manifest, name, unused) : nullptr; });
        const auto tick = state.moduleScene.step(state.registry, state.npcs, state.logic, state.moduleAnchors, state.blueprint,
                                                 static_cast<float>(seconds), state.collision);
        if (tick.shots > 0 && state.audio.active()) state.audio.cue(PlayAudio::Cue::Shot);
        if (tick.defeats > 0 && state.audio.active()) state.audio.cue(PlayAudio::Cue::Defeat);
    }
    if (state.audio.active()) {
        const Vec3 ears = listener_ ? listener_->first : character.feet, ahead = listener_ ? listener_->second : Vec3{0, 0, -1};
        if (auto* sounds = state.audio.game()) { // the project's audio document, as in the Player
            GameSounds::Tick heard;
            heard.npcs = &state.npcs;
            heard.locate = [&](const std::string& id, Vec3& at) {
                const auto found = state.anchors.find(id);
                if (found != state.anchors.end()) at = found->second;
                return found != state.anchors.end();
            };
            heard.shots = &state.moduleScene.shots();
            heard.impacts = &state.moduleScene.impacts();
            heard.ear = ears;
            for (std::size_t i = 0; i < state.npcs.count(); ++i)
                if (const auto& name = state.npcs.agent(i).placement; !state.npcs.agent(i).removed && !state.moduleScene.modelOf(name).empty())
                    sounds->setModel(name, state.moduleScene.modelOf(name));
            sounds->step(state.registry, heard, static_cast<float>(seconds));
            if (state.logic.outcome() != GameOutcome::Playing) sounds->outcome(state.logic.outcome() == GameOutcome::Won);
        }
        state.audio.update(state.objects, state.collision, ears, ahead, static_cast<float>(seconds));
    }
    ++state.ticks;
    if (!streamChunks(error)) return false;
    // The host may wait several frames before loading the destination.
    if (!levelLoad_) {
        for (const auto& visual : state.moduleScene.visuals()) { // the same marks as in the Player
            auto [known, fresh] = state.markedModels.try_emplace(visual.model);
            if (fresh && state.manifest) {
                std::string unused;
                if (auto mesh = meshes_.find(state.projectRoot, *state.manifest, visual.model, unused); mesh && !mesh->marks.empty()) known->second = std::move(mesh);
            }
            if (const auto& mesh = known->second)
                modelMarks_.show(visual.placement, {&mesh->marks, &mesh->sockets, mesh->frames.size()},
                                 {visual.position, visual.yaw, visual.scale, visualFrame(visual, mesh->frames.size(), mesh->stride)});
        }
        for (const auto& prop : state.props) if (prop.animated && !prop.animated->marks.empty() && !state.logic.hidden(prop.placement))
            modelMarks_.show(prop.placement, {&prop.animated->marks, &prop.animated->sockets, prop.animated->frames.size()},
                             poseOf(prop.model, project::animationFrame(prop.animated->frames.size(), prop.animated->seconds, double(state.ticks) / 60.0)));
        modelMarks_.finish(state.registry, &effects_, EffectPool::maxInstances - 4);
        anchoredEffects_.update(effects_, [&](const std::string& id, Vec3& at) {
            const auto found = state.anchors.find(id);
            if (found == state.anchors.end()) return false;
            at = found->second + state.objects.placementOffset(id);
            return true;
        });
        effects_.advance(seconds);
    }
    const bool worldContinues = !levelLoad_ && state.logic.outcome() == GameOutcome::Playing;
    LogicRequests asked;
    QuestTickLink link{&state.registry, &state.logic, &logicInput, &questActions_, &state.objects,
        [&state](const std::string& id) { return state.anchors.count(id) != 0; }, &asked, seconds};
    const bool questTick = state.manifest
        ? nativeQuestFixedTick(questHost_, worldContinues, state.nativeModules, state.registry, state.logic,
            state.level, state.levelId, queryLevels_, *state.manifest, &state.npcs, error, link)
        : questHost_.fixedTick(worldContinues, error);
    if (!questTick) {
        stop(); // A partially advanced world tick cannot be rolled back.
        return false;
    }
    if (!carryOut(asked, character, error)) return false;
    if (asked.teleport) {
        motion->verticalVelocity = character.verticalVelocity;
        motion->grounded = character.grounded;
        const entity::LocalPose moved{character.feet, state.playerNode->rotation, state.playerNode->scale};
        if (!state.bindings.applyPose(state.player, moved, moved, 1.f) || !state.bindings.synchronize() || !streamChunks(error))
            return fail(error, "Cannot apply the player pose");
    }
    return true;
}

bool PlaySession::update(double seconds, const PlayInput& input, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    if (paused_) return true;
    state_->accumulator = std::min(state_->accumulator + std::max(0.0, seconds), 8 * fixedStep);
    bool jump = input.jump, interact = input.interact;
    int itemKey = input.itemKey;
    while (state_->accumulator >= fixedStep && !levelLoad_) {
        state_->accumulator -= fixedStep;
        if (!step(fixedStep, {input.move, jump, interact, itemKey}, error)) return false;
        jump = false; interact = false; itemKey = 0;
    }
    return true;
}

bool PlaySession::save(SaveGame& output, std::string& error) const {
    if (!state_) return fail(error, "Not playing");
    if (levelLoad_) return fail(error, "The next level is being loaded");
    auto game = gameState_;
    if (state_->nativeModules.active()) { // the same contract as the Player: every module saves itself
        std::string reason;
        if (!game_ || !state_->nativeModules.savable()) return fail(error, "This project cannot be saved: a module has no saved state");
        if (!state_->nativeModules.save(state_->registry, false, game.modules, reason))
            return fail(error, reason.empty() ? "Not now, try again in a moment" : reason);
    }
    const auto* motion = state_->registry.get<Motion>(state_->player);
    if (!motion) return fail(error, "Player entity is gone");
    output = captureSaveGame(state_->objects, state_->logic, state_->dungeon ? &state_->doors : nullptr,
                             {state_->playerNode->translation, motion->verticalVelocity, motion->grounded}, state_->ticks);
    output.projectId = state_->projectId;
    output.levelId = state_->levelId;
    output.levelFingerprint = state_->fingerprint;
    output.npcs = state_->npcs.states();
    if (game_) output.game = game.snapshot();
    output.narrative = questHost_.snapshot();
    return true;
}

bool PlaySession::load(const SaveGame& saved, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    if (saved.projectId != state_->projectId || saved.levelId != state_->levelId)
        return fail(error, "The save game belongs to another project or level");
    if (state_->nativeModules.active()) {
        // Modules load only into a fresh world, so start the level again with
        // their saved state; everything checkable is checked before that.
        if (!game_ || !relaunch_ || !state_->nativeModules.savable()) return fail(error, "This project cannot be loaded: a module has no saved state");
        if (!saved.game.isObject()) return fail(error, "The save game has no game state (items, game variables)");
        auto fitted = saved.game;
        GameState restored = gameState_;
        GameState::fit(fitted, *game_);
        if (!restored.restore(fitted, *game_, error)) return false;
        gameState_ = std::move(restored);
        const auto again = relaunch_; // replaced while it runs
        if (!again(error)) return false;
    }
    auto& state = *state_;
    SaveGame save = saved;
    fitSaveGame(save, state.objects, state.logic, state.dungeon ? &state.doors : nullptr, state.npcs.states(), game_ ? &*game_ : nullptr);
    auto* motion = state.registry.get<Motion>(state.player);
    if (!motion) return fail(error, "Player entity is gone");
    if (!save.npcs.empty() && !state.npcs.canRestore(save.npcs, error)) return false;
    GameState restored = gameState_; // checked before anything changes
    if (game_ && save.game.isObject() && !restored.restore(save.game, *game_, error)) return false;
    if (game_ && !save.game.isObject()) return fail(error, "The save game has no game state (items, game variables)");
    if (!applySaveGame(save, state.objects, state.collision, state.logic, state.dungeon ? &state.doors : nullptr, error))
        return false;
    if (!save.npcs.empty() && !state.npcs.restore(save.npcs, error)) return false;
    if (!questHost_.restore(save.narrative, error, questReport_)) return false;
    if (game_) gameState_ = std::move(restored); // after the level part, whose old outcome it overrides
    levelLoad_.reset();
    state.refreshHidden();
    if (state.dungeon)
        for (std::size_t d = 0; d < state.doors.count(); ++d) state.doors.setOpen(d, save.doors[d], state.collision);
    physics::CharacterState character = save.player;
    const Vec3 start = state.playerNode->translation;
    state.playerNode->translation = character.feet; // collision around the saved place first
    if (!streamChunks(error)) return false;
    if (save.levelFingerprint != state.fingerprint && !controller_.stands(state.collision, character)) {
        character = {start, 0.f, true}; // something was built where the player stood
        state.playerNode->translation = start;
        if (!streamChunks(error)) return false;
    }
    state.objects.alignPlayer(state.collision, controller_, character);
    motion->verticalVelocity = character.verticalVelocity;
    motion->grounded = character.grounded;
    const entity::LocalPose pose{character.feet, state.playerNode->rotation, state.playerNode->scale};
    if (!state.bindings.applyPose(state.player, pose, pose, 1.f) || !state.bindings.synchronize())
        return fail(error, "Cannot apply the player pose");
    state.ticks = save.tick;
    state.accumulator = 0;
    if (!streamChunks(error)) return false;
    questHost_.resetFactObservations(); // restored timeline starts with fresh baselines
    effects_.clear(), modelMarks_.clear(), anchoredEffects_.clear(); // transient presentation is not part of save files
    return true;
}

const std::vector<std::string>& PlaySession::nativeHudLines() const noexcept {
    static const std::vector<std::string> empty;
    return state_ ? state_->nativeModules.hudLines() : empty;
}
const ModuleScene* PlaySession::moduleScene() const noexcept { return state_ ? &state_->moduleScene : nullptr; }
std::optional<StrategyView> PlaySession::strategyView(Vec3& focus) const {
    std::optional<StrategyView> result;
    if (state_) state_->registry.each<StrategyView>([&](entity::Entity, StrategyView& view) { if (!result) result = view; });
    if (!result) return result;
    const auto found = state_->anchors.find(result->focus);
    focus = found == state_->anchors.end() ? state_->playerNode->translation : found->second;
    if (const auto turn = state_->anchorTurns.find(result->focus); turn != state_->anchorTurns.end()) result->turn += turn->second;
    return result;
}
std::vector<PickSphere> PlaySession::pickTargets() const {
    std::vector<PickSphere> spheres;
    if (state_) state_->registry.each<PickTarget>([&](entity::Entity, PickTarget& target) {
        const auto found = state_->anchors.find(target.id);
        if (found != state_->anchors.end()) spheres.push_back({target.id, found->second, target.radius, target.marked});
    });
    return spheres;
}
bool PlaySession::pickTarget(const std::string& id, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    const auto targets = pickTargets();
    if (!id.empty() && std::none_of(targets.begin(), targets.end(), [&](const auto& t) { return t.id == id; }))
        return fail(error, "Nothing to click at " + id);
    state_->registry.emplace<Picked>(state_->registry.create(), Picked{id});
    return true;
}
bool PlaySession::moduleCommand(const std::string& name, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    if (!state_->nativeModules.active()) return fail(error, "No native module takes keys");
    state_->registry.emplace<Command>(state_->registry.create(), Command{name});
    return true;
}
const NpcAgents* PlaySession::npcs() const noexcept { return state_ ? &state_->npcs : nullptr; }
const GameLogic* PlaySession::logic() const noexcept { return state_ ? &state_->logic : nullptr; }
GameOutcome PlaySession::outcome() const noexcept { return state_ ? state_->logic.outcome() : GameOutcome::Playing; }
bool PlaySession::setLogicValue(const std::string& variable, double value, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    if (!state_->logic.setValue(variable, value)) return fail(error, "Unknown logic variable or bad value: " + variable);
    return true;
}
bool PlaySession::setItemCount(const std::string& item, double count, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    if (!state_->logic.setItemCount(item, count)) return fail(error, "Unknown item or bad count: " + item);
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
const std::vector<project::PlacedPeriodProp>& PlaySession::props() const noexcept {
    static const std::vector<project::PlacedPeriodProp> none;
    return state_ ? state_->props : none;
}
bool PlaySession::setJointMotor(const std::string& id, const std::optional<project::LevelMotor>& motor, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    return state_->objects.setJointMotor(id, motor, error);
}
bool PlaySession::pushBody(const std::string& placement, Vec3 delta, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    return state_->objects.pushPlacement(placement, delta, error);
}
bool PlaySession::setJointServo(const std::string& id, const std::optional<project::LevelServo>& servo, std::string& error) {
    if (!state_) return fail(error,"Not playing");
    return state_->objects.setJointServo(id,servo,error);
}
bool PlaySession::setJointSliderMotor(const std::string& id, const std::optional<project::LevelSliderMotor>& motor, std::string& error) {
    if (!state_) return fail(error, "Not playing");
    return state_->objects.setJointSliderMotor(id, motor, error);
}
const PlayAudio* PlaySession::audio() const noexcept { return state_ && state_->audio.active() ? &state_->audio : nullptr; }
const PlayObjects* PlaySession::objects() const noexcept { return state_ ? &state_->objects : nullptr; }
const DungeonDoors* PlaySession::doors() const noexcept { return state_ && state_->dungeon ? &state_->doors : nullptr; }
const physics::CollisionWorld* PlaySession::collision() const noexcept { return state_ ? &state_->collision : nullptr; }

} // namespace fuhgame::runtime
