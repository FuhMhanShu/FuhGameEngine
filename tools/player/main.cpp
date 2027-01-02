// FuhGamePlayer: starts a project's start level without editor modules. It
// reads the same versioned documents as the editor and builds the level's geo
// world (terrain, water, roads, buildings) with project::generateLevelWorld,
// its modular dungeon with project::generateLevelDungeon, or flat ground for a
// level without one (runtime::buildPlayWorld).
#include "benchmark.hpp"
#include "mouse_look.hpp"
#include "draw_order.hpp"
#include "high_quality.hpp"
#include "groundwork.hpp"
#include "living_landscape.hpp"
#include "loading_screen.hpp"
#include "play_weather.hpp"
#include "scene_media.hpp"
#include "standard_look.hpp"
#include "town_look.hpp"
#include <fuhgame/project/field_mesh.hpp>
#include <fuhglgraphics/procedural/detail_materials.hpp>
#include <fuhglgraphics/procedural/street_materials.hpp>
#include <fuhglgraphics/procedural/terrain_palette.hpp>

#include <fuhgame/entity/scene_binding.hpp>
#include <fuhgame/host/desktop.hpp>
#include <fuhgame/entity/system_schedule.hpp>
#include <fuhgame/project/mesh_library.hpp>
#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/gameplay/third_person_camera.hpp>
#include <fuhgame/physics/character_controller.hpp>
#include <fuhgame/physics/streamed_scene.hpp>
#include <fuhgame/platform/application.hpp>
#include <fuhgame/project/level_scene.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/gameplay/human_figures.hpp>
#include <fuhgame/project/project_export.hpp>
#include <fuhgame/project/simplify_cache.hpp>
#include <fuhgame/project/model_cache.hpp>
#include <fuhgame/runtime/siting.hpp>
#include <fuhgame/runtime/figure_view.hpp>
#include <fuhgame/runtime/hud_renderer.hpp>
#include <fuhgame/runtime/damage_numbers.hpp>
#include <fuhgame/runtime/camera_reaction.hpp>
#include <fuhgame/runtime/play_hud.hpp>
#include <fuhgame/runtime/cinematic.hpp>
#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/runtime/eye_aim.hpp>
#include <fuhgame/runtime/module_bodies.hpp>
#include <fuhgame/runtime/spawn.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhgame/runtime/follow_camera.hpp>
#include <fuhgame/runtime/strategy_view.hpp>
#include <fuhgame/runtime/hero.hpp>
#include <fuhgame/runtime/pickup.hpp>
#include <fuhgame/runtime/roaming.hpp>
#include <fuhgame/runtime/scenery_ground.hpp>
#include <fuhgame/runtime/mesh_tiles.hpp>
#include <fuhgame/runtime/model_marks.hpp>
#include <fuhgame/runtime/module_scene.hpp>
#include <fuhgame/runtime/effect_particle_renderer.hpp>
#include <fuhgame/runtime/effect_shake.hpp>
#include <fuhgame/runtime/effect_fires.hpp>
#include <fuhgame/runtime/effect_mesh_draws.hpp>
#include <fuhgame/runtime/play_menu.hpp>
#include <fuhgame/runtime/play_session.hpp>
#include <fuhgame/runtime/quest_action_host.hpp>
#include <fuhgame/runtime/quest_host.hpp>
#include <fuhgame/runtime/quest_native_adapter.hpp>
#include <fuhgame/runtime/quest_screen.hpp>
#include <fuhgame/runtime/condition_native_adapter.hpp>
#include <fuhgame/hud/comfort.hpp>
#include <fuhgame/runtime/key_map.hpp>
#include <fuhgame/runtime/pad_pilot.hpp>
#include <fuhgame/runtime/save_game.hpp>
#include <fuhgame/runtime/texts.hpp>
#include <fuhglgraphics/scene/item_batcher.hpp>
#include <fuhglgraphics/scene/scene.hpp>
#include <fuhgl/gl/state.hpp>

#include <fuhgl/gl/info.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <functional>
#include <memory>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <optional>
#include <thread>
#include <string_view>

