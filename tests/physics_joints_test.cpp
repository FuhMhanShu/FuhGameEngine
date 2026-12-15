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
    joint.type = JointType::Slider;
    CHECK(joint.valid());
    joint.sliderLimits = SliderLimits{-.2f,.4f};
    joint.sliderMotor = SliderMotor{2.f,50.f};
    CHECK(joint.valid());
    joint.type = JointType::Hinge; CHECK(!joint.valid());
    joint.type = JointType::Fixed; CHECK(!joint.valid());
    joint.type = JointType::Slider;
    joint.sliderLimits = SliderLimits{.2f,.4f}; CHECK(!joint.valid());
    joint.sliderLimits = SliderLimits{0.f,.001f}; CHECK(!joint.valid());
    joint.sliderLimits = SliderLimits{-.2f,.4f};
    joint.sliderMotor = SliderMotor{21.f,50.f}; CHECK(!joint.valid());
    joint.sliderMotor = SliderMotor{1.f,0.f}; CHECK(!joint.valid());
    joint.sliderMotor = SliderMotor{1.f,std::numeric_limits<float>::quiet_NaN()}; CHECK(!joint.valid());
    joint.sliderMotor.reset();
    joint.sliderLimits.reset();
    joint.type = JointType::Ball;
    CHECK(joint.valid());
    joint.hingeLimits = HingeLimits{-.2f,.2f}; CHECK(!joint.valid()); joint.hingeLimits.reset();
    joint.motor = HingeMotor{1.f,100.f}; CHECK(!joint.valid()); joint.motor.reset();
    joint.sliderLimits = SliderLimits{-.2f,.4f}; CHECK(!joint.valid()); joint.sliderLimits.reset();
    joint.sliderMotor = SliderMotor{1.f,100.f}; CHECK(!joint.valid()); joint.sliderMotor.reset();
    joint.type = JointType::Spring;
    CHECK(!joint.valid());
    joint.spring = SpringSettings{50.f,10.f,.5f}; CHECK(joint.valid());
    joint.sliderLimits = SliderLimits{-.2f,.4f}; CHECK(!joint.valid());
    joint.sliderLimits = SliderLimits{-1.f,1.f}; CHECK(joint.valid());
    joint.sliderMotor = SliderMotor{1.f,100.f}; CHECK(!joint.valid()); joint.sliderMotor.reset();
    joint.spring = SpringSettings{0.f,10.f,0.f}; CHECK(joint.valid());
    joint.spring = SpringSettings{10.f,0.f,0.f}; CHECK(joint.valid());
    joint.spring = SpringSettings{0.f,0.f,0.f}; CHECK(!joint.valid());
    joint.spring = SpringSettings{-1.f,10.f,0.f}; CHECK(!joint.valid());
    joint.spring = SpringSettings{10.f,std::numeric_limits<float>::infinity(),0.f}; CHECK(!joint.valid());
    joint.spring = SpringSettings{100001.f,0.f,0.f}; CHECK(!joint.valid());
    joint.spring = SpringSettings{10.f,5.f,0.f};
    joint.type = JointType::Slider; CHECK(!joint.valid());
    joint.type = JointType::Ball; CHECK(!joint.valid());
    joint.spring.reset(); joint.sliderLimits.reset();
    joint.type=JointType::Fixed;
    joint.breakLimits=JointBreakLimits{}; CHECK(!joint.valid());
    joint.breakLimits=JointBreakLimits{0.f,{}}; CHECK(!joint.valid());
    joint.breakLimits=JointBreakLimits{{},-1.f}; CHECK(!joint.valid());
    joint.breakLimits=JointBreakLimits{std::numeric_limits<float>::quiet_NaN(),100.f}; CHECK(!joint.valid());
    joint.breakLimits=JointBreakLimits{100000001.f*2.f,{}}; CHECK(!joint.valid());
    joint.breakLimits=JointBreakLimits{.01f,100.f}; CHECK(joint.valid());
    joint.breakLimits=JointBreakLimits{{},100.f}; CHECK(joint.valid());
    joint.b = joint.a;
    CHECK(!joint.valid());
}
void breakForce(JointType type, float seconds) {
    auto world=World::create({{0,0,0}}); CHECK(world);
    const auto anchor=add(*world,MotionType::Static,{0,0,0});
    const auto weak=add(*world,MotionType::Dynamic,{0,0,2});
    const auto strong=add(*world,MotionType::Dynamic,{0,0,-2});
    JointDescription description; description.type=type; description.a=anchor; description.b=weak;
    description.worldFrame.position={0,0,2};
    if (type==JointType::Spring) description.spring=SpringSettings{20.f,4.f,0.f};
    description.breakLimits=JointBreakLimits{15.f,{}};
    const auto weakJoint=world->addJoint(description); CHECK(weakJoint);
    description.b=strong; description.worldFrame.position={0,0,-2};
    description.breakLimits=JointBreakLimits{100.f,{}};
    const auto strongJoint=world->addJoint(description); CHECK(strongJoint);
    CHECK(world->jointState(*strongJoint)->load && world->jointBreakEvents().empty());
    // Actual transverse constraint reaction is ~30 N, irrespective of tick.
    CHECK(world->applyForce(weak,{30,0,0}) && world->applyForce(strong,{30,0,0}));
    CHECK(world->step(seconds));
    CHECK(world->jointCount()==1 && !world->jointState(*weakJoint));
    const auto load=world->jointState(*strongJoint)->load; CHECK(load && load->forceNewtons>25.f && load->forceNewtons<35.f);
    CHECK(world->jointBreakEvents().size()==1);
    const auto event=world->jointBreakEvents().front();
    CHECK(event.joint==*weakJoint && event.a==anchor && event.b==weak && event.forceExceeded && !event.torqueExceeded);
    CHECK(event.load.forceNewtons>25.f && event.load.forceNewtons<35.f);
    CHECK(!world->removeJoint(*weakJoint) && !world->setHingeMotor(*weakJoint,HingeMotor{1.f,1.f}));
    CHECK(world->state(weak) && world->state(strong));
    CHECK(world->step(seconds) && world->jointBreakEvents().empty());
    CHECK(world->remove(anchor) && world->jointCount()==0 && world->jointBreakEvents().empty());
}
void breakTorque() {
    // At the dynamic COM, pure torque is sufficient to break. Force is not
    // configured (and no force-to-torque unit conversion is invented).
    auto world=World::create({{0,0,0}}); CHECK(world);
    const auto a=add(*world,MotionType::Static,{0,0,0});
    const auto b=add(*world,MotionType::Dynamic,{0,0,1});
    JointDescription d; d.a=a; d.b=b; d.worldFrame.position={0,0,1};
    d.breakLimits=JointBreakLimits{{},10.f};
    const auto joint=world->addJoint(d); CHECK(joint);
    CHECK(world->applyTorque(b,{0,0,20}) && world->step(1.f/60.f));
    CHECK(!world->jointState(*joint) && world->jointBreakEvents().size()==1);
    const auto& event=world->jointBreakEvents()[0];
    CHECK(event.torqueExceeded && !event.forceExceeded && event.load.torqueNewtonMeters>15.f && event.load.torqueNewtonMeters<25.f);
}
void breakRestoresContacts() {
    auto world=World::create({{0,0,0}}); CHECK(world);
    const auto a=add(*world,MotionType::Dynamic,{0,0,0});
    const auto b=add(*world,MotionType::Dynamic,{.4f,0,0});
    JointDescription d; d.a=a; d.b=b; d.worldFrame.position={.2f,0,0};
    d.breakLimits=JointBreakLimits{1.f,{}};
    const auto joint=world->addJoint(d); CHECK(joint);
    CHECK(world->applyForce(a,{20,0,0}) && world->step(1.f/60.f));
    CHECK(!world->jointState(*joint) && world->jointBreakEvents().size()==1 && world->contacts().empty());
    CHECK(world->step(1.f/60.f) && !world->contacts().empty() && world->jointBreakEvents().empty());
}
void springResponse() {
    auto world = World::create({{0,0,0}});
    CHECK(world);
    const auto anchor = add(*world,MotionType::Static,{0,0,0});
    const auto body = add(*world,MotionType::Dynamic,{0,0,1});
    const auto other = add(*world,MotionType::Dynamic,{3,0,0});
    JointDescription spring;
    spring.a=anchor; spring.b=body; spring.type=JointType::Spring;
    spring.worldFrame.position={0,0,.5f};
    spring.spring=SpringSettings{25.f,8.f,.75f};
    spring.sliderLimits=SliderLimits{-1.f,1.f};
    const auto first=world->addJoint(spring);
    CHECK(first && world->jointState(*first)->spring);
    // Independent damper on another axis, with no restoring force.
    spring.b=other; spring.worldFrame.position={1.5f,0,0};
    spring.worldFrame.orientation=fromAxisAngle(kPi*.5f,{0,1,0});
    spring.spring=SpringSettings{0.f,8.f,0.f}; spring.sliderLimits.reset();
    const auto second=world->addJoint(spring);
    CHECK(second && world->jointCount()==2);
    CHECK(world->applyImpulse(other,{2,0,0}) && world->applyImpulse(body,{1,0,0}));
    run(*world,20);
    const auto moving=world->jointState(*first);
    CHECK(moving && moving->displacementMeters>.1f && moving->displacementMeters<.9f);
    CHECK(std::abs(world->state(body)->pose.position.x)<.03f);
    run(*world,180);
    const auto settled=world->jointState(*first), damped=world->jointState(*second);
    CHECK(settled && std::abs(settled->displacementMeters-.75f)<.03f && std::abs(settled->metersPerSecond)<.03f);
    CHECK(damped && damped->displacementMeters>.04f && std::abs(damped->metersPerSecond)<.03f);
    CHECK(std::abs(world->state(body)->pose.orientation.w)>.999f);
    CHECK(!world->setSliderMotor(*first,SliderMotor{1.f,100.f}));
    CHECK(world->removeJoint(*first) && world->jointState(*second));
    CHECK(world->remove(anchor) && world->jointCount()==0 && !world->jointState(*second));
}
void springDynamicPair() {
    // Equal masses move equally and oppositely: no hidden world anchor.
    auto world=World::create({{0,0,0}});
    CHECK(world);
    const auto a=add(*world,MotionType::Dynamic,{0,0,-1});
    const auto b=add(*world,MotionType::Dynamic,{0,0,1});
    JointDescription spring; spring.type=JointType::Spring; spring.a=a; spring.b=b;
    spring.spring=SpringSettings{20.f,4.f,.6f};
    const auto link=world->addJoint(spring); CHECK(link);
    run(*world,180);
    const auto first=world->state(a), second=world->state(b);
    CHECK(first && second && first->pose.position.z < -1.2f && second->pose.position.z > 1.2f);
    CHECK(std::abs(first->pose.position.z+second->pose.position.z)<.02f);
    CHECK(std::abs(world->jointState(*link)->displacementMeters-.6f)<.03f);
    CHECK(world->remove(b) && world->jointCount()==0 && !world->jointState(*link));
}
void springStability() {
    // At extreme authored coefficients the mass-/step-aware Bullet limits
    // must keep a light body finite, while travel stops remain effective.
    auto world=World::create({{0,0,0}});
    CHECK(world);
    const auto anchor=add(*world,MotionType::Static,{0,0,0});
    RigidBodyDescription light; light.mass=.1f; light.pose.position={0,0,1};
    const auto moving=world->add(light); CHECK(moving);
    JointDescription spring; spring.type=JointType::Spring;
    spring.a=anchor; spring.b=*moving; spring.worldFrame.position={0,0,.5f};
    spring.spring=SpringSettings{100000.f,100000.f,.3f};
    spring.sliderLimits=SliderLimits{-.4f,.4f};
    const auto connection=world->addJoint(spring); CHECK(connection);
    CHECK(world->applyImpulse(*moving,{0,0,1.f}));
    for (int tick=0;tick<600;++tick) {
        CHECK(world->step(1.f/60.f));
        const auto state=world->jointState(*connection);
        CHECK(state && std::isfinite(state->displacementMeters) && std::isfinite(state->metersPerSecond));
        CHECK(std::abs(state->displacementMeters)<.6f);
    }
    CHECK(std::abs(world->jointState(*connection)->displacementMeters-.3f)<.03f);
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
void collisionPolicy(JointType type = JointType::Fixed) {
    // The overlap is real, not a raycast: only contact generation between
    // linked bodies is suppressed; removing the joint restores it.
    for (bool collide : {false,true}) {
        auto world = World::create({{0,0,0}});
        CHECK(world);
        const auto a = add(*world, MotionType::Dynamic, {0,0,0});
        const auto b = add(*world, MotionType::Dynamic, {.4f,0,0});
        JointDescription description;
        description.type = type; description.a = a; description.b = b;
        description.worldFrame.position = {.2f,0,0};
        description.collideConnected = collide;
        if (type == JointType::Spring) description.spring = SpringSettings{25.f,8.f,0.f};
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

/// Native slider axis and sign are independent of Bullet's internal +X
/// convention and of which endpoint happens to be the static anchor.
void sliderDirection(bool staticFirst, bool xAxis) {
    auto world = World::create({{0,0,0}});
    CHECK(world);
    const Vec3 axis = xAxis ? Vec3{1,0,0} : Vec3{0,0,1};
    const auto anchor = add(*world, MotionType::Static, {});
    const auto platform = add(*world, MotionType::Dynamic, axis*2.f);
    JointDescription description;
    description.type = JointType::Slider;
    description.a = staticFirst ? anchor : platform;
    description.b = staticFirst ? platform : anchor;
    description.worldFrame.position = axis;
    if (xAxis) description.worldFrame.orientation = {0,.70710678f,0,.70710678f};
    description.sliderLimits = SliderLimits{-.4f,.8f};
    description.sliderMotor = SliderMotor{1.f,100.f};
    const auto joint = world->addJoint(description);
    CHECK(joint && world->jointState(*joint)->sliderMotor.has_value());
    CHECK(!world->setHingeMotor(*joint,HingeMotor{1.f,100.f}));
    run(*world,20);
    const auto moving = world->jointState(*joint);
    CHECK(moving && moving->displacementMeters > .25f && moving->displacementMeters < .4f);
    CHECK(std::abs(moving->metersPerSecond-1.f)<.09f);
    const auto body = world->state(platform);
    CHECK(length(body->pose.position - axis*(2.f+(staticFirst ? 1.f : -1.f)*moving->displacementMeters))<.035f);
    // A transverse impulse and torque cannot move the body off the rail
    // or turn it. Actual angular velocity is constrained by the solver.
    CHECK(world->applyImpulse(platform,{0,1,0}));
    CHECK(world->applyTorqueImpulse(platform,{.1f,0,0}));
    run(*world,100);
    CHECK(std::abs(world->jointState(*joint)->displacementMeters-.8f)<.035f);
    CHECK(std::abs(world->state(platform)->pose.position.y)<.035f);
    const auto orientation=world->state(platform)->pose.orientation;
    CHECK(std::abs(orientation.w)>.998f && length(world->state(platform)->angularVelocity)<.035f);
    CHECK(!world->setSliderMotor(*joint,SliderMotor{1.f,-1.f}));
    CHECK(world->jointState(*joint)->sliderMotor->maxForce==100.f);
    CHECK(world->setSliderMotor(*joint,SliderMotor{-1.f,100.f}));
    run(*world,30);
    CHECK(world->jointState(*joint)->displacementMeters<.4f);
    CHECK(world->jointState(*joint)->metersPerSecond<-.9f);
    run(*world,100);
    CHECK(std::abs(world->jointState(*joint)->displacementMeters+.4f)<.035f);
    CHECK(world->setSliderMotor(*joint,SliderMotor{1.f,100.f}));
    run(*world,20);
    CHECK(world->setSliderMotor(*joint,SliderMotor{0.f,100.f}));
    run(*world,10);
    CHECK(std::abs(world->jointState(*joint)->metersPerSecond)<.035f);
    CHECK(world->setSliderMotor(*joint,std::nullopt) && !world->jointState(*joint)->sliderMotor);
    // Passive connection still constrains the axis but no longer brakes.
    CHECK(world->applyImpulse(platform,axis*(staticFirst ? .2f : -.2f)));
    run(*world,10);
    CHECK(world->jointState(*joint)->metersPerSecond>.1f);
    CHECK(world->remove(platform) && !world->setSliderMotor(*joint,SliderMotor{1.f,100.f}));
}

/// A free slider between two dynamic bodies moves both in opposite
/// directions, retaining their centre of mass and relative orientation.
void sliderDynamicPair() {
    auto world = World::create({{0,0,0}});
    const auto a=add(*world,MotionType::Dynamic,{0,0,-1});
    const auto b=add(*world,MotionType::Dynamic,{0,0,1});
    JointDescription description;
    description.type=JointType::Slider;
    description.a=a; description.b=b;
    description.sliderMotor=SliderMotor{2.f,100.f};
    const auto slider=world->addJoint(description);
    CHECK(slider);
    run(*world,90);
    const auto state=world->jointState(*slider);
    CHECK(state && state->displacementMeters>2.7f && state->metersPerSecond>1.9f);
    const auto bodyA=world->state(a), bodyB=world->state(b);
    CHECK(bodyA->pose.position.z<-2.3f && bodyB->pose.position.z>2.3f);
    CHECK(length(bodyA->pose.position+bodyB->pose.position)<.02f);
    CHECK(std::abs(bodyA->pose.orientation.w)>.998f && std::abs(bodyB->pose.orientation.w)>.998f);
}
float sliderAcceleration(int frequency) {
    auto world = World::create({{0,0,0}});
    const auto a = add(*world, MotionType::Static, {});
    const auto b = add(*world, MotionType::Dynamic, {0,0,2});
    JointDescription description;
    description.type=JointType::Fixed; description.a=a; description.b=b;
    const auto fixed=world->addJoint(description);
    CHECK(fixed && !world->setSliderMotor(*fixed,SliderMotor{1.f,10.f}));
    CHECK(world->removeJoint(*fixed));
    description.type=JointType::Slider; description.sliderMotor=SliderMotor{5.f,.5f};
    const auto joint=world->addJoint(description);
    CHECK(joint);
    for(int tick=0;tick<frequency;++tick) CHECK(world->step(1.f/float(frequency)));
    const auto state=world->jointState(*joint);
    CHECK(state && state->metersPerSecond>.4f && state->metersPerSecond<.56f);
    return state->metersPerSecond;
}

// Each rotation is independent: a point connection is not a hinge with a
// hidden default axis. At a centre pivot a torque cannot translate the body.
void ballAxes() {
    for (const Vec3 axis : {Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1}}) {
        auto world = World::create({{0,0,0}});
        const auto anchor = add(*world,MotionType::Static,{0,0,0});
        const auto body = add(*world,MotionType::Dynamic,{0,0,0});
        JointDescription description;
        description.type = JointType::Ball;
        description.a = anchor; description.b = body;
        // An arbitrary frame orientation must not introduce a hidden axis.
        description.worldFrame.orientation = fromAxisAngle(.6f,normalize(Vec3{1,2,3}));
        const auto joint = world->addJoint(description);
        CHECK(joint && !world->setHingeMotor(*joint,HingeMotor{1,10}) &&
              !world->setSliderMotor(*joint,SliderMotor{1,10}));
        CHECK(world->applyTorqueImpulse(body,axis*.05f) && world->applyImpulse(body,{.2f,.2f,.2f}));
        run(*world,30);
        const auto state = world->state(body);
        const auto link = world->jointState(*joint);
        CHECK(link && link->type==JointType::Ball && link->ballPivots);
        CHECK(length(link->ballPivots->a-link->ballPivots->b)<.02f);
        CHECK(length(state->pose.position)<.02f);
        CHECK(std::abs(dot(Vec3{state->pose.orientation.x,state->pose.orientation.y,state->pose.orientation.z},axis))>.15f);
        CHECK(world->remove(body) && !world->jointState(*joint));
    }
}

// Two independent local anchors per joint, including a rotated rest pose,
// keep a freely configured chain together under impulses and gravity.
void ballChain() {
    auto world = World::create();
    const auto anchor = add(*world,MotionType::Static,{0,5,0});
    const auto middle = add(*world,MotionType::Dynamic,{1,4,0});
    const auto end = add(*world,MotionType::Dynamic,{2,3,1});
    CHECK(world->setPose(middle,{{1,4,0},fromAxisAngle(.4f,{0,1,0})}));
    JointDescription link;
    link.type=JointType::Ball; link.a=anchor; link.b=middle;
    link.worldFrame.position={.2f,4.7f,.1f};
    const auto first=world->addJoint(link);
    link.a=middle; link.b=end; link.worldFrame.position={1.4f,3.8f,.3f};
    const auto second=world->addJoint(link);
    CHECK(first && second && *first!=*second);
    CHECK(world->applyImpulse(end,{0,0,1}) && world->applyTorqueImpulse(middle,{.03f,.05f,.08f}));
    run(*world,90);
    for(const auto handle : {*first,*second}) {
        const auto state=world->jointState(handle);
        CHECK(state && state->ballPivots && length(state->ballPivots->a-state->ballPivots->b)<.08f);
    }
    CHECK(length(world->state(end)->pose.position-Vec3{2,3,1})>.2f);
    CHECK(world->remove(middle) && world->jointCount()==0 &&
          !world->jointState(*first) && !world->jointState(*second));
}

}
int main() {
    validation();
    if (!World::backendAvailable()) { CHECK(!World::create()); return 0; }
    fixedAndLifetime();
    collisionPolicy();
    collisionPolicy(JointType::Ball);
    collisionPolicy(JointType::Spring);
    ballAxes();
    ballChain();
    for (auto type:{JointType::Fixed,JointType::Hinge,JointType::Slider,JointType::Ball,JointType::Spring}) {
        breakForce(type,1.f/60.f); breakForce(type,1.f/120.f);
    }
    breakTorque();
    breakRestoresContacts();
    springResponse();
    springDynamicPair();
    springStability();
    hinge(false);
    hinge(true);
    motorDirection(true);
    motorDirection(false);
    CHECK(std::abs(accelerationAt(60)-accelerationAt(120))<.025f);
    sliderDirection(true,false);
    sliderDirection(false,true);
    sliderDynamicPair();
    CHECK(std::abs(sliderAcceleration(60)-sliderAcceleration(120))<.025f);
    std::cout << "Fixed, hinge, slider, ball and spring joints, motor torque/force, limits and ownership passed\n";
}
