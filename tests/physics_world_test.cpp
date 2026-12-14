#include <fuhgame/physics/world.hpp>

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
    otherShapesAndKinematics();
    removalWakesSleepingBodies();
    const auto first=repeatedRun(), second=repeatedRun();
    CHECK(first.pose.position == second.pose.position && first.pose.orientation == second.pose.orientation
        && first.angularVelocity == second.angularVelocity);
#else
    CHECK(!World::backendAvailable() && !World::create());
#endif
    std::cout << "Physics world contract passed\n";
}
