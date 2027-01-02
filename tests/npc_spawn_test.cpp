// TD-02 (first slice): NPCs added and removed at run time, and the request queue.
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/spawn.hpp>
#include <fuhgame/runtime/quest_native_adapter.hpp>
#include <fuhgame/physics/collision_world.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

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
    { // straight down is calculated, a slanted ray is searched for: the same ground
        auto hills = world;
        for (std::size_t i = 0; i < hills.heightmap.size(); ++i) hills.heightmap[i] = 0.1f * float((i * 7) % 11);
        hills.heightScale = 2.f;
        physics::CollisionWorld bumpy(hills);
        bool same = true;
        for (int i = 0; i < 200; ++i) {
            const float x = -20.f + 0.2f * float(i), z = 15.f - 0.15f * float(i);
            physics::RayHit down, aside;
            same = same && bumpy.raycast({x, 9.f, z}, {x, -9.f, z}, down) && bumpy.raycast({x, 9.f, z}, {x + 1e-5f, -9.f, z}, aside) &&
                   std::abs(down.position.y - aside.position.y) < 2e-3f && std::abs(down.position.y - bumpy.terrain().heightAt(x, z)) < 1e-4f &&
                   std::abs(down.normal.y - aside.normal.y) < 1e-2f;
        }
        physics::RayHit none;
        check(same, "the ground straight below");
        check(!bumpy.raycast({0.f, 9.f, 0.f}, {0.f, 8.f, 0.f}, none) && !bumpy.raycast({0.f, 9.f, 0.f}, {0.f, 12.f, 0.f}, none), "too short or upwards: nothing");
        check(bumpy.raycast({0.f, -5.f, 0.f}, {0.f, -6.f, 0.f}, none) && none.fraction == 0.f, "below the ground counts at once");
    }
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

    // QE-03B.2b.2: real host owner, not an ECS surrogate. The same
    // quest bridge is used by Player and PlaySession after spawn processing.
    {
        runtime::NpcSpawnEpochs epochs;
        runtime::NpcAgents firstLevel, secondLevel;
        check(firstLevel.build({}, collision, error, {{0.f, 0.f, 0.f}}, false, false, nullptr, &epochs), "first identity materialization");
        project::PlacedNpc npc;
        npc.placement = "reused-name";
        std::size_t slot = 0;
        check(firstLevel.add(npc, slot, error), "spawn target");
        firstLevel.setHealth(slot, 10.f);
        entity::Registry queryRegistry;
        project::LevelInstance queryLevel;
        queryLevel.root = queryRegistry.create();
        project::NativeModuleRun modules;
        runtime::GameLogic logic; logic.build({});
        project::Manifest manifest;
        const std::set<std::string> levels{"town", "forest"};
        using project::FactAddress;
        using project::FactScopeKind;
        using project::FactStatus;
        const auto read = runtime::nativeWorldFactReader(modules, queryRegistry, logic, queryLevel, "town", levels, manifest, &firstLevel);
        const FactAddress discover{"npc", "incarnation", {FactScopeKind::Level, "town", {}, {}}, npc.placement};
        const auto discovery = read(discover);
        check(discovery.status == FactStatus::Value && !discovery.value.str.empty(), "discover runtime incarnation");
        FactAddress target{"npc", "exists", {FactScopeKind::SpawnedNpc, discovery.value.str, "town", {}}, "self"};
        check(read(target).status == FactStatus::Value && read(target).value.boolean, "live target");
        auto health = target; health.query = "health";
        auto defeated = target; defeated.query = "defeated";
        check(read(health).value.number == 10.0 && !read(defeated).value.boolean, "read actual host state");
        check(firstLevel.damage(npc.placement, 10.f), "defeat target");
        check(read(defeated).status == FactStatus::Value && read(defeated).value.boolean, "defeat before removal");
        check(firstLevel.remove(npc.placement), "retire target");
        check(read(target).status == FactStatus::Destroyed && read(discover).status == FactStatus::Unknown, "retired not discoverable");
        std::size_t replacement = 9;
        check(firstLevel.add(npc, replacement, error) && replacement == slot, "reuse the same name and slot");
        check(read(discover).value.str != discovery.value.str && read(target).status == FactStatus::Destroyed, "old incarnation never aliases replacement");
        auto wrong = target; wrong.scope.level = "forest";
        check(read(wrong).status == FactStatus::Unloaded, "inactive known level");
        wrong.scope.level = "missing";
        check(read(wrong).status == FactStatus::Unknown, "unknown level");
        wrong = target; wrong.scope.owner = "native.fake";
        check(read(wrong).status == FactStatus::InvalidAddress, "host NPC cannot claim native owner");
        check(secondLevel.build({}, collision, error, {{0.f, 0.f, 0.f}}, false, false, nullptr, &epochs), "new materialization");
        check(secondLevel.add(npc, replacement, error), "respawn in new materialization");
        check(secondLevel.spawnIdentity(npc.placement) != discovery.value.str, "fresh epoch across level builds");
        check(queryRegistry.destroy(queryLevel.root), "unload old materialization");
        queryLevel.root = queryRegistry.create();
        check(read(target).status == FactStatus::Unloaded, "retired bridge never reads new materialization");
        const auto nextRead = runtime::nativeWorldFactReader(modules, queryRegistry, logic, queryLevel, "town", levels, manifest, &secondLevel);
        check(nextRead(target).status == FactStatus::Unknown && nextRead(discover).status == FactStatus::Value, "same-level revisit cannot alias old identity");
    }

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

    // A crowd: keeps its distance, uses the width, queues at a wall and arrives in full.
    {
        const auto run = [&](float space, int count, int ticks, bool wall, std::size_t& home, std::size_t& striking) {
            runtime::NpcAgents crowd;
            check(crowd.build({}, collision, error, {{-24.f, 0.f, 0.f}, {24.f, 0.f, 0.f}}), "grid for a crowd");
            if (wall) crowd.setObstacle("wall", {0.f, 0.f, 0.f}, 32.f, 0.4f, 1.5707963f, 1.f);
            project::PlacedNpc one;
            one.origin = {-24.f, 0.f, 0.f};
            one.npc.speed = 2.0;
            std::size_t slot = 0;
            for (int i = 0; i < count; ++i) {
                one.placement = "c" + std::to_string(i);
                check(crowd.add(one, slot, error, {{24.f, 0.f, 0.f}}), "crowd spawns");
                crowd.setHealth(slot, 1.f);
                crowd.setStrength(slot, 1.f);
                crowd.setSpace(slot, space);
            }
            home = 0;
            for (int tick = 0; tick < ticks; ++tick) {
                crowd.tick(collision, {-20.f, 50.f, -20.f}, 0.3f, 1.8f, 1.f / 60.f, {}, touches);
                for (auto& name : crowd.takeArrivals()) { crowd.remove(name); ++home; }
            }
            std::vector<fuhgl::math::Vec3> places;
            striking = 0;
            for (std::size_t i = 0; i < crowd.count(); ++i)
                if (const auto& agent = crowd.agent(i); !agent.removed) places.push_back(agent.feet), striking += agent.striking;
            check(crowd.trespasses() == 0, "nobody walks through the wall");
            return places;
        };
        const auto closest = [](const std::vector<fuhgl::math::Vec3>& places) { // average distance to the nearest other
            float sum = 0.f;
            for (std::size_t i = 0; i < places.size(); ++i) {
                float best = 1e9f;
                for (std::size_t k = 0; k < places.size(); ++k) if (k != i) best = std::min(best, std::hypot(places[i].x - places[k].x, places[i].z - places[k].z));
                sum += best;
            }
            return sum / float(std::max<std::size_t>(1, places.size()));
        };
        const auto width = [](const std::vector<fuhgl::math::Vec3>& places) {
            float low = 1e9f, high = -1e9f;
            for (const auto& p : places) low = std::min(low, p.z), high = std::max(high, p.z);
            return high - low;
        };
        std::size_t home = 0, striking = 0;
        const auto file = run(0.f, 40, 600, false, home, striking);
        check(width(file) < 0.5f, "without space all walk on one line, as before");
        const auto wide = run(1.f, 40, 600, false, home, striking);
        std::cout << "crowd: " << closest(wide) << " m apart, " << width(wide) << " m wide\n";
        check(closest(wide) > 0.6f && width(wide) > 3.f, "a crowd keeps its distance and spreads");
        check(width(run(1.f, 1, 300, false, home, striking)) < 0.01f, "who walks alone stays on the way");
        run(1.f, 40, 60 * 60, false, home, striking);
        check(home == 40, "all of them arrive");
        run(1.f, 1500, 60 * 120, false, home, striking);
        check(home == 1500, "a horde of 1500 arrives too");
        const auto queue = run(1.f, 400, 60 * 30, true, home, striking);
        std::cout << "at the wall: " << striking << " of " << queue.size() << " strike, " << closest(queue) << " m apart\n";
        check(home == 0 && striking > 5 && striking < 150, "at a wall the front rows strike, the others wait");
        check(closest(queue) > 0.35f, "and do not stand in each other");
    }

    { // More goals than 16 at a time: every field is calculated once and stays, instead of pushing out the next one.
        static_assert(runtime::NpcAgents::fieldLimit(384 * 384) == 64 && runtime::NpcAgents::fieldLimit(2048 * 2048) == 16);
        runtime::NpcAgents crowd;
        check(crowd.build({}, collision, error, {{-24.f, 0.f, 0.f}, {24.f, 0.f, 0.f}}), "grid for many goals");
        constexpr int goals = 40;
        for (int i = 0; i < goals * 2; ++i) {
            project::PlacedNpc one;
            one.placement = "g" + std::to_string(i);
            one.origin = {-24.f, 0.f, 0.f};
            one.npc.speed = 2.0;
            std::size_t slot = 0;
            check(crowd.add(one, slot, error, {{4.f + 4.f * float(i % goals / 8), 0.f, float(i % 8) - 3.5f}}), "spawn with its own goal");
        }
        for (int tick = 0; tick < 600; ++tick) crowd.tick(collision, {-60.f, 0.f, -60.f}, 0.3f, 1.8f, 1.f / 60.f, {}, touches);
        std::cout << "fields: " << crowd.fieldsStarted() << " started for " << goals << " goals\n";
        check(crowd.fieldsStarted() == std::size_t(goals), "one field per goal, none calculated twice");
    }

    { // Two big ones at one waypoint: each on its own lane, which comes from the order of spawning, they circled around it for ever.
        const struct { int first, second; fuhgl::math::Vec3 at, from; } cases[] = {{13, 18, {-12.8057f, 0.f, 3.31526f}, {-0.414005f, 0.f, -1.82705f}},
            {5, 44, {-13.4488f, 0.f, 1.8334f}, {-1.15393f, 0.f, 1.13966f}}, {37, 92, {-10.5238f, 0.f, -1.98367f}, {-2.49099f, 0.f, -1.13727f}}};
        for (const auto& now : cases) {
            runtime::NpcAgents pair;
            check(pair.build({}, collision, error, {{-24.f, 0.f, 0.f}, {24.f, 0.f, 0.f}}), "grid for big ones");
            for (int i = 0; i <= now.second; ++i) {
                project::PlacedNpc one;
                one.placement = "big" + std::to_string(i);
                one.origin = i == now.first ? now.at : i == now.second ? now.at + now.from : fuhgl::math::Vec3{15.f, 0.f, 0.f};
                one.npc.speed = 1.4;
                std::size_t slot = 0;
                check(pair.add(one, slot, error, {{-4.f, 0.f, 0.f}, {10.f, 0.f, 0.f}, {20.f, 0.f, 0.f}}), "big one spawns");
                if (i == now.first || i == now.second) pair.setSpace(slot, 3.f);
            }
            for (int tick = 0; tick < 4200; ++tick) pair.tick(collision, {-60.f, 0.f, -60.f}, 0.3f, 1.8f, 1.f / 60.f, {}, touches);
            check(pair.agent(std::size_t(now.first)).routeLeg > 0 && pair.agent(std::size_t(now.second)).routeLeg > 0, "two big ones pass a shared waypoint");
        }
    }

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
    registry.emplace<runtime::PrepareLevel>(registry.create(), runtime::PrepareLevel{"north", std::nullopt});
    registry.emplace<runtime::PrepareLevel>(registry.create(), runtime::PrepareLevel{"east", fuhgl::math::Vec3{1, 2, 3}});
    const auto soon = runtime::takePrepare(registry);
    check(soon && soon->level == "east" && soon->near && soon->near->z == 3.f, "the last wish counts");
    check(!runtime::takePrepare(registry), "wishes are gone");
    return failures == 0 ? 0 : 1;
}
