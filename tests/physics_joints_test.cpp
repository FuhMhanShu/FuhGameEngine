#include <fuhgame/physics/world.hpp>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace fuhgame::physics;
using namespace fuhgl::math;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __FILE__ << ':' << __LINE__ << ": " #condition "\n"; std::exit(1); } } while(false)

namespace {
BodyHandle add(World& world, MotionType motion, Vec3 position) {
    RigidBodyDescription body;
    body.motion = motion;
    body.pose.position = position;
    body.halfExtents = {.25f,.25f,.25f};
    const auto handle = world.add(body);
    CHECK(handle);
    return *handle;
}
void run(World& world, int ticks) {
    for (int i=0; i<ticks; ++i) CHECK(world.step(1.f/60.f));
}
void validation() {
    JointDescription joint;
    CHECK(!joint.valid());
    joint.a = {123}; joint.b = {456};
    CHECK(joint.valid());
    joint.hingeLimits = HingeLimits{-.2f,.2f};
    CHECK(!joint.valid());
    joint.type = JointType::Hinge;
    CHECK(joint.valid());
    joint.hingeLimits = HingeLimits{.2f,.3f};
    CHECK(!joint.valid());
    joint.hingeLimits = HingeLimits{-.3f,std::numeric_limits<float>::quiet_NaN()};
    CHECK(!joint.valid());
    joint.hingeLimits.reset();
    joint.worldFrame.orientation = {0,0,0,0};
    CHECK(!joint.valid());
    joint.worldFrame.orientation = {};
    joint.motor = HingeMotor{1.f,100.f};
    CHECK(joint.valid());
    joint.type = JointType::Fixed;
    CHECK(!joint.valid());
    joint.type = JointType::Hinge;
    joint.motor = HingeMotor{std::numeric_limits<float>::quiet_NaN(),100.f};
    CHECK(!joint.valid());
    joint.motor = HingeMotor{1.f,0.f}; CHECK(!joint.valid());
    joint.motor = HingeMotor{7.f,100.f}; CHECK(!joint.valid());
    joint.motor.reset();
    joint.b = joint.a;
    CHECK(!joint.valid());
}
void fixedAndLifetime() {
    auto world = World::create();
    auto other = World::create();
    CHECK(world && other);
    const auto anchor = add(*world, MotionType::Static, {0,5,0});
    const auto body = add(*world, MotionType::Dynamic, {1,5,0});
    const auto staticB = add(*world, MotionType::Static, {-1,5,0});
    const auto foreign = add(*other, MotionType::Dynamic, {1,5,0});
    JointDescription joint;
    joint.a = anchor; joint.b = foreign;
    CHECK(!world->addJoint(joint));
    joint.b = staticB;
    CHECK(!world->addJoint(joint));
    joint.b = body;
    joint.worldFrame.position = {0,5,0};
    const auto fixed = world->addJoint(joint);
    CHECK(fixed && other->jointCount()==0 && !other->removeJoint(*fixed));
    CHECK(world->applyImpulse(body,{0,0,5}) && world->applyTorqueImpulse(body,{1,2,3}));
    run(*world, 120);
    const auto state = world->state(body);
    CHECK(state && length(state->pose.position-Vec3{1,5,0}) < .03f);
    CHECK(std::abs(state->pose.orientation.w) > .999f);
    CHECK(world->jointState(*fixed)->angleRadians == 0.f);
    CHECK(world->removeJoint(*fixed) && !world->removeJoint(*fixed));
    CHECK(!world->jointState(*fixed) && world->jointCount() == 0);
    run(*world, 30);
    CHECK(world->state(body)->pose.position.y < 4);
    joint.worldFrame.position = world->state(body)->pose.position;
    const auto replacement = world->addJoint(joint);
    CHECK(replacement && *replacement != *fixed);
    const auto secondBody = add(*world, MotionType::Dynamic, {3,5,0});
    joint.b = secondBody;
    const auto second = world->addJoint(joint);
    CHECK(second && world->jointCount() == 2);
    CHECK(world->remove(anchor) && world->jointCount() == 0);
    CHECK(!world->jointState(*replacement) && !world->jointState(*second));
    run(*world, 10);
}
void collisionPolicy() {
    // The overlap is real, not a raycast: only contact generation between
    // linked bodies is suppressed; removing the joint restores it.
    for (bool collide : {false,true}) {
        auto world = World::create({{0,0,0}});
        CHECK(world);
        const auto a = add(*world, MotionType::Dynamic, {0,0,0});
        const auto b = add(*world, MotionType::Dynamic, {.4f,0,0});
        JointDescription description;
        description.a = a; description.b = b;
        description.worldFrame.position = {.2f,0,0};
        description.collideConnected = collide;
        const auto joint = world->addJoint(description);
        CHECK(joint);
        run(*world, 1);
        CHECK(world->contacts().empty() != collide);
        CHECK(world->removeJoint(*joint));
        if (!collide) {
            run(*world, 1);
            CHECK(!world->contacts().empty());
        }
    }
}
void hinge(bool limited) {
    auto world = World::create({{0,0,0}});
    CHECK(world);
    const auto anchor = add(*world, MotionType::Static, {0,0,0});
    const auto arm = add(*world, MotionType::Dynamic, {1,0,0});
    JointDescription description;
    description.type = JointType::Hinge;
    description.a = anchor; description.b = arm;
    if (limited) description.hingeLimits = HingeLimits{-.25f,.45f};
    const auto joint = world->addJoint(description);
    CHECK(joint && std::abs(world->jointState(*joint)->angleRadians) < .001f);
    CHECK(world->applyTorqueImpulse(arm,{0,0,.9f}));
    run(*world, 60);
    const auto state = world->state(arm);
    const auto angle = world->jointState(*joint)->angleRadians;
    CHECK(state && std::abs(length(state->pose.position)-1.f) < .04f);
    CHECK(std::abs(state->pose.position.z) < .005f);
    if (limited) CHECK(angle >= -.28f && angle <= .48f && angle > .1f);
    else CHECK(std::abs(angle) > .5f);
    CHECK(std::abs(state->pose.position.y-std::sin(angle)) < .04f);
    CHECK(world->remove(arm) && world->jointCount() == 0);
}
/// The exact solver motor must follow the documented sign for either endpoint
/// ordering, respect hard hinge limits, and preserve its reference on reversal.
void motorDirection(bool staticFirst) {
    auto world = World::create({{0,0,0}});
    CHECK(world);
    const auto anchor = add(*world, MotionType::Static, {0,0,0});
    const auto arm = add(*world, MotionType::Dynamic, {1,0,0});
    JointDescription description;
    description.type = JointType::Hinge;
    description.a = staticFirst ? anchor : arm;
    description.b = staticFirst ? arm : anchor;
    description.hingeLimits = HingeLimits{-.8f,.8f};
    description.motor = HingeMotor{1.f,100.f};
    const auto joint = world->addJoint(description);
    CHECK(joint && world->jointState(*joint)->motor.has_value());
    run(*world, 20);
    const auto moving = world->jointState(*joint);
    CHECK(moving && moving->angleRadians > .2f && moving->angleRadians < .45f);
    CHECK(std::abs(moving->radiansPerSecond-1.f)<.08f);
    CHECK(std::abs(world->state(arm)->pose.position.y-(staticFirst ? 1.f : -1.f)*std::sin(moving->angleRadians))<.04f);
    run(*world, 100);
    CHECK(std::abs(world->jointState(*joint)->angleRadians-.8f)<.035f);
    CHECK(!world->setHingeMotor(*joint,HingeMotor{1.f,-1.f}));
    CHECK(world->jointState(*joint)->motor->maxTorque==100.f);
    CHECK(world->setHingeMotor(*joint,HingeMotor{-1.f,100.f}));
    // Same handle, same angle on reversal, then motion in the other direction.
    CHECK(std::abs(world->jointState(*joint)->angleRadians-.8f)<.035f);
    run(*world, 25);
    CHECK(world->jointState(*joint)->radiansPerSecond<-.9f);
    CHECK(world->jointState(*joint)->angleRadians<.5f);
    CHECK(world->setHingeMotor(*joint,HingeMotor{0.f,100.f}));
    run(*world, 8);
    CHECK(std::abs(world->jointState(*joint)->radiansPerSecond)<.03f);
    CHECK(world->setHingeMotor(*joint,std::nullopt));
    CHECK(!world->jointState(*joint)->motor);
    CHECK(world->remove(arm) && !world->setHingeMotor(*joint,HingeMotor{1.f,100.f}));
}
/// A low-torque motor needs time to accelerate. The same torque over one
/// simulated second must not double when the step rate doubles.
float accelerationAt(int frequency) {
    auto world = World::create({{0,0,0}});
    const auto anchor = add(*world, MotionType::Static, {});
    const auto arm = add(*world, MotionType::Dynamic, {});
    JointDescription description;
    description.type=JointType::Fixed; description.a=anchor; description.b=arm;
    const auto fixed=world->addJoint(description);
    CHECK(fixed && !world->setHingeMotor(*fixed,HingeMotor{1.f,10.f}));
    CHECK(world->removeJoint(*fixed));
    description.type=JointType::Hinge; description.motor=HingeMotor{3.f,.02f};
    const auto joint=world->addJoint(description);
    CHECK(joint);
    for(int tick=0;tick<frequency;++tick) CHECK(world->step(1.f/float(frequency)));
    const auto state=world->jointState(*joint);
    CHECK(state && state->radiansPerSecond>.4f && state->radiansPerSecond<.56f);
    return state->radiansPerSecond;
}

}
int main() {
    validation();
    if (!World::backendAvailable()) { CHECK(!World::create()); return 0; }
    fixedAndLifetime();
    collisionPolicy();
    hinge(false);
    hinge(true);
    motorDirection(true);
    motorDirection(false);
    CHECK(std::abs(accelerationAt(60)-accelerationAt(120))<.025f);
    std::cout << "Fixed and hinge joints, motor torque, limits and ownership passed\n";
}
