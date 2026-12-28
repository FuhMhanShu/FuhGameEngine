#include <fuhgame/runtime/spawn.hpp>

#include <fuhgame/runtime/game_logic.hpp>

#include <cmath>
#include <map>
#include <string>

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
        auto costs = request.more;
        costs.insert(costs.begin(), {request.variable, request.cost});
        // First check everything, then pay: a part of the price is never lost. A variable may appear twice.
        std::map<std::string, double> total;
        bool paid = true;
        for (const auto& [variable, cost] : costs) {
            paid = paid && std::isfinite(cost) && cost >= 0.0;
            total[variable] += cost;
        }
        for (const auto& [variable, cost] : total) {
            const auto value = logic.value(variable);
            paid = paid && value && *value >= cost;
        }
        if (paid)
            for (const auto& [variable, cost] : total) paid = logic.setValue(variable, *logic.value(variable) - cost) && paid;
        const auto answer = registry.create();
        registry.emplace<Spent>(answer, Spent{request.id, paid});
    }
}

std::optional<TravelRequest> takeTravel(entity::Registry& registry) {
    std::vector<TravelRequest> requests;
    take(registry, requests);
    if (requests.empty()) return std::nullopt;
    return requests.front();
}

std::optional<PrepareLevel> takePrepare(entity::Registry& registry) {
    std::vector<PrepareLevel> wishes;
    take(registry, wishes);
    if (wishes.empty()) return std::nullopt;
    return wishes.back();
}

} // namespace fuhgame::runtime
