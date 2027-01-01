#include <fuhgame/runtime/effect_budget.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {

float EffectBudget::at(const fuhgl::math::Vec3& place) const noexcept {
    const float wanted = std::isfinite(amount) ? std::clamp(amount, fewest, 1.f) : 1.f;
    if (!eye) return wanted;
    const float far = std::sqrt((place.x - eye->x) * (place.x - eye->x) + (place.y - eye->y) * (place.y - eye->y) + (place.z - eye->z) * (place.z - eye->z));
    if (!std::isfinite(far)) return wanted;
    const float way = std::clamp((far - nearMetres) / (farMetres - nearMetres), 0.f, 1.f);
    return std::max(fewest, wanted * (1.f - way * (1.f - farShare)));
}

int EffectBudget::births(int wanted, float share) const noexcept {
    return wanted <= 0 ? 0 : std::clamp(int(std::lround(double(wanted) * double(share))), 1, wanted);
}

EffectBudget effectBudget(const EffectMachine& machine, std::optional<fuhgl::math::Vec3> eye) noexcept {
    EffectBudget budget;
    budget.eye = eye;
    budget.steadyLight = !machine.flashes;
    // The processor moves every particle by itself: half of them, in half as many layers.
    const float machineShare = machine.computed ? 1.f : 0.5f;
    const float saved = 1.f - 0.2f * float(std::clamp(machine.saving, 0, 4));
    budget.amount = std::clamp(machineShare * saved * float(std::clamp(machine.percent, 10, 100)) / 100.f, EffectBudget::fewest, 1.f);
    budget.systems = machine.high && machine.computed ? 64 : 32;
    if (machine.saving >= 3) budget.systems /= 2;
    if (!machine.particles) budget.systems = 0;
    budget.lights = machine.high ? std::size_t(32 >> std::clamp(machine.saving, 0, 4)) : machine.computed ? 8 : 4;
    return budget;
}

} // namespace fuhgame::runtime