namespace {
using namespace fuhgl::math;
using namespace fuhgame;
namespace scene = fuhglgraphics::scene;

bool plainPicture = false; // --no-hud: pictures for documentation
int pictureWidth = 960, pictureHeight = 540; // --size: of the window and of screenshots


struct Motion { float verticalVelocity = 0.f; bool grounded = true; };

/// Surfaceless contexts have no window framebuffer: the smoke run renders to
/// an owned target and checks that the world wrote depth.
class DepthProbe {
public:
    /// `samples` > 0: several per pixel (MSAA), resolve() them into another target.
    bool create(int width, int height, int samples = 0) {
        if (!color_.create() || !depth_.create() || !target_.create()) return false;
        color_.bind();
        if (samples > 0) color_.storageMultisample(samples, fuhgl::gl::GL_RGBA8, width, height);
        else color_.storage(fuhgl::gl::GL_RGBA8, width, height);
        depth_.bind();
        if (samples > 0) depth_.storageMultisample(samples, fuhgl::gl::GL_DEPTH_COMPONENT24, width, height);
        else depth_.storage(fuhgl::gl::GL_DEPTH_COMPONENT24, width, height);
        target_.setSize(width, height);
        target_.bind();
        target_.attachRenderbuffer(fuhgl::Framebuffer::Attachment::Color0, color_);
        target_.attachRenderbuffer(fuhgl::Framebuffer::Attachment::Depth, depth_);
        return target_.isComplete();
    }
    void bind() const { target_.bind(); }
    /// Color readback as a binary PPM (top row first).
    bool save(const std::string& path, int width, int height) const {
        bind();
        std::vector<unsigned char> data(static_cast<std::size_t>(width) * height * 4);
        fuhgl::gl::readPixels(0, 0, width, height, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, data.data());
        std::ofstream file(path, std::ios::binary);
        file << "P6\n" << width << ' ' << height << "\n255\n";
        for (int y = height - 1; y >= 0; --y)
            for (int x = 0; x < width; ++x) file.write(reinterpret_cast<const char*>(&data[(std::size_t(y) * width + x) * 4]), 3);
        return bool(file);
    }
    fuhgl::Framebuffer& target() { return target_; }
    bool hasDepth(int width, int height) const {
        bind();
        std::vector<float> depths(static_cast<std::size_t>(width) * height, 1.f);
        fuhgl::gl::readPixels(0, 0, width, height, fuhgl::gl::GL_DEPTH_COMPONENT, fuhgl::gl::GL_FLOAT, depths.data());
        return std::any_of(depths.begin(), depths.end(), [](float d) { return d > 0.f && d < 1.f; });
    }
private:
    fuhgl::Renderbuffer color_, depth_;
    fuhgl::Framebuffer target_;
};

/// Binds a smaller target for the standard picture when the window has more than `megapixels` (screens with a high
/// density have four times the pixels), or a larger one when the player wants more pixels than the window has.
/// False: it is the size of the window and not `needed`, or there is no such target.
bool scaleStandard(int width, int height, DepthProbe& small, int& smallWidth, int& smallHeight, double megapixels, float share, bool needed) {
    float scale = fuhgame::host::drawScale(width, height, megapixels * 1e6, 1.f, share);
    if (std::abs(scale - 1.f) < 0.05f) { if (!needed) return false; scale = 1.f; }
    const int w = std::max(1, int(float(width) * scale)), h = std::max(1, int(float(height) * scale));
    if (w != smallWidth || h != smallHeight) {
        small = DepthProbe();
        smallWidth = smallHeight = 0;
        if (!small.create(w, h)) return false;
        small.target().setSize(w, h);
        smallWidth = w; smallHeight = h;
    }
    small.bind();
    return true;
}

/// 16-bit stereo WAV at 44100 Hz, for --audio.
bool writeWav(const std::string& path, const std::vector<float>& samples) {
    std::ofstream file(std::filesystem::u8path(path), std::ios::binary);
    const auto put = [&](std::uint32_t value, int bytes) { for (int i = 0; i < bytes; ++i) file.put(char((value >> (8 * i)) & 0xff)); };
    const auto bytes = std::uint32_t(samples.size() * 2);
    file << "RIFF"; put(36 + bytes, 4); file << "WAVEfmt "; put(16, 4); put(1, 2); put(2, 2); put(44100, 4); put(44100 * 4, 4); put(4, 2); put(16, 2);
    file << "data"; put(bytes, 4);
    for (const float sample : samples) put(std::uint32_t(std::int32_t(std::clamp(sample, -1.f, 1.f) * 32767.f)), 2);
    return bool(file);
}

/// What lasts across the levels of one game: game.json, its state, where the
/// next level puts the player and which level a rule asked for.
struct ModelLook { std::vector<fuhgl::render::LodMesh> frames; float stride = 0.f; fuhgl::render::LodMesh surface; int facade = -1, roof = -1; project::ModelLamp lamp; bool detail = false; Vec3 shine{}; bool besideEffect = false; runtime::Footprint foot{};
                   std::vector<project::ModelMark> marks; std::vector<project::ModelSocket> sockets; float fit[3] = {0.f, 0.f, 0.f};
                   std::vector<fuhgl::render::MeshData> poses; /* frames of a figure of a cutscene, to go softly from one to the next */ };
/// What every level of a run needs and none changes, so a level switch does not build it again.
struct KeptBetweenLevels {
    std::map<std::string, ModelLook> models;          ///< meshes of the project and its modules, on the graphics card
    std::set<std::string> ofLevel;                    ///< models that belong to the level alone: gone with it
    std::unique_ptr<runtime::HudRenderer> hud;        ///< its pictures are painted once
    bool hudPainted = false;
    fuhgl::Gamepads gamepads;
    bool padInUse = false;                            ///< from level to level
    bool high = false;                                ///< the detail materials of "high" are part of the models
    host::SurfaceTextures surfaces;                   ///< wall, roof, street and ground textures
    audio::NullDevice silent;                         ///< of the smoke test
    runtime::EffectParticleRenderer effectParticles; ///< Idle GL resources survive level changes.
    runtime::PlayAudio audio;                         ///< decoded sounds; the music plays on
};

struct GameRun {
    KeptBetweenLevels* kept = nullptr; ///< dies before the window
    const project::GameDefinition* game = nullptr; ///< null: a project without game.json
    runtime::GameState* state = nullptr;
    runtime::QuestActionHost questActions; ///< live owners of quest actions
    runtime::QuestHost quests; ///< shared run-wide quest adapter, independent of level lifetime
    runtime::NpcSpawnEpochs npcSpawnEpochs; ///< never reuse an incarnation epoch across level builds
    std::set<std::string> queryLevels; ///< validated level document IDs
    std::string startAt;                            ///< placement of a level_load ("" = "spawn")
    std::optional<fuhgl::math::Vec3> startNear;     ///< of a TravelRequest: where the hero will stand
    struct View { runtime::StrategyCamera strategy; runtime::FollowCamera chase; fuhgl::math::Vec3 hero; };
    std::optional<View> view;                       ///< with it: how the camera stood
    std::function<void(const runtime::PrepareLevel&)> prepare; ///< builds a level in the background
    std::optional<std::chrono::steady_clock::time_point> left; ///< a level switch began then
    bool switched = false;                          ///< this level was entered from another one
    std::function<void()> between;                  ///< once per picture: a little work for that level on the graphics card
    std::unique_ptr<fuhgame::host::Groundwork> ground; ///< made ahead for the level that starts now
    std::optional<runtime::LevelLoadRequest> next;  ///< set when a rule or a module switches levels
    std::string picks;                              ///< --pick: what is left to do in the next level
    const project::AudioDefinition* audio = nullptr; ///< audio.json, empty without one
    bool skipScenes = false;                        ///< --skip-scenes: cutscenes end as they begin
    std::string audioFile;                          ///< --audio: record what is heard
    std::vector<float> recorded;                    ///< stereo, 44100 Hz
    fuhgame::host::BenchmarkStage* measured = nullptr;       ///< --benchmark-stages: play and turn the camera while measuring
    const std::chrono::steady_clock::time_point* stageStart = nullptr; ///< when this stage began
    double megapixels = 0.0;                       ///< --megapixels: limit of the picture, 0 = none
    bool offersSimple = false;                     ///< the menu may switch between "high" and "standard"
    fuhgame::host::LoadingScreen* loading = nullptr; ///< shows how far building the level is; null while measuring
    std::string mode, modeLevel;                    ///< GameMode that is played and where it began; empty: the game itself
    bool again = false;                             ///< fresh run requested by host or module
    bool toTitle = false;                           ///< the next run opens the start screen
    std::optional<std::array<float, 3>> curtain;    ///< a cutscene led to another level or the menu and ended in this colour
    std::string slot() const { return mode.empty() ? "quick" : "quick-" + mode; }
    std::string comfort;                           ///< --comfort: the same for reading and seeing
    std::string graphics;                          ///< --graphics: options of the picture, on top of the kept ones
    project::SimplifyCache simplifier;             ///< how meshes were simplified on an earlier start
    bool effectAssets = true;                      ///< --no-effect-assets: recipes without pictures and models
    bool useImportedEffectCache = false;           ///< Explicit diagnostic mode, not a requirement for exports.
    bool replayEffectPreview = false;             ///< Once-only renderer resource reuse diagnostic.
};

// An explicit preview is a runtime-only spawn, not a saved level component.
struct EffectPreview { std::string asset; runtime::EffectPosition position; };

/// Builds and plays the level once in the open window. `restart` is set when
/// the player pressed R: main() then builds the level again from scratch.
/// Simple shapes stay whole at any distance: in a mesh of few large faces every face is needed (a gate of
/// thin logs lost half its boards), and nothing is saved by leaving some out.
constexpr std::size_t wholeStill = 3000, wholeAnimated = 2000; // triangles
int detailLevels(const fuhgl::render::MeshData& mesh, int levels) {
    return std::size_t(fuhgl::render::triangleCount(mesh)) < wholeStill ? 1 : levels;
}
// Resolve the same authored colour rules for runtime models and placed static meshes.
std::vector<fuhglgraphics::procedural::DetailRule> detailRules(const std::vector<project::ModelMaterial>& materials) {
    using namespace fuhglgraphics::procedural;
    std::vector<DetailRule> rules;
    for (const auto& rule : materials)
        for (int k = 0; k < int(DetailMaterial::Count); ++k)
            if (const auto kind = static_cast<DetailMaterial>(k); rule.material == detailMaterialName(kind))
                rules.push_back({{rule.color[0], rule.color[1], rule.color[2]}, kind});
    return rules;
}

// Three detail levels per frame. An animation is simplified once for all its frames: faster to
// load and without flicker. `distant`: made for the last level by whoever knows the figure. Empty when a mesh cannot be uploaded.
std::vector<fuhgl::render::LodMesh> lodFrames(project::SimplifyCache& cache, const std::vector<fuhgl::render::MeshData>& frames, const std::vector<fuhgl::render::MeshData>& distant = {}, int most = 3) {
    using namespace fuhgl::render;
    std::vector<LodMesh> result;
    if (frames.empty()) return result;
    const bool still = frames.size() == 1, whole = still ? detailLevels(frames[0], most) == 1 : std::size_t(triangleCount(frames[0])) < wholeAnimated;
    const auto simpler = whole ? std::vector<std::vector<MeshData>>{} : cache.simpler(frames, most - 1, !still);
    for (std::size_t i = 0; i < frames.size(); ++i) {
        std::vector<Mesh> levels;
        std::size_t before = 0;
        for (std::size_t level = 0; level <= simpler.size(); ++level) {
            const auto* data = level == 0 ? &frames[i] : &simpler[level - 1][i];
            const auto triangles = triangleCount(*data);
            if (!levels.empty() && (triangles == 0 || triangles * 100 >= before * 95)) break; // no real gain
            before = triangles;
            Mesh mesh;
            if (!mesh.create()) return {};
            mesh.setMeshData(*data);
            levels.push_back(std::move(mesh));
        }
        std::vector<float> fractions;
        for (std::size_t level = 1; level < levels.size(); ++level) fractions.push_back(level == 1 ? 0.5f : 0.25f);
        if (i < distant.size() && triangleCount(distant[i]) > 0 && std::size_t(triangleCount(distant[i])) < before) {
            Mesh mesh;
            if (!mesh.create()) return {};
            mesh.setMeshData(distant[i]);
            levels.push_back(std::move(mesh));
            fractions.push_back(0.08f); // of the height of the picture: about 20 m for a person
        }
        const float radius = levels[0].boundingSphere().w;
        LodMesh lod;
        if (!lod.create(std::move(levels), LodMesh::defaultDistances(fuhgl::math::radians(60.f), radius, fractions))) return {};
        result.push_back(std::move(lod));
    }
    return result;
}

int runLevel(fuhgame::Application& application, const std::filesystem::path& root, const project::Manifest& manifest,
             const project::LevelDocument& level, const fuhglgraphics::procedural::GeneratedWorld& world,
             const project::LevelDungeonContent& dungeon, bool isDungeon, bool once, const std::string& screenshot, bool& restart,
             runtime::SaveGame* pending, bool& loadRequested, bool showTitle, const std::string& menuShot, GameRun& run, const std::vector<EffectPreview>& previews,
             const project::NativeModuleCatalog& moduleCatalog, project::MeshLibrary& meshLibrary, fuhgame::host::HighQuality* high, int benchmarkFrames, const std::string pickTest, int onceTicks, int objectLods) {
    std::string error;
    restart = loadRequested = run.again = false;
    const auto curtain = std::exchange(run.curtain, std::nullopt); // opens over the first pictures
    float curtainLeft = curtain ? 1.f : 0.f;
    run.next.reset();

    if (run.loading) run.loading->step(host::LoadingScreen::Things);
    // Placements are materialized like in the editor (their prefabs hold no
    // meshes yet). Generated levels need registered generators: none here.
    entity::Registry registry;
    entity::SceneBindings bindings(registry);
    scene::Scene graph;
    project::ComponentSchemas schemas;
    project::NativeModuleRun nativeModules;
    project::SceneComponentFactories factories;
    fuhglgraphics::assets::AssetDatabase database;
    project::LevelInstance instance;
    std::vector<project::LevelPlacement> placements;
    std::vector<project::PlacedPeriodProp> periodProps;
    std::vector<std::string> meshWarnings;
    std::vector<project::PlacedGameObject> gameObjects;
    std::vector<project::PlacedAudioSource> audioSources;
    std::vector<project::PlacedNpc> placedNpcs;
    if (!project::registerSceneTransform(schemas, factories, error) || !project::registerPeriodProp(schemas, error) ||
        !project::registerGameComponents(schemas, error) ||
        !moduleCatalog.activate(manifest, schemas, nativeModules, error) ||
        !project::resolveLevel(level, manifest, {}, placements, error) ||
        !project::instantiateLevel(level, manifest, {}, schemas, root, database, factories, bindings,
                                   graph.root(), instance, error) ||
        !project::bakeLevelPeriodProps(registry, instance, periodProps, error) ||
        !project::bakeLevelMeshes(meshLibrary, root, manifest, registry, instance, periodProps, meshWarnings, error) ||
        !project::collectGameObjects(registry, instance, gameObjects, error) ||
        !project::collectAudioSources(registry, instance, audioSources, error) ||
        !project::collectNpcs(registry, instance, placedNpcs, error)) {
        std::cerr << "Cannot materialize the level: " << error << '\n'; return 1;
    }
    for (const auto& warning : meshWarnings) std::cerr << "Mesh left out: " << warning << '\n';
    float originX = 0.f, originZ = 0.f;
    bool hasSpawn = false;
    const bool startFound = !run.startAt.empty() &&
        std::any_of(placements.begin(), placements.end(), [&](const auto& p) { return p.id == run.startAt; });
    for (const auto& placement : placements)
        if (placement.id == (startFound ? run.startAt : std::string("spawn"))) {
            hasSpawn = true;
            originX = float(placement.transform.translation[0]);
            originZ = float(placement.transform.translation[2]);
        }
    if (run.startNear) hasSpawn = true, originX = run.startNear->x, originZ = run.startNear->z;

    // About 128 m chunks; the controller collides with streamed geometry.
    physics::CollisionWorld collision(world);
    physics::CharacterController controller;
    struct { physics::CharacterState state; Vec3 direction{0, 0, -1}; } spawn;
    auto& surfaces = run.kept->surfaces; // wall and roof textures
    host::StandardLook standardLook(!fuhgl::gl::version().atLeast(3, 3)); ///< of the standard renderer
    const auto graphicsFolder = runtime::saveGameDirectory(manifest.projectId);
    auto graphics = runtime::graphicsOptions(high != nullptr); // what the player switched on or off
    // Only what this graphics card can do is offered.
    const bool smoothPossible = fuhgl::gl::queryDeviceInfo().limits.maxSamples >= 4;
    graphics.erase(std::remove_if(graphics.begin(), graphics.end(), [&](const auto& option) {
        return (option.id == "bounce" && !fuhgame::host::HighQuality::bouncePossible()) || (!high && option.id == "smoothing" && !smoothPossible);
    }), graphics.end());
    for (auto& option : graphics)
        if (option.id == "bounce" && fuhgame::host::HighQuality::drawnBySoftware()) option.on = false; // until the player wants it
    if (!once) runtime::loadGraphics(graphicsFolder, high != nullptr, graphics);
    if (run.offersSimple) graphics.push_back(runtime::simpleGraphics(high == nullptr));
    if (!once) graphics.push_back(runtime::fullscreenOption(application.window().fullscreen()));
    if (!run.graphics.empty() && !runtime::changeGraphics(graphics, run.graphics, error)) { std::cerr << error << '\n'; return 1; }
    standardLook.setOptions(graphics);
    if (high) { high->setOptions(graphics); high->newScene(); }
    // What the landscape needs, made ahead or now.
    auto ground = std::move(run.ground);
    if (ground && !ground->fits(world, high != nullptr, objectLods)) ground.reset();
    if (!ground && host::Groundwork::useful(level))
        ground = std::make_unique<host::Groundwork>(host::Groundwork::Setup{root, &manifest, &level, &world, &meshLibrary, high != nullptr, objectLods}, std::nullopt);
    std::unique_ptr<physics::StreamedScene> streaming;
    std::deque<fuhgl::render::LodMesh> fields; ///< before the graph is drawn, the entries point here
    std::unique_ptr<host::LivingLandscape> living; ///< only for levels with a "landscape"
    std::unique_ptr<host::TownWater> water;        ///< the same
    std::unique_ptr<host::Wayside> wayside;        ///< weeds, stones and puddles along old roads
    std::unique_ptr<host::PlayWeather> weather;    ///< only while a module holds a Daylight
    fuhgl::render::Mesh horizon;                   ///< hills around the map
    std::vector<host::TownLamp> torches;           ///< along the roads
    std::deque<fuhgl::render::Mesh> dungeonMeshes;
    runtime::DungeonDoors doors;
    std::vector<scene::Node*> propNodes; ///< per dungeon prop (null = empty mesh)
    // Period props of the placements: drawn at their node pose, blocking as boxes.
    std::deque<fuhgl::render::Mesh> periodMeshes;
    // Placed meshes with an imported animation: copies share the uploaded frames, all run in step.
    std::map<const project::ModelMesh*, std::deque<fuhgl::render::Mesh>> animatedMeshes;
    struct AnimatedProp { std::size_t visual; std::deque<fuhgl::render::Mesh>* frames; float seconds; const project::PlacedPeriodProp* prop; };
    std::vector<AnimatedProp> animatedProps;
    double animationTime = 0.0;
    // Every drawn mesh of a placement, so rules can hide and show it ("hide"/"show").
    struct Visual { std::string placement; scene::MeshEntry* entry; fuhgl::render::Mesh* mesh; bool removed = false; };
    std::vector<Visual> visuals;
    std::vector<std::pair<std::string, std::size_t>> propBoxes; ///< hidden props stop colliding
    for (const auto& prop : periodProps) {
        if (prop.mesh.vertices.empty()) continue;
        fuhgl::render::Mesh* mesh = nullptr;
        bool detail = false;
        if (prop.animated) {
            auto& frames = animatedMeshes[prop.animated.get()];
            if (frames.empty()) for (const auto& frame : prop.animated->frames) { frames.emplace_back(); frames.back().setMeshData(frame); }
            mesh = &frames[0];
            animatedProps.push_back({visuals.size(), &frames, prop.animated->seconds, &prop});
        } else {
            periodMeshes.emplace_back();
            mesh = &periodMeshes.back();
            const auto rules = high ? detailRules(prop.materials) : std::vector<fuhglgraphics::procedural::DetailRule>{};
            detail = !rules.empty();
            if (detail) {
                // Project only the uploaded copy; the baked collision mesh and bounds stay unchanged.
                std::vector<fuhgl::render::MeshData> frames{prop.mesh};
                fuhglgraphics::procedural::projectDetail(frames, rules);
                mesh->setMeshData(frames.front());
            } else mesh->setMeshData(prop.mesh);
        }
        auto& entry = graph.root().createChild("prop").attach<scene::MeshComponent>().addMesh(mesh);
        entry.localOffset = prop.model;
        if (detail) surfaces.applyDetail(entry);
        visuals.push_back({prop.placement, &entry, mesh});
        const physics::StaticBox box{{prop.bounds.minimum, prop.bounds.maximum}};
        if (!box.bounds.valid()) continue;
        propBoxes.emplace_back(prop.placement, collision.boxes().size());
        if (!collision.addBox(box)) { std::cerr << "Cannot add a prop collider\n"; return 1; }
    }
    // Bodies fall, bounce and get pushed; trigger zones show their message.
    runtime::PlayObjects objects;
    if (!objects.build(gameObjects, collision, error, level.joints)) { std::cerr << error << '\n'; return 1; }
    // The level's rules (M5): variables, timers, win and lose.
    runtime::GameLogic logic;
    logic.build(level.logic, run.game, run.game ? run.state : nullptr);
    std::map<std::string, Vec3> anchors; ///< teleport targets
    std::map<std::string, float> anchorTurns; ///< radians around the vertical axis
    for (const auto& placement : placements) {
        const auto& t = placement.transform.translation;
        anchors[placement.id] = {float(t[0]), float(t[1]), float(t[2])};
        anchorTurns[placement.id] = float(placement.transform.rotationDegrees[1]) * 0.01745329f;
    }
    // Sounds of "audio.source" components: the real output, or silent in the smoke test.
    auto& silentDevice = run.kept->silent;
    auto& playAudio = run.kept->audio;
    Vec3 ear{}; ///< where the player listens
    runtime::WorldAudioSetup worldAudio;
    worldAudio.ambience = level.ambience;
    worldAudio.seed = level.world ? level.world->seed : 1u;
    worldAudio.combat = true;
    worldAudio.dungeon = level.world && level.world->kind == project::LevelWorldKind::Dungeon;
    worldAudio.game = run.audio;
    worldAudio.sounds = project::effectSoundAssets(root, manifest);
    if (!playAudio.nextLevel(audioSources, worldAudio) && !playAudio.build(root, manifest, audioSources, once ? &silentDevice : nullptr, error, worldAudio)) {
        std::cerr << "Cannot start the sounds: " << error << '\n'; return 1;
    }
    if (playAudio.active())
        std::cout << "Sounds: " << playAudio.sources().size() << " sources" << (playAudio.soundscape() ? ", weather sounds" : "")
                  << (playAudio.game() ? ", " + std::to_string(run.audio->cues.size()) + " cues, " + std::to_string(run.audio->music.size()) + " tracks" : "")
                  << ", output " << playAudio.engine()->device().info().backend << "\n";
    // Each spawn candidate must also stand on native support; blocked ones are skipped.
    const runtime::SpawnAccept alignSpawn = [&](physics::CharacterState& candidate) {
        return objects.alignPlayer(collision, controller, candidate);
    };
    std::deque<fuhgl::render::Mesh> bodyMeshes;
    std::vector<scene::Node*> bodyNodes;
    for (std::size_t i = 0; i < objects.bodies().count(); ++i) {
        const auto& settings = objects.bodies().settings(i);
        bodyMeshes.emplace_back();
        bodyMeshes.back().setMeshData(runtime::PlayObjects::bodyMesh(settings, settings.shape == physics::BodyShape::Ball
            ? Vec3{0.85f, 0.25f, 0.2f} : Vec3{0.72f, 0.52f, 0.3f}));
        auto& node = graph.root().createChild("body");
        node.translation = objects.bodies().state(i).center;
        node.rotation = objects.bodies().state(i).orientation;
        auto& entry = node.attach<scene::MeshComponent>().addMesh(&bodyMeshes.back());
        visuals.push_back({objects.objects()[objects.bodyObject(i)].placement, &entry, &bodyMeshes.back()});
        bodyNodes.push_back(&node);
    }
    for (const auto index : objects.stationaryObjects()) {
        const auto& object = objects.objects()[index];
        bodyMeshes.emplace_back();
        bodyMeshes.back().setMeshData(runtime::PlayObjects::bodyMesh(runtime::PlayObjects::bodySettings(object), {0.24f,0.6f,0.72f}));
        auto& node = graph.root().createChild("anchor");
        node.translation = runtime::PlayObjects::bodyCenter(object);
        node.rotation = runtime::PlayObjects::bodyOrientation(object);
        auto& entry = node.attach<scene::MeshComponent>().addMesh(&bodyMeshes.back());
        visuals.push_back({object.placement, &entry, &bodyMeshes.back()});
    }
    if (run.loading) run.loading->step(host::LoadingScreen::Town);
    if (isDungeon) {
        // One resident collider; architecture and props are static scene nodes.
        if (!runtime::buildDungeonCollision(dungeon, collision, error)) { std::cerr << error << '\n'; return 1; }
        auto& parent = graph.root().createChild("dungeon");
        auto addMesh = [&](const fuhgl::render::MeshData& data, Vec3 position, float yaw) -> scene::Node* {
            if (data.vertices.empty()) return nullptr;
            dungeonMeshes.emplace_back();
            dungeonMeshes.back().setMeshData(data);
            auto& node = parent.createChild("part");
            node.translation = position;
            node.rotation = fromAxisAngle(yaw, {0.f, 1.f, 0.f});
            node.attach<scene::MeshComponent>().addMesh(&dungeonMeshes.back());
            return &node;
        };
        const bool cave = level.world && level.world->dungeon.cave > 0;
        // In tiles: a lamp draws what stands around it into its shadow map, not the whole dungeon six times.
        for (const auto* part : {&dungeon.level.floors, &dungeon.level.walls, &dungeon.level.trim, &dungeon.level.decor}) {
            const bool rock = cave && high && part != &dungeon.level.decor; // natural rock gets the relief of rough stone
            for (const auto& tile : runtime::tiledMesh(rock ? host::SurfaceTextures::rocky(*part, 1.6f) : *part, 8.f)) {
                dungeonMeshes.emplace_back();
                dungeonMeshes.back().setMeshData(tile);
                auto& entry = parent.createChild("part").attach<scene::MeshComponent>().addMesh(&dungeonMeshes.back());
                if (rock) surfaces.applyDetail(entry);
                // Nothing lies below a floor that could be in its shadow, and rubble is too flat for one.
                entry.castShadow = part != &dungeon.level.decor && part != &dungeon.level.floors;
            }
        }
        const auto shining = [&](const fuhgl::render::MeshData& data, float roughness, Vec3 glow) {
            if (data.vertices.empty()) return;
            dungeonMeshes.emplace_back();
            dungeonMeshes.back().setMeshData(data);
            auto& entry = parent.createChild("part").attach<scene::MeshComponent>().addMesh(&dungeonMeshes.back());
            entry.castShadow = false;
            entry.roughness = roughness;
            entry.emissive = glow;
        };
        shining(dungeon.water, 0.06f, {0.f, 0.012f, 0.016f});
        shining(dungeon.glow, 0.4f, {0.25f, 0.55f, 0.65f});
        for (const auto& prop : dungeon.props) propNodes.push_back(addMesh(prop.mesh, prop.position, prop.yaw));
        if (!doors.build(dungeon, collision, error)) { std::cerr << error << '\n'; return 1; }
        if (!runtime::findDungeonSpawn(dungeon, collision, controller, originX, originZ, hasSpawn, spawn.state, spawn.direction,
                                       alignSpawn)) {
            std::cerr << "No free dungeon floor for the spawn\n"; return 1;
        }
    } else {
        const int chunks = host::Groundwork::chunksPerSide(world);
        physics::LandscapeLook look;
        if (ground) {
            using fuhglgraphics::procedural::StreetSurface;
            const auto pavement = host::Groundwork::pavement(world);
            const bool worn = level.world->landscape->roadWear > 0 && pavement != StreetSurface::Asphalt;
            look = host::Groundwork::look(*level.world->landscape, world, high != nullptr);
            look.setup = [&, pavement, worn](scene::MeshEntry& entry, fuhglgraphics::world::ChunkMeshKind kind, int building) {
                if (kind == fuhglgraphics::world::ChunkMeshKind::Roads) {
                    if (!worn) return surfaces.applyStreet(entry, int(building == host::dirtRoad ? StreetSurface::Gravel : pavement));
                    surfaces.applyStreet(entry, int(building == host::dirtRoad ? StreetSurface::TroddenEarth : pavement == StreetSurface::Fieldstones ? StreetSurface::OldFieldstones : pavement));
                    entry.albedo = building == host::dirtRoad ? fuhgl::math::Vec3{.74f, .73f, .70f} : host::roadTint(false);
                    entry.parallaxLayers = 28; // the relief is deep
                    return;
                }
                if (kind == fuhglgraphics::world::ChunkMeshKind::Bridges && worn && building >= host::bridgeStone) {
                    if (building == host::bridgeStone) surfaces.applyStreet(entry, int(StreetSurface::OldFieldstones));
                    else {
                        surfaces.applyBeams(entry);
                        entry.albedo = {entry.albedo.x * .50f, entry.albedo.y * .36f, entry.albedo.z * .23f};
                    }
                    entry.parallaxLayers = 28;
                    return;
                }
                if (kind == fuhglgraphics::world::ChunkMeshKind::Bridges && building == host::bridgeStone)
                    return surfaces.applyFacade(entry, host::SurfaceTextures::facadeNamed("stone"));
                if (kind == fuhglgraphics::world::ChunkMeshKind::Terrain) {
                    if (!high) entry.castShadow = false; // flat land shades nobody, and it is the largest mesh
                    if (high || standardLook.ground()) surfaces.applyTurf(entry);
                    return;
                }
                if (building < 0 || std::size_t(building) >= world.buildings.size()) return;
                const auto& house = world.buildings[std::size_t(building)];
                if (kind == fuhglgraphics::world::ChunkMeshKind::BuildingWalls) surfaces.applyFacade(entry, house.facade);
                else if (kind == fuhglgraphics::world::ChunkMeshKind::BuildingRoof) surfaces.applyRoof(entry, house.roofMaterial);
                else if (kind == fuhglgraphics::world::ChunkMeshKind::BuildingDetail && high) surfaces.applyBeams(entry);
            };
        }
        streaming = std::make_unique<physics::StreamedScene>(world, graph.root(), collision, chunks,
                                                             host::Groundwork::lods(objectLods), std::move(look), ground ? std::move(ground->chunks) : physics::ReadyChunks{});
        if (ground) {
            water = std::make_unique<host::TownWater>(world, graph.root(), high != nullptr);
            wayside = std::move(ground->wayside);
            if (wayside) wayside->attach(graph.root());
            if (!ground->horizon.indices.empty()) {
                horizon.setMeshData(ground->horizon);
                auto& entry = graph.root().createChild("horizon").attach<scene::MeshComponent>().addMesh(&horizon);
                entry.castShadow = false;
                entry.roughness = 0.95f;
                entry.subsurface = 0.03f; // no ink line along the horizon, see comicPlantInk
            }
            for (const auto& at : host::roadTorches(world)) torches.push_back({at, {1.f, 0.55f, 0.22f}, 9.f, 13.f});
            const project::GroundHeight heights = [&](float x, float z) { return world.heightAt(x, z); };
            const project::GroundColour colour = host::groundColour(world);
            for (const auto& field : level.world->landscape->fields) { // near: every row, far: a few wide ones
                // "high": the rows are a texture with relief; "standard" has none and keeps some of them as shapes.
                std::vector<fuhgl::render::Mesh> levels(2);
                for (std::size_t i = 0; i < levels.size(); ++i)
                    levels[i].setMeshData(high ? project::buildReliefField(field, heights, i == 0 ? 1.f : .4f, colour) : project::buildFieldMesh(field, heights, i == 0 ? .45f : .2f, colour));
                fuhgl::render::LodMesh lod;
                if (!lod.create(std::move(levels), {high ? 120.f : 170.f})) continue;
                fields.push_back(std::move(lod));
                auto& entry = graph.root().createChild("field").attach<scene::MeshComponent>().addLodMesh(fields.back());
                if (high) surfaces.applyRows(entry);
                entry.roughness = 0.95f;
                entry.subsurface = 0.03f; // no ink lines between the rows
            }
            float layer = 0.f; // where tracks meet, one lies on top
            for (const auto& path : level.world->landscape->paths) {
                layer = layer > .03f ? 0.f : layer + .007f;
                const project::GroundHeight above = [&](float x, float z) { return heights(x, z) + layer; };
                fields.push_back(fuhgl::render::makeLodMesh(high ? project::buildReliefPath(path, above, colour) : project::buildPathMesh(path, above, colour), 1));
                auto& entry = graph.root().createChild("path").attach<scene::MeshComponent>().addLodMesh(fields.back());
                if (high) surfaces.applyTrack(entry);
                entry.castShadow = false;
                entry.roughness = 0.95f;
                entry.subsurface = 0.03f;
            }
            if (high) high->setColour(float(level.world->landscape->colour));
            living = ground->takeLiving();
            living->attach(graph.root());
            if (high) living->setGrass(runtime::isOn(graphics, "grass"));
        }
        if (!streaming->preload({originX, 0.f, originZ})) { std::cerr << "Chunk preload failed\n"; return 1; }
        // Who walks on into this level goes on where they are, across country too; a street only matters for a start.
        if (!(run.startNear && runtime::findOpenSpawn(collision, controller, originX, originZ, spawn.state, alignSpawn)) &&
            !runtime::findStreetSpawn(world, collision, controller, originX, originZ, spawn.state, spawn.direction, alignSpawn)) {
            std::cerr << "No walkable spawn near " << originX << "/" << originZ << ", standing there anyway\n"; // never the end of a game
            spawn.state = {{originX, world.heightAt(originX, originZ), originZ}, 0.f, true};
        }
    }
    if (run.loading) run.loading->step(host::LoadingScreen::People);
    // NPCs (M6 basis) walk on a grid built over the collision around them.
    runtime::NpcAgents npcs;
    std::vector<Vec3> spawnAreas; // where a native module may spawn NPCs later
    if (isDungeon && nativeModules.openDoors())
        for (std::size_t d = 0; d < doors.count(); ++d) {
            doors.setOpen(d, true, collision);
            if (doors.prop(d) < propNodes.size() && propNodes[doors.prop(d)]) propNodes[doors.prop(d)]->translation = doors.position(d);
        }
    if (nativeModules.active())
        for (const auto& anchor : anchors) spawnAreas.push_back(anchor.second);
    if (!isDungeon && level.world && level.world->landscape) { // before the NPCs look for ways
        std::size_t solid = 0;
        std::string unused; // a missing model is reported when it is drawn
        if (!runtime::addSolidScenery(*level.world->landscape, [&](float x, float z) { return world.heightAt(x, z); },
                [&](const std::string& name) { return meshLibrary.find(root, manifest, name, unused); }, collision, solid, error)) {
            std::cerr << error << '\n'; return 1;
        }
        if (solid > 0) std::cout << "Solid scenery: " << solid << " triangles\n";
    }
    if (!npcs.build(placedNpcs, collision, error, spawnAreas, isDungeon,
                    !isDungeon && level.world && level.world->landscape && level.world->landscape->walkAll,
                    ground && collision.boxes().empty() ? &ground->grid : nullptr, &run.npcSpawnEpochs)) { std::cerr << "Cannot place the NPCs: " << error << '\n'; return 1; }
    std::deque<fuhgl::render::Mesh> npcMeshes;
    std::vector<scene::Node*> npcNodes;
    // Figures are animated humans (the first 16); a disc in the behaviour colour
    // shows what they do. Should a human fail, the figure keeps its capsule.
    gameplay::HumanFigures humans;
    runtime::Throwers throwers; // NPCs that throw, by name
    const auto dress = [&](scene::MeshEntry& entry, const ModelLook& look) -> scene::MeshEntry& {
        if (look.detail) surfaces.applyDetail(entry);
        else { // nodes are reused, the last model may have had textures
            entry.albedoTexture = entry.normalMap = entry.heightMap = nullptr;
            entry.albedo = {1.f, 1.f, 1.f};
            entry.materialId = 0;
        }
        return entry;
    };
    const auto dressFigure = [&](scene::MeshEntry& entry, const ModelLook& look) -> scene::MeshEntry& {
        entry.moves = true; // stays sharp while it walks
        dress(entry, look).materialId = look.detail ? host::SurfaceTextures::figureDetailId : host::SurfaceTextures::figureId;
        return entry;
    };
    // Worn pieces, a node each below the figure (runtime::Wear). Nodes are reused.
    struct WornLook {
        struct Part { scene::MeshEntry* entry; ModelLook* look; };
        std::vector<Part> parts;
        std::vector<runtime::WornPiece> pieces;
        std::vector<runtime::Wear> wears; const ModelLook* figure = nullptr; ///< what `pieces` belong to
    };
    struct NpcLook { int human = -1; fuhgl::render::Mesh* mesh = nullptr; Vec3 feet{};
                     std::size_t firstVisual = 0, endVisual = 0; ModelLook* model = nullptr; ModelLook* death = nullptr; ModelLook* strike = nullptr; float walked = 0.f, struck = 0.f; bool cold = false; runtime::Leave leave;
                     std::vector<runtime::Wear> wears; WornLook worn;
                     std::shared_ptr<const runtime::NpcMotionProfile> motion; runtime::NpcMotionState motionState;
                     ModelLook* shownPose = nullptr; std::size_t shownFrame = 0; };
    runtime::CinematicHost cinematics; // cutscenes, see runtime/cinematic.hpp
    if (!cinematics.load(root, manifest, error)) { std::cerr << error << '\n'; return 1; }
    cinematics.skipAll(run.skipScenes);
    std::set<std::string> sceneModels;
    for (const auto& asset : manifest.assets)
        if (const auto* scene = cinematics.find(asset.id))
            for (const auto& [kind, id] : runtime::cinematicAssets(*scene)) if (kind == "model") sceneModels.insert(id);
    host::SceneMedia sceneMedia(root, manifest, moduleCatalog.media(manifest));
    // Module models, every frame uploaded once with three detail levels (docs/concepts/lod.md).
    auto& models = run.kept->models;
    if (run.kept->high != (high != nullptr)) models.clear();
    run.kept->high = high != nullptr;
    for (const auto& name : run.kept->ofLevel) models.erase(name);
    run.kept->ofLevel.clear();
    // Meshes of the modules and models a system created; both with the changes made in the editor.
    const auto addModel = [&](const runtime::Model& model) {
        if (models.count(model.name)) return;
        ModelLook look;
        look.stride = model.stride;
        look.lamp = model.lamp;
        look.sockets = model.sockets;
        look.marks = model.marks;
        std::copy(std::begin(model.fit), std::end(model.fit), look.fit);
        look.foot = runtime::footprint(model);
        const auto rules = detailRules(model.materials);
        look.besideEffect = model.besideEffect;
        look.shine = {model.shine[0], model.shine[1], model.shine[2]};
        look.detail = high && !rules.empty();
        std::size_t poseFloats = 0;
        for (const auto& one : model.frames) poseFloats += one.vertices.size();
        const bool poses = sceneModels.count(model.name) && poseFloats < 16'000'000; // 64 MB
        if (poses && !look.detail) look.poses = model.frames;
        if (look.detail) {
            auto frames = model.frames;
            fuhglgraphics::procedural::projectDetail(frames, rules);
            if (poses) look.poses = frames;
            auto distant = model.distant;
            if (!distant.empty()) fuhglgraphics::procedural::projectDetail(distant, rules);
            look.frames = lodFrames(run.simplifier, frames, distant);
        } else look.frames = lodFrames(run.simplifier, model.frames, model.distant);
        if (look.frames.empty() || look.frames.size() != model.frames.size()) {
            std::cerr << "Cannot load model " << model.name << '\n';
            return;
        }
        look.facade = host::SurfaceTextures::facadeNamed(model.surfaceMaterial);
        look.roof = host::SurfaceTextures::roofNamed(model.surfaceMaterial);
        if ((look.facade >= 0 || look.roof >= 0) && !model.surface.vertices.empty()) {
            auto surface = model.surface; // metres -> texture repeats
            const auto tile = look.roof >= 0 ? fuhglgraphics::procedural::roofTileMeters(static_cast<fuhglgraphics::procedural::RoofMaterial>(look.roof))
                                             : fuhglgraphics::procedural::facadeTileMeters(static_cast<fuhglgraphics::procedural::FacadeMaterial>(look.facade));
            for (std::size_t v = 0; v < surface.vertexCount(); ++v) {
                float* uv = &surface.vertices[v * fuhgl::render::MeshData::kFloatsPerVertex + 9];
                uv[0] /= tile.x; uv[1] /= tile.y;
            }
            if (auto levels = lodFrames(run.simplifier, {surface}, {}, 2); !levels.empty()) look.surface = std::move(levels[0]);
        }
        std::cout << "Model " << model.name << ": " << fuhgl::render::triangleCount(model.frames[0]) << " triangles, "
                  << look.frames.size() << " frames, " << look.frames[0].levelCount() << " detail levels\n";
        models.emplace(model.name, std::move(look));
    };
    bool moduleMeshesLoaded = false;
    std::set<std::string> laterModels; // imported meshes that stand in the level: a second copy only when a module asks
    const auto loadModel = [&](const std::string& id) {
        std::string problem;
        if (models.count(id)) return; // from the level before
        if (const auto mesh = meshLibrary.find(root, manifest, id, problem)) addModel(*mesh);
        else std::cerr << "Cannot use the mesh " << id << ": " << problem << '\n';
    };
    const auto loadModels = [&] {
        std::string problem;
        if (!moduleMeshesLoaded) {
            moduleMeshesLoaded = true;
            std::vector<project::MeshLibrary::Entry> meshes;
            if (!meshLibrary.list(root, manifest, meshes, problem)) std::cerr << problem << '\n';
            std::set<std::string> placed;
            registry.each<project::MeshModel>([&](entity::Entity, project::MeshModel& model) { placed.insert(model.mesh); });
            std::size_t done = 0;
            for (const auto& entry : meshes) {
                const auto& id = entry.settings.id;
                if (run.loading) run.loading->part(done++, meshes.size());
                // without modules only a cinematic asks by name
                if (!entry.fromModule && (placed.count(id) || !nativeModules.active())) laterModels.insert(id);
                else loadModel(id);
            }
        }
        registry.each<runtime::Model>([&](entity::Entity, runtime::Model& model) {
            if (models.count(model.name)) return;
            auto changed = model;
            if (!meshLibrary.apply(root, manifest, changed, problem))
                std::cerr << "Cannot use the changed mesh " << model.name << ": " << problem << '\n';
            addModel(changed);
            run.kept->ofLevel.insert(model.name);
        });
    };
    std::set<std::string> unknownModels; // reported once
    // The model a module asked for by name; null = unknown, the engine draws its own figure.
    const auto modelNamed = [&](const std::string& name) -> ModelLook* {
        loadModels();
        if (laterModels.erase(name) > 0) loadModel(name);
        const auto found = models.find(name);
        if (found != models.end()) return &found->second;
        if (!name.empty() && unknownModels.insert(name).second) std::cerr << "Unknown model " << name << '\n';
        return nullptr;
    };
    // Dress a figure that shows `frame` of `figure`; no figure or no wears: undress it.
    const auto dressWorn = [&](scene::Node& node, WornLook& worn, const std::vector<runtime::Wear>& wears, const ModelLook* figure, std::size_t frame) {
        const auto same = [](const runtime::Wear& a, const runtime::Wear& b) { return a.model == b.model && a.socket == b.socket && a.shine.x == b.shine.x && a.shine.y == b.shine.y && a.shine.z == b.shine.z; };
        if (worn.figure != figure || worn.wears.size() != wears.size() || !std::equal(wears.begin(), wears.end(), worn.wears.begin(), same)) {
            worn.figure = figure;
            worn.wears = wears;
            worn.pieces.clear();
            if (figure) worn.pieces = runtime::wornPieces(wears, figure->sockets, [&](const std::string& name) { return models.count(name) > 0; });
            for (std::size_t i = worn.pieces.size(); i < worn.parts.size(); ++i) worn.parts[i].entry->mesh = nullptr, worn.parts[i].entry->lod = nullptr;
            for (std::size_t i = 0; i < worn.pieces.size(); ++i) {
                auto& look = models.at(worn.pieces[i].model);
                if (i == worn.parts.size()) worn.parts.push_back({&node.createChild("worn").attach<scene::MeshComponent>().addLodMesh(look.frames[0]), &look});
                auto& part = worn.parts[i];
                part.look = &look;
                dressFigure(*part.entry, look).emissive = look.shine + worn.pieces[i].shine;
                part.entry->mesh = const_cast<fuhgl::render::Mesh*>(&look.frames[0].level(0));
                part.entry->lod = &look.frames[0];
            }
        }
        for (std::size_t i = 0; i < worn.pieces.size(); ++i)
            worn.parts[i].entry->localOffset = runtime::wornPlace(figure->sockets[worn.pieces[i].socket], frame, worn.parts[i].look->fit);
    };
    // The light of a model that stands at `at`, turned by `yaw`.
    const auto lampOf = [](const ModelLook& model, const Vec3& at, float yaw) {
        const auto& l = model.lamp;
        const float c = std::cos(yaw), s = std::sin(yaw);
        return host::TownLamp{at + Vec3{c * l.at[0] + s * l.at[2], l.at[1], c * l.at[2] - s * l.at[0]}, {l.color[0], l.color[1], l.color[2]}, l.intensity, l.radius};
    };
    const auto addSurface = [&](scene::MeshComponent& component, ModelLook& model) {
        if (model.surface.levelCount() == 0) return;
        auto& entry = component.addLodMesh(model.surface);
        if (model.roof >= 0) surfaces.applyRoof(entry, model.roof); else surfaces.applyFacade(entry, model.facade);
    };
    std::vector<NpcLook> npcLooks;
    runtime::ModelMarks modelMarks;          // effects and sounds at moments of a clip
    runtime::AnchoredEffects anchoredEffects; // effects of rules and quests at things that move
    // Defeated figures: the death frames play once, the body lies a while, then the node is reused.
    struct Corpse { scene::Node* node; scene::MeshEntry* entry; ModelLook* model; float time, play, stay; Vec3 from{}, to{}; fuhgl::math::Quat turn{}; runtime::Leave leave; std::vector<runtime::Wear> wears{}; WornLook worn{}; };
    std::vector<Corpse> corpses;
    const auto showCorpse = [&](Corpse& corpse) {
        const auto count = corpse.model->frames.size();
        const auto index = std::min(count - 1, std::size_t(corpse.time / corpse.play * float(count)));
        auto& frame = corpse.model->frames[index];
        corpse.entry->mesh = corpse.time < corpse.stay ? const_cast<fuhgl::render::Mesh*>(&frame.level(0)) : nullptr;
        corpse.entry->lod = &frame;
        if (!corpse.wears.empty() || !corpse.worn.pieces.empty()) dressWorn(*corpse.node, corpse.worn, corpse.wears, corpse.time < corpse.stay ? corpse.model : nullptr, index);
    };
    const auto addCorpse = [&](Vec3 position, fuhgl::math::Quat rotation, ModelLook& model, float play, float stay, bool figure = true, std::optional<Vec3> landing = {}) {
        auto free = std::find_if(corpses.begin(), corpses.end(), [&](const Corpse& c) { return c.time >= c.stay; });
        if (free == corpses.end()) {
            auto& node = graph.root().createChild("corpse");
            auto& entry = node.attach<scene::MeshComponent>().addLodMesh(model.frames[0]);
            corpses.push_back({&node, &entry, &model, 0.f, play, stay});
            free = corpses.end() - 1;
        }
        if (figure) dressFigure(*free->entry, model);
        else dress(*free->entry, model);
        free->entry->emissive = model.shine;
        free->node->translation = position;
        free->node->rotation = rotation;
        free->model = &model;
        free->time = 0.f;
        free->play = play;
        free->stay = stay;
        free->from = free->to = position;
        free->turn = rotation;
        free->leave = {};
        free->wears.clear();
        free->node->scale = {1.f, 1.f, 1.f};
        if (landing) free->to = *landing;
        showCorpse(*free);
        return std::size_t(free - corpses.begin());
    };
    fuhgl::render::MeshData skinned;
    const auto addNpcLook = [&](std::size_t i, const std::string& model) {
        const auto& agent = npcs.agent(i);
        auto& node = graph.root().createChild("npc");
        node.translation = agent.feet;
        node.rotation = fromAxisAngle(agent.yaw, {0.f, 1.f, 0.f});
        auto& component = node.attach<scene::MeshComponent>();
        NpcLook look;
        look.feet = agent.feet;
        look.firstVisual = visuals.size();
        if (auto* own = model.empty() ? nullptr : modelNamed(model)) {
            look.model = own;
            auto& entry = dressFigure(component.addLodMesh(own->frames[0]), *own);
            visuals.push_back({agent.placement, &entry, entry.mesh});
        } else if (humans.add(agent.placement, float(agent.npc.height)) && humans.pose(humans.count() - 1, skinned)) {
            look.human = int(humans.count() - 1);
            npcMeshes.emplace_back();
            npcMeshes.back().setMeshData(runtime::NpcAgents::marker(agent.npc));
            // Own node: a second addMesh on one component would move the first entry.
            auto& disc = node.createChild("marker").attach<scene::MeshComponent>().addMesh(&npcMeshes.back());
            visuals.push_back({agent.placement, &disc, &npcMeshes.back()});
            npcMeshes.emplace_back();
            npcMeshes.back().setMeshData(skinned, fuhgl::Buffer::Usage::DynamicDraw);
            look.mesh = &npcMeshes.back();
            // The avatar faces +Z, an agent at yaw 0 looks along -Z.
            auto& body = component.addMesh(look.mesh);
            body.localOffset = rotateY(3.14159265f) * scale(Vec3{1.f, 1.f, 1.f} * humans.scale(std::size_t(look.human)));
            visuals.push_back({agent.placement, &body, look.mesh});
        } else {
            npcMeshes.emplace_back();
            npcMeshes.back().setMeshData(runtime::NpcAgents::mesh(agent.npc));
            auto& entry = component.addMesh(&npcMeshes.back());
            visuals.push_back({agent.placement, &entry, &npcMeshes.back()});
        }
        look.endVisual = visuals.size();
        npcLooks.push_back(look);
        npcNodes.push_back(&node);
    };
    for (std::size_t i = 0; i < npcs.count(); ++i) addNpcLook(i, "");
    const std::vector<runtime::Wear> nothing;
    // After a tick (seconds > 0) the walk cycle follows the distance moved; a
    // restored or teleported figure (seconds = 0) stands.
    const auto placeNpcNodes = [&](float seconds) {
        for (std::size_t i = 0; i < npcNodes.size(); ++i) {
            const auto& agent = npcs.agent(i);
            auto& look = npcLooks[i];
            if (look.human >= 0) {
                const auto moved = agent.feet - look.feet;
                if (seconds > 0.f && length(moved) < 2.f) humans.advance(std::size_t(look.human), moved, seconds);
                else humans.settle(std::size_t(look.human));
            }
            if (look.model && seconds > 0.f) look.walked += std::min(length(agent.feet - look.feet), 1.f);
            look.feet = agent.feet;
            npcNodes[i]->translation = agent.feet;
            if (look.model && look.model->stride > 0.f) { // walk cycle by distance, blows at a wall by time
                const auto thrower = throwers.find(agent.placement);
                const bool throws = look.strike && thrower != throwers.end() && thrower->second.throwing;
                const bool strikes = throws || (agent.striking && look.strike);
                if (strikes) {
                    if (look.motion && !look.motionState.attacking()) look.struck = 0.f;
                    else look.struck += seconds;
                }
                auto* shownModel = strikes ? look.strike : look.model;
                float phase = throws ? std::min(0.999f, 1.f - thrower->second.cooldown / thrower->second.attack.interval) // one round per throw
                                  : agent.blow >= 0.f ? std::min(0.999f, agent.blow / runtime::NpcAgents::blowSeconds) // lands when the arms come down
                                  : strikes ? look.struck / 1.2f + (look.motion ? 0.f : 0.37f * float(i)) : look.walked / look.model->stride;
                if (look.motion && !agent.removed) {
                    const auto sample = look.motionState.advance(*look.motion, strikes, phase - std::floor(phase), look.walked, seconds);
                    if (sample.restartWalk) look.walked = phase = 0.f;
                    if (sample.variant) {
                        // All module meshes are loaded at spawn; no loading,
                        // dynamic geometry or extra draw is needed in a tick.
                        const auto found = models.find(*sample.variant);
                        if (found != models.end()) {
                            shownModel = &found->second;
                            phase = std::min(sample.phase, .999999f);
                        }
                    }
                }
                // Retain the last displayed mesh/socket pose, not the movement clock or position.
                const bool hold = hud::comfort().hitstop && agent.hitstop.active() && !agent.defeated && !agent.removed && look.shownPose;
                if (hold) shownModel = look.shownPose;
                const auto& shown = *shownModel;
                const auto count = shown.frames.size();
                const auto index = hold ? look.shownFrame : std::size_t((phase - std::floor(phase)) * float(count)) % count;
                look.shownPose = shownModel;
                look.shownFrame = index;
                if (!shown.marks.empty() && !agent.removed) modelMarks.show(agent.placement, {&shown.marks, &shown.sockets, count}, {npcNodes[i]->translation, agent.yaw, {1.f, 1.f, 1.f}, index});
                auto& frame = shown.frames[index];
                if (!look.wears.empty() || !look.worn.pieces.empty()) {
                    const bool there = !agent.removed && look.firstVisual < look.endVisual && !visuals[look.firstVisual].removed;
                    dressWorn(*npcNodes[i], look.worn, there ? look.wears : nothing, there ? &shown : nullptr, index);
                }
                for (auto v = look.firstVisual; v < look.endVisual; ++v) {
                    auto& visual = visuals[v];
                    visual.mesh = const_cast<fuhgl::render::Mesh*>(&frame.level(0));
                    if (!visual.entry->mesh) continue; // hidden
                    visual.entry->mesh = visual.mesh;
                    visual.entry->lod = &frame;
                }
            }
            if (const bool cold = agent.slowLeft > 0.f; cold != look.cold) { // slowed ones shimmer blue
                look.cold = cold;
                for (auto v = look.firstVisual; v < look.endVisual; ++v)
                    visuals[v].entry->emissive = cold ? Vec3{0.02f, 0.14f, 0.26f} : Vec3{};
            }
            npcNodes[i]->rotation = fromAxisAngle(agent.yaw, {0.f, 1.f, 0.f});
        }
    };
    const auto poseHumans = [&] {
        for (const auto& look : npcLooks)
            if (look.human >= 0 && look.mesh->vertexCount() > 0 && humans.pose(std::size_t(look.human), skinned))
                look.mesh->setMeshData(skinned, fuhgl::Buffer::Usage::DynamicDraw);
    };
    if (npcs.grid().cut()) std::cerr << "The placements lie farther apart than figures can walk (192 m): some may stand outside. landscape.walkAll covers the whole level\n";
    if (npcs.grid().walkableCount())
        std::cout << "NPCs: " << npcs.count() << ", walkable cells " << npcs.grid().walkableCount() << '\n';
    std::cout << "Spawn at " << spawn.state.feet.x << ", " << spawn.state.feet.y << ", " << spawn.state.feet.z
              << "; resident chunks: " << collision.activeChunkCount() << '\n';

    fuhgl::render::Mesh playerMesh;
    const auto& settings = controller.settings();
    playerMesh.setMeshData(runtime::PlayObjects::characterMesh(settings, objects.bodies().usingBullet()));
    auto& playerNode = graph.root().createChild("player");
    playerNode.translation = spawn.state.feet;
    auto& playerEntry = playerNode.attach<scene::MeshComponent>().addMesh(&playerMesh);
    playerEntry.localOffset = translate({0.f, settings.height * 0.5f, 0.f});
    const auto player = registry.create();
    if (!bindings.bind(player, playerNode) || !registry.emplace<Motion>(player, Motion{})) return 1;
    std::uint64_t ticks = 0;
    const auto refreshHidden = [&] {
        for (auto& visual : visuals) visual.entry->mesh = visual.removed || logic.hidden(visual.placement) ? nullptr : visual.mesh;
        for (const auto& box : propBoxes) collision.setBoxLayer(box.second, logic.hidden(box.first) ? 0 : physics::staticLayer);
    };
    {
        std::string resumeError; // keepLevels: a kept rule state of this level goes on
        if (!pending && logic.resumeLevel(level.id, resumeError)) refreshHidden();
        else if (!resumeError.empty()) { std::cerr << "Cannot resume level " << level.id << ": " << resumeError << '\n'; return 1; }
    }
    const bool saveSupported = (!nativeModules.active() || (run.game && nativeModules.savable()));
    if (pending && !saveSupported) {
        std::cerr << "A native module has no saved state\n";
        return 1;
    }
    const auto fingerprint = runtime::levelFingerprint(level, manifest);
    std::string loadNotice; ///< shown once the level runs
    if (pending) { // F9: the quick save goes into this fresh run
        const bool changed = pending->levelFingerprint != fingerprint;
        const auto fitted = runtime::fitSaveGame(*pending, objects, logic, isDungeon ? &doors : nullptr, npcs.states(), run.game ? &*run.game : nullptr);
        if (changed || fitted) std::cout << "The save game is from an older version, " << fitted << " things were fitted\n";
        if (pending->fromBackup) loadNotice = runtime::text("engine.save.backup"), std::cout << "Loaded the backup of the save game\n";
        else if (changed) loadNotice = runtime::text("engine.save.older");
        if ((!pending->npcs.empty() && !npcs.canRestore(pending->npcs, error)) ||
            !runtime::applySaveGame(*pending, objects, collision, logic, isDungeon ? &doors : nullptr, error) ||
            (!pending->npcs.empty() && !npcs.restore(pending->npcs, error))) {
            std::cerr << "Cannot load the save game: " << error << '\n'; return 1;
        }
        // The game part (items, game variables) last: it overrides the level part's old outcome.
        if (run.game && pending->game.isObject() && !run.state->restore(pending->game, *run.game, error)) {
            std::cerr << "Cannot load the game state: " << error << '\n'; return 1;
        }
        refreshHidden();
        placeNpcNodes(0.f);
        for (std::size_t d = 0; d < doors.count(); ++d)
            if (doors.prop(d) < propNodes.size() && propNodes[doors.prop(d)]) propNodes[doors.prop(d)]->translation = doors.position(d);
        physics::CharacterState character = pending->player;
        if (streaming && !streaming->ensure(character.feet)) { std::cerr << "Chunk streaming failed\n"; return 1; }
        if (changed && !controller.stands(collision, character)) { // something was built where the player stood
            character = {playerNode.translation, 0.f, true};
            if (streaming && !streaming->ensure(character.feet)) { std::cerr << "Chunk streaming failed\n"; return 1; }
        }
        objects.alignPlayer(collision, controller, character);
        playerNode.translation = character.feet;
        *registry.get<Motion>(player) = Motion{character.verticalVelocity, character.grounded};
        for (std::size_t i = 0; i < bodyNodes.size(); ++i) {
            bodyNodes[i]->translation = objects.bodies().state(i).center;
            bodyNodes[i]->rotation = objects.bodies().state(i).orientation;
        }
        ticks = pending->tick;
        std::vector<std::string> report; // starts a new observation timeline, too
        if (!run.quests.restore(pending->narrative, error, report)) { std::cerr << "Cannot load the quests: " << error << '\n'; return 1; }
        for (const auto& line : report) std::cout << line << '\n';
        std::cout << "Loaded save game at tick " << ticks << '\n';
    }
    if (run.loading) run.loading->step(host::LoadingScreen::Models);
    if (nativeModules.active()) {
        registry.emplace<runtime::CurrentLevel>(registry.create(), runtime::CurrentLevel{level.id, isDungeon, run.startAt, run.mode});
        if (run.state && !nativeModules.load(registry, run.state->modules, error)) { std::cerr << error << '\n'; return 1; }
    }
    if (!nativeModules.refresh(registry, error)) { std::cerr << error << '\n'; return 1; }
    if (nativeModules.active()) loadModels(); // now, not while the first picture is drawn
    run.simplifier.save();
    auto& effectParticles = run.kept->effectParticles;
    runtime::EffectMeshDraws effectMeshes;
    runtime::EffectSounds effectSounds;
    effectSounds.setNext(&effectParticles);
    effectSounds.setAudio(&playAudio);
    runtime::EffectPool effects; // destroyed before its context-owned sink
    // Decide before any window starts; Standard must never borrow decal textures.
    effectParticles.setDecalPresentationEnabled(high && high->decalsEnabled()); effectParticles.setFireStandIn(!high);
    effectParticles.forgetTrails();
    runtime::EffectShake effectShake; // gets its camera below
    effectShake.setNext(&effectSounds);
    effects.setSink(&effectShake);
    if (std::any_of(manifest.assets.begin(), manifest.assets.end(), [](const auto& asset) {
            return project::isEffectPath(asset.path);
        }) && !(run.useImportedEffectCache ? effects.loadImportedCatalog(root, manifest, error) :
                                            effects.loadCatalog(root, manifest, error, run.effectAssets))) {
        std::cerr << "Cannot load effects: " << error << '\n'; return 1;
    }
    for (const auto& note : effects.notes()) std::cerr << "Effect asset left out: " << note << '\n';
    for (const auto& note : playAudio.notes()) std::cerr << "Effect sound left out: " << note << '\n';
    // Compile and allocate common particle/ribbon resources before the first
    // combat action, rather than in a gameplay frame. Keep them between levels.
    if (!once && effects.recipeCount() && runtime::isOn(graphics, "particles")) {
        constexpr std::size_t warmParticleSystems = 8;
        if (effectParticles.allocatedCount() < warmParticleSystems)
            effectParticles.warmUp(warmParticleSystems);
    }
    if (run.useImportedEffectCache && effects.recipeCount())
        std::cout << "VFX: loaded " << effects.recipeCount() << " recipes from existing import cache\n";
    std::optional<Vec3> viewedFrom; ///< the camera of the last picture, for the effect budget
    const auto effectBudget = [&] {
        return runtime::effectBudget({runtime::EffectParticleRenderer::computed(), high != nullptr, high ? high->savings() : standardLook.savings(),
                                      int(std::lround(runtime::shareOf(graphics, "effects") * 100.f)), runtime::isOn(graphics, "particles"), hud::comfort().flashes}, viewedFrom);
    };
    const auto startPreviews = [&] {
        for (const auto& preview : previews) {
            runtime::EffectHandle handle;
            if (!effects.start(preview.asset, preview.position, handle, error)) {
                std::cerr << "Cannot start effect: " << error << '\n'; return false;
            }
        }
        return true;
    };
    if (!startPreviews()) return 1;
    if (run.replayEffectPreview) {
        // Warm the actual render sink, stop all preview instances, then
        // borrow its idle systems again. Do not advance gameplay twice.
        for (int tick = 0; tick < 60; ++tick)
            if (!effects.advance(1.0/60)) return 1;
        effects.clear(), modelMarks.clear(), anchoredEffects.clear();
        if (!startPreviews()) return 1;
    }

    entity::SystemSchedule systems;
    gameplay::ThirdPersonCamera camera;
    auto& window = application.window();
    camera.attach(window);
    camera.lookAlong(spawn.direction); // start looking where the spawn faces
    camera.setMode(gameplay::CameraMode(int(level.camera))); // the level's start camera (same order)
    bool jumpPressed = false, interactPressed = false, failed = false, savePressed = false;
    std::optional<Vec3> testWay; ///< --pick walk:ID: where the figure goes instead of straight on
    int itemKey = 0; ///< use key 1 .. 9 pressed since the last tick
    struct ZoneMessage { std::uint64_t tick; std::string text; };
    std::vector<ZoneMessage> zoneMessages; ///< trigger zone messages, shown on the HUD for 4 s
    if (!loadNotice.empty()) zoneMessages.push_back({ticks, loadNotice});
    // Start screen and pause menu (Esc). While one is open the game stands still.
    runtime::PlayMenu menu;
    const auto saveFolder = runtime::saveGameDirectory(manifest.projectId);
    const auto hasSave = [&](const std::string& slot) {
        if (!saveSupported) return false;
        const auto slots = runtime::listSaveGames(saveFolder);
        return std::find(slots.begin(), slots.end(), slot) != slots.end();
    };
    const auto canLoad = [&] { return hasSave(run.slot()); };
    std::vector<std::vector<std::string>> startLevels; ///< by mode, as the menu shows them
    if (run.game && saveSupported) {
        std::vector<runtime::MenuMode> modes;
        for (const auto& mode : run.game->modes) {
            modes.push_back({mode.title, {}, hasSave("quick-" + mode.id)});
            const auto open = moduleCatalog.openStarts(manifest, mode.id);
            startLevels.emplace_back();
            for (const auto& start : mode.starts) {
                if (open && !open->levels.count(start.level)) continue;
                modes.back().starts.push_back(start.title);
                startLevels.back().push_back(start.level);
            }
            if (open) modes.back().hint = open->hint;
        }
        menu.setModes(std::move(modes));
    }
    // Volumes: chosen in the menu, kept for the next start.
    auto volumes = once ? runtime::SoundSettings{} : runtime::loadSoundSettings(saveFolder);
    const auto applyVolumes = [&] { playAudio.setVolume(float(volumes.music) / 10.f, float(volumes.sounds) / 10.f); };
    applyVolumes();
    const auto adjustVolume = [&](int delta, bool wrap = false) {
        if (!menu.adjust(delta, wrap)) return false;
        volumes = {menu.musicVolume(), menu.soundVolume()};
        applyVolumes();
        if (!once) runtime::saveSoundSettings(saveFolder, volumes);
        if (playAudio.game()) playAudio.game()->play("ui.click");
        return true;
    };
    if (playAudio.active()) menu.setVolumes(volumes.music, volumes.sounds);
    const auto nameResolution = [&] { // what the choice means on this screen
        for (auto& option : graphics)
            if (option.id == "resolution") {
                const float share = runtime::resolutionShare(graphics);
                option.detail = share > 0.f ? std::to_string(int(float(window.framebufferWidth()) * share)) + " x " + std::to_string(int(float(window.framebufferHeight()) * share)) : "";
            }
        menu.setGraphics(graphics);
    };
    nameResolution();
    const auto applyGraphics = [&] { // at once, the picture behind the menu shows it
        const bool simpleBefore = runtime::isOn(graphics, "simple");
        graphics = menu.graphics();
        if (const bool full = runtime::isOn(graphics, "fullscreen"); !once && full != window.fullscreen() && !window.setFullscreen(full)) {
            for (auto& option : graphics) if (option.id == "fullscreen") option.on = window.fullscreen();
            menu.setNotice(runtime::text("engine.graphics.nofullscreen"));
        }
        if (runtime::isOn(graphics, "simple") != simpleBefore) menu.setNotice(runtime::text("engine.graphics.later"));
        if (!once && !runtime::saveGraphics(graphicsFolder, high != nullptr, graphics)) menu.setNotice(runtime::text("engine.settings.failed"));
        const bool ground = standardLook.ground();
        standardLook.setOptions(graphics);
        if (high) high->setOptions(graphics);
        // Turning effects off immediately releases their decal leases. Old
        // windows are not retried when the presentation is enabled again.
        effectParticles.setDecalPresentationEnabled(high && high->decalsEnabled()); effectParticles.setFireStandIn(!high);
        nameResolution();
        if (high && living) living->setGrass(runtime::isOn(graphics, "grass"));
        if (!high && streaming && level.world && level.world->landscape && ground != standardLook.ground())
            streaming->forEachMesh([&](scene::MeshEntry& entry, fuhglgraphics::world::ChunkMeshKind kind, int) {
                if (kind != fuhglgraphics::world::ChunkMeshKind::Terrain) return;
                if (standardLook.ground()) { surfaces.applyTurf(entry); return; }
                entry.albedoTexture = entry.normalMap = entry.heightMap = nullptr;
                entry.albedo = {1.f, 1.f, 1.f};
            });
    };
    runtime::KeyMap keys; // chosen in the menu; everything below asks for the key a control had at first
    if (run.game) for (const auto& control : run.game->controls) keys.add(control.key, control.title, control.pad);
    runtime::PadPilot pilot;
    for (const auto& control : keys.controls()) if (!control.pad.empty()) pilot.bind(control.pad, control.first);
    bool padInUse = run.kept->padInUse; ///< the last thing used was a controller: texts name its buttons, the pointer is drawn
    if (!once) keys.load(saveFolder);
    keys.announce(padInUse);
    menu.setControls(keys.controls());
    const auto keepKeys = [&] {
        keys.announce(padInUse);
        menu.setControls(keys.controls());
        if (!once && !keys.save(saveFolder)) menu.setNotice(runtime::text("engine.settings.failed"));
    };
    runtime::CameraReaction cameraReaction;
    std::string missingInScene;
    const auto seenFile = saveFolder / "scenes.txt"; // one asset ID per line
    if (!once) {
        std::set<std::string> seen;
        std::ifstream in(seenFile);
        for (std::string line; seen.size() < 4096 && std::getline(in, line);) if (!line.empty() && line.size() <= 128) seen.insert(line);
        cinematics.setSeen(std::move(seen));
    }
    std::vector<std::pair<std::string, std::string>> sceneNews; // for the rules of the next step
    bool sceneHeld = false; // a scene held the world: then nobody walks in a smoke test
    double heldSeconds = 0.0; // how long scenes held it: rain, flames and wind went on
    std::optional<project::CinematicSky> sceneSky; // what the running scene wants of the weather
    if (pending && pending->scene.isObject()) { // saved in the middle of a scene: it goes on there
        const auto& kept = pending->scene;
        if (kept.contains("running") && !cinematics.restore(kept.at("running"), error)) { std::cerr << error << '\n'; return 1; }
        if (kept.contains("news") && kept.at("news").isArray())
            for (const auto& one : kept.at("news").arr) {
                if (!one.isArray() || one.arr.size() != 2 || !one.arr[0].isString() || !one.arr[1].isString() || sceneNews.size() >= 1024) continue;
                sceneNews.emplace_back(one.arr[0].str, one.arr[1].str);
                if (!nativeModules.active()) continue; // the modules have not heard it either
                if (one.arr[0].str == "cinematic_event") registry.emplace<runtime::CinematicEvent>(registry.create(), runtime::CinematicEvent{cinematics.current(), one.arr[1].str, 0, false});
                else registry.emplace<runtime::CinematicEnded>(registry.create(), runtime::CinematicEnded{one.arr[1].str, 0, runtime::CinematicOutcome::Finished});
            }
        if (cinematics.playing()) std::cout << "Cinematic goes on: " << cinematics.current() << " at " << int(cinematics.clock().milliseconds()) << " ms\n";
    }
    auto comfort = runtime::comfortOptions();
    if (!once) runtime::loadComfort(saveFolder, comfort);
    if (!run.comfort.empty() && !runtime::changeGraphics(comfort, run.comfort, error)) { std::cerr << error << '\n'; return 1; }
    const auto showComfort = [&] {
        if (!runtime::isOn(comfort, "camerareactions")) cameraReaction.clear();
        hud::setComfort({runtime::shareOf(comfort, "textsize"), runtime::isOn(comfort, "clearcolours"), runtime::isOn(comfort, "flashes"), runtime::isOn(comfort, "hitstop")});
    };
    showComfort();
    menu.setComfort(comfort);
    const auto applyComfort = [&] {
        comfort = menu.comfort();
        showComfort();
        if (!once && !runtime::saveComfort(saveFolder, comfort)) menu.setNotice(runtime::text("engine.settings.failed"));
    };
    const auto nameLanguage = [&] {
        for (const auto& one : runtime::languages()) if (runtime::languages().size() > 1 && one.id == runtime::language()) menu.setLanguage(one.name);
    };
    nameLanguage();
    if (showTitle && !once) menu.openTitle(manifest.name, canLoad(), run.game ? run.game->credits : std::vector<std::string>{});
    // The start screen can lead to another mode: this run was only its background then.
    const auto chooseMode = [&] {
        if (menu.chosenMode() < 0 || !run.game) return;
        const auto& mode = run.game->modes[std::size_t(menu.chosenMode())];
        run.mode = mode.id;
        const auto& levels = startLevels[std::size_t(menu.chosenMode())];
        const auto start = std::size_t(std::max(0, menu.chosenStart()));
        run.modeLevel = start < levels.size() ? levels[start] : mode.starts.front().level; // loading: the save game knows its level
    };
    std::vector<std::string> replays; ///< scenes in the menu
    std::function<runtime::CinematicStage()> sceneStage;
    const auto openPause = [&] {
        replays = sceneStage && !cinematics.playing() ? cinematics.replays(sceneStage()) : std::vector<std::string>{};
        std::vector<std::string> titles;
        for (const auto& id : replays) titles.push_back(cinematics.find(id)->name);
        menu.setScenes(cinematics.skippable(), std::move(titles));
        menu.openPause(canLoad(), saveSupported);
    };
    // The host and the module share one fresh-run path. Scripted inputs use
    // run.again to hand the remaining picks to the new registry.
    const auto requestFreshRun = [&](bool toTitle) {
        run.toTitle = toTitle;
        run.again = true;
        std::cout << (toTitle ? "Back to the start screen\n" : "Once more\n");
        if (!once) { restart = true; window.setShouldClose(true); }
    };
    const auto menuAction = [&](runtime::MenuAction action) {
        switch (action) {
        case runtime::MenuAction::Title: run.toTitle = restart = true; window.setShouldClose(true); break;
        case runtime::MenuAction::Skip: cinematics.press(), cinematics.press(); break; // asked for it in so many words
        case runtime::MenuAction::Replay: if (const auto at = std::size_t(std::max(0, menu.chosenScene())); at < replays.size()) cinematics.playAgain(replays[at]); break;
        case runtime::MenuAction::Save: if (saveSupported) savePressed = true; break; // handled by the next update
        case runtime::MenuAction::Load: if (saveSupported) { restart = loadRequested = true; window.setShouldClose(true); } break;
        case runtime::MenuAction::NewGame: restart = true; window.setShouldClose(true); break;
        case runtime::MenuAction::Quit: restart = false; window.setShouldClose(true); break;
        default: break;
        }
    };
    const auto activateMenu = [&] {
        if (adjustVolume(1, true)) return;
        if (playAudio.game()) playAudio.game()->play("ui.click");
        const bool fromTitle = menu.screen() == runtime::MenuScreen::Title;
        const auto action = menu.activate();
        if (fromTitle && (action == runtime::MenuAction::NewGame || action == runtime::MenuAction::Load)) chooseMode();
        if (action == runtime::MenuAction::Toggle) return menu.onComfortPage() ? applyComfort() : applyGraphics();
        if (action == runtime::MenuAction::Assign) return;
        if (action == runtime::MenuAction::Defaults) { keys.reset(); return keepKeys(); }
        if (action == runtime::MenuAction::Language) { // the next one, at once
            const auto& all = runtime::languages();
            const auto now = std::find_if(all.begin(), all.end(), [](const auto& one) { return one.id == runtime::language(); });
            runtime::setLanguage(now == all.end() || now + 1 == all.end() ? all.front().id : (now + 1)->id);
            nameLanguage();
            keys.announce(padInUse);
            menu.relabel();
            if (!once && !runtime::saveLanguage(saveFolder, runtime::language())) menu.setNotice(runtime::text("engine.settings.failed"));
            return;
        }
        if (fromTitle && action == runtime::MenuAction::NewGame && run.mode.empty()) return; // "Spielen" starts this fresh run
        menuAction(action);
    };
    double cursorX = 0.0, cursorY = 0.0;
    // TD-03: a module's StrategyView switches to a free camera; Tab toggles back to the figure.
    runtime::StrategyCamera strategy;
    bool hasStrategy = false, figureView = false;
    bool followHero = false; ///< the strategy camera stays with the hero
    runtime::FollowCamera chase; ///< StrategyView::follow: always at the hero, gives way to walls
    bool cameraByHand = false;   ///< look: and view: of --pick win
    double heldFor = -1.0;       ///< seconds the left button is down after a click on the ground, < 0 = not
    std::vector<Vec3> crowns;    ///< x, z and height of trees, what may hide the hero
    const auto heroOf = [&] {
        runtime::Hero* found = nullptr;
        registry.each<runtime::Hero>([&](entity::Entity, runtime::Hero& hero) { found = &hero; });
        return found;
    };
    const auto strategic = [&] { return hasStrategy && !figureView; };
    float wheel = 0.f;
    bool turning = false; ///< right mouse button held: turn and tilt the strategy camera
    std::string selected; ///< id of the clicked PickTarget, empty when none
    const auto pickSpheres = [&] {
        std::vector<runtime::PickSphere> spheres;
        registry.each<runtime::PickTarget>([&](entity::Entity, runtime::PickTarget& target) {
            const auto anchor = anchors.find(target.id);
            if (target.active && anchor != anchors.end()) spheres.push_back({target.id, anchor->second, target.radius});
        });
        return spheres;
    };
    // Every PickTarget is visible as a flat cylinder; the selected one is green.
    std::map<std::string, fuhgl::render::Mesh> targetMeshes;
    std::map<std::string, scene::Node*> targetNodes;
    std::string activeTargets; ///< which were clickable when last painted
    const auto listTargets = [&] {
        std::string all;
        registry.each<runtime::PickTarget>([&](entity::Entity, runtime::PickTarget& target) { if (target.active) all += target.id + ' '; });
        return all;
    };
    const auto paintTargets = [&] {
        activeTargets = listTargets();
        const auto spheres = pickSpheres();
        if (std::none_of(spheres.begin(), spheres.end(), [&](const auto& sphere) { return sphere.id == selected; })) selected.clear();
        for (auto& [id, node] : targetNodes)
            if (std::none_of(spheres.begin(), spheres.end(), [&](const auto& sphere) { return sphere.id == id; })) node->translation.y = -5000.f;
        std::map<std::string, bool> marked;
        registry.each<runtime::PickTarget>([&](entity::Entity, runtime::PickTarget& target) { marked[target.id] = target.marked; });
        for (const auto& sphere : spheres) {
            auto found = targetMeshes.find(sphere.id);
            const bool fresh = found == targetMeshes.end();
            if (fresh) found = targetMeshes.try_emplace(sphere.id).first;
            physics::BodySettings disc;
            disc.shape = physics::BodyShape::Cylinder;
            disc.halfExtents = {sphere.radius, 0.15f, sphere.radius}; // below a module's own model
            found->second.setMeshData(runtime::PlayObjects::bodyMesh(
                disc, sphere.id == selected ? Vec3{0.2f, 0.6f, 0.25f} : Vec3{0.5f, 0.43f, 0.3f}));
            const Vec3 shown = marked[sphere.id] || sphere.id == selected ? sphere.center : sphere.center - Vec3{0.f, 5000.f, 0.f}; // far below, a dungeon has no ground
            if (!fresh) { targetNodes[sphere.id]->translation = shown; continue; }
            auto& node = graph.root().createChild("pick-target");
            targetNodes[sphere.id] = &node;
            node.translation = shown;
            node.attach<scene::MeshComponent>().addMesh(&found->second);
        }
    };
    // Free building: where the ghost of a `Siting` stands and whether it fits there.
    const auto sitingOf = [&] {
        runtime::Siting* found = nullptr;
        registry.each<runtime::Siting>([&](entity::Entity, runtime::Siting& siting) { found = &siting; });
        return found;
    };
    const auto tryPlace = [&](const runtime::Siting& siting, Vec3& at) {
        if (!runtime::siteFits(npcs.grid(), at, siting) || !runtime::siteClear(collision, at, siting)) return false;
        const float own = std::max(siting.halfX, siting.halfZ);
        bool free = true;
        registry.each<runtime::PickTarget>([&](entity::Entity, runtime::PickTarget& target) {
            const auto anchor = anchors.find(target.id);
            if (anchor != anchors.end()) free = free && std::hypot(anchor->second.x - at.x, anchor->second.z - at.z) >= own + target.radius + siting.apart;
        });
        registry.each<runtime::Prop>([&](entity::Entity, runtime::Prop& prop) { // lanterns and the like have no collision
            const auto anchor = anchors.find(prop.at);
            if (anchor != anchors.end() && !prop.model.empty()) free = free && std::hypot(anchor->second.x - at.x, anchor->second.z - at.z) >= own + 0.6f;
        });
        for (const auto& [id, metres] : siting.away)
            if (const auto anchor = anchors.find(id); anchor != anchors.end()) free = free && std::hypot(anchor->second.x - at.x, anchor->second.z - at.z) >= metres;
        return free;
    };
    // Lines, e.g. walls: the pieces from the start to `to`, or a single one there as long as none is chosen.
    const auto snapped = [&](Vec3 at, const runtime::Siting& siting) {
        float nearest = siting.snap;
        Vec3 end = at;
        registry.each<runtime::Obstacle>([&](entity::Entity, runtime::Obstacle& obstacle) {
            const auto anchor = anchors.find(obstacle.at);
            if (anchor == anchors.end() || obstacle.halfX < 2.f * obstacle.halfZ) return;
            const float turn = anchorTurns[obstacle.at];
            for (const float side : {-1.f, 1.f}) {
                const Vec3 tip = anchor->second + Vec3{std::cos(turn), 0.f, -std::sin(turn)} * (side * obstacle.halfX);
                if (const float far = std::hypot(tip.x - at.x, tip.z - at.z); far < nearest) nearest = far, end = tip;
            }
        });
        return end;
    };
    const auto tryLine = [&](const runtime::Siting& siting, Vec3& at) {
        at = snapped(at, siting);
        std::vector<runtime::SitePiece> pieces;
        if (siting.started) pieces = runtime::linePieces(siting.from, at, siting);
        else { // only shows what will be built; the start may touch a wall or a house
            int x = 0, z = 0;
            pieces.push_back({{at.x, world.heightAt(at.x, at.z), at.z}, siting.turn, npcs.grid().nearestWalkable(at, 3, x, z)});
            return pieces;
        }
        std::set<std::string> known; // things with a PickTarget are left to `away`; what stands closes the grid anyway
        registry.each<runtime::PickTarget>([&](entity::Entity, runtime::PickTarget& target) { known.insert(target.id); });
        for (auto& piece : pieces) {
            if (!runtime::pieceFits(npcs.grid(), collision, piece, siting)) { piece.at.y = world.heightAt(piece.at.x, piece.at.z); continue; }
            const auto keep = [&](const std::string& id, float metres) {
                if (const auto anchor = anchors.find(id); anchor != anchors.end()) piece.fits = piece.fits && runtime::pieceDistance(piece, siting, anchor->second) >= metres;
            };
            for (const auto& [id, metres] : siting.away) keep(id, metres);
            registry.each<runtime::Prop>([&](entity::Entity, runtime::Prop& prop) { if (!prop.model.empty() && !known.count(prop.at)) keep(prop.at, siting.halfZ + 0.6f); });
        }
        return pieces;
    };
    const auto siteAt = [&](const runtime::Siting& siting, Vec3 at, runtime::Picked& picked) {
        picked.ground = true;
        picked.at = at;
        if (siting.piece <= 0.f) { picked.fits = tryPlace(siting, picked.at); return; }
        picked.pieces = tryLine(siting, picked.at);
        picked.fits = std::any_of(picked.pieces.begin(), picked.pieces.end(), [](const auto& piece) { return piece.fits; });
    };
    bool dragging = false; ///< the button went down where a line starts
    const auto click = [&](float x, float y, float aspect) {
        const auto spheres = pickSpheres();
        selected = runtime::pick(strategy.eye(), strategy.rayDirection(x, y, aspect), spheres);
        if (const auto* siting = sitingOf(); siting && siting->started) selected.clear(); // a line ends where the mouse is, whatever stands there
        runtime::Picked picked{selected};
        if (const auto* siting = selected.empty() ? sitingOf() : nullptr) { // a place for something new
            const Vec3 from = strategy.eye(), way = strategy.rayDirection(x, y, aspect);
            physics::RayHit hit;
            if (collision.raycast(from, from + way * 800.f, hit, physics::terrainLayer | physics::staticLayer)) {
                dragging = siting->piece > 0.f && !siting->started;
                siteAt(*siting, hit.position, picked);
            }
            registry.emplace<runtime::Picked>(registry.create(), std::move(picked));
            paintTargets();
            return;
        }
        if (selected.empty() && heroOf()) { // an order for the hero
            const Vec3 from = strategy.eye(), way = strategy.rayDirection(x, y, aspect);
            picked.npc = runtime::pickNpc(npcs, from, way);
            physics::RayHit hit;
            if (picked.npc.empty() && collision.raycast(from, from + way * 800.f, hit, physics::terrainLayer | physics::staticLayer)) {
                picked.ground = true;
                picked.at = hit.position;
            }
        }
        heldFor = picked.ground ? 0.0 : -1.0;
        registry.emplace<runtime::Picked>(registry.create(), std::move(picked));
        paintTargets();
    };
    // While the button stays down the hero keeps walking towards the mouse.
    const auto steer = [&](double seconds) {
        const auto* hero = heroOf();
        if (heldFor < 0.0 || !chase.active() || !hero || window.width() <= 0 || window.height() <= 0) return;
        const double before = heldFor;
        heldFor += seconds;
        if (before < 0.25 || int(before * 6.0) == int(heldFor * 6.0)) return; // first a click, then six times a second
        const Vec3 from = strategy.eye(), way = strategy.rayDirection(float(cursorX) / float(window.width()), float(cursorY) / float(window.height()),
                                                                      float(window.width()) / float(window.height()));
        physics::RayHit hit;
        if (!collision.raycast(from, from + way * 200.f, hit, physics::terrainLayer | physics::staticLayer) || length(hit.position - hero->feet) < 1.f) return;
        runtime::Picked picked;
        picked.ground = true;
        picked.at = hit.position;
        registry.emplace<runtime::Picked>(registry.create(), std::move(picked));
    };
    // Damage pops up above whom it hit: NPCs, the hero, obstacles with health.
    runtime::DamageNumbers damageNumbers;
    const auto watchDamage = [&](float seconds) {
        if (!nativeModules.hud() || !nativeModules.hud()->damageNumbers) return;
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& agent = npcs.agent(i);
            damageNumbers.watch("npc " + std::to_string(i) + ' ' + agent.placement, agent.health, agent.feet + Vec3{0.f, 2.1f, 0.f}, false, agent.criticalHits);
        }
        if (const auto* hero = heroOf(); hero && hero->placed) damageNumbers.watch("hero", hero->health, hero->feet + Vec3{0.f, 2.1f, 0.f}, true);
        registry.each<runtime::Obstacle>([&](entity::Entity, runtime::Obstacle& obstacle) {
            const auto anchor = anchors.find(obstacle.at);
            if (anchor != anchors.end()) damageNumbers.watch("at " + obstacle.at, obstacle.health, anchor->second + Vec3{0.f, obstacle.top, 0.f}, true);
        });
        damageNumbers.step(seconds);
    };
    if (!run.kept->hud) run.kept->hud = std::make_unique<runtime::HudRenderer>();
    auto& hudRenderer = *run.kept->hud; ///< filled with the renderer
    bool journalOpen = false;
    std::pair<std::uint64_t, std::uint64_t> heardOffer{}; ///< instance and activation whose voice was played
    std::set<std::string> speakerPictures;
    for (const auto& picture : nativeModules.hudPictures()) if (picture.name.rfind("speaker.", 0) == 0) speakerPictures.insert(picture.name);
    /// What is drawn and clicked: the HUD of the module with what the quests say.
    const auto shownHud = [&]() -> std::optional<hud::GameHud> {
        std::optional<hud::GameHud> shown = nativeModules.hud();
        if (!run.quests.enabled()) return shown;
        const auto& quests = run.quests.runtime();
        const auto* offer = runtime::shownQuestOffer(quests);
        if (!shown && !offer && quests.journal().empty()) return shown;
        if (!shown) shown.emplace();
        if (offer) runtime::showQuestOffer(*shown, *offer, speakerPictures.count("speaker." + offer->speaker) != 0);
        runtime::showQuestGoal(*shown, quests);
        if (!nativeModules.hud() && !quests.journal().empty()) { // a module offers it where it likes: button "quest.journal"
            hud::HudButton journal;
            journal.id = "quest.journal", journal.title = runtime::text("engine.quest.journal"), journal.key = "J";
            shown->corner.push_back(std::move(journal));
        }
        if (journalOpen && !shown->board) shown->board = runtime::questJournal(quests);
        return shown;
    };
    const auto answerQuest = [&](const std::optional<runtime::QuestDecision>& decision) {
        std::string late; // answered twice or already over: nothing to do
        return decision && run.quests.decide(*decision, late);
    };
    // The module's drawn HUD: buttons answer before the world does.
    const auto pressHud = [&](const std::string& id) {
        if (id == "quest.journal") { journalOpen = !journalOpen; return; }
        if (id.rfind("quest.", 0) == 0)
            if (const auto* offer = runtime::shownQuestOffer(run.quests.runtime()); offer && answerQuest(runtime::questAnswer(*offer, id))) return;
        if (id == "engine.follow") followHero = !followHero;
        else registry.emplace<runtime::Command>(registry.create(), runtime::Command{"hud." + id});
    };
    std::string shownItem; ///< --pick tip:ID: the mouse of a test rests on this
    const auto clickHud = [&](double x, double y, bool second = false) { // window coordinates; `second`: the right button, only for items of an inventory
        const auto shown = shownHud();
        if (!shown || window.width() <= 0 || window.height() <= 0) return false;
        const auto layout = hud::layoutGameHud(*shown, hudRenderer.font(), window.framebufferWidth(), window.framebufferHeight());
        const float px = float(x) * float(window.framebufferWidth()) / float(window.width()), py = float(y) * float(window.framebufferHeight()) / float(window.height());
        if (second && !hud::hudItemAt(*shown, layout, px, py)) return bool(shown->inventory);
        const auto* button = hud::hudButtonAt(*shown, layout, px, py);
        if (button && playAudio.game()) playAudio.game()->play(button->enabled ? "ui.click" : "ui.denied");
        if (button && button->enabled) pressHud(std::string(button->id) + (second ? ".alt" : ""));
        return hud::hudCovers(*shown, layout, px, py);
    };
    const auto menuScale = [&] { return std::max(1.f, float(window.framebufferHeight()) / 540.f); };
    const auto itemAt = [&](double x, double y) {
        // Cursor in window coordinates, the menu in framebuffer pixels.
        const float sx = window.width() > 0 ? float(window.framebufferWidth()) / float(window.width()) : 1.f;
        const float sy = window.height() > 0 ? float(window.framebufferHeight()) / float(window.height()) : 1.f;
        const auto rects = runtime::menuItemRects(menu, window.framebufferWidth(), window.framebufferHeight(), menuScale());
        for (std::size_t i = 0; i < rects.size(); ++i)
            if (rects[i].contains(float(x) * sx, float(y) * sy)) return int(i);
        return -1;
    };
    const auto usePad = [&](bool pad) {
        if (pad == padInUse) return;
        run.kept->padInUse = padInUse = pad;
        keys.announce(pad);
    };
    // New capture is deliberate (a mouse click), never an automatic side effect
    // of entering a level or regaining focus. The Core owns the native grab.
    host::MouseLookState mouseLook;
    bool pendingPrimary = false; ///< coalesce native presses until the next fixed tick
    const auto wantsPointerCommands = [&] {
        bool enabled = false;
        registry.each<runtime::PointerCommands>([&](entity::Entity, runtime::PointerCommands& request) { enabled = enabled || request.enabled; });
        return nativeModules.active() && enabled;
    };
    const auto captureAllowed = [&] {
        const bool eyes = !strategic() && camera.mode() == gameplay::CameraMode::Eyes;
        const bool interactive = !once && !failed && !run.next && logic.outcome() == runtime::GameOutcome::Playing;
        bool blocked = menu.open() || cinematics.playing() || journalOpen;
        if (interactive && eyes && !blocked && !padInUse)
            if (const auto hud = shownHud()) blocked = bool(hud->board || hud->inventory || hud->dialog);
        return host::allowsMouseLook({interactive, eyes, blocked, padInUse});
    };
    const auto synchronizePointer = [&] {
        if (window.pointerLocked() && !captureAllowed()) window.setPointerLocked(false);
        if (mouseLook.observe(window.pointerLocked())) {
            // A focus loss may consume the OS key-up. Release all movement
            // keys and pending interactions as soon as the grab ends.
            for (auto k : {fuhgl::Key::W, fuhgl::Key::A, fuhgl::Key::S, fuhgl::Key::D, fuhgl::Key::Q, fuhgl::Key::E, fuhgl::Key::Space,
                           fuhgl::Key::LeftShift, fuhgl::Key::RightShift, fuhgl::Key::LeftControl, fuhgl::Key::RightControl})
                camera.onKey(k, fuhgl::Action::Release);
            jumpPressed = interactPressed = false;
            pendingPrimary = false;
            wheel = 0.f; turning = false; heldFor = -1.0;
        }
    };
    // This application reuses its native window across levels. Never leave a
    // grab or a callback referring to this level behind, even on early return.
    struct MouseLookGuard {
        fuhgl::Window& window;
        ~MouseLookGuard() { window.setPointerLocked(false); window.setRelativeCursorCallback({}); }
    } mouseLookGuard{window};
    window.setRelativeCursorCallback([&](double dx, double dy) {
        synchronizePointer();
        if (window.pointerLocked()) camera.onMouseMove(dx, dy);
    });
    const auto optionAt = [&](double x, double y) { // of a choice in a cutscene
        const auto* choice = cinematics.clock().choice();
        if (!choice || window.width() <= 0 || window.height() <= 0) return -1;
        const auto rects = runtime::HudRenderer::cinematicOptionRects(choice->options.size(), nativeModules.hud() ? nativeModules.hud()->style.size : 1.f, window.framebufferWidth(), window.framebufferHeight());
        for (std::size_t i = 0; i < rects.size(); ++i)
            if (rects[i].contains(float(x) * float(window.framebufferWidth()) / float(window.width()), float(y) * float(window.framebufferHeight()) / float(window.height()))) return int(i);
        return -1;
    };
    const auto movePointer = [&](double x, double y) {
        synchronizePointer();
        const bool rebase = mouseLook.consumeRebase();
        const double dx = x - cursorX, dy = y - cursorY;
        cursorX = x; cursorY = y;
        if (menu.open()) menu.select(itemAt(x, y));
        else if (cinematics.choosing()) { if (const int option = optionAt(x, y); option >= 0) cinematics.mark(option); }
        else if (!strategic() && !window.pointerLocked() && !rebase) camera.onMouseMove(dx, dy);
        else if (turning) {
            strategy.rotate(float(-dx) * 0.005f);
            if (chase.active()) chase.tilt(float(dy) * 0.004f); else strategy.tilt(float(dy) * 0.004f);
        }
    };
    const auto pressButton = [&](fuhgl::MouseButton button, fuhgl::Action action) {
        synchronizePointer();
        if (window.pointerLocked()) {
            if (host::allowsPrimaryPress(captureAllowed(), true, button == fuhgl::MouseButton::Left && action == fuhgl::Action::Press, wantsPointerCommands()))
                pendingPrimary = true;
            camera.onMouseButton(button, action);
            return; // the hidden pointer never clicks a HUD widget
        }
        if (!menu.open()) {
            if (cinematics.playing() && action == fuhgl::Action::Press) {
                if (button != fuhgl::MouseButton::Left) return;
                if (!cinematics.choosing()) cinematics.press();
                else if (const int option = optionAt(cursorX, cursorY); option >= 0) cinematics.choose(option);
                return;
            }
            if (button == fuhgl::MouseButton::Right && action == fuhgl::Action::Press && clickHud(cursorX, cursorY, true)) return;
            if (button == fuhgl::MouseButton::Right) turning = action != fuhgl::Action::Release;
            if (button == fuhgl::MouseButton::Left && action == fuhgl::Action::Release) {
                heldFor = -1.0;
                // Dragged a line: letting go is its second click.
                const auto* siting = dragging ? sitingOf() : nullptr;
                dragging = false;
                if (siting && siting->started && strategic() && window.width() > 0 && window.height() > 0 &&
                    std::hypot(siting->at.x - siting->from.x, siting->at.z - siting->from.z) > 0.5f * siting->piece && cursorX >= 0.0)
                    click(float(cursorX) / float(window.width()), float(cursorY) / float(window.height()), float(window.width()) / float(window.height()));
            }
            if (button == fuhgl::MouseButton::Left && action == fuhgl::Action::Press && clickHud(cursorX, cursorY)) return;
            if (button == fuhgl::MouseButton::Left && action == fuhgl::Action::Press && captureAllowed() &&
                window.setPointerLocked(true)) {
                mouseLook.observe(true);
                return;
            }
            if (!strategic()) camera.onMouseButton(button, action);
            else if (button == fuhgl::MouseButton::Left && action == fuhgl::Action::Press && window.width() > 0 && window.height() > 0)
                click(float(cursorX) / float(window.width()), float(cursorY) / float(window.height()),
                      float(window.width()) / float(window.height()));
            return;
        }
        if (button == fuhgl::MouseButton::Left && action == fuhgl::Action::Press && menu.select(itemAt(cursorX, cursorY)))
            activateMenu();
    };
    window.setCursorPosCallback([&](double x, double y) { usePad(false); movePointer(x, y); });
    window.setMouseButtonCallback([&](fuhgl::MouseButton button, fuhgl::Action action) { usePad(false); pressButton(button, action); });
    window.setScrollCallback([&](double dx, double dy) {
        if (menu.open()) return;
        if (strategic()) wheel += float(dy);
        else camera.onScroll(dx, dy);
    });
    const auto pressKey = [&](fuhgl::Key key, fuhgl::Action action, bool meant) { // `meant`: already what the game asks for
        if (key == fuhgl::Key::F11 && action == fuhgl::Action::Press && !once) { // the same as the switch in the menu
            auto wanted = graphics;
            for (auto& option : wanted) if (option.id == "fullscreen") option.on = !window.fullscreen();
            menu.setGraphics(std::move(wanted));
            applyGraphics();
            return;
        }
        if (menu.open()) {
            if (menu.assigning() >= 0) {
                if (action != fuhgl::Action::Press) return;
                const bool taken = key == fuhgl::Key::Escape || keys.choose(std::size_t(menu.assigning()), key);
                if (!taken) return menu.setNotice(runtime::text("engine.controls.taken"));
                menu.stopAssigning();
                if (key != fuhgl::Key::Escape) keepKeys();
                return;
            }
            if (action != fuhgl::Action::Press && action != fuhgl::Action::Repeat) return;
            if (key == fuhgl::Key::Up || key == fuhgl::Key::W) menu.move(-1);
            else if (key == fuhgl::Key::Down || key == fuhgl::Key::S) menu.move(1);
            else if (menu.onSwitch() && (key == fuhgl::Key::Left || key == fuhgl::Key::A || key == fuhgl::Key::Right || key == fuhgl::Key::D)) activateMenu();
            else if (key == fuhgl::Key::Left || key == fuhgl::Key::A) adjustVolume(-1);
            else if (key == fuhgl::Key::Right || key == fuhgl::Key::D) adjustVolume(1);
            else if (key == fuhgl::Key::Enter || key == fuhgl::Key::Space || key == fuhgl::Key::E) activateMenu();
            else if (key == fuhgl::Key::Escape && action == fuhgl::Action::Press) menuAction(menu.back());
            return;
        }
        if (!meant) key = keys.meaning(key);
        if (key == fuhgl::Key::Unknown) return;
        if (cinematics.playing() && action != fuhgl::Action::Release && key != fuhgl::Key::Escape && key != fuhgl::Key::F5) { // nothing else reaches the game behind a scene
            const bool yes = action == fuhgl::Action::Press && (key == fuhgl::Key::Space || key == fuhgl::Key::Enter || key == fuhgl::Key::E);
            if (const auto* choice = cinematics.clock().choice()) {
                if (key == fuhgl::Key::Up || key == fuhgl::Key::W) cinematics.mark(cinematics.marked() - 1);
                else if (key == fuhgl::Key::Down || key == fuhgl::Key::S) cinematics.mark(cinematics.marked() + 1);
                else if (const int digit = int(key) - int(fuhgl::Key::Digit1); action == fuhgl::Action::Press && digit >= 0 && digit < int(choice->options.size())) cinematics.choose(digit);
                else if (yes) cinematics.choose();
            } else if (yes) cinematics.press();
            return;
        }
        if (action == fuhgl::Action::Press && run.quests.enabled()) { // a conversation takes its keys first
            if (const auto* offer = runtime::shownQuestOffer(run.quests.runtime())) {
                const bool digit = int(key) >= int(fuhgl::Key::Digit1) && int(key) <= int(fuhgl::Key::Digit9);
                if ((digit && answerQuest(runtime::questAnswer(*offer, int(key) - int(fuhgl::Key::Digit1) + 1))) ||
                    (key == fuhgl::Key::Enter && answerQuest(runtime::questAnswer(*offer, 0)))) return;
            }
            if (journalOpen && key == fuhgl::Key::Escape) { journalOpen = false; return; }
            if (key == fuhgl::Key::J && !nativeModules.hud() && !run.quests.runtime().journal().empty()) { journalOpen = !journalOpen; return; }
        }
        // On end screens the module is deliberately no longer ticked, so R
        // must never become its unconsumed gameplay Command.
        if (action == fuhgl::Action::Press && key == fuhgl::Key::R &&
            runtime::restartKeyStartsFresh(logic.outcome(), nativeModules.active())) {
            requestFreshRun(false);
            return;
        }
        camera.onKey(key, action);
        if (action == fuhgl::Action::Press && logic.outcome() == runtime::GameOutcome::Playing &&
            nativeModules.active() && int(key) >= int(fuhgl::Key::A) && int(key) <= int(fuhgl::Key::Z)) {
            const auto event = registry.create();
            const std::string name = std::string("key.") + char('a' + int(key) - int(fuhgl::Key::A));
            registry.emplace<runtime::Command>(event, runtime::Command{name});
        }
        if (action == fuhgl::Action::Press && logic.outcome() == runtime::GameOutcome::Playing && nativeModules.active() && int(key) >= int(fuhgl::Key::Digit0) && int(key) <= int(fuhgl::Key::Digit9)) // e.g. places of abilities
            registry.emplace<runtime::Command>(registry.create(), runtime::Command{std::string("key.") + char('0' + int(key) - int(fuhgl::Key::Digit0))});
        if (action == fuhgl::Action::Press && key == fuhgl::Key::Tab && hasStrategy && !chase.active()) (heroOf() ? followHero : figureView) ^= true;
        if (action == fuhgl::Action::Press && key == fuhgl::Key::C && strategic() && !chase.active()) strategy.toggleOverview();
        if (action == fuhgl::Action::Press && key == fuhgl::Key::Escape) {
            for (auto k : {fuhgl::Key::W, fuhgl::Key::A, fuhgl::Key::S, fuhgl::Key::D,
                           fuhgl::Key::LeftShift, fuhgl::Key::RightShift}) camera.onKey(k, fuhgl::Action::Release);
            openPause();
        }
        if (action == fuhgl::Action::Press && key == fuhgl::Key::F5) {
            if (saveSupported) savePressed = true;
            else zoneMessages.push_back({ticks, runtime::text("engine.save.missing")});
        }
        if (action == fuhgl::Action::Press && key == fuhgl::Key::F9 && !once) {
            if (saveSupported) { restart = loadRequested = true; window.setShouldClose(true); }
            else zoneMessages.push_back({ticks, runtime::text("engine.save.missing")});
        }
        if (action == fuhgl::Action::Press && key == fuhgl::Key::C) {
            const auto mode = camera.cycleMode(); // C: behind -> above -> eyes
            std::cout << "Camera: " << (mode == gameplay::CameraMode::Behind ? "behind" : mode == gameplay::CameraMode::Above ? "above" : "eyes") << '\n';
        }
        if (action == fuhgl::Action::Press && key == fuhgl::Key::Space) jumpPressed = true;
        if (action == fuhgl::Action::Press && key == fuhgl::Key::E) interactPressed = true;
        if (action == fuhgl::Action::Press && int(key) >= int(fuhgl::Key::Digit1) && int(key) <= int(fuhgl::Key::Digit9))
            itemKey = int(key) - int(fuhgl::Key::Digit1) + 1;
    };
    window.setKeyCallback([&](fuhgl::Key key, fuhgl::Action action) { usePad(false); pressKey(key, action, false); synchronizePointer(); });
    fuhgl::PadStick driving; ///< of the controller, for the camera
    double walkFor = 0.0;
    const auto usePadState = [&](const fuhgl::PadState* pad, float seconds) {
        const auto* hero = heroOf();
        const bool covered = nativeModules.hud() && (nativeModules.hud()->board || nativeModules.hud()->inventory);
        const bool walks = chase.active() && hero && hero->placed && !covered;
        const auto act = pilot.step(pad, seconds, {menu.open() || cinematics.choosing(), walks});
        if (act.used) {
            if (!padInUse && cursorX == 0.0 && cursorY == 0.0) movePointer(window.width() * 0.5, window.height() * 0.5); // no mouse so far
            usePad(true);
        }
        for (const auto key : act.keys) {
            pressKey(key, fuhgl::Action::Press, true);
            pressKey(key, fuhgl::Action::Release, true);
        }
        if (act.pointerX != 0.f || act.pointerY != 0.f) {
            const double height = window.height();
            movePointer(std::clamp(cursorX + act.pointerX * height, 0.0, double(window.width())), std::clamp(cursorY + act.pointerY * height, 0.0, height));
        }
        if (act.press) pressButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
        if (act.release) pressButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
        driving = walks || covered ? fuhgl::PadStick{} : act.walk;
        if (strategic()) strategy.rotate(act.turn * 1.8f * seconds), wheel += act.zoom * 8.f * seconds;
        const auto order = [&](const Vec3& at) {
            runtime::Picked picked;
            picked.ground = true;
            picked.at = {at.x, world.heightAt(at.x, at.z), at.z};
            registry.emplace<runtime::Picked>(registry.create(), std::move(picked));
        };
        if (walks && (act.walk.x != 0.f || act.walk.y != 0.f)) { // like steer(): six orders a second, the first at once
            walkFor -= seconds;
            if (walkFor > 0.0) return;
            walkFor = 1.0 / 6.0;
            Vec3 ahead = strategy.focus() - strategy.eye();
            ahead.y = 0.f;
            if (length(ahead) < 1e-3f) return;
            ahead = normalize(ahead);
            const Vec3 aside{-ahead.z, 0.f, ahead.x};
            order(hero->feet + (ahead * act.walk.y + aside * act.walk.x) * 4.f);
        } else {
            walkFor = 0.0;
            if (act.halt && hero && !covered) order(hero->feet);
        }
    };
    const auto pollPad = [&](float seconds) { // once per picture
        const auto& pads = run.kept->gamepads.poll();
        usePadState(pads.empty() ? nullptr : &pads.front(), seconds);
    };
    const auto quickSave = [&] {
        savePressed = false;
        if (!saveSupported) return;
        const auto* motion = registry.get<Motion>(player);
        if (!motion) return;
        if (cinematics.again()) { // a scene shown again from the menu is not part of the game
            std::cout << "Not saved: a scene is shown again\n";
            if (menu.open()) menu.setNotice(runtime::text("engine.save.again"));
            return;
        }
        auto save = runtime::captureSaveGame(objects, logic, isDungeon ? &doors : nullptr,
            {playerNode.translation, motion->verticalVelocity, motion->grounded}, ticks);
        save.projectId = manifest.projectId; save.levelId = level.id; save.levelFingerprint = fingerprint;
        save.npcs = npcs.states();
        if (std::string reason; nativeModules.active() && !nativeModules.save(registry, false, run.state->modules, reason)) {
            if (reason.empty() && !menu.open()) { savePressed = true; return; } // on the next tick
            if (reason.empty()) reason = runtime::text("engine.save.again");
            std::cout << "Not saved: " << reason << '\n';
            zoneMessages.push_back({ticks, reason});
            if (menu.open()) menu.setNotice(reason);
            return;
        }
        if (run.game) save.game = run.state->snapshot();
        save.narrative = run.quests.snapshot();
        if (auto running = cinematics.snapshot(); running.isObject()) {
            using fuhglgraphics::io::Json;
            const auto words = [](const std::string& value) { Json to; to.type = Json::Type::String; to.str = value; return to; };
            Json news; // heard by the rules only after the scene
            news.type = Json::Type::Array;
            for (const auto& [event, source] : sceneNews) { Json one; one.type = Json::Type::Array; one.arr = {words(event), words(source)}; news.arr.push_back(std::move(one)); }
            save.scene.type = Json::Type::Object;
            save.scene.obj["running"] = std::move(running);
            save.scene.obj["news"] = std::move(news);
        }
        std::string saveError;
        const bool saved = runtime::writeSaveGame(saveFolder, run.slot(), save, saveError);
        std::cout << (saved ? "Saved (F9 loads)" : "Cannot save: " + saveError) << '\n';
        zoneMessages.push_back({ticks, saved ? runtime::text("engine.save.donekey") : runtime::text("engine.save.failed")});
        if (menu.open()) { menu.setNotice(saved ? runtime::text("engine.save.done") : runtime::text("engine.save.failed")); menu.setCanLoad(canLoad()); }
    };
    struct CueReport { // --once: which sounds the level started, for tests
        runtime::PlayAudio& audio;
        bool wanted;
        ~CueReport() {
            if (!wanted || !audio.game()) return;
            std::cout << "Cues:";
            for (const auto& [name, count] : audio.game()->played()) std::cout << ' ' << name << '=' << count;
            std::cout << "\nTrack: " << audio.game()->track() << '\n';
            for (const auto& name : audio.game()->missing()) std::cerr << "No sound " << name << '\n';
        }
    } cueReport{playAudio, once};
    const auto recordSound = [&](double seconds) { // --audio: what the speakers would play, tick by tick
        if (run.audioFile.empty()) return;
        const std::size_t frames = std::size_t(44100.0 * seconds + 0.5), start = run.recorded.size();
        run.recorded.resize(start + frames * 2);
        if (playAudio.active()) playAudio.engine()->renderBlock(run.recorded.data() + start, frames, 2);
    };
    /// What rules and quests ask of the host, in the order of LogicRequests (as PlaySession::carryOut).
    const auto carryOut = [&](const runtime::LogicRequests& requests, physics::CharacterState& character) {
        if (requests.levelLoad) {
            std::cout << "Level switch: " << requests.levelLoad->level
                      << (requests.levelLoad->at.empty() ? "" : " at " + requests.levelLoad->at) << '\n';
            run.next = requests.levelLoad;
            effects.clear(), modelMarks.clear(), anchoredEffects.clear();
            logic.rememberLevel(level.id); // keepLevels: the level goes on from here on the next visit
            if (!once) { restart = true; window.setShouldClose(true); }
        }
        for (const auto& servo : requests.servos) {
            std::string ignored; // a broken or motor-driven joint does not follow
            objects.setJointServoTarget(servo.first, servo.second, ignored);
        }
        if (requests.teleport) {
            const auto found = anchors.find(*requests.teleport);
            physics::CharacterState moved{found == anchors.end() ? character.feet : found->second + Vec3{0.f, 0.05f, 0.f}, 0.f, false};
            if (found != anchors.end() && objects.alignPlayer(collision, controller, moved)) character = moved;
        }
        if (requests.hiddenChanged) refreshHidden();
        const auto place = [&](const std::string& anchor) -> std::optional<Vec3> {
            const auto found = anchors.find(anchor);
            return found == anchors.end() ? std::nullopt : std::optional<Vec3>{found->second};
        };
        std::string ignored; // a missing sound or a full pool never stops the game
        for (const auto& scene : requests.cinematics) cinematics.play(scene);
        for (const auto& sound : requests.sounds) playAudio.playSound(root, manifest, sound.assetId, place(sound.anchor), ignored);
        for (const auto& effect : requests.effects) {
            if (effect.stop) { effects.stopByAsset(effect.assetId); continue; }
            const auto at = place(effect.anchor).value_or(character.feet);
            runtime::EffectHandle handle;
            if (effects.start(effect.assetId, {float(at.x), float(at.y), float(at.z)}, handle, ignored)) anchoredEffects.add(handle, effect.anchor);
        }
    };
    systems.add({"character", entity::Phase::Fixed, 0, {entity::ComponentAccess::write<Motion>(), entity::ComponentAccess::read<entity::SceneBinding>()}},
        [&](entity::Registry& state, const entity::SystemStep& step) {
            const bool playing = logic.outcome() == runtime::GameOutcome::Playing; // a finished game ignores input
            const Vec3 direction = !playing ? Vec3{} : once ? (testWay ? *testWay : spawn.direction) : strategic() ? Vec3{} :
                camera.groundForward() * float(camera.isDown(fuhgl::Key::W) - camera.isDown(fuhgl::Key::S)) +
                camera.groundRight() * float(camera.isDown(fuhgl::Key::D) - camera.isDown(fuhgl::Key::A));
            auto* motion = state.get<Motion>(player);
            const auto* binding = state.get<entity::SceneBinding>(player);
            auto* node = binding ? binding->node() : nullptr;
            if (!motion || !node) { failed = true; return; }
            if (run.next) return; // a level switch is pending: this level stands still
            if (interactPressed) doors.toggleNear(node->translation, settings.radius, settings.height, collision,
                [&](const physics::Aabb& box) { return objects.occupied(collision, box); });
            runtime::LogicInput logicInput;
            logicInput.use = interactPressed && playing; // E also means "use" for the rules (zone_use)
            if (playing && itemKey > 0) {
                const auto usable = logic.usableItems();
                if (std::size_t(itemKey) <= usable.size()) logicInput.itemUse.push_back(usable[std::size_t(itemKey) - 1]);
            }
            interactPressed = false; itemKey = 0;
            if (savePressed && !nativeModules.active()) quickSave(); // F5: quick save between two ticks
            if (doors.advance(static_cast<float>(step.seconds), collision)) {
                // Doors slide into the wall; the scene nodes follow.
                for (std::size_t d = 0; d < doors.count(); ++d)
                    if (doors.prop(d) < propNodes.size() && propNodes[doors.prop(d)])
                        propNodes[doors.prop(d)]->translation = doors.position(d);
            }
            physics::CharacterState character{node->translation, motion->verticalVelocity, motion->grounded};
            const auto heard = objects.messages().size();
            const auto fractures=objects.jointBreakEvents().size();
            // The desktop eyes rig opts into sprint on held Shift. Other
            // camera rigs and deterministic scripted smokes keep walking.
            const bool sprint = playing && !once && !strategic() && camera.mode() == gameplay::CameraMode::Eyes &&
                (camera.isDown(fuhgl::Key::LeftShift) || camera.isDown(fuhgl::Key::RightShift));
            const auto movementController = controller.forSprint(sprint);
            if (!objects.tickPlayer(collision, movementController, character, {direction.x, direction.z}, jumpPressed && playing,
                                    static_cast<float>(step.seconds), ++ticks)) { failed = true; return; }
            const auto noticed = logic.notices().size();
            const auto outcome = logic.outcome();
            runtime::LogicRequests requests;
            logicInput.zones = objects.logicZoneEvents();
            auto& events = logicInput.zones;
            npcs.tick(collision, character.feet, settings.radius, settings.height, static_cast<float>(step.seconds),
                      [&](const std::string& placement) { return logic.hidden(placement); }, events);
            logicInput.scenes = std::exchange(sceneNews, {});
            logicInput.inside = objects.playerZones(character.feet, settings);
            placeNpcNodes(static_cast<float>(step.seconds));
            animationTime += step.seconds;
            for (const auto& prop : animatedProps) {
                auto& visual = visuals[prop.visual];
                const auto frame = project::animationFrame(prop.frames->size(), prop.seconds, animationTime);
                visual.mesh = &(*prop.frames)[frame];
                if (const auto& mesh = *prop.prop->animated; !mesh.marks.empty() && visual.entry->mesh)
                    modelMarks.show(visual.placement, {&mesh.marks, &mesh.sockets, mesh.frames.size()}, runtime::poseOf(prop.prop->model, frame));
                if (visual.entry->mesh) visual.entry->mesh = visual.mesh; // null = hidden by a rule
            }
            for (const auto& event : events)
                if (event.npc) std::cout << "NPC " << event.placement << " touched the player\n";
            logic.step(ticks, step.seconds, logicInput, requests);
            carryOut(requests, character);
            // Reported at once: a save between here and the quest tick must not lose them.
            if (!runtime::collectQuestEvents(run.quests, nullptr, &logicInput, level.id, error)) {
                std::cerr << "Quest event failed: " << error << '\n'; failed = true; return;
            }
            for (std::size_t i = noticed; i < logic.notices().size(); ++i) std::cout << "Message: " << runtime::text(logic.notices()[i].text) << '\n';
            if (outcome != logic.outcome() && playAudio.game() && logic.outcome() != runtime::GameOutcome::Playing)
                playAudio.game()->outcome(logic.outcome() == runtime::GameOutcome::Won);
            if (outcome != logic.outcome())
                std::cout << "Game " << runtime::gameOutcomeName(logic.outcome()) << ": " << runtime::text(logic.outcomeText()) << '\n';
            Vec3 ears = character.feet, ahead = camera.groundForward();
            if (hasStrategy && !figureView) { // between the place it shows and the camera: zooming in brings the sounds closer
                const Vec3 way = strategy.focus() - strategy.eye();
                ears = strategy.focus() - way * (chase.active() ? 0.12f : 0.3f); // beside the hero one hears what he hears
                ahead = normalize(Vec3{way.x, 0.f, way.z});
            }
            ear = ears;
            playAudio.update(objects, collision, ears, ahead, static_cast<float>(step.seconds));
            recordSound(step.seconds);
            for (std::size_t i = 0; i < bodyNodes.size(); ++i) {
                const auto& body = objects.bodies().state(i);
                bodyNodes[i]->translation = body.center;
                bodyNodes[i]->rotation = body.orientation;
                if (body.lost) {
                    if (const auto* mesh = bodyNodes[i]->find<scene::MeshComponent>()) bodyNodes[i]->detach(mesh);
                }
            }
            for (std::size_t i = heard; i < objects.messages().size(); ++i) {
                const auto& text = objects.messages()[i].text;
                std::cout << "Trigger " << objects.messages()[i].placement << (text.empty() ? "" : ": " + text) << '\n';
                if (!text.empty()) zoneMessages.push_back({ticks, text});
            }
            for (std::size_t i=fractures;i<objects.jointBreakEvents().size();++i) {
                const auto& fracture=objects.jointBreakEvents()[i];
                std::cout << "Joint broken " << fracture.id << " tick=" << fracture.tick
                    << " force=" << fracture.event.load.forceNewtons << " N torque="
                    << fracture.event.load.torqueNewtonMeters << " Nm" << '\n';
            }
            while (!zoneMessages.empty() && ticks - zoneMessages.front().tick > 240) zoneMessages.erase(zoneMessages.begin());
            motion->verticalVelocity = character.verticalVelocity;
            motion->grounded = character.grounded;
            const entity::LocalPose pose{character.feet, node->rotation, node->scale};
            if (!bindings.applyPose(player, pose, pose, 1.f)) failed = true;
            jumpPressed = false;
            if (!run.next) {
                modelMarks.finish(registry, runtime::isOn(graphics, "particles") ? &effects : nullptr, effectParticles.maxSystems - std::min<std::size_t>(effectParticles.maxSystems, 4));
                anchoredEffects.update(effects, [&](const std::string& id, Vec3& at) {
                    const auto found = anchors.find(id);
                    if (found == anchors.end()) return false;
                    at = found->second + objects.placementOffset(id);
                    return true;
                });
                effectParticles.setBudget(effectBudget());
                effects.advance(step.seconds);
            }
        });
    // TD-02: NPCs a native module asked for. The settings of a prefab come from
    // materializing it once, on its own, outside the running level.
    std::map<std::string, project::PlacedNpc> blueprints;
    const auto blueprint = [&](const std::string& asset, project::PlacedNpc& output) {
        const auto found = blueprints.find(asset);
        if (found != blueprints.end()) { output = found->second; return true; }
        project::LevelDocument single = level;
        single.authored.assign(1, project::LevelPlacement{});
        single.authored[0].id = "blueprint";
        single.authored[0].prefabAssetId = asset;
        single.joints.clear();
        single.logic = {};
        entity::Registry scratch;
        entity::SceneBindings scratchBindings(scratch);
        scene::Scene scratchGraph;
        project::LevelInstance scratchInstance;
        std::vector<project::PlacedNpc> npc;
        if (!project::instantiateLevel(single, manifest, {}, schemas, root, database, factories, scratchBindings,
                                       scratchGraph.root(), scratchInstance, error) ||
            !project::collectNpcs(scratch, scratchInstance, npc, error))
            return false;
        if (npc.size() != 1) { error = asset + " needs exactly one npc.agent"; return false; }
        output = blueprints[asset] = npc[0];
        return true;
    };
    std::size_t spawned = 0, despawned = 0;
    const auto applySpawns = [&] {
        std::vector<runtime::SpawnRequest> spawns;
        std::vector<runtime::DespawnRequest> despawns;
        std::vector<runtime::VariableRequest> variables;
        loadModels();
        runtime::takeSpawnRequests(registry, spawns, despawns, variables);
        for (const auto& request : variables)
            if (!logic.addLater(request.variable, request.add)) std::cerr << "Unknown variable " << request.variable << '\n';
        runtime::applySpending(registry, logic);
        for (const auto& name : npcs.takeArrivals()) {
            const auto event = registry.create();
            registry.emplace<runtime::Arrived>(event, runtime::Arrived{name});
        }
        for (const auto& request : despawns) {
            for (std::size_t i = 0; i < npcs.count(); ++i)
                if (!npcs.agent(i).removed && npcs.agent(i).placement == request.id)
                    {
                        const auto& agent = npcs.agent(i);
                        if (agent.health <= 0.f) playAudio.cue(runtime::PlayAudio::Cue::Defeat);
                        if (npcLooks[i].death && agent.health <= 0.f) {
                            const Vec3 to = npcs.landing(agent.feet, agent.fling, collision);
                            auto* deathModel = npcLooks[i].death;
                            if (const auto& motion = npcLooks[i].motion) {
                                if (const auto* variant = npcLooks[i].motionState.deathVariant(*motion)) {
                                    const auto found = models.find(*variant);
                                    if (found != models.end()) deathModel = &found->second;
                                }
                            }
                            const auto lying = addCorpse(npcNodes[i]->translation, npcNodes[i]->rotation, *deathModel, 0.8f, npcLooks[i].leave.way == runtime::Leave::Way::Vanish ? 3.f : 0.8f + npcLooks[i].leave.rest + npcLooks[i].leave.seconds, true, to);
                            corpses[lying].leave = npcLooks[i].leave;
                            corpses[lying].wears = npcLooks[i].wears;
                            showCorpse(corpses[lying]);
                        }
                        else if (npcLooks[i].strike && !agent.route.empty() && agent.routeLeg == agent.route.size())
                            addCorpse(npcNodes[i]->translation, npcNodes[i]->rotation, *npcLooks[i].strike, 1.2f, 1.2f);
                        for (auto v = npcLooks[i].firstVisual; v < npcLooks[i].endVisual; ++v) visuals[v].removed = true;
                    }
            if (npcs.remove(request.id)) ++despawned;
            else std::cerr << "Cannot remove unknown NPC " << request.id << '\n';
        }
        for (const auto& request : spawns) {
            project::PlacedNpc placed;
            std::size_t slot = 0;
            const auto anchor = anchors.find(request.at);
            std::vector<Vec3> route;
            Vec3 position;
            const bool known = request.point ? true : request.near.empty() ? anchor != anchors.end() : runtime::placeNear(npcs, request.near, position, route);
            if (!known) error = "Unknown place: " + (request.near.empty() ? request.at : request.near);
            else if (request.point) position = *request.point;
            else if (request.near.empty()) position = anchor->second;
            if (!known || !blueprint(request.asset, placed)) {
                std::cerr << "Cannot spawn " << request.id << ": " << error << '\n';
                continue;
            }
            placed.placement = request.id;
            placed.origin = position;
            const std::size_t rest = route.size();
            for (const auto& id : request.route) {
                const auto goal = anchors.find(id);
                if (goal == anchors.end()) std::cerr << "Cannot spawn " << request.id << ": unknown route point " << id << '\n';
                else route.push_back(goal->second);
            }
            if (route.size() != rest + request.route.size()) continue;
            if (!npcs.add(placed, slot, error, std::move(route))) { std::cerr << "Cannot spawn " << request.id << ": " << error << '\n'; continue; }
            if (playAudio.game()) playAudio.game()->setModel(request.id, request.model);
            ++spawned;
            runtime::applyFightValues(request, npcs, slot, throwers);
            ModelLook *death = modelNamed(request.deathModel), *strike = modelNamed(request.arriveModel);
            // Ranged attacks release at phase zero; their current clips are
            // deliberately unchanged by this optional melee transition path.
            const auto motion = request.ranged.range <= 0.f && request.motion && request.motion->valid() ? request.motion : nullptr;
            if (motion) {
                for (const auto* variants : {&motion->attacksFromWalk, &motion->recoveryFromAttack,
                                             &motion->deathsFromWalk, &motion->deathsFromAttack})
                    for (const auto& name : *variants)
                        if (!name.empty() && !models.count(name)) modelNamed(name);
            }
            if (slot == npcLooks.size()) {
                addNpcLook(slot, request.model);
                npcLooks[slot].death = death;
                npcLooks[slot].leave = request.leave;
                npcLooks[slot].strike = strike;
                npcLooks[slot].wears = request.wears;
                npcLooks[slot].motion = motion;
                continue;
            }
            npcLooks[slot].death = death;
                npcLooks[slot].leave = request.leave;
            npcLooks[slot].strike = strike;
            npcLooks[slot].wears = request.wears;
            auto& look = npcLooks[slot]; // a freed slot: same size and speed, but maybe another model
            look.shownPose = nullptr;
            if (look.motion || motion) {
                look.motionState.reset();
                look.walked = look.struck = 0.f;
            }
            look.motion = motion;
            if (auto* own = look.model ? modelNamed(request.model) : nullptr; own && own != look.model) {
                look.model = own;
                for (auto v = look.firstVisual; v < look.endVisual; ++v) dressFigure(*visuals[v].entry, *own);
            }
            look.feet = npcs.agent(slot).feet;
            if (look.human >= 0) humans.settle(std::size_t(look.human));
            npcNodes[slot]->translation = look.feet;
            for (auto v = look.firstVisual; v < look.endVisual; ++v) {
                visuals[v].placement = request.id;
                visuals[v].removed = false;
            }
        }
        if (!spawns.empty() || !despawns.empty()) refreshHidden();
    };
    // TD-05: attackers are tall cylinders; a hit flashes at the target for a few ticks.
    struct AttackerLook { std::string model, turret; std::size_t crew = 0; scene::Node* node = nullptr; fuhgl::render::Mesh plain; };
    std::map<std::string, AttackerLook> attackerLooks;
    struct Flight { scene::Node* node; scene::MeshEntry* entry; };
    std::vector<Flight> flights; // projectiles, reused
    std::vector<runtime::Impact> impacts;
    std::size_t impactEffects = 0; ///< played as particles so far
    fuhgl::render::Mesh flashMesh;
    scene::Node* flashNode = nullptr;
    scene::MeshEntry* flash = nullptr;
    int flashTicks = 0;
    std::vector<runtime::Shot> shots;
    // Turrets turn to their last target and play their frames once per hit.
    struct Turret { scene::Node* node; scene::MeshEntry* entry; ModelLook* model; float time; };
    std::map<std::string, Turret> turrets;
    constexpr float turretCycle = 0.6f; // seconds
    const auto locate = [&](const std::string& id, Vec3& at) {
        const auto found = anchors.find(id);
        if (found == anchors.end()) return false;
        at = found->second;
        return true;
    };
    // Module props: one node per placement, showing the frame the module chose.
    struct ShownProp { std::string name; scene::Node* node; scene::MeshEntry* entry; ModelLook* model; };
    std::map<std::string, ShownProp> props;
    // A module may dim sun and sky (dusk is warm, night blue) and let it rain.
    bool hasDaylight = false;
    const auto daylight = [&] {
        runtime::Daylight result;
        if (!isDungeon) registry.each<runtime::Daylight>([&](entity::Entity, runtime::Daylight& light) {
            hasDaylight = true;
            result.level = std::clamp(light.level, 0.f, 1.f);
            result.rain = std::clamp(light.rain, 0.f, 1.f);
            result.hour = light.hour;
            result.clouds = std::clamp(light.clouds, 0.f, 1.f);
            result.storm = std::clamp(light.storm, 0.f, 1.f);
            result.fog = std::clamp(light.fog, 0.f, 1.f);
            std::copy(std::begin(light.fogColor), std::end(light.fogColor), std::begin(result.fogColor));
        });
        if (sceneSky && !isDungeon) {
            const auto take = [](const std::optional<double>& from, auto& to) { if (from) to = float(*from); };
            take(sceneSky->light, result.level), take(sceneSky->rain, result.rain), take(sceneSky->clouds, result.clouds), take(sceneSky->storm, result.storm), take(sceneSky->fog, result.fog);
            take(sceneSky->hour, result.hour);
        }
        return result;
    };
    // Scenery of the landscape: stands on the ground, plays its frames in a loop.
    struct Scenery {
        scene::MeshEntry* entry; ModelLook* model; float phase;
        scene::Node* node = nullptr; ModelLook* walk = nullptr; // these two only for what strolls
        runtime::Roamer way{};
        std::string talks{}; ///< its model when the game has a voice for it
    };
    constexpr float roamerSight = 170.f; // metres; farther away a dog is less than a pixel
    Vec3 viewer{};
    const runtime::GroundAt groundAt = [&](float x, float z) { return world.heightAt(x, z); };
    const runtime::WayFree wayFree = [&](const Vec3& from, const Vec3& to) {
        const float metres = std::hypot(to.x - from.x, to.z - from.z);
        bool blocked = false; // what the game built
        registry.each<runtime::Obstacle>([&](entity::Entity, runtime::Obstacle& obstacle) {
            const auto anchor = anchors.find(obstacle.at);
            if (blocked || anchor == anchors.end() || metres < 1e-3f) return;
            const Vec3 at = anchor->second;
            const float along = std::clamp(((at.x - from.x) * (to.x - from.x) + (at.z - from.z) * (to.z - from.z)) / (metres * metres), 0.f, 1.f);
            const float near = std::hypot(from.x + (to.x - from.x) * along - at.x, from.z + (to.z - from.z) * along - at.z);
            // Who already stands inside may still walk out.
            blocked = near < std::max(obstacle.halfX, obstacle.halfZ) + 0.4f && near < std::hypot(from.x - at.x, from.z - at.z) - 0.05f;
        });
        if (blocked) return false;
        const int steps = std::max(1, int(std::ceil(metres)));
        Vec3 last{from.x, groundAt(from.x, from.z) + 0.6f, from.z};
        for (int i = 1; i <= steps; ++i) {
            const float t = float(i) / float(steps), x = from.x + (to.x - from.x) * t, z = from.z + (to.z - from.z) * t;
            physics::TerrainSample ground;
            physics::RayHit hit;
            if (!collision.chunksReady(x, z, 0.5f) || !collision.sampleTerrain(x, z, ground) || ground.waterDepth > 0.f) return false;
            const Vec3 next{x, ground.height + 0.6f, z};
            if (collision.raycast(last, next, hit)) return false;
            last = next;
        }
        return true;
    };
    std::vector<Scenery> scenery;
    bool sceneryPlaced = false;
    const auto updateScenery = [&](float seconds) {
        if (!sceneryPlaced && level.world && level.world->landscape)
            for (const auto& item : level.world->landscape->scenery) {
                auto* model = modelNamed(item.model);
                if (!model) continue;
                auto& node = graph.root().createChild("scenery");
                const auto pose = runtime::sceneryPose(item, item.roam > 0 ? runtime::Footprint{} : model->foot, groundAt);
                node.translation = pose.at;
                node.rotation = pose.turn;
                node.scale = Vec3{1.f, 1.f, 1.f} * float(item.size);
                auto& component = node.attach<scene::MeshComponent>();
                addSurface(component, *model);
                auto& entry = dress(component.addLodMesh(model->frames[0]), *model);
                if (model->lamp.intensity > 0.f) torches.push_back(lampOf(*model, node.translation, float(item.turn) * 0.01745329f));
                if (model->frames.size() > 1 || item.roam > 0) scenery.push_back({&entry, model, float(item.x * 0.37 + item.z * 0.61)});
                if (item.roam > 0) {
                    auto& one = scenery.back();
                    one.node = &node;
                    if (playAudio.game() && playAudio.game()->talks(item.model)) one.talks = item.model;
                    one.walk = item.walk.empty() ? nullptr : modelNamed(item.walk);
                    one.way.home = node.translation;
                    one.way.radius = float(item.roam);
                    one.way.speed = float(item.speed);
                    one.way.dayOnly = item.dayOnly;
                    one.way.seed = std::uint32_t(std::abs(item.x) * 731.0 + std::abs(item.z) * 1913.0) + 17u;
                    runtime::startRoaming(one.way, float(item.turn) * 0.01745329f, groundAt);
                }
            }
        sceneryPlaced = true;
        const bool day = daylight().level > 0.45f;
        for (auto& item : scenery) {
            if (item.node) {
                runtime::roam(item.way, seconds, day, wayFree, groundAt);
                item.node->translation = item.way.at;
                item.node->rotation = fromAxisAngle(item.way.yaw, {0.f, 1.f, 0.f});
                if (item.way.away || length(viewer - item.way.at) > roamerSight) { item.entry->mesh = nullptr; item.entry->lod = nullptr; continue; }
                if (item.way.walking && item.walk && item.walk->stride > 0.f) {
                    const auto step = std::size_t(std::fmod(item.way.walked / item.walk->stride, 1.f) * float(item.walk->frames.size()));
                    const auto& frame = item.walk->frames[std::min(step, item.walk->frames.size() - 1)];
                    item.entry->mesh = const_cast<fuhgl::render::Mesh*>(&frame.level(0));
                    item.entry->lod = &frame;
                    continue;
                }
            }
            const float time = float(std::fmod(double(ticks) / 60.0 * 8.0 + std::abs(item.phase) * 8.0, double(item.model->frames.size())));
            const auto& frame = item.model->frames[std::min(std::size_t(time), item.model->frames.size() - 1)];
            item.entry->mesh = const_cast<fuhgl::render::Mesh*>(&frame.level(0));
            item.entry->lod = &frame;
        }
    };
    const auto updateProps = [&] {
        std::set<std::string> wanted;
        registry.each<runtime::Prop>([&](entity::Entity, runtime::Prop& prop) { if (!prop.model.empty()) wanted.insert(prop.at); });
        for (auto shown = props.begin(); shown != props.end();) { // its entity is gone
            if (wanted.count(shown->first)) { ++shown; continue; }
            graph.root().removeChild(shown->second.node);
            shown = props.erase(shown);
        }
        registry.each<runtime::Prop>([&](entity::Entity, runtime::Prop& prop) {
            auto found = props.find(prop.at);
            if (found != props.end() && found->second.name != prop.model) { // e.g. an upgraded wall
                graph.root().removeChild(found->second.node);
                props.erase(found);
                found = props.end();
            }
            if (found == props.end()) {
                Vec3 at;
                auto* own = modelNamed(prop.model);
                if (!own || !locate(runtime::propPlace(prop.at), at)) return;
                auto& node = graph.root().createChild("prop");
                node.translation = at;
                node.rotation = fromAxisAngle(anchorTurns[runtime::propPlace(prop.at)], {0.f, 1.f, 0.f});
                if (const float up = at.y - groundAt(at.x, at.z); !isDungeon && !own->foot.empty() && std::abs(up) < 0.5f) {
                    const auto pose = runtime::standOn(at.x, at.z, anchorTurns[runtime::propPlace(prop.at)], 1.f, own->foot, groundAt);
                    node.translation = pose.at + Vec3{0.f, up, 0.f};
                    node.rotation = pose.turn;
                }
                auto& component = node.attach<scene::MeshComponent>();
                addSurface(component, *own); // first: `entry` below must stay valid
                auto& entry = dress(component.addLodMesh(own->frames[0]), *own);
                entry.emissive = own->shine;
                found = props.emplace(prop.at, ShownProp{prop.model, &node, &entry, own}).first;
            }
            auto* entry = found->second.entry;
            auto* model = found->second.model;
            const auto shownFrame = std::min(prop.frame, model->frames.size() - 1);
            auto& frame = model->frames[shownFrame];
            if (!model->marks.empty()) modelMarks.show(prop.at, {&model->marks, &model->sockets, model->frames.size()}, {found->second.node->translation, anchorTurns[runtime::propPlace(prop.at)], {1.f, 1.f, 1.f}, shownFrame});
            entry->mesh = const_cast<fuhgl::render::Mesh*>(&frame.level(0));
            entry->lod = &frame;
        });
    };
    // The ghost of what is being placed, green or red, and the ring of its reach.
    struct Ghost { std::string name; float ringAt[3] = {}; scene::Node* node = nullptr; scene::MeshEntry* entry = nullptr; fuhgl::render::Mesh ring; scene::MeshEntry* ringEntry = nullptr; } ghost;
    std::optional<Vec3> hovered; // tests have no mouse
    struct GhostPiece { scene::Node* node; std::string name; };
    std::vector<GhostPiece> ghostPieces;
    struct LineSeen { std::string model; Vec3 mouse{}, from{}; float turn = 0.f; bool started = false; Vec3 end{}; std::vector<runtime::SitePiece> pieces; } lineSeen;
    const auto showLine = [&](const runtime::Siting* siting) {
        const std::size_t wanted = siting ? siting->pieces.size() : 0;
        while (ghostPieces.size() > wanted || (!ghostPieces.empty() && siting && ghostPieces.back().name != siting->model)) {
            graph.root().removeChild(ghostPieces.back().node);
            ghostPieces.pop_back();
        }
        auto* look = siting ? modelNamed(siting->model) : nullptr;
        if (!look) return;
        while (ghostPieces.size() < wanted) {
            auto& node = graph.root().createChild("ghost-piece");
            auto& component = node.attach<scene::MeshComponent>();
            addSurface(component, *look);
            dress(component.addLodMesh(look->frames[0]), *look).castShadow = false;
            ghostPieces.push_back({&node, siting->model});
        }
        for (std::size_t i = 0; i < wanted; ++i) {
            const auto& piece = siting->pieces[i];
            auto& node = *ghostPieces[i].node;
            node.translation = piece.at;
            node.rotation = fromAxisAngle(piece.turn * 0.01745329f, {0.f, 1.f, 0.f});
            if (!look->foot.empty()) {
                const auto pose = runtime::standOn(piece.at.x, piece.at.z, piece.turn * 0.01745329f, 1.f, look->foot, groundAt);
                node.translation = pose.at;
                node.rotation = pose.turn;
            }
            for (auto& entry : node.find<scene::MeshComponent>()->meshes) entry.emissive = hud::fitLight(piece.fits);
        }
    };
    const auto showSiting = [&] {
        auto* siting = sitingOf();
        std::optional<Vec3> at = hovered;
        if (siting && !once && strategic() && window.width() > 0 && window.height() > 0) {
            const Vec3 from = strategy.eye(), way = strategy.rayDirection(float(cursorX) / float(window.width()), float(cursorY) / float(window.height()), float(window.width()) / float(window.height()));
            physics::RayHit hit;
            at.reset();
            if (collision.raycast(from, from + way * 800.f, hit, physics::terrainLayer | physics::staticLayer)) at = hit.position;
        }
        if (siting) siting->over = at.has_value();
        if (!siting || !at) {
            showLine(nullptr);
            if (ghost.node) graph.root().removeChild(ghost.node), ghost.node = nullptr, ghost.entry = nullptr, ghost.name.clear();
            if (ghost.ringEntry) ghost.ringEntry->mesh = nullptr;
            return;
        }
        siting->at = *at;
        if (siting->piece > 0.f) {
            // Testing every piece takes a moment on small machines: only when something moved, else four times a second.
            const auto& was = lineSeen;
            const auto apart = [](Vec3 a, Vec3 b) { return std::abs(a.x - b.x) + std::abs(a.z - b.z) > 0.05f; };
            if (ticks % 15 == 0 || was.model != siting->model || was.turn != siting->turn || was.started != siting->started || apart(was.mouse, *at) || apart(was.from, siting->from)) {
                lineSeen = {siting->model, *at, siting->from, siting->turn, siting->started, siting->at, {}};
                lineSeen.pieces = tryLine(*siting, lineSeen.end);
            }
            siting->at = lineSeen.end;
            siting->pieces = lineSeen.pieces;
            siting->fits = std::any_of(siting->pieces.begin(), siting->pieces.end(), [](const auto& piece) { return piece.fits; });
            if (ghost.node) graph.root().removeChild(ghost.node), ghost.node = nullptr;
            if (ghost.ringEntry) ghost.ringEntry->mesh = nullptr;
            ghost.name.clear();
            showLine(siting);
            return;
        }
        showLine(nullptr);
        siting->fits = tryPlace(*siting, siting->at);
        if (ghost.name != siting->model) {
            if (ghost.node) graph.root().removeChild(ghost.node), ghost.node = nullptr;
            ghost.name = siting->model;
            if (auto* look = modelNamed(siting->model)) {
                ghost.node = &graph.root().createChild("ghost");
                auto& component = ghost.node->attach<scene::MeshComponent>();
                addSurface(component, *look);
                ghost.entry = &dress(component.addLodMesh(look->frames[0]), *look);
                ghost.entry->castShadow = false;
            }
        }
        const Vec3 light = hud::fitLight(siting->fits);
        if (ghost.node) {
            ghost.node->translation = siting->at;
            ghost.node->rotation = fromAxisAngle(siting->turn * 0.01745329f, {0.f, 1.f, 0.f});
            for (auto& entry : ghost.node->find<scene::MeshComponent>()->meshes) entry.emissive = light;
        }
        const bool moved = std::abs(ghost.ringAt[0] - siting->at.x) + std::abs(ghost.ringAt[1] - siting->at.z) + std::abs(ghost.ringAt[2] - siting->range) > 0.05f;
        if (siting->range > 0.f && (moved || !ghost.ringEntry || !ghost.ringEntry->mesh)) {
            ghost.ringAt[0] = siting->at.x, ghost.ringAt[1] = siting->at.z, ghost.ringAt[2] = siting->range;
            ghost.ring.setMeshData(host::groundRing(siting->at, siting->range, [&](float x, float z) { return world.heightAt(x, z); }));
            if (!ghost.ringEntry) {
                ghost.ringEntry = &graph.root().createChild("ghost-ring").attach<scene::MeshComponent>().addMesh(&ghost.ring);
                ghost.ringEntry->castShadow = false;
            }
            ghost.ringEntry->mesh = &ghost.ring;
        } else if (siting->range <= 0.f && ghost.ringEntry) ghost.ringEntry->mesh = nullptr;
        if (ghost.ringEntry) ghost.ringEntry->emissive = light;
    };
    std::map<std::string, bool> sites; // which placements came from the module
    const runtime::SiteStore siteStore{[&](const std::string& id) { return anchors.count(id) > 0; },
                                       [&](const std::string& id, Vec3 at, float turn) { anchors[id] = at; anchorTurns[id] = turn; },
                                       [&](const std::string& id) { anchors.erase(id); anchorTurns.erase(id); }};
    // Obstacles of the module close cells of the navigation grid; the route preview follows them.
    runtime::Obstacles obstacles;
    runtime::SolidProps solidProps;
    runtime::ModuleBodies moduleBodies;
    std::vector<std::pair<entity::Entity, std::vector<runtime::EffectHandle>>> fires; // runtime::Fire and its effect
    const runtime::ModuleBodies::Locate locateTurned = [&](const std::string& id, Vec3& at, float& yaw) {
        if (!locate(id, at)) return false;
        yaw = anchorTurns[id];
        return true;
    };
    std::size_t previewRevision = std::size_t(-1);
    bool previewClear = false;
    std::string previewOf;
    std::vector<std::vector<Vec3>> previewWays; ///< the same ways on the small map
    fuhgl::render::Mesh previewMesh;
    scene::MeshEntry* preview = nullptr;
    bool previewDrawn = false; // there are arrows to show; a cutscene hides them
    const auto updateObstacles = [&](float seconds) {
        const auto fallen = obstacles.update(registry, npcs, locateTurned, seconds);
        solidProps.update(registry, npcs, locateTurned, [&](const std::string& name) { std::string unused; return meshLibrary.find(root, manifest, name, unused); });
        if (!fallen.empty()) playAudio.cue(runtime::PlayAudio::Cue::Defeat);
        std::vector<runtime::RoutePreview> shown; // from every side somebody comes
        registry.each<runtime::RoutePreview>([&](entity::Entity, runtime::RoutePreview& value) { shown.push_back(value); });
        if (shown.empty()) { previewWays.clear(); previewDrawn = false; if (preview) preview->mesh = nullptr; previewRevision = std::size_t(-1); return; }
        const bool clear = hud::comfort().clearColours;
        std::string which;
        for (const auto& one : shown) { which += one.from + ':'; for (const auto& id : one.route) which += id + ','; }
        if (previewRevision == npcs.grid().revision() && previewClear == clear && previewOf == which) return;
        previewRevision = npcs.grid().revision();
        previewClear = clear;
        previewOf = which;
        fuhgl::render::MeshData arrows;
        previewWays.clear();
        for (const auto& one : shown) {
            std::vector<Vec3> goals, path;
            Vec3 from, goal;
            for (const auto& id : one.route) if (locate(id, goal)) goals.push_back(goal);
            const bool reachable = locate(one.from, from) && npcs.routePath(from, goals, path);
            float metres = 0.f;
            for (std::size_t i = 1; i < path.size(); ++i) metres += length(path[i] - path[i - 1]);
            if (once) std::cout << "Route preview: " << (reachable ? std::to_string(int(metres + 0.5f)) + " m" : "no way") << '\n';
            if (reachable) previewWays.push_back(path);
            const auto more = host::routeArrows(path, [&](float x, float z) { return world.heightAt(x, z); });
            const auto first = unsigned(arrows.vertexCount());
            arrows.vertices.insert(arrows.vertices.end(), more.vertices.begin(), more.vertices.end());
            for (const unsigned index : more.indices) arrows.indices.push_back(first + index);
        }
        if (clear) for (std::size_t v = 0; v + 10 < arrows.vertices.size(); v += 11) arrows.vertices[v + 6] = 1.f, arrows.vertices[v + 7] = .8f, arrows.vertices[v + 8] = .2f; // red on grass is hard to see for many
        if (!preview) {
            preview = &graph.root().createChild("route-preview").attach<scene::MeshComponent>().addMesh(&previewMesh);
            preview->castShadow = false;
        }
        preview->emissive = clear ? Vec3{.6f, .42f, .05f} : Vec3{.55f, .05f, .03f};
        if (!arrows.indices.empty()) previewMesh.setMeshData(arrows);
        previewDrawn = !arrows.indices.empty();
        preview->mesh = previewDrawn ? &previewMesh : nullptr;
    };
    // The hero: his figure, a ring under him and a mark where he was sent.
    struct HeroLook { scene::Node *node = nullptr, *goal = nullptr; scene::MeshEntry *entry = nullptr, *ring = nullptr, *mark = nullptr; std::string model; fuhgl::render::Mesh disc; WornLook worn; } heroLook;
    const auto showHero = [&] {
        const auto* hero = heroOf();
        runtime::ModelVisual visual;
        auto* model = hero && runtime::heroVisual(*hero, visual, hud::comfort().hitstop) ? modelNamed(visual.model) : nullptr;
        if (!model) {
            if (heroLook.node) heroLook.entry->mesh = heroLook.ring->mesh = heroLook.mark->mesh = nullptr, dressWorn(*heroLook.node, heroLook.worn, {}, nullptr, 0);
            return;
        }
        if (!heroLook.node) {
            playerEntry.mesh = nullptr; // the engine's own figure makes room, its physics go on
            heroLook.node = &graph.root().createChild("hero");
            heroLook.entry = &heroLook.node->attach<scene::MeshComponent>().addLodMesh(model->frames[0]);
            physics::BodySettings disc;
            disc.shape = physics::BodyShape::Cylinder;
            disc.halfExtents = {0.6f, 0.05f, 0.6f};
            heroLook.disc.setMeshData(runtime::PlayObjects::bodyMesh(disc, {0.9f, 0.68f, 0.15f}));
            const auto addDisc = [&](scene::Node& node) {
                auto& entry = node.attach<scene::MeshComponent>().addMesh(&heroLook.disc);
                entry.castShadow = false;
                entry.emissive = {0.3f, 0.2f, 0.03f};
                return &entry;
            };
            auto& ring = heroLook.node->createChild("ring");
            ring.translation = {0.f, 0.1f, 0.f}; // kerbs and cobbles must not cut it
            heroLook.ring = addDisc(ring);
            heroLook.ring->moves = true;
            heroLook.goal = &graph.root().createChild("hero-goal");
            heroLook.goal->scale = {0.5f, 1.f, 0.5f};
            heroLook.mark = addDisc(*heroLook.goal);
        }
        if (heroLook.model != visual.model) { dressFigure(*heroLook.entry, *model); heroLook.model = visual.model; }
        const auto shownFrame = runtime::visualFrame(visual, model->frames.size(), model->stride);
        const auto& frame = model->frames[shownFrame];
        dressWorn(*heroLook.node, heroLook.worn, visual.wears, model, shownFrame);
        for (std::size_t i = 0; i < heroLook.worn.pieces.size(); ++i) heroLook.worn.parts[i].entry->lod = nullptr;
        heroLook.entry->mesh = const_cast<fuhgl::render::Mesh*>(&frame.level(0));
        heroLook.entry->lod = nullptr; // always in full detail: the camera follows him, and coarse levels blur face and clothes
        heroLook.node->translation = visual.position;
        if (!model->marks.empty()) modelMarks.show("hero", {&model->marks, &model->sockets, model->frames.size()}, {visual.position, visual.yaw, {1.f, 1.f, 1.f}, shownFrame});
        // A blow throws him back a little and flashes red.
        heroLook.node->rotation = fromAxisAngle(visual.yaw, {0.f, 1.f, 0.f}) * fromAxisAngle(0.22f * hero->flinch, {1.f, 0.f, 0.f});
        heroLook.entry->emissive = Vec3{0.55f, 0.04f, 0.02f} * hero->flinch;
        heroLook.ring->mesh = hero->health > 0.f && !cinematics.playing() ? &heroLook.disc : nullptr;
        const bool sent = !hero->done && !hero->path.empty();
        heroLook.mark->mesh = sent && !cinematics.playing() ? &heroLook.disc : nullptr;
        if (sent) heroLook.goal->translation = hero->path.back() + Vec3{0.f, 0.12f, 0.f};
    };
    std::vector<runtime::Impact> left; ///< where bodies vanished
    std::vector<std::pair<entity::Entity, runtime::EffectHandle>> lasting; // runtime::LastingEffect
    const std::size_t particlePlaces = high ? effectParticles.maxSystems : effectParticles.maxSystems / 2; // each layer of an effect takes one
    struct Trail { entity::Entity shot; runtime::EffectHandle handle; float rest; };
    std::vector<Trail> trails; // effects that follow a projectile of the same name
    // Only the current strategy view reacts. Unseen or distant battles must not shake the screen.
    const auto requestCamera = [&](Vec3 at, float strength) {
        if (!strategic() || !runtime::isOn(comfort, "camerareactions")) return;
        const auto focus = strategy.focus();
        const float distance = std::hypot(at.x - focus.x, at.z - focus.z);
        const float proximity = std::clamp((30.f - distance) / 15.f, 0.f, 1.f);
        if (proximity <= 0.f || window.height() <= 0 || window.width() <= 0) return;
        float x, y;
        const float aspect = float(window.width()) / float(window.height());
        if (strategy.project(at + Vec3{0.f, 1.f, 0.f}, aspect, x, y) && x >= 0.f && x <= 1.f && y >= 0.f && y <= 1.f)
            cameraReaction.request(strength * proximity);
    };
    // The shake layers of effects work with every camera.
    effectShake.setReaction(&cameraReaction);
    effectShake.setViewer([&] { return strategic() ? strategy.focus() : playerNode.translation; });
    const auto updateCombat = [&](float seconds) {
        updateProps();
        updateScenery(seconds);
        updateObstacles(seconds);
        for (auto& corpse : corpses) {
            if (corpse.time >= corpse.stay) continue;
            corpse.time += seconds;
            if (const float far = length(corpse.to - corpse.from); far > 0.1f) { // thrown by a blast: a short flight
                const float share = std::min(1.f, corpse.time / (0.25f + 0.07f * far));
                corpse.node->translation = corpse.from + (corpse.to - corpse.from) * share + Vec3{0.f, 1.8f * std::min(1.f, 0.3f * far) * 4.f * share * (1.f - share), 0.f};
            }
            if (corpse.leave.way != runtime::Leave::Way::Vanish) {
                const float share = (corpse.time - corpse.stay) / corpse.leave.seconds + 1.f;
                if (share > 0.f) {
                    const auto pose = runtime::leavePose(corpse.leave.way, share);
                    corpse.node->translation = corpse.to + pose.move;
                    corpse.node->scale = pose.scale;
                    corpse.node->rotation = corpse.turn * fromAxisAngle(pose.turn, {0.f, 1.f, 0.f}) * fromAxisAngle(pose.tilt, {1.f, 0.f, 0.f});
                }
                if (corpse.time >= corpse.stay && !corpse.leave.impact.empty()) left.push_back({corpse.node->translation, corpse.leave.impact});
            }
            showCorpse(corpse);
        }
        const auto removeTurrets = [&](const std::string& place) {
            for (auto top = turrets.lower_bound(place + '/'); top != turrets.end() && top->first.rfind(place + '/', 0) == 0; top = turrets.erase(top))
                graph.root().removeChild(top->second.node);
        };
        std::set<std::string> standing;
        registry.each<runtime::Attacker>([&](entity::Entity, runtime::Attacker& attacker) {
            standing.insert(attacker.at);
            Vec3 at;
            auto drawn = attackerLooks.find(attacker.at);
            if (drawn != attackerLooks.end() && drawn->second.model == attacker.model && drawn->second.turret == attacker.turret && drawn->second.crew == attacker.crew.size()) return;
            if (!locate(attacker.at, at)) return;
            auto turned = fromAxisAngle(0.f, {0.f, 1.f, 0.f});
            if (drawn != attackerLooks.end()) { // e.g. an upgraded tower; the turret keeps its direction
                graph.root().removeChild(drawn->second.node);
                if (const auto top = turrets.find(attacker.at + "/0"); top != turrets.end()) turned = top->second.node->rotation;
                removeTurrets(attacker.at);
                attackerLooks.erase(drawn);
            }
            auto& look = attackerLooks[attacker.at];
            look.model = attacker.model;
            look.turret = attacker.turret;
            look.crew = attacker.crew.size();
            if (auto* own = modelNamed(attacker.model)) {
                auto& node = graph.root().createChild("attacker");
                look.node = &node;
                node.translation = at;
                auto& component = node.attach<scene::MeshComponent>();
                dress(component.addLodMesh(own->frames[0]), *own);
                addSurface(component, *own);
                if (auto* top = modelNamed(attacker.turret)) {
                    for (std::size_t who = 0; who < std::max<std::size_t>(1, attacker.crew.size()); ++who) {
                        auto& turret = graph.root().createChild("turret");
                        turret.translation = at + Vec3{0.f, attacker.turretHeight, 0.f} + (attacker.crew.empty() ? Vec3{} : attacker.crew[who]);
                        turret.rotation = turned;
                        auto& entry = dress(turret.attach<scene::MeshComponent>().addLodMesh(top->frames[0]), *top);
                        turrets[attacker.at + '/' + std::to_string(who)] = {&turret, &entry, top, turretCycle};
                    }
                }
                return;
            }
            physics::BodySettings body;
            body.shape = physics::BodyShape::Cylinder;
            body.halfExtents = {1.2f, 3.f, 1.2f};
            auto& mesh = look.plain;
            mesh.setMeshData(runtime::PlayObjects::bodyMesh(body, {0.55f, 0.55f, 0.6f}));
            auto& node = graph.root().createChild("attacker");
            look.node = &node;
            node.translation = at + Vec3{0.f, 3.f, 0.f};
            node.attach<scene::MeshComponent>().addMesh(&mesh);
        });
        for (auto tower = attackerLooks.begin(); tower != attackerLooks.end();) { // destroyed ones
            if (standing.count(tower->first)) { ++tower; continue; }
            graph.root().removeChild(tower->second.node);
            removeTurrets(tower->first);
            tower = attackerLooks.erase(tower);
        }
        std::size_t thrown = 0;
        bool loud = false; // a blast
        registry.each<runtime::Blast>([&](entity::Entity, runtime::Blast&) { loud = true; });
        runtime::applyChanges(registry, npcs);
        impacts.clear();
        impacts.swap(left);
        const auto offsetAt = [](Vec3 at, float yaw, Vec3 o) {
            const float c = std::cos(yaw), s = std::sin(yaw);
            return at + Vec3{c * o.x + s * o.z, o.y, c * o.z - s * o.x};
        };
        // Where a figure holds something: an NPC by name, or the hero.
        const auto atFigure = [&](const runtime::LastingEffect& wish, Vec3& at) {
            if (wish.at == "hero" && heroLook.node && models.count(heroLook.model)) {
                const auto* hero = heroOf();
                runtime::ModelVisual visual;
                if (!hero || !runtime::heroVisual(*hero, visual)) return false;
                const auto found = models.find(visual.model);
                if (found == models.end()) return false;
                at = runtime::socketPoint(found->second.sockets, wish.socket, {visual.position, visual.yaw, {1.f, 1.f, 1.f}, runtime::visualFrame(visual, found->second.frames.size(), found->second.stride)}, wish.offset);
                return true;
            }
            for (std::size_t i = 0; i < npcLooks.size() && i < npcs.count(); ++i) if (const auto& agent = npcs.agent(i); !agent.removed && agent.placement == wish.at && npcLooks[i].shownPose) {
                at = runtime::socketPoint(npcLooks[i].shownPose->sockets, wish.socket, {agent.feet, agent.yaw, {1.f, 1.f, 1.f}, npcLooks[i].shownFrame}, wish.offset);
                return true;
            }
            return false;
        };
        const auto wishPlace = [&](const runtime::LastingEffect& wish, Vec3& place) {
            if (!wish.socket.empty()) return atFigure(wish, place);
            Vec3 at;
            float yaw = 0.f;
            if (!locateTurned(wish.at, at, yaw)) return false;
            place = offsetAt(at, yaw, wish.offset);
            return true;
        };
        // Effects that last: chimneys, portals. They keep their place while the renderer has one, and follow their entity.
        for (auto shown = lasting.begin(); shown != lasting.end();) {
            const auto* wish = registry.get<runtime::LastingEffect>(shown->first);
            Vec3 place;
            const bool keep = wish && runtime::isOn(graphics, "particles") && wishPlace(*wish, place);
            if (keep && effects.move(shown->second, {place.x, place.y, place.z})) { ++shown; continue; }
            if (!keep) effects.stop(shown->second);
            else if (wish->once) { ++shown; continue; } // played, stays listed so that it does not start again
            shown = lasting.erase(shown);
        }
        registry.each<runtime::LastingEffect>([&](entity::Entity entity, runtime::LastingEffect& wish) {
            if (std::any_of(lasting.begin(), lasting.end(), [&](const auto& shown) { return shown.first == entity; })) return;
            Vec3 place;
            if (!effects.has(wish.effect) || !runtime::isOn(graphics, "particles") || effects.activeCount() + 8 > effectParticles.maxSystems || !wishPlace(wish, place)) return;
            runtime::EffectHandle handle;
            if (effects.start(wish.effect, {place.x, place.y, place.z}, handle, error)) lasting.emplace_back(entity, handle);
        });
        // Burning places keep their effect for as long as they burn; when all places for particles are taken, models stand in.
        registry.each<runtime::Fire>([&](entity::Entity entity, runtime::Fire& fire) {
            if (fire.shown || !effects.has(fire.model) || !runtime::isOn(graphics, "particles")) return;
            Vec3 at;
            float yaw = 0.f;
            if (fire.point) at = *fire.point;
            else if (!locateTurned(fire.at, at, yaw)) return;
            const auto spots = runtime::fireSpots(fire, at, yaw);
            if (2 * (effects.activeCount() + spots.size()) + 8 > effectParticles.maxSystems) return; // two layers each, and room for explosions
            std::vector<runtime::EffectHandle> started;
            for (const auto& spot : spots) {
                runtime::EffectHandle handle;
                if (effects.start(fire.model, {spot.x, spot.y + 0.3f, spot.z}, handle, error)) started.push_back(handle);
            }
            fire.shown = !started.empty();
            if (fire.shown) fires.emplace_back(entity, std::move(started));
        });
        for (auto fire = fires.begin(); fire != fires.end();) {
            if (registry.get<runtime::Fire>(fire->first)) { ++fire; continue; }
            for (const auto handle : fire->second) effects.stop(handle);
            fire = fires.erase(fire);
        }
        moduleBodies.update(registry, npcs, collision, locateTurned, seconds, impacts);
        const auto* beforeHero = heroOf();
        const float beforeHealth = beforeHero ? beforeHero->health : 0.f;
        runtime::runHeroes(registry, npcs, collision, locateTurned, seconds);
        if (const auto* hero = heroOf(); hero && hero->placed && hero->health < beforeHealth && hero->hurtCameraKick > 0.f)
            requestCamera(hero->feet, hero->hurtCameraKick);
        runtime::runPickups(registry, seconds, &impacts);
        runtime::runThrowers(registry, npcs, throwers, locate, seconds, &thrown);
        runtime::runAttacks(registry, npcs, locate, seconds, shots, &impacts, [&](const std::string& id) {
            const auto turned = anchorTurns.find(id);
            return turned == anchorTurns.end() ? 0.f : turned->second;
        }, requestCamera);
        showHero(); // include feedback from the just-landed blows
        std::size_t flying = 0;
        // Projectiles and bodies share the nodes: both come and go quickly.
        const auto fly = [&](const std::string& name, Vec3 position, float yaw, float pitch, float time) {
            auto* model = modelNamed(name);
            if (!model) return;
            if (flying == flights.size()) {
                auto& node = graph.root().createChild("projectile");
                flights.push_back({&node, &dress(node.attach<scene::MeshComponent>().addLodMesh(model->frames[0]), *model)});
            }
            auto& flight = flights[flying++];
            dress(*flight.entry, *model);
            flight.entry->emissive = model->shine;
            const float phase = time / 0.8f;
            auto& frame = model->frames[std::size_t((phase - std::floor(phase)) * float(model->frames.size())) % model->frames.size()];
            flight.entry->mesh = const_cast<fuhgl::render::Mesh*>(&frame.level(0));
            flight.entry->lod = &frame;
            flight.node->translation = position;
            flight.node->rotation = fromAxisAngle(yaw, {0.f, 1.f, 0.f}) * fromAxisAngle(pitch, {1.f, 0.f, 0.f});
        };
        registry.each<runtime::Projectile>([&](entity::Entity, runtime::Projectile& projectile) {
            fly(projectile.by.projectile, projectile.position(), projectile.yaw(), projectile.pitch(), projectile.time);
        });
        // An effect asset named like the projectile follows it and leaves a trail. It glows on for a moment where the shot ended.
        for (auto trail = trails.begin(); trail != trails.end();) {
            bool shown = true;
            if (const auto* projectile = registry.get<runtime::Projectile>(trail->shot)) {
                const Vec3 at = projectile->position();
                shown = effects.move(trail->handle, {at.x, at.y, at.z});
            } else shown = (trail->rest -= seconds) > 0.f;
            if (shown) { ++trail; continue; }
            effects.stop(trail->handle);
            trail = trails.erase(trail);
        }
        registry.each<runtime::Projectile>([&](entity::Entity entity, runtime::Projectile& projectile) {
            if (!effects.has(projectile.by.projectile) || !runtime::isOn(graphics, "particles")) return;
            if (effectParticles.readyCount() + 14 > particlePlaces) return; // hits are more important
            if (std::any_of(trails.begin(), trails.end(), [&](const Trail& trail) { return trail.shot == entity; })) return;
            const Vec3 at = projectile.position();
            runtime::EffectHandle handle;
            if (effects.start(projectile.by.projectile, {at.x, at.y, at.z}, handle, error)) trails.push_back({entity, handle, 0.3f});
        });
        registry.each<runtime::Body>([&](entity::Entity, runtime::Body& body) {
            if (body.started && !body.done) fly(body.model, body.position, body.yaw, -body.roll, 0.f);
        });
        registry.each<runtime::Swing>([&](entity::Entity, runtime::Swing& swing) {
            if (swing.started && !swing.done) fly(swing.model, swing.position, swing.yaw, 0.f, 0.f);
        });
        registry.each<runtime::Pickup>([&](entity::Entity, runtime::Pickup& pickup) {
            if (pickup.visible()) fly(pickup.model, pickup.position(), pickup.yaw(), 0.f, pickup.age);
        });
        for (std::size_t i = flying; i < flights.size(); ++i) flights[i].entry->mesh = nullptr;
        std::optional<Vec3> flashAt; // hits without an own model
        for (const auto& impact : impacts) {
            // An effect asset (.vfx.json) of that name plays particles instead of the model, or beside it. Few at a time:
            // the renderer has effectParticles.maxSystems places, one more would come too late.
            bool played = false;
            if (effects.has(impact.model) && runtime::isOn(graphics, "particles") && effects.activeCount() + 4 <= effectParticles.maxSystems &&
                effectParticles.readyCount() + 4 <= particlePlaces) {
                runtime::EffectHandle handle;
                played = effects.start(impact.model, {impact.at.x, impact.at.y + 0.4f, impact.at.z}, handle, error);
                impactEffects += played;
            }
            if (played && (models.count(impact.model) == 0 || !models.at(impact.model).besideEffect)) continue;
            if (auto* model = modelNamed(impact.model)) addCorpse(impact.at, fromAxisAngle(0.f, {0.f, 1.f, 0.f}), *model, 0.7f, 0.7f, false);
            else flashAt = impact.at;
        }
        for (const auto& shot : shots) {
            const auto found = turrets.find(shot.at + '/' + std::to_string(shot.who));
            if (found == turrets.end()) continue;
            const auto aim = shot.to - shot.from;
            found->second.node->rotation = fromAxisAngle(std::atan2(-aim.x, -aim.z), {0.f, 1.f, 0.f});
            found->second.time = 0.f;
        }
        for (auto& [place, turret] : turrets) {
            turret.time = std::min(turret.time + seconds, turretCycle);
            const auto count = turret.model->frames.size();
            auto& frame = turret.model->frames[std::size_t(turret.time / turretCycle * float(count)) % count];
            turret.entry->mesh = const_cast<fuhgl::render::Mesh*>(&frame.level(0));
            turret.entry->lod = &frame;
        }
        if (flashTicks > 0 && --flashTicks == 0 && flash) flash->mesh = nullptr;
        if (!shots.empty() || thrown > 0 || loud) playAudio.cue(runtime::PlayAudio::Cue::Shot);
        if (!flashAt) return;
        if (!flash) {
            physics::BodySettings body;
            body.shape = physics::BodyShape::Ball;
            body.halfExtents = {0.6f, 0.6f, 0.6f};
            flashMesh.setMeshData(runtime::PlayObjects::bodyMesh(body, {1.f, 0.85f, 0.2f}));
            flashNode = &graph.root().createChild("flash");
            flash = &flashNode->attach<scene::MeshComponent>().addMesh(&flashMesh);
        }
        flash->mesh = &flashMesh;
        flashNode->translation = *flashAt + Vec3{0.f, 1.4f, 0.f};
        flashTicks = 8;
    };
    std::map<const void*, float> tops;  // height of each shared tree mesh
    for (const auto& tree : world.trees) {
        if (tree.prototype < 0 || std::size_t(tree.prototype) >= world.vegetationPrototypes.size()) continue;
        
        const auto& mesh = world.vegetationPrototypes[std::size_t(tree.prototype)];
        const auto [top, fresh] = tops.try_emplace(&mesh, 0.f);
        if (fresh)
            for (std::size_t v = 0; v < mesh.vertexCount(); ++v) top->second = std::max(top->second, mesh.vertices[v * fuhgl::render::MeshData::kFloatsPerVertex + 1]);
        if (const float height = top->second * tree.scale; height > 3.f) crowns.push_back({tree.position.x, height, tree.position.z});
    }
    // How much of the way from a figure to the eye is free: walls and hills, with `soft` also crowns and what the game built.
    const runtime::FollowCamera::Sight sight = [&](const Vec3& from, const Vec3& to, bool soft) {
        physics::RayHit hit;
        float open = collision.raycast(from, to, hit, physics::terrainLayer | physics::staticLayer) ? hit.fraction : 1.f;
        if (!soft || open < 1.f) return open;
        const float reach = std::hypot(to.x - from.x, to.z - from.z);
        const auto pillar = [&](const Vec3& at, float radius, float low, float high) { // does the ray cross this upright cylinder?
            const float dx = to.x - from.x, dz = to.z - from.z, square = dx * dx + dz * dz;
            if (square < 1e-4f) return;
            const float t = std::clamp(((at.x - from.x) * dx + (at.z - from.z) * dz) / square, 0.f, 1.f), y = from.y + (to.y - from.y) * t;
            if (std::hypot(from.x + dx * t - at.x, from.z + dz * t - at.z) < radius && y > low && y < high) open = std::min(open, t);
        };
        for (const auto& crown : crowns) {
            if (std::abs(crown.x - from.x) > reach + 8.f || std::abs(crown.z - from.z) > reach + 8.f) continue;
            const float ground = world.heightAt(crown.x, crown.z);
            pillar(crown, crown.y * 0.22f, ground + crown.y * 0.3f, ground + crown.y);
        }
        registry.each<runtime::Obstacle>([&](entity::Entity, runtime::Obstacle& obstacle) {
            const auto anchor = anchors.find(obstacle.at);
            if (anchor == anchors.end() || obstacle.top < 4.f) return;
            pillar(anchor->second, std::max(obstacle.halfX, obstacle.halfZ) + 0.6f, anchor->second.y, anchor->second.y + obstacle.top);
        });
        return open;
    };
    // Pictures come at another pace than the steps of the game. Camera and figures are drawn between the last two steps,
    // otherwise everything trembles: zero, one or two steps per picture.
    runtime::StrategyCamera strategyBefore = strategy;
    struct Glide { Vec3 from{}, to{}; fuhgl::math::Quat turnFrom{}, turnTo{}; };
    std::vector<Glide> npcGlides;
    Glide heroGlide;
    const auto rememberPlaces = [&](bool after) { // around every step
        const auto keep = [&](Glide& glide, const scene::Node& node) {
            if (after) glide.to = node.translation, glide.turnTo = node.rotation;
            else glide.from = glide.to, glide.turnFrom = glide.turnTo;
            if (length(glide.to - glide.from) > 1.5f) glide.from = glide.to, glide.turnFrom = glide.turnTo; // appeared or was moved
        };
        if (!after) strategyBefore = strategy;
        npcGlides.resize(npcNodes.size());
        for (std::size_t i = 0; i < npcNodes.size(); ++i) keep(npcGlides[i], *npcNodes[i]);
        if (heroLook.node) keep(heroGlide, *heroLook.node);
    };
    const auto glideTo = [&](float share) {
        const auto place = [share](const Glide& glide, scene::Node& node) {
            node.translation = glide.from + (glide.to - glide.from) * share;
            node.rotation = fuhgl::math::slerp(glide.turnFrom, glide.turnTo, share);
        };
        for (std::size_t i = 0; i < std::min(npcGlides.size(), npcNodes.size()); ++i) place(npcGlides[i], *npcNodes[i]);
        if (heroLook.node) place(heroGlide, *heroLook.node);
    };
    const auto stageOfScene = [&] {
        runtime::CinematicStage stage;
        stage.place = [&](const std::string& id, Vec3& at, float& yaw) {
            const auto found = anchors.find(id);
            if (found == anchors.end()) return false;
            at = found->second;
            if (const auto turn = anchorTurns.find(id); turn != anchorTurns.end()) yaw = turn->second;
            return true;
        };
        if (!isDungeon) stage.ground = [&](float x, float z) { return world.heightAt(x, z); };
        if (const auto* hero = heroOf()) { if (hero->placed) stage.hero = hero->feet; }
        else if (!strategic()) stage.hero = playerNode.translation;
        stage.sight = [&](const Vec3& from, const Vec3& to) { return sight(from, to, false); };
        stage.calm = !runtime::isOn(comfort, "camerareactions");
        return stage;
    };
    sceneStage = stageOfScene;
    std::map<std::string, runtime::EffectHandle> sceneEffects; // by the ID in the scene
    const auto showSceneEffects = [&] {
        const auto now = cinematics.frame(stageOfScene()).effects;
        for (auto shown = sceneEffects.begin(); shown != sceneEffects.end();)
            if (std::none_of(now.begin(), now.end(), [&](const auto& one) { return one.id == shown->first; })) effects.stop(shown->second), shown = sceneEffects.erase(shown);
            else ++shown;
        if (!runtime::isOn(graphics, "particles")) return;
        for (const auto& one : now) {
            const runtime::EffectPosition at{one.at.x, one.at.y, one.at.z};
            if (const auto shown = sceneEffects.find(one.id); shown != sceneEffects.end()) { effects.move(shown->second, at); continue; } // a short one that burnt out stays out
            runtime::EffectHandle handle;
            std::string why;
            if (!effects.start(one.effect, at, handle, why)) std::cerr << "Cinematic effect " << one.id << ": " << why << '\n';
            sceneEffects.emplace(one.id, handle); // also a failed one: said once
        }
    };
    struct SceneActor { std::string model; scene::Node* node = nullptr; scene::MeshEntry* entry = nullptr; ModelLook* look = nullptr; std::unique_ptr<fuhgl::render::Mesh> between{}; };
    fuhgl::render::MeshData poseA, poseB, poseC;
    std::map<std::string, SceneActor> sceneActors;
    const auto showSceneActors = [&](const runtime::CinematicFrame& frame) { // once per picture, so they glide
        for (auto shown = sceneActors.begin(); shown != sceneActors.end();)
            if (std::none_of(frame.actors.begin(), frame.actors.end(), [&](const auto& one) { return one.id == shown->first && one.model == shown->second.model; })) {
                if (shown->second.node) graph.root().removeChild(shown->second.node);
                shown = sceneActors.erase(shown);
            } else ++shown;
        for (const auto& one : frame.actors) {
            auto& actor = sceneActors[one.id];
            if (actor.model.empty()) {
                actor.model = one.model;
                actor.look = modelNamed(one.model);
                if (!actor.look || actor.look->frames.empty()) { actor.look = nullptr; continue; }
                actor.node = &graph.root().createChild("scene-actor");
                auto& component = actor.node->attach<scene::MeshComponent>();
                addSurface(component, *actor.look);
                actor.entry = &dress(component.addLodMesh(actor.look->frames[0]), *actor.look);
                actor.entry->emissive = actor.look->shine;
                actor.entry->moves = true;
            }
            if (!actor.look) continue;
            actor.node->translation = one.at;
            actor.node->rotation = fromAxisAngle(one.yaw, {0.f, 1.f, 0.f});
            const auto pose = runtime::poseFrames(one, actor.look->frames.size(), actor.look->stride);
            actor.entry->mesh = const_cast<fuhgl::render::Mesh*>(&actor.look->frames[pose.first].level(0));
            actor.entry->lod = nullptr; // the camera may be close
            // Between two frames, and from one movement into the next, as long as the figures are built alike.
            const auto between = [](const ModelLook& look, const runtime::PoseFrames& at, fuhgl::render::MeshData& out) -> const fuhgl::render::MeshData* {
                if (look.poses.empty()) return nullptr;
                const auto& first = look.poses[at.first];
                return at.share > 0.01f && at.first != at.second && runtime::blendPoses(first, look.poses[at.second], at.share, out) ? &out : &first;
            };
            const auto* now = between(*actor.look, pose, poseA);
            if (now && one.share < 1.f && !one.before.model.empty())
                if (auto* old = modelNamed(one.before.model); old && !old->poses.empty())
                    if (const auto* from = between(*old, runtime::poseFrames(one.before, old->poses.size(), old->stride), poseB); from && runtime::blendPoses(*from, *now, one.share, poseC)) now = &poseC;
            if (now && now != &actor.look->poses[pose.first]) {
                if (!actor.between) actor.between = std::make_unique<fuhgl::render::Mesh>();
                actor.between->setMeshData(*now, fuhgl::Buffer::Usage::DynamicDraw);
                actor.entry->mesh = actor.between.get();
            }
        }
    };
    struct Spoken { audio::SoundHandle handle; double began = 0.0; bool heard = false; }; // scene time in seconds
    std::vector<Spoken> spoken;
    double widestDrift = 0.0;
    const auto hushScene = [&] {
        if (auto* engine = playAudio.engine()) for (const auto& one : spoken) engine->stop(one.handle);
        spoken.clear();
        playAudio.endVoices();
    };
    const auto pauseScene = [&](bool on) { // behind a menu the voices wait as well
        cinematics.pause(on);
        if (auto* engine = playAudio.engine()) for (const auto& one : spoken) engine->setPaused(one.handle, on);
    };
    bool scenePaused = false;
    std::function<void(float)> advanceSky;
    /// True: a scene holds the world, nothing else happens in this step.
    const auto playScene = [&](double seconds) {
        const std::string before = cinematics.playing() ? cinematics.current() : std::string();
        if (std::exchange(scenePaused, false)) pauseScene(false);
        const double sceneNow = cinematics.clock().milliseconds() / 1000.0;
        const bool again = cinematics.again();
        if (auto* engine = playAudio.engine(); engine && !spoken.empty()) { // the last voice leads: what is heard cannot wait
            auto& last = spoken.back();
            const double at = engine->seconds(last.handle);
            last.heard = last.heard || at >= 0.0;
            if (at > 0.0 && cinematics.choosing()) last.began = sceneNow - at; // it speaks on while the player decides
            const double ahead = at <= 0.0 ? 0.0 : at - (sceneNow - last.began); // 0: no output takes it
            widestDrift = std::max(widestDrift, std::abs(ahead));
            cinematics.follow(once ? 0.0 : ahead);
            spoken.erase(std::remove_if(spoken.begin(), spoken.end(), [&](const Spoken& one) { return one.heard && !engine->isPlaying(one.handle); }), spoken.end());
        }
        const auto covered = cinematics.playing() ? cinematics.frame({}).cover : std::array<float, 4>{}; // the colour the scene ends in
        const auto out = cinematics.step(registry, seconds);
        if (out.ended || out.silence) hushScene();
        if (cinematics.playing() && heroLook.node) heroLook.ring->mesh = heroLook.mark->mesh = nullptr; // marks for playing, not for watching; the next update brings them back
        if (!out.voices.empty() && playAudio.active()) {
            for (const auto& voice : out.voices) {
                const auto at = anchors.find(voice.place);
                std::string silent; // the subtitle says it as well
                const auto handle = playAudio.voice(root, manifest, voice.name, at == anchors.end() ? std::nullopt : std::optional<Vec3>(at->second), out.duck, silent);
                if (handle.valid()) spoken.push_back({handle, cinematics.clock().milliseconds() / 1000.0});
                else if (!silent.empty()) std::cerr << "Cinematic voice " << voice.name << ": " << silent << '\n';
            }
        }
        if (const double drift = out.ended ? std::exchange(widestDrift, 0.0) : 0.0; drift > 0.0) std::cout << "Voices and picture were at most " << int(drift * 1000.0 + 0.5) << " ms apart\n";
        if (out.ended && !again && out.next) {
            if (covered[3] > 0.95f) run.curtain = std::array<float, 3>{covered[0], covered[1], covered[2]};
            if (out.next->menu) {
                std::cout << "Cinematic leads to the start screen\n";
                if (once) run.toTitle = false; else run.toTitle = restart = true, window.setShouldClose(true);
            } else if (!run.game || !run.state) std::cerr << "Cinematic cannot go on in another level: the project has no game.json\n";
            else {
                std::string reason;
                if (nativeModules.active() && !nativeModules.save(registry, true, run.state->modules, reason)) std::cerr << "Cannot travel: " << reason << '\n';
                else {
                    std::cout << "Cinematic leads to level " << out.next->level << (out.next->at.empty() ? "" : " at " + out.next->at) << '\n';
                    run.next = runtime::LevelLoadRequest{out.next->level, out.next->at};
                    run.view.reset();
                    effects.clear(), modelMarks.clear(), anchoredEffects.clear();
                    logic.rememberLevel(level.id);
                    if (!once) { restart = true; window.setShouldClose(true); }
                }
            }
        }
        sceneSky = cinematics.playing() ? cinematics.frame({}).sky : std::nullopt;
        for (const auto& sound : out.sounds) {
            const auto at = anchors.find(sound.place);
            const auto place = at == anchors.end() ? std::nullopt : std::optional<Vec3>(at->second);
            std::string silent; // a missing sound never stops a scene
            if (!playAudio.game() || !playAudio.game()->play(sound.name, place)) playAudio.playSound(root, manifest, sound.name, place, silent);
        }
        if (playAudio.game() && (out.music || out.ended)) playAudio.game()->scene(out.ended ? std::nullopt : out.music, out.musicFade);
        sceneNews.insert(sceneNews.end(), out.rules.begin(), out.rules.end());
        if (out.ended && !once) {
            std::ofstream file(seenFile);
            for (const auto& id : cinematics.seen()) file << id << '\n';
        }
        showSceneEffects();
        if (out.ended) std::cout << "Cinematic over: " << (before.empty() ? out.rules.back().second : before) << '\n';
        if (!cinematics.playing()) return false;
        if (before.empty()) { // what the player held down does not go on behind the scene
            std::cout << "Cinematic: " << cinematics.current() << '\n';
            missingInScene.clear();
            for (auto k : {fuhgl::Key::W, fuhgl::Key::A, fuhgl::Key::S, fuhgl::Key::D, fuhgl::Key::Q, fuhgl::Key::E,
                           fuhgl::Key::LeftShift, fuhgl::Key::RightShift}) camera.onKey(k, fuhgl::Action::Release);
            turning = false;
            heldFor = -1.0;
        }
        driving = {};
        wheel = 0.f;
        jumpPressed = interactPressed = false;
        if (!cinematics.holdsWorld()) return false;
        sceneHeld = true;
        if (playAudio.active()) playAudio.engine()->update(float(seconds));
        recordSound(seconds);
        effects.advance(seconds); // flames go on while the world stands still
        heldSeconds += seconds;
        if (advanceSky) advanceSky(float(seconds)); // and so do rain and clouds
        cameraReaction.clear(); // the scene holds the camera
        if (savePressed) quickSave();
        return true;
    };
    std::function<void(float)> moveFreely;
    const auto updateStrategy = [&](float seconds) {
        registry.each<runtime::StrategyView>([&](entity::Entity, runtime::StrategyView& view) {
            if (hasStrategy) return;
            const auto anchor = anchors.find(view.focus);
            strategy.start(anchor == anchors.end() ? playerNode.translation : anchor->second, view.distance);
            strategy.setAngles(view.tilt, view.turn + anchorTurns[view.focus] * 57.29578f, view.fov); // turned like the placement
            if (run.startNear) {
                if (run.view) strategy = run.view->strategy, chase = run.view->chase, strategy.move(*run.startNear - run.view->hero);
                else strategy.start(*run.startNear, view.distance);
                strategyBefore = strategy;
            }
            hasStrategy = true;
            if (streaming && !streaming->ensure(playerNode.translation, strategy.focus())) failed = true;
        });
        if (hasStrategy && (targetMeshes.empty() || activeTargets != listTargets())) paintTargets(); // a module switched some on or off
        if (!strategic()) return;
        const auto axis = [&](fuhgl::Key plus, fuhgl::Key minus) { return float(camera.isDown(plus)) - float(camera.isDown(minus)); };
        const runtime::StrategyView* wish = nullptr;
        registry.each<runtime::StrategyView>([&](entity::Entity, runtime::StrategyView& view) { if (!wish) wish = &view; });
        if (const auto* hero = heroOf(); wish && wish->follow && hero && hero->placed && !cameraByHand) {
            strategy.rotate(axis(fuhgl::Key::E, fuhgl::Key::Q) * 1.5f * seconds);
            chase.tilt(axis(fuhgl::Key::PageDown, fuhgl::Key::PageUp) * 0.7f * seconds);
            chase.zoom(wheel);
            wheel = 0.f;
            chase.update(strategy, *wish, hero->feet, sight, seconds);
            steer(seconds);
            return;
        }
        heldFor = -1.0;
        if (chase.active() && !cameraByHand && chase.release(strategy, seconds)) return;
        if (once) moveFreely(seconds); // in a window with every picture, see the render loop
    };
    // The free camera moves with the pictures, not with the steps of the game: those come zero, one or two at a time, which looks like trembling.
    moveFreely = [&](float seconds) {
        const auto axis = [&](fuhgl::Key plus, fuhgl::Key minus) { return float(camera.isDown(plus)) - float(camera.isDown(minus)); };
        const float right = axis(fuhgl::Key::D, fuhgl::Key::A) + driving.x, forward = axis(fuhgl::Key::W, fuhgl::Key::S) + driving.y;
        if (right != 0.f || forward != 0.f) followHero = false;
        strategy.drive(right, forward, axis(fuhgl::Key::E, fuhgl::Key::Q), seconds);
        if (const auto* hero = followHero ? heroOf() : nullptr; hero && hero->placed) strategy.approach(hero->feet, std::min(1.f, 6.f * seconds));
        strategy.tilt(axis(fuhgl::Key::PageDown, fuhgl::Key::PageUp) * 0.7f * seconds);
        strategy.zoom(wheel);
        wheel = 0.f;
        strategy.update(seconds);
        if (!isDungeon) { // over hills the focus glides along the ground
            const auto at = strategy.focus();
            float ground = world.heightAt(at.x, at.z); // the lie of the land around it, not every kerb and ditch
            for (int i = 0; i < 8; ++i) ground += world.heightAt(at.x + 9.f * std::cos(0.7853982f * float(i)), at.z + 9.f * std::sin(0.7853982f * float(i)));
            strategy.setFocusHeight(at.y + (ground / 9.f - at.y) * (1.f - std::exp(-3.f * seconds)));
        }
    };
    auto update = [&](double seconds) {
        synchronizePointer();
        if (playAudio.game()) playAudio.game()->menu(menu.open() && menu.screen() == runtime::MenuScreen::Title);
        if (menu.open()) {
            pendingPrimary = false;
            if (cinematics.playing() && !std::exchange(scenePaused, true)) pauseScene(true);
            cameraReaction.clear();
            if (playAudio.active()) playAudio.engine()->update(float(seconds)); // clicks and music go on
            if (savePressed) quickSave();
            return; // the game stands still behind a menu
        }
        if (failed || run.next || playScene(seconds)) { pendingPrimary = false; return; }
        if (!bindings.synchronize() || systems.run(entity::Phase::Fixed, registry, {seconds, 0.0}) != 1) failed = true;
        if (!failed && !run.next && nativeModules.active()) { // after the rules booked what the module asked for
            if (savePressed) quickSave();
            if (const auto soon = runtime::takePrepare(registry); soon && run.prepare) run.prepare(*soon);
            if (once && run.between) run.between(); // no pictures in a smoke test
            if (const auto travel = runtime::takeTravel(registry)) {
                std::string reason;
                if (!run.game || !run.state) std::cerr << "Cannot travel: the project has no game.json\n";
                else if (!nativeModules.save(registry, true, run.state->modules, reason)) std::cerr << "Cannot travel: " << reason << '\n';
                else {
                    std::cout << "Travel: " << travel->level << (travel->at.empty() ? "" : " at " + travel->at) << '\n';
                    run.next = runtime::LevelLoadRequest{travel->level, travel->at, travel->near};
                    run.view.reset();
                    if (const auto* hero = heroOf(); hero && travel->near && strategic()) run.view = GameRun::View{strategy, chase, hero->feet};
                    effects.clear(), modelMarks.clear(), anchoredEffects.clear();
                    logic.rememberLevel(level.id);
                    if (travel->fresh) run.state->refresh(*run.game);
                    if (!once) { restart = true; window.setShouldClose(true); }
                }
            }
        }
        {
            std::vector<entity::Entity> ends;
            registry.each<runtime::EndRunRequest>([&](entity::Entity entity, runtime::EndRunRequest& request) { ends.push_back(entity); run.toTitle = request.toTitle; });
            for (const auto entity : ends) registry.destroy(entity);
            if (!ends.empty()) requestFreshRun(run.toTitle);
        }
        // Match PlaySession: native fixed systems follow built-in logic/pose,
        // never run behind menus, after game end, or during a level switch.
        if (!failed && !run.next && nativeModules.active() && logic.outcome() == runtime::GameOutcome::Playing) {
            // A captured primary press is dispatched exactly once, in the
            // same fixed tick as the fresh eye sample. Scripted input enters
            // here too, but never asks the OS for a pointer lock.
            if (std::exchange(pendingPrimary, false) && wantsPointerCommands() &&
                !strategic() && camera.mode() == gameplay::CameraMode::Eyes &&
                (once || (captureAllowed() && window.pointerLocked())))
                registry.emplace<runtime::Command>(registry.create(), runtime::Command{"pointer.primary"});
            // Sample the fixed pose, not the last rendered camera (which may
            // be interpolated or absent in a headless run). Opt-in only.
            std::vector<runtime::AimTarget> aimTargets;
            bool preparedAim = false;
            registry.each<runtime::EyeAim>([&](entity::Entity, runtime::EyeAim& aim) {
                aim.sample = {};
                if (strategic() || camera.mode() != gameplay::CameraMode::Eyes || aim.range <= 0.f) return;
                if (!preparedAim) {
                    preparedAim = true;
                    camera.follow(gameplay::ThirdPersonCamera::RayQuery{}, playerNode.translation + Vec3{0.f, 1.2f, 0.f});
                    for (std::size_t i = 0; i < npcs.count(); ++i) {
                        const auto& agent = npcs.agent(i);
                        if (agent.removed || agent.defeated || !(agent.health > 0.f)) continue;
                        const float radius = float(agent.npc.radius), height = float(agent.npc.height);
                        aimTargets.push_back({agent.placement,
                            {agent.feet - Vec3{radius, 0.f, radius}, agent.feet + Vec3{radius, height, radius}}});
                    }
                }
                aim.sample = runtime::probeEyeAim(camera.eye(), camera.eyeDirection(), aim.range,
                    [&](Vec3 start, Vec3 end) {
                        return objects.raycast(collision, start, end, physics::allLayers & ~physics::characterLayer);
                    }, aimTargets);
            });
            if (!bindings.synchronize() || !nativeModules.step(registry, seconds, error)) {
                std::cerr << "Native gameplay failed: " << error << '\n';
                failed = true;
            } else {
                runtime::syncSites(registry, siteStore, sites);
                applySpawns();
                showSiting();
                updateCombat(float(seconds));
                watchDamage(float(seconds));
                if (auto* sounds = playAudio.game()) {
                    runtime::GameSounds::Tick tick;
                    tick.npcs = &npcs;
                    tick.locate = locate;
                    tick.shots = &shots;
                    tick.impacts = &impacts;
                    tick.ear = ear;
                    std::vector<runtime::GameSounds::Speaker> speakers;
                    for (const auto& item : scenery)
                        if (!item.talks.empty()) speakers.push_back({item.talks, item.way.away ? Vec3{1e6f, 0.f, 0.f} : item.way.at + Vec3{0.f, 1.5f, 0.f}});
                    tick.speakers = &speakers;
                    sounds->step(registry, tick, float(seconds));
                }
            }
        }
        runtime::LogicRequests asked;
        const runtime::QuestTickLink questLink{&registry, &logic, nullptr, &run.questActions, &objects,
            [&](const std::string& id) { return anchors.count(id) != 0; }, &asked, seconds};
        if (!runtime::nativeQuestFixedTick(run.quests,
                !failed && !run.next && !run.again && logic.outcome() == runtime::GameOutcome::Playing,
                nativeModules, registry, logic, instance, level.id, run.queryLevels, manifest, &npcs, error, questLink)) {
            std::cerr << "Quest gameplay failed: " << error << '\n';
            failed = true;
        }
        if (auto* motion = registry.get<Motion>(player); !failed && motion) {
            physics::CharacterState character{playerNode.translation, motion->verticalVelocity, motion->grounded};
            carryOut(asked, character);
            if (asked.teleport) {
                *motion = Motion{character.verticalVelocity, character.grounded};
                const entity::LocalPose pose{character.feet, playerNode.rotation, playerNode.scale};
                if (!bindings.applyPose(player, pose, pose, 1.f)) failed = true;
            }
        }
        if (const auto* offer = run.quests.enabled() ? runtime::shownQuestOffer(run.quests.runtime()) : nullptr;
            offer && heardOffer != std::make_pair(offer->instance, offer->activation)) {
            heardOffer = {offer->instance, offer->activation};
            std::cout << "Quest: " << (offer->speaker.empty() ? "" : offer->speaker + ": ") << runtime::questText(offer->text, offer->arguments) << '\n';
            std::string silent; // a missing voice leaves the subtitle
            if (!offer->voice.empty()) playAudio.playSound(root, manifest, offer->voice, std::nullopt, silent);
        }
        cameraReaction.step(float(seconds), runtime::isOn(comfort, "camerareactions"));
        updateStrategy(float(seconds));
        advanceSky(float(seconds));
        if (failed) window.setShouldClose(true);
    };
    advanceSky = [&](float seconds) {
        const auto sky = daylight();
        if (living) {
            const Vec3 focus = strategic() ? strategy.focus() : playerNode.translation;
            living->update(float(seconds), {sky.level, sky.clouds, sky.rain, sky.storm}, focus);
            std::vector<host::Breeze::Figure> walkers; // everyone who bends grass and bushes aside
            for (std::size_t i = 0; i < npcs.count(); ++i)
                if (!npcs.agent(i).removed && !npcs.agent(i).defeated) walkers.push_back({i + 1, npcs.agent(i).feet, 1.4f});
            registry.each<runtime::Hero>([&](entity::Entity, runtime::Hero& hero) { if (hero.health > 0.f) walkers.push_back({1ull << 40, hero.feet, 1.7f}); });
            if (!strategic()) walkers.push_back({1ull << 41, playerNode.translation, 1.2f});
            for (std::size_t i = 0; i < scenery.size(); ++i)
                if (!scenery[i].way.away && !scenery[i].talks.empty()) walkers.push_back({(1ull << 42) + i, scenery[i].way.at, 1.3f});
            living->breeze().walk(float(seconds), walkers, focus);
        }
        if (water) water->update(float(seconds), sky.rain);
        if (!hasDaylight && !sceneSky && weather) weather.reset(); // it was there only for a scene
        if (hasDaylight || (sceneSky && !isDungeon)) {
            if (hasDaylight) playAudio.setSky(sky.level, sky.rain, sky.storm);
            if (!weather) weather = std::make_unique<host::PlayWeather>(graph.root());
            const fuhgl::Camera& eye = strategic() ? static_cast<const fuhgl::Camera&>(strategy) : camera;
            const Vec3 at = strategic() ? strategy.focus() : playerNode.translation;
            if (weather->update(float(seconds), sky, eye.eye(), at - eye.eye(), at.y)) {
                playAudio.strike(weather->strikeDistance());
                if (once) std::cout << "Lightning at " << weather->seconds() << " s\n";
            }
        }
    };
    if (run.left) { // from the last tick of the old level to here nothing moved
        if (run.switched) std::cout << "Switched in " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - *run.left).count() << " ms\n";
        run.left.reset();
    }
    if (once) {
        using namespace std::chrono_literals;
        // --pick ID[,ID...]: the same path as mouse clicks, before the simulated ticks.
        if (!pickTest.empty()) {
            for (int tick = 0; tick < 2 && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
            for (std::size_t start = 0; (start <= pickTest.size() || run.next || run.again || loadRequested) && !failed;) {
                const auto end = std::min(pickTest.find(',', start), pickTest.size());
                if (run.next || run.again || loadRequested) { // the rest goes on in the other level
                    run.left = std::chrono::steady_clock::now();
                    run.picks = start < pickTest.size() ? pickTest.substr(start) : "wait:1";
                    restart = true;
                    return 0;
                }
                const auto wanted = pickTest.substr(start, end - start);
                start = end + 1;
                if (wanted == "save") { // F5
                    savePressed = true;
                    for (int tick = 0; tick < 30 && savePressed && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
                    continue;
                }
                if (wanted == "load") { loadRequested = true; start = std::min(start, pickTest.size()); continue; } // F9
                if (wanted.rfind("wait:", 0) == 0) { // let the game run between two clicks
                    const int ticks = std::clamp(std::atoi(wanted.c_str() + 5), 0, 100000);
                    for (int tick = 0; tick < ticks && !failed && !run.next && !run.again; ++tick) application.advanceGameplay(16'666'667ns, update);
                    continue;
                }
                if (wanted.rfind("pad:", 0) == 0) { // pad:LX/LY/RX/RY/BUTTONS:TICKS holds a controller like this, BUTTONS as the bits of PadState
                    fuhgl::PadState pad;
                    int ticks = 0;
                    if (std::sscanf(wanted.c_str(), "pad:%f/%f/%f/%f/%u:%d", &pad.leftX, &pad.leftY, &pad.rightX, &pad.rightY, &pad.buttons, &ticks) != 6) { std::cerr << "Bad step " << wanted << '\n'; return 1; }
                    for (int tick = 0; tick < std::clamp(ticks, 0, 100000) && !failed && !run.next && !run.again; ++tick) {
                        usePadState(&pad, 1.f / 60.f);
                        application.advanceGameplay(16'666'667ns, update);
                    }
                    const fuhgl::PadState rest;
                    usePadState(&rest, 1.f / 60.f);
                    continue;
                }
                if (wanted.rfind("live:", 0) == 0) { // live:SECONDS plays on at real speed, so work in the background gets its time
                    const auto begin = std::chrono::steady_clock::now();
                    const int ticks = std::clamp(std::atoi(wanted.c_str() + 5), 0, 600) * 60;
                    for (int tick = 0; tick < ticks && !failed && !run.next && !run.again; ++tick) {
                        application.advanceGameplay(16'666'667ns, update);
                        std::this_thread::sleep_until(begin + (tick + 1) * 16'666'667ns);
                    }
                    continue;
                }
                if (wanted.rfind("until:", 0) == 0) { // until:TEXT:TICKS lets it run until the module's HUD shows TEXT ("_" = blank)
                    const auto colon = wanted.rfind(':');
                    auto text = wanted.substr(6, colon > 6 ? colon - 6 : 0);
                    std::replace(text.begin(), text.end(), '_', ' ');
                    const int ticks = std::clamp(std::atoi(wanted.c_str() + colon + 1), 1, 100000);
                    const auto shown = [&] {
                        const auto& lines = nativeModules.hudLines();
                        return std::any_of(lines.begin(), lines.end(), [&](const std::string& line) { return line.find(text) != std::string::npos; });
                    };
                    int tick = 0;
                    while (tick < ticks && !failed && !run.next && !shown()) { application.advanceGameplay(16'666'667ns, update); ++tick; }
                    if (!shown() && !run.next) std::cout << "Never shown: " << text << '\n';
                    continue;
                }
                if (wanted.rfind("walk:", 0) == 0) { // walk:ID leads the figure to a placement, at most 20 s
                    const auto goal = anchors.find(wanted.substr(5));
                    for (int tick = 0; goal != anchors.end() && tick < 1200 && !failed && !run.next; ++tick) {
                        const Vec3 way{goal->second.x - playerNode.translation.x, 0.f, goal->second.z - playerNode.translation.z};
                        if (length(way) < 1.5f) break;
                        testWay = normalize(way);
                        application.advanceGameplay(16'666'667ns, update);
                    }
                    testWay = Vec3{};
                    std::cout << "Walked to " << wanted.substr(5) << (goal == anchors.end() ? ": unknown" : "") << '\n';
                    continue;
                }
                if (wanted == "pointer:primary") { // explicit headless opt-in test, not an OS input event
                    pendingPrimary = wantsPointerCommands() && !strategic() &&
                        camera.mode() == gameplay::CameraMode::Eyes;
                    for (int tick = 0; tick < 3 && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
                    continue;
                }
                if (wanted.rfind("key:", 0) == 0) { // semantic letter key press
                    if (wanted == "key:r" && !menu.open() && !cinematics.playing() &&
                        runtime::restartKeyStartsFresh(logic.outcome(), nativeModules.active())) {
                        requestFreshRun(false);
                        continue;
                    }
                    if (logic.outcome() != runtime::GameOutcome::Playing) continue;
                    const auto event = registry.create();
                    registry.emplace<runtime::Command>(event, runtime::Command{"key." + wanted.substr(4)});
                    for (int tick = 0; tick < 3 && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
                    continue;
                }
                if (wanted.rfind("hud:", 0) == 0) { // hud:ID presses a button of the drawn HUD
                    auto id = wanted.substr(4);
                    if (id.size() > 4 && id.compare(id.size() - 4, 4, ".alt") == 0) id.resize(id.size() - 4); // the right button on an item
                    const auto drawn = shownHud();
                    const auto* button = drawn ? hud::hudButton(*drawn, id) : nullptr;
                    std::cout << "HUD button " << wanted.substr(4) << ": " << (!button ? "not there" : button->enabled ? "pressed" : "disabled") << '\n';
                    if (button && button->enabled) pressHud(wanted.substr(4));
                    for (int tick = 0; tick < 3 && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
                    continue;
                }
                if (wanted.rfind("tip:", 0) == 0) { shownItem = wanted.substr(4); continue; } // tip:ID rests the mouse on an item, for its card
                if (wanted.rfind("look:", 0) == 0) { // look:ID:METRES or look:X/Z:METRES moves the strategy camera
                    const auto colon = wanted.rfind(':');
                    const auto where = wanted.substr(5, colon > 5 ? colon - 5 : 0);
                    const auto anchor = anchors.find(where);
                    const auto slash = where.find('/');
                    std::optional<Vec3> focus;
                    if (anchor != anchors.end()) focus = anchor->second;
                    else if (slash != std::string::npos) {
                        const float x = float(std::atof(where.c_str())), z = float(std::atof(where.c_str() + slash + 1));
                        focus = Vec3{x, world.heightAt(x, z), z};
                    }
                    if (hasStrategy && focus) {
                        cameraByHand = true;
                        strategy.keepAboveRoofs();
                        strategy.start(*focus, std::clamp(float(std::atof(wanted.c_str() + colon + 1)), 5.f, 500.f));
                        if (streaming && !streaming->ensure(playerNode.translation, *focus)) failed = true; // no frames in between to load it
                    }
                    else std::cerr << "Cannot look at " << wanted << '\n';
                    continue;
                }
                if (wanted.rfind("view:", 0) == 0) { // view:TILT/TURN/FOV in degrees
                    float tilt = 55.f, turn = 0.f, fov = 45.f;
                    std::sscanf(wanted.c_str() + 5, "%f/%f/%f", &tilt, &turn, &fov);
                    strategy.setAngles(tilt, turn, fov);
                    cameraByHand = true;
                    continue;
                }
                if (wanted.rfind("scene:", 0) == 0) { // scene:ID:TICKS starts a cutscene and shows it after so many ticks; scene:skip presses twice
                    const auto colon = wanted.find(':', 6);
                    const std::string id = wanted.substr(6, colon == std::string::npos ? colon : colon - 6);
                    if (id == "skip") cinematics.press(), cinematics.press();
                    else if (id.rfind("choose", 0) == 0) std::cout << "Scene choice " << (cinematics.choose(std::atoi(id.c_str() + 6) - 1) ? "made" : "not open") << '\n'; // scene:choose2
                    else if (id.rfind("again.", 0) == 0) cinematics.playAgain(id.substr(6)); // scene:again.ID:TICKS, as from the menu
                    else if (!id.empty()) registry.emplace<runtime::PlayCinematic>(registry.create(), runtime::PlayCinematic{id});
                    const int count = colon == std::string::npos ? 1 : std::atoi(wanted.c_str() + colon + 1);
                    for (int tick = 0; tick <= count && !failed && !run.next; ++tick) application.advanceGameplay(16'666'667ns, update);
                    std::cout << "Scene " << (cinematics.playing() ? cinematics.current() + " at " + std::to_string(int(cinematics.clock().milliseconds() + 0.5)) + " ms" : "none") << '\n';
                    continue;
                }
                if (wanted == "hero") { // where the hero stands and how the camera sees him
                    if (const auto* hero = heroOf())
                        std::cout << "Hero at " << hero->feet.x << '/' << hero->feet.z << (hero->walking ? " walking" : " standing") << ", camera "
                                  << strategy.distance() << " m, " << strategy.elevation() * 57.29578f << " degrees, step " << chase.step() << '\n';
                    continue;
                }
                if (wanted.rfind("site:", 0) == 0 || wanted.rfind("hover:", 0) == 0) { // free building: site:X/Z clicks there, hover:X/Z only holds the ghost there
                    const auto colon = wanted.find(':'), slash = wanted.find('/');
                    const auto* siting = sitingOf();
                    if (!siting || slash == std::string::npos) { std::cerr << "Nothing to place: " << wanted << '\n'; continue; }
                    Vec3 at{float(std::atof(wanted.c_str() + colon + 1)), 0.f, float(std::atof(wanted.c_str() + slash + 1))};
                    at.y = world.heightAt(at.x, at.z);
                    hovered = at;
                    if (wanted[0] == 's') {
                        runtime::Picked picked;
                        siteAt(*siting, at, picked);
                        std::cout << "Placed at: " << at.x << '/' << at.z << (picked.fits ? "" : ", does not fit") << '\n';
                        registry.emplace<runtime::Picked>(registry.create(), std::move(picked));
                    }
                    for (int tick = 0; tick < 3 && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
                    continue;
                }
                if (wanted.rfind("go:", 0) == 0) { // go:X/Z clicks on the ground there, go:foe on the NPC nearest to the hero
                    const auto slash = wanted.find('/');
                    auto* hero = heroOf();
                    Vec3 at{};
                    if (slash != std::string::npos) {
                        at = {float(std::atof(wanted.c_str() + 3)), 0.f, float(std::atof(wanted.c_str() + slash + 1))};
                        at.y = world.heightAt(at.x, at.z);
                    }
                    runtime::Picked picked;
                    float nearest = 1e30f;
                    if (hero && slash == std::string::npos)
                        for (std::size_t i = 0; i < npcs.count(); ++i)
                            if (const auto& agent = npcs.agent(i); !agent.removed && agent.health > 0.f && length(agent.feet - hero->feet) < nearest) {
                                nearest = length(agent.feet - hero->feet);
                                picked.npc = agent.placement;
                            }
                    picked.ground = slash != std::string::npos;
                    picked.at = at;
                    std::cout << "Sent to: " << (picked.ground ? wanted.substr(3) : picked.npc.empty() ? "nobody" : picked.npc) << '\n';
                    registry.emplace<runtime::Picked>(registry.create(), std::move(picked));
                    for (int tick = 0; tick < 3 && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
                    continue;
                }
                float x = 0.f, y = 0.f;
                selected.clear();
                for (const auto& sphere : pickSpheres())
                    if (sphere.id == wanted && hasStrategy && strategy.project(sphere.center, 16.f / 9.f, x, y)) click(x, y, 16.f / 9.f);
                bool resting = false; // not clickable right now: the module gets the ID anyway and decides
                registry.each<runtime::PickTarget>([&](entity::Entity, runtime::PickTarget& target) { resting = resting || (target.id == wanted && !target.active); });
                if (selected.empty() && chase.active()) // the camera is with the hero: as if somebody had scrolled there
                    for (const auto& sphere : pickSpheres()) resting = resting || sphere.id == wanted;
                if (resting) { selected = wanted; registry.emplace<runtime::Picked>(registry.create(), runtime::Picked{wanted}); }
                std::cout << "Picked: " << (selected.empty() ? "nothing" : selected) << '\n';
                for (int tick = 0; tick < 3 && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
            }
        }
        for (int tick = 0; tick < onceTicks && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
        if (failed || (!sceneHeld && length(playerNode.translation - spawn.state.feet) < 0.5f)) { std::cerr << "Player did not move\n"; return 1; }
        if (menuShot == "title") menu.openTitle(manifest.name, canLoad(), run.game ? run.game->credits : std::vector<std::string>{});
        else if (!menuShot.empty()) menu.openPause(canLoad(), saveSupported);
        if (menuShot == "graphics") menu.openGraphicsPage();
        if (menuShot == "controls") menu.openControlsPage();
        if (menuShot == "settings") menu.openSettingsPage();
        if (menuShot == "comfort") menu.openComfortPage();
        if (menuShot == "mode") { menu.openTitle(manifest.name, canLoad(), {}); menu.openModePage(0); }
        if (menu.open())
            std::cout << "Menu " << (menu.screen() == runtime::MenuScreen::Title ? "title" : "pause") << ": " << menu.items().size()
                      << " items, credits \"" << runtime::engineCredits().front() << "\"\n";
    }

    auto& renderer = application.renderer();
    renderer.clearLights(); // a restart builds the level again in the same window
    const float gloom = isDungeon && level.world ? float(level.world->dungeon.gloom) : 0.f;
    const Vec3 clearColor = isDungeon ? Vec3{0.06f, 0.07f, 0.09f} * (1.f - (high ? 0.99f : 0.85f) * gloom) : Vec3{0.55f, 0.68f, 0.82f};
    const Vec3 ambient = isDungeon ? Vec3{0.26f, 0.25f, 0.24f} * (1.f - gloom) + Vec3{0.05f, 0.055f, 0.08f} * ((high ? 0.16f : 1.f) * gloom) : // "high" works in linear light, where dark values show more
                                     Vec3{0.35f, 0.35f, 0.35f};
    renderer.setClearColor(clearColor);
    renderer.setAmbient(ambient);
    renderer.addLight(fuhgl::render::Light::directional({0.4f, -1.f, -0.3f}, {1.f, 0.95f, 0.85f}, isDungeon ? 0.75f * (1.f - gloom) : 1.3f));
    std::vector<host::TownLamp> dungeonLamps; ///< all of them; every picture takes the nearest
    {
        // Torches, lamps and lit period props: the 60 nearest to the spawn (renderer limit 64).
        auto lights = dungeon.level.lights;
        for (const auto& prop : periodProps)
            for (const auto& hint : prop.lights) {
                lights.emplace_back();
                lights.back().position = hint.position; lights.back().color = hint.color;
                lights.back().intensity = hint.intensity; lights.back().radius = hint.radius;
            }
        if (isDungeon) {
            for (const auto& light : lights)
                dungeonLamps.push_back({light.position, light.color, light.intensity * (1.f + (high ? 0.5f : 2.2f) * gloom), light.radius * (1.3f + 0.3f * gloom), false, light.flicker});
            lights.clear();
        }
        const Vec3 at = spawn.state.feet;
        std::sort(lights.begin(), lights.end(), [&](const auto& a, const auto& b) {
            return length(a.position - at) < length(b.position - at);
        });
        for (std::size_t i = 0; i < lights.size() && i < 60; ++i)
            renderer.addLight(fuhgl::render::Light::point(lights[i].position, lights[i].color, lights[i].intensity, lights[i].radius * 1.3f));
    }
    const auto sceneLights = renderer.lights(); // stable base; VFX lights never accumulate
    if (run.loading) run.loading->step(host::LoadingScreen::Start);
    runtime::PlayHud hud;
    hudRenderer.newLevel();
    if ((nativeModules.hud() || run.quests.enabled() || !cinematics.empty()) && !run.kept->hudPainted && !(run.kept->hudPainted = hudRenderer.create(nativeModules.hudPictures(), nativeModules.hudFont()))) { std::cerr << "Cannot create the drawn HUD\n"; return 1; }
    std::optional<Vec3> mapOf; ///< middle and radius the ground of the small map was painted for
    runtime::FigureView stage;
    hudRenderer.setFigure([&](const hud::HudRect& place, int height, double seconds) { // the hero at rest, whatever he does right now
        const auto* hero = heroOf();
        if (!hero) return;
        auto resting = *hero;
        resting.placed = true;
        resting.walking = false;
        resting.striking.clear();
        resting.health = std::max(1.f, hero->health);
        resting.time = float(seconds);
        runtime::ModelVisual visual;
        auto* model = runtime::heroVisual(resting, visual) ? modelNamed(visual.model) : nullptr;
        if (!model) return;
        const auto frame = runtime::visualFrame(visual, model->frames.size(), model->stride);
        std::vector<runtime::FigurePart> parts{{&model->frames[frame].level(0), {}, {}}};
        for (const auto& piece : runtime::wornPieces(resting.wears, model->sockets, [&](const std::string& name) { return models.count(name) > 0; })) {
            const auto& look = models.at(piece.model);
            parts.push_back({&look.frames[0].level(0), piece.shine, runtime::wornPlace(model->sockets[piece.socket], frame, look.fit)});
        }
        stage.draw(parts, place, height, -.45f * float(std::sin(seconds * .7)));
    });
    if (!hud.create()) { std::cerr << "Cannot create the HUD\n"; return 1; }
    DepthProbe smooth; ///< with four samples per pixel, for "smoothing" of the standard picture
    DepthProbe probe, small; ///< small: the standard picture when the window has more pixels than it may draw
    int smallWidth = 0, smallHeight = 0, smoothWidth = 0, smoothHeight = 0;
    bool smoothReady = false;
    if (once && !probe.create(pictureWidth, pictureHeight)) return 1;
    scene::FrameData frame;
    scene::ItemBatcher::Result drawn;
    const bool oldGraphics = !fuhgl::gl::version().atLeast(3, 3);
    scene::ItemBatcher batcher; // a crowd shares the meshes of its poses: one call for all in the same pose
    float windowGlow = -1.f;
    std::size_t windowRevision = 0;
    bool rendered = false;
    std::vector<double> simulationTimes; // --benchmark-stages
    std::vector<double> frameTimes; // --benchmark: milliseconds per finished frame
    double lastFrameMs = 0.0;
    if (run.loading) run.loading->finish(level.id);
    if (run.measured && run.stageStart) run.measured->loadMilliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - *run.stageStart).count();
    auto frameStart = std::chrono::steady_clock::now();
    auto lastPicture = std::chrono::steady_clock::now();
    float pictureSeconds = 1.f / 60.f; // evened out: single late pictures do not jerk the camera
    application.run([&](double seconds) {
        if (once) return;
        glideTo(1.f); // the game goes on from where things are, not from where they were drawn
        rememberPlaces(false);
        update(seconds);
        rememberPlaces(true);
    }, [&](int width, int height, double betweenSteps) {
        if (!once && run.between) run.between();
        if (!once && !run.measured) glideTo(float(std::clamp(betweenSteps, 0.0, 1.0)));
        if (!once) {
            const auto now = std::chrono::steady_clock::now();
            const float passed = std::min(0.1f, std::chrono::duration<float>(now - lastPicture).count());
            lastPicture = now;
            pictureSeconds += (passed - pictureSeconds) * 0.2f;
            pollPad(passed);
            synchronizePointer();
            const runtime::StrategyView* view = nullptr;
            registry.each<runtime::StrategyView>([&](entity::Entity, runtime::StrategyView& one) { if (!view) view = &one; });
            const auto* hero = heroOf();
            if (strategic() && !menu.open() && !failed && !cinematics.playing() && !chase.active() && !(view && view->follow && hero && hero->placed)) moveFreely(pictureSeconds);
        }
        if (run.measured) { width = pictureWidth; height = pictureHeight; } // drawn off screen, in the size of the stage
        if (run.measured) { // the game goes on, one tick per picture, and the camera turns once around
            const auto before = std::chrono::steady_clock::now();
            update(1.0 / 60.0);
            if (strategic()) strategy.rotate(6.2831853f / float(benchmarkFrames));
            simulationTimes.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count());
        }
        const auto sceneFrame = cinematics.frame(stageOfScene(), once || menu.open() ? 0.0 : std::clamp(betweenSteps, 0.0, 1.0) / 60.0);
        if (!sceneFrame.missing.empty() && sceneFrame.missing != missingInScene) std::cerr << "Cinematic " << cinematics.current() << ": " << (missingInScene = sceneFrame.missing) << " is not there, this shot is left out\n";
        if (preview) preview->mesh = previewDrawn && !sceneFrame.view ? &previewMesh : nullptr; // the way of the enemies is a help for the player, not part of the film
        // The strategy camera leaves the player figure behind, so the land around its focus loads as well.
        if (streaming && !streaming->update(playerNode.translation, sceneFrame.view ? std::optional<Vec3>(sceneFrame.view->look) : strategic() ? std::optional<Vec3>(strategy.focus()) : std::nullopt)) { failed = true; window.setShouldClose(true); return; }
        // Same native shapes as the solver; the player's own capsule never blocks the boom.
        camera.follow([&](Vec3 start, Vec3 end) {
            return objects.raycast(collision, start, end, physics::allLayers & ~physics::characterLayer);
        }, playerNode.translation + Vec3{0, 1.2f, 0});
        poseHumans();
        showSceneActors(sceneFrame);
        sceneMedia.show(cinematics.playing() ? &cinematics.clock().cinematic() : nullptr, cinematics.current(), cinematics.clock().milliseconds(), hudRenderer, once && !run.measured); // measured as it is played: late pictures of a film are left out
        if (heroLook.node) heroLook.node->scale = sceneFrame.hideHero ? Vec3{} : Vec3{1.f, 1.f, 1.f};
        auto gliding = strategy;
        if (!once && !run.measured && chase.active()) gliding = runtime::StrategyCamera::between(strategyBefore, strategy, float(std::clamp(betweenSteps, 0.0, 1.0)));
        const bool reacting = !menu.open() && runtime::isOn(comfort, "camerareactions");
        runtime::ReactionCamera reactionView(gliding, cameraReaction, reacting,
            once ? 0.f : float(std::clamp(betweenSteps, 0.0, 1.0)) / 60.f);
        runtime::ReactionCamera followView(camera, cameraReaction, reacting,
            once ? 0.f : float(std::clamp(betweenSteps, 0.0, 1.0)) / 60.f);
        fuhgl::Camera& ofGame = strategic() ? static_cast<fuhgl::Camera&>(reactionView) : followView;
        runtime::CinematicCamera ofScene(ofGame, sceneFrame);
        fuhgl::Camera& shown = sceneFrame.view ? static_cast<fuhgl::Camera&>(ofScene) : ofGame;
        if (living) {
            if (high) living->sync(*streaming);
            if (water) water->sync(*streaming);
            living->draw(shown.eye());
            if (water) water->draw();
            viewer = shown.eye();
        }
        if (living) {
            // Windows light up one after the other while it gets dark.
            const float glow = std::clamp((0.6f - daylight().level) / 0.35f, 0.f, 1.f);
            if (glow != windowGlow || streaming->revision() != windowRevision) {
                windowGlow = glow;
                windowRevision = streaming->revision();
                streaming->forEachMesh([&](scene::MeshEntry& entry, fuhglgraphics::world::ChunkMeshKind, int building) {
                    if (building == host::litWindow) entry.emissive = Vec3{2.6f, 1.35f, 0.42f} * (glow * (high && weather ? 0.4f : 1.f)); // the night exposure lifts them
                });
            }
        }
        const auto current = daylight();
        const float day = current.level, rain = current.rain, clouds = std::max(0.f, current.clouds - 0.4f) / 0.6f;
        const auto light = isDungeon ? host::SkyLight{{}, {1.f, 1.f, 1.f}, {1.f, 1.f, 1.f}, {1.f, 1.f, 1.f}, {}, 1.f} : host::skyLight(day, std::max(rain, 0.8f * clouds));
        // A house beside the picture throws its shadow into it: drawn into the shadow maps, not into the picture.
        // (the standard look collects its casters itself)
        scene::ShadowReach reach;
        reach.around = 8.f; // lamps
        if (!isDungeon) reach.direction = light.toLight * -1.f, reach.length = std::min(120.f, 30.f / std::max(light.toLight.y, 0.1f));
        frame.fires.clear(); // fillFrame only adds to them
        graph.fillFrame(frame, &shown, width, height, true, high && runtime::isOn(graphics, "shadows") ? &reach : nullptr);
        int drawnWidth = width, drawnHeight = height; // of the standard picture
        bool aside = false, smoothed = false; // drawn into a target of its own, with several samples per pixel
        const bool smoothing = !high && runtime::isOn(graphics, "smoothing");
        if (once) probe.bind();
        renderer.setLights(sceneLights);
        const auto times = [](const Vec3& a, const Vec3& b) { return Vec3{a.x * b.x, a.y * b.y, a.z * b.z}; };
        const Vec3 flash = Vec3{0.45f, 0.5f, 0.6f} * (weather ? weather->flash() : 0.f);
        const Vec3 sky = times(clearColor, light.sky) + flash, fill = times(ambient, light.ambient) + flash;
        renderer.setClearColor(sky);
        renderer.setAmbient(fill);
        const double pictureClock = double(ticks) / 60.0 + heldSeconds;
        const Vec3 lookedAt = sceneFrame.view ? sceneFrame.view->look : strategic() ? strategy.focus() : playerNode.translation;
        std::vector<host::TownLamp> sceneLamps;
        for (const auto& one : sceneFrame.lights) sceneLamps.push_back({one.at, {one.color.x, one.color.y, one.color.z}, one.intensity, one.range, false, false});
        const auto addModuleLamps = [&](auto& lamps) { // of the module and of its models, above and below ground
            registry.each<runtime::Lamp>([&](entity::Entity, runtime::Lamp& lamp) {
                const auto anchor = anchors.find(lamp.at);
                if (anchor == anchors.end()) return;
                lamps.push_back({anchor->second + Vec3{0.f, lamp.height, 0.f}, {lamp.color[0], lamp.color[1], lamp.color[2]},
                                 lamp.intensity, lamp.radius, lamp.nightOnly, lamp.flicker});
            });
            for (const auto& [at, prop] : props)
                if (prop.model->lamp.intensity > 0.f) lamps.push_back(lampOf(*prop.model, prop.node->translation, anchorTurns[at]));
        };
        if (isDungeon) {
            auto lamps = dungeonLamps;
            addModuleLamps(lamps);
            if (const auto* carrier = heroOf(); carrier && carrier->lantern > 0.f && carrier->placed)
                lamps.push_back({carrier->feet + Vec3{0.f, 2.4f, 0.f}, {1.f, 0.72f, 0.42f}, carrier->lantern * (high ? 0.45f : 1.f), carrier->lanternReach, false, true});
            host::appendTownLamps(sceneLamps, lookedAt, 0.f, pictureClock, renderer.lights(), sceneLamps.size()); // never left out for others
            host::appendTownLamps(std::move(lamps), lookedAt, 0.f, pictureClock, renderer.lights(),
                                  high ? std::size_t(high->lamps()) : host::standardLamps(oldGraphics));
        }
        if (!isDungeon && !renderer.lights().empty()) {
            auto& sun = renderer.lights().front();
            sun.direction = light.toLight * -1.f;
            sun.color = times(sun.color, light.color);
            if (!high) { // no eye that gets used to the dark: the night would be black
                sun.color = sun.color * (1.f + 1.8f * (1.f - day));
                renderer.setAmbient(fill * (1.f + 1.6f * (1.f - day)));
            }
            // Lamps of the level and its module, the nearest to what the camera looks at.
            auto lamps = torches;
            addModuleLamps(lamps);
            host::appendTownLamps(sceneLamps, lookedAt, 0.f, pictureClock, renderer.lights(), sceneLamps.size());
            host::appendTownLamps(std::move(lamps), lookedAt, day, pictureClock, renderer.lights(),
                                   high ? std::size_t(high->lamps()) : host::standardLamps(oldGraphics)); // the standard renderer runs through all of them for every pixel
        }
        viewedFrom = shown.eye();
        runtime::appendEffectLights(effects, renderer.lights(), effectBudget());
        const Vec3 cloudLight = isDungeon ? Vec3{0.30f, 0.26f, 0.22f} : Vec3{0.10f, 0.12f, 0.18f} + Vec3{0.95f, 0.88f, 0.76f} * light.daylight;
        const Vec3 cloudAmbient = isDungeon ? Vec3{0.16f, 0.15f, 0.15f} : Vec3{0.19f, 0.21f, 0.28f} + Vec3{0.20f, 0.23f, 0.27f} * light.daylight;
        const float exposed = high ? 0.10f + 0.70f * light.daylight : 1.f; // "high" is exposed for the night
        effectParticles.setLight(isDungeon ? Vec3{0.2f, 1.f, 0.3f} : light.toLight, cloudLight * exposed, cloudAmbient * exposed, high ? 0.16f + 0.50f * light.daylight : 1.f);
        if (high) {
            frame.view.camera = &shown;
            frame.view.lodEnabled = !(strategic() && strategy.fieldOfView() < 0.35f); // a telephoto view shows far things large
            frame.view.width = width;
            frame.view.height = height;
            frame.view.aspect = float(width) / float(height);
            frame.view.lights = renderer.lights();
            frame.view.clearColor = sky;
            frame.view.ambient = fill;
            frame.view.sunDirection = isDungeon ? normalize(Vec3{-0.4f, 1.f, 0.3f}) : light.toLight;
            frame.view.sunColor = isDungeon ? Vec3{} : times({8.f, 7.4f, 6.4f}, light.color);
            high->setWater(frame.flowWater.empty() ? nullptr : &frame.flowWater);
            high->setUnderground(isDungeon);
            high->setDaylight(isDungeon ? 0.f : light.daylight, isDungeon ? Vec3{} : light.rim);
            if (level.world && level.world->landscape) high->setMood(float(level.world->landscape->mood), strategic() ? strategy.focus().y : playerNode.translation.y);
            high->setGroundFog(isDungeon ? 0.f : current.fog, {current.fogColor[0], current.fogColor[1], current.fogColor[2]}, float(pictureClock),
                               level.world && level.world->landscape ? &world : nullptr);
            high->setLampFocus(lookedAt);
            high->setScene(sceneFrame.look ? &*sceneFrame.look : nullptr, sceneFrame.view ? sceneFrame.view->blur * (1.f - sceneFrame.game) : 0.f, sceneFrame.view ? sceneFrame.view->focus : 0.f);
            high->setPlants(living ? &living->batches() : nullptr);
            high->setWeather(weather ? &weather->system() : nullptr, weather ? weather->seconds() : 0.f);
            if (living) high->setWind(living->breeze().speed(), living->breeze().direction(), float(pictureClock), living->breeze().pressed());
            drawn = batcher.merge(frame, shown.eye());
            high->setItemPlaces(&batcher.places());
            // Append after batching: transient effect meshes must never become
            // batcher-owned instance meshes or persistent mover identities.
            const auto meshDrawCount = effectMeshes.append(runtime::isOn(graphics, "particles") ? &effects : nullptr, frame);
            drawn.before += meshDrawCount; drawn.after += meshDrawCount;
            frame.particleSystems = effectParticles.systems(shown);
            if (runtime::isOn(graphics, "particles")) {
                const auto fires = runtime::gatherEffectFires(effects, shown.eye(), pictureClock);
                frame.fires.insert(frame.fires.end(), fires.begin(), fires.end());
            }
            const auto ribbonPaths = runtime::isOn(graphics, "particles") ?
                effectParticles.ribbonPaths(effects) : std::vector<runtime::EffectRibbonPath>{};
            std::vector<fuhglgraphics::render::RibbonDraw> ribbonDraws;
            for (const auto& path : ribbonPaths) ribbonDraws.push_back(effectParticles.ribbonDraw(path));
            // No pool mutation between collecting these borrowed textures
            // and the synchronous G8 pass. Preserve scene material IDs.
            const auto decalDraws = effectParticles.decalDraws(effects);
            high->render(frame, once ? &probe.target() : nullptr, &ribbonDraws, &decalDraws);
            if (!once && high->keepFluent(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count()))
                std::cout << "Pictures took too long, saving level now " << high->savings() << " of " << fuhgame::host::HighQuality::mostSavings << "\n";
        } else {
            host::StandardLook::Scene now;
            now.focus = lookedAt;
            now.distance = sceneFrame.view ? std::clamp(length(sceneFrame.view->look - sceneFrame.view->eye), 6.f, 80.f) : strategic() ? strategy.distance() : 14.f;
            now.ground = isDungeon ? 0.f : world.heightAt(now.focus.x, now.focus.z);
            now.sky = sky;
            now.light = light;
            now.clouds = clouds;
            now.rain = rain;
            now.fog = current.fog;
            now.seconds = float(pictureClock);
            if (sceneFrame.look) now.exposure = float(sceneFrame.look->exposure);
            now.outside = !isDungeon;
            if (living) { now.wind = living->breeze().speed(); now.windDirection = living->breeze().direction(); now.pressed = &living->breeze().pressed(); }
            standardLook.prepare(renderer, graph, shown, now);
            if (once) probe.bind(); // the shadow map had its own target
            else if (!scaleStandard(width, height, small, smallWidth, smallHeight, run.megapixels, runtime::resolutionShare(graphics), smoothing)) fuhgl::Framebuffer::unbind();
            else { drawnWidth = smallWidth; drawnHeight = smallHeight; aside = true; }
            if (smoothing && (once || aside)) {
                if (smoothWidth != drawnWidth || smoothHeight != drawnHeight) {
                    smooth = DepthProbe();
                    smoothWidth = drawnWidth, smoothHeight = drawnHeight;
                    smoothReady = smooth.create(drawnWidth, drawnHeight, 4);
                    if (!smoothReady) std::cout << "No target with several samples per pixel\n";
                }
                smoothed = smoothReady;
                if (smoothed) smooth.bind();
            }
            if (!once && standardLook.keepFluent(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count()))
                std::cout << "Pictures took too long, saving level now " << standardLook.savings() << " of 3\n";
            drawn = batcher.merge(frame, shown.eye());
            const auto meshDrawCount = effectMeshes.append(runtime::isOn(graphics, "particles") ? &effects : nullptr, frame.view.items);
            drawn.before += meshDrawCount; drawn.after += meshDrawCount;
            host::sortFrontToBack(frame.view.items, shown.eye());
            renderer.render(shown, frame.view.items, drawnWidth, drawnHeight);
        }
        if (!high) effectParticles.draw(shown, float(width) / float(height), runtime::isOn(graphics, "particles") ? &effects : nullptr); // "high" has its own pass for them, before glow and smoothing
        if (smoothed) { // the mean of the samples, depth too for the test of --once
            auto& plain = once ? probe : small;
            smooth.target().blitTo(plain.target(), drawnWidth, drawnHeight, drawnWidth, drawnHeight, fuhgl::gl::GL_COLOR_BUFFER_BIT | (once ? fuhgl::gl::GL_DEPTH_BUFFER_BIT : 0));
            plain.bind();
        }
        if (aside) { // fit the picture to the window; the HUD stays sharp
            fuhgl::Framebuffer::blitToDefault(small.target(), width, height, fuhgl::gl::GL_COLOR_BUFFER_BIT, true);
            fuhgl::Framebuffer::unbind();
            fuhgl::gl::viewport(0, 0, width, height);
        }
        hud.drawRain(rain, pictureClock, width, height);
        std::vector<std::string> extra;
        for (const auto& message : zoneMessages) extra.push_back(message.text);
        if (cinematics.playing()) { // also behind a menu
            auto spoken = sceneFrame;
            for (auto* words : {&spoken.subtitle, &spoken.title}) if (*words) for (auto* one : {&(*words)->speaker, &(*words)->text}) if (!one->empty()) *one = runtime::text(*one);
            for (auto& option : spoken.options) option = runtime::text(option);
            hudRenderer.drawCinematic(spoken, cinematics.hinting() && !menu.open() ? runtime::text("engine.cinematic.skip") : std::string(), nativeModules.hud() ? nativeModules.hud()->style : hud::HudStyle{}, width, height);
        }
        if (curtain && !cinematics.playing() && curtainLeft > 0.f) {
            runtime::CinematicFrame opening;
            opening.cover = {(*curtain)[0], (*curtain)[1], (*curtain)[2], curtainLeft};
            hudRenderer.drawCinematic(opening, "", hud::HudStyle{}, width, height);
            curtainLeft -= pictureSeconds / 0.7f;
        }
        if (!cinematics.playing() && !menu.open() && !plainPicture) {
            auto content = runtime::hudContent(&logic, extra, runtime::text("engine.hint.over"));
            if (nativeModules.hud()) {
                auto drawn = *shownHud();
                hud::resolveHud(drawn, [&](const std::string& variable) { return logic.value(variable); });
                for (auto& button : drawn.actions) if (button.id == "engine.follow") button.chosen = followHero;
                if (drawn.map) {
                    auto& map = *drawn.map;
                    hud::resolveMap(map, locate);
                    if (map.routes) map.lines.insert(map.lines.end(), previewWays.begin(), previewWays.end());
                    if (const Vec3 place{map.middle.x, map.radius, map.middle.z}; !mapOf || std::abs(mapOf->x - place.x) + std::abs(mapOf->y - place.y) + std::abs(mapOf->z - place.z) > .5f) { // once per level
                        mapOf = place;
                        const auto& grid = npcs.grid();
                        hudRenderer.setMapGround(hud::mapGround(map, 256, [&](float x, float z) -> std::optional<bool> {
                            int column = 0, row = 0;
                            if (!grid.cellAt({x, 0.f, z}, column, row)) return std::nullopt;
                            return grid.walkable(column, row);
                        }));
                    }
                }
                const float sx = window.width() > 0 ? float(width) / float(window.width()) : 1.f, sy = window.height() > 0 ? float(height) / float(window.height()) : 1.f;
                std::vector<runtime::HudNumber> numbers;
                {
                    const auto toScreen = shown.projection(float(width) / float(height)) * shown.view();
                    for (const auto& n : damageNumbers.numbers()) {
                        const auto on = toScreen * fuhgl::math::Vec4{n.at.x, n.at.y, n.at.z, 1.f};
                        if (on.w <= 0.1f) continue; // behind the camera
                        runtime::HudNumber shownNumber;
                        shownNumber.x = 0.5f + 0.5f * on.x / on.w;
                        shownNumber.y = 0.5f - 0.5f * on.y / on.w;
                        shownNumber.text = runtime::DamageNumbers::text(n.amount, n.critical);
                        shownNumber.age = n.age / runtime::DamageNumbers::life;
                        shownNumber.size = (0.9f + 0.5f * std::min(1.f, n.amount / 10.f)) * (n.critical ? 1.25f : 1.f);
                        shownNumber.shift = n.shift;
                        shownNumber.own = n.own;
                        numbers.push_back(std::move(shownNumber));
                    }
                }
                // Like the inventory figure, this reuses the loaded model and
                // FigureView's existing shader/depth-scissored viewport. After
                // the world and before HUD panels; never part of world queries.
                if (drawn.viewModel && !oldGraphics && !strategic() &&
                    camera.mode() == gameplay::CameraMode::Eyes && content.banner.empty()) {
                    const auto& view = *drawn.viewModel;
                    const auto place = hud::layoutGameHud(drawn, hudRenderer.font(), width, height).viewModel;
                    if (place.w > 0.f) {
                        if (auto* model = modelNamed(view.model); model && !model->frames.empty()) {
                            const auto frame = std::min(view.frame, model->frames.size() - 1);
                            const std::vector<runtime::FigurePart> parts{{&model->frames[frame].level(0), {}, {}}};
                            stage.draw(parts, place, height, view.turn, std::clamp(view.tall, .05f, 100.f));
                        }
                    }
                }
                hudRenderer.drawNumbers(numbers, drawn.style, width, height);
                float overX = once ? -1.f : float(cursorX) * sx, overY = once ? -1.f : float(cursorY) * sy;
                if (!shownItem.empty()) hud::hudPlaceOf(drawn, hud::layoutGameHud(drawn, hudRenderer.font(), width, height), shownItem, overX, overY);
                hudRenderer.draw(drawn, content, width, height, double(ticks) / 60.0, overX, overY);
            } else {
            content.lines.insert(content.lines.end(), nativeModules.hudLines().begin(), nativeModules.hudLines().end());
            if (high && !once) content.lines.push_back("Bild: " + std::to_string(int(lastFrameMs + 0.5)) + " ms");
            content.bar = strategic();
            hud.draw(content, width, height, std::max(1.f, float(height) / 540.f));
            if (const auto talk = shownHud())
                hudRenderer.draw(*talk, {}, width, height, double(ticks) / 60.0, once ? -1.f : float(cursorX) * float(width) / float(std::max(1, window.width())),
                                 once ? -1.f : float(cursorY) * float(height) / float(std::max(1, window.height())));
            }
        }
        if (nativeModules.hud()) hudRenderer.drawMenu(menu, nativeModules.hud()->style, width, height);
        else hud.drawMenu(menu, width, height, std::max(1.f, float(height) / 540.f));
        if (padInUse && !menu.open() && nativeModules.hud() && window.width() > 0 && window.height() > 0)
            hudRenderer.drawPointer(float(cursorX) * float(width) / float(window.width()), float(cursorY) * float(height) / float(window.height()), width, height);
        if (benchmarkFrames > 0) fuhgl::gl::finish(); // count the GPU work of this frame
        const auto frameEnd = std::chrono::steady_clock::now();
        lastFrameMs = std::chrono::duration<double, std::milli>(frameEnd - frameStart).count();
        frameStart = frameEnd;
        if (benchmarkFrames > 0) {
            frameTimes.push_back(lastFrameMs);
            const std::size_t warm = run.measured ? 5 : 1; // shaders and buffers are made while the first ones are drawn
            if (frameTimes.size() < std::size_t(benchmarkFrames) + warm) return;
            const auto times = host::summarize({frameTimes.begin() + std::ptrdiff_t(warm), frameTimes.end()});
            std::cout << "Benchmark " << (run.measured ? run.measured->name : high ? "high" : "standard") << ": " << width << "x" << height << ", " << times.count
                      << " frames, median " << times.median << " ms, slowest " << times.slowest << " ms, 95 % within " << times.p95 << " ms, 99 % within " << times.p99 << " ms\n";
            if (run.measured) {
                run.measured->width = width;
                run.measured->height = height;
                run.measured->frame = times;
                run.measured->peakMegabytes = host::peakMemory();
                run.measured->simulation = host::summarize({simulationTimes.begin() + std::ptrdiff_t(warm), simulationTimes.end()});
            }
        }
        if (once) std::cout << "Draw calls per pass: " << drawn.after << " for " << drawn.before << " objects in view\n";
        if (once && living) std::cout << living->report() << '\n';
        if (once && streaming) {
            const auto count = streaming->triangles(shown.eye());
            std::cout << "Landscape LOD: terrain " << count.terrainDrawn << " of " << count.terrainFull << " triangles, all "
                      << count.drawn << " of " << count.full << '\n';
        }
        if (once) {
            // The high path copies colour only, its depth stays in the G-buffer.
            rendered = (high || probe.hasDepth(pictureWidth, pictureHeight)) && frame.view.items.size() > 2 &&
                (screenshot.empty() || probe.save(screenshot, pictureWidth, pictureHeight));
            window.setShouldClose(true);
        }
    });
    run.left = std::chrono::steady_clock::now();
    if (failed || (once && !rendered)) { std::cerr << "Player smoke test failed\n"; return 1; }
    if (once && !previews.empty())
        std::cout << "VFX: " << effectParticles.readyCount() << " particle systems, "
                  << renderer.lights().size() - sceneLights.size() << " transient lights, "
                  << effectParticles.failedCount() << " failed systems\n";
    if (once && !previews.empty())
        std::cout << "VFX decals: " << effectParticles.decalDraws(effects).size() << " bound boxes\n";
    if (once && effects.recipeCount() > 0 && nativeModules.active()) std::cout << "Impact effects: " << impactEffects << ", failed systems: " << effectParticles.failedCount() << '\n';
    if (once && modelMarks.played() > 0) std::cout << "Animation marks: " << modelMarks.played() << " effects\n";
    if (run.replayEffectPreview)
        std::cout << "VFX pool: " << effectParticles.allocatedCount() << " allocated, "
                  << effectParticles.createdCount() << " created, " << effectParticles.reusedCount()
                  << " reused, " << effectParticles.idleCount() << " idle\n";
    if (once && nativeModules.active())
        std::cout << "Spawned " << spawned << ", removed " << despawned << ", NPCs present " << npcs.present() << '\n'
                      << "NPC steps into water or walls: " << npcs.trespasses() << '\n';
        if (const auto* hero = heroOf())
            std::cout << "Hero at " << hero->feet.x << ' ' << hero->feet.z << " height " << hero->feet.y << ", health " << hero->health << ", walked " << hero->walked
                      << (hero->failed ? ", found no way" : "") << '\n';
    if (once)
        if (const auto lives = logic.value("game.lives")) std::cout << "Variable game.lives = " << *lives << '\n';
    if (once) for (const auto& line : nativeModules.hudLines()) std::cout << "Native HUD: " << line << '\n';
    if (once && run.quests.enabled())
        std::cout << "Quest tick " << run.quests.runtime().tick() << ", instances " << run.quests.runtime().instances().size() << '\n';
    if (once) std::cout << "Rules: " << logic.document().rules.size() << ", outcome " << runtime::gameOutcomeName(logic.outcome()) << '\n';
    if (once) std::cout << "Project level world" << (isDungeon ? " (dungeon)" : "")
                        << ": load, collision, movement and depth readback passed\n";
    return 0;
}
} // namespace

int fuhgame::host::runPlayer(int argc, char** argv, project::NativeModuleCatalog modules) {
#ifdef __GLIBC__
    mallopt(M_ARENA_MAX, 2); // one heap per thread kept hundreds of megabytes of finished levels
#endif
    std::filesystem::path root;
    bool once = false, skipScenes = false;
    std::string audioFile;
    std::string screenshot, menuShot, loadingShot, pickTest, firstLevel, wantedMode;
    std::string wantedQuest; ///< explicit diagnostic start, no implicit quest activation
    int onceTicks = 60; // firstLevel: --level ID (test another level of the game)
    bool badArguments = false;
    bool highQuality = false;
    float comic = 0.f;
    int savings = 0; // start level of HighQuality::setSavings
    double megapixels = 2.3; // HighQuality::setPixelLimit, a little more than Full HD
    int benchmarkFrames = 0, objectLods = 0; // 0 = chosen for the graphics card below
    std::vector<fuhgame::host::BenchmarkStage> stages; ///< --benchmark-stages
    std::string reportFile;
    std::string graphicsText, comfortText, languageText; ///< --language ID: for this start
    bool useImportedEffectCache = false, replayEffectPreview = false, effectAssets = true;
    std::vector<EffectPreview> previews;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "--once") once = true;
        else if (argument == "--skip-scenes") skipScenes = true;
        else if (argument == "--quest" && index + 1 < argc) wantedQuest = argv[++index];
        else if (argument == "--quality" && index + 1 < argc && (std::string_view(argv[index + 1]) == "high" ||
                 std::string_view(argv[index + 1]) == "standard")) highQuality = std::string_view(argv[++index]) == "high";
        else if (argument == "--style" && index + 1 < argc && (std::string_view(argv[index + 1]) == "comic" ||
                 std::string_view(argv[index + 1]) == "plain")) comic = std::string_view(argv[++index]) == "comic" ? 1.f : 0.f;
        else if (argument == "--comic" && index + 1 < argc) comic = std::clamp(float(std::atof(argv[++index])) / 100.f, 0.f, 1.f);
        else if (argument == "--benchmark" && index + 1 < argc) {
            benchmarkFrames = std::clamp(std::atoi(argv[++index]), 1, 10000);
            once = true;
        }
        else if (argument == "--benchmark-stages" && index + 1 < argc) {
            std::string problem;
            if (!host::parseBenchmarkStages(argv[++index], stages, problem)) { std::cerr << problem << '\n'; return 2; }
            once = true;
        }
        else if (argument == "--report" && index + 1 < argc) reportFile = argv[++index];
        else if (argument == "--object-lod" && index + 1 < argc) {
            const std::string_view value = argv[++index]; // detail levels of buildings and plants, 1 = off
            if (value != "1" && value != "2" && value != "3") { badArguments = true; break; }
            objectLods = value[0] - '0';
        }
        else if (argument == "--audio" && index + 1 < argc) { once = true; audioFile = argv[++index]; }
        else if (argument == "--no-hud") plainPicture = true;
        else if (argument == "--graphics" && index + 1 < argc) graphicsText = argv[++index];
        else if (argument == "--comfort" && index + 1 < argc) comfortText = argv[++index];
        else if (argument == "--megapixels" && index + 1 < argc) megapixels = std::max(0.0, std::atof(argv[++index]));
        else if (argument == "--savings" && index + 1 < argc) savings = std::clamp(std::atoi(argv[++index]), 0, fuhgame::host::HighQuality::mostSavings);
        else if (argument == "--size" && index + 1 < argc) {
            if (std::sscanf(argv[++index], "%dx%d", &pictureWidth, &pictureHeight) != 2 || pictureWidth < 320 || pictureHeight < 180 || pictureWidth > 7680 || pictureHeight > 4320) {
                std::cerr << "--size needs WIDTHxHEIGHT, e.g. 1600x900\n";
                return 1;
            }
        }
        else if (argument == "--effect-cache") useImportedEffectCache = true;
        else if (argument == "--no-effect-assets") effectAssets = false;
        else if (argument == "--effect-replay") replayEffectPreview = true;
        else if (argument == "--mode" && index + 1 < argc) wantedMode = argv[++index];
        else if (argument == "--language" && index + 1 < argc) languageText = argv[++index];
        else if (argument == "--loading-shot" && index + 1 < argc) { once = true; loadingShot = argv[++index]; }
        else if (argument == "--screenshot" && index + 1 < argc) { once = true; screenshot = argv[++index]; }
        else if (argument == "--menu" && index + 1 < argc && (std::string_view(argv[index + 1]) == "title" ||
                 std::string_view(argv[index + 1]) == "pause" || std::string_view(argv[index + 1]) == "graphics" || std::string_view(argv[index + 1]) == "controls" || std::string_view(argv[index + 1]) == "settings" || std::string_view(argv[index + 1]) == "comfort" || std::string_view(argv[index + 1]) == "mode")) menuShot = argv[++index];
        else if (argument == "--level" && index + 1 < argc) firstLevel = argv[++index];
        else if (argument == "--ticks" && index + 1 < argc) { once = true; onceTicks = std::clamp(std::atoi(argv[++index]), 1, 100000); }
        else if (argument == "--pick" && index + 1 < argc) { once = true; pickTest = argv[++index]; }
        else if (argument == "--effect" && index + 4 < argc && previews.size() < runtime::EffectPool::maxInstances) {
            EffectPreview preview;
            preview.asset = argv[++index];
            const auto coordinate = [&](float& output) {
                char* end = nullptr;
                const char* text = argv[++index];
                output = std::strtof(text, &end);
                return end != text && *end == '\0' && std::isfinite(output) && std::abs(output) <= 1000000.f;
            };
            if (!coordinate(preview.position.x) || !coordinate(preview.position.y) || !coordinate(preview.position.z)) {
                badArguments = true; break;
            }
            previews.push_back(std::move(preview));
        }
        else if (root.empty() && !argument.empty() && argument.front() != '-') root = argv[index];
        else { root.clear(); badArguments = true; break; }
    }
    if (root.empty() && !badArguments) {
        // An exported game: the game folder lies next to the player program.
        std::error_code ignored;
        const auto game = project::executablePath(argv[0]).parent_path() / "game";
        if (std::filesystem::is_regular_file(game / "project.json", ignored)) root = game;
    }
    if (badArguments || (!menuShot.empty() && !once) || (replayEffectPreview && (!once || previews.empty())))
        badArguments = true, root.clear();
    if (root.empty()) { std::cerr << "Usage: fuhgame_player [PROJECT_DIR] [--quality standard|high] [--style plain|comic] [--comic PERCENT] [--object-lod 1|2|3] [--savings 0|1|2|3|4] [--megapixels LIMIT] [--benchmark FRAMES] [--benchmark-stages all|NAME[,NAME]] [--report FILE.json] [--effect-cache] [--no-effect-assets] [--once] [--skip-scenes] [--screenshot FILE.ppm] [--loading-shot FILE.ppm] [--no-hud] [--size 1600x900] [--menu title|pause|graphics|mode] [--comfort textsize=115,clearcolours=on,flashes=off,camerareactions=off] [--graphics NAME=on|off[,NAME=...]] [--level ID] [--language ID] [--mode ID] [--quest ID] [--pick ID] [--ticks N] [--audio FILE.wav] [--effect ASSET X Y Z] [--effect-replay]\n"
                                     "Without PROJECT_DIR the folder game/ next to the player is used.\n"; return 2; }

    // The same validated documents and world builder as the editor.
    std::string error;
    project::Manifest manifest;
    if (!project::loadManifest(root, manifest, error)) { std::cerr << "Cannot load project: " << error << '\n'; return 1; }
    if (!runtime::loadTexts(root, error)) { std::cerr << "Texts: " << error << '\n'; return 1; }
    if (!languageText.empty() && !runtime::setLanguage(languageText)) { std::cerr << "Unknown language " << languageText << '\n'; return 1; }
    if (languageText.empty() && !once) runtime::setLanguage(runtime::wantedLanguage(runtime::saveGameDirectory(manifest.projectId)));
    if (project::hasNativeModules(manifest)) {
        // Fail before allocating a window or generating a world when the
        // linked host lacks a requested module or collides with engine schemas.
        project::ComponentSchemas schemas;
        project::SceneComponentFactories factories;
        project::NativeModuleRun validation;
        if (!project::registerSceneTransform(schemas, factories, error) ||
            !project::registerPeriodProp(schemas, error) || !project::registerGameComponents(schemas, error) ||
            !modules.activate(manifest, schemas, validation, error)) {
            std::cerr << "Cannot activate native modules: " << error << '\n';
            return 1;
        }
    }
    // A game of several levels (manifest "levels", game.json): every level is
    // checked up front, so a level switch can never hit a broken document.
    project::QuestNodeRegistry questNodes;
    if (!modules.questNodes(manifest, questNodes, error)) {
        std::cerr << "Cannot activate quest descriptors: " << error << '\n'; return 1;
    }
    project::GameProject gameProject;
    const bool hasGame = !manifest.game.empty() || !manifest.levels.empty();
    if (hasGame && !project::loadGameProject(root, manifest, gameProject, error, questNodes)) {
        std::cerr << "Cannot load the game: " << error << '\n'; return 1;
    }
    if (!hasGame && std::any_of(manifest.assets.begin(), manifest.assets.end(), [](const auto& asset) {
            return project::isQuestPath(asset.path);
        })) { std::cerr << "Quest assets require a game document\n"; return 1; }
    if (hasGame) std::cout << "Game: " << gameProject.levelPaths.size() << " levels, " << gameProject.game.items.size()
                           << " items, " << gameProject.game.logic.rules.size() << " game rules\n";
    project::AudioDefinition audioDefinition;
    if (!project::loadAudioDefinition(root, manifest, audioDefinition, error)) { std::cerr << "Cannot load the sounds: " << error << '\n'; return 1; }
    project::MeshLibrary meshLibrary(modules);
    runtime::GameState gameState;
    GameRun run;
    run.skipScenes = skipScenes;
    run.simplifier.open(runtime::cacheDirectory(manifest.projectId) / "simpler.bin", project::fileStamp(project::executablePath(argv[0])));
    for (const auto& entry : gameProject.levelPaths) run.queryLevels.insert(entry.first);
    runtime::ConditionRegistry predicates;
    std::vector<project::FactAddress> nativeDependencies;
    std::vector<project::NarrativeFactDefinition> narrativeDefinitions;
    std::map<std::string, project::NativeQuestStrategy> questStrategies;
    if (!modules.worldFactDependencies(manifest, nativeDependencies, error) ||
        !modules.narrativeFacts(manifest, narrativeDefinitions, error) ||
        !runtime::buildConditionRegistry(modules, manifest, predicates, error) ||
        !modules.questStrategies(manifest, questStrategies, error)) {
        std::cerr << "Cannot configure quests: " << error << '\n'; return 1;
    }
    if (runtime::questCatalogActs(gameProject.quests)) run.questActions.setProject(gameProject);
    if (!run.quests.configure(gameProject.quests, manifest, error, questNodes, narrativeDefinitions, predicates,
                              run.questActions.binder(modules, manifest), runtime::questStrategies(questStrategies)) ||
        !run.quests.setFactDependencies("native-modules", nativeDependencies, error)) {
        std::cerr << "Cannot configure quests: " << error << '\n'; return 1;
    }
    const auto startQuest = [&] {
        // Another game rolls other dice; a test run always the same ones.
        if (!once) run.quests.seed(std::uint64_t(std::chrono::system_clock::now().time_since_epoch().count()));
        if (wantedQuest.empty()) return true;
        std::uint64_t id = 0;
        if (run.quests.start(wantedQuest, {}, id, error)) return true;
        std::cerr << "Cannot start quest: " << error << '\n';
        return false;
    };
    if (!startQuest()) return 1;
    run.audio = &audioDefinition;
    run.audioFile = audioFile;
    run.useImportedEffectCache = useImportedEffectCache;
    run.effectAssets = effectAssets;
    run.replayEffectPreview = replayEffectPreview;
    if (hasGame) { run.game = &gameProject.game; run.state = &gameState; gameState.reset(gameProject.game); }

    if (!wantedMode.empty()) { // begins where --level says, else at its first start
        const auto mode = std::find_if(gameProject.game.modes.begin(), gameProject.game.modes.end(), [&](const auto& one) { return one.id == wantedMode; });
        if (mode == gameProject.game.modes.end()) { std::cerr << "Unknown mode: " << wantedMode << '\n'; return 1; }
        if (firstLevel.empty()) firstLevel = mode->starts.front().level;
        run.mode = wantedMode;
        run.modeLevel = firstLevel;
    }

    // One prepared level: its document, geo world (or flat ground) and dungeon.
    struct Prepared {
        project::LevelDocument level;
        fuhglgraphics::procedural::GeneratedWorld world;
        project::LevelDungeonContent dungeon;
        bool isDungeon = false;
        int plants = 0; ///< triangles of a plant after thinning, 0 = as generated; negative: with leaf cards for "high"
    };
    // Also called on the thread that builds the next level: touches nothing but `out` and `error`.
    const auto prepareWith = [&](const std::string& levelId, Prepared& out, std::string& error) {
        out = Prepared{};
        if (levelId.empty()) {
            if (!project::loadStartLevel(root, manifest, out.level, error)) { std::cerr << "Cannot load project: " << error << '\n'; return false; }
        } else {
            const auto found = gameProject.levelPaths.find(levelId);
            if (found == gameProject.levelPaths.end()) { std::cerr << "Unknown level: " << levelId << '\n'; return false; }
            if (!project::loadLevel(root, found->second, manifest, out.level, error)) {
                std::cerr << "Cannot load level " << levelId << ": " << error << '\n'; return false;
            }
        }
        // Geo world, or flat ground for a level without one.
        std::vector<project::LevelPlacement> resolved;
        if (!project::resolveLevel(out.level, manifest, {}, resolved, error)) { std::cerr << "Cannot resolve the level: " << error << '\n'; return false; }
        const auto started = std::chrono::steady_clock::now();
        if (!runtime::buildPlayWorld(root, manifest, out.level, resolved, out.world, error)) {
            std::cerr << "Cannot build the level world: " << error << '\n'; return false;
        }
        project::settlePlacements(out.level, out.world);
        out.isDungeon = out.level.world && out.level.world->kind == project::LevelWorldKind::Dungeon;
        if (out.isDungeon && !project::generateLevelDungeon(*out.level.world, out.dungeon, error)) {
            std::cerr << "Cannot build the dungeon: " << error << '\n'; return false;
        }
        if (out.isDungeon && !project::appendDungeonSpawns(out.level, out.dungeon, error)) {
            std::cerr << "Cannot place the dungeon spawns: " << error << '\n'; return false;
        }
        if (out.isDungeon)
            std::cout << "Dungeon: " << out.dungeon.level.rooms.size() << " rooms, " << out.dungeon.level.portals.size() << " portals, "
                      << out.dungeon.props.size() << " props, " << out.dungeon.spawns.size() << " spawns\n";
        std::cout << "Level " << out.level.id << ": world " << out.world.sizeX << " x " << out.world.sizeZ << " units built in "
                  << std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() << " s\n";
        return true;
    };
    const auto prepare = [&](const std::string& levelId, Prepared& out) { return prepareWith(levelId, out, error); };
    const auto thinPlants = [](Prepared& level, int triangles, bool fine) { // thousands of plants: far fewer triangles on old hardware
        const int wanted = fine ? -triangles : triangles;
        if (!level.level.world || !level.level.world->landscape || level.plants == wanted) return;
        project::simplifyPlants(level.world, std::size_t(triangles), fine);
        if (!fine) host::markSwayingPlants(level.world);
        level.plants = wanted;
    };
    auto current = std::make_unique<Prepared>();
    std::unique_ptr<Prepared> before; // the level just left: the way back needs no building
    // The window comes first: building a level takes seconds, and somebody is waiting.
    fuhgame::Application application;
    if (!application.open(manifest.name, pictureWidth, pictureHeight, error)) { std::cerr << error << '\n'; return 1; }
    KeptBetweenLevels kept;
    run.kept = &kept;
    // The level the module expects next, built while the player still walks through this one. After the window:
    // part of it is on the graphics card.
    struct Ahead {
        std::string level;
        std::optional<Vec3> arrival;                ///< precomputed chunk centre, may change with the hero's route
        std::unique_ptr<Prepared> made;            ///< null: the level just left, only its groundwork is new
        std::unique_ptr<fuhgame::host::Groundwork> ground;
        std::string error;
        bool good = false;
        int steps = 0;                             ///< uploads so far, and how long the longest took
        double longest = 0.0;
        std::atomic<bool> done{true};
        std::thread work;
        void drop() { if (work.joinable()) work.join(); ground.reset(); made.reset(); level.clear(); arrival.reset(); good = false; steps = 0; longest = 0.0; }
        ~Ahead() { drop(); }
    } ahead;
    if (!once && runtime::wantsFullscreen(runtime::saveGameDirectory(manifest.projectId))) application.window().setFullscreen(true);
    host::LoadingScreen loading(application.window(), once, loadingShot, pictureWidth, pictureHeight);
    const auto announce = [&](const std::string& levelId, bool built, bool restored = false) {
        const auto view = modules.loading(manifest, {levelId.empty() ? gameProject.startLevelId : levelId, restored});
        loading.begin(view.first, view.second, built, run.curtain);
    };
    announce(firstLevel, false);
    run.loading = &loading;
    if (!prepare(firstLevel, *current)) return 1;
    // R restarts the game: everything but the window is built again, from the start level.
    // F9 loads the quick save (F5) the same way: a fresh run of its level, then the saved state.
    // A rule's level_load builds the target level and keeps the game state.
    std::unique_ptr<HighQuality> high;
    if (highQuality) {
        high = std::make_unique<HighQuality>();
        if (!high->create(pictureWidth, pictureHeight, comic, error)) {
            std::cout << "High quality not available (" << error << "), using standard\n";
            high.reset();
        }
        if (high) high->setPixelLimit(megapixels * 1e6);
        if (high && savings > 0) high->setSavings(savings);
    }
    run.offersSimple = high != nullptr;
    run.megapixels = megapixels;
    const bool chosenLods = objectLods != 0;
    const std::size_t plainPlants = fuhgl::gl::version().atLeast(3, 3) ? 900 : 600; // triangles; less on old hardware
    std::optional<runtime::SaveGame> pending;
    bool showTitle = true; // the start screen comes once, not after R, loading or a level switch
    const auto newGame = [&] {
        if (hasGame) gameState.reset(gameProject.game);
        run.quests.resetRun();
        if (!startQuest()) return false;
        run.startAt.clear();
        if (!run.mode.empty()) return current->level.id == run.modeLevel || prepare(run.modeLevel, *current);
        if (hasGame && current->level.id != gameProject.startLevelId) return prepare("", *current);
        return true;
    };
    run.picks = pickTest;
    run.graphics = graphicsText;
    run.comfort = comfortText;
    if (!stages.empty()) {
        std::chrono::steady_clock::time_point stageStart;
        run.stageStart = &stageStart;
        run.loading = nullptr;
        // The same scene in every stage, each from the start of the game.
        const int frames = benchmarkFrames > 0 ? benchmarkFrames : 120, fullWidth = pictureWidth, fullHeight = pictureHeight;
        for (auto& stage : stages) {
            run.graphics = stage.graphics.empty() ? graphicsText : stage.graphics;
            pictureWidth = int(float(fullWidth) * stage.scale);
            pictureHeight = int(float(fullHeight) * stage.scale);
            high.reset();
            if (stage.high) {
                high = std::make_unique<HighQuality>();
                if (!high->create(pictureWidth, pictureHeight, comic, error)) {
                    std::cout << "Benchmark " << stage.name << ": not available (" << error << ")\n";
                    stage.problem = error;
                    high.reset();
                    continue;
                }
                high->setPixelLimit(megapixels * 1e6);
                high->setSavings(stage.savings);
            }
            if (!newGame() || (!firstLevel.empty() && current->level.id != firstLevel && !prepare(firstLevel, *current))) return 1; // --level counts here as well
            application.window().setShouldClose(false);
            auto world = current->world; // plants are simplified in place
            if (current->level.world && current->level.world->landscape) {
                project::simplifyPlants(world, high ? 2300 : plainPlants, high != nullptr);
                if (!high) host::markSwayingPlants(world);
            }
            if (stage.objectLods == 0) stage.objectLods = host::standardObjectLods(!fuhgl::gl::version().atLeast(3, 3)); // as in the game
            run.measured = &stage;
            run.picks = pickTest;
            run.next.reset();
            bool ignored = false, load = false;
            stageStart = std::chrono::steady_clock::now();
            if (runLevel(application, root, manifest, current->level, world, current->dungeon, current->isDungeon, true, "", ignored, nullptr, load,
                         false, "", run, {}, modules, meshLibrary, high.get(), frames, pickTest, 0, stage.objectLods) != 0) return 1;
        }
        std::cout << host::benchmarkTable(stages);
        if (!reportFile.empty() && !host::writeBenchmarkReport(reportFile, manifest.name, current->level.id, stages, error)) { std::cerr << error << '\n'; return 1; }
        return 0;
    }
    for (bool restart = true; restart;) {
        application.window().setShouldClose(false);
        // The choice of the menu, read again for every level: both renderers stay ready.
        auto* const fine = high && (once || !runtime::wantsSimpleGraphics(runtime::saveGameDirectory(manifest.projectId))) ? high.get() : nullptr;
        if (!chosenLods) objectLods = fine ? 1 : host::standardObjectLods(!fuhgl::gl::version().atLeast(3, 3));
        const int plantTriangles = fine ? 2300 : int(plainPlants);
        thinPlants(*current, plantTriangles, fine != nullptr);
        run.prepare = [&, plantTriangles, fine](const runtime::PrepareLevel& wish) {
            if (!ahead.done || wish.level == current->level.id || !gameProject.levelPaths.count(wish.level)) return;
            const bool sameLevel = wish.level == ahead.level;
            // A long diagonal walk or a changed order may move the arrival out
            // of the prepared chunk neighbourhood. Reuse its CPU world, but
            // prepare chunks for the new arrival before the actual switch.
            if (sameLevel && (!ahead.good || !wish.near || !ahead.arrival ||
                std::hypot(wish.near->x - ahead.arrival->x, wish.near->z - ahead.arrival->z) < 64.f)) return;
            const bool back = before && before->level.id == wish.level;
            auto reuse = sameLevel && ahead.good ? std::move(ahead.made) : nullptr;
            ahead.drop();
            ahead.level = wish.level;
            ahead.arrival = wish.near;
            ahead.error.clear();
            const bool worldReady = back || bool(reuse);
            if (!back) ahead.made = reuse ? std::move(reuse) : std::make_unique<Prepared>();
            auto* const target = back ? before.get() : ahead.made.get();
            ahead.done = false;
            ahead.work = std::thread([&, target, worldReady, plantTriangles, wish, leaves = fine != nullptr, lods = objectLods] {
                ahead.good = worldReady || prepareWith(wish.level, *target, ahead.error);
                if (ahead.good) {
                    thinPlants(*target, plantTriangles, leaves);
                    if (wish.near && fuhgame::host::Groundwork::useful(target->level))
                        ahead.ground = std::make_unique<fuhgame::host::Groundwork>(
                            fuhgame::host::Groundwork::Setup{root, &manifest, &target->level, &target->world, &meshLibrary, leaves, lods}, wish.near);
                }
                ahead.done = true;
            });
        };
        run.between = [&] { // at most 3 ms, but always one step
            if (!ahead.done || !ahead.ground) return;
            const auto started = std::chrono::steady_clock::now();
            for (auto last = started; last - started < std::chrono::milliseconds(3);) {
                if (!ahead.ground->upload()) break;
                const auto now = std::chrono::steady_clock::now();
                ahead.longest = std::max(ahead.longest, std::chrono::duration<double, std::milli>(now - last).count());
                ++ahead.steps;
                last = now;
            }
        };
        bool load = false;
        const int result = runLevel(application, root, manifest, current->level, current->world, current->dungeon,
                                    current->isDungeon, once, screenshot, restart, pending ? &*pending : nullptr, load,
                                    showTitle, menuShot, run, showTitle ? previews : std::vector<EffectPreview>{}, modules, meshLibrary,
                                    fine, benchmarkFrames, run.picks, onceTicks, objectLods);
        showTitle = run.toTitle;
        run.switched = false;
        if (run.toTitle) run.mode.clear(), run.modeLevel.clear();
        run.toTitle = false;
        if (result != 0) return result;
        pending.reset();
        run.startAt.clear();
        run.startNear.reset();
        if (run.next && restart) { // a rule switched levels: same game, next level
            const auto next = *run.next;
            if (next.level != current->level.id) {
                std::swap(before, current);
                if (!current) current = std::make_unique<Prepared>();
                announce(next.level, current->level.id == next.level || ahead.level == next.level);
                if (ahead.level == next.level) {
                    if (ahead.work.joinable()) ahead.work.join(); // at most what is left of it
                    if (ahead.good) {
                        if (ahead.made) {
                            current = std::move(ahead.made);
                            std::cout << "Level " << next.level << " was built ahead\n";
                        }
                        if (ahead.ground) std::cout << "Groundwork: " << ahead.steps << " uploads before, the longest " << ahead.longest << " ms\n";
                        run.ground = std::move(ahead.ground);
                    }
                }
                ahead.drop();
                if (current->level.id != next.level && !prepare(next.level, *current)) return 1;
            } else announce(next.level, true);
            run.startAt = next.at;
            run.startNear = next.near;
            run.switched = true;
            std::cout << "Level " << current->level.id << '\n';
            continue;
        }
        if (load) {
            runtime::SaveGame save;
            Prepared target;
            const bool readable = runtime::readSaveGame(runtime::saveGameDirectory(manifest.projectId), run.slot(), save, error);
            if (readable) announce(save.levelId, save.levelId == current->level.id, true);
            if (!readable)
                std::cout << "No quick save: " << error << '\n';
            else if (save.levelId != current->level.id &&
                     (!gameProject.levelPaths.count(save.levelId) || !prepare(save.levelId, target)))
                std::cout << "The quick save belongs to an unknown level: " << save.levelId << '\n';
            else {
                if (save.levelId != current->level.id) *current = std::move(target);
                if (hasGame && !save.game.isObject())
                    std::cout << "The quick save has no game state (items, game variables)\n";
                else pending = std::move(save);
            }
        }
        if (restart && !pending) {
            const std::string first = !run.mode.empty() ? run.modeLevel : hasGame ? gameProject.startLevelId : current->level.id;
            announce(first, current->level.id == first);
        }
        if (restart && !pending && !newGame()) return 1;
        if (restart) std::cout << (pending ? "Load\n" : "Restart\n");
    }
    if (!run.audioFile.empty()) {
        if (!writeWav(run.audioFile, run.recorded)) { std::cerr << "Cannot write " << run.audioFile << '\n'; return 1; }
        std::cout << "Audio: " << double(run.recorded.size() / 2) / 44100.0 << " s in " << run.audioFile << '\n';
    }
    return 0;
}
