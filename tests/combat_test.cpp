// TD-05 (first slice): a tower defeats a zombie, without a window.
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/runtime/obstacles.hpp>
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

    // A thrower stops at a tower, brings it down and walks on; helpers appear next to it and take its way.
    npcs.clear();
    check(npcs.build({}, collision, error, {{-14.f, 0.f, 0.f}, {14.f, 0.f, 0.f}}), "fourth grid");
    entity::Registry field;
    const auto target = field.create();
    field.emplace<runtime::Obstacle>(target, runtime::Obstacle{"slot", 1.f, 1.f, 3.f});
    field.get<runtime::Obstacle>(target)->target = true;
    runtime::SpawnRequest wanted;
    wanted.id = "thrower"; wanted.health = 10.f; wanted.reportHurt = true;
    wanted.ranged.range = 8.f; wanted.ranged.interval = 1.f; wanted.ranged.damage = 1.f; wanted.ranged.speed = 10.f;
    placed.placement = "thrower"; placed.origin = {-12.f, 0.f, 2.f}; placed.npc.speed = 3.0;
    std::size_t slot = 0;
    runtime::Throwers throwers;
    check(npcs.add(placed, slot, error, {{12.f, 0.f, 2.f}}), "spawn thrower");
    runtime::applyFightValues(wanted, npcs, slot, throwers);
    runtime::Obstacles walls;
    int throws = 0;
    std::vector<std::string> fallen;
    const auto fight = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            npcs.tick(collision, {0.f, 0.f, 30.f}, 0.3f, 1.8f, 1.f / 60.f, {}, touches);
            for (auto& name : walls.update(field, npcs, [](const std::string&, fuhgl::math::Vec3& at, float&) { at = {}; return true; }, 1.f / 60.f)) fallen.push_back(name);
            std::size_t now = 0;
            runtime::runThrowers(field, npcs, throwers, locate, 1.f / 60.f, &now);
            throws += int(now);
            runtime::runAttacks(field, npcs, locate, 1.f / 60.f, shots, &impacts);
        }
    };
    fight(180);
    check(npcs.agent(slot).halted && std::abs(std::hypot(npcs.agent(slot).feet.x, 2.f) - 8.f) < 0.2f && fallen.empty(), "stops in range");
    fuhgl::math::Vec3 beside;
    std::vector<fuhgl::math::Vec3> way;
    check(runtime::placeNear(npcs, "thrower", beside, way) && way.size() == 1 && std::abs(length(beside - npcs.agent(slot).feet) - 1.8f) < 0.01f, "place for a helper");
    check(!runtime::placeNear(npcs, "nobody", beside, way), "no place next to someone who is gone");
    fight(200);
    check(fallen.size() == 1 && fallen[0] == "slot" && throws >= 3 && throws <= 5, "three hits bring it down, reported once");
    const auto change = field.create();
    field.emplace<runtime::ChangeRequest>(change, runtime::ChangeRequest{"thrower", 2.f});
    runtime::applyChanges(field, npcs);
    field.destroy(target);
    const float from = npcs.agent(slot).feet.x;
    fight(60);
    check(!npcs.agent(slot).halted && npcs.agent(slot).feet.x - from > 5.f, "walks on, at double speed");
    const auto guard = field.create();
    field.emplace<runtime::Attacker>(guard, runtime::Attacker{"slot", 50.f, 2.f, 60.f, 0.f});
    fight(1);
    float health = -1.f;
    field.each<runtime::Hurt>([&](entity::Entity, runtime::Hurt& event) { if (event.id == "thrower") health = event.health; });
    check(health == 8.f, "reports the health left");
    return failures == 0 ? 0 : 1;
}
