#include <fuhgame/physics/character_controller.hpp>
#include <fuhgame/physics/dynamic_bodies.hpp>
#include <fuhgame/physics/trigger_zones.hpp>
#include <fuhgame/runtime/play_objects.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>

using namespace fuhgl::math;
using namespace fuhgame::physics;
using fuhglgraphics::procedural::GeneratedWorld;

namespace {
int errors = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; ++errors; } } while(false)
constexpr float dt = 1.f / 60.f;

GeneratedWorld flat(float height = 0.f) {
    GeneratedWorld world;
    world.gridW = world.gridH = 41;
    world.sizeX = world.sizeZ = 40.f;
    world.heightScale = 1.f;
    world.waterLevelWorld = -10.f;
    world.heightmap.assign(41 * 41, height);
    return world;
}

// Both backends must use the authored contact coefficients, not merely
// expose them in the inspector. Use a large raised platform to isolate it
// from the unchanged terrain and compare otherwise identical simulations.
void contactMaterials() {
    for(bool native:{false,true}) {
        if(native && !World::backendAvailable()) continue;
        auto slide=[&](float friction) {
            auto ground=flat(-5.f); CollisionWorld world(ground);
            CHECK(world.addBox({{{-15,-1,-5},{15,0,5}},staticLayer,SurfaceMaterial{friction,0}}));
            DynamicBodies bodies;
            if(native) CHECK(bodies.enableBullet(world));
            BodySettings settings;settings.friction=1;settings.bounce=0;
            std::size_t index=0;
            CHECK(bodies.add(settings,{0,.5f,0},world,index));
            for(int i=0;i<60;++i) CHECK(bodies.step(world,dt));
            CHECK(bodies.push(index,{4,0,0}));
            for(int i=0;i<60;++i) CHECK(bodies.step(world,dt));
            return bodies.state(index).center.x;
        };
        CHECK(slide(0.f)>slide(1.f)+1.f);
        auto rebound=[&](float restitution) {
            auto ground=flat(-5.f); CollisionWorld world(ground);
            CHECK(world.addBox({{{-5,-1,-5},{5,0,5}},staticLayer,SurfaceMaterial{0,restitution}}));
            DynamicBodies bodies;
            if(native) CHECK(bodies.enableBullet(world));
            BodySettings settings;settings.bounce=1;settings.friction=0;
            std::size_t index=0;
            CHECK(bodies.add(settings,{0,2.5f,0},world,index));
            float upward=0;
            for(int i=0;i<90;++i) {
                CHECK(bodies.step(world,dt));
                upward=std::max(upward,bodies.state(index).velocity.y);
            }
            return upward;
        };
        CHECK(rebound(1.f)>rebound(0.f)+1.f);
    }
    auto ground=flat(); CollisionWorld world(ground);
    CHECK(!world.addBox({{{-1,0,-1},{1,1,1}},staticLayer,SurfaceMaterial{-1,0}}));
}

void colliderShapes() {
    using fuhgame::runtime::PlayObjects;
    using fuhgame::project::GameBody;
    using fuhgame::project::PlacedGameObject;
    for(const auto& shape:{std::string("capsule"),std::string("cylinder")}) {
        auto ground=flat(); CollisionWorld world(ground);
        PlacedGameObject object;object.placement="body";object.origin={2,4,0};object.scale={2,1,1};
        object.body=GameBody{};object.body->shape=shape;object.body->size={1,3,1};
        object.body->colliderOffset={.5f,-.5f,0};object.body->bounce=0;
        const auto settings=PlayObjects::bodySettings(object);
        const auto center=PlayObjects::bodyCenter(object);
        CHECK(settings.valid() && settings.halfExtents.x==1 && settings.halfExtents.y==1.5f && settings.halfExtents.z==1);
        CHECK(center.x==3 && center.y==5 && center.z==0);
        const auto mesh=PlayObjects::bodyMesh(settings,{1,1,1});
        CHECK(!mesh.indices.empty() && !mesh.vertices.empty());
        const auto stride=fuhgl::render::MeshData::kFloatsPerVertex;
        float minY=100,maxY=-100;
        for(std::size_t i=0;i<mesh.vertices.size();i+=stride) {
            minY=std::min(minY,mesh.vertices[i+1]);maxY=std::max(maxY,mesh.vertices[i+1]);
            CHECK(std::abs(mesh.vertices[i])<=1.001f);
        }
        CHECK(std::abs(minY+1.5f)<.001f && std::abs(maxY-1.5f)<.001f);
        PlayObjects play;std::string error;
        CHECK(play.build({object},world,error));
        if(play.bodies().count()!=1) continue;
        CHECK(play.bodies().settings(0).shape==settings.shape);
        // Corner is inside the conservative AABB but outside the actual
        // circular shape. This catches accidental box creation in Bullet.
        if(play.bodies().usingBullet()) {
            auto* native=const_cast<DynamicBodies&>(play.bodies()).queryWorld(world);
            CHECK(native);
            if(native) {
                CHECK(native->raycast(center+Vec3{0,0,3},center-Vec3{0,0,3},dynamicLayer).has_value());
                CHECK(!native->raycast(center+Vec3{.95f,3,.95f},center+Vec3{.95f,-3,.95f},dynamicLayer));
            }
        }
        for(int tick=1;tick<=240;++tick) CHECK(play.step(world,dt,{-10,0,-10},{},{},tick));
        CHECK(std::abs(play.bodies().state(0).center.y-1.5f)<.08f);
    }
    BodySettings bad;bad.shape=BodyShape::Capsule;bad.halfExtents={1,.5f,1};
    CHECK(!bad.valid());
    bad.shape=BodyShape::Cylinder;bad.halfExtents.z=.7f;CHECK(!bad.valid());
}

