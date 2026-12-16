#include <fuhgame/physics/world.hpp>

#include <btBulletDynamicsCommon.h>
#include <BulletDynamics/ConstraintSolver/btGeneric6DofSpring2Constraint.h>
#include <BulletCollision/CollisionShapes/btHeightfieldTerrainShape.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <map>

namespace fuhgame::physics {
namespace {
using fuhgl::math::Quat;
using fuhgl::math::Vec3;

btVector3 native(Vec3 value) { return {value.x, value.y, value.z}; }
Vec3 engine(const btVector3& value) { return {float(value.x()), float(value.y()), float(value.z())}; }
bool validVector(Vec3 value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z)
        && std::abs(value.x) <= 1e6f && std::abs(value.y) <= 1e6f && std::abs(value.z) <= 1e6f;
}
btTransform native(const BodyPose& pose) {
    const auto orientation = fuhgl::math::normalize(pose.orientation);
    return btTransform(btQuaternion(orientation.x, orientation.y, orientation.z, orientation.w), native(pose.position));
}
BodyPose engine(const btTransform& transform) {
    const auto q = transform.getRotation();
    return {engine(transform.getOrigin()), Quat{float(q.x()), float(q.y()), float(q.z()), float(q.w())}};
}

// Bullet uses signed 32-bit groups/masks. Convert bit masks without a
// platform-dependent out-of-range unsigned-to-signed cast.
int bits(LayerMask mask) noexcept {
    static_assert(std::numeric_limits<int>::digits == 31, "Bullet filter requires a 32-bit int");
    return mask <= 0x7fffffffu ? int(mask) : -1 - int(~mask);
}

std::unique_ptr<btCollisionShape> makeShape(const RigidBodyDescription& description) {
    switch (description.collider) {
    case ColliderType::Box: return std::make_unique<btBoxShape>(native(description.halfExtents));
    case ColliderType::Sphere: return std::make_unique<btSphereShape>(description.radius);
    case ColliderType::Capsule: return std::make_unique<btCapsuleShape>(description.radius, description.height);
    case ColliderType::Cylinder: return std::make_unique<btCylinderShape>(native(description.halfExtents));
    }
    return {};
}

/// Radius of a sphere contained in the actual convex collider. Using the
/// smallest half extent avoids creating an invisible larger collider for
/// thin or elongated boxes/cylinders. A capsule always contains its cap sphere.
float inscribedRadius(const RigidBodyDescription& description) noexcept {
    switch (description.collider) {
    case ColliderType::Sphere: case ColliderType::Capsule: return description.radius;
    case ColliderType::Box: case ColliderType::Cylinder:
        return std::min({description.halfExtents.x, description.halfExtents.y, description.halfExtents.z});
    }
    return 0.f;
}

// Process-unique, monotonically increasing identities. Zero is reserved.
std::atomic<std::uint64_t> nextId{1};
BodyHandle allocateHandle() {
    auto id = nextId.load(std::memory_order_relaxed);
    while (id != std::numeric_limits<std::uint64_t>::max()) {
        if (nextId.compare_exchange_weak(id, id + 1, std::memory_order_relaxed)) return {id};
    }
    return {};
}

class BulletWorld final : public World {
    struct Body {
        BodyHandle handle;
        MotionType type;
        LayerMask layer;
        // The native concave shapes borrow their data. Declaration order
        // ensures body, motion and shape are destroyed before their backing.
        std::vector<float> heights;
        std::unique_ptr<btTriangleMesh> triangleMesh;
        std::unique_ptr<btCollisionShape> shape;
        std::unique_ptr<btDefaultMotionState> motion;
        std::unique_ptr<btRigidBody> body;
    };
    struct Joint {
        JointType type;
        BodyHandle a, b;
        // The feedback storage must outlive the non-owning pointer inside
        // the constraint, including removal and world destruction.
        std::unique_ptr<btJointFeedback> feedback;
        std::unique_ptr<btTypedConstraint> constraint;
        std::optional<HingeMotor> motor;
        std::optional<SliderMotor> sliderMotor;
        std::optional<SpringSettings> spring;
        std::optional<JointBreakLimits> breakLimits;
        std::optional<JointLoad> load;
    };
public:
    explicit BulletWorld(const WorldSettings& settings)
        : dispatcher_(&configuration_), world_(&dispatcher_, &broadphase_, &solver_, &configuration_) {
        world_.setGravity(native(settings.gravity));
        world_.getDispatchInfo().m_useContinuous = true;
        // Bullet's default 4 cm CCD allowance is large relative to the
        // smallest gameplay balls (5 cm radius). Use a 1 mm allowance so
        // fast small bodies are not effectively point-sized during the cast.
        world_.getDispatchInfo().m_allowedCcdPenetration = .001f;
        // Single-threaded solver with a stable ordering for repeatable runs.
        world_.getSolverInfo().m_solverMode &= ~SOLVER_RANDMIZE_ORDER;
    }
    ~BulletWorld() override {
        // Constraints borrow rigid bodies. Unregister and free them first.
        for (auto& entry : joints_) world_.removeConstraint(entry.second.constraint.get());
        joints_.clear();
        for (auto& entry : bodies_) world_.removeRigidBody(entry.second->body.get());
        bodies_.clear();
    }
    WorldBackend backend() const noexcept override { return WorldBackend::Bullet; }
    std::optional<BodyHandle> add(const RigidBodyDescription& description) override {
        if (!description.valid()) return {};
        auto record = std::make_unique<Body>();
        record->shape = makeShape(description);
        return registerBody(std::move(record), description);
    }
    std::optional<BodyHandle> addStaticMesh(const StaticMeshDescription& description) override {
        if (!description.valid()) return {};
        auto record = std::make_unique<Body>();
        record->triangleMesh = std::make_unique<btTriangleMesh>();
        // Don't search for duplicate vertices: triangle soup can be large,
        // and Bullet's duplicate search would turn streaming into O(n²).
        for (const auto& triangle : description.triangles)
            record->triangleMesh->addTriangle(native(triangle[0]), native(triangle[1]), native(triangle[2]), false);
        record->shape = std::make_unique<btBvhTriangleMeshShape>(record->triangleMesh.get(), true);
        RigidBodyDescription body;
        body.motion = MotionType::Static;
        body.friction = description.friction;
        body.restitution = description.restitution;
        body.layer = description.layer;
        body.mask = description.mask;
        return registerBody(std::move(record), body);
    }
    std::optional<BodyHandle> addHeightfield(const HeightfieldDescription& description) override {
        if (!description.valid()) return {};
        auto record = std::make_unique<Body>();
        record->heights = description.heights;
        const auto limits = std::minmax_element(record->heights.begin(), record->heights.end());
        const float minimum = *limits.first, maximum = *limits.second;
        // Even a flat grid receives a nonzero vertical AABB; the symmetric
        // padding does not change the height of any surface vertex.
        const float padding = maximum == minimum ? .1f : 0.f;
        auto shape = std::make_unique<btHeightfieldTerrainShape>(
            int(description.width), int(description.depth), record->heights.data(),
            minimum - padding, maximum + padding, 1, true);
        shape->setLocalScaling(btVector3(description.sizeX / float(description.width - 1), 1.f,
                                         description.sizeZ / float(description.depth - 1)));
        shape->buildAccelerator();
        record->shape = std::move(shape);
        RigidBodyDescription body;
        body.motion = MotionType::Static;
        body.pose.position = {description.centerX, minimum + (maximum - minimum) * .5f, description.centerZ};
        body.friction = description.friction;
        body.restitution = description.restitution;
        body.layer = description.layer;
        body.mask = description.mask;
        return registerBody(std::move(record), body);
    }
private:
    std::optional<BodyHandle> registerBody(std::unique_ptr<Body> record, const RigidBodyDescription& description) {
        const auto handle = allocateHandle();
        if (!handle) return {};
        record->handle = handle;
        record->type = description.motion;
        record->layer = description.layer;
        record->motion = std::make_unique<btDefaultMotionState>(native(description.pose));
        const float mass = description.motion == MotionType::Dynamic ? description.mass : 0.f;
        btVector3 inertia(0, 0, 0);
        if (mass > 0) record->shape->calculateLocalInertia(mass, inertia);
        btRigidBody::btRigidBodyConstructionInfo info(mass, record->motion.get(), record->shape.get(), inertia);
        info.m_friction = description.friction;
        info.m_restitution = description.restitution;
        info.m_linearDamping = description.linearDamping;
        info.m_angularDamping = description.angularDamping;
        record->body = std::make_unique<btRigidBody>(info);
        if (description.continuousCollision) {
            const float radius = inscribedRadius(description);
            // Cast when the centre moves more than half the inscribed
            // radius per tick. The slightly smaller swept sphere leaves room
            // for the discrete narrow phase to resolve the actual contact.
            record->body->setCcdMotionThreshold(radius * .5f);
            record->body->setCcdSweptSphereRadius(radius * .9f);
        }
        if (description.motion == MotionType::Kinematic) {
            record->body->setCollisionFlags((record->body->getCollisionFlags() & ~btCollisionObject::CF_STATIC_OBJECT)
                                             | btCollisionObject::CF_KINEMATIC_OBJECT);
            record->body->setActivationState(DISABLE_DEACTIVATION);
        }
        record->body->setUserPointer(record.get());
        // Establish ownership before registering a non-owning pointer.
        auto& stored = bodies_.emplace(handle.value, std::move(record)).first->second;
        world_.addRigidBody(stored->body.get(), bits(description.layer), bits(description.mask));
        if (hasStepped_) wakeDynamicBodies();
        return handle;
    }
public:
    bool remove(BodyHandle handle) override {
        auto it = bodies_.find(handle.value);
        if (it == bodies_.end()) return false;
        // Remove all connected constraints before releasing either body.
        for (auto joint = joints_.begin(); joint != joints_.end();) {
            if (joint->second.a == handle || joint->second.b == handle) {
                world_.removeConstraint(joint->second.constraint.get());
                joint = joints_.erase(joint);
            } else ++joint;
        }
        world_.removeRigidBody(it->second->body.get());
        bodies_.erase(it);
        if (hasStepped_) wakeDynamicBodies();
        return true;
    }
    std::size_t count() const noexcept override { return bodies_.size(); }

