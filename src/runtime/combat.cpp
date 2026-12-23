#include <fuhgame/runtime/combat.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
using fuhgl::math::Vec3;

void runAttacks(entity::Registry& registry, NpcAgents& npcs, const LocatePlacement& locate, float seconds,
                std::vector<Shot>& shots) {
    shots.clear();
    std::vector<std::string> defeated; // no structural edits during each()
    const auto flat = [](Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); };
    registry.each<Attacker>([&](entity::Entity, Attacker& attacker) {
        attacker.cooldown = std::max(0.f, attacker.cooldown - seconds);
        Vec3 from;
        if (attacker.cooldown > 0.f || !locate(attacker.at, from)) return;
        std::size_t best = npcs.count(), leg = 0;
        float left = 0.f;
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& agent = npcs.agent(i);
            if (agent.removed || agent.health <= 0.f || flat(agent.feet, from) > attacker.range) continue;
            const float rest = agent.routeLeg < agent.route.size() ? flat(agent.feet, agent.route[agent.routeLeg]) : 0.f;
            if (best == npcs.count() || agent.routeLeg > leg || (agent.routeLeg == leg && rest < left)) {
                best = i;
                leg = agent.routeLeg;
                left = rest;
            }
        }
        if (best == npcs.count()) return;
        attacker.cooldown = attacker.interval;
        const auto& target = npcs.agent(best);
        shots.push_back({from, target.feet, attacker.at});
        if (npcs.damage(target.placement, attacker.damage)) defeated.push_back(target.placement);
    });
    for (const auto& id : defeated) {
        const auto event = registry.create();
        registry.emplace<Defeated>(event, Defeated{id});
    }
}

} // namespace fuhgame::runtime
