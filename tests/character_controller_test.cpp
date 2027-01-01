#include <fuhgame/core/fixed_step_clock.hpp>
#include <fuhgame/physics/character_controller.hpp>
#include <fuhgame/physics/static_world_bridge.hpp>
#include <fuhgame/runtime/play_objects.hpp>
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

void sprintMovement() {
    auto ground = terrain();
    CollisionWorld world(ground);
    CharacterController base;
    const auto walking = base.forSprint(false), sprinting = base.forSprint(true);
    CHECK(walking.settings().walkSpeed == 5.f && sprinting.settings().walkSpeed == 7.5f);
    CHECK(base.settings().walkSpeed == 5.f && sprinting.settings().height == base.settings().height &&
          sprinting.settings().radius == base.settings().radius && sprinting.settings().jumpSpeed == base.settings().jumpSpeed);
    CharacterState body;
    CHECK(walking.spawn(world, 0, 0, body));
    for (int tick = 0; tick < 60; ++tick) CHECK(sprinting.step(world, body, {1, 1}, false, dt));
    CHECK(std::abs(length(Vec2{body.feet.x, body.feet.z}) - 7.5f) < .002f);
    const auto beforeRelease = body.feet;
    for (int tick = 0; tick < 30; ++tick) CHECK(walking.step(world, body, {-1, 0}, false, dt));
    CHECK(std::abs(body.feet.x - beforeRelease.x + 2.5f) < .002f);
    CHECK(world.addBox({{{2,0,-1},{2.04f,3,1}}}));
    CHECK(base.spawn(world, 0, 0, body));
    for (int tick = 0; tick < 60; ++tick) CHECK(sprinting.step(world, body, {1,0}, false, dt));
    CHECK(body.feet.x > 1.55f && body.feet.x < 1.66f && body.grounded);
    CharacterSettings custom;
    custom.sprintMultiplier = 2.f;
    CHECK(CharacterController(custom).forSprint(true).settings().walkSpeed == 10.f);
    custom.sprintMultiplier = 0.f;
    CHECK(!CharacterController(custom).spawn(world, 0, 0, body));
    custom.sprintMultiplier = std::numeric_limits<float>::quiet_NaN();
    CHECK(!CharacterController(custom).spawn(world, 0, 0, body));

    if (!World::backendAvailable()) return;
    CollisionWorld nativeSource(ground);
    auto solver = World::create();
    StaticWorldBridge bridge(*solver, nativeSource);
    CHECK(bridge.synchronize());
    CHECK(base.spawn(nativeSource, 0, 0, body) && base.alignNative(nativeSource, *solver, body));
    for (int tick = 0; tick < 60; ++tick) CHECK(sprinting.stepNative(nativeSource, *solver, body, {1,1}, false, dt));
    CHECK(std::abs(length(Vec2{body.feet.x, body.feet.z}) - 7.5f) < .05f);
    const auto nativeRelease = body.feet;
    for (int tick = 0; tick < 30; ++tick) CHECK(walking.stepNative(nativeSource, *solver, body, {-1,0}, false, dt));
    CHECK(std::abs(body.feet.x - nativeRelease.x + 2.5f) < .05f);
    CHECK(nativeSource.addBox({{{2,0,-1},{2.04f,3,1}}}) && bridge.synchronize());
    CHECK(base.spawn(nativeSource, 0, 0, body) && base.alignNative(nativeSource, *solver, body));
    for (int tick = 0; tick < 60; ++tick) CHECK(sprinting.stepNative(nativeSource, *solver, body, {1,0}, false, dt));
    CHECK(body.feet.x > 1.5f && body.feet.x < 1.67f && body.grounded);
}

