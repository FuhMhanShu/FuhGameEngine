// TD-05 (first slice): a tower defeats a zombie, without a window.
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/physics/collision_world.hpp>

#include <iostream>

int main() {
    using namespace fuhgame;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) {
        if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; }
    };
    std::string error;
    fuhglgraphics::procedural::GeneratedWorld world;
    if (!project::generateFlatWorld(64.f, world, error)) { std::cerr << error << '\n'; return 1; }
    physics::CollisionWorld collision(world);
    runtime::NpcAgents npcs;
    check(npcs.build({}, collision, error, {{0.f, 0.f, 0.f}}), "grid");
    project::PlacedNpc placed;
    placed.placement = "near";
    std::size_t near = 0, far = 0;
    check(npcs.add(placed, near, error), "spawn near");
    npcs.setHealth(near, 3.f);

    entity::Registry registry;
    const auto tower = registry.create();
    registry.emplace<runtime::Attacker>(tower, runtime::Attacker{"slot", 5.f, 1.f, 0.5f, 0.f});
    const runtime::LocatePlacement locate = [](const std::string&, fuhgl::math::Vec3& at) { at = {}; return true; };
    std::vector<runtime::Shot> shots;
    int hits = 0;
    for (int tick = 0; tick < 120; ++tick) {
        runtime::runAttacks(registry, npcs, locate, 1.f / 60.f, shots);
        hits += int(shots.size());
    }
    check(hits == 3 && npcs.agent(near).defeated, "defeated after three hits, then left alone");
    int events = 0;
    registry.each<runtime::Defeated>([&](entity::Entity, runtime::Defeated& d) { events += d.id == "near"; });
    check(events == 1, "one Defeated event");

    placed.placement = "far";
    placed.origin = {7.f, 0.f, 0.f};
    check(npcs.add(placed, far, error), "spawn far");
    npcs.setHealth(far, 1.f);
    for (int tick = 0; tick < 60; ++tick) runtime::runAttacks(registry, npcs, locate, 1.f / 60.f, shots);
    check(!npcs.agent(far).defeated, "out of range is safe");
    return failures == 0 ? 0 : 1;
}
