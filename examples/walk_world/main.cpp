#include "../hello_world/terrain_probe.hpp"
#include <fuhgame/entity/scene_binding.hpp>
#include <fuhgame/entity/system_schedule.hpp>
#include <fuhgame/gameplay/third_person_camera.hpp>
#include <fuhgame/gameplay/procedural_avatar.hpp>
#include <fuhgame/physics/character_controller.hpp>
#include <fuhgame/physics/streamed_scene.hpp>
#include <fuhgame/platform/application.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhglgraphics/scene/scene.hpp>
#include <fuhglgraphics/world/streaming.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iostream>

namespace {
using namespace fuhgl::math;
using namespace fuhgame;
namespace scene = fuhglgraphics::scene;

// Only motion state is a gameplay component. The bound scene node remains
// the sole authoritative local transform; each fixed tick reads/writes it.
struct Motion { float verticalVelocity = 0.f; bool grounded = true; gameplay::LocomotionPose locomotion{}; };

bool spawnNearCenter(const physics::CollisionWorld& world, const physics::CharacterController& controller,
                     physics::CharacterState& character) {
    // Prefer a walkable spot near the origin with several metres of runway.
    for (int ring = 0; ring <= 20; ++ring) {
        for (int x = -ring; x <= ring; ++x) for (int z = -ring; z <= ring; ++z) {
            if (std::max(std::abs(x), std::abs(z)) != ring) continue;
            bool walkable = true;
            for (int distance = 0; distance <= 5; ++distance) {
                physics::TerrainSample sample;
                if (!world.sampleTerrain(static_cast<float>(x), static_cast<float>(z - distance), sample) ||
                    sample.normal.y < 0.85f) { walkable = false; break; }
            }
            if (walkable && controller.spawn(world, static_cast<float>(x), static_cast<float>(z), character)) return true;
        }
    }
    return false;
}
}