void crouchClearance() {
    auto ground = terrain();
    CollisionWorld world(ground);
    CHECK(world.addBox({{{1,1.3f,-1},{3,2.1f,1}}}));
    const CharacterController standing;
    const auto crouched = standing.forCrouch(true);
    CHECK(std::abs(crouched.settings().height - 1.17f) < .001f);
    CHECK(std::abs(crouched.settings().walkSpeed - 2.75f) < .001f);
    CHECK(crouched.settings().radius == standing.settings().radius &&
          standing.settings().height == 1.8f);
    CharacterSettings wide;
    wide.height = 1.6f; wide.radius = .65f;
    const auto wideCrouched = CharacterController(wide).forCrouch(true);
    CHECK(wideCrouched.settings().height == 2.f * wide.radius);
    CHECK(wideCrouched.capsuleAt({}).valid());
    CharacterState body;
    CHECK(standing.spawn(world, 0, 0, body));
    for (int tick = 0; tick < 60; ++tick) CHECK(standing.step(world, body, {1,0}, false, dt));
    CHECK(body.feet.x < .66f); // standing blocked by the low passage
    CHECK(standing.spawn(world, 0, 0, body));
    for (int tick = 0; tick < 60; ++tick) CHECK(crouched.step(world, body, {1,0}, false, dt));
    CHECK(body.feet.x > 2.7f && body.feet.x < 2.8f && body.feet.y == 0.f);
    CHECK(crouched.stands(world, body) && !standing.stands(world, body));
    for (int tick = 0; tick < 30; ++tick) CHECK(crouched.step(world, body, {1,0}, false, dt));
    CHECK(body.feet.x > 4.f && standing.stands(world, body));

    // The runtime uses the native solver when available; the same path also
    // exercises the fallback in lightweight builds. First create the standing
    // proxy, then crouch below the ceiling, then grow it after leaving.
    fuhgame::runtime::PlayObjects objects;
    std::string error;
    CHECK(objects.build({}, world, error));
    CHECK(standing.spawn(world, 0, 0, body) && objects.alignPlayer(world, standing, body));
    CHECK(objects.tickPlayer(world, standing, body, {}, false, dt, 1));
    CHECK(objects.canOccupyPlayer(world, crouched, body));
    for (int tick = 0; tick < 60; ++tick)
        CHECK(objects.tickPlayer(world, crouched, body, {1,0}, false, dt, 2 + tick));
    CHECK(body.feet.x > 2.7f && body.feet.x < 2.8f && std::abs(body.feet.y) < .03f);
    const auto feet = body.feet;
    CHECK(objects.canOccupyPlayer(world, crouched, body));
    CHECK(!objects.canOccupyPlayer(world, standing, body));
    CHECK(body.feet == feet);
    for (int tick = 0; tick < 30; ++tick)
        CHECK(objects.tickPlayer(world, crouched, body, {1,0}, false, dt, 62 + tick));
    CHECK(body.feet.x > 4.f && objects.canOccupyPlayer(world, standing, body));
    CHECK(objects.tickPlayer(world, standing, body, {}, false, dt, 92));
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

void nativeCapsuleCourse() {
    if (!World::backendAvailable()) return;
    auto ground = terrain();
    CollisionWorld source(ground);
    CHECK(source.addBox({{{1,0,-1},{2,.25f,1}}}));
    CHECK(source.addBox({{{2,0,-1},{3,.5f,1}}}));
    CHECK(source.addBox({{{5,0,-1},{5.04f,3,1}}})); // thin wall
    auto world = World::create();
    StaticWorldBridge bridge(*world, source);
    CHECK(bridge.synchronize());
    CharacterController controller;
    CharacterState body;
    CHECK(controller.spawn(source,0,0,body) && controller.alignNative(source,*world,body));
    float peak = body.feet.y;
    for (int tick = 0; tick < 100; ++tick) {
        CHECK(controller.stepNative(source,*world,body,{1,0},false,dt));
        peak = std::max(peak,body.feet.y);
    }
    CHECK(peak > .45f && peak < .65f);
    CHECK(body.feet.x > 4.5f && body.feet.x < 4.66f && body.grounded);
    CHECK(std::abs(body.feet.y) < .02f);
    CHECK(controller.stepNative(source,*world,body,{},true,dt) && !body.grounded && body.feet.y > .05f);
    peak = body.feet.y;
    for (int tick = 0; tick < 90; ++tick) {
        CHECK(controller.stepNative(source,*world,body,{},false,dt));
        peak = std::max(peak,body.feet.y);
    }
    CHECK(peak > 1.f && body.grounded);
    const auto old = body;
    CHECK(!controller.stepNative(source,*world,body,{},false,.5f) && body.feet == old.feet);
    // Removing a door or chunk is reflected before the next character cast.
    CHECK(source.setBoxLayer(2,0) && bridge.synchronize());
    for (int tick = 0; tick < 30; ++tick) CHECK(controller.stepNative(source,*world,body,{1,0},false,dt));
    CHECK(body.feet.x > 6.5f);
    // A rounded capsule must not ratchet up the edge of a single tall box.
    CHECK(source.addBox({{{-1,0,-2.32f},{1,.585f,-1.68f}}}) && bridge.synchronize());
    CHECK(controller.spawn(source,0,0,body) && controller.alignNative(source,*world,body));
    for (int tick=0; tick<100; ++tick) CHECK(controller.stepNative(source,*world,body,{0,-1},false,dt));
    CHECK(body.feet.z > -1.68f && body.feet.y < .02f && body.grounded);
    // Ceiling clearance is checked with the capsule, not a head-only ray.
    CHECK(source.addBox({{{-1,2,-1},{1,3,1}}}) && bridge.synchronize());
    CHECK(controller.spawn(source,0,0,body) && controller.alignNative(source,*world,body));
    CHECK(controller.stepNative(source,*world,body,{},true,dt));
    peak = body.feet.y;
    for (int tick = 0; tick < 90; ++tick) {
        CHECK(controller.stepNative(source,*world,body,{},false,dt));
        peak = std::max(peak,body.feet.y);
    }
    CHECK(peak > .1f && peak < .22f && body.grounded);
    // A walkable terrain slope is followed using the native triangle surface.
    auto hill = terrain(.25f);
    CollisionWorld slope(hill);
    auto slopeWorld = World::create();
    StaticWorldBridge slopeBridge(*slopeWorld, slope);
    CHECK(slopeBridge.synchronize());
    CHECK(controller.spawn(slope,0,0,body) && controller.alignNative(slope,*slopeWorld,body));
    for (int tick = 0; tick < 60; ++tick) CHECK(controller.stepNative(slope,*slopeWorld,body,{1,0},false,dt));
    CHECK(body.feet.x > 4.8f && body.grounded && std::abs(body.feet.y - hill.heightAt(body.feet.x, body.feet.z)) < .06f);
    // Spawn rejects an actual non-walkable slope. The CPU generator remains
    // useful for a candidate, but native support makes the final decision.
    auto steepGround = terrain(2.f);
    CollisionWorld steep(steepGround);
    auto steepWorld = World::create();
    StaticWorldBridge steepBridge(*steepWorld, steep);
    CHECK(steepBridge.synchronize());
    CHECK(controller.spawn(steep,0,0,body) && !controller.alignNative(steep,*steepWorld,body));

    // Residency gating is independent of the native heightfield: without the
    // next safety ring the capsule cannot leave the verified area.
    CollisionWorld streamed(ground);
    CHECK(streamed.configureChunks(4));
    for (int x=0; x<2; ++x) for (int z=0; z<4; ++z) {
        TriangleBvh empty;
        CHECK(empty.build({}) && streamed.activateChunk({x,z},std::move(empty)));
    }
    auto streamWorld = World::create();
    StaticWorldBridge streamBridge(*streamWorld, streamed);
    CHECK(streamBridge.synchronize());
    CHECK(controller.spawn(streamed,-7.5f,-7.5f,body) && controller.alignNative(streamed,*streamWorld,body));
    for (int tick=0; tick<60; ++tick) CHECK(controller.stepNative(streamed,*streamWorld,body,{1,0},false,dt));
    CHECK(body.feet.x > -6.f && body.feet.x < -5.2f && body.grounded);
    for (int z=0; z<4; ++z) {
        TriangleBvh empty;
        CHECK(empty.build({}) && streamed.activateChunk({2,z},std::move(empty)));
    }
    CHECK(streamBridge.synchronize());
    for (int tick=0; tick<30; ++tick) CHECK(controller.stepNative(streamed,*streamWorld,body,{1,0},false,dt));
    CHECK(body.feet.x > -3.2f);

}

// Carry follows native rigid pose changes, not a velocity estimate or an
// authored rail. A capsule can be stopped by a wall without being teleported.
void movingSupports() {
    if (!World::backendAvailable()) return;
    auto ground = terrain();
    CollisionWorld source(ground);
    auto solver = World::create({{0,0,0}});
    StaticWorldBridge bridge(*solver, source);
    CHECK(bridge.synchronize());
    CharacterController controller;
    RigidBodyDescription platform;
    platform.pose.position = {0,1,0};
    platform.halfExtents = {2,.2f,2};
    const auto support = solver->add(platform);
    CHECK(support.has_value());
    if (!support) return;
    CharacterState player{{1,1.202f,0},0,true};
    const auto initialContact = controller.nativeSupport(*solver, player);
    CHECK(initialContact && initialContact->body == *support);
    for (int tick = 0; tick < 60; ++tick) {
        const auto old = solver->state(*support)->pose;
        CHECK(solver->setVelocity(*support,{1,1,0},{0,0,0}) && solver->step(dt));
        CHECK(controller.carryNative(source,*solver,player,*support,old));
        CHECK(player.grounded);
    }
    CHECK(length(player.feet-Vec3{2,2.202f,0})<.03f);
    // Rotate around the vertical axis through the existing centre: off-axis
    // riders describe an arc while the capsule itself stays upright.
    const auto beforeTurn = solver->state(*support)->pose;
    for (int tick=0; tick<60; ++tick) {
        const auto old = solver->state(*support)->pose;
        CHECK(solver->setVelocity(*support,{0,0,0},{0,kPi*.5f,0}) && solver->step(dt));
        CHECK(controller.carryNative(source,*solver,player,*support,old));
    }
    CHECK(length(player.feet-Vec3{1,2.202f,-1})<.04f && player.grounded);
    CHECK(controller.stepNative(source,*solver,player,{},true,dt) && !player.grounded);
    const auto jumped = player.feet;
    CHECK(controller.carryNative(source,*solver,player,*support,beforeTurn) && player.feet == jumped);
    // A real blocking cast clips travel before a thin wall. The support
    // remains wide enough to stand on after the rider's movement stops.
    player = {{1,2.202f,-1},0,true};
    CHECK(source.addBox({{{1.65f,0,-3},{1.68f,6,3}}}) && bridge.synchronize());
    const auto beforeWall = solver->state(*support)->pose;
    CHECK(solver->setPose(*support,{beforeWall.position+Vec3{1,0,0},beforeWall.orientation}));
    CHECK(controller.carryNative(source,*solver,player,*support,beforeWall));
    CHECK(player.feet.x>1.2f && player.feet.x<1.31f && player.grounded);
    CHECK(solver->overlap(controller.capsuleAt(player.feet)).empty());
    // A solid ceiling must not be bypassed when a lift has no rider clearance.
    CHECK(source.addBox({{{-2,4.1f,-3},{1.6f,4.3f,3}}}) && bridge.synchronize());
    const auto beforeCeiling = solver->state(*support)->pose;
    const auto uncrushed = player.feet;
    CHECK(solver->setPose(*support,{beforeCeiling.position+Vec3{0,.5f,0},beforeCeiling.orientation}));
    CHECK(!controller.carryNative(source,*solver,player,*support,beforeCeiling) && player.feet == uncrushed);
    // Lost handles never carry or grant a grounded jump.
    const auto beforeRemoval = solver->state(*support)->pose;
    CHECK(solver->remove(*support));
    CHECK(controller.carryNative(source,*solver,player,*support,beforeRemoval) && !player.grounded);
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
    // Backend-neutral query (e.g. the native solver mirror): same boom rule.
    camera.follow([](Vec3, Vec3) -> std::optional<fuhgame::physics::RayHit> {
        fuhgame::physics::RayHit hit; hit.fraction = 0.5f; return hit; }, target);
    CHECK(std::abs(length(camera.eye() - target) - (camera.desiredDistance() * 0.5f - 0.1f)) < 0.001f);
    camera.follow(fuhgame::gameplay::ThirdPersonCamera::RayQuery{}, target); // empty query: full boom
    CHECK(std::abs(length(camera.eye() - target) - camera.desiredDistance()) < 0.001f);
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
    CHECK(length(camera.eyeDirection() - Vec3{0, 0, 1}) < 1e-5f);
    camera.onMouseMove(0, -10000); // full upward look without reaching the pole
    CHECK(camera.eyeDirection().y > .99f && camera.eyeDirection().y < 1.f);
    CHECK(std::abs(length(camera.eyeDirection()) - 1.f) < 1e-5f);
    camera.onMouseMove(0, 20000);
    CHECK(camera.eyeDirection().y < -.99f && camera.eyeDirection().y > -1.f);
    CHECK(length(camera.groundForward() - Vec3{0, 0, 1}) < 1e-5f);
    CHECK(camera.cycleMode() == CameraMode::Behind);
    camera.follow(clear, target);
    const auto orbitEye = camera.eye();
    camera.onMouseMove(0, 100); // alter orbit elevation, not the eyes' direction
    CHECK(camera.eyeDirection().y < -.99f);
    camera.follow(clear, target);
    CHECK(length(camera.eye() - orbitEye) > .01f);
    camera.cycleMode();
    camera.cycleMode();
    CHECK(camera.eyeDirection().y < -.99f); // preserve independent look across rig changes
}
}

int main() {
    samplesAndRays();
    walkJumpAndWalls();
    sprintMovement();
    crouchClearance();
    stairsAndCeiling();
    nativeCapsuleCourse();
    movingSupports();
    fixedStepReplayAndBoundary();
    slopesAndCamera();
    return errors ? 1 : 0;
}