    std::optional<JointHandle> addJoint(const JointDescription& description) override {
        if (!description.valid()) return {};
        auto* a = find(description.a);
        auto* b = find(description.b);
        if (!a || !b || (a->type != MotionType::Dynamic && b->type != MotionType::Dynamic)) return {};
        const auto id = allocateHandle();
        if (!id) return {};
        const auto worldFrame = native(description.worldFrame);
        const auto frameA = a->body->getCenterOfMassTransform().inverse() * worldFrame;
        const auto frameB = b->body->getCenterOfMassTransform().inverse() * worldFrame;
        std::unique_ptr<btTypedConstraint> constraint;
        if (description.type == JointType::Fixed) {
            constraint = std::make_unique<btFixedConstraint>(*a->body, *b->body, frameA, frameB);
        } else if (description.type == JointType::Ball) {
            // Each body owns its local pivot. The native point-to-point
            // constraint locks relative translation there, not orientation.
            constraint = std::make_unique<btPoint2PointConstraint>(*a->body, *b->body,
                frameA.getOrigin(), frameB.getOrigin());
        } else if (description.type == JointType::Spring) {
            // The common +Z frame is the compliant axis. Orthogonal
            // translation and all relative rotation remain constrained.
            auto spring = std::make_unique<btGeneric6DofSpring2Constraint>(*a->body, *b->body, frameA, frameB);
            const auto travel = description.sliderLimits;
            spring->setLinearLowerLimit({0,0,travel ? travel->lowerMeters : 1.f});
            spring->setLinearUpperLimit({0,0,travel ? travel->upperMeters : -1.f});
            spring->setAngularLowerLimit({0,0,0});
            spring->setAngularUpperLimit({0,0,0});
            const auto& settings = *description.spring;
            spring->enableSpring(2, true);
            // Keep Bullet's per-tick mass-aware stability clamps active.
            spring->setStiffness(2, settings.stiffnessNewtonsPerMeter, true);
            spring->setDamping(2, settings.dampingNewtonSecondsPerMeter, true);
            spring->setEquilibriumPoint(2, settings.equilibriumMeters);
            constraint = std::move(spring);
        } else if (description.type == JointType::Slider) {
            // Public frames use +Z consistently. Bullet's slider uses +X;
            // this rotation maps its +X column to the public +Z column.
            const btTransform toSlider(btQuaternion(btVector3(0, 1, 0), -SIMD_HALF_PI));
            auto slider = std::make_unique<btSliderConstraint>(*a->body, *b->body,
                frameA * toSlider, frameB * toSlider, true);
            // Lock relative rotation, including around the translation axis.
            slider->setLowerAngLimit(0.f);
            slider->setUpperAngLimit(0.f);
            if (description.sliderLimits) {
                slider->setLowerLinLimit(description.sliderLimits->lowerMeters);
                slider->setUpperLinLimit(description.sliderLimits->upperMeters);
            } else {
                // In Bullet, lower > upper means unlimited travel.
                slider->setLowerLinLimit(1.f);
                slider->setUpperLinLimit(-1.f);
            }
            constraint = std::move(slider);
        } else {
            // Reference A gives the documented right-hand B-relative-to-A angle.
            auto hinge = std::make_unique<btHingeConstraint>(*a->body, *b->body, frameA, frameB, true);
            if (description.hingeLimits)
                hinge->setLimit(description.hingeLimits->lowerRadians, description.hingeLimits->upperRadians);
            constraint = std::move(hinge);
        }
        auto& joint = joints_.emplace(id.value, Joint{description.type, description.a, description.b,
            nullptr, std::move(constraint), description.motor, description.sliderMotor, description.spring, description.breakLimits, {}}).first->second;
        if (joint.breakLimits) {
            joint.feedback = std::make_unique<btJointFeedback>();
            joint.constraint->setJointFeedback(joint.feedback.get());
            joint.load = JointLoad{};
        }
        world_.addConstraint(joint.constraint.get(), !description.collideConnected);
        wakeDynamicBodies();
        return JointHandle{id.value};
    }

