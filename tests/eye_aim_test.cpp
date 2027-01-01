#include <fuhgame/runtime/eye_aim.hpp>

#include <cmath>
#include <iostream>
#include <limits>

int main() {
    using namespace fuhgame;
    using namespace runtime;
    using fuhgl::math::Vec3;
    int errors = 0;
    const auto check = [&](bool ok, const char* name) {
        if (!ok) { std::cerr << "FAILED: " << name << '\n'; ++errors; }
    };
    const Vec3 origin{0.f, 1.65f, 0.f}, forward{0.f, 0.f, -1.f};
    const AimTarget near{"near", {{-.4f, 0.f, -4.4f}, {.4f, 1.8f, -3.6f}}};
    const AimTarget far{"far", {{-.4f, 0.f, -8.4f}, {.4f, 1.8f, -7.6f}}};
    const AimTarget off{"off", {{1.f, 0.f, -2.4f}, {1.8f, 1.8f, -1.6f}}};
    const AimWorldQuery clear = [](Vec3, Vec3) -> std::optional<physics::RayHit> { return {}; };
    const auto wall = [](float fraction) -> AimWorldQuery {
        return [fraction](Vec3, Vec3) -> std::optional<physics::RayHit> {
            physics::RayHit hit; hit.fraction = fraction; return hit;
        };
    };
    const auto aim = [&](const AimWorldQuery& query, std::vector<AimTarget> targets, float range = 10.f) {
        return probeEyeAim(origin, forward * 3.f, range, query, targets);
    };
    auto sample = aim(clear, {far, off, near});
    check(sample.valid && !sample.world && sample.target == "near" &&
          std::abs(sample.distance - 3.6f) < .001f && sample.direction == forward, "nearest volume, normalized direction");
    check(aim(clear, {near, far}).target == "near", "order independent");
    check(aim(wall(.2f), {far, near}).world && aim(wall(.2f), {far, near}).target.empty(), "wall occludes actors");
    check(aim(wall(.8f), {near, far}).target == "near", "near actor in front of wall");
    const AimTarget exact{"equal", {{-.5f, 0.f, -6.f}, {.5f, 1.8f, -5.f}}};
    check(aim(wall(.5f), {exact}).world, "wall wins equal-distance tie");
    auto same = near; same.id = "aaa";
    check(aim(clear, {near, same}).target == "aaa" && aim(clear, {same, near}).target == "aaa", "stable actor tie");
    sample = aim(clear, {near}, 3.f);
    check(sample.valid && !sample.world && sample.target.empty() && sample.point == Vec3{0.f, 1.65f, -3.f}, "range endpoint");
    check(aim(clear, {off}).target.empty(), "miss");
    check(probeEyeAim(origin, {0.f, 1.f, 0.f}, 10.f, clear, {near}).target.empty(), "pitch matters");
    check(!aim(clear, {}, 0.f).valid && !aim(clear, {}, 201.f).valid &&
          !aim(wall(-.1f), {near}).valid && !aim({}, {near}).valid, "invalid query/range");
    check(!probeEyeAim(origin, {}, 10.f, clear, {near}).valid &&
          !probeEyeAim(origin, {std::numeric_limits<float>::quiet_NaN(),0,0}, 10.f, clear, {near}).valid, "invalid direction");
    if (errors == 0) std::cout << "Eye aim tests passed\n";
    return errors ? 1 : 0;
}
