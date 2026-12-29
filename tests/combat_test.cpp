// TD-05 (first slice): a tower defeats a zombie, without a window.
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/runtime/module_bodies.hpp>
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
    registry.each<runtime::Defeated>([&](entity::Entity, runtime::Defeated& d) { events += d.id == "near" && fuhgl::math::length(d.at - npcs.agent(near).feet) < 0.01f; });
    check(events == 1, "one Defeated event");

    placed.placement = "far";
    placed.origin = {7.f, 0.f, 0.f};
    check(npcs.add(placed, far, error), "spawn far");
    npcs.setHealth(far, 1.f);
    for (int tick = 0; tick < 60; ++tick) runtime::runAttacks(registry, npcs, locate, 1.f / 60.f, shots);
    check(!npcs.agent(far).defeated, "out of range is safe");
    {
        // A lookout lists who can still be fought; a blast may slow without any damage.
        const auto all = registry.create(), close = registry.create(), storm = registry.create();
        registry.emplace<runtime::Lookout>(all, runtime::Lookout{});
        registry.emplace<runtime::Lookout>(close, runtime::Lookout{std::nullopt, 3.f, "slot", {}});
        runtime::Blast cold;
        cold.point = npcs.agent(far).feet;
        cold.damage = 0.f;
        cold.slow = 0.6f;
        cold.slowSeconds = 5.f;
        registry.emplace<runtime::Blast>(storm, cold);
        runtime::runAttacks(registry, npcs, locate, 1.f / 60.f, shots);
        const auto& seen = registry.get<runtime::Lookout>(all)->seen;
        check(seen.size() == 1 && seen[0].id == "far" && seen[0].health == 1.f && registry.get<runtime::Lookout>(close)->seen.empty(), "a lookout sees who stands, near a point or everywhere");
        check(npcs.agent(far).slowed == 0.6f && npcs.agent(far).slowLeft > 4.f && npcs.agent(far).health == 1.f, "a blast slows without damage");
        registry.destroy(all);
        registry.destroy(close);
    }

    // Only actual positive damage emits the optional presentation callback.
    {
        entity::Registry feedback;
        int kicks = 0;
        float strength = 0.f;
        const runtime::CameraKick onKick = [&](fuhgl::math::Vec3 at, float value) {
            ++kicks;
            strength = value;
            check(fuhgl::math::length(at - npcs.agent(far).feet) < .001f, "effect at the hit NPC");
        };
        const auto step = [&] { runtime::runAttacks(feedback, npcs, locate, 1.f / 60.f, shots, nullptr, {}, onKick); };
        feedback.emplace<runtime::Strike>(feedback.create(), runtime::Strike{"far", 0.f, {}, false, 1.f, .06f});
        step();
        check(kicks == 0 && !npcs.agent(far).hitstop.active(), "no damage, no feedback");
        feedback.emplace<runtime::Strike>(feedback.create(), runtime::Strike{"missing", 3.f, {}, false, 1.f});
        step();
        check(kicks == 0, "miss has no camera feedback");
        feedback.emplace<runtime::Strike>(feedback.create(), runtime::Strike{"far", .2f, {}, false, .6f, .06f});
        step();
        check(kicks == 1 && strength == .6f && std::abs(npcs.agent(far).health - .8f) < .001f, "landed strike sends kick");
        check(npcs.agent(far).hitstop.active(), "landed strike holds pose");
        runtime::Blast blast;
        blast.point = npcs.agent(far).feet;
        blast.damage = .3f;
        blast.cameraKick = .9f;
        blast.hitstopSeconds = .05f;
        feedback.emplace<runtime::Blast>(feedback.create(), blast);
        step();
        check(kicks == 2 && strength == .9f && std::abs(npcs.agent(far).health - .5f) < .001f, "landed blast sends kick, unchanged damage");
        feedback.emplace<runtime::Strike>(feedback.create(), runtime::Strike{"far", .1f});
        step();
        check(kicks == 2 && std::abs(npcs.agent(far).health - .4f) < .001f, "normal attacks do not shake by default");
        feedback.emplace<runtime::Strike>(feedback.create(), runtime::Strike{"far", 1.f, {}, false, 0.f, .06f});
        step();
        check(npcs.agent(far).defeated && !npcs.agent(far).hitstop.active(), "death immediately supersedes hold");
    }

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
            impacts.clear();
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
    {
        // Both in range: the one further along by default, the healthier one on request.
        entity::Registry two;
        const auto mage = two.create();
        two.emplace<runtime::Attacker>(mage, runtime::Attacker{"slot", 16.f, 1.f, 60.f, 0.f});
        const float a1 = npcs.agent(first).health, b1 = npcs.agent(next).health;
        npcs.setHealth(next, b1 + 5.f);
        runtime::runAttacks(two, npcs, locate, 1.f / 60.f, shots);
        check(npcs.agent(first).health == a1 - 1.f && npcs.agent(next).health == b1 + 5.f, "aims at the first by default");
        two.get<runtime::Attacker>(mage)->strongest = true;
        two.get<runtime::Attacker>(mage)->cooldown = 0.f;
        runtime::runAttacks(two, npcs, locate, 1.f / 60.f, shots);
        check(npcs.agent(first).health == a1 - 1.f && npcs.agent(next).health == b1 + 4.f, "aims at the strongest on request");
    }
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

    // A siege engine shoots at walls as well and throws every second load over them.
    for (const bool open : {true, false}) {
        npcs.clear();
        check(npcs.build({}, collision, error, {{-14.f, 0.f, 0.f}, {14.f, 0.f, 0.f}}), "siege grid");
        if (!open) for (const float x : {2.f, 9.f}) npcs.setObstacle("yard" + std::to_string(int(x)), {x, 0.f, 0.f}, 1.5f, 60.f, 0.f);
        entity::Registry siege;
        const auto rampart = siege.create();
        siege.emplace<runtime::Obstacle>(rampart, runtime::Obstacle{"wall", 0.5f, 4.f, 100.f});
        runtime::SpawnRequest engine;
        engine.id = "engine"; engine.health = 10.f;
        engine.ranged.range = 8.f; engine.ranged.interval = 1.f; engine.ranged.damage = 5.f; engine.ranged.speed = 10.f;
        engine.ranged.cargoEvery = 2; engine.ranged.cargoPast = 5.f; engine.ranged.cargo = "load";
        runtime::Throwers crew;
        placed.placement = "engine"; placed.origin = {open ? -12.f : -7.f, 0.f, 2.f}; // without a way it stays where it is
        check(npcs.add(placed, slot, error, {{12.f, 0.f, 2.f}}), "spawn siege engine");
        runtime::applyFightValues(engine, npcs, slot, crew);
        const auto pass = [&](int ticks) {
            for (int i = 0; i < ticks; ++i) {
                npcs.tick(collision, {0.f, 0.f, 30.f}, 0.3f, 1.8f, 1.f / 60.f, {}, touches);
                runtime::runThrowers(siege, npcs, crew, locate, 1.f / 60.f);
                runtime::runAttacks(siege, npcs, locate, 1.f / 60.f, shots, &impacts);
            }
        };
        if (open) {
            pass(60);
            check(!npcs.agent(slot).halted, "leaves walls alone unless told");
            npcs.clear();
            crew.clear();
            check(npcs.build({}, collision, error, {{-14.f, 0.f, 0.f}, {14.f, 0.f, 0.f}}) && npcs.add(placed, slot, error, {{12.f, 0.f, 2.f}}), "again");
        }
        engine.ranged.walls = true;
        runtime::applyFightValues(engine, npcs, slot, crew);
        pass(420); // five throws, the last still in the air
        std::vector<runtime::Landed> loads;
        siege.each<runtime::Landed>([&](entity::Entity, runtime::Landed& load) { loads.push_back(load); });
        const float left = siege.get<runtime::Obstacle>(rampart)->health;
        if (open) check(loads.size() == 2 && loads[0].by == "engine" && loads[0].at.x > 3.f && left == 90.f, "two loads behind the wall, two stones at it");
        if (open) {
            crew.begin()->second.attack.rounds = 6;
            pass(200);
            check(crew.begin()->second.throws == 6 && !npcs.agent(slot).halted && npcs.agent(slot).feet.x > -7.f, "out of ammunition: walks on");
        }
        else check(loads.empty() && left == 70.f, "no way on behind the wall: only stones");
    }

    // A boulder rolls over two walkers, hits each once, sets off a barrel and ends at a wall.
    npcs.clear();
    check(npcs.build({}, collision, error, {{-20.f, 0.f, 0.f}, {20.f, 0.f, 0.f}}), "fifth grid");
    entity::Registry slope;
    const auto here = [](const std::string& id, fuhgl::math::Vec3& at, float& yaw) {
        yaw = id == "ramp" ? -1.5707963f : 0.f; // its front (-Z) looks along +X
        at = {id == "ramp" ? -15.f : id == "barrel" ? 4.f : id == "second" ? 8.f : 14.f, 0.f, 0.f};
        return id != "nowhere";
    };
    const runtime::LocatePlacement flatHere = [&](const std::string& id, fuhgl::math::Vec3& at) { float yaw; return here(id, at, yaw); };
    npcs.setObstacle("wall", {14.f, 0.f, 0.f}, 0.5f, 5.f, 0.f);
    const auto stands = [&](const char* name, float x, float z) {
        std::size_t index = 0;
        placed.placement = name;
        placed.origin = {x, 0.f, z};
        const bool added = npcs.add(placed, index, error);
        check(added, (std::string(name) + ": " + error).c_str());
        npcs.setHealth(index, 10.f);
        return index;
    };
    const auto one = stands("one", -8.f, 0.3f), two = stands("two", -4.f, -0.5f), aside = stands("aside", -4.f, 4.f), far2 = stands("late", 8.5f, 2.f);
    const auto boulder = slope.create();
    runtime::Body rolling;
    rolling.at = "ramp"; rolling.offset = {0.f, 1.f, 0.f}; rolling.velocity = {0.f, 0.f, -10.f}; rolling.damage = 6.f;
    rolling.settings.shape = physics::BodyShape::Ball; rolling.settings.halfExtents = {1.f, 1.f, 1.f}; rolling.settings.mass = 800.f;
    slope.emplace<runtime::Body>(boulder, rolling);
    const auto barrel = slope.create(), second = slope.create();
    slope.emplace<runtime::Sensor>(barrel, runtime::Sensor{"barrel", 0.5f});
    slope.emplace<runtime::Sensor>(second, runtime::Sensor{"second", 0.5f});
    runtime::ModuleBodies moving;
    impacts.clear();
    int blasts = 0;
    for (int i = 0; i < 360 && !slope.get<runtime::Body>(boulder)->done; ++i) {
        moving.update(slope, npcs, collision, here, 1.f / 60.f, impacts);
        runtime::runAttacks(slope, npcs, flatHere, 1.f / 60.f, shots, &impacts);
        if (blasts == 0 && slope.get<runtime::Sensor>(barrel)->hit) {
            check(!slope.get<runtime::Sensor>(second)->hit, "the second barrel waits for the blast");
            slope.emplace<runtime::Blast>(slope.create(), runtime::Blast{"barrel", 5.f, 3.f, "fire"});
            ++blasts;
            moving.update(slope, npcs, collision, here, 1.f / 60.f, impacts);
            check(slope.get<runtime::Sensor>(second)->hit, "a blast sets off the next one");
        }
    }
    const auto& end = *slope.get<runtime::Body>(boulder);
    check(npcs.agent(one).health == 4.f && npcs.agent(two).health == 4.f && npcs.agent(aside).health == 10.f, "runs over who stands in its way, once");
    check(blasts == 1 && npcs.agent(far2).health == 7.f, "the blast hits around the barrel");
    check(end.done && end.position.x > 12.f && end.position.x < 14.f && end.roll > 20.f && std::abs(end.position.z) < 0.5f, "rolls straight on and ends at the wall");
    check(impacts.size() == 2, "one impact each for the blast and the end");
    slope.emplace<runtime::Strike>(slope.create(), runtime::Strike{"aside", 10.f});
    runtime::runAttacks(slope, npcs, flatHere, 1.f / 60.f, shots, &impacts);
    int down = 0;
    slope.each<runtime::Defeated>([&](entity::Entity, runtime::Defeated& d) { down += d.id == "aside"; });
    check(down == 1, "a strike can defeat");
    // A beam on a post: two turns strike everyone in reach twice, nobody outside, and set off a sensor.
    const auto besidePost = stands("beside-post", -4.f, 0.f), wide = stands("wide", -4.f, -6.f);
    const auto post = slope.create(), touched = slope.create();
    runtime::Swing beam;
    const auto feet = npcs.agent(besidePost).feet;
    const runtime::ModuleBodies::Locate atPost = [&](const std::string& id, fuhgl::math::Vec3& at, float& yaw) {
        at = id == "touch" ? feet + fuhgl::math::Vec3{0.f, 0.f, 2.f} : feet + fuhgl::math::Vec3{2.f, 0.f, 0.f};
        yaw = 0.f;
        return id == "post" || id == "touch";
    };
    beam.at = "post"; beam.offset = {0.f, 1.f, 0.f}; beam.length = 3.f; beam.damage = 2.f; beam.brake = 0.5f; beam.impact = "bump";
    slope.emplace<runtime::Swing>(post, beam);
    slope.emplace<runtime::Sensor>(touched, runtime::Sensor{"touch", 0.5f});
    const float fullHealth = npcs.agent(besidePost).health, outside = npcs.agent(wide).health;
    impacts.clear();
    int ticks = 0;
    float slowest = 100.f;
    for (; ticks < 600 && !slope.get<runtime::Swing>(post)->done; ++ticks) {
        moving.update(slope, npcs, collision, atPost, 1.f / 60.f, impacts);
        runtime::runAttacks(slope, npcs, flatHere, 1.f / 60.f, shots, &impacts);
        if (ticks > 40) slowest = std::min(slowest, slope.get<runtime::Swing>(post)->pace);
    }
    const auto& swung = *slope.get<runtime::Swing>(post);
    check(swung.done && std::abs(swung.angle - 12.566371f) < 0.01f && ticks > 125 && ticks < 240, "the beam ends after its turns");
    check(npcs.agent(besidePost).health == fullHealth - 4.f && npcs.agent(wide).health == outside, "strikes once per turn, only in reach");
    check(slowest < 5.f && swung.pace > slowest, "a hit slows it, the motor speeds it up again");
    check(slope.get<runtime::Sensor>(touched)->hit && impacts.size() >= 2, "it sets off sensors and shows its hits");
    {
        // A burst hits who stands close, sets off the next one, damages walls and leaves the rest alone.
        const auto swollen = stands("swollen", -4.f, 8.f), beside = stands("beside", -4.f, 9.5f), away = stands("away", -4.f, -9.f);
        entity::Registry sick;
        npcs.setHealth(swollen, 1.f);
        npcs.setBurst(swollen, 3.f, 2.f, "gas");
        npcs.setHealth(beside, 2.f);
        npcs.setBurst(beside, 3.f, 5.f, "gas");
        npcs.setHealth(away, 9.f);
        const auto middle = npcs.agent(swollen).feet;
        const runtime::LocatePlacement atWall = [&](const std::string&, fuhgl::math::Vec3& at) { at = middle; return true; };
        const auto wall = sick.create();
        sick.emplace<runtime::Obstacle>(wall, runtime::Obstacle{"wall", 1.f, 1.f, 50.f});
        const auto moat = sick.create();
        sick.emplace<runtime::Obstacle>(moat, runtime::Obstacle{"moat", 1.f, 1.f, 50.f});
        sick.get<runtime::Obstacle>(moat)->shielded = true;
        sick.emplace<runtime::Strike>(sick.create(), runtime::Strike{"swollen", 1.f});
        std::vector<runtime::Impact> clouds;
        runtime::runAttacks(sick, npcs, atWall, 1.f / 60.f, shots, &clouds);
        int gone = 0, gas = 0;
        sick.each<runtime::Defeated>([&](entity::Entity, runtime::Defeated&) { ++gone; });
        for (const auto& cloud : clouds) gas += cloud.model == "gas";
        check(gone == 2 && gas == 2, "one burst sets off the next");
        check(npcs.agent(away).health == 9.f, "a burst spares who stands far away");
        check(sick.get<runtime::Obstacle>(wall)->health == 43.f, "a wall in reach takes damage from both");
        check(sick.get<runtime::Obstacle>(moat)->health == 50.f, "a shielded one takes none");
    }
    {
        // A blast throws everyone it hits: near ones farther, big ones less, the dead keep it for their host.
        const auto near = stands("near", 5.f, 4.f), rim = stands("rim", 5.f, 6.5f), giant = stands("giant", 6.5f, 4.5f), dead = stands("dead", 4.f, 4.f);
        for (const auto slot : {near, rim, giant}) npcs.setHealth(slot, 50.f);
        npcs.setHealth(dead, 1.f);
        npcs.setSpace(giant, 4.f);
        const auto before = [&](std::size_t slot) { return npcs.agent(slot).feet; };
        const auto nearAt = before(near), rimAt = before(rim), deadAt = before(dead);
        entity::Registry field;
        runtime::Blast blast;
        blast.point = fuhgl::math::Vec3{5.f, 0.f, 3.f};
        blast.radius = 5.f;
        blast.damage = 2.f;
        blast.push = 4.f;
        field.emplace<runtime::Blast>(field.create(), std::move(blast));
        runtime::runAttacks(field, npcs, flatHere, 1.f / 60.f, shots, &impacts);
        check(std::hypot(npcs.agent(giant).fling.x, npcs.agent(giant).fling.z) < 0.5f, "big ones hardly move");
        const auto thrown = npcs.landing(deadAt, npcs.agent(dead).fling, collision);
        check(npcs.agent(dead).defeated && std::hypot(thrown.x - deadAt.x, thrown.z - deadAt.z) > 1.f, "the dead one flies to a free place");
        std::vector<runtime::LogicZoneEvent> touches;
        for (int tick = 0; tick < 40; ++tick) npcs.tick(collision, {-20.f, 50.f, -20.f}, 0.3f, 1.8f, 1.f / 60.f, {}, touches);
        const auto moved = [&](std::size_t slot, fuhgl::math::Vec3 from) { return std::hypot(npcs.agent(slot).feet.x - from.x, npcs.agent(slot).feet.z - from.z); };
        std::cout << "blast: near " << moved(near, nearAt) << " m, rim " << moved(rim, rimAt) << " m\n";
        check(moved(near, nearAt) > 2.f && moved(near, nearAt) > moved(rim, rimAt) && moved(rim, rimAt) > 1.f, "near ones fly farther");
    }
    {
        // A drummer lifts who stands close, not itself and not those far away; it ends when he falls.
        entity::Registry field;
        runtime::Throwers none;
        const auto drummer = stands("drummer", 5.f, 5.f), friendly = stands("friendly", 6.5f, 5.f), stranger = stands("stranger", 15.f, 5.f);
        runtime::SpawnRequest request;
        request.health = 10.f;
        request.strength = 2.f;
        request.aura = {4.f, 1.5f, 2.f, 0.5f};
        runtime::applyFightValues(request, npcs, drummer, none);
        for (const auto slot : {friendly, stranger}) npcs.setHealth(slot, 10.f);
        runtime::runAttacks(field, npcs, flatHere, 1.f / 60.f, shots);
        check(npcs.agent(friendly).hurried == 1.5f && npcs.agent(friendly).spurred == 2.f, "an aura lifts the neighbour");
        check(npcs.agent(drummer).hurried == 1.f && npcs.agent(stranger).hurried == 1.f, "not itself, not those far away");
        field.emplace<runtime::Strike>(field.create(), runtime::Strike{"friendly", 4.f});
        runtime::runAttacks(field, npcs, flatHere, 1.f / 60.f, shots);
        check(npcs.agent(friendly).health == 8.f, "it takes half the damage");
        field.emplace<runtime::Strike>(field.create(), runtime::Strike{"drummer", 50.f});
        runtime::runAttacks(field, npcs, flatHere, 1.f / 60.f, shots);
        runtime::runAttacks(field, npcs, flatHere, 1.f / 60.f, shots);
        check(npcs.agent(friendly).hurried == 1.f && npcs.agent(friendly).guarded == 0.f, "it ends with him");
        for (const char* name : {"drummer", "friendly", "stranger"}) npcs.remove(name);
    }
    {
        // Fire: a gutter burns along its box only, the flames run through a row and stop after `chain` jumps.
        entity::Registry field;
        std::vector<std::size_t> row;
        const char* names[] = {"b0", "b1", "b2", "b3", "b4"};
        for (int i = 0; i < 5; ++i) row.push_back(stands(names[i], 5.f + 1.2f * float(i), 5.f));
        const auto beside = stands("spared", 4.f, 4.f);
        for (const auto slot : row) npcs.setHealth(slot, 100.f);
        npcs.setHealth(beside, 100.f);
        runtime::Fire oil;
        oil.point = fuhgl::math::Vec3{5.f, npcs.agent(row[0]).feet.y, 5.f};
        oil.halfX = .5f;
        oil.halfZ = 1.5f;
        oil.seconds = 1.f;
        oil.flames = {3.f, 4.f, 1.3f, 2, "flames"};
        const auto place = field.create(), close = field.create(), distant = field.create(), stony = field.create();
        field.emplace<runtime::Fire>(place, oil);
        field.emplace<runtime::Sensor>(close, runtime::Sensor{"barrel", 1.f, false, true}); // at 4/0: 3.5 m from the gutter
        field.emplace<runtime::Sensor>(distant, runtime::Sensor{"barrel", 4.f, false, true});
        field.emplace<runtime::Sensor>(stony, runtime::Sensor{"barrel", 4.f});
        std::vector<runtime::Impact> flames;
        runtime::runAttacks(field, npcs, flatHere, 1.f / 60.f, shots, &flames);
        check(runtime::burningCount(npcs) == 1, "only who stands in the gutter burns at once");
        for (int tick = 1; tick < 60 * 7; ++tick) runtime::runAttacks(field, npcs, flatHere, 1.f / 60.f, shots, &flames);
        std::cout << "fire: health";
        for (const auto slot : row) std::cout << ' ' << npcs.agent(slot).health;
        std::cout << ", " << flames.size() << " flames\n";
        check(!field.get<runtime::Fire>(place), "the place burns out");
        check(field.get<runtime::Sensor>(distant)->hit && !field.get<runtime::Sensor>(close)->hit && !field.get<runtime::Sensor>(stony)->hit, "a sensor for fire notices it in reach, others do not");
        // A burning blast sets everyone on fire who survives it.
        runtime::Blast blast;
        blast.point = npcs.agent(row[4]).feet;
        blast.radius = 1.f;
        blast.flames = {2.f, 3.f, 0.f, 0, "flames"};
        field.emplace<runtime::Blast>(field.create(), blast);
        runtime::runAttacks(field, npcs, flatHere, 1.f / 60.f, shots, &flames);
        check(npcs.agent(row[4]).burnLeft > 1.5f && npcs.agent(row[3]).burnLeft == 0.f, "a blast with flames");
        for (int tick = 0; tick < 150; ++tick) runtime::runAttacks(field, npcs, flatHere, 1.f / 60.f, shots, &flames);
        check(npcs.agent(row[0]).health < 90.f && npcs.agent(row[2]).health < 95.f, "the flames pass on");
        check(npcs.agent(row[3]).health == 100.f && npcs.agent(beside).health == 100.f, "and stop after two jumps");
        check(runtime::burningCount(npcs) == 0 && flames.size() > 10 && flames.front().model == "flames", "everyone goes out");
        for (const char* name : names) npcs.remove(name);
        npcs.remove("spared");
    }
    {
        // Three on one tower aim at three different ones; a bolt flies on through a row; a stone bursts and leaves a fire.
        npcs.clear();
        check(npcs.build({}, collision, error, {{-20.f, 0.f, 0.f}, {20.f, 0.f, 0.f}}), "grid for a crew");
        const char* names[] = {"one", "two", "three", "four"};
        std::size_t row[4]{};
        for (int i = 0; i < 4; ++i) {
            placed.placement = names[i];
            placed.origin = {6.f + 1.5f * float(i), 0.f, 0.f};
            check(npcs.add(placed, row[i], error), "row");
            npcs.setHealth(row[i], 100.f);
        }
        const runtime::LocatePlacement here = [](const std::string&, fuhgl::math::Vec3& at) { at = {}; return true; };
        const auto run = [&](runtime::Attacker attacker, float seconds, std::vector<runtime::Shot>* all, std::size_t* fires = nullptr) {
            entity::Registry field;
            field.emplace<runtime::Attacker>(field.create(), std::move(attacker));
            for (int tick = 0; tick < int(seconds * 60.f); ++tick) {
                runtime::runAttacks(field, npcs, here, 1.f / 60.f, shots);
                if (all) all->insert(all->end(), shots.begin(), shots.end());
                std::size_t now = 0;
                field.each<runtime::Fire>([&](entity::Entity, runtime::Fire&) { ++now; });
                if (fires) *fires = std::max(*fires, now);
            }
        };
        runtime::Attacker tower{"slot", 30.f, 1.f, 3.f, 0.f};
        tower.crew = {{1.f, 0.f, 0.f}, {-1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}};
        std::vector<runtime::Shot> all;
        run(tower, 2.9f, &all);
        int touched = 0;
        for (const auto slot : row) touched += npcs.agent(slot).health < 100.f;
        check(all.size() == 3 && touched == 3 && all[0].who == 0 && all[2].who == 2 && all[1].from.x == -1.f, "a crew shoots one after the other at different targets");

        for (const auto slot : row) npcs.setHealth(slot, 100.f);
        runtime::Attacker sniper{"slot", 7.f, 10.f, 9.f, 0.f};
        sniper.speed = 30.f;
        sniper.turretHeight = 6.f;
        sniper.pierce = 2;
        run(sniper, 1.5f, nullptr);
        check(npcs.agent(row[0]).health == 90.f && npcs.agent(row[1]).health == 90.f && npcs.agent(row[2]).health == 90.f && npcs.agent(row[3]).health == 100.f, "a bolt goes through two more, no further");

        for (const auto slot : row) npcs.setHealth(slot, 100.f);
        runtime::Attacker stone{"slot", 7.f, 10.f, 9.f, 0.f};
        stone.speed = 20.f;
        stone.splash = 1.f;
        stone.pieces = 6;
        stone.pieceReach = 3.f;
        stone.pieceSplash = 1.6f;
        stone.fireSeconds = 2.f;
        stone.flames = {1.f, 2.f, 0.f, 0, "flames"};
        std::size_t fires = 0;
        run(stone, 2.f, nullptr, &fires);
        float pieces = 0.f;
        for (int i = 1; i < 4; ++i) pieces += 100.f - npcs.agent(row[i]).health;
        check(npcs.agent(row[0]).health < 89.f && fires == 1, "it hits, and the ground burns");
        check(pieces > 3.f, "its pieces hit around it");
        for (const char* name : names) npcs.remove(name);
    }
    return failures == 0 ? 0 : 1;
}
