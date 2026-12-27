#include <fuhgame/runtime/hero.hpp>
#include <fuhgame/runtime/pickup.hpp>

#include <cmath>
#include <utility>

namespace fuhgame::runtime {
using fuhgl::math::Vec3;

Vec3 Pickup::position() const noexcept { return point + Vec3{0.f, height + 0.14f * std::sin(age * 3.2f), 0.f}; }
float Pickup::yaw() const noexcept { return age * 1.9f; }
bool Pickup::visible() const noexcept {
    const float left = seconds - age;
    return seconds <= 0.f || left > 3.f || std::fmod(left, 0.3f) > 0.12f;
}

void runPickups(entity::Registry& registry, float seconds, std::vector<Impact>* impacts) {
    std::vector<Vec3> heroes;
    registry.each<Hero>([&](entity::Entity, const Hero& hero) { if (hero.placed && hero.health > 0.f) heroes.push_back(hero.feet); });
    std::vector<entity::Entity> gone; // no structural edits during each()
    std::vector<Taken> taken;
    registry.each<Pickup>([&](entity::Entity entity, Pickup& pickup) {
        pickup.age += seconds;
        for (const Vec3 feet : heroes) {
            if (std::hypot(feet.x - pickup.point.x, feet.z - pickup.point.z) > pickup.reach || std::fabs(feet.y - pickup.point.y) > 2.5f) continue;
            taken.push_back({pickup.id, pickup.point});
            if (impacts && !pickup.effect.empty()) impacts->push_back({pickup.point, pickup.effect});
            gone.push_back(entity);
            return;
        }
        if (pickup.seconds > 0.f && pickup.age >= pickup.seconds) gone.push_back(entity);
    });
    for (const auto entity : gone) registry.destroy(entity);
    for (auto& event : taken) registry.emplace<Taken>(registry.create(), std::move(event));
}

} // namespace fuhgame::runtime
