#include <fuhgame/runtime/play_objects.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <map>

namespace fuhgame::runtime {
namespace {
using namespace fuhgl::math;
bool fail(std::string& error, const std::string& message) { error = message; return false; }
std::optional<physics::HingeMotor> nativeMotor(const std::optional<project::LevelMotor>& motor) noexcept {
    if (!motor) return {};
    return physics::HingeMotor{float(motor->speedDegreesPerSecond * double(kPi) / 180.), float(motor->maxTorque)};
}
}

physics::BodySettings PlayObjects::bodySettings(const project::PlacedGameObject& object) noexcept {
    physics::BodySettings settings;
    if (!object.body) return settings;
    const auto& body = *object.body;
    const Vec3 s = object.scale;
    if (body.shape == "ball") {
        settings.shape = physics::BodyShape::Ball;
        const float r = 0.5f * body.size.x * std::max({s.x, s.y, s.z});
        settings.halfExtents = {r, r, r};
    } else if (body.shape == "capsule" || body.shape == "cylinder") {
        settings.shape = body.shape == "capsule" ? physics::BodyShape::Capsule : physics::BodyShape::Cylinder;
        const float radius = .5f * body.size.x * std::max(s.x,s.z);
        const float halfHeight = .5f * body.size.y * s.y;
        settings.halfExtents = {radius, settings.shape == physics::BodyShape::Capsule ? std::max(radius,halfHeight) : halfHeight, radius};
    } else {
        settings.halfExtents = {0.5f * body.size.x * s.x, 0.5f * body.size.y * s.y, 0.5f * body.size.z * s.z};
    }
    settings.mass = float(body.mass);
    settings.bounce = float(body.bounce);
    settings.friction = float(body.friction);
    settings.continuousCollision = body.continuousCollision;
    return settings;
}

Vec3 PlayObjects::bodyCenter(const project::PlacedGameObject& object) noexcept {
    const auto settings = bodySettings(object);
    const float lift = settings.shape == physics::BodyShape::Ball ? settings.halfExtents.x : settings.halfExtents.y;
    const auto offset = object.body ? object.body->colliderOffset : Vec3{};
    // The relative bottom offset scales with the resolved node, independently
    // of its mesh, and turns with it about the bottom-centre origin. Without
    // rotation this is the established world-aligned spawn convention.
    const Vec3 local{offset.x*object.scale.x, lift+offset.y*object.scale.y, offset.z*object.scale.z};
    return object.origin + toMat3(bodyOrientation(object)) * local;
}

Quat PlayObjects::bodyOrientation(const project::PlacedGameObject& object) noexcept {
    // Gram-Schmidt on the node axes removes scale (and any shear from a
    // non-uniformly scaled parent); a degenerate matrix keeps the identity.
    const auto column = [&](int c) { return Vec3{object.model(c, 0), object.model(c, 1), object.model(c, 2)}; };
    const Vec3 a = column(0), b = column(1);
    const float la = length(a);
    if (!(la > 1e-6f) || !std::isfinite(la)) return {};
    const Vec3 x = a * (1.f / la);
    const Vec3 yRaw = b - x * dot(x, b);
    const float ly = length(yRaw);
    if (!(ly > 1e-6f) || !std::isfinite(ly)) return {};
    const Vec3 y = yRaw * (1.f / ly);
    Vec3 z = cross(x, y);
    if (dot(z, column(2)) < 0.f) return {}; // mirrored node: no proper rotation
    Mat3 m;
    for (int i = 0; i < 3; ++i) { m(0, i) = x[i]; m(1, i) = y[i]; m(2, i) = z[i]; }
    const Quat q = fromMat3(m);
    const float n = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
    return std::isfinite(n) && std::fabs(n - 1.f) < 1e-3f ? q : Quat{};
}

Vec3 PlayObjects::jointPivot(const project::LevelJoint& joint, Vec3 a, Vec3 b) noexcept {
    Vec3 pivot = (a+b)*.5f;
    if (joint.pivotOffset) {
        const auto& offset = *joint.pivotOffset;
        pivot = pivot + Vec3{float(offset[0]), float(offset[1]), float(offset[2])};
    }
    return pivot;
}

fuhgl::render::MeshData PlayObjects::bodyMesh(const physics::BodySettings& settings, Vec3 color) {
    if (settings.shape == physics::BodyShape::Box) return fuhgl::render::shapes::boxData(settings.halfExtents, color);
    if (settings.shape == physics::BodyShape::Capsule || settings.shape == physics::BodyShape::Cylinder) {
        fuhgl::render::MeshData data;
        constexpr int segments = 24;
        const float radius = settings.halfExtents.x, halfHeight = settings.halfExtents.y;
        // A ring contains radius, height, radial normal and vertical normal.
        struct Ring { float r, y, nr, ny; };
        std::vector<Ring> rings;
        if (settings.shape == physics::BodyShape::Cylinder) {
            rings = {{0,halfHeight,0,1},{radius,halfHeight,0,1},{radius,halfHeight,1,0},
                     {radius,-halfHeight,1,0},{radius,-halfHeight,0,-1},{0,-halfHeight,0,-1}};
        } else {
            const float stem = halfHeight-radius;
            for (int hemisphere=0; hemisphere<2; ++hemisphere)
                for (int i=0;i<=8;++i) {
                    const float phi = (float(hemisphere)+float(i)/8.f)*kPi*.5f;
                    rings.push_back({radius*std::sin(phi),radius*std::cos(phi)+(hemisphere ? -stem : stem),
                                     std::sin(phi),std::cos(phi)});
                }
        }
        for (const auto& ring : rings)
            for (int j=0;j<=segments;++j) {
                const float u=float(j)/segments, theta=u*2.f*kPi;
                const float c=std::cos(theta), s=std::sin(theta);
                const float vertex[]{ring.r*c,ring.y,ring.r*s,ring.nr*c,ring.ny,ring.nr*s,color.x,color.y,color.z,u,0.f};
                data.vertices.insert(data.vertices.end(),vertex,vertex+fuhgl::render::MeshData::kFloatsPerVertex);
            }
        for (unsigned i=0;i+1<rings.size();++i)
            for (unsigned j=0;j<segments;++j) {
                const unsigned a=i*(segments+1)+j,b=a+segments+1;
                data.indices.insert(data.indices.end(),{a,a+1,b,a+1,b+1,b});
            }
        return data;
    }
    // UV sphere with a lighter band so rolling is easy to see.
    fuhgl::render::MeshData data;
    const int rings = 12, segments = 20;
    const float r = settings.halfExtents.x, pi = 3.14159265f;
    for (int i = 0; i <= rings; ++i) {
        const float v = float(i) / float(rings), phi = v * pi;
        for (int j = 0; j <= segments; ++j) {
            const float u = float(j) / float(segments), theta = u * 2.f * pi;
            const Vec3 n{std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta)};
            const Vec3 c = (i == rings / 2 || i == rings / 2 + 1) ? Vec3{1.f, 0.95f, 0.8f} : color;
            const float vertex[] = {n.x * r, n.y * r, n.z * r, n.x, n.y, n.z, c.x, c.y, c.z, u, v};
            data.vertices.insert(data.vertices.end(), vertex, vertex + fuhgl::render::MeshData::kFloatsPerVertex);
        }
    }
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < segments; ++j) {
            const unsigned a = unsigned(i * (segments + 1) + j), b = a + unsigned(segments + 1);
            data.indices.insert(data.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
    return data;
}

fuhgl::render::MeshData PlayObjects::characterMesh(const physics::CharacterSettings& settings, bool capsule) {
    const Vec3 color{.9f,.2f,.1f};
    if (!capsule) return fuhgl::render::shapes::boxData({settings.radius, settings.height * .5f, settings.radius}, color);
    // Two hemispheres with a cylinder between their equators. This geometry is
    // centred exactly like the Bullet capsule, rather than a larger red box.
    fuhgl::render::MeshData data;
    constexpr int rings = 6, segments = 20;
    const float cylinderHalf = settings.height * .5f - settings.radius;
    for (int hemisphere = 0; hemisphere < 2; ++hemisphere)
        for (int i = 0; i <= rings; ++i) {
            const float phi = (float(hemisphere) + float(i)/float(rings)) * kPi * .5f;
            const float offset = hemisphere ? -cylinderHalf : cylinderHalf;
            for (int j = 0; j <= segments; ++j) {
                const float u = float(j) / segments;
                const float theta = u * 2.f * kPi;
                const Vec3 normal{std::sin(phi)*std::cos(theta), std::cos(phi), std::sin(phi)*std::sin(theta)};
                const Vec3 point = normal * settings.radius + Vec3{0,offset,0};
                // A contrasting centre band makes the cylindrical section visible.
                const Vec3 shade = (hemisphere == 0 && i == rings) || (hemisphere == 1 && i == 0)
                    ? Vec3{.95f,.47f,.18f} : color;
                const float vertex[] = {point.x,point.y,point.z,normal.x,normal.y,normal.z,
                                        shade.x,shade.y,shade.z,u,phi/kPi};
                data.vertices.insert(data.vertices.end(),vertex,vertex+fuhgl::render::MeshData::kFloatsPerVertex);
            }
        }
    for (int i = 0; i < 2*(rings+1)-1; ++i)
        for (int j = 0; j < segments; ++j) {
            const unsigned a = unsigned(i*(segments+1)+j), b = a + unsigned(segments+1);
            data.indices.insert(data.indices.end(), {a,a+1,b,a+1,b+1,b});
        }
    return data;
}

physics::Aabb PlayObjects::triggerBounds(const project::PlacedGameObject& object) noexcept {
    if (!object.trigger) return {};
    const Vec3 s = object.scale, size = object.trigger->size;
    const Vec3 half{0.5f * size.x * s.x, 0.5f * size.y * s.y, 0.5f * size.z * s.z};
    return {object.origin - Vec3{half.x, 0.f, half.z}, object.origin + Vec3{half.x, 2.f * half.y, half.z}};
}

std::optional<physics::OrientedBox> PlayObjects::triggerShape(const project::PlacedGameObject& object) noexcept {
    if (!object.trigger) return {};
    const Quat q = bodyOrientation(object);
    // Unrotated zones stay plain axis-aligned boxes, exactly as before.
    if (std::fabs(q.x) <= 1e-6f && std::fabs(q.y) <= 1e-6f && std::fabs(q.z) <= 1e-6f) return {};
    const Vec3 s = object.scale, size = object.trigger->size;
    const Vec3 half{0.5f * size.x * s.x, 0.5f * size.y * s.y, 0.5f * size.z * s.z};
    // The zone turns with its node about the bottom-centre origin.
    return physics::OrientedBox{object.origin + toMat3(q) * Vec3{0.f, half.y, 0.f}, half, q};
}

bool PlayObjects::validateJoints(const std::vector<project::PlacedGameObject>& objects,
        const std::vector<project::LevelJoint>& joints, std::string& error) {
    if (joints.size() > project::maxLevelJoints) return fail(error, "Too many level joints");
    std::set<std::string> ids;
    std::set<std::pair<std::string,std::string>> pairs;
    for (const auto& joint : joints) {
        project::LevelJoint parsed;
        if (!project::parseLevelJoint(project::levelJointJson(joint), parsed, error)) return false;
        if (!ids.insert(joint.id).second || !pairs.insert(std::minmax(joint.a,joint.b)).second)
            return fail(error, "Duplicate joint ID or connection: " + joint.id);
        bool hasDynamic = false;
        for (const auto* endpoint : {&joint.a, &joint.b}) {
            const auto count = std::count_if(objects.begin(), objects.end(), [&](const auto& object) {
                return object.placement == *endpoint && object.body.has_value();
            });
            if (count != 1) return fail(error, "Joint " + joint.id + ": " + *endpoint + " needs exactly one physics.body");
            for (const auto& object : objects)
                if (object.placement == *endpoint && object.body && !object.body->stationary) hasDynamic = true;
        }
        if (!hasDynamic) return fail(error, "Joint " + joint.id + " needs at least one dynamic body");
        if (joint.servo) for (const auto& action : joint.servo->actions) {
            const auto count = std::count_if(objects.begin(),objects.end(),[&](const auto& object) {
                return object.placement == action.trigger && object.trigger.has_value();
            });
            if (count != 1) return fail(error, "Servo action needs exactly one trigger.zone: " + action.trigger);
        }
    }
    error.clear();
    return true;
}

bool PlayObjects::build(const std::vector<project::PlacedGameObject>& objects, physics::CollisionWorld& world,
                        std::string& error) {
    return build(objects, world, error, {});
}

bool PlayObjects::build(const std::vector<project::PlacedGameObject>& objects, physics::CollisionWorld& world,
        std::string& error, const std::vector<project::LevelJoint>& joints) {
    if (!validateJoints(objects, joints, error)) return false;
    if (!joints.empty() && !physics::World::backendAvailable())
        return fail(error, "Level connections require the Bullet physics backend");
    *this = PlayObjects{};
    objects_ = objects;
    // Bullet is the standard game runtime when compiled in. A build without
    // it keeps the original solver; a native failure is not hidden by fallback.
    if (physics::World::backendAvailable() && !bodies_.enableBullet(world))
        return fail(error, "Cannot initialize the Bullet game runtime");
    struct Endpoint { std::size_t index; Vec3 center; bool stationary; };
    std::map<std::string, Endpoint> endpoints;
    if (std::count_if(objects.begin(), objects.end(), [](const auto& object){ return bool(object.body); }) >
        static_cast<std::ptrdiff_t>(physics::DynamicBodies::maxBodies)) return fail(error, "Too many gameplay bodies");
    for (std::size_t i = 0; i < objects_.size(); ++i) {
        const auto& object = objects_[i];
        if (object.body) {
            const auto settings = bodySettings(object);
            const Vec3 center = bodyCenter(object);
            std::size_t index = 0;
            if (object.body->stationary) {
                // The bridge mirrors this exact box. It remains a solid
                // obstacle for both solvers and can never be pushed or lost.
                if (!settings.valid() || settings.shape != physics::BodyShape::Box)
                    return fail(error, "Invalid stationary body of " + object.placement);
                index = world.boxes().size();
                physics::StaticBox fixedBox = physics::orientedStaticBox({center, settings.halfExtents, bodyOrientation(object)});
                if (object.body->materialOverride) {
                    const auto& material = *object.body->materialOverride;
                    fixedBox.material = physics::SurfaceMaterial{float(material.friction),float(material.bounce)};
                }
                if (!world.addBox(fixedBox))
                    return fail(error, "Cannot add the stationary body of " + object.placement);
                stationaryObjects_.push_back(i);
            } else {
                if (!bodies_.add(settings, center, bodyOrientation(object), world, index))
                    return fail(error, "Cannot add the body of " + object.placement + " (size, mass or count out of range)");
                bodyObjects_.push_back(i);
                restCenters_.push_back(center);
            }
            endpoints.emplace(object.placement, Endpoint{index, center, object.body->stationary});
        }
        if (object.trigger) {
            physics::TriggerZone zone;
            zone.bounds = triggerBounds(object);
            zone.oriented = triggerShape(object);
            zone.once = object.trigger->once;
            zone.filter = object.trigger->who == "things" ? physics::TriggerFilter::Bodies
                        : object.trigger->who == "any" ? physics::TriggerFilter::Any : physics::TriggerFilter::Player;
            std::size_t index = 0;
            if (!triggers_.add(zone, index)) return fail(error, "Cannot add the trigger zone of " + object.placement);
            triggerObjects_.push_back(i);
        }
    }
    // Resolve after all colliders exist. Static endpoints name the actual
    // source box; dynamic endpoints name a gameplay body, never a proxy.
    for (const auto& joint : joints) {
        const auto a = endpoints.find(joint.a), b = endpoints.find(joint.b);
        if (a == endpoints.end() || b == endpoints.end()) return fail(error, "Cannot resolve joint " + joint.id);
        const auto& first = a->second;
        const auto& second = b->second;
        physics::BodyPose frame;
        frame.position = jointPivot(joint, first.center, second.center);
        const auto type = joint.kind == "hinge" ? physics::JointType::Hinge :
            joint.kind == "slider" ? physics::JointType::Slider :
            joint.kind == "ball" ? physics::JointType::Ball :
            joint.kind == "spring" ? physics::JointType::Spring : physics::JointType::Fixed;
        if (joint.axis == "x") frame.orientation = fromAxisAngle(kPi*.5f, {0,1,0});
        if (joint.axis == "y") frame.orientation = fromAxisAngle(-kPi*.5f, {1,0,0});
        std::optional<physics::HingeLimits> limits;
        if (joint.limitDegrees) {
            const float radians = float(*joint.limitDegrees) * kPi / 180.f;
            limits = physics::HingeLimits{-radians, radians};
        }
        const auto motor = nativeMotor(joint.motor);
        std::optional<physics::SliderLimits> sliderLimits;
        if (joint.travelMeters) sliderLimits = physics::SliderLimits{float((*joint.travelMeters)[0]),float((*joint.travelMeters)[1])};
        std::optional<physics::SliderMotor> sliderMotor;
        if (joint.sliderMotor) sliderMotor = physics::SliderMotor{float(joint.sliderMotor->speedMetersPerSecond),float(joint.sliderMotor->maxForce)};
        std::optional<physics::SpringSettings> spring;
        if (joint.spring) spring = physics::SpringSettings{float(joint.spring->stiffnessNewtonsPerMeter),float(joint.spring->dampingNewtonSecondsPerMeter),float(joint.spring->equilibriumMeters)};
        std::optional<physics::JointBreakLimits> breakLimits;
        if (joint.breakLimits) {
            breakLimits.emplace();
            if (joint.breakLimits->forceNewtons) breakLimits->forceNewtons=float(*joint.breakLimits->forceNewtons);
            if (joint.breakLimits->torqueNewtonMeters) breakLimits->torqueNewtonMeters=float(*joint.breakLimits->torqueNewtonMeters);
        }
        const auto handle = first.stationary ? bodies_.connectToStatic(second.index, first.index, true, type, frame, limits, motor, sliderLimits, sliderMotor, spring, breakLimits)
            : second.stationary ? bodies_.connectToStatic(first.index, second.index, false, type, frame, limits, motor, sliderLimits, sliderMotor, spring, breakLimits)
            : bodies_.connect(first.index, second.index, type, frame, limits, motor, sliderLimits, sliderMotor, spring, breakLimits);
        if (!handle) return fail(error, "Cannot create native joint " + joint.id);
        connections_.push_back({joint, first.stationary ? std::nullopt : std::optional<std::size_t>(first.index),
            second.stationary ? std::nullopt : std::optional<std::size_t>(second.index), *handle, joint.servo, {}});
    }
    error.clear();
    return true;
}

bool PlayObjects::setJointMotor(const std::string& id, const std::optional<project::LevelMotor>& motor, std::string& error) {
    const auto connection = std::find_if(connections_.begin(), connections_.end(), [&](const auto& item) { return item.spec.id == id; });
    if (connection == connections_.end()) return fail(error, "Unknown runtime joint: " + id);
    if (connection->spec.kind != "hinge") return fail(error, "Only hinges accept motors: " + id);
    if (motor && !motor->valid()) return fail(error, "Invalid motor settings");
    if (!bodies_.setHingeMotor(connection->handle, nativeMotor(motor))) return fail(error, "Runtime joint is no longer active: " + id);
    connection->servo.reset();
    error.clear();
    return true;
}

bool PlayObjects::setJointSliderMotor(const std::string& id, const std::optional<project::LevelSliderMotor>& motor, std::string& error) {
    const auto connection = std::find_if(connections_.begin(), connections_.end(), [&](const auto& item) { return item.spec.id == id; });
    if (connection == connections_.end()) return fail(error, "Unknown runtime joint: " + id);
    if (connection->spec.kind != "slider") return fail(error, "Only sliders accept linear motors: " + id);
    if (motor && !motor->valid()) return fail(error, "Invalid slider motor settings");
    std::optional<physics::SliderMotor> nativeMotor;
    if (motor) nativeMotor = physics::SliderMotor{float(motor->speedMetersPerSecond),float(motor->maxForce)};
    if (!bodies_.setSliderMotor(connection->handle, nativeMotor)) return fail(error, "Runtime joint is no longer active: " + id);
    connection->servo.reset();
    error.clear();
    return true;
}

bool PlayObjects::setJointServo(const std::string& id, const std::optional<project::LevelServo>& servo, std::string& error) {
    auto connection = std::find_if(connections_.begin(),connections_.end(),[&](const auto& c){return c.spec.id==id;});
    if (connection==connections_.end()) return fail(error,"Unknown runtime joint: "+id);
    if (connection->spec.kind!="hinge" && connection->spec.kind!="slider") return fail(error,"Joint cannot use a servo");
    if (servo) {
        if (!project::validateServo(connection->spec,*servo,error)) return false;
        for (const auto& rule : servo->actions) {
            const auto count = std::count_if(objects_.begin(),objects_.end(),[&](const auto& object) {
                return object.placement==rule.trigger && object.trigger.has_value();
            });
            if (count!=1) return fail(error,"Unknown or ambiguous runtime trigger: "+rule.trigger);
        }
    }
    if (!bodies_.jointState(connection->handle)) return fail(error,"Runtime joint is no longer active: "+id);
    // When switching modes, end the previous drive before the next tick.
    if (servo || connection->servo) {
        const bool ok = connection->spec.kind=="slider" ?
            bodies_.setSliderMotor(connection->handle,{}) : bodies_.setHingeMotor(connection->handle,{});
        if (!ok) return fail(error,"Runtime joint is no longer active: "+id);
    }
    connection->servo=servo;
    if (servo && !driveServo(*connection)) return fail(error,"Cannot drive joint: "+id);
    error.clear();
    return true;
}

bool PlayObjects::setJointServoTarget(const std::string& id, double target, std::string& error) {
    auto connection = std::find_if(connections_.begin(),connections_.end(),[&](const auto& c){return c.spec.id==id;});
    if (connection==connections_.end()) return fail(error,"Unknown runtime joint: "+id);
    project::LevelServo servo;
    if (connection->servo) servo = *connection->servo;
    else if (connection->spec.servo) servo = *connection->spec.servo;
    else servo.maxSpeed = connection->spec.kind=="slider" ? 1.0 : 90.0;
    servo.target = target;
    return setJointServo(id, servo, error);
}

std::vector<LogicZoneEvent> PlayObjects::logicZoneEvents() const {
    std::vector<LogicZoneEvent> events;
    for (const auto& event : events_) {
        if (event.phase == physics::TriggerPhase::Stay) continue;
        events.push_back({objects_[triggerObjects_[event.zone]].placement, event.phase == physics::TriggerPhase::Enter});
    }
    return events;
}

std::vector<std::string> PlayObjects::playerZones(fuhgl::math::Vec3 feet, const physics::CharacterSettings& player) const {
    // The zone's own occupancy (the same test as its enter event); a zone that
    // bodies may also set off ("any") counts only while the player's box is in it.
    const physics::Aabb box{{feet.x - player.radius, feet.y, feet.z - player.radius},
                            {feet.x + player.radius, feet.y + player.height, feet.z + player.radius}};
    std::vector<std::string> inside;
    for (std::size_t i = 0; i < triggerObjects_.size(); ++i) {
        const auto filter = triggers_.zone(i).filter;
        if (filter == physics::TriggerFilter::Bodies || !triggers_.occupied(i)) continue;
        const auto& object = objects_[triggerObjects_[i]];
        if (filter == physics::TriggerFilter::Any) {
            const auto shape = triggerShape(object);
            if (!(shape ? physics::overlaps(*shape, box) : physics::overlaps(triggerBounds(object), box))) continue;
        }
        if (std::find(inside.begin(), inside.end(), object.placement) == inside.end()) inside.push_back(object.placement);
    }
    return inside;
}

bool PlayObjects::driveServo(Connection& connection) {
    if (!connection.servo) return true;
    const auto state=bodies_.jointState(connection.handle);
    if (!state) return true; // An expired constraint is reported inactive, not recreated.
    const auto& servo=*connection.servo;
    const bool linear=connection.spec.kind=="slider";
    const double current=linear ? state->displacementMeters : state->angleRadians*180.0/kPi;
    double error=servo.target-current;
    // Unbounded hinges use the shortest angular route. Bounded hinges and
    // sliders use a signed coordinate so they never try to cross a stop.
    if (!linear && !connection.spec.limitDegrees) error=std::remainder(error,360.);
    // Proportional velocity control slows down near the target; Bullet still
    // owns contacts, inertia, force limits, and the actual movement.
    const double speed=std::clamp(error*6.0,-servo.maxSpeed,servo.maxSpeed);
    if (linear) return bodies_.setSliderMotor(connection.handle,physics::SliderMotor{float(speed),float(servo.maxEffort)});
    return bodies_.setHingeMotor(connection.handle,physics::HingeMotor{float(speed*kPi/180.),float(servo.maxEffort)});
}

bool PlayObjects::pushPlacement(const std::string& placement, Vec3 delta, std::string& error) {
    if (!std::isfinite(delta.x) || !std::isfinite(delta.y) || !std::isfinite(delta.z) || length(delta) > 50.f)
        return fail(error, "Velocity change must be finite and at most 50 m/s");
    bool found = false;
    for (std::size_t i = 0; i < bodyObjects_.size(); ++i) {
        if (objects_[bodyObjects_[i]].placement != placement) continue;
        found = true;
        if (bodies_.state(i).lost) continue;
        if (!bodies_.push(i, delta)) return fail(error, "Cannot push the body of " + placement);
        error.clear();
        return true;
    }
    return fail(error, found ? "The body of " + placement + " fell out of the world"
                             : "No dynamic body in placement " + placement);
}

std::vector<PhysicsIssue> PlayObjects::check(const std::vector<project::PlacedGameObject>& objects,
                                             const std::vector<project::LevelJoint>& joints, std::size_t limit) {
    std::vector<PhysicsIssue> issues;
    const auto add = [&](PhysicsIssue issue) { if (issues.size() < limit) issues.push_back(std::move(issue)); };
    std::set<std::pair<std::string, std::string>> connected;
    for (const auto& joint : joints) connected.insert(std::minmax(joint.a, joint.b));
    struct Shape { const project::PlacedGameObject* object; physics::BodySettings settings; physics::Aabb box; };
    std::vector<Shape> shapes;
    for (const auto& object : objects) {
        if (!object.body) continue;
        const auto settings = bodySettings(object);
        if (!settings.valid()) continue;
        const Vec3 center = bodyCenter(object);
        const auto box = settings.shape == physics::BodyShape::Ball
            ? physics::Aabb{center - settings.halfExtents, center + settings.halfExtents}
            : physics::OrientedBox{center, settings.halfExtents, bodyOrientation(object)}.enclosing();
        shapes.push_back({&object, settings, box});
        const float smallest = std::min({settings.halfExtents.x, settings.halfExtents.y, settings.halfExtents.z});
        if (!object.body->stationary && !object.body->continuousCollision && smallest < .1f)
            add({"tunneling_risk", {object.placement}, {},
                 "Small body (under 20 cm) with continuous collision off can pass through thin walls when fast; enable ccd."});
    }
    constexpr float tolerance = .02f; // resting contact and rounding are not overlaps
    for (std::size_t i = 0; i < shapes.size(); ++i)
        for (std::size_t j = i + 1; j < shapes.size(); ++j) {
            const auto& a = shapes[i];
            const auto& b = shapes[j];
            if (a.object->body->stationary && b.object->body->stationary) continue;
            if (a.object->placement == b.object->placement) continue;
            if (connected.count(std::minmax(a.object->placement, b.object->placement))) continue;
            bool overlap = true;
            for (int axis = 0; axis < 3; ++axis)
                overlap = overlap && std::min(a.box.maximum[axis], b.box.maximum[axis]) -
                                     std::max(a.box.minimum[axis], b.box.minimum[axis]) > tolerance;
            if (overlap)
                add({"start_overlap", {a.object->placement, b.object->placement}, {},
                     "Bodies start inside each other and will be pushed apart violently; move them apart "
                     "(conservative bounding-box test, rotated shapes may only touch)."});
        }
    for (const auto& joint : joints) {
        const auto mass = [&](const std::string& placement) -> std::optional<float> {
            for (const auto& shape : shapes)
                if (shape.object->placement == placement && !shape.object->body->stationary) return shape.settings.mass;
            return {};
        };
        const auto ma = mass(joint.a), mb = mass(joint.b);
        if (ma && mb && std::max(*ma, *mb) > 100.f * std::min(*ma, *mb))
            add({"mass_ratio", {joint.a, joint.b}, joint.id,
                 "Connected bodies differ in mass by more than 100x; the solver becomes soft or jittery. "
                 "Bring the masses closer or connect the light body to a fixed anchor."});
    }
    return issues;
}

std::optional<physics::RayHit> PlayObjects::raycast(const physics::CollisionWorld& world, Vec3 start, Vec3 end,
                                                    physics::LayerMask mask) const {
    if (const auto hit = bodies_.debugRaycast(world, start, end, mask)) return hit->hit;
    return {};
}

bool PlayObjects::occupied(const physics::CollisionWorld& world, const physics::Aabb& box, physics::LayerMask mask) const {
    return bodies_.occupied(world, box, mask);
}

bool PlayObjects::alignPlayer(physics::CollisionWorld& world, const physics::CharacterController& controller,
                              physics::CharacterState& character) {
    if (!bodies_.usingBullet()) return true;
    auto* solver = bodies_.queryWorld(world);
    return solver && controller.alignNative(world, *solver, character);
}

bool PlayObjects::canOccupyPlayer(physics::CollisionWorld& world, const physics::CharacterController& desired,
                                  const physics::CharacterState& character) {
    if (!bodies_.usingBullet())
        return world.chunksReady(character.feet.x, character.feet.z, desired.settings().radius) &&
               desired.stands(world, character);
    auto* solver = bodies_.queryWorld(world);
    return solver && desired.canOccupyNative(world, *solver, character);
}

bool PlayObjects::movePlayer(physics::CollisionWorld& world, const physics::CharacterController& controller,
                             physics::CharacterState& character, Vec2 movement, bool jump, float seconds) {
    if (!bodies_.usingBullet()) return controller.step(world, character, movement, jump, seconds);
    auto* solver = bodies_.queryWorld(world);
    return solver && controller.stepNative(world, *solver, character, movement, jump, seconds);
}

bool PlayObjects::step(physics::CollisionWorld& world, float seconds, Vec3 feet, const physics::CharacterSettings& player,
                       Vec2 move, std::uint64_t tick) {
    return stepImpl(world, seconds, feet, player, move, tick, nullptr, nullptr);
}

bool PlayObjects::tickPlayer(physics::CollisionWorld& world, const physics::CharacterController& controller,
                             physics::CharacterState& character, Vec2 movement, bool jump,
                             float seconds, std::uint64_t tick) {
    playerSupportPlacement_.clear();
    if (!movePlayer(world, controller, character, movement, jump, seconds)) return false;
    return stepImpl(world, seconds, character.feet, controller.settings(), movement, tick, &character, &controller);
}

bool PlayObjects::stepImpl(physics::CollisionWorld& world, float seconds, Vec3 feet,
                           const physics::CharacterSettings& player, Vec2 move, std::uint64_t tick,
                           physics::CharacterState* character, const physics::CharacterController* controller) {
    const physics::Aabb body{feet - Vec3{player.radius, 0.f, player.radius},
                             feet + Vec3{player.radius, player.height, player.radius}};
    auto* solver = bodies_.usingBullet() ? bodies_.queryWorld(world) : nullptr;
    if (bodies_.usingBullet() && !solver) return false;
    // After player input and before the solver tick, keep only a genuine
    // walkable contact with one of our live dynamic bodies. A jump or step
    // off already cleared grounded; neither can remain attached.
    physics::BodyHandle support;
    std::optional<physics::BodyPose> supportPose;
    if (solver && character && controller) {
        const auto contact = controller->nativeSupport(*solver, *character);
        if (contact && bodies_.bodyIndex(contact->body)) {
            const auto pose = solver->state(contact->body);
            if (pose) { support = contact->body; supportPose = pose->pose; }
        }
    }
    // Walking into a body pushes it along: light things faster than heavy ones.
    // Native mode probes the real capsule, not the conservative follower AABB.
    const float amount = std::sqrt(move.x * move.x + move.y * move.y);
    if (amount > 0.01f) {
        const Vec3 direction{move.x / amount, 0.f, move.y / amount};
        const physics::Aabb probe{body.minimum + direction * 0.15f + Vec3{0.f, 0.05f, 0.f},
                                  body.maximum + direction * 0.15f};
        const auto push = [&](std::size_t i) {
            const auto& settings = bodies_.settings(i);
            const float target = player.walkSpeed * std::min(amount, 1.f) *
                std::clamp(2.f / settings.mass, 0.15f, settings.shape == physics::BodyShape::Ball ? 1.8f : 1.1f);
            const float along = dot(bodies_.state(i).velocity, direction);
            if (along < target) bodies_.push(i, direction * (target - along));
        };
        if (solver) {
            auto capsule = physics::CharacterController(player).capsuleAt(feet + direction * .15f);
            capsule.mask = physics::dynamicLayer;
            for (const auto handle : solver->overlap(capsule))
                if (handle != support)
                    if (const auto index = bodies_.bodyIndex(handle)) push(*index);
        } else {
            for (std::size_t i = 0; i < bodies_.count(); ++i)
                if (!bodies_.state(i).lost && physics::overlaps(probe, bodies_.bounds(i))) push(i);
        }
    }
    for (auto& connection : connections_) if (!driveServo(connection)) return false;
    if (!bodies_.step(world, seconds, &body, solver != nullptr, support)) return false;
    if (solver) for (const auto& event:solver->jointBreakEvents()) {
        auto connection=std::find_if(connections_.begin(),connections_.end(),
            [&](const auto& item){return item.handle==event.joint;});
        if (connection==connections_.end() || connection->broken) continue;
        connection->broken=event;
        connection->servo.reset(); // no later trigger may re-drive an expired handle
        jointBreakEvents_.push_back({tick,connection->spec.id,connection->spec.a,connection->spec.b,event});
    }
    // Use solved poses, not motor targets or linear-velocity guesses.
    // Update the native proxy before querying trigger zones.
    if (supportPose && (!controller->carryNative(world, *solver, *character, support, *supportPose) ||
                        !bodies_.synchronizePlayerProxy(character->feet))) return false;
    if (solver && character && controller) {
        const auto finalContact = controller->nativeSupport(*solver, *character);
        if (finalContact)
            if (const auto index = bodies_.bodyIndex(finalContact->body))
                playerSupportPlacement_ = objects_[bodyObjects_[*index]].placement;
    }
    impacts_ += bodies_.impacts().size();
    events_.clear();
    if (solver) triggers_.updateNative(*solver, events_, true);
    else triggers_.update(&body, &bodies_, events_, true);
    for (const auto& event : events_) {
        // Trigger events arrive in stable zone order. If several rules
        // select different targets in a single tick, the last event wins.
        // Apply on the next physics tick, not by teleporting the body.
        if (event.phase != physics::TriggerPhase::Stay) {
            const auto& trigger = objects_[triggerObjects_[event.zone]].placement;
            const char* phase = event.phase == physics::TriggerPhase::Enter ? "enter" : "exit";
            for (auto& connection : connections_) if (connection.servo)
                for (const auto& rule : connection.servo->actions)
                    if (rule.trigger==trigger && rule.phase==phase) connection.servo->target=rule.target;
        }
        if (event.enter) {
            const auto& object = objects_[triggerObjects_[event.zone]];
            messages_.push_back({tick, object.placement, object.trigger->message});
        }
    }
    return true;
}

Vec3 PlayObjects::placementOffset(const std::string& placement) const noexcept {
    for (std::size_t i = 0; i < bodyObjects_.size(); ++i)
        if (objects_[bodyObjects_[i]].placement == placement) return bodies_.state(i).center - restCenters_[i];
    return {};
}

} // namespace fuhgame::runtime
