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

bool HingeMotor::valid() const noexcept {
    constexpr float maxSpeed = 6.28318530717958647692f;
    return bounded(radiansPerSecond, -maxSpeed, maxSpeed) && bounded(maxTorque, .01f, 100000.f);
}

bool SliderLimits::valid() const noexcept {
    return bounded(lowerMeters, -1000.f, 0.f) && bounded(upperMeters, 0.f, 1000.f)
        && upperMeters - lowerMeters >= .01f;
}

bool SliderMotor::valid() const noexcept {
    return bounded(metersPerSecond, -20.f, 20.f) && bounded(maxForce, .01f, 100000.f);
}

bool SpringSettings::valid() const noexcept {
    return bounded(stiffnessNewtonsPerMeter, 0.f, 100000.f)
        && bounded(dampingNewtonSecondsPerMeter, 0.f, 100000.f)
        && (stiffnessNewtonsPerMeter > 0.f || dampingNewtonSecondsPerMeter > 0.f)
        && bounded(equilibriumMeters, -1000.f, 1000.f);
}

bool JointBreakLimits::valid() const noexcept {
    return (forceNewtons || torqueNewtonMeters)
        && (!forceNewtons || bounded(*forceNewtons,.01f,100000000.f))
        && (!torqueNewtonMeters || bounded(*torqueNewtonMeters,.01f,100000000.f));
}
bool JointDescription::valid() const noexcept {
    if (!a || !b || a == b || !worldFrame.valid() || (spring && type != JointType::Spring) || (breakLimits && !breakLimits->valid())) return false;
    switch (type) {
    case JointType::Fixed: case JointType::Ball: return !hingeLimits && !motor && !sliderLimits && !sliderMotor;
    case JointType::Spring:
        return !hingeLimits && !motor && !sliderMotor && spring && spring->valid()
            && (!sliderLimits || (sliderLimits->valid()
                && spring->equilibriumMeters >= sliderLimits->lowerMeters
                && spring->equilibriumMeters <= sliderLimits->upperMeters));
    case JointType::Slider: return !hingeLimits && !motor && (!sliderLimits || sliderLimits->valid())
        && (!sliderMotor || sliderMotor->valid());
    case JointType::Hinge: {
        if (sliderLimits || sliderMotor || (motor && !motor->valid())) return false;
        if (!hingeLimits) return true;
        constexpr float pi = 3.14159265358979323846f;
        const auto& limits = *hingeLimits;
        return std::isfinite(limits.lowerRadians) && std::isfinite(limits.upperRadians)
            && limits.lowerRadians > -pi && limits.lowerRadians <= 0.f
            && limits.upperRadians >= 0.f && limits.upperRadians < pi;
    }
    }
    return false;
}

bool RigidBodyDescription::valid() const noexcept {
    if (!pose.valid() || !bounded(mass, 0.f, 1e6f)
        || !bounded(friction, 0.f, 1.f) || !bounded(restitution, 0.f, 1.f)
        || !bounded(linearDamping, 0.f, 1.f) || !bounded(angularDamping, 0.f, 1.f)
        || layer == 0 || (continuousCollision && motion != MotionType::Dynamic)) return false;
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

bool StaticMeshDescription::valid() const noexcept {
    // Keep native index sizes and input memory bounded.
    if (triangles.empty() || triangles.size() > 1000000 || !layer
        || !bounded(friction, 0.f, 1.f) || !bounded(restitution, 0.f, 1.f)) return false;
    for (const auto& triangle : triangles) {
        if (!vectorValid(triangle[0]) || !vectorValid(triangle[1]) || !vectorValid(triangle[2])) return false;
        const auto normal = fuhgl::math::cross(triangle[1] - triangle[0], triangle[2] - triangle[0]);
        const float areaSquared = fuhgl::math::lengthSq(normal);
        if (!std::isfinite(areaSquared) || areaSquared < 1e-16f) return false;
    }
    return true;
}

bool HeightfieldDescription::valid() const noexcept {
    // Check dimensions before multiplication, then check every sample before
    // handing its address to the native collision shape.
    constexpr std::size_t maxSamples = 16000000;
    if (width < 2 || depth < 2 || width > maxSamples / depth
        || heights.size() != width * depth || !layer
        || !bounded(friction, 0.f, 1.f) || !bounded(restitution, 0.f, 1.f)
        || !bounded(sizeX, .001f, 2e6f) || !bounded(sizeZ, .001f, 2e6f)
        || !bounded(centerX, -1e6f, 1e6f) || !bounded(centerZ, -1e6f, 1e6f)
        || std::abs(centerX) + sizeX * .5f > 1e6f || std::abs(centerZ) + sizeZ * .5f > 1e6f
        || sizeX / float(width - 1) < .001f || sizeZ / float(depth - 1) < .001f) return false;
    for (float height : heights) if (!bounded(height, -1e6f, 1e6f)) return false;
    return true;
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