void fallsAndRests() {
    auto ground = flat();
    CollisionWorld world(ground);
    DynamicBodies bodies;
    BodySettings box;
    box.bounce = 0.f;
    std::size_t index = 99;
    CHECK(bodies.add(box, {0, 5, 0}, world, index) && index == 0);
    CHECK(world.boxes().size() == 1 && world.boxes()[0].layer == dynamicLayer);
    BodySettings broken;
    broken.mass = 0.f;
    CHECK(!bodies.add(broken, {0, 5, 0}, world, index) && bodies.count() == 1);
    float lowest = 10.f;
    bool impact = false;
    for (int tick = 0; tick < 180; ++tick) {
        CHECK(bodies.step(world, dt));
        lowest = std::min(lowest, bodies.state(0).center.y);
        impact = impact || !bodies.impacts().empty();
    }
    CHECK(impact);
    CHECK(lowest > 0.45f);                                     // never sinks into the ground
    CHECK(std::fabs(bodies.state(0).center.y - 0.5f) < 0.02f); // rests on it
    CHECK(bodies.state(0).grounded && bodies.movingCount() == 0);
    CHECK(std::fabs(world.boxes()[0].bounds.minimum.y) < 0.02f); // follower box moved along
    CHECK(!bodies.step(world, 0.5f));
}

void bouncesAndStacks() {
    auto ground = flat();
    CollisionWorld world(ground);
    DynamicBodies bodies;
    BodySettings ball;
    ball.shape = BodyShape::Ball;
    ball.halfExtents = {0.3f, 0.3f, 0.3f};
    ball.bounce = 0.8f;
    std::size_t index = 0;
    CHECK(bodies.add(ball, {0, 4, 0}, world, index));
    bool landed = false, rose = false;
    float previous = 4.f;
    for (int tick = 0; tick < 240; ++tick) {
        bodies.step(world, dt);
        const float y = bodies.state(0).center.y;
        if (y < 0.35f) landed = true;
        if (landed && y > previous + 0.001f) rose = true;
        previous = y;
    }
    CHECK(landed && rose); // the ball bounced back up

    // Two boxes dropped on each other end up stacked.
    DynamicBodies stack;
    BodySettings crate;
    crate.bounce = 0.f;
    CHECK(stack.add(crate, {5, 0.5f, 5}, world, index) && stack.add(crate, {5.2f, 3.f, 5}, world, index) &&
          stack.add(crate, {4.9f, 5.f, 5}, world, index));
    for (int tick = 0; tick < 300; ++tick) stack.step(world, dt);
    CHECK(std::fabs(stack.state(0).center.y - 0.5f) < 0.05f);
    CHECK(std::fabs(stack.state(1).center.y - 1.5f) < 0.08f);
    CHECK(std::fabs(stack.state(2).center.y - 2.5f) < 0.12f);
    CHECK(stack.state(1).grounded && stack.state(2).grounded);
    CHECK(stack.movingCount() == 0); // the stack comes to rest
}

void wallsAndPushes() {
    auto ground = flat();
    CollisionWorld world(ground);
    CHECK(world.addBox({{{3, 0, -5}, {4, 3, 5}}})); // a wall
    DynamicBodies bodies;
    BodySettings box;
    box.friction = 0.f;
    std::size_t index = 0;
    CHECK(bodies.add(box, {0, 0.5f, 0}, world, index));
    CHECK(bodies.push(0, {6, 0, 0}) && !bodies.push(7, {1, 0, 0}));
    float farthest = 0.f;
    for (int tick = 0; tick < 120; ++tick) {
        bodies.step(world, dt);
        farthest = std::max(farthest, bodies.state(0).center.x);
    }
    CHECK(farthest <= 2.51f && farthest > 2.4f);    // reached the wall, never entered it
    CHECK(bodies.state(0).velocity.x < 0.f);         // and bounced off

    // Friction stops a sliding box; a ball rolls much farther.
    DynamicBodies slide;
    BodySettings rough, ball;
    rough.friction = 0.8f;
    ball.shape = BodyShape::Ball;
    ball.halfExtents = {0.5f, 0.5f, 0.5f};
    ball.friction = 0.8f;
    CHECK(slide.add(rough, {-10, 0.5f, -8}, world, index) && slide.add(ball, {-10, 0.5f, 8}, world, index));
    slide.push(0, {4, 0, 0});
    slide.push(1, {4, 0, 0});
    for (int tick = 0; tick < 240; ++tick) slide.step(world, dt);
    const float boxTravel = slide.state(0).center.x + 10.f, ballTravel = slide.state(1).center.x + 10.f;
    CHECK(boxTravel > 0.3f && boxTravel < 2.f && slide.movingCount() == 1);
    CHECK(ballTravel > 3.f * boxTravel);

    // A kinematic obstacle (the player) is not entered.
    DynamicBodies onPlayer;
    CHECK(onPlayer.add(box, {-5, 4, 0}, world, index));
    const Aabb player{{-5.35f, 0, -0.35f}, {-4.65f, 1.8f, 0.35f}};
    for (int tick = 0; tick < 120; ++tick) onPlayer.step(world, dt, &player);
    CHECK(std::fabs(onPlayer.state(0).center.y - 2.3f) < 0.05f);
}