    bool setHingeMotor(JointHandle handle, std::optional<HingeMotor> motor) override {
        auto joint = joints_.find(handle.value);
        if (joint == joints_.end() || joint->second.type != JointType::Hinge || (motor && !motor->valid())) return false;
        auto& record = joint->second;
        record.motor = motor;
        auto& hinge = *static_cast<btHingeConstraint*>(record.constraint.get());
        // Step provides the actual impulse limit. Disable immediately when
        // removing the drive, including while the game is paused.
        hinge.enableAngularMotor(false, 0.f, 0.f);
        if (auto* body = dynamic(record.a)) body->activate(true);
        if (auto* body = dynamic(record.b)) body->activate(true);
        return true;
    }

    bool setSliderMotor(JointHandle handle, std::optional<SliderMotor> motor) override {
        auto joint = joints_.find(handle.value);
        if (joint == joints_.end() || joint->second.type != JointType::Slider || (motor && !motor->valid())) return false;
        auto& record = joint->second;
        record.sliderMotor = motor;
        auto& slider = *static_cast<btSliderConstraint*>(record.constraint.get());
        slider.setPoweredLinMotor(false);
        if (auto* body = dynamic(record.a)) body->activate(true);
        if (auto* body = dynamic(record.b)) body->activate(true);
        return true;
    }

