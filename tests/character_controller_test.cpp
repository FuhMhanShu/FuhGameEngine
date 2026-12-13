#include <fuhgame/core/fixed_step_clock.hpp>
#include <fuhgame/physics/character_controller.hpp>
#include <fuhgame/gameplay/third_person_camera.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>

using namespace fuhgl::math;
using namespace fuhgame::physics;
using fuhglgraphics::procedural::GeneratedWorld;

namespace {
int errors = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; ++errors; } } while(false)
constexpr float dt = 1.f / 60.f;

GeneratedWorld terrain(float slope = 0.f) {
    GeneratedWorld world;
    world.gridW = world.gridH = 21;
    world.sizeX = world.sizeZ = 20.f;
    world.heightScale = 1.f;
    world.waterLevelWorld = 0.5f;
    for (int z = 0; z < world.gridH; ++z)
        for (int x = 0; x < world.gridW; ++x) world.heightmap.push_back(slope * static_cast<float>(x));
    return world;
}

void samplesAndRays() {
    auto ground = terrain(0.25f);
    CollisionWorld world(ground);
    TerrainSample sample;
    CHECK(world.sampleTerrain(0.25f, 0.5f, sample));
    CHECK(sample.height == ground.heightAt(0.25f, 0.5f));
    CHECK(sample.normal.x < 0.f && sample.normal.y > 0.96f);
    CHECK(!world.sampleTerrain(10.01f, 0.f, sample));
    CHECK(world.sampleTerrain(-10.f, 0.f, sample) && sample.waterDepth == 0.5f);
    CHECK(!world.addBox({{{1, 0, 1}, {0, 2, 2}}}));
    CHECK(world.addBox({{{1, 0, -1}, {2, 6, 1}}, 4u}));
    CHECK(world.addBox({{{4, 0, -1}, {5, 6, 1}}}));
    RayHit hit;
    CHECK(world.raycast({0, 5, 0}, {8, 5, 0}, hit, 4u) && std::abs(hit.fraction - 0.125f) < 1e-5f && hit.normal.x == -1.f);
    CHECK(world.raycast({0, 5, 0}, {8, 5, 0}, hit, staticLayer) && hit.fraction == 0.5f);
    CHECK(!world.raycast({0, 8, 0}, {8, 8, 0}, hit));
    CHECK(world.raycast({0, 7, 0}, {0, -1, 0}, hit, terrainLayer) && std::abs(hit.position.y - ground.heightAt(0, 0)) < 0.001f);
    CHECK(world.raycast({1.5f, 5, 0}, {3, 5, 0}, hit, 4u) && hit.fraction == 0.f);
    GeneratedWorld broken;
    CollisionWorld invalid(broken);
    CHECK(!invalid.sampleTerrain(0, 0, sample));
}

void walkJumpAndWalls() {
    auto ground = terrain();
    CollisionWorld world(ground);
    CharacterController controller;
    CharacterState body;
    CHECK(controller.spawn(world, 0.f, 0.f, body));
    for (int i = 0; i < 60; ++i) CHECK(controller.step(world, body, {1, 0}, false, dt));
    CHECK(std::abs(body.feet.x - 5.f) < 0.001f && body.feet.y == 0.f && body.grounded);
    CHECK(controller.step(world, body, {}, true, dt) && !body.grounded && body.feet.y > 0.f);
    float peak = body.feet.y;
    for (int i = 0; i < 120; ++i) {
        CHECK(controller.step(world, body, {}, false, dt));
        peak = std::max(peak, body.feet.y);
    }
    CHECK(peak > 1.f && body.grounded && body.feet.y == 0.f);
    CHECK(world.addBox({{{-1, 0, -3}, {1, 3, -2}}}));
    CHECK(controller.spawn(world, 0.f, 0.f, body));
    for (int i = 0; i < 60; ++i) CHECK(controller.step(world, body, {0, -1}, false, dt));
    CHECK(body.feet.z > -1.651f && body.feet.z < -1.5f); // stop at wall + radius
    for (int i = 0; i < 30; ++i) CHECK(controller.step(world, body, {1, -1}, false, dt));
    CHECK(body.feet.x > 1.5f); // slide and eventually pass the wall edge
    const auto old = body;
    CHECK(!controller.step(world, body, {}, false, 1.f) && body.feet == old.feet);
    CHECK(!controller.spawn(world, 100, 0, body) && body.feet == old.feet);
}

