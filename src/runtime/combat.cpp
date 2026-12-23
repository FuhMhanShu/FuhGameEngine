#include <fuhgame/runtime/combat.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
using fuhgl::math::Vec3;
namespace {
float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

/// Speed over the ground and upwards: the direction a projectile points in.
Vec3 heading(const Projectile& p) {
    const Vec3 way = p.to - p.from;
    const float share = p.duration > 0.f ? p.time / p.duration : 1.f;
    return {way.x, way.y + 4.f * p.by.arc * flat(p.from, p.to) * (1.f - 2.f * share), way.z};
}
}

Vec3 Projectile::position() const noexcept {
    const float share = duration > 0.f ? std::min(1.f, time / duration) : 1.f;
    Vec3 at = from + (to - from) * share;
    at.y += 4.f * by.arc * flat(from, to) * share * (1.f - share);
    return at;
}
float Projectile::yaw() const noexcept { return std::atan2(from.x - to.x, from.z - to.z); }
float Projectile::pitch() const noexcept {
    const Vec3 way = heading(*this);
    return std::atan2(way.y, std::hypot(way.x, way.z));
}

void runAttacks(entity::Registry& registry, NpcAgents& npcs, const LocatePlacement& locate, float seconds,
                std::vector<Shot>& shots, std::vector<Impact>* impacts) {
    shots.clear();
    if (impacts) impacts->clear();
    std::vector<std::string> defeated; // no structural edits during each()
    const auto hit = [&](const NpcAgents::Agent& agent, const Attacker& by) {
        const std::string name = agent.placement;
        if (by.slow > 0.f) npcs.slow(name, by.slow, by.slowSeconds);
        if (npcs.damage(name, by.damage)) defeated.push_back(name);
    };
    const auto land = [&](Vec3 at, const std::string& target, const Attacker& by) {
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& agent = npcs.agent(i);
            if (agent.removed || agent.health <= 0.f) continue;
            if (by.splash > 0.f ? flat(agent.feet, at) <= by.splash : agent.placement == target) hit(agent, by);
        }
        if (impacts) impacts->push_back({at, by.impact});
    };

    std::vector<entity::Entity> landed;
    registry.each<Projectile>([&](entity::Entity entity, Projectile& flying) {
        flying.time += seconds;
        if (!flying.target.empty())
            for (std::size_t i = 0; i < npcs.count(); ++i)
                if (const auto& agent = npcs.agent(i); !agent.removed && agent.placement == flying.target)
                    flying.to = agent.feet + Vec3{0.f, float(agent.npc.height) * 0.6f, 0.f};
        if (flying.time < flying.duration) return;
        land(flying.to, flying.target, flying.by);
        landed.push_back(entity);
    });
    for (const auto entity : landed) registry.destroy(entity);

    std::vector<Projectile> launched;
    registry.each<Attacker>([&](entity::Entity, Attacker& attacker) {
        attacker.cooldown = std::max(0.f, attacker.cooldown - seconds);
        Vec3 from;
        if (attacker.cooldown > 0.f || !locate(attacker.at, from)) return;
        std::size_t best = npcs.count(), leg = 0;
        float left = 0.f;
        bool fresh = false; // not slowed yet; only counts for attackers that slow
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& agent = npcs.agent(i);
            const float distance = flat(agent.feet, from);
            if (agent.removed || agent.health <= 0.f || distance > attacker.range || distance < attacker.minRange) continue;
            const float rest = agent.routeLeg < agent.route.size() ? flat(agent.feet, agent.route[agent.routeLeg]) : 0.f;
            const bool unslowed = attacker.slow > 0.f && agent.slowLeft <= 0.f;
            const bool ahead = agent.routeLeg > leg || (agent.routeLeg == leg && rest < left);
            if (best == npcs.count() || (unslowed != fresh ? unslowed : ahead)) {
                best = i;
                leg = agent.routeLeg;
                left = rest;
                fresh = unslowed;
            }
        }
        if (best == npcs.count()) return;
        attacker.cooldown = attacker.interval;
        const auto& target = npcs.agent(best);
        if (attacker.speed <= 0.f) {
            shots.push_back({from, target.feet, attacker.at});
            land(target.feet, target.placement, attacker);
            return;
        }
        Projectile flying;
        flying.by = attacker;
        flying.from = from + Vec3{0.f, attacker.turretHeight + attacker.muzzle, 0.f};
        flying.to = target.feet;
        flying.duration = flat(from, flying.to) / attacker.speed;
        if (attacker.splash > 0.f) { // where the target will be
            for (int i = 0; i < 2; ++i) {
                flying.to = npcs.ahead(best, flying.duration);
                flying.duration = flat(from, flying.to) / attacker.speed;
            }
        } else flying.target = target.placement;
        shots.push_back({from, flying.to, attacker.at});
        launched.push_back(std::move(flying));
    });
    for (auto& flying : launched) registry.emplace<Projectile>(registry.create(), std::move(flying));
    for (const auto& id : defeated) registry.emplace<Defeated>(registry.create(), Defeated{id});
}

} // namespace fuhgame::runtime