    bool removeJoint(JointHandle handle) override {
        const auto joint = joints_.find(handle.value);
        if (joint == joints_.end()) return false;
        world_.removeConstraint(joint->second.constraint.get());
        joints_.erase(joint);
        wakeDynamicBodies();
        return true;
    }

    std::size_t jointCount() const noexcept override { return joints_.size(); }
    const std::vector<JointBreakEvent>& jointBreakEvents() const noexcept override { return breaks_; }

    std::optional<JointState> jointState(JointHandle handle) const noexcept override {
        const auto joint = joints_.find(handle.value);
        if (joint == joints_.end()) return {};
        const auto& record = joint->second;
        JointState result{record.type, record.a, record.b, 0.f, 0.f, record.motor, 0.f, 0.f, record.sliderMotor, {}, record.spring, record.breakLimits, record.load};
        if (record.type == JointType::Hinge) {
            const auto& hinge = *static_cast<btHingeConstraint*>(record.constraint.get());
            // Bullet's angle getter is not const although it only reads transforms.
            result.angleRadians = float(static_cast<btHingeConstraint*>(record.constraint.get())->getHingeAngle());
            const auto& a = *find(record.a)->body;
            const auto& b = *find(record.b)->body;
            const auto axis = (a.getCenterOfMassTransform() * hinge.getAFrame()).getBasis().getColumn(2);
            result.radiansPerSecond = float((b.getAngularVelocity()-a.getAngularVelocity()).dot(axis));
        } else if (record.type == JointType::Ball) {
            const auto& ball = *static_cast<btPoint2PointConstraint*>(record.constraint.get());
            const auto& a = *find(record.a)->body;
            const auto& b = *find(record.b)->body;
            result.ballPivots = BallJointPivots{
                engine(a.getCenterOfMassTransform() * ball.getPivotInA()),
                engine(b.getCenterOfMassTransform() * ball.getPivotInB())};
        } else if (record.type == JointType::Spring) {
            const auto& spring = *static_cast<btGeneric6DofSpring2Constraint*>(record.constraint.get());
            const auto& a = *find(record.a)->body;
            const auto& b = *find(record.b)->body;
            const auto frameA = a.getCenterOfMassTransform() * spring.getFrameOffsetA();
            const auto frameB = b.getCenterOfMassTransform() * spring.getFrameOffsetB();
            const auto axis = frameA.getBasis().getColumn(2);
            result.displacementMeters = float((frameB.getOrigin()-frameA.getOrigin()).dot(axis));
            const auto velocityA = a.getVelocityInLocalPoint(frameA.getOrigin()-a.getCenterOfMassPosition());
            const auto velocityB = b.getVelocityInLocalPoint(frameB.getOrigin()-b.getCenterOfMassPosition());
            result.metersPerSecond = float((velocityB-velocityA).dot(axis));
        } else if (record.type == JointType::Slider) {
            const auto& slider = *static_cast<btSliderConstraint*>(record.constraint.get());
            const auto& a = *find(record.a)->body;
            const auto& b = *find(record.b)->body;
            const auto frameA = a.getCenterOfMassTransform() * slider.getFrameOffsetA();
            const auto frameB = b.getCenterOfMassTransform() * slider.getFrameOffsetB();
            const auto axis = frameA.getBasis().getColumn(0);
            // Read current transforms, not Bullet's cached pre-solve linear position.
            result.displacementMeters = float((frameB.getOrigin()-frameA.getOrigin()).dot(axis));
            const auto velocityA = a.getVelocityInLocalPoint(frameA.getOrigin()-a.getCenterOfMassPosition());
            const auto velocityB = b.getVelocityInLocalPoint(frameB.getOrigin()-b.getCenterOfMassPosition());
            result.metersPerSecond = float((velocityB-velocityA).dot(axis));
        }
        return result;
    }
    std::optional<RigidBodyState> state(BodyHandle handle) const noexcept override {
        const auto* record = find(handle);
        if (!record) return {};
        const auto& body = *record->body;
        return RigidBodyState{engine(body.getWorldTransform()), engine(body.getLinearVelocity()),
            engine(body.getAngularVelocity()), record->type == MotionType::Dynamic && !body.isActive()};
    }
    bool setPose(BodyHandle handle, const BodyPose& pose) override {
        auto* record = find(handle);
        if (!record || !pose.valid()) return false;
        auto& body = *record->body;
        const auto transform = native(pose);
        body.setCenterOfMassTransform(transform);
        body.setInterpolationWorldTransform(transform);
        record->motion->setWorldTransform(transform);
        world_.updateSingleAabb(&body);
        body.activate(true);
        if (hasStepped_) wakeDynamicBodies();
        return true;
    }
    bool setKinematicTarget(BodyHandle handle, const BodyPose& pose) override {
        auto* record = find(handle);
        if (!record || record->type != MotionType::Kinematic || !pose.valid()) return false;
        record->motion->setWorldTransform(native(pose));
        return true;
    }
    bool setVelocity(BodyHandle handle, Vec3 linear, Vec3 angular) override {
        auto* body = dynamic(handle);
        if (!body || !validVector(linear) || !validVector(angular)) return false;
        body->setLinearVelocity(native(linear));
        body->setAngularVelocity(native(angular));
        body->activate(true);
        return true;
    }
    bool applyForce(BodyHandle handle, Vec3 force) override {
        return apply(handle, force, &btRigidBody::applyCentralForce);
    }
    bool applyImpulse(BodyHandle handle, Vec3 impulse) override {
        return apply(handle, impulse, &btRigidBody::applyCentralImpulse);
    }
    bool applyTorque(BodyHandle handle, Vec3 torque) override {
        return apply(handle, torque, &btRigidBody::applyTorque);
    }
    bool applyTorqueImpulse(BodyHandle handle, Vec3 impulse) override {
        return apply(handle, impulse, &btRigidBody::applyTorqueImpulse);
    }
    bool step(float seconds) override { return stepWithSupport(seconds, {}, {}); }
    bool stepWithSupport(float seconds, BodyHandle rider, BodyHandle support) override {
        if (!std::isfinite(seconds) || seconds < 1e-5f || seconds > .1f) return false;
        auto* riderBody = find(rider);
        auto* supportBody = find(support);
        if (bool(rider) != bool(support) || (rider &&
            (!riderBody || !supportBody || riderBody->type != MotionType::Kinematic ||
             supportBody->type != MotionType::Dynamic))) return false;
        breaks_.clear();
        // Clear even sleeping constraints: Bullet may skip their islands.
        // Never re-use a reaction from an earlier step.
        for (auto& entry : joints_) if (auto* feedback = entry.second.feedback.get()) {
            feedback->m_appliedForceBodyA.setZero(); feedback->m_appliedForceBodyB.setZero();
            feedback->m_appliedTorqueBodyA.setZero(); feedback->m_appliedTorqueBodyB.setZero();
        }
        // Bullet expects angular impulse per solver tick, not torque.
        // Recompute for the actual duration so a 120 Hz game has the same
        // physical torque budget per second as a 60 Hz game.
        for (auto& entry : joints_) {
            auto& record = entry.second;
            if (record.motor) {
                const auto& motor = *record.motor;
                auto& hinge = *static_cast<btHingeConstraint*>(record.constraint.get());
                hinge.enableAngularMotor(true, motor.radiansPerSecond, motor.maxTorque * seconds);
            } else if (record.sliderMotor) {
                const auto& motor = *record.sliderMotor;
                auto& slider = *static_cast<btSliderConstraint*>(record.constraint.get());
                // Unlike the hinge API, the native slider accepts force:
                // Bullet itself divides it by fps to obtain the impulse.
                slider.setTargetLinMotorVelocity(motor.metersPerSecond);
                slider.setMaxLinMotorForce(motor.maxForce);
                slider.setPoweredLinMotor(true);
            } else continue;
            // A drive can restart a stalled or sleeping mechanism. Do not
            // prevent sleeping for passive hinges or other unrelated bodies.
            if (auto* body = dynamic(record.a)) body->activate(true);
            if (auto* body = dynamic(record.b)) body->activate(true);
        }
        // Suppress only the temporary rider/support pair. A cached manifold
        // from the previous tick must not retain an impulse while ignored.
        // Leave existing joint-based suppression intact.
        const bool suppress = riderBody && supportBody &&
            riderBody->body->checkCollideWith(supportBody->body.get()) &&
            supportBody->body->checkCollideWith(riderBody->body.get());
        if (suppress) {
            auto* a = riderBody->body.get();
            auto* b = supportBody->body.get();
            a->setIgnoreCollisionCheck(b, true);
            b->setIgnoreCollisionCheck(a, true);
            auto* cache = broadphase_.getOverlappingPairCache();
            if (auto* pair = cache->findPair(a->getBroadphaseHandle(), b->getBroadphaseHandle()))
                cache->cleanOverlappingPair(*pair, &dispatcher_);
        }
        world_.stepSimulation(seconds, 0); // exactly one caller-controlled fixed tick
        if (suppress) {
            riderBody->body->setIgnoreCollisionCheck(supportBody->body.get(), false);
            supportBody->body->setIgnoreCollisionCheck(riderBody->body.get(), false);
        }
        // Bullet's feedback sums the solved row impulses divided by the
        // actual tick duration. Evaluate the resultant force/COM torque
        // after the solver, never delete a constraint during iteration.
        const auto magnitude = [](const btVector3& v) {
            return float(std::hypot(double(v.x()),double(v.y()),double(v.z())));
        };
        for (auto& entry : joints_) if (auto* feedback=entry.second.feedback.get()) {
            const float forceA=magnitude(feedback->m_appliedForceBodyA), forceB=magnitude(feedback->m_appliedForceBodyB);
            const float torqueA=magnitude(feedback->m_appliedTorqueBodyA), torqueB=magnitude(feedback->m_appliedTorqueBodyB);
            if (!std::isfinite(forceA) || !std::isfinite(forceB) ||
                !std::isfinite(torqueA) || !std::isfinite(torqueB)) return false;
            entry.second.load=JointLoad{std::max(forceA,forceB),std::max(torqueA,torqueB)};
        }
        for (auto it=joints_.begin(); it!=joints_.end();) {
            auto& record=it->second;
            if (!record.breakLimits) { ++it; continue; }
            const auto& limits=*record.breakLimits;
            const auto load=*record.load;
            const bool force=limits.forceNewtons && load.forceNewtons>=*limits.forceNewtons;
            const bool torque=limits.torqueNewtonMeters && load.torqueNewtonMeters>=*limits.torqueNewtonMeters;
            if (!force && !torque) { ++it; continue; }
            breaks_.push_back({JointHandle{it->first},record.a,record.b,load,force,torque});
            world_.removeConstraint(record.constraint.get());
            it=joints_.erase(it);
        }
        if (!breaks_.empty()) wakeDynamicBodies();
        hasStepped_ = true;
        return true;
    }
    std::vector<WorldContact> contacts() const override {
        std::vector<WorldContact> result;
        for (int i = 0; i < dispatcher_.getNumManifolds(); ++i) {
            const auto* manifold = dispatcher_.getManifoldByIndexInternal(i);
            const auto* a = static_cast<const Body*>(manifold->getBody0()->getUserPointer());
            const auto* b = static_cast<const Body*>(manifold->getBody1()->getUserPointer());
            if (!a || !b) continue;
            for (int j = 0; j < manifold->getNumContacts(); ++j) {
                const auto& point = manifold->getContactPoint(j);
                if (point.getDistance() <= .02f)
                    result.push_back({a->handle, b->handle, engine(point.m_normalWorldOnB),
                                      float(point.getAppliedImpulse()), engine(point.getPositionWorldOnB())});
            }
        }
        return result;
    }
    std::optional<WorldRayHit> sweep(const RigidBodyDescription& description, Vec3 target,
                                     BodyHandle ignore) const override {
        if (!description.valid() || !validVector(target) || !description.mask ||
            fuhgl::math::lengthSq(target - description.pose.position) < 1e-12f) return {};
        const auto shape = makeShape(description);
        // All primitive collider types are convex. Query geometry is local,
        // never added to the broadphase and cannot create contact responses.
        const auto* convex = static_cast<const btConvexShape*>(shape.get());
        const auto start = native(description.pose);
        auto end = start;
        end.setOrigin(native(target));
        struct SweepHit final : btCollisionWorld::ClosestConvexResultCallback {
            SweepHit(const btVector3& from, const btVector3& to, const Body* ignored)
                : ClosestConvexResultCallback(from, to), ignored(ignored), direction((to - from).normalized()) {}
            bool needsCollision(btBroadphaseProxy* proxy) const override {
                if (!ClosestConvexResultCallback::needsCollision(proxy)) return false;
                const auto* object = static_cast<const btCollisionObject*>(proxy->m_clientObject);
                return !ignored || object->getUserPointer() != ignored;
            }
            btScalar addSingleResult(btCollisionWorld::LocalConvexResult& result, bool worldNormal) override {
                const auto normal = worldNormal ? result.m_hitNormalLocal :
                    result.m_hitCollisionObject->getWorldTransform().getBasis() * result.m_hitNormalLocal;
                // A contact at rest must not stop walking along the floor or
                // moving away from a wall. Only normals opposing the cast block.
                if (normal.dot(direction) >= -1e-4f) return m_closestHitFraction;
                return ClosestConvexResultCallback::addSingleResult(result, worldNormal);
            }
            const Body* ignored;
            btVector3 direction;
        } hit(start.getOrigin(), end.getOrigin(), find(ignore));
        hit.m_collisionFilterGroup = bits(description.layer);
        hit.m_collisionFilterMask = bits(description.mask);
        world_.convexSweepTest(convex, start, end, hit);
        if (!hit.hasHit()) return {};
        const auto* record = static_cast<const Body*>(hit.m_hitCollisionObject->getUserPointer());
        if (!record) return {};
        return WorldRayHit{record->handle, float(hit.m_closestHitFraction), engine(hit.m_hitPointWorld),
                           engine(hit.m_hitNormalWorld), record->layer};
    }
    std::vector<BodyHandle> overlap(const RigidBodyDescription& description, BodyHandle ignore) override {
        if (!description.valid() || !description.mask) return {};
        const auto shape = makeShape(description);
        btCollisionObject query;
        query.setCollisionShape(shape.get());
        query.setWorldTransform(native(description.pose));
        struct OverlapHits final : btCollisionWorld::ContactResultCallback {
            OverlapHits(const btCollisionObject& query, const Body* ignored) : query(query), ignored(ignored) {}
            bool needsCollision(btBroadphaseProxy* proxy) const override {
                if (!ContactResultCallback::needsCollision(proxy)) return false;
                const auto* object = static_cast<const btCollisionObject*>(proxy->m_clientObject);
                return !ignored || object->getUserPointer() != ignored;
            }
            btScalar addSingleResult(btManifoldPoint& point, const btCollisionObjectWrapper* a, int, int,
                                     const btCollisionObjectWrapper* b, int, int) override {
                // Treat mere contact as outside. The small tolerance avoids
                // firing a sensor because of floating-point noise at a face.
                if (point.getDistance() >= -1e-4f) return 0;
                const auto* first = a->getCollisionObject();
                const auto* second = b->getCollisionObject();
                const auto* other = first == &query ? second : first;
                if (const auto* record = static_cast<const Body*>(other->getUserPointer()))
                    handles.push_back(record->handle);
                return 0;
            }
            const btCollisionObject& query;
            const Body* ignored;
            std::vector<BodyHandle> handles;
        } hits(query, find(ignore));
        hits.m_collisionFilterGroup = bits(description.layer);
        hits.m_collisionFilterMask = bits(description.mask);
        world_.contactTest(&query, hits);
        std::sort(hits.handles.begin(), hits.handles.end(), [](BodyHandle a, BodyHandle b) { return a.value < b.value; });
        hits.handles.erase(std::unique(hits.handles.begin(), hits.handles.end()), hits.handles.end());
        return hits.handles;
    }
    std::optional<WorldRayHit> raycast(Vec3 start, Vec3 end, LayerMask mask, LayerMask queryLayer) const override {
        if (!validVector(start) || !validVector(end) || fuhgl::math::lengthSq(end-start) < 1e-12f
            || mask == 0 || queryLayer == 0) return {};
        btCollisionWorld::ClosestRayResultCallback hit(native(start), native(end));
        hit.m_collisionFilterGroup = bits(queryLayer);
        hit.m_collisionFilterMask = bits(mask);
        world_.rayTest(native(start), native(end), hit);
        if (!hit.hasHit()) return {};
        const auto* record = static_cast<const Body*>(hit.m_collisionObject->getUserPointer());
        if (!record) return {};
        return WorldRayHit{record->handle, float(hit.m_closestHitFraction),
            engine(hit.m_hitPointWorld), engine(hit.m_hitNormalWorld), record->layer};
    }

private:
    Body* find(BodyHandle handle) {
        const auto it = bodies_.find(handle.value);
        return it == bodies_.end() ? nullptr : it->second.get();
    }
    const Body* find(BodyHandle handle) const {
        const auto it = bodies_.find(handle.value);
        return it == bodies_.end() ? nullptr : it->second.get();
    }
    btRigidBody* dynamic(BodyHandle handle) {
        auto* record = find(handle);
        return record && record->type == MotionType::Dynamic ? record->body.get() : nullptr;
    }
    bool apply(BodyHandle handle, Vec3 value, void (btRigidBody::*operation)(const btVector3&)) {
        auto* body = dynamic(handle);
        if (!body || !validVector(value)) return false;
        (body->*operation)(native(value));
        body->activate(true);
        return true;
    }

    // A materialized world may be edited between ticks. Removing or moving a
    // support must wake resting bodies; otherwise they can remain suspended.
    // This conservative O(n) wake-up runs only on explicit topology/pose edits.
    void wakeDynamicBodies() {
        for (auto& entry : bodies_) {
            if (entry.second->type == MotionType::Dynamic) entry.second->body->activate(true);
        }
    }

    bool hasStepped_ = false;
    btDefaultCollisionConfiguration configuration_;
    btCollisionDispatcher dispatcher_;
    btDbvtBroadphase broadphase_;
    btSequentialImpulseConstraintSolver solver_;
    btDiscreteDynamicsWorld world_;
    std::map<std::uint64_t, std::unique_ptr<Body>> bodies_;
    std::map<std::uint64_t, Joint> joints_;
    std::vector<JointBreakEvent> breaks_;
};
} // namespace

std::unique_ptr<World> createBulletWorld(const WorldSettings& settings) {
    return std::make_unique<BulletWorld>(settings);
}
} // namespace fuhgame::physics