int main(int argc, char** argv) {
    unsigned seed = 42;
    bool once = false, streamed = false, human = false;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "--once") once = true;
        else if (argument == "--streamed") streamed = true;
        else if (argument == "--human") human = true;
        else if (argument == "--seed" && index + 1 < argc) {
            const std::string_view value = argv[++index];
            const auto result = std::from_chars(value.data(), value.data() + value.size(), seed);
            if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) return 2;
        } else { std::cerr << "Usage: fuhgame_walk_world [--seed N] [--once] [--streamed] [--human]\n"; return 2; }
    }
    fuhgame::Application application;
    std::string error;
    if (!application.open("FuhGameEngine - Walk World", 960, 540, error)) {
        std::cerr << error << '\n'; return 1;
    }
    namespace procedural = fuhglgraphics::procedural;
    auto world = procedural::generateWorld(procedural::worldPresetParams(seed));
    physics::CollisionWorld collision(world);
    physics::CharacterController controller;
    scene::Scene graph;
    std::unique_ptr<physics::StreamedScene> streaming;
    if (streamed) {
        streaming = std::make_unique<physics::StreamedScene>(world, graph.root(), collision);
        if (!streaming->preload({0, 0, 0})) { std::cerr << "Chunk preload failed\n"; return 1; }
        std::cout << "Resident collision chunks: " << collision.activeChunkCount() << '\n';
    }
    physics::CharacterState spawn;
    if (!spawnNearCenter(collision, controller, spawn)) { std::cerr << "No walkable spawn\n"; return 1; }
    fuhgl::render::Mesh terrain, playerMesh, stepMesh, wallMesh;
    const auto& settings = controller.settings();
    gameplay::ProceduralAvatar avatar;
    fuhgl::render::MeshData skinned;
    if (human) {
        if (!avatar.generate(seed) || !avatar.pose({}, skinned)) {
            std::cerr << "Procedural avatar generation failed\n"; return 1;
        }
        playerMesh.setMeshData(skinned, fuhgl::Buffer::Usage::DynamicDraw);
    } else {
        fuhgl::render::shapes::box(playerMesh, {settings.radius, settings.height * 0.5f, settings.radius}, {0.9f, 0.2f, 0.1f});
    }
    if (!streamed) {
        terrain.setMeshData(fuhglgraphics::world::chunkTerrainData(world, 1, {0, 0}, 1, 0.f));
        graph.root().createChild("terrain").attach<scene::MeshComponent>().addMesh(&terrain);
    }
    auto& playerNode = graph.root().createChild("player");
    playerNode.translation = spawn.feet;
    playerNode.attach<scene::MeshComponent>().addMesh(&playerMesh).localOffset =
        human ? scale(Vec3{1.f, 1.f, 1.f} * (settings.height / avatar.stature())) :
                translate({0.f, settings.height * 0.5f, 0.f});

    // Two matching visible static colliders: a low step and a blocking wall.
    // Place them beside (not in) the initial smoke-test walking route.
    auto obstacle = [&](const char* name, Vec3 offset, Vec3 half, fuhgl::render::Mesh& mesh) {
        Vec3 center = spawn.feet + offset;
        center.y = world.heightAt(center.x, center.z) + half.y - 0.05f;
        if (!collision.addBox({{center - half, center + half}})) return false;
        fuhgl::render::shapes::box(mesh, half, {0.45f, 0.48f, 0.5f});
        auto& node = graph.root().createChild(name);
        node.translation = center;
        node.attach<scene::MeshComponent>().addMesh(&mesh);
        return true;
    };
    if (!streamed && (!obstacle("step", {3, 0, 0}, {0.7f, 0.12f, 1.0f}, stepMesh) ||
        !obstacle("wall", {-3, 0, 0}, {0.4f, 1.4f, 1.5f}, wallMesh))) return 1;

    entity::Registry registry;
    entity::SceneBindings bindings(registry);
    entity::SystemSchedule systems;
    const auto player = registry.create();
    if (!bindings.bind(player, playerNode) || !registry.emplace<Motion>(player, Motion{})) return 1;
    gameplay::ThirdPersonCamera camera;
    auto& window = application.window();
    camera.attach(window);
    bool jumpPressed = false, failed = false;
    window.setKeyCallback([&](fuhgl::Key key, fuhgl::Action action) {
        camera.onKey(key, action);
        if (action == fuhgl::Action::Press && key == fuhgl::Key::Escape) window.setShouldClose(true);
        if (action == fuhgl::Action::Press && key == fuhgl::Key::Space) jumpPressed = true;
    });
    systems.add({"character", entity::Phase::Fixed, 0, {entity::ComponentAccess::write<Motion>(), entity::ComponentAccess::read<entity::SceneBinding>()}},
        [&](entity::Registry& state, const entity::SystemStep& step) {
            const Vec3 direction = once ? Vec3{0, 0, -1} :
                camera.groundForward() * float(camera.isDown(fuhgl::Key::W) - camera.isDown(fuhgl::Key::S)) +
                camera.groundRight() * float(camera.isDown(fuhgl::Key::D) - camera.isDown(fuhgl::Key::A));
            auto* motion = state.get<Motion>(player);
            const auto* binding = state.get<entity::SceneBinding>(player);
            auto* node = binding ? binding->node() : nullptr;
            if (!motion || !node) { failed = true; return; }
            physics::CharacterState character{node->translation, motion->verticalVelocity, motion->grounded};
            if (!controller.step(collision, character, {direction.x, direction.z}, jumpPressed, static_cast<float>(step.seconds))) {
                failed = true; return;
            }
            motion->verticalVelocity = character.verticalVelocity;
            motion->grounded = character.grounded;
            if (!motion->locomotion.advance(character.feet - node->translation, character.grounded, static_cast<float>(step.seconds))) {
                failed = true; return;
            }
            const auto rotation = human ? fromAxisAngle(motion->locomotion.yaw, {0, 1, 0}) : node->rotation;
            const entity::LocalPose pose{character.feet, rotation, node->scale};
            if (!bindings.applyPose(player, pose, pose, 1.f)) failed = true;
            jumpPressed = false;
        });
    auto update = [&](double seconds) {
        if (!bindings.synchronize() || systems.run(entity::Phase::Fixed, registry, {seconds, 0.0}) != 1) failed = true;
        if (failed) window.setShouldClose(true);
    };
    // Headless acceptance exercises real fixed gameplay before the GL readback.
    if (once) {
        using namespace std::chrono_literals;
        for (int tick = 0; tick < 60 && !failed; ++tick) application.advanceGameplay(16'666'667ns, update);
        if (failed || length(playerNode.translation - spawn.feet) < 0.1f) { std::cerr << "Player did not move\n"; return 1; }
    }
    auto& renderer = application.renderer();
    renderer.setClearColor({0.36f, 0.55f, 0.75f});
    renderer.setAmbient({0.3f, 0.3f, 0.3f});
    renderer.addLight(fuhgl::render::Light::directional({0.4f, -1.f, -0.3f}, {1.f, 0.95f, 0.85f}, 1.4f));
    hello_world::TerrainProbe probe;
    if (once && !probe.create(960, 540)) return 1;
    scene::FrameData frame;
    bool rendered = false;
    application.run(update, [&](int width, int height, double) {
        if (streaming && !streaming->update(playerNode.translation)) { failed = true; window.setShouldClose(true); return; }
        if (human) {
            const auto* motion = registry.get<Motion>(player);
            if (!motion || !avatar.pose(motion->locomotion, skinned)) { failed = true; window.setShouldClose(true); return; }
            playerMesh.setMeshData(skinned, fuhgl::Buffer::Usage::DynamicDraw);
        }
        camera.follow(collision, playerNode.translation + Vec3{0, 1.2f, 0});
        graph.fillFrame(frame, &camera, width, height);
        if (once) probe.bind();
        renderer.render(camera, frame.view.items, width, height);
        if (once) {
            const bool sceneDepth = probe.hasVisibleTerrain(960, 540);
            // Prove the bound player itself reached the GPU, not just terrain.
            std::vector<fuhgl::render::DrawItem> playerDraws;
            for (const auto& item : frame.view.items) if (item.mesh == &playerMesh) playerDraws.push_back(item);
            probe.bind();
            renderer.render(camera, playerDraws, width, height);
            rendered = sceneDepth && !playerDraws.empty() && probe.hasVisibleTerrain(960, 540);
            window.setShouldClose(true);
        }
    });
    if (failed || (once && !rendered)) { std::cerr << "Character or scene smoke test failed\n"; return 1; }
    if (once) std::cout << "Seed-world movement and bound player depth readback passed\n";
    return 0;
}
