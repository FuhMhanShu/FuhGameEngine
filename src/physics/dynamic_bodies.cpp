#include <fuhgame/physics/dynamic_bodies.hpp>

#include <algorithm>
#include <cmath>
#include <map>

namespace fuhgame::physics {
namespace {
using namespace fuhgl::math;

bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
float& axisOf(Vec3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
float axisOf(const Vec3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
Vec3 unitAxis(int i, float sign) { return i == 0 ? Vec3{sign, 0, 0} : i == 1 ? Vec3{0, sign, 0} : Vec3{0, 0, sign}; }

Vec3 halfOf(const BodySettings& s) {
    return s.shape == BodyShape::Ball ? Vec3{s.halfExtents.x, s.halfExtents.x, s.halfExtents.x} : s.halfExtents;
}

/// Smallest separation of two overlapping boxes: normal points from b to a.
bool separation(const Aabb& a, const Aabb& b, Vec3& normal, float& depth) {
    depth = 1e30f;
    for (int i = 0; i < 3; ++i) {
        const float push = axisOf(b.maximum, i) - axisOf(a.minimum, i); // move a toward +
        const float pull = axisOf(a.maximum, i) - axisOf(b.minimum, i); // move a toward -
        if (push <= 0.f || pull <= 0.f) return false;
        if (push < depth) { depth = push; normal = unitAxis(i, 1.f); }
        if (pull < depth) { depth = pull; normal = unitAxis(i, -1.f); }
    }
    return true;
}
} // namespace

const char* bodyShapeName(BodyShape shape) noexcept {
    switch (shape) {
    case BodyShape::Box: return "box";
    case BodyShape::Ball: return "ball";
    case BodyShape::Capsule: return "capsule";
    case BodyShape::Cylinder: return "cylinder";
    }
    return "unknown";
}

bool BodySettings::valid() const noexcept {
    switch (shape) {
    case BodyShape::Box: case BodyShape::Ball: break;
    case BodyShape::Capsule:
        if (halfExtents.y < halfExtents.x) return false;
        [[fallthrough]];
    case BodyShape::Cylinder:
        if (halfExtents.x != halfExtents.z) return false;
        break;
    default: return false;
    }
    const auto h = halfOf(*this);
    return finite(h) && h.x >= 0.05f && h.y >= 0.05f && h.z >= 0.05f && h.x <= 50.f && h.y <= 50.f && h.z <= 50.f &&
           mass >= 0.05f && mass <= 1000.f && bounce >= 0.f && bounce <= 1.f && friction >= 0.f && friction <= 1.f;
}

bool DynamicBodies::enableBullet(CollisionWorld& source) {
    if (!bodies_.empty() || bullet_) return false;
    auto solver = World::create();
    if (!solver) return false;
    bullet_ = std::make_unique<BulletRuntime>(source, std::move(solver));
    return true;
}

World* DynamicBodies::queryWorld(CollisionWorld& source) {
    if (!bullet_ || &bullet_->source != &source || !bullet_->bridge.synchronize()) return nullptr;
    return bullet_->world.get();
}

std::optional<std::size_t> DynamicBodies::bodyIndex(BodyHandle handle) const noexcept {
    if (!handle || !bullet_) return {};
    for (std::size_t index = 0; index < bodies_.size(); ++index)
        if (bodies_[index].handle == handle && !bodies_[index].state.lost) return index;
    return {};
}

std::optional<DynamicBodies::DebugRayHit> DynamicBodies::debugRaycast(const CollisionWorld& source,
        Vec3 start, Vec3 end, LayerMask mask) const {
    if (!finite(start) || !finite(end) || !mask || lengthSq(end-start)<1e-12f) return {};
    if (bullet_) {
        if (&source != &bullet_->source) return {};
        const auto hit = bullet_->world->raycast(start,end,mask);
        if (!hit) return {};
        return DebugRayHit{{hit->fraction,hit->position,hit->normal,hit->layer},bodyIndex(hit->body)};
    }
    RayHit hit;
    if (!source.raycast(start,end,hit,mask)) return {};
    return DebugRayHit{hit,{}};
}

bool DynamicBodies::occupied(const CollisionWorld& source, const Aabb& box, LayerMask mask) const {
    if (!mask || !finite(box.minimum) || !finite(box.maximum)) return false;
    const Vec3 half = (box.maximum - box.minimum) * 0.5f;
    if (!(half.x > 0.f && half.y > 0.f && half.z > 0.f)) return false;
    if (bullet_) {
        if (&source != &bullet_->source) return false;
        RigidBodyDescription shape;
        shape.motion = MotionType::Static;
        shape.collider = ColliderType::Box;
        shape.pose.position = box.minimum + half;
        shape.halfExtents = half;
        shape.layer = allLayers;
        shape.mask = mask;
        return !bullet_->world->overlap(shape).empty();
    }
    if (!(mask & dynamicLayer)) return false;
    for (std::size_t i = 0; i < bodies_.size(); ++i) {
        if (bodies_[i].state.lost) continue;
        const Aabb b = bounds(i);
        if (b.minimum.x < box.maximum.x && b.maximum.x > box.minimum.x &&
            b.minimum.y < box.maximum.y && b.maximum.y > box.minimum.y &&
            b.minimum.z < box.maximum.z && b.maximum.z > box.minimum.z) return true;
    }
    return false;
}

std::optional<JointHandle> DynamicBodies::connect(std::size_t a, std::size_t b, JointType type,
        const BodyPose& frame, std::optional<HingeLimits> limits, std::optional<HingeMotor> motor,
        std::optional<SliderLimits> sliderLimits, std::optional<SliderMotor> sliderMotor, std::optional<SpringSettings> spring, std::optional<JointBreakLimits> breakLimits) {
    if (!bullet_ || a >= bodies_.size() || b >= bodies_.size() || a == b ||
        bodies_[a].state.lost || bodies_[b].state.lost) return {};
    JointDescription description;
    description.type = type;
    description.a = bodies_[a].handle;
    description.b = bodies_[b].handle;
    description.worldFrame = frame;
    description.hingeLimits = limits;
    description.motor = motor;
    description.sliderLimits = sliderLimits;
    description.sliderMotor = sliderMotor;
    description.spring = spring;
    description.breakLimits = breakLimits;
    return bullet_->world->addJoint(description);
}

std::optional<JointHandle> DynamicBodies::connectToStatic(std::size_t dynamic, std::size_t staticBox,
        bool staticFirst, JointType type, const BodyPose& frame, std::optional<HingeLimits> limits, std::optional<HingeMotor> motor,
        std::optional<SliderLimits> sliderLimits, std::optional<SliderMotor> sliderMotor, std::optional<SpringSettings> spring, std::optional<JointBreakLimits> breakLimits) {
    if (!bullet_ || dynamic >= bodies_.size() || bodies_[dynamic].state.lost ||
        !bullet_->bridge.synchronize()) return {};
    const auto anchor = bullet_->bridge.boxHandle(staticBox);
    if (!anchor) return {};
    JointDescription description;
    description.type = type;
    description.a = staticFirst ? *anchor : bodies_[dynamic].handle;
    description.b = staticFirst ? bodies_[dynamic].handle : *anchor;
    description.worldFrame = frame;
    description.hingeLimits = limits;
    description.motor = motor;
    description.sliderLimits = sliderLimits;
    description.sliderMotor = sliderMotor;
    description.spring = spring;
    description.breakLimits = breakLimits;
    return bullet_->world->addJoint(description);
}

bool DynamicBodies::setHingeMotor(JointHandle handle, std::optional<HingeMotor> motor) {
    return bullet_ && bullet_->world->setHingeMotor(handle, motor);
}

bool DynamicBodies::setSliderMotor(JointHandle handle, std::optional<SliderMotor> motor) {
    return bullet_ && bullet_->world->setSliderMotor(handle, motor);
}

std::optional<JointState> DynamicBodies::jointState(JointHandle handle) const noexcept {
    return bullet_ ? bullet_->world->jointState(handle) : std::nullopt;
}

bool DynamicBodies::add(const BodySettings& settings, Vec3 center, CollisionWorld& world, std::size_t& index) {
    return add(settings, center, Quat{}, world, index);
}

bool DynamicBodies::add(const BodySettings& settings, Vec3 center, Quat orientation, CollisionWorld& world,
                        std::size_t& index) {
    const float norm = orientation.x * orientation.x + orientation.y * orientation.y +
                       orientation.z * orientation.z + orientation.w * orientation.w;
    if (!settings.valid() || !finite(center) || bodies_.size() >= maxBodies || !std::isfinite(norm) ||
        std::fabs(norm - 1.f) > 1e-3f || (bullet_ && &world != &bullet_->source)) return false;
    Body body;
    body.settings = settings;
    body.state.center = center;
    if (bullet_) body.state.orientation = normalize(orientation);
    body.box = world.boxes().size();
    const auto h = halfOf(settings);
    if (bullet_) {
        RigidBodyDescription description;
        switch (settings.shape) {
        case BodyShape::Box: description.collider = ColliderType::Box; break;
        case BodyShape::Ball: description.collider = ColliderType::Sphere; break;
        case BodyShape::Capsule: description.collider = ColliderType::Capsule; break;
        case BodyShape::Cylinder: description.collider = ColliderType::Cylinder; break;
        }
        description.halfExtents = h;
        description.radius = h.x;
        description.height = std::max(0.f, 2.f * (h.y - h.x)); // capsule straight section
        description.pose.position = center;
        description.pose.orientation = body.state.orientation;
        description.mass = settings.mass;
        description.restitution = settings.bounce;
        description.friction = settings.friction;
        description.continuousCollision = settings.continuousCollision;
        const auto handle = bullet_->world->add(description);
        if (!handle) return false;
        body.handle = *handle;
    }
    const Aabb follower = bullet_ && settings.shape != BodyShape::Ball ? OrientedBox{center, h, body.state.orientation}.enclosing() : Aabb{center - h, center + h};
    if (!world.addBox({follower, dynamicLayer})) {
        if (bullet_) bullet_->world->remove(body.handle);
        return false;
    }
    index = bodies_.size();
    bodies_.push_back(body);
    return true;
}

Aabb DynamicBodies::bounds(std::size_t index) const noexcept {
    const auto& body = bodies_[index];
    auto h = halfOf(body.settings);
    // Legacy compatibility, camera and door queries use CPU AABBs. Enclose the actual
    // rotated box using the absolute rotation matrix (a sphere is invariant).
    if (bullet_ && body.settings.shape != BodyShape::Ball) {
        const auto rotation = toMat3(body.state.orientation);
        const Vec3 local = h;
        for (int row = 0; row < 3; ++row)
            h[row] = std::fabs(rotation(0, row)) * local.x +
                     std::fabs(rotation(1, row)) * local.y + std::fabs(rotation(2, row)) * local.z;
    }
    return {body.state.center - h, body.state.center + h};
}

std::size_t DynamicBodies::movingCount() const noexcept {
    return std::size_t(std::count_if(bodies_.begin(), bodies_.end(), [](const Body& b) {
        return !b.state.lost && (length(b.state.velocity) > 0.05f || length(b.state.angularVelocity) > 0.05f); }));
}

bool DynamicBodies::restore(std::size_t index, const BodyState& saved, CollisionWorld& world) {
    if (index >= bodies_.size() || !finite(saved.center) || !finite(saved.velocity) || !finite(saved.angularVelocity) ||
        (bullet_ && &world != &bullet_->source)) return false;
    auto& body = bodies_[index];
    if (body.state.lost) return saved.lost;
    if (saved.lost) {
        if (bullet_ && body.handle) bullet_->world->remove(body.handle);
        body.handle = {};
        body.state = saved;
        body.state.velocity = body.state.angularVelocity = {};
        return world.setBoxLayer(body.box, 0);
    }
    BodyState next = saved;
    if (bullet_) {
        const float norm = next.orientation.x * next.orientation.x + next.orientation.y * next.orientation.y +
                           next.orientation.z * next.orientation.z + next.orientation.w * next.orientation.w;
        if (!std::isfinite(norm) || norm < 0.5f) return false;
        next.orientation = normalize(next.orientation);
        if (!bullet_->world->setPose(body.handle, {next.center, next.orientation}) ||
            !bullet_->world->setVelocity(body.handle, next.velocity, next.angularVelocity)) return false;
    } else {
        next.orientation = Quat{};
        next.angularVelocity = {};
    }
    body.state = next;
    return world.setBoxBounds(body.box, bounds(index));
}

bool DynamicBodies::push(std::size_t index, Vec3 delta) noexcept {
    if (index >= bodies_.size() || !finite(delta) || bodies_[index].state.lost) return false;
    auto& body = bodies_[index];
    if (bullet_) {
        if (!bullet_->world->applyImpulse(body.handle, delta * body.settings.mass)) return false;
    }
    body.state.velocity = body.state.velocity + delta;
    return true;
}

void DynamicBodies::contact(Body& body, Vec3 normal, std::size_t index, const SurfaceMaterial* surface) {
    auto& v = body.state.velocity;
    const float into = dot(v, normal);
    if (into < 0.f) {
        if (-into > 1.f) impacts_.push_back({index, -into});
        // Slow contacts settle instead of jittering; fast ones bounce.
        const float restitution = -into > 0.6f ? body.settings.bounce * (surface ? surface->restitution : 1.f) : 0.f;
        v = v - normal * (into * (1.f + restitution));
    }
    if (normal.y > 0.6f) {
        body.state.grounded = true;
        const float scale = surface ? surface->friction : 1.f;
        // A body resting on several surfaces uses the greatest support
        // friction in this lightweight approximation, independent of order.
        body.groundFrictionScale = body.contactedGround ? std::max(body.groundFrictionScale,scale) : scale;
        body.contactedGround = true;
    }
}

void DynamicBodies::collideWorld(Body& body, const CollisionWorld& world, const Aabb* obstacle, std::size_t index) {
    auto& p = body.state.center;
    const auto h = halfOf(body.settings);
    const LayerMask mask = allLayers & ~dynamicLayer;
    // Terrain heightfield under the center.
    TerrainSample sample;
    if (world.sampleTerrain(p.x, p.z, sample) && p.y - h.y < sample.height) {
        p.y = sample.height + h.y;
        contact(body, sample.normal, index);
    }
    // Mesh floors (dungeons, streets): a ray from the center to the bottom.
    RayHit hit;
    if (world.raycastMeshes(p, p - Vec3{0.f, h.y, 0.f}, hit, mask, 0.5f) && hit.normal.y > 0.f) {
        p.y = hit.position.y + h.y;
        contact(body, hit.normal, index);
    }
    // Mesh walls: rays along the horizontal motion at mid and low height.
    for (int i : {0, 2}) {
        const float speed = axisOf(body.state.velocity, i);
        if (speed == 0.f) continue;
        const float sign = speed > 0.f ? 1.f : -1.f;
        for (float lift : {0.f, -0.6f * h.y}) {
            const Vec3 start = p + Vec3{0.f, lift, 0.f};
            if (world.raycastMeshes(start, start + unitAxis(i, sign * axisOf(h, i)), hit, mask) && std::fabs(hit.normal.y) < 0.7f) {
                axisOf(p, i) = axisOf(hit.position, i) - sign * axisOf(h, i);
                contact(body, unitAxis(i, -sign), index);
                break;
            }
        }
    }
    // Static boxes and the kinematic obstacle: push out along the smallest overlap.
    auto separate = [&](const Aabb& box, const SurfaceMaterial* surface = nullptr) {
        Vec3 normal{};
        float depth = 0.f;
        if (!separation({p - h, p + h}, box, normal, depth)) return;
        p = p + normal * depth;
        contact(body, normal, index, surface);
    };
    for (const auto& box : world.boxes())
        if (box.layer & mask) separate(box.bounds, box.material ? &*box.material : nullptr);
    if (obstacle) separate(*obstacle);
}

void DynamicBodies::collidePairs() {
    for (std::size_t a = 0; a < bodies_.size(); ++a)
        for (std::size_t b = a + 1; b < bodies_.size(); ++b) {
            auto& A = bodies_[a];
            auto& B = bodies_[b];
            if (A.state.lost || B.state.lost) continue;
            Vec3 normal{}; // from A to B
            float depth = 0.f;
            if (A.settings.shape == BodyShape::Ball && B.settings.shape == BodyShape::Ball) {
                const Vec3 d = B.state.center - A.state.center;
                const float distance = length(d), reach = A.settings.halfExtents.x + B.settings.halfExtents.x;
                if (distance >= reach) continue;
                normal = distance > 1e-5f ? d * (1.f / distance) : Vec3{0, 1, 0};
                depth = reach - distance;
            } else {
                Vec3 out{};
                if (!separation(bounds(b), bounds(a), out, depth)) continue;
                normal = out;
            }
            float ia = 1.f / A.settings.mass, ib = 1.f / B.settings.mass;
            // Stacking: a body resting on the ground carries the one on top like a floor.
            if (normal.y > 0.6f && A.state.grounded && !B.state.grounded) ia = 0.f;
            if (normal.y < -0.6f && B.state.grounded && !A.state.grounded) ib = 0.f;
            A.state.center = A.state.center - normal * (depth * ia / (ia + ib));
            B.state.center = B.state.center + normal * (depth * ib / (ia + ib));
            const float closing = dot(B.state.velocity - A.state.velocity, normal);
            if (closing < 0.f) {
                if (-closing > 1.f) { impacts_.push_back({a, -closing}); impacts_.push_back({b, -closing}); }
                const float e = -closing > 0.6f ? std::min(A.settings.bounce, B.settings.bounce) : 0.f;
                const float j = -(1.f + e) * closing / (ia + ib);
                A.state.velocity = A.state.velocity - normal * (j * ia);
                B.state.velocity = B.state.velocity + normal * (j * ib);
            }
            if (normal.y > 0.6f) B.state.grounded = true;
            if (normal.y < -0.6f) A.state.grounded = true;
        }
}

bool DynamicBodies::step(CollisionWorld& world, float seconds, const Aabb* obstacle, bool capsule, BodyHandle support) {
    if (!(seconds > 0.f && seconds <= 0.1f)) return false;
    impacts_.clear();
    debugContacts_.clear(); debugContactCount_=0; debugContactSeconds_=0.f;
    if (bullet_) return stepBullet(world, seconds, obstacle, capsule, support);
    if (support) return false;
    // Substeps: no body moves more than a third of its smallest half extent.
    int substeps = 1;
    for (const auto& body : bodies_) {
        if (body.state.lost) continue;
        const auto h = halfOf(body.settings);
        const float travel = (length(body.state.velocity) + gravity * seconds) * seconds;
        const float limit = std::max(0.02f, std::min({h.x, h.y, h.z}) / 3.f);
        substeps = std::max(substeps, int(std::ceil(travel / limit)));
    }
    substeps = std::min(substeps, 16);
    const float dt = seconds / float(substeps);
    std::vector<bool> grounded(bodies_.size(), false);
    for (auto& body : bodies_) { body.groundFrictionScale = 1.f; body.contactedGround = false; }
    for (int s = 0; s < substeps; ++s) {
        for (std::size_t i = 0; i < bodies_.size(); ++i) {
            auto& body = bodies_[i];
            if (body.state.lost) continue;
            body.state.grounded = false;
            body.state.velocity.y -= gravity * dt;
            body.state.center = body.state.center + body.state.velocity * dt;
            collideWorld(body, world, obstacle, i);
        }
        collidePairs();
        for (std::size_t i = 0; i < bodies_.size(); ++i) grounded[i] = grounded[i] || bodies_[i].state.grounded;
    }
    for (std::size_t i = 0; i < bodies_.size(); ++i) {
        auto& body = bodies_[i];
        if (body.state.lost) continue;
        body.state.grounded = grounded[i];
        auto& v = body.state.velocity;
        if (body.state.grounded) {
            // Ground friction slows horizontal motion; balls roll far.
            const float speed = std::sqrt(v.x * v.x + v.z * v.z);
            const float slow = body.settings.friction * body.groundFrictionScale * gravity * seconds * (body.settings.shape == BodyShape::Ball ? 0.08f : 1.f);
            const float keep = speed > slow ? (speed - slow) / speed : 0.f;
            v.x *= keep; v.z *= keep;
            if (length(v) < 0.05f) v = {};
        }
        if (body.state.center.y < -1000.f || !finite(body.state.center)) {
            body.state.lost = true;
            body.state.velocity = {};
            world.setBoxLayer(body.box, 0);
            continue;
        }
        if (!world.setBoxBounds(body.box, bounds(i))) return false;
    }
    return true;
}


bool DynamicBodies::synchronizePlayerProxy(Vec3 feet) {
    if (!bullet_) return true;
    auto& runtime = *bullet_;
    if (!runtime.player) return false;
    const auto current = runtime.world->state(runtime.player);
    if (!current) return false;
    const BodyPose pose{feet + Vec3{0, runtime.playerHalf.y, 0}, {}};
    if (lengthSq(pose.position - current->pose.position) < 1e-12f) return true;
    return runtime.world->setPose(runtime.player, pose);
}


bool DynamicBodies::stepBullet(CollisionWorld& source, float seconds, const Aabb* obstacle, bool capsule, BodyHandle support) {
    auto& runtime = *bullet_;
    if (&source != &runtime.source || (obstacle && !obstacle->valid())) return false;
    auto& solver = *runtime.world;
    // A single native world owns all dynamic bodies, plus the static-world
    // mirror. CPU character followers are excluded by StaticWorldBridge.
    if (!runtime.bridge.synchronize()) return false;
    if (obstacle) {
        const Vec3 half = (obstacle->maximum - obstacle->minimum) * .5f;
        const BodyPose pose{obstacle->minimum + half, {}};
        if (!runtime.player || lengthSq(half - runtime.playerHalf) > 1e-8f || runtime.playerCapsule != capsule) {
            if (runtime.player) solver.remove(runtime.player);
            runtime.player = {};
            RigidBodyDescription proxy;
            proxy.motion = MotionType::Kinematic;
            proxy.pose = pose;
            proxy.halfExtents = half;
            if (capsule) {
                if (std::fabs(half.x - half.z) > .001f || half.y < half.x) return false;
                proxy.collider = ColliderType::Capsule;
                proxy.radius = half.x;
                proxy.height = 2.f * (half.y - half.x);
            }
            proxy.layer = characterLayer;
            proxy.mask = dynamicLayer;
            proxy.restitution = 1.f;
            const auto handle = solver.add(proxy);
            if (!handle) return false;
            runtime.player = *handle;
            runtime.playerHalf = half;
            runtime.playerCapsule = capsule;
        } else if (!solver.setKinematicTarget(runtime.player, pose)) return false;
    } else if (runtime.player) {
        solver.remove(runtime.player);
        runtime.player = {};
    }
    if (support ? !solver.stepWithSupport(seconds, runtime.player, support) : !solver.step(seconds)) return false;
    // Consume the solver's contacts once. The normal, not vertical velocity,
    // distinguishes real support from the apex of a jump. Sum impulses per
    // body as a mass-normalized impact estimate for existing sound events.
    std::map<std::uint64_t, std::size_t> indices;
    std::vector<float> impactSpeed(bodies_.size(), 0.f);
    for (std::size_t i = 0; i < bodies_.size(); ++i) {
        auto& body = bodies_[i];
        if (body.state.lost) continue;
        const auto state = solver.state(body.handle);
        if (!state) return false;
        body.state.center = state->pose.position;
        body.state.orientation = state->pose.orientation;
        body.state.velocity = state->linearVelocity;
        body.state.angularVelocity = state->angularVelocity;
        body.state.grounded = false;
        if (body.state.center.y < -1000.f || !finite(body.state.center)) {
            body.state.lost = true;
            body.state.velocity = {};
            body.state.angularVelocity = {};
            solver.remove(body.handle);
            body.handle = {};
            source.setBoxLayer(body.box, 0);
            continue;
        }
        if (!source.setBoxBounds(body.box, bounds(i))) return false;
        indices.emplace(body.handle.value, i);
    }
    const auto record = [&](BodyHandle handle, float normalY, float impulse) {
        const auto it = indices.find(handle.value);
        if (it == indices.end()) return;
        auto& body = bodies_[it->second];
        if (normalY > .6f) body.state.grounded = true;
        impactSpeed[it->second] += impulse / body.settings.mass;
    };
    const auto contacts = solver.contacts();
    debugContactCount_=contacts.size();
    debugContactSeconds_=seconds;
    // Keep diagnostics bounded, without truncating the contacts used by
    // gameplay support/impact calculations below.
    debugContacts_.assign(contacts.begin(),contacts.begin()+std::min(contacts.size(),debugContactLimit));
    for (const auto& contact : contacts) {
        record(contact.a, contact.normalOnB.y, contact.normalImpulse);
        record(contact.b, -contact.normalOnB.y, contact.normalImpulse);
    }
    for (std::size_t i = 0; i < impactSpeed.size(); ++i)
        if (impactSpeed[i] > 1.f) impacts_.push_back({i, impactSpeed[i]});
    return true;
}

} // namespace fuhgame::physics