void deterministic() {
    auto run = [] {
        auto ground = flat();
        CollisionWorld world(ground);
        DynamicBodies bodies;
        BodySettings settings;
        std::size_t index = 0;
        for (int i = 0; i < 6; ++i) {
            settings.shape = i % 2 ? BodyShape::Ball : BodyShape::Box;
            settings.bounce = 0.1f * float(i);
            bodies.add(settings, {0.3f * float(i), 1.f + 1.2f * float(i), 0.1f * float(i)}, world, index);
        }
        for (int tick = 0; tick < 300; ++tick) bodies.step(world, dt);
        Vec3 sum{};
        for (std::size_t i = 0; i < bodies.count(); ++i) sum = sum + bodies.state(i).center;
        return sum;
    };
    const auto a = run(), b = run();
    CHECK(a.x == b.x && a.y == b.y && a.z == b.z);
}

// Exercise the actual game-body adapter, not just the low-level World API.
void bulletRuntime() {
    auto ground = flat();
    CollisionWorld world(ground);
    DynamicBodies bodies;
    if (!World::backendAvailable()) {
        CHECK(!bodies.enableBullet(world) && !bodies.usingBullet());
        return;
    }
    CHECK(bodies.enableBullet(world) && bodies.usingBullet());
    CHECK(!bodies.enableBullet(world));
    // A removable platform, with the ground still available after removal.
    CHECK(world.addBox({{{-2, 1, -2}, {2, 2, 2}}}));
    BodySettings box;
    box.bounce = 0.f;
    std::size_t index = 0;
    CHECK(bodies.add(box, {0, 4, 0}, world, index));
    BodySettings ball;
    ball.shape = BodyShape::Ball;
    ball.bounce = 0.f;
    ball.friction = .8f;
    CHECK(bodies.add(ball, {-8, .5f, 4}, world, index));
    CHECK(bodies.push(1, {3, 0, 0}));
    bool hit = false;
    for (int tick = 0; tick < 180; ++tick) {
        CHECK(bodies.step(world, dt));
        hit = hit || !bodies.impacts().empty();
    }
    CHECK(hit && bodies.state(0).grounded);
    CHECK(std::fabs(bodies.state(0).center.y - 2.5f) < .05f);
    CHECK(bodies.state(1).center.x > -5.f);
    CHECK(angle(bodies.state(1).orientation, Quat{}) > .1f);
    CHECK(world.boxes()[1].bounds.minimum == bodies.bounds(0).minimum);
    CHECK(world.boxes()[2].bounds.maximum == bodies.bounds(1).maximum);
    CHECK(world.setBoxLayer(0, 0));
    for (int tick = 0; tick < 180; ++tick) CHECK(bodies.step(world, dt));
    CHECK(std::fabs(bodies.state(0).center.y - .5f) < .05f);
    CHECK(bodies.state(0).grounded);
    // The trigger still queries the follower of the same solver body.
    TriggerZones sensors;
    CHECK(sensors.add({{{-1, 0, -1}, {1, 1, 1}}, TriggerFilter::Bodies, true}, index));
    std::vector<TriggerEvent> events;
    sensors.update(nullptr, &bodies, events);
    CHECK(events.size() == 1 && events[0].enter);
    // Another source cannot be accidentally stepped through the same bridge.
    CollisionWorld other(ground);
    CHECK(!bodies.step(other, dt));

    // An off-center impact on a ledge must tip a real box. Its CPU follower
    // has to enclose all eight rotated corners at every tick, not its rest AABB.
    CollisionWorld ledge(ground);
    CHECK(ledge.addBox({{{-1, 0, -1}, {1, 1, 1}}}));
    DynamicBodies tipping;
    CHECK(tipping.enableBullet(ledge));
    CHECK(tipping.add(box, {1.35f, 2.2f, 0}, ledge, index));
    bool tilted = false;
    for (int tick = 0; tick < 120; ++tick) {
        CHECK(tipping.step(ledge, dt));
        const auto& state = tipping.state(0);
        const auto bounds = tipping.bounds(0);
        tilted = tilted || angle(state.orientation, Quat{}) > .2f;
        for (float x : {-.5f, .5f}) for (float y : {-.5f, .5f}) for (float z : {-.5f, .5f}) {
            const Vec3 vertex = state.center + state.orientation * Vec3{x, y, z};
            for (int axis = 0; axis < 3; ++axis)
                CHECK(vertex[axis] >= bounds.minimum[axis] - .001f && vertex[axis] <= bounds.maximum[axis] + .001f);
        }
        CHECK(ledge.boxes()[1].bounds.minimum == bounds.minimum);
    }
    CHECK(tilted);
}

void fastRuntimeBody() {
    if (!World::backendAvailable()) return;
    // Real bridge geometry and the runtime's default settings, not merely a
    // solver-only test. A fast ball must stay on the near side of a thin wall.
    for (bool continuous : {true,false}) {
        auto ground = flat();
        CollisionWorld collision(ground);
        CHECK(collision.addBox({{{-.02f,0,-2},{.02f,3,2}}}));
        DynamicBodies bodies;
        CHECK(bodies.enableBullet(collision));
        BodySettings ball;
        CHECK(ball.continuousCollision);
        ball.shape = BodyShape::Ball;
        ball.halfExtents = {.2f,.2f,.2f};
        ball.bounce = 0;
        ball.continuousCollision = continuous;
        std::size_t index;
        CHECK(bodies.add(ball,{-3,1,0},collision,index));
        CHECK(bodies.push(index,{360,0,0}));
        CHECK(bodies.step(collision,dt));
        const auto position = bodies.state(index).center;
        CHECK(continuous ? (position.x < 0.f && position.x > -1.f) : position.x > 2.9f);
        CHECK(collision.boxes()[1].bounds.minimum == bodies.bounds(index).minimum);
    }
}

