// TD-02 (first slice): NPCs added and removed at run time, and the request queue.
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/spawn.hpp>
#include <fuhgame/physics/collision_world.hpp>

#include <iostream>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; }
}
} // namespace

int main() {
    using namespace fuhgame;
    std::string error;
    fuhglgraphics::procedural::GeneratedWorld world;
    if (!project::generateFlatWorld(64.f, world, error)) { std::cerr << error << '\n'; return 1; }
    physics::CollisionWorld collision(world);
    runtime::NpcAgents npcs;
    check(npcs.build({}, collision, error, {{0.f, 0.f, 0.f}}), "grid from a reserved area only");
    check(npcs.grid().walkableCount() > 0, "reserved area is walkable");

    project::PlacedNpc placed;
    placed.placement = "a";
    std::size_t first = 9, second = 9;
    check(npcs.add(placed, first, error) && first == 0 && npcs.present() == 1, "spawn");
    check(!npcs.add(placed, second, error), "duplicate name refused");
    placed.origin = {500.f, 0.f, 500.f};
    placed.placement = "far";
    check(!npcs.add(placed, second, error), "spawn outside the grid refused");
    check(npcs.remove("a") && npcs.present() == 0, "remove");
    check(!npcs.remove("a"), "second remove refused");
    placed.origin = {};
    for (int i = 0; i < 100; ++i) {
        placed.placement = "z" + std::to_string(i);
        check(npcs.add(placed, second, error) && npcs.remove(placed.placement), "spawn and remove again");
    }
    check(npcs.count() == 1, "freed slot is reused");

    // TD-04: a route ends in exactly one arrival.
    placed.placement = "runner";
    placed.npc.speed = 4.0;
    check(npcs.add(placed, second, error, {{6.f, 0.f, 0.f}, {6.f, 0.f, 6.f}}), "spawn with route");
    std::vector<runtime::LogicZoneEvent> touches;
    std::vector<std::string> arrived;
    for (int tick = 0; tick < 600; ++tick) {
        npcs.tick(collision, {-20.f, 0.f, -20.f}, 0.3f, 1.8f, 1.f / 60.f, {}, touches);
        for (auto& name : npcs.takeArrivals()) arrived.push_back(name);
    }
    check(arrived.size() == 1 && arrived[0] == "runner", "arrives once at the end of the route");

    entity::Registry registry;
    const auto spawn = registry.create();
    registry.emplace<runtime::SpawnRequest>(spawn, runtime::SpawnRequest{"a", "zombie", "gate"});
    const auto despawn = registry.create();
    registry.emplace<runtime::DespawnRequest>(despawn, runtime::DespawnRequest{"a"});
    std::vector<runtime::SpawnRequest> spawns;
    std::vector<runtime::DespawnRequest> despawns;
    std::vector<runtime::VariableRequest> variables;
    runtime::takeSpawnRequests(registry, spawns, despawns, variables);
    check(spawns.size() == 1 && despawns.size() == 1 && spawns[0].at == "gate", "requests taken");
    runtime::takeSpawnRequests(registry, spawns, despawns, variables);
    check(spawns.empty() && despawns.empty(), "request entities destroyed");
    return failures == 0 ? 0 : 1;
}
