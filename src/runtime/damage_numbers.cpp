#include <fuhgame/runtime/damage_numbers.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {

namespace { constexpr float blow = 0.35f; } // so much in one tick is a hit of its own

void DamageNumbers::watch(const std::string& id, float health, fuhgl::math::Vec3 above, bool own, std::uint32_t criticalHits) {
    const auto [found, fresh] = targets_.try_emplace(id);
    auto& target = found->second;
    const float lost = fresh ? 0.f : target.health - health;
    const bool critical = !fresh && criticalHits > target.criticalHits;
    target.criticalHits = criticalHits;
    target.health = health;
    target.above = above;
    target.own = own;
    target.seen = true;
    if (lost <= 0.f) return;
    target.sum += lost;
    target.critical = target.critical || critical;
    target.hit = target.hit || critical || lost >= blow || health <= 0.f;
}

void DamageNumbers::show(Target& target) {
    if (target.sum >= 0.05f) {
        if (numbers_.size() >= most) numbers_.erase(numbers_.begin());
        const float shifts[] = {0.f, .9f, -.8f, .4f, -.4f};
        numbers_.push_back({target.above, target.sum, 0.f, shifts[count_++ % 5], target.own, target.critical});
    }
    target.sum = target.waited = 0.f;
    target.hit = target.critical = false;
}

void DamageNumbers::step(float seconds) {
    for (auto& number : numbers_) number.age += seconds;
    numbers_.erase(std::remove_if(numbers_.begin(), numbers_.end(), [](const Number& n) { return n.age >= life; }), numbers_.end());
    for (auto found = targets_.begin(); found != targets_.end();) {
        auto& target = found->second;
        if (target.sum > 0.f && (target.hit || (target.waited += seconds) >= patience)) show(target);
        if (!target.seen) { found = targets_.erase(found); continue; }
        target.seen = false;
        ++found;
    }
}

std::string DamageNumbers::text(float amount, bool critical) {
    const int tenths = std::max(1, int(std::lround(amount * 10.f)));
    return std::to_string(tenths / 10) + (tenths % 10 ? "," + std::to_string(tenths % 10) : "") + (critical ? "!" : "");
}

} // namespace fuhgame::runtime