void triggers() {
    TriggerZones zones;
    std::size_t index = 0;
    CHECK(zones.add({{{0, 0, 0}, {2, 2, 2}}, TriggerFilter::Player, true}, index) && index == 0);
    CHECK(zones.add({{{5, 0, 0}, {7, 2, 2}}, TriggerFilter::Any, false}, index) && index == 1);
    CHECK(!zones.add({{{1, 0, 0}, {0, 2, 2}}}, index));
    std::vector<TriggerEvent> events;
    const Aabb outside{{-3, 0, 0}, {-2, 1, 1}}, inFirst{{0.5f, 0, 0.5f}, {1, 1, 1}}, inSecond{{5.5f, 0, 0.5f}, {6, 1, 1}};
    zones.update(&outside, nullptr, events);
    CHECK(events.empty());
    zones.update(&inFirst, nullptr, events);
    CHECK(events.size() == 1 && events[0].zone == 0 && events[0].enter && zones.fired(0) == 1 && zones.spent(0));
    events.clear();
    zones.update(&outside, nullptr, events);
    zones.update(&inFirst, nullptr, events);
    CHECK(events.empty() && zones.fired(0) == 1); // once: fires only one time
    zones.update(&inSecond, nullptr, events);
    zones.update(&outside, nullptr, events);
    zones.update(&inSecond, nullptr, events);
    CHECK(events.size() == 3 && events[0].enter && !events[1].enter && events[2].enter && zones.fired(1) == 2);

    // A body falling into a zone for things sets it off.
    auto ground = flat();
    CollisionWorld world(ground);
    DynamicBodies bodies;
    bodies.add(BodySettings{}, {0, 6, 0}, world, index);
    TriggerZones pit;
    pit.add({{{-1, 0, -1}, {1, 0.5f, 1}}, TriggerFilter::Bodies, true}, index);
    events.clear();
    for (int tick = 0; tick < 120; ++tick) {
        bodies.step(world, dt);
        pit.update(&inFirst, &bodies, events);
    }
    CHECK(events.size() == 1 && events[0].enter);
}

void nativeTriggers() {
    if (!World::backendAvailable()) return;
    auto solver = World::create({{0,0,0}});
    RigidBodyDescription sphere;
    sphere.collider = ColliderType::Sphere;
    sphere.radius = 1.f;
    sphere.pose.position = {0,1,0};
    const auto body = solver->add(sphere);
    CHECK(body);
    auto player = CharacterController{}.capsuleAt({4,0,0});
    player.mask = dynamicLayer;
    const auto actor = solver->add(player);
    CHECK(actor);
    TriggerZones sensors;
    std::size_t index;
    CHECK(sensors.add({{{.8f,1.8f,.8f},{1.f,2.f,1.f}}, TriggerFilter::Bodies, false}, index));
    CHECK(sensors.add({{{3.8f,.2f,-.2f},{4.2f,1.6f,.2f}}, TriggerFilter::Player, false}, index));
    CHECK(sensors.add({{{3.8f,.2f,-.2f},{4.2f,1.6f,.2f}}, TriggerFilter::Bodies, false}, index));
    CHECK(sensors.add({{{3.8f,.2f,-.2f},{4.2f,1.6f,.2f}}, TriggerFilter::Any, true}, index));
    std::vector<TriggerEvent> events;
    sensors.updateNative(*solver, events);
    CHECK(events.size() == 2 && events[0].zone == 1 && events[0].enter && events[1].zone == 3);
    CHECK(!sensors.occupied(0) && !sensors.occupied(2)); // AABB corner and player filter
    events.clear();
    sensors.updateNative(*solver, events);
    CHECK(events.empty()); // existing transition-only API remains compatible
    sensors.updateNative(*solver, events, true);
    CHECK(events.size() == 1 && events[0].zone == 1 && events[0].phase == TriggerPhase::Stay && !events[0].enter);
    events.clear();
    CHECK(solver->setPose(*actor, {{6,.9f,0},{}}));
    sensors.updateNative(*solver, events);
    CHECK(events.size() == 1 && events[0].zone == 1 && events[0].phase == TriggerPhase::Exit && !events[0].enter);
    events.clear();
    CHECK(solver->setPose(*actor, player.pose));
    sensors.updateNative(*solver, events);
    CHECK(events.size() == 1 && events[0].zone == 1 && events[0].phase == TriggerPhase::Enter && events[0].enter && sensors.fired(3) == 1);
    events.clear();
    CHECK(solver->setPose(*body, {{.9f,1.9f,.9f},{}}));
    sensors.updateNative(*solver, events);
    CHECK(events.size() == 1 && events[0].zone == 0 && events[0].enter);
    CHECK(solver->count() == 2); // queries are not colliders
}

