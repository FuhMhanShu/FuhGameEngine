// The hero walks where he is sent, passes his own gate, fights, gets hurt and comes back.
#include <fuhgame/physics/collision_world.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/runtime/hero.hpp>
#include <fuhgame/runtime/module_scene.hpp>
#include <fuhgame/runtime/obstacles.hpp>
#include <fuhgame/runtime/strategy_view.hpp>

#include <cmath>
#include <iostream>

int main() {
    using namespace fuhgame;
    using fuhgl::math::Vec3;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) {
        if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; }
    };
    { // Deterministic playback, no graphics context or changes to combat.
        runtime::Hero animated;
        animated.model = "walk"; animated.idleModel = "idle";
        animated.attackModel = "strike"; animated.deathModel = "fall";
        animated.placed = true;
        runtime::ModelVisual visual;
        const auto advance = [&](float seconds) {
            animated.time += seconds;
            runtime::advanceHeroLocomotion(animated, seconds);
            return runtime::heroVisual(animated, visual);
        };
        const auto close = [](float a, float b) { return std::abs(a - b) < 1e-5f; };
        check(advance(.1f) && visual.model == "idle", "disabled locomotion retains idle");
        animated.locomotion = {{"bridge0", "bridge1", "bridge2", "bridge3"}, 2.f, .2f};
        check(advance(.1f) && visual.model == "idle", "initial pose has no artificial bridge");
        animated.walking = true; animated.walked = .2f;
        check(advance(.05f) && visual.model == "bridge0" && close(visual.progress, 0.f), "starts the authored bridge at idle");
        animated.walked = .5f;
        check(advance(.1f) && close(visual.progress, .5f), "bridge advances by time");
        animated.walking = false;
        check(advance(.05f) && visual.model == "bridge0" && close(visual.progress, .25f), "rapid stop reverses same bridge");
        animated.walking = true;
        check(advance(.05f) && visual.model == "bridge0" && close(visual.progress, .5f), "mid-bridge restart is continuous");
        animated.walked = 1.f;
        check(advance(.1f) && visual.model == "walk" && close(visual.progress, 0.f), "walk starts at exact clip endpoint");
        animated.walked = 2.48f;
        check(advance(.01f) && visual.model == "walk", "normal distance driven walking");
        animated.walking = false;
        check(advance(.01f) && visual.model == "bridge3" && close(visual.progress, 1.f), "stop chooses nearest gait anchor");
        check(advance(.1f) && close(visual.progress, .5f), "stop plays bridge backwards");
        animated.walking = true;
        check(advance(.1f) && visual.model == "walk" && close(visual.progress, 1.5f), "reversed stop returns to its gait anchor");
        animated.walking = false;
        check(advance(.01f) && visual.model == "bridge3", "next stop keeps aligned phase");
        check(advance(.2f) && visual.model == "idle" && close(visual.progress, 0.f), "idle resumes at bridge endpoint");
        animated.walking = true;
        check(advance(.01f) && visual.model == "bridge0", "another start");
        animated.striking = "foe"; animated.cooldown = animated.interval;
        check(advance(.01f) && visual.model == "strike" && close(visual.progress, 0.f), "attack immediately interrupts bridge at damage phase");
        animated.walking = false;
        animated.hitstop.request(.065f);
        animated.cooldown = .9f * animated.interval;
        check(runtime::heroVisual(animated, visual) && close(visual.progress, 0.f), "hold samples authored contact");
        check(runtime::heroVisual(animated, visual, false) && close(visual.progress, .1f), "comfort bypass keeps current animation clock");
        animated.striking.clear();
        check(runtime::heroVisual(animated, visual) && visual.model == "strike", "lethal hit can retain hero contact pose");
        animated.health = 0.f; animated.time = 0.f;
        check(advance(0.f) && visual.model == "fall", "death immediately interrupts locomotion");
        animated.placed = false;
        check(!advance(.1f), "unplaced figure clears visual state");
        animated.placed = true; animated.health = 10.f; animated.walking = false;
        animated.hitstop.clear(); // runHeroes resets presentation state on placement
        animated.locomotion.bridges[0].clear();
        check(advance(.1f) && visual.model == "idle", "invalid config falls back to original clips");
    }
    std::string error;
    fuhglgraphics::procedural::GeneratedWorld world;
    if (!project::generateFlatWorld(64.f, world, error)) { std::cerr << error << '\n'; return 1; }
    physics::CollisionWorld collision(world);
    runtime::NpcAgents npcs;
    check(npcs.build({}, collision, error, {{-14.f, 0.f, 0.f}, {14.f, 0.f, 0.f}}), "grid");
    entity::Registry registry;
    const std::map<std::string, Vec3> places{{"home", {-12.f, 0.f, 0.f}}, {"chest", {12.f, 0.f, 3.f}}, {"wall", {0.f, 0.f, 0.f}}};
    const auto locate = [&](const std::string& id, Vec3& at, float& yaw) {
        const auto found = places.find(id);
        if (found == places.end()) return false;
        at = found->second;
        yaw = 0.f;
        return true;
    };
    runtime::Obstacles obstacles;
    std::vector<runtime::Shot> shots;
    int cameraKicks = 0;
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            obstacles.update(registry, npcs, locate, 1.f / 60.f);
            runtime::runHeroes(registry, npcs, collision, locate, 1.f / 60.f);
            runtime::runAttacks(registry, npcs, [&](const std::string& id, Vec3& to) { float yaw; return locate(id, to, yaw); }, 1.f / 60.f, shots, nullptr, {}, [&](Vec3, float strength) {
                check(strength == .75f, "hero opted in"); ++cameraKicks;
            });
        }
    };
    const auto entity = registry.create();
    registry.emplace<runtime::Hero>(entity, runtime::Hero{"home", "man"});
    const auto hero = [&]() -> runtime::Hero& { return *registry.get<runtime::Hero>(entity); };
    const auto away = [&](Vec3 to) { return std::hypot(hero().feet.x - to.x, hero().feet.z - to.z); };
    hero().damage = 2.f;
    hero().interval = 0.5f;
    run(1);
    check(hero().placed && away({-12.f, 0.f, 0.f}) < 0.8f, "appears at his placement");

    runtime::sendTo(hero(), Vec3{-6.f, 0.f, 4.f});
    run(20);
    check(hero().walking && !hero().done, "on his way");
    run(120);
    check(hero().done && !hero().failed && !hero().walking && away({-6.f, 0.f, 4.f}) < 0.8f, "walks to a place on the ground");

    // A wall across the whole field; only friends pass its closed gate.
    const auto wall = registry.create();
    runtime::Obstacle barrier{"wall", 40.f, 0.5f, 50.f};
    barrier.friendGap = 1.7f;
    registry.emplace<runtime::Obstacle>(wall, barrier);
    run(1);
    runtime::sendTo(hero(), Vec3{-6.f, 0.f, -4.f});
    run(400);
    check(hero().done && !hero().failed && away({-6.f, 0.f, -4.f}) < 0.8f, "passes his own gate");
    std::vector<Vec3> path;
    check(!npcs.grid().findPath({-6.f, 0.f, -4.f}, {-6.f, 0.f, 4.f}, path), "others do not");
    registry.get<runtime::Obstacle>(wall)->friendGap = 0.f;
    run(1);
    runtime::sendTo(hero(), Vec3{-6.f, 0.f, 4.f});
    run(400);
    check(hero().done && !hero().failed && hero().feet.z < -0.5f && hero().feet.z > -2.f, "walks up to what is in the way");
    runtime::sendTo(hero(), Vec3{-6.f, 0.f, 4.f});
    run(2);
    check(hero().done && hero().failed, "says so when he cannot get closer");
    registry.destroy(wall);
    run(1);

    runtime::sendTo(hero(), "chest", 2.f);
    run(400);
    check(hero().done && !hero().failed && away(places.at("chest")) <= 2.f, "stops beside a placement");

    // He is sent against one far away, then strikes whoever comes close, and falls to the third.
    const auto foe = [&](const char* name, Vec3 at, float health, float strength) {
        project::PlacedNpc placed;
        placed.placement = name;
        placed.origin = at;
        std::size_t slot = 0;
        check(npcs.add(placed, slot, error), name);
        npcs.setHealth(slot, health);
        npcs.setStrength(slot, strength);
        return slot;
    };
    const auto one = foe("one", {4.f, 0.f, 6.f}, 5.f, 0.f);
    runtime::sendAgainst(hero(), "one");
    run(400);
    check(npcs.agent(one).defeated && hero().done && hero().health == 10.f, "walks up and defeats him");
    const auto two = foe("two", hero().feet + Vec3{1.f, 0.f, 0.f}, 3.f, 0.f);
    run(60);
    check(npcs.agent(two).defeated && npcs.agent(two).criticalHits == 0, "ordinary strikes on his own");
    check(cameraKicks == 0, "ordinary melee does not shake");
    hero().criticalHits = {1.f, 2.f};
    hero().criticalCameraKick = .75f;
    hero().criticalHitstopSeconds = .065f;
    const auto critical = foe("critical", hero().feet + Vec3{1.f, 0.f, 0.f}, 3.f, 0.f);
    for (int tick = 0; tick < 60 && !npcs.agent(critical).defeated; ++tick) run(1);
    check(hero().hitstop.active(), "landed critical hit holds hero pose even on kill");
    run(5);
    check(!hero().hitstop.active() && hero().cooldown < hero().interval, "hold ends while cooldown advances");
    check(npcs.agent(critical).defeated && npcs.agent(critical).criticalHits == 1, "one critical blow deals double damage");
    check(cameraKicks == 1, "actual critical melee hit requests one kick");
    hero().criticalHits = {};
    hero().criticalCameraKick = 0.f;
    hero().criticalHitstopSeconds = 0.f;
    const Vec3 post = hero().feet;
    hero().guard = 6.f;
    const auto stray = foe("stray", post + Vec3{0.f, 0.f, -5.f}, 3.f, 0.f), other = foe("other", post + Vec3{-9.f, 0.f, 0.f}, 3.f, 0.f);
    run(200);
    check(npcs.agent(stray).defeated && !npcs.agent(other).defeated && away(post) < 0.8f && !hero().walking, "guards his post and returns to it");
    hero().guard = 0.f;
    { // What he can see: nearest first, only as far as his sight, nobody who fell.
        const auto close = foe("close", hero().feet + Vec3{3.f, 0.f, 0.f}, 4.f, 0.f);
        hero().sight = 10.f;
        run(1);
        const auto& seen = hero().seen;
        check(seen.size() == 2 && seen[0].id == "close" && seen[1].id == "other" && seen[0].distance < 3.2f && seen[0].health == 4.f, "sees who is near");
        npcs.setHealth(close, 0.f);
        hero().sight = 5.f;
        run(1);
        check(hero().seen.empty() || hero().seen[0].id == "close", "no further than his sight");
        npcs.remove("close");
        hero().sight = 0.f;
        run(1);
        check(hero().seen.empty(), "without sight he sees nobody");
    }
    { // A blow around himself hits everybody close to him and nobody else; armour takes a share of the pain.
        const auto near = foe("near", hero().feet + Vec3{1.6f, 0.f, 0.f}, 4.f, 0.f), far = foe("far", hero().feet + Vec3{0.f, 0.f, -6.f}, 4.f, 0.f);
        hero().cooldown = 99.f;
        runtime::Blast blow;
        blow.point = hero().feet;
        blow.radius = 3.f;
        blow.damage = 5.f;
        registry.emplace<runtime::Blast>(registry.create(), blow);
        run(1);
        check(npcs.agent(near).defeated && !npcs.agent(far).defeated, "a blast at a point");
        foe("biter", hero().feet + Vec3{0.8f, 0.f, 0.f}, 500.f, 2.f);
        const float before = hero().health;
        hero().armour = 0.75f;
        run(45);
        check(std::fabs(before - hero().health - 0.5f * (runtime::NpcAgents::blowSeconds + runtime::NpcAgents::blowPause)) < 0.05f && hero().blows == 1 && hero().flinch > 0.f, "one blow has landed, armour takes its share");
        hero().health = before;
        run(60 * 10 - 45);
        check(std::fabs(before - hero().health - 0.5f * 9.25f) < 1.2f && hero().blows >= 5, "over time it is the strength per second");
        { // Who steps back in time is missed.
            const auto slot = [&] { for (std::size_t i = 0; i < npcs.count(); ++i) if (npcs.agent(i).placement == "biter") return i; return std::size_t(0); }();
            while (npcs.agent(slot).blow < 0.f) run(1);
            const int hit = hero().blows;
            const Vec3 stood = hero().feet;
            const Vec3 stand = hero().post;
            hero().feet.x -= 4.f;
            hero().post = hero().feet;
            run(80);
            check(hero().blows == hit, "a blow into the air");
            hero().feet = stood;
            hero().post = stand;
        }
        hero().armour = 0.f;
        hero().health = before;
        hero().cooldown = 0.f;
        npcs.remove("biter");
    }
    const Vec3 eye = hero().feet + Vec3{0.f, 12.f, 9.f};
    const auto three = foe("three", hero().feet + Vec3{1.f, 0.f, 0.f}, 500.f, 5.f);
    const Vec3 aim = npcs.agent(three).feet + Vec3{0.f, 1.f, 0.f} - eye;
    check(runtime::pickNpc(npcs, eye, aim * (1.f / fuhgl::math::length(aim))) == "three", "clicked, the defeated ones are not");
    run(150);
    check(hero().health == 0.f && hero().striking.empty(), "falls");
    const Vec3 lies = hero().feet;
    runtime::sendTo(hero(), "chest");
    run(60);
    check(away(lies) == 0.f, "lies still");
    hero().health = 10.f;
    hero().placed = false;
    run(1);
    check(away({-12.f, 0.f, 0.f}) < 0.8f && hero().done, "comes back at his placement");
    // A guard sleeps until he comes close, hunts him, lets go and returns.
    npcs.clear();
    check(npcs.build({}, collision, error, {{-14.f, 0.f, 0.f}, {14.f, 0.f, 0.f}}), "fresh grid");
    const auto lair = foe("lair", {4.f, 0.f, 0.f}, 1000.f, 1.f);
    npcs.setHunt(lair, 6.f);
    const auto live = [&](int ticks) {
        std::vector<runtime::LogicZoneEvent> touches;
        for (int i = 0; i < ticks; ++i) { npcs.tick(collision, {0.f, 0.f, 30.f}, 0.3f, 1.8f, 1.f / 60.f, {}, touches); run(1); }
    };
    const auto from = [&](Vec3 to) { return std::hypot(npcs.agent(lair).feet.x - to.x, npcs.agent(lair).feet.z - to.z); };
    registry.emplace<runtime::PickTarget>(registry.create(), runtime::PickTarget{"chest", 2.f});
    hero().notice = 5.f;
    live(60);
    check(from({4.f, 0.f, 0.f}) < 0.6f && hero().nearby.empty(), "sleeps while he is far");
    runtime::sendTo(hero(), Vec3{0.f, 0.f, 0.f});
    live(400);
    check(npcs.agent(lair).striking && hero().health < 10.f && from(hero().feet) < 1.3f, "hunts him");
    hero().health = 1000.f;
    const auto second = foe("lair-b", {5.f, 0.f, 0.f}, 1000.f, 1.f);
    npcs.setHunt(second, 6.f);
    live(400);
    check(npcs.agent(second).striking && from(npcs.agent(second).feet) > 0.8f, "a second one stands beside, not on the same spot");
    runtime::sendTo(hero(), Vec3{-12.f, 0.f, 0.f});
    live(600);
    check(from({4.f, 0.f, 0.f}) < 0.6f && !npcs.agent(lair).striking, "returns to its place");
    runtime::sendTo(hero(), Vec3{10.f, 0.f, 3.f});
    live(500);
    check(hero().nearby.size() == 1 && hero().nearby[0] == "chest", "notices places nearby");
    if (failures) std::cerr << failures << " checks failed\n";
    return failures ? 1 : 0;
}