void stairsAndCeiling() {
    auto ground = terrain();
    CollisionWorld world(ground);
    CHECK(world.addBox({{{1, 0, -1}, {2, 0.25f, 1}}}));
    CHECK(world.addBox({{{2, 0, -1}, {3, 0.5f, 1}}}));
    CharacterController controller;
    CharacterState body;
    CHECK(controller.spawn(world, 0, 0, body));
    float peak = 0.f;
    for (int i = 0; i < 60; ++i) {
        CHECK(controller.step(world, body, {1, 0}, false, dt));
        peak = std::max(peak, body.feet.y);
    }
    CHECK(peak == 0.5f && body.feet.x > 4.9f && body.grounded && body.feet.y == 0.f);
    CHECK(world.addBox({{{-1, 2, -1}, {1, 3, 1}}}));
    CHECK(controller.spawn(world, 0, 0, body));
    CHECK(controller.step(world, body, {}, true, dt));
    peak = 0.f;
    for (int i = 0; i < 90; ++i) {
        CHECK(controller.step(world, body, {}, false, dt));
        peak = std::max(peak, body.feet.y);
    }
    CHECK(peak <= 0.201f && peak > 0.1f && body.grounded);
}

void fixedStepReplayAndBoundary() {
    auto ground = terrain();
    CollisionWorld world(ground);
    CharacterController controller;
    auto replay = [&](int frames) {
        fuhgame::FixedStepClock clock;
        CharacterState body;
        CHECK(controller.spawn(world, 0, 0, body));
        using namespace std::chrono_literals;
        auto previous = 0ns;
        int tick = 0;
        for (int frame = 1; frame <= 2 * frames; ++frame) {
            const auto deadline = 1'000'000'000ns * frame / frames;
            const auto steps = clock.advance(deadline - previous);
            previous = deadline;
            for (unsigned index = 0; index < steps; ++index, ++tick)
                CHECK(controller.step(world, body, {1, 1}, tick == 30, static_cast<float>(clock.stepSeconds())));
        }
        CHECK(tick == 120 && body.grounded);
        return body.feet;
    };
    const auto reference = replay(60);
    CHECK(replay(30) == reference && replay(144) == reference);
    CHECK(std::abs(length(Vec2{reference.x, reference.z}) - 10.f) < 0.001f);
    CharacterState body;
    CHECK(controller.spawn(world, 9.9f, 0.f, body));
    for (int i = 0; i < 60; ++i) CHECK(controller.step(world, body, {1, 0}, false, dt));
    CHECK(body.feet.x <= 10.f && body.feet.y == 0.f && body.grounded);
}

void slopesAndCamera() {
    auto gentle = terrain(0.3f), steep = terrain(2.f);
    CollisionWorld gentleWorld(gentle), steepWorld(steep);
    CharacterController controller;
    CharacterState body;
    CHECK(controller.spawn(gentleWorld, 0, 0, body));
    for (int i = 0; i < 60; ++i) CHECK(controller.step(gentleWorld, body, {1, 0}, false, dt));
    CHECK(body.feet.x > 4.9f && body.feet.y == gentle.heightAt(body.feet.x, body.feet.z));
    CHECK(controller.spawn(steepWorld, 0, 0, body));
    for (int i = 0; i < 60; ++i) CHECK(controller.step(steepWorld, body, {1, 0}, false, dt));
    CHECK(body.feet.x == 0.f);
    auto flat = terrain();
    CollisionWorld clear(flat), blocked(flat);
    CHECK(blocked.addBox({{{-1, 0, 2}, {1, 6, 3}}}));
    fuhgame::gameplay::ThirdPersonCamera camera;
    const Vec3 target{0, 1.3f, 0};
    camera.follow(clear, target);
    CHECK(std::abs(length(camera.eye() - target) - camera.desiredDistance()) < 0.001f);
    camera.follow(blocked, target);
    CHECK(camera.eye().z < 2.f && camera.eye().z > 1.5f);
    camera.follow(clear, target);
    CHECK(camera.eye().z > 5.f); // restore full boom when obstacle disappears
    camera.onMouseMove(800, 0);
    CHECK(std::abs(dot(camera.groundForward(), camera.groundRight())) < 1e-6f);
    camera.onScroll(0, 1000);
    CHECK(camera.desiredDistance() == 2.f);
    camera.lookAlong({0, 0, 2}); // face +Z: the boom swings to -Z behind the target
    CHECK(length(camera.groundForward() - Vec3{0, 0, 1}) < 1e-5f);
    camera.follow(clear, target);
    CHECK(camera.eye().z < -1.5f);
    camera.lookAlong({0, 1, 0}); // vertical: ignored
    CHECK(length(camera.groundForward() - Vec3{0, 0, 1}) < 1e-5f);
    // Modes: from above stays high even behind a wall; eyes sit at head height looking ahead.
    using fuhgame::gameplay::CameraMode;
    CHECK(camera.mode() == CameraMode::Behind && camera.cycleMode() == CameraMode::Above);
    camera.follow(blocked, target);
    CHECK(camera.eye().y > target.y + 9.f);
    CHECK(camera.cycleMode() == CameraMode::Eyes);
    camera.follow(clear, target);
    CHECK(length(camera.eye() - (target + Vec3{0, 0.45f, 0})) < 1e-5f);
    CHECK(camera.cycleMode() == CameraMode::Behind);
}
}

int main() {
    samplesAndRays();
    walkJumpAndWalls();
    stairsAndCeiling();
    fixedStepReplayAndBoundary();
    slopesAndCamera();
    return errors ? 1 : 0;
}