// A rotated trigger zone is the exact oriented box, not its enclosing AABB:
// a point inside the hull but beside the long thin zone must not fire.
void rotatedTriggers() {
    const Quat yaw = fromAxisAngle(.785398f, {0, 1, 0});
    const OrientedBox box{{0, 1, 0}, {2, 1, .25f}, yaw};
    const Vec3 inside = box.center + yaw * Vec3{1.5f, 0, 0}, beside = box.center + yaw * Vec3{0, 0, 1.f};
    const auto around = [](Vec3 p) { return Aabb{p - Vec3{.1f, .1f, .1f}, p + Vec3{.1f, .1f, .1f}}; };
    const auto hull = box.enclosing();
    CHECK(beside.x > hull.minimum.x && beside.x < hull.maximum.x && beside.z > hull.minimum.z && beside.z < hull.maximum.z);

    TriggerZones zones;
    std::size_t index = 0;
    CHECK(zones.add({Aabb{}, TriggerFilter::Player, false, box}, index) && index == 0);
    CHECK(zones.zone(0).bounds.minimum == hull.minimum && zones.zone(0).bounds.maximum == hull.maximum);
    CHECK(!zones.add({Aabb{}, TriggerFilter::Player, false, OrientedBox{{0, 0, 0}, {0, 1, 1}, yaw}}, index));
    CHECK(overlaps(box, around(inside)) && !overlaps(box, around(beside)));
    CHECK(overlaps(OrientedBox{{0, 1, 0}, {1, 1, 1}, Quat{}}, Aabb{{.5f, 0, 0}, {2, 2, 1}}));
    CHECK(!overlaps(OrientedBox{{0, 1, 0}, {1, 1, 1}, Quat{}}, Aabb{{1, 0, 0}, {2, 2, 1}})); // touching only
    std::vector<TriggerEvent> events;
    const Aabb playerBeside = around(beside), playerInside = around(inside);
    zones.update(&playerBeside, nullptr, events);
    CHECK(events.empty() && !zones.occupied(0));
    zones.update(&playerInside, nullptr, events);
    CHECK(events.size() == 1 && events[0].enter && zones.occupied(0));

    if (!World::backendAvailable()) return;
    auto solver = World::create({{0, 0, 0}});
    RigidBodyDescription ball;
    ball.collider = ColliderType::Sphere;
    ball.radius = .1f;
    ball.pose.position = beside;
    const auto body = solver->add(ball);
    CHECK(body);
    TriggerZones native;
    CHECK(native.add({Aabb{}, TriggerFilter::Bodies, false, box}, index));
    events.clear();
    native.updateNative(*solver, events);
    CHECK(events.empty() && !native.occupied(0));
    CHECK(solver->setPose(*body, {inside, {}}));
    native.updateNative(*solver, events);
    CHECK(events.size() == 1 && events[0].enter && native.occupied(0));
}

