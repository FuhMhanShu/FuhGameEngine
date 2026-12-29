#include <fuhgame/runtime/critical_hit.hpp>

#include <cmath>
#include <iostream>
#include <limits>

using namespace fuhgame::runtime;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAIL " << what << '\n'; ++failures; } };
    CriticalHits disabled;
    const auto original = disabled.seed;
    check(rollCriticalHit(4.f, disabled).damage == 4.f && disabled.seed == original, "neutral default");
    CriticalHits guaranteed{1.f, 1.5f};
    const auto hit = rollCriticalHit(4.f, guaranteed);
    check(hit.critical && hit.damage == 6.f && guaranteed.seed != original, "100% critical damage");
    guaranteed.seed = 0;
    check(rollCriticalHit(4.f, guaranteed).critical && guaranteed.seed != 0, "zero seed recovery");
    const auto saved = guaranteed.seed;
    check(!rollCriticalHit(0.f, guaranteed).critical && guaranteed.seed == saved, "zero damage does not roll");
    guaranteed.multiplier = std::numeric_limits<float>::infinity();
    check(!rollCriticalHit(4.f, guaranteed).critical && guaranteed.seed == saved, "invalid multiplier does not roll");
    guaranteed.multiplier = 1.f;
    check(!rollCriticalHit(4.f, guaranteed).critical, "neutral multiplier");
    guaranteed.multiplier = 1.5f;
    guaranteed.chance = 1.1f;
    check(!rollCriticalHit(4.f, guaranteed).critical && guaranteed.seed == saved, "invalid chance does not roll");
    CriticalHits first{.1f, 1.5f}, second = first;
    int count = 0;
    double sum = 0.;
    for (int i = 0; i < 10000; ++i) {
        const auto a = rollCriticalHit(4.f, first), b = rollCriticalHit(4.f, second);
        check(a.critical == b.critical && a.damage == b.damage, "deterministic sequence");
        count += a.critical;
        sum += a.damage;
    }
    check(count > 900 && count < 1100 && std::abs(sum / 10000. - 4.2) < .02, "10% chance and expected damage");
    const auto next = rollCriticalHit(4.f, first), restored = rollCriticalHit(4.f, second);
    check(next.critical == restored.critical && first.seed == second.seed, "restored RNG resumes");
    std::cout << "critical hits: " << count << "/10000, " << (failures ? "failed" : "passed") << '\n';
    return failures != 0;
}
