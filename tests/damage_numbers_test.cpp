#include <fuhgame/runtime/damage_numbers.hpp>

#include <cmath>
#include <iostream>

using fuhgame::runtime::DamageNumbers;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAIL " << what << '\n'; ++failures; } };
    const float tick = 1.f / 60.f;
    DamageNumbers all;
    all.watch("zombie", 10.f, {1, 2, 3}, false);
    all.step(tick);
    check(all.numbers().empty(), "the first look is no damage");
    all.watch("zombie", 8.5f, {1, 2, 3}, false);
    all.step(tick);
    check(all.numbers().size() == 1 && std::fabs(all.numbers()[0].amount - 1.5f) < 1e-4f && !all.numbers()[0].own && all.numbers()[0].at.y == 2.f, "a hit shows at once");
    for (int i = 0; i < 80; ++i) { all.watch("zombie", 8.5f + float(i) * .01f, {1, 2, 3}, false); all.step(tick); }
    check(all.numbers().empty(), "it fades, healing shows nothing");
    // A zombie at a wall: a little every tick becomes one number now and then.
    DamageNumbers wall;
    float health = 100.f;
    std::size_t shown = 0, before = 0;
    float sum = 0.f;
    for (int i = 0; i < 60 * 3; ++i) {
        wall.watch("wall", health, {}, true);
        wall.step(tick);
        if (wall.numbers().size() > before) { ++shown; sum += wall.numbers().back().amount; }
        before = wall.numbers().size();
        health -= tick;
    }
    check(shown >= 3 && shown <= 5 && sum > 2.f && sum < 3.f && wall.numbers().back().own, "steady damage is added up");
    // The last blow shows although the target is gone afterwards.
    DamageNumbers last;
    last.watch("a", .2f, {}, false);
    last.step(tick);
    last.watch("a", -1.f, {}, false);
    last.step(tick);
    last.step(tick);
    check(last.numbers().size() == 1 && std::fabs(last.numbers()[0].amount - 1.2f) < 1e-4f, "last blow");
    last.watch("a", 5.f, {}, false);
    last.step(tick);
    check(last.numbers().size() == 1, "a new one with the same name starts afresh");
    for (int i = 0; i < 200; ++i) last.watch("many" + std::to_string(i), 9.f, {}, false);
    last.step(tick);
    for (int i = 0; i < 200; ++i) last.watch("many" + std::to_string(i), 1.f, {}, false);
    last.step(tick);
    check(last.numbers().size() == DamageNumbers::most, "limited");
    check(DamageNumbers::text(3.f) == "3" && DamageNumbers::text(1.5f) == "1,5" && DamageNumbers::text(.41f) == "0,4", "text");
    DamageNumbers critical;
    critical.watch("foe", 10.f, {}, false);
    critical.step(tick);
    critical.watch("foe", 9.8f, {}, false, 1);
    critical.step(tick);
    check(critical.numbers().size() == 1 && critical.numbers().back().critical &&
          DamageNumbers::text(critical.numbers().back().amount, true) == "0,2!", "even a small critical shows immediately");
    critical.watch("foe", 8.f, {}, false, 1);
    critical.step(tick);
    check(critical.numbers().size() == 2 && !critical.numbers().back().critical, "next ordinary blow stays ordinary");
    critical.watch("foe", 10.f, {}, false, 2);
    critical.step(tick);
    check(critical.numbers().size() == 2, "no critical number on healing");
    std::cout << "damage numbers: " << (failures ? "failed" : "passed") << '\n';
    return failures;
}