void playObjects() {
    using fuhgame::project::PlacedGameObject;
    auto ground = flat();
    CollisionWorld world(ground);
    std::vector<PlacedGameObject> objects(3);
    objects[0].placement = "crate"; objects[0].origin = {2, 3, 4};
    objects[0].body = fuhgame::project::GameBody{};
    objects[1].placement = "ball"; objects[1].origin = {-3, 0, 0};
    objects[1].body = fuhgame::project::GameBody{"ball", {0.6f, 0.6f, 0.6f}, 0.5, 0.5, 0.5};
    objects[2].placement = "goal"; objects[2].origin = {0, 0, -6};
    objects[2].trigger = fuhgame::project::GameTrigger{{2, 2, 2}, true, "Tor!", "player"};
    fuhgame::runtime::PlayObjects play;
    std::string error;
    CHECK(play.build(objects, world, error) && play.bodies().count() == 2 && play.triggers().count() == 1);
    CHECK(play.bodies().usingBullet() == World::backendAvailable());
    CHECK(play.bodies().settings(0).continuousCollision && play.bodies().settings(1).continuousCollision);
    const auto zone = play.triggers().zone(0).bounds;
    CHECK(zone.minimum.y == 0.f && zone.maximum.y == 2.f && zone.minimum.z == -7.f);
    CHECK(!play.triggers().zone(0).oriented); // unrotated zones stay axis-aligned
    {
        // The same zone on a node turned 45 degrees about Y becomes an oriented box.
        std::vector<PlacedGameObject> turned(1);
        turned[0].placement = "gate"; turned[0].origin = {0, 0, -6};
        turned[0].model = toMat4(fromAxisAngle(.785398f, {0, 1, 0}));
        turned[0].trigger = fuhgame::project::GameTrigger{{4, 2, 1}, true, "", "player"};
        CollisionWorld turnedWorld(ground);
        fuhgame::runtime::PlayObjects turnedPlay;
        CHECK(turnedPlay.build(turned, turnedWorld, error) && turnedPlay.triggers().count() == 1);
        const auto& oriented = turnedPlay.triggers().zone(0).oriented;
        CHECK(oriented && std::fabs(oriented->center.y - 1.f) < 1e-4f && std::fabs(oriented->halfExtents.x - 2.f) < 1e-4f);
    }
    CharacterController controller;
    CharacterState player;
    CHECK(controller.spawn(world, -4.5f, 0.f, player) && play.alignPlayer(world, controller, player));
    // Walk east into the ball: it gets kicked along.
    for (std::uint64_t tick = 1; tick <= 60; ++tick) {
        CHECK(play.tickPlayer(world, controller, player, {1, 0}, false, dt, tick));
    }
    CHECK(play.placementOffset("ball").x > 1.f);
    CHECK(std::fabs(play.placementOffset("crate").y + 3.f) < 0.3f); // the crate fell down
    CHECK(play.placementOffset("nothing").x == 0.f);
    CHECK(play.messages().empty());
    // Walk north into the goal zone: one message.
    for (std::uint64_t tick = 61; tick <= 240; ++tick) {
        CHECK(play.tickPlayer(world, controller, player, {0, -1}, false, dt, tick));
    }
    CHECK(play.messages().size() == 1 && play.messages()[0].text == "Tor!" && play.messages()[0].placement == "goal");
}
// A stationary gameplay block is a real solid obstacle in both solvers.
// A native joint uses its actual collider and retains the authored A/B order.
void stationaryConnections() {
    using fuhgame::project::PlacedGameObject;
    using fuhgame::project::GameBody;
    using fuhgame::project::LevelJoint;
    using fuhgame::runtime::PlayObjects;
    auto ground = flat();
    std::string error;
    auto body = [](const std::string& id, Vec3 origin, bool stationary) {
        PlacedGameObject object;
        object.placement = id; object.origin = origin;
        object.body = GameBody{}; object.body->size = {.6f,.6f,.6f};
        object.body->bounce = 0.; object.body->stationary = stationary;
        return object;
    };
    {
        CollisionWorld world(ground);
        const std::vector<PlacedGameObject> objects{body("support", {0,2,0}, true), body("drop", {0,4,0}, false)};
        PlayObjects play;
        CHECK(play.build(objects, world, error));
        CHECK(play.stationaryObjects().size() == 1 && play.bodies().count() == 1);
        CHECK(world.boxes().size()==2 && world.boxes()[0].layer==staticLayer && world.boxes()[1].layer==dynamicLayer);
        for (std::uint64_t t=1; t<=150; ++t) CHECK(play.step(world,dt,{-8,0,0},{},{},t));
        CHECK(std::abs(play.bodies().state(0).center.y-2.9f)<.09f);
        CHECK(play.placementOffset("support") == Vec3{});
    }
    const std::vector<PlacedGameObject> objects{body("anchor", {0,5,0}, true), body("pendulum", {2,5,0}, false),
        body("other-anchor", {-4,5,0}, true), body("held", {-2.5f,5,0}, false)};
    const LevelJoint hinge{"pendulum-link","anchor","pendulum","hinge","z",{},std::array<double,3>{-1,.5,0}};
    const LevelJoint fixed{"fixed-link","held","other-anchor","fixed","z",{},std::array<double,3>{.25,0,0}};
    const LevelJoint invalid{"bad","anchor","other-anchor","fixed","z",{}, {}};
    CHECK(!PlayObjects::validateJoints(objects,{invalid},error));
    CHECK(PlayObjects::validateJoints(objects,{hinge,fixed},error));
    CollisionWorld world(ground);
    PlayObjects play;
    if (!World::backendAvailable()) { CHECK(!play.build(objects,world,error,{hinge,fixed}) && world.boxes().empty()); return; }
    if (!play.build(objects,world,error,{hinge,fixed})) { std::cerr << error << '\n'; CHECK(false); return; }
    const auto& links = play.connections();
    CHECK(links.size()==2 && !links[0].a && links[0].b && links[1].a && !links[1].b);
    if (links.size()!=2 || !links[0].b || !links[1].a) return;
    const auto pivot = PlayObjects::jointPivot(hinge,PlayObjects::bodyCenter(objects[0]),PlayObjects::bodyCenter(objects[1]));
    CHECK(length(pivot-Vec3{0,5.8f,0})<.001f);
    const auto initialPendulum = play.bodies().state(*links[0].b).center;
    const auto initialHeld = play.bodies().state(*links[1].a).center;
    float largestAngle=0.f, lowest=initialPendulum.y;
    for (std::uint64_t t=1; t<=120; ++t) {
        CHECK(play.step(world,dt,{-8,0,0},{},{},t));
        const auto angle=play.bodies().jointState(links[0].handle);
        CHECK(angle.has_value());
        if (angle) largestAngle=std::max(largestAngle,std::abs(angle->angleRadians));
        const auto current=play.bodies().state(*links[0].b).center;
        lowest=std::min(lowest,current.y);
        CHECK(std::abs(length(current-pivot)-length(initialPendulum-pivot))<.15f);
    }
    CHECK(largestAngle>.5f && lowest<initialPendulum.y-.7f);
    CHECK(length(play.bodies().state(*links[1].a).center-initialHeld)<.05f);
    CHECK(play.bodies().jointState(links[1].handle).has_value());
    CHECK(world.boxes()[0].layer==staticLayer && length(world.boxes()[0].bounds.minimum-Vec3{-.3f,5.f,-.3f})<.001f);
}
// The shared Editor/Player tick must carry a rider on an actual servo
// lift, update native trigger occupancy in the same tick, and detach on
// jumping or walking off. The lightweight path stays available separately.
void movingPlatformRuntime() {
    if (!World::backendAvailable()) return;
    using namespace fuhgame::project;
    using fuhgame::runtime::PlayObjects;
    auto terrain = flat();
    CollisionWorld world(terrain);
    std::vector<PlacedGameObject> objects(3);
    objects[0].placement = "rail"; objects[0].origin = {-3,1,0};
    objects[0].body = GameBody{}; objects[0].body->stationary = true;
    objects[1].placement = "deck"; objects[1].origin = {0,1,0};
    objects[1].body = GameBody{}; objects[1].body->size = {3,.2,3}; objects[1].body->bounce = 0;
    objects[2].placement = "arrival"; objects[2].origin = {0,4.1f,0};
    objects[2].trigger = GameTrigger{{2,.2,2},false,"Arrived","player"};
    LevelJoint joint;
    joint.id = "lift"; joint.a = "rail"; joint.b = "deck";
    joint.kind = "slider"; joint.axis = "y"; joint.travelMeters = std::array<double,2>{0,2};
    joint.servo = LevelServo{2,1.5,100,{}};
    PlayObjects play;
    std::string error;
    if (!play.build(objects,world,error,{joint})) { std::cerr << error << '\n'; CHECK(false); return; }
    CharacterController controller;
    CharacterState player{{0,1.202f,0},0,true};
    CHECK(play.alignPlayer(world,controller,player));
    const auto initial = player.feet;
    for (std::uint64_t tick=1;tick<=150;++tick) {
        if (!play.tickPlayer(world,controller,player,{},false,dt,tick)) { CHECK(false); return; }
        CHECK(player.grounded && play.playerSupportPlacement()=="deck");
    }
    const auto displacement = play.placementOffset("deck");
    CHECK(displacement.y>1.95f && std::abs(player.feet.y-initial.y-displacement.y)<.035f);
    CHECK(play.messages().size()==1 && play.messages()[0].placement=="arrival");
    CHECK(play.setJointServo("lift",LevelServo{0,1.5,100,{}},error));
    // Jumping grants no continued carry, even as the deck descends.
    const auto beforeJump = player.feet;
    CHECK(play.tickPlayer(world,controller,player,{},true,dt,151));
    CHECK(!player.grounded && player.feet.y>beforeJump.y+.05f && play.playerSupportPlacement().empty());
    for (std::uint64_t tick=152;tick<=340;++tick)
        if (!play.tickPlayer(world,controller,player,{},false,dt,tick)) { CHECK(false); return; }
    CHECK(player.grounded && std::abs(player.feet.y-initial.y)<.05f);
    // Walk beyond the deck. A later ascent must not drag the player back.
    for (std::uint64_t tick=341;tick<=400;++tick)
        if (!play.tickPlayer(world,controller,player,{1,0},false,dt,tick)) { CHECK(false); return; }
    const auto offDeck = player.feet;
    CHECK(offDeck.x>3 && offDeck.y<.03f && play.playerSupportPlacement().empty());
    CHECK(play.setJointServo("lift",LevelServo{2,1.5,100,{}},error));
    for (std::uint64_t tick=401;tick<=550;++tick)
        if (!play.tickPlayer(world,controller,player,{},false,dt,tick)) { CHECK(false); return; }
    CHECK(length(player.feet-offDeck)<.03f && play.placementOffset("deck").y>1.95f);
}
} // namespace

