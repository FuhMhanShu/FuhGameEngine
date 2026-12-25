#include <fuhgame/runtime/roaming.hpp>

#include <cmath>
#include <iostream>

using namespace fuhgame::runtime;
using fuhgl::math::Vec3;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAIL " << what << '\n'; ++failures; } };
    const auto ground = [](float x, float) { return 0.1f * x; };
    const WayFree wall = [](const Vec3& a, const Vec3& b) { return a.x < 12.f && b.x < 12.f; }; // a house at x = 12
    Roamer cow;
    cow.home = {10.f, 0.f, 5.f};
    cow.radius = 6.f;
    cow.seed = 7;
    startRoaming(cow, 1.f, ground);
    check(std::fabs(cow.at.y - 1.f) < 1e-4f && !cow.walking, "starts at home on the ground");
    Roamer twin = cow;
    float far = 0.f, worst = 0.f;
    bool walked = false, rested = false, grounded = true;
    for (int i = 0; i < 60 * 180; ++i) {
        roam(cow, 1.f / 60.f, true, wall, ground);
        roam(twin, 1.f / 60.f, true, wall, ground);
        far = std::max(far, std::hypot(cow.at.x - 10.f, cow.at.z - 5.f));
        worst = std::max(worst, cow.at.x);
        walked = walked || cow.walking;
        rested = rested || (walked && !cow.walking);
        grounded = grounded && std::fabs(cow.at.y - 0.1f * cow.at.x) < 1e-3f;
    }
    check(walked && rested && cow.walked > 10.f, "strolls and rests");
    check(far > 1.5f && far <= 6.01f, "stays in its radius");
    check(worst < 12.f, "does not enter the house");
    check(grounded, "follows the ground");
    check(twin.at.x == cow.at.x && twin.at.z == cow.at.z, "same seed, same way");
    // Cattle sleeps at night where it stands.
    for (int i = 0; i < 60 * 20; ++i) roam(cow, 1.f / 60.f, false, wall, ground);
    const Vec3 bed = cow.at;
    for (int i = 0; i < 60 * 30; ++i) roam(cow, 1.f / 60.f, false, wall, ground);
    check(!cow.away && !cow.walking && bed.x == cow.at.x, "sleeps at night");
    // A villager goes home, is away, and comes back in the morning.
    Roamer villager = twin;
    villager.dayOnly = true;
    for (int i = 0; i < 60 * 20; ++i) roam(villager, 1.f / 60.f, false, wall, ground);
    check(villager.away && std::hypot(villager.at.x - 10.f, villager.at.z - 5.f) < 0.5f, "goes home at dusk");
    for (int i = 0; i < 60 * 60; ++i) roam(villager, 1.f / 60.f, true, wall, ground);
    check(!villager.away && villager.walked > twin.walked, "comes out in the morning");
    // Nowhere to go: stands still.
    Roamer stuck;
    startRoaming(stuck, 0.f, ground);
    for (int i = 0; i < 60 * 30; ++i) roam(stuck, 1.f / 60.f, true, [](const Vec3&, const Vec3&) { return false; }, ground);
    check(stuck.walked == 0.f, "stands when no way is free");
    std::cout << "roaming: " << (failures ? "failed" : "passed") << '\n';
    return failures;
}
