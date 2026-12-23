// TD-05 (first slice): a tower defeats a zombie, without a window.
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/physics/collision_world.hpp>

#include <algorithm>
#include <cmath>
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

    // A stone flies in an arc, leads a walking target and hits everyone around, but not too close.
    npcs.clear();
    check(npcs.build({}, collision, error, {{-14.f, 0.f, 0.f}, {14.f, 0.f, 0.f}}), "second grid");
    const auto walker = [&](const char* name, fuhgl::math::Vec3 at) {
        std::size_t slot = 0;
        placed.placement = name;
        placed.origin = at;
        placed.npc.speed = 2.0;
        check(npcs.add(placed, slot, error, {{at.x, 0.f, 6.f}}), name);
        npcs.setHealth(slot, 10.f);
        return slot;
    };
    std::vector<runtime::LogicZoneEvent> touches;
    std::vector<runtime::Impact> impacts;
    int shot = 0, landed = 0;
    float highest = 0.f;
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            npcs.tick(collision, {0.f, 0.f, 30.f}, 0.3f, 1.8f, 1.f / 60.f, {}, touches);
            runtime::runAttacks(registry, npcs, locate, 1.f / 60.f, shots, &impacts);
            shot += int(shots.size());
            landed += int(impacts.size());
            registry.each<runtime::Projectile>([&](entity::Entity, runtime::Projectile& p) { highest = std::max(highest, p.position().y); });
        }
    };
    const auto a = walker("a", {12.f, 0.f, -6.f}), b = walker("b", {12.8f, 0.f, -6.f}), close = walker("close", {2.f, 0.f, -2.f});
    auto& stone = *registry.get<runtime::Attacker>(tower);
    stone = {};
    stone.at = "slot"; stone.range = 16.f; stone.minRange = 7.f; stone.damage = 4.f; stone.interval = 30.f;
    stone.speed = 10.f; stone.arc = 0.4f; stone.splash = 1.5f; stone.impact = "dust";
    run(20);
    check(shot == 1 && landed == 0 && npcs.agent(a).health == 10.f, "in flight nothing is hit");
    run(100);
    check(landed == 1 && npcs.agent(a).health == 6.f && npcs.agent(b).health == 6.f, "area damage where the walkers are by then");
    check(npcs.agent(close).health == 10.f && highest > 4.f, "minimum range and arc");
    int left = 0;
    registry.each<runtime::Projectile>([&](entity::Entity, runtime::Projectile&) { ++left; });
    check(left == 0, "a landed projectile is gone");

    // Frost follows its target, slows it and then takes the one that is not slowed.
    npcs.clear();
    check(npcs.build({}, collision, error, {{-14.f, 0.f, 0.f}, {14.f, 0.f, 0.f}}), "third grid");
    const auto first = walker("first", {8.f, 0.f, -6.f}), next = walker("next", {9.f, 0.f, -8.f});
    auto& frost = *registry.get<runtime::Attacker>(tower);
    frost = {};
    frost.at = "slot"; frost.range = 16.f; frost.damage = 1.f; frost.interval = 1.f; frost.speed = 30.f; frost.slow = 0.5f; frost.slowSeconds = 3.f;
    run(90);
    check(npcs.agent(first).health == 9.f && npcs.agent(next).health == 9.f, "one hit each");
    const float before = npcs.agent(first).feet.z;
    registry.destroy(tower);
    run(60);
    check(std::abs(npcs.agent(first).feet.z - before - 1.f) < 0.05f, "half the speed");
    run(90);
    check(npcs.agent(first).slowLeft == 0.f, "slowing ends");
    return failures == 0 ? 0 : 1;
}