// Runtime queries (camera boom, door closing) go through the authoritative
// backend: exact native shapes with Bullet, conservative boxes without.
void runtimeQueries() {
    for (bool native : {false, true}) {
        if (native && !World::backendAvailable()) continue;
        auto ground = flat();
        CollisionWorld world(ground);
        DynamicBodies bodies;
        if (native) CHECK(bodies.enableBullet(world));
        BodySettings ball;
        ball.shape = BodyShape::Ball;
        ball.halfExtents = {0.5f, 0.5f, 0.5f};
        std::size_t index = 0;
        CHECK(bodies.add(ball, {0, 0.5f, 0}, world, index));
        for (int i = 0; i < 30; ++i) CHECK(bodies.step(world, dt));
        const Vec3 c = bodies.state(index).center;
        // Through the centre: both backends hit the ball.
        const auto centre = bodies.debugRaycast(world, c + Vec3{-3, 0, 0}, c + Vec3{3, 0, 0}, dynamicLayer);
        CHECK(centre && std::abs(centre->hit.position.x - (c.x - 0.5f)) < 0.05f);
        // Through the box corner, outside the sphere: only the box follower hits.
        const Vec3 corner = c + Vec3{0, 0.45f, 0.45f};
        const auto edge = bodies.debugRaycast(world, corner + Vec3{-3, 0, 0}, corner + Vec3{3, 0, 0}, dynamicLayer);
        CHECK(edge.has_value() == !native);
        // Occupancy: the ball blocks a doorway box around it, not one beside it.
        CHECK(bodies.occupied(world, {c - Vec3{0.3f, 0.3f, 0.3f}, c + Vec3{0.3f, 0.3f, 0.3f}}, dynamicLayer));
        CHECK(!bodies.occupied(world, {c + Vec3{2, -0.5f, -0.5f}, c + Vec3{3, 0.5f, 0.5f}}, dynamicLayer));
        CHECK(!bodies.occupied(world, {c - Vec3{0.3f, 0.3f, 0.3f}, c + Vec3{0.3f, 0.3f, 0.3f}}, staticLayer));
        CHECK(!bodies.occupied(world, {c, c}, dynamicLayer)); // empty box
    }
}

