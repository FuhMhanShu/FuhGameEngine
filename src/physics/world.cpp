#include <fuhgame/physics/world.hpp>

#include <cmath>

namespace fuhgame::physics {
namespace {
// Explicit finite bounds keep invalid authored/settings values out of the
// native solver. Bounds are deliberately larger than the current world scale.
bool bounded(float value, float minimum, float maximum) noexcept {
    return std::isfinite(value) && value >= minimum && value <= maximum;
}
bool vectorValid(fuhgl::math::Vec3 value) noexcept {
    return bounded(value.x, -1e6f, 1e6f) && bounded(value.y, -1e6f, 1e6f)
        && bounded(value.z, -1e6f, 1e6f);
}
} // namespace

bool WorldSettings::valid() const noexcept { return vectorValid(gravity); }

bool BodyPose::valid() const noexcept {
    const auto& q = orientation;
    const double squaredNorm = double(q.x)*q.x + double(q.y)*q.y + double(q.z)*q.z + double(q.w)*q.w;
    return vectorValid(position) && std::isfinite(squaredNorm)
        && squaredNorm >= 1e-12 && squaredNorm <= 1e12;
}

bool RigidBodyDescription::valid() const noexcept {
    if (!pose.valid() || !bounded(mass, 0.f, 1e6f)
        || !bounded(friction, 0.f, 1.f) || !bounded(restitution, 0.f, 1.f)
        || !bounded(linearDamping, 0.f, 1.f) || !bounded(angularDamping, 0.f, 1.f)
        || layer == 0) return false;
    switch (motion) {
    case MotionType::Dynamic: if (mass < 1e-3f) return false; break;
    case MotionType::Static: case MotionType::Kinematic: break;
    default: return false;
    }
    const auto extentValid = [](float value) { return bounded(value, .001f, 1e5f); };
    switch (collider) {
    case ColliderType::Sphere: return extentValid(radius);
    case ColliderType::Capsule: return extentValid(radius) && bounded(height, 0.f, 1e5f);
    case ColliderType::Cylinder:
        if (halfExtents.x != halfExtents.z) return false;
        [[fallthrough]];
    case ColliderType::Box:
        return extentValid(halfExtents.x) && extentValid(halfExtents.y) && extentValid(halfExtents.z);
    }
    return false;
}

#ifdef FUHGAME_HAS_BULLET
std::unique_ptr<World> createBulletWorld(const WorldSettings& settings);
#endif

bool World::backendAvailable(WorldBackend backend) noexcept {
#ifdef FUHGAME_HAS_BULLET
    return backend == WorldBackend::Bullet;
#else
    (void)backend;
    return false;
#endif
}

std::unique_ptr<World> World::create(const WorldSettings& settings, WorldBackend backend) {
    if (!settings.valid() || !backendAvailable(backend)) return nullptr;
#ifdef FUHGAME_HAS_BULLET
    return createBulletWorld(settings);
#else
    return nullptr;
#endif
}
} // namespace fuhgame::physics
