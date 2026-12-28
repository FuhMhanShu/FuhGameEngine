#include <fuhgame/physics/character_controller.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/play_session.hpp>

#include <cmath>
#include <iostream>
#include <string>

using namespace fuhgame;

namespace {
int errors = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; ++errors; } } while (false)

float distanceFromOrigin(const physics::CharacterState& state) {
    return std::sqrt(state.feet.x * state.feet.x + state.feet.z * state.feet.z);
}
} // namespace

int main() {
    fuhglgraphics::procedural::GeneratedWorld world;
    std::string error;
    CHECK(project::generateFlatWorld(64.f, world, error));
    physics::CollisionWorld collision(world);
    physics::CharacterController controller;
    fuhgl::math::Vec3 direction{};

    // Without a check the first free cell at the origin wins.
    physics::CharacterState state;
    CHECK(runtime::findStreetSpawn(world, collision, controller, 0.f, 0.f, state, direction));
    CHECK(distanceFromOrigin(state) < 0.01f);

    // A rejected candidate is skipped and the search moves on outward.
    int calls = 0;
    physics::CharacterState moved;
    const runtime::SpawnAccept farFromOrigin = [&](physics::CharacterState& candidate) {
        ++calls;
        return distanceFromOrigin(candidate) >= 3.f;
    };
    CHECK(runtime::findStreetSpawn(world, collision, controller, 0.f, 0.f, moved, direction, farFromOrigin));
    CHECK(calls > 1);
    CHECK(distanceFromOrigin(moved) >= 3.f && distanceFromOrigin(moved) < 5.f);

    // The check may refine the candidate; the refined state is what comes back.
    physics::CharacterState lifted;
    const runtime::SpawnAccept lift = [](physics::CharacterState& candidate) { candidate.feet.y += 0.5f; return true; };
    CHECK(runtime::findStreetSpawn(world, collision, controller, 0.f, 0.f, lifted, direction, lift));
    CHECK(std::abs(lifted.feet.y - (state.feet.y + 0.5f)) < 1e-4f);

    // If every candidate is rejected the search fails and leaves the output alone.
    physics::CharacterState untouched;
    untouched.feet = {7.f, 7.f, 7.f};
    const runtime::SpawnAccept never = [](physics::CharacterState&) { return false; };
    CHECK(!runtime::findStreetSpawn(world, collision, controller, 0.f, 0.f, untouched, direction, never));
    CHECK(untouched.feet.x == 7.f && untouched.feet.y == 7.f && untouched.feet.z == 7.f);

    // Across country: the only street is far away. The place itself counts, not the end of the game.
    world.roadDistance.assign(std::size_t(world.gridW) * std::size_t(world.gridH), 500.f);
    CHECK(world.roadDistanceAt(3.f, 4.f) > 80.f && world.roadDistanceAt(3.f, 4.f) < 1e8f);
    physics::CharacterState wild;
    CHECK(runtime::findOpenSpawn(collision, controller, 3.f, 4.f, wild) && std::abs(wild.feet.x - 3.f) < 0.01f && std::abs(wild.feet.z - 4.f) < 0.01f);
    CHECK(runtime::findStreetSpawn(world, collision, controller, 3.f, 4.f, wild, direction) && distanceFromOrigin(wild) < 6.f);
    CHECK(!runtime::findOpenSpawn(collision, controller, 3.f, 4.f, untouched, never) && untouched.feet.x == 7.f);

    if (errors) { std::cerr << errors << " check(s) failed\n"; return 1; }
    std::cout << "spawn_search_test ok\n";
    return 0;
}