// Editor rotation reaches the colliders: rotated anchors are exact oriented
// boxes in the native mirror, rotated bodies start rotated, offsets turn along.
void rotatedPlacements() {
    using fuhgame::project::PlacedGameObject;
    using fuhgame::runtime::PlayObjects;
    const Quat yaw45 = fromAxisAngle(kPi * .25f, {0, 1, 0});
    const auto same = [](Quat a, Quat b) { return std::abs(std::abs(a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w) - 1.f) < 1e-5f; };
    // Oriented static boxes: enclosing CPU bounds, validation, reset on move.
    {
        const auto plain = orientedStaticBox({{0, 1, 0}, {1, 1, 1}, Quat{}});
        CHECK(!plain.oriented && plain.bounds.minimum == Vec3(-1, 0, -1) && plain.bounds.maximum == Vec3(1, 2, 1));
        const auto turned = orientedStaticBox({{0, .5f, 0}, {2, .5f, .5f}, yaw45});
        CHECK(turned.oriented && std::abs(turned.bounds.maximum.x - 2.5f * std::sqrt(.5f)) < 1e-4f);
        auto ground = flat();
        CollisionWorld world(ground);
        auto tooSmall = turned;
        tooSmall.bounds.maximum.x -= .5f;
        CHECK(!world.addBox(tooSmall) && world.addBox(turned) && world.boxes()[0].oriented);
        CHECK(world.setBoxBounds(0, turned.bounds) && !world.boxes()[0].oriented);
    }
    // Rotation from a scaled node; degenerate nodes keep the identity.
    PlacedGameObject probe;
    probe.model = translate({1, 2, 3}) * toMat4(yaw45) * scale({2, 3, 4});
    const Quat q = PlayObjects::bodyOrientation(probe);
    CHECK(same(q, yaw45));
    probe.model = scale({0, 1, 1});
    CHECK(PlayObjects::bodyOrientation(probe).w == 1.f);
    // The collider offset turns with the node about its bottom-centre origin.
    PlacedGameObject offset;
    offset.origin = {5, 0, 5};
    offset.model = translate(offset.origin) * toMat4(fromAxisAngle(kPi * .5f, {0, 1, 0}));
    offset.body = fuhgame::project::GameBody{};
    offset.body->colliderOffset = {1, 0, 0};
    const Vec4 expected = offset.model * Vec4{1, .5f, 0, 1};
    CHECK(length(PlayObjects::bodyCenter(offset) - Vec3{expected.x, expected.y, expected.z}) < 1e-5f);

    auto ground = flat();
    CollisionWorld world(ground);
    std::vector<PlacedGameObject> objects(2);
    objects[0].placement = "beam"; objects[0].model = toMat4(yaw45);
    objects[0].body = fuhgame::project::GameBody{"box", {4, 1, 1}};
    objects[0].body->stationary = true;
    objects[1].placement = "crate"; objects[1].origin = {8, 0, 0};
    objects[1].model = translate(objects[1].origin) * toMat4(yaw45);
    objects[1].body = fuhgame::project::GameBody{};
    PlayObjects play;
    std::string error;
    CHECK(play.build(objects, world, error));
    const bool native = play.bodies().usingBullet();
    CHECK(world.boxes()[0].oriented.has_value());
    // A dynamic body starts rotated in the native solver only.
    CHECK(same(play.bodies().state(0).orientation, yaw45) == native);
    // Queries read the mirror synchronized by the first fixed tick.
    CHECK(play.step(world, dt, {20, 0, 20}, CharacterSettings{}, {0, 0}, 1));
    // Centre of the beam: both backends. Corner of its enclosing box: only the CPU box.
    const auto centre = play.raycast(world, {0, 3, 0}, {0, -1, 0}, staticLayer);
    CHECK(centre && std::abs(centre->position.y - 1.f) < 1e-3f);
    const auto corner = play.raycast(world, {1.7f, 3, 1.7f}, {1.7f, -1, 1.7f}, staticLayer);
    CHECK(corner.has_value() == !native);
}

// P4.6 authoring check: overlaps (not for anchors among themselves or joined
// pairs), extreme mass ratios across joints, and small bodies without CCD.
void physicsCheck() {
    using fuhgame::project::PlacedGameObject;
    using fuhgame::runtime::PlayObjects;
    std::vector<PlacedGameObject> objects(5);
    const auto body = [&](std::size_t i, const char* id, Vec3 origin, Vec3 size, double mass, bool stationary) {
        objects[i].placement = id; objects[i].origin = origin; objects[i].model = translate(origin);
        objects[i].body = fuhgame::project::GameBody{"box", size, mass};
        objects[i].body->stationary = stationary;
    };
    body(0, "a", {0, 0, 0}, {1, 1, 1}, 1, false);
    body(1, "b", {.5f, 0, 0}, {1, 1, 1}, 1, false);     // overlaps a
    body(2, "wall", {.5f, 0, 0}, {1, 1, 1}, 1, true);   // overlaps a and b
    body(3, "post", {.5f, .2f, 0}, {1, 1, 1}, 1, true); // anchor vs anchor: fine
    body(4, "pebble", {9, 0, 0}, {.12f, .12f, .12f}, 1000, false);
    objects[4].body->continuousCollision = false;
    const auto has = [](const std::vector<fuhgame::runtime::PhysicsIssue>& issues, const char* code,
                        const char* x, const char* y) {
        return std::any_of(issues.begin(), issues.end(), [&](const auto& issue) {
            return issue.code == code && std::find(issue.placements.begin(), issue.placements.end(), x) != issue.placements.end() &&
                (!y || std::find(issue.placements.begin(), issue.placements.end(), y) != issue.placements.end()); });
    };
    auto issues = PlayObjects::check(objects, {});
    CHECK(has(issues, "start_overlap", "a", "b") && has(issues, "start_overlap", "a", "wall"));
    CHECK(!has(issues, "start_overlap", "wall", "post") && has(issues, "tunneling_risk", "pebble", nullptr));
    fuhgame::project::LevelJoint joint;
    joint.id = "link"; joint.a = "a"; joint.b = "pebble"; joint.kind = "hinge";
    issues = PlayObjects::check(objects, {joint});
    CHECK(has(issues, "mass_ratio", "a", "pebble") && issues.back().joint == "link");
    joint.b = "b";
    issues = PlayObjects::check(objects, {joint});
    CHECK(!has(issues, "start_overlap", "a", "b") && has(issues, "start_overlap", "b", "wall"));
    CHECK(PlayObjects::check(objects, {}, 1).size() == 1);
    // Resting contact (touching faces) is not an overlap.
    objects.resize(2);
    body(1, "b", {1, 0, 0}, {1, 1, 1}, 1, false);
    CHECK(PlayObjects::check(objects, {}).empty());
}

int main() {
    contactMaterials();
    colliderShapes();
    fallsAndRests();
    bouncesAndStacks();
    wallsAndPushes();
    deterministic();
    bulletRuntime();
    fastRuntimeBody();
    triggers();
    rotatedTriggers();
    nativeTriggers();
    playObjects();
    stationaryConnections();
    movingPlatformRuntime();
    runtimeQueries();
    rotatedPlacements();
    physicsCheck();
    if (errors) { std::cerr << errors << " dynamic body check(s) failed\n"; return 1; }
    std::cout << "Dynamic bodies, trigger zones and play objects passed\n";
    return 0;
}
