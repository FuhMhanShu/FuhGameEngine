#include <fuhgame/physics/world.hpp>
#include <fuhgame/physics/static_world_bridge.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace fuhgame::physics;
using namespace fuhgl::math;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __FILE__ << ':' << __LINE__ << ": " #condition "\n"; std::exit(1); } } while(false)

namespace {
constexpr float tick = 1.f / 60.f;
bool near(float a, float b, float tolerance = 0.02f) { return std::abs(a-b) <= tolerance; }
BodyHandle add(World& world, const RigidBodyDescription& description) {
    auto handle = world.add(description);
    CHECK(handle);
    return *handle;
}
void run(World& world, int ticks) {
    for (int i=0; i<ticks; ++i) CHECK(world.step(tick));
}
void validation() {
    WorldSettings invalid;
    invalid.gravity.y = std::numeric_limits<float>::quiet_NaN();
    CHECK(!World::create(invalid));
    CHECK(!World::backendAvailable(static_cast<WorldBackend>(99)));
    RigidBodyDescription description;
    CHECK(description.valid());
    description.continuousCollision = true;
    CHECK(description.valid());
    description.motion = MotionType::Static;
    CHECK(!description.valid());
    description.motion = MotionType::Kinematic;
    CHECK(!description.valid());
    description = {};
    description.pose.orientation = {0,0,0,0};
    CHECK(!description.valid());
    description = {};
    description.mass = 0;
    CHECK(!description.valid());
    description.motion = MotionType::Static;
    CHECK(description.valid());
    description.collider = ColliderType::Cylinder;
    description.halfExtents.x = 2;
    CHECK(!description.valid());
    description.halfExtents.z = 2;
    CHECK(description.valid());
    StaticMeshDescription mesh;
    CHECK(!mesh.valid());
    mesh.triangles.push_back({Vec3{0,0,0},Vec3{1,0,0},Vec3{0,0,1}});
    CHECK(mesh.valid());
    mesh.triangles[0][2] = mesh.triangles[0][1];
    CHECK(!mesh.valid()); // degenerate
    HeightfieldDescription field;
    field.width = field.depth = 2;
    field.sizeX = field.sizeZ = 4;
    field.heights = {0,0,0,2};
    CHECK(field.valid());
    field.width = std::numeric_limits<std::size_t>::max();
    CHECK(!field.valid());
    field.width = 2;
    field.heights[0] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!field.valid());
}
void fallingAndRotation() {
    auto world = World::create();
    CHECK(world && world->backend() == WorldBackend::Bullet);
    RigidBodyDescription floor;
    floor.motion = MotionType::Static;
    floor.pose.position = {0,-.5f,0};
    floor.halfExtents = {20,.5f,20};
    floor.layer = staticLayer;
    const auto floorId = add(*world, floor);
    RigidBodyDescription cube;
    cube.pose.position = {0,5,0};
    const auto cubeId = add(*world, cube);
    run(*world, 240);
    const auto state = world->state(cubeId);
    CHECK(state && near(state->pose.position.y,.5f,.03f));
    CHECK(state->sleeping);
    CHECK(!world->applyImpulse(floorId,{0,20,0}));
    CHECK(world->applyImpulse(cubeId,{0,5,0}));
    CHECK(world->applyTorqueImpulse(cubeId,{0,0,1}));
    run(*world, 12);
    const auto airborne = world->state(cubeId);
    CHECK(airborne && airborne->pose.position.y > 1.f && !airborne->sleeping);
    CHECK(std::abs(airborne->pose.orientation.z) > .05f);
    CHECK(std::abs(airborne->angularVelocity.z) > .05f);
    CHECK(!world->step(0) && !world->step(.5f) && !world->step(std::numeric_limits<float>::quiet_NaN()));
}
void filtersAndHandles() {
    auto world = World::create({{0,0,0}});
    auto other = World::create();
    CHECK(world && other);
    RigidBodyDescription object;
    object.motion = MotionType::Static;
    object.layer = staticLayer;
    auto first = add(*world, object);
    object.pose.position = {0,3,0};
    object.layer = dynamicLayer;
    auto second = add(*world, object);
    auto foreign = add(*other, object);
    CHECK(first != foreign && !world->state(foreign) && !world->remove(foreign));
    const auto closeHit = world->raycast({0,6,0},{0,-2,0});
    CHECK(closeHit && closeHit->body == second && near(closeHit->position.y,3.5f)
        && closeHit->normal.y > .9f);
    const auto floorHit = world->raycast({0,6,0},{0,-2,0},staticLayer);
    CHECK(floorHit && floorHit->body == first);
    CHECK(!world->raycast({0,6,0},{0,-2,0},0));
    CHECK(world->setPose(first,{{10,0,0},{}}));
    CHECK(!world->raycast({0,6,0},{0,-2,0},staticLayer));
    CHECK(world->remove(second) && !world->remove(second) && !world->state(second)
        && !world->setPose(second,{}) && world->count()==1);
    auto replacement = add(*world, object);
    CHECK(replacement != second && !world->state(second));
    object.pose.position = {0,6,0};
    object.layer=0x80000000u;
    object.mask=staticLayer;
    auto highBit = add(*world, object);
    CHECK(!world->raycast({0,9,0},{0,5,0},object.layer,dynamicLayer));
    auto hit = world->raycast({0,9,0},{0,5,0},object.layer,staticLayer);
    CHECK(hit && hit->body == highBit);
    object.radius = std::numeric_limits<float>::infinity();
    object.collider = ColliderType::Sphere;
    CHECK(!world->add(object));
}
// Compare identical high-speed bodies with and without native CCD. A single
// tick crosses the whole 4 cm wall plus the collider diameter in discrete mode.
void continuousCollision() {
    const auto wallRun = [](ColliderType collider, bool continuous, bool filtered = false, float size = .2f) {
        auto world = World::create({{0,0,0}});
        CHECK(world);
        RigidBodyDescription wall;
        wall.motion = MotionType::Static;
        wall.layer = staticLayer;
        wall.halfExtents = {.02f, 3, 3};
        add(*world, wall);
        RigidBodyDescription projectile;
        projectile.collider = collider;
        projectile.radius = size;
        projectile.height = size * 2.f;
        projectile.halfExtents = {size, size*2.f, size};
        projectile.pose.position = {-3,0,0};
        projectile.continuousCollision = continuous;
        projectile.mask = filtered ? dynamicLayer : allLayers;
        const auto id = add(*world, projectile);
        CHECK(world->setVelocity(id,{360,0,0},{}));
        run(*world,1);
        const auto first = world->state(id);
        CHECK(first);
        if (continuous && !filtered) {
            CHECK(first->pose.position.x < 0.f && first->pose.position.x > -1.f);
            run(*world,20);
            CHECK(world->state(id)->pose.position.x < 0.f);
        } else CHECK(first->pose.position.x > 2.9f);
        return first->pose.position.x;
    };
    for (auto shape : {ColliderType::Sphere, ColliderType::Box, ColliderType::Capsule, ColliderType::Cylinder}) {
        CHECK(wallRun(shape,true) == wallRun(shape,true)); // stable within the same build
        CHECK(wallRun(shape,false) > 2.9f);
    }
    CHECK(wallRun(ColliderType::Sphere,true,true) > 2.9f); // collision masks respected
    CHECK(wallRun(ColliderType::Sphere,true,false,.05f) < 0.f); // smallest gameplay ball

    // Concave static geometry uses the same native CCD path as a primitive.
    for (const bool mesh : {false,true}) {
        auto world = World::create({{0,0,0}});
        CHECK(world);
        if (mesh) {
            StaticMeshDescription surface;
            surface.triangles = {{{{-4,0,-4},{-4,0,4},{4,0,4}}}, {{{-4,0,-4},{4,0,4},{4,0,-4}}}};
            CHECK(world->addStaticMesh(surface));
        } else {
            HeightfieldDescription field;
            field.width = field.depth = 2;
            field.sizeX = field.sizeZ = 8;
            field.heights = {0,0,0,0};
            CHECK(world->addHeightfield(field));
        }
        RigidBodyDescription projectile;
        projectile.collider = ColliderType::Sphere;
        projectile.radius = .2f;
        projectile.pose.position = {.5f,3,0};
        projectile.continuousCollision = true;
        auto id = add(*world,projectile);
        CHECK(world->setVelocity(id,{0,-360,0},{}));
        run(*world,1);
        CHECK(world->state(id)->pose.position.y > 0.f && world->state(id)->pose.position.y < .5f);
        run(*world,20);
        CHECK(world->state(id)->pose.position.y > 0.f);
        // Explicit teleport remains a teleport, not a velocity-driven sweep.
        CHECK(world->setPose(id,{{0,-3,0},{}}));
        CHECK(world->state(id)->pose.position.y == -3.f);
    }
}
void convexQueries() {
    auto world = World::create({{0,0,0}});
    CHECK(world);
    RigidBodyDescription sphere;
    sphere.collider = ColliderType::Sphere;
    sphere.radius = 1.f;
    sphere.pose.position = {0, 0, 0};
    const auto ball = add(*world, sphere);
    RigidBodyDescription query;
    query.motion = MotionType::Static;
    query.halfExtents = {.05f, .05f, .05f};
    query.pose.position = {.9f, .9f, .9f};
    query.mask = dynamicLayer;
    CHECK(world->overlap(query).empty()); // inside sphere AABB, outside real sphere
    query.pose.position = {.5f, .5f, .5f};
    CHECK(world->overlap(query) == std::vector<BodyHandle>{ball});
    CHECK(world->overlap(query, ball).empty());
    query.mask = staticLayer;
    CHECK(world->overlap(query).empty());
    // A very thin native wall cannot be skipped by a long capsule cast.
    RigidBodyDescription wall;
    wall.motion = MotionType::Static;
    wall.layer = staticLayer;
    wall.halfExtents = {.02f, 3.f, 3.f};
    wall.pose.position = {4, 0, 0};
    const auto barrier = add(*world, wall);
    query.collider = ColliderType::Capsule;
    query.radius = .35f;
    query.height = 1.1f;
    query.pose.position = {2, 0, 0};
    const auto hit = world->sweep(query, {8, 0, 0});
    CHECK(hit && hit->body == barrier && near(hit->fraction, (4.f - .02f - .35f - 2.f) / 6.f, .02f));
    CHECK(hit->normal.x < -.9f && !world->sweep(query, {8, 0, 0}, barrier));
    CHECK(world->count() == 2 && world->state(ball)->pose.position == sphere.pose.position);
    RigidBodyDescription rotated;
    rotated.pose.position = {10,0,0};
    rotated.pose.orientation = fromAxisAngle(kPi*.25f,{0,1,0});
    rotated.halfExtents = {.8f,.5f,.15f};
    const auto crate = add(*world, rotated);
    query = {};
    query.halfExtents = {.05f,.05f,.05f};
    query.pose.position = {10.5f,0,.5f};
    query.mask = dynamicLayer;
    CHECK(world->overlap(query).empty()); // within the crate's AABB, outside its rotated shape
    query.pose.position = {10,0,0};
    CHECK(world->overlap(query) == std::vector<BodyHandle>{crate});
    query.collider = ColliderType::Capsule;

    query.radius = -1.f;
    CHECK(!world->sweep(query, {8, 0, 0}) && world->overlap(query).empty());
}
void otherShapesAndKinematics() {
    auto world = World::create({{0,0,0}});
    CHECK(world);
    RigidBodyDescription object;
    object.motion=MotionType::Kinematic;
    object.collider=ColliderType::Capsule;
    auto handle=add(*world,object);
    CHECK(world->setKinematicTarget(handle,{{1,2,3},fromAxisAngle(.5f,{1,0,0})}));
    run(*world,1);
    auto state=world->state(handle);
    CHECK(state && near(state->pose.position.x,1) && near(state->pose.position.y,2)
        && near(state->pose.position.z,3));
    CHECK(!world->applyForce(handle,{1,0,0}));
    object = {};
    object.collider=ColliderType::Cylinder;
    object.pose.position={10,0,0};
    object.mass=2;
    auto cylinder=add(*world,object);
    CHECK(!world->setKinematicTarget(cylinder,{}));
    CHECK(world->applyImpulse(cylinder,{4,0,0}));
    CHECK(near(world->state(cylinder)->linearVelocity.x,2,.002f));
    CHECK(world->setVelocity(cylinder,{0,0,0},{0,0,0}));
    CHECK(world->applyForce(cylinder,{120,0,0}) && world->applyTorque(cylinder,{0,5,0}));
    run(*world,1);
    CHECK(near(world->state(cylinder)->linearVelocity.x,1,.002f));
    CHECK(world->state(cylinder)->angularVelocity.y>0);
    run(*world,1);
    CHECK(near(world->state(cylinder)->linearVelocity.x,1,.002f)); // force consumed
    object.collider=ColliderType::Sphere;
    object.pose.position={-10,0,0};
    auto sphere=add(*world,object);
    auto sphereHit = world->raycast({-10,4,0},{-10,-4,0});
    CHECK(sphereHit && sphereHit->body==sphere);
}
void removalWakesSleepingBodies() {
    auto world = World::create();
    CHECK(world);
    RigidBodyDescription floor;
    floor.motion = MotionType::Static;
    floor.pose.position = {0,-.5f,0};
    floor.halfExtents = {5,.5f,5};
    auto support = add(*world,floor);
    RigidBodyDescription cube;
    cube.pose.position = {0,2,0};
    auto body = add(*world,cube);
    run(*world,240);
    CHECK(world->state(body)->sleeping);
    CHECK(world->remove(support));
    run(*world,30);
    CHECK(world->state(body)->pose.position.y<0);
}
void complexStaticShapes() {
    auto world = World::create();
    CHECK(world);
    BodyHandle fieldHandle;
    {
        HeightfieldDescription field;
        field.width = 3;
        field.depth = 2;
        field.sizeX = 8; field.sizeZ = 4;
        field.centerX = 10; field.centerZ = -2;
        field.heights = {-2,-2,-2,-2,2,-2};
        field.mask = staticLayer | dynamicLayer;
        const auto created = world->addHeightfield(field);
        CHECK(created);
        fieldHandle = *created;
        field.heights.assign(6,999); // solver owns the original samples
    }
    // At local grid coordinate (.75,.25), diagonal 00->11 gives Y=-1
    // rather than the Y=-2 of the opposite diagonal or bilinear -1.25.
    const auto hit = world->raycast({9,6,-3},{9,-8,-3},terrainLayer);
    CHECK(hit && hit->body == fieldHandle && near(hit->position.y,-1.f,.005f));
    CHECK(!world->raycast({5,6,-3},{5,-8,-3},terrainLayer));
    CHECK(!world->raycast({9,6,-3},{9,-8,-3},terrainLayer,0x80000000u));
    BodyHandle meshHandle;
    {
        StaticMeshDescription mesh;
        mesh.triangles = {{{Vec3{-2,2,-2},Vec3{-2,2,2},Vec3{2,2,2}}}};
        mesh.layer = 0x80000000u;
        const auto created = world->addStaticMesh(mesh);
        CHECK(created);
        meshHandle = *created;
        CHECK(!world->applyImpulse(meshHandle,{0,10,0}));
    }
    auto meshHit = world->raycast({-1,6,1},{-1,0,1},0x80000000u);
    CHECK(meshHit && meshHit->body == meshHandle && near(meshHit->position.y,2.f));
    CHECK(!world->raycast({1,6,-1},{1,0,-1},0x80000000u)); // outside triangle, inside its AABB
    RigidBodyDescription sphere;
    sphere.collider = ColliderType::Sphere;
    sphere.pose.position = {-1,5,1};
    auto ball = add(*world,sphere);
    run(*world,240);
    CHECK(near(world->state(ball)->pose.position.y,2.5f,.06f));
    CHECK(world->remove(meshHandle));
    run(*world,60);
    CHECK(world->state(ball)->pose.position.y < 1.f);
}
void streamedStaticBridge() {
    fuhglgraphics::procedural::GeneratedWorld terrain;
    terrain.gridW = 11; terrain.gridH = 7;
    terrain.sizeX = 20; terrain.sizeZ = 12;
    terrain.heightScale = 4;
    terrain.heightmap.assign(77,.25f); // flat, world Y=1
    CollisionWorld collision(terrain);
    CHECK(collision.configureChunks(2));
    CHECK(collision.addBox({{{-5,1,-1},{-3,3,1}},staticLayer}));
    CHECK(collision.addBox({{{6,1,-1},{7,3,1}},dynamicLayer})); // pre-existing body follower
    auto world = World::create();
    CHECK(world);
    const auto loadChunk = [&](float height) {
        TriangleBvh chunk;
        CHECK(chunk.build({{{-2,height,-2},{-2,height,2},{2,height,2},staticLayer},
                           {{-2,height,-2},{2,height,2},{2,height,-2},staticLayer},
                           {{3,4,0},{3,4,2},{5,4,2},8u}}));
        CHECK(collision.activateChunk({0,0},std::move(chunk)));
    };
    loadChunk(3.f);
    const auto down = [&](float x, float z, LayerMask mask = allLayers) {
        return world->raycast({x,10,z},{x,-2,z},mask);
    };
    {
        StaticWorldBridge bridge(*world,collision);
        CHECK(bridge.synchronize() && world->count()==4);
        const auto originalTerrain = down(0,0,terrainLayer);
        const auto originalMesh = down(0,0,staticLayer);
        const auto originalDoor = down(-4,0,staticLayer);
        CHECK(originalTerrain && near(originalTerrain->position.y,1.f));
        CHECK(originalMesh && near(originalMesh->position.y,3.f));
        CHECK(originalDoor && near(originalDoor->position.y,3.f));
        CHECK(!down(6.5f,0,dynamicLayer));
        CHECK(down(3.5f,1.5f,8u) && !down(3.5f,1.5f,staticLayer));
        CHECK(bridge.synchronize() && world->count()==4);
        CHECK(down(0,0,staticLayer)->body==originalMesh->body);
        // A door changes its layer to zero when opened.
        CHECK(collision.setBoxLayer(0,0) && bridge.synchronize());
        CHECK(!down(-4,0,staticLayer));
        CHECK(collision.setBoxLayer(0,staticLayer) && bridge.synchronize());
        CHECK(down(-4,0,staticLayer)->body!=originalDoor->body);
        // A failed sync rolls back a successfully created replacement, not
        // just the invalid collider itself.
        const auto reopenedDoor = down(-4,0,staticLayer)->body;
        CHECK(collision.setBoxBounds(0,{{-7,1,-1},{-5,3,1}}));
        CHECK(collision.addBox({{{-5,1,-1},{-4.9999f,3,1}},staticLayer}));
        CHECK(!bridge.synchronize() && world->count()==4 && down(-4,0,staticLayer));
        CHECK(down(-4,0,staticLayer)->body==reopenedDoor && !down(-6,0,staticLayer));
        CHECK(collision.setBoxLayer(2,0));
        CHECK(collision.setBoxBounds(0,{{-5,1,-1},{-3,3,1}}));
        CHECK(bridge.synchronize());
        // Reload the same coordinate between ticks: a new revision replaces
        // its old geometry, rather than assuming a coordinate is immutable.
        CHECK(collision.deactivateChunk({0,0}));
        loadChunk(4.f);
        CHECK(bridge.synchronize());
        CHECK(down(0,0,staticLayer)->body!=originalMesh->body);
        CHECK(near(down(0,0,staticLayer)->position.y,4.f));
        RigidBodyDescription ball;
        ball.collider = ColliderType::Sphere;
        ball.pose.position = {0,6,0};
        const auto body = add(*world,ball);
        run(*world,240);
        CHECK(near(world->state(body)->pose.position.y,4.5f,.07f));
        CHECK(collision.deactivateChunk({0,0}) && bridge.synchronize());
        CHECK(!down(0,0,staticLayer));
        CHECK(down(0,0,terrainLayer)->body==originalTerrain->body);
        run(*world,240);
        CHECK(near(world->state(body)->pose.position.y,1.5f,.07f));
        CHECK(world->remove(body));
    }
    CHECK(world->count()==0); // bridge releases all its bodies
}
RigidBodyState repeatedRun() {
    auto world=World::create();
    CHECK(world);
    RigidBodyDescription body;
    body.pose.position={0,10,0};
    auto handle=add(*world,body);
    CHECK(world->applyTorqueImpulse(handle,{1,2,3}));
    run(*world,30);
    return *world->state(handle);
}
} // namespace

int main() {
    validation();
#ifdef EXPECT_BULLET
    CHECK(World::backendAvailable());
    fallingAndRotation();
    filtersAndHandles();
    convexQueries();
    continuousCollision();
    otherShapesAndKinematics();
    removalWakesSleepingBodies();
    complexStaticShapes();
    streamedStaticBridge();
    const auto first=repeatedRun(), second=repeatedRun();
    CHECK(first.pose.position == second.pose.position && first.pose.orientation == second.pose.orientation
        && first.angularVelocity == second.angularVelocity);
#else
    CHECK(!World::backendAvailable() && !World::create());
#endif
    std::cout << "Physics world contract passed\n";
}
