// Things on the ground: a standing hero takes them, otherwise they blink and vanish.
#include <fuhgame/runtime/hero.hpp>
#include <fuhgame/runtime/pickup.hpp>

#include <cmath>
#include <iostream>
#include <string>

int main() {
    using namespace fuhgame;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; } };
    entity::Registry registry;
    const auto figure = registry.create();
    runtime::Hero hero;
    hero.placed = true;
    registry.emplace<runtime::Hero>(figure, hero);
    const auto lay = [&](const char* id, fuhgl::math::Vec3 at, float seconds) {
        runtime::Pickup pickup;
        pickup.id = id;
        pickup.point = at;
        pickup.seconds = seconds;
        pickup.effect = "glow";
        const auto entity = registry.create();
        registry.emplace<runtime::Pickup>(entity, pickup);
        return entity;
    };
    const auto close = lay("close", {1.f, 0.f, 0.f}, 0.f), distant = lay("distant", {6.f, 0.f, 0.f}, 4.f), above = lay("above", {0.f, 5.f, 0.f}, 0.f);
    std::vector<runtime::Impact> impacts;
    const auto taken = [&] { std::string all; registry.each<runtime::Taken>([&](entity::Entity, const runtime::Taken& t) { all += t.id + ' '; }); return all; };
    runtime::runPickups(registry, 1.f / 60.f, &impacts);
    check(taken() == "close " && !registry.get<runtime::Pickup>(close) && impacts.size() == 1 && impacts[0].model == "glow", "he takes what he stands on, once, with its effect");
    check(registry.get<runtime::Pickup>(distant) && registry.get<runtime::Pickup>(above), "not what lies further away or on another floor");
    int hidden = 0;
    for (int tick = 0; tick < 230; ++tick) {
        runtime::runPickups(registry, 1.f / 60.f, &impacts);
        const auto* thing = registry.get<runtime::Pickup>(distant);
        hidden += thing && !thing->visible();
        check(tick > 40 || (thing && thing->visible()), "it blinks only towards the end");
        check(!thing || std::abs(thing->position().y - thing->point.y - thing->height) < 0.2f, "it floats");
    }
    check(hidden > 20, "it blinks");
    for (int tick = 0; tick < 20; ++tick) runtime::runPickups(registry, 1.f / 60.f, &impacts);
    check(!registry.get<runtime::Pickup>(distant) && taken() == "close ", "its time is up, nobody got it");
    registry.get<runtime::Hero>(figure)->health = 0.f;
    const auto late = lay("late", {}, 0.f);
    runtime::runPickups(registry, 1.f / 60.f);
    check(registry.get<runtime::Pickup>(late) != nullptr, "a fallen hero takes nothing");
    return failures == 0 ? 0 : 1;
}
