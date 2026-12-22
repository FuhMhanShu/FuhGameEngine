#include <fuhgame/runtime/spawn.hpp>

#include <fuhgame/runtime/game_logic.hpp>

#include <cmath>

namespace fuhgame::runtime {
namespace {
template<class Request>
void take(entity::Registry& registry, std::vector<Request>& output) {
    output.clear();
    std::vector<entity::Entity> done; // no structural edits during each()
    registry.each<Request>([&](entity::Entity entity, Request& request) {
        output.push_back(request);
        done.push_back(entity);
    });
    for (const auto entity : done) registry.destroy(entity);
}
} // namespace

void takeSpawnRequests(entity::Registry& registry, std::vector<SpawnRequest>& spawns,
                       std::vector<DespawnRequest>& despawns,
                       std::vector<VariableRequest>& variables) {
    take(registry, spawns);
    take(registry, despawns);
    take(registry, variables);
}

void applySpending(entity::Registry& registry, GameLogic& logic) {
    std::vector<SpendRequest> requests;
    take(registry, requests);
    for (const auto& request : requests) {
        const auto value = logic.value(request.variable);
        const bool paid = value && std::isfinite(request.cost) && request.cost >= 0.0 && *value >= request.cost &&
                          logic.setValue(request.variable, *value - request.cost);
        const auto answer = registry.create();
        registry.emplace<Spent>(answer, Spent{request.id, paid});
    }
}

} // namespace fuhgame::runtime
