#include <fuhgame/runtime/obstacles.hpp>
#include <fuhgame/runtime/spawn.hpp>

namespace fuhgame::runtime {

std::vector<std::string> Obstacles::update(entity::Registry& registry, NpcAgents& npcs, const Locate& locate, float seconds) {
    // Hits first: every NPC at a wall lowers its health.
    std::map<std::string, float> hits;
    for (std::size_t i = 0; i < npcs.count(); ++i)
        if (npcs.agent(i).striking && npcs.agent(i).blow < 0.f && !npcs.agent(i).removed) hits[npcs.agent(i).block] += npcs.agent(i).strength * npcs.agent(i).spurred * seconds;
    std::map<std::string, Barrier> wanted;
    std::vector<std::string> fallen;
    registry.each<Obstacle>([&](entity::Entity, Obstacle& obstacle) {
        const auto hit = hits.find(obstacle.at);
        const auto known = known_.find(obstacle.at);
        bool broken = known != known_.end() && known->second.broken && obstacle.health <= 0.f;
        if (hit != hits.end() && obstacle.health > 0.f && (obstacle.health -= hit->second) <= 0.f) {
            obstacle.health = 0.f;
            fallen.push_back(obstacle.at);
            broken = true;
        }
        if (!broken && known != known_.end() && known->second.health > 0.f && obstacle.health <= 0.f) { // by a projectile
            fallen.push_back(obstacle.at);
            broken = true;
        }
        wanted[obstacle.at] = {obstacle.halfX, obstacle.halfZ, obstacle.health, obstacle.detour, obstacle.gap, obstacle.friendGap, broken};
    });
    for (const auto& at : fallen) registry.emplace<Broken>(registry.create(), Broken{at});
    for (const auto& [at, barrier] : known_)
        if (!wanted.count(at)) npcs.removeObstacle(at);
    for (auto& [at, barrier] : wanted) {
        const auto known = known_.find(at);
        if (barrier.broken) {
            if (known == known_.end() || !known->second.broken) npcs.removeObstacle(at);
            continue;
        }
        const bool same = known != known_.end() && known->second.halfX == barrier.halfX && known->second.halfZ == barrier.halfZ &&
                          known->second.detour == barrier.detour && known->second.gap == barrier.gap && known->second.friendGap == barrier.friendGap;
        // The way is weighed again once nobody strikes any more, not with every blow.
        if (same && !known->second.broken && (barrier.health == known->second.health || !hits.empty())) {
            barrier.health = known->second.health;
            continue;
        }
        fuhgl::math::Vec3 center;
        float yaw = 0.f;
        if (locate(at, center, yaw))
            npcs.setObstacle(at, center, barrier.halfX, barrier.halfZ, yaw,
                             barrier.health > 0.f ? barrier.detour + 0.05f * barrier.health : 0.f, barrier.gap, barrier.friendGap);
    }
    known_ = std::move(wanted);
    return fallen;
}

} // namespace fuhgame::runtime
