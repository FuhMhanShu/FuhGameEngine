// Scenery on slopes: tilts, follows or stands upright, and houses are solid. Pads level the ground.
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/scenery_ground.hpp>
#include <fuhgame/runtime/spawn.hpp>

#include <cmath>
#include <iostream>

int main() {
    using namespace fuhgame;
    using fuhgl::math::Vec3;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) {
        if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; }
    };
    const auto block = [](const std::string& name, Vec3 half, float height, project::ModelSolid solid, project::ModelStand stand) {
        project::ModelMesh model;
        model.name = name;
        model.frames.resize(1);
        auto& mesh = model.frames[0];
        for (int i = 0; i < 8; ++i)
            mesh.vertices.insert(mesh.vertices.end(), {i & 1 ? half.x : -half.x, i & 2 ? height : 0.f, i & 4 ? half.z : -half.z, 0, 1, 0, 1, 1, 1, 0, 0});
        mesh.indices = {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3};
        model.solid = solid;
        model.stand = stand;
        return std::make_shared<const project::ModelMesh>(std::move(model));
    };
    const runtime::GroundAt slope = [](float x, float z) { return 5.f + 0.2f * x - 0.1f * z; };
    project::LevelScenery item{"fence", 3, 4, 30};
    const auto fence = block("fence", {2.f, 0.f, 0.5f}, 1.f, project::ModelSolid::Box, project::ModelStand::Lean);
    const auto pose = runtime::sceneryPose(item, runtime::footprint(*fence), slope);
    float worst = 0.f;
    for (const float x : {-2.f, 2.f})
        for (const float z : {-0.5f, 0.5f}) {
            const Vec3 corner = pose.at + pose.turn * Vec3{x, 0.f, z};
            worst = std::max(worst, std::abs(corner.y - slope(corner.x, corner.z)));
        }
    check(worst < 0.02f, "a fence lies on the slope");
    const auto post = block("post", {0.5f, 0.f, 0.5f}, 2.f, project::ModelSolid::No, project::ModelStand::Follow);
    check(std::abs((runtime::sceneryPose(item, runtime::footprint(*post), slope).turn * Vec3{0.f, 1.f, 0.f}).y - 1.f) < 1e-5f, "a post stays upright");
    check(runtime::footprint(*block("house", {3.f, 0.f, 3.f}, 5.f, project::ModelSolid::Mesh, project::ModelStand::Upright)).empty(), "a house as well");

    // Nobody walks through a house, but around it.
    std::string error;
    fuhglgraphics::procedural::GeneratedWorld world;
    if (!project::generateFlatWorld(64.f, world, error)) { std::cerr << error << '\n'; return 1; }
    physics::CollisionWorld collision(world);
    project::LevelLandscape landscape;
    landscape.scenery = {{"house", 0, 0}, {"bush", 8, 0}, {"nobody", 9, 9}};
    const runtime::FindModel find = [&](const std::string& name) -> std::shared_ptr<const project::ModelMesh> {
        if (name == "house") return block("house", {3.f, 0.f, 3.f}, 5.f, project::ModelSolid::Mesh, project::ModelStand::Upright);
        if (name == "bush") return block("bush", {1.f, 0.f, 1.f}, 2.f, project::ModelSolid::No, project::ModelStand::Upright);
        return nullptr;
    };
    std::size_t triangles = 0;
    check(runtime::addSolidScenery(landscape, [&](float x, float z) { return world.heightAt(x, z); }, find, collision, triangles, error) && triangles == 12, "one solid house");
    physics::RayHit hit;
    check(collision.raycast({-6.f, 1.f, 0.f}, {6.f, 1.f, 0.f}, hit) && std::abs(hit.position.x + 3.f) < 0.01f, "its wall stops a ray");
    check(collision.residentChunks().size() == 1, "rigid bodies see it too");
    runtime::NpcAgents npcs;
    check(npcs.build({}, collision, error, {{-10.f, 0.f, 0.f}, {10.f, 0.f, 0.f}}), "grid");
    std::vector<Vec3> path;
    check(npcs.grid().findPath({-6.f, 0.f, 0.f}, {6.f, 0.f, 0.f}, path) && path.size() > 2, "way around");
    for (std::size_t i = 1; i < path.size(); ++i)
        check(!collision.raycast(path[i - 1] + Vec3{0.f, 1.f, 0.f}, path[i] + Vec3{0.f, 1.f, 0.f}, hit), "no step through the wall");
    check(!npcs.grid().findPath({-6.f, 0.f, 0.f}, {0.f, 0.f, 0.f}, path) && npcs.grid().findPath({-6.f, 0.f, 0.f}, {0.f, 0.f, 0.f}, path, 200000, false, true) &&
              std::hypot(path.back().x, path.back().z) > 3.f && std::hypot(path.back().x, path.back().z) < 5.f, "clicked on the house: up to its wall");

    // A tower that a module puts up while the game runs, and takes away again.
    check(npcs.build({}, collision, error, {{-24.f, 0.f, 0.f}, {10.f, 0.f, 0.f}}), "a longer grid");
    entity::Registry registry;
    const auto tower = registry.create();
    registry.emplace<runtime::Prop>(tower, runtime::Prop{"hill", "house"});
    registry.emplace<runtime::Prop>(registry.create(), runtime::Prop{"hill#light", "bush"});
    runtime::SolidProps props;
    const runtime::SolidProps::Locate locate = [](const std::string& id, Vec3& at, float& yaw) { at = {-15.f, 0.f, 0.f}; yaw = 0.785f; return id == "hill"; };
    const auto across = [&] { // straight or around it
        if (!npcs.grid().findPath({-22.f, 0.f, 0.f}, {-9.f, 0.f, 0.f}, path)) return false;
        float way = 0.f;
        for (std::size_t i = 1; i < path.size(); ++i) way += std::hypot(path[i].x - path[i - 1].x, path[i].z - path[i - 1].z);
        return way < 13.6f;
    };
    int x = 0, z = 0;
    check(across(), "free at first");
    props.update(registry, npcs, locate, find);
    check(props.count() == 1 && !across() && npcs.grid().forbidden({-15.f + 3.f * 0.7071f, 0.f, -3.f * 0.7071f}, true) == npcs.grid().forbidden({-15.f - 3.f * 0.7071f, 0.f, 3.f * 0.7071f}, true), "its walls close the way");
    check(npcs.grid().cellAt({-15.f + 2.1f, 0.f, 2.1f}, x, z) && !npcs.grid().walkable(x, z, true) && npcs.grid().cellAt({-15.f + 3.3f, 0.f, 3.3f}, x, z) && npcs.grid().walkable(x, z), "turned like the placement");
    const auto revision = npcs.grid().revision();
    props.update(registry, npcs, locate, find);
    check(npcs.grid().revision() == revision, "nothing to do while nothing changes");
    registry.destroy(tower);
    props.update(registry, npcs, locate, find);
    check(across(), "gone, the way is free");

    // Placements go onto the ground when they are near it, others keep their height.
    project::LevelDocument level;
    level.world.emplace();
    level.world->landscape.emplace();
    level.authored.resize(2);
    level.authored[0].transform.translation[1] = world.heightAt(0.f, 0.f) + 0.8;
    level.authored[1].transform.translation[1] = world.heightAt(0.f, 0.f) + 6;
    project::settlePlacements(level, world);
    check(level.authored[0].transform.translation[1] > world.heightAt(0.f, 0.f) + 0.7, "only when the level asks for it");
    level.world->landscape->settle = 1;
    project::settlePlacements(level, world);
    check(std::abs(level.authored[0].transform.translation[1] - world.heightAt(0.f, 0.f)) < 1e-4 && level.authored[1].transform.translation[1] > 5.5, "settles");
    if (failures) std::cerr << failures << " checks failed\n";
    return failures ? 1 : 0;
}
