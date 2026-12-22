#include <fuhgame/runtime/spawn.hpp>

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
                       std::vector<DespawnRequest>& despawns) {
    take(registry, spawns);
    take(registry, despawns);
}

} // namespace fuhgame::runtime
