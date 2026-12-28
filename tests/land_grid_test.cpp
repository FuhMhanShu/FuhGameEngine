// NavGrid::buildLand(): the whole landscape as one grid, made from the generated world alone.
#include <fuhgame/physics/collision_world.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <chrono>
#include <cmath>
#include <iostream>

using fuhgl::math::Vec3;
static int failures = 0;
static void check(bool good, const char* what) {
    if (!good) { std::cerr << "FAILED: " << what << '\n'; ++failures; }
}
static void quad(fuhgl::render::MeshData& mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
    const auto first = std::uint32_t(mesh.vertexCount());
    for (const Vec3& p : {a, b, c, d})
        for (float f : {p.x, p.y, p.z, 0.f, 1.f, 0.f, 1.f, 1.f, 1.f, 0.f, 0.f}) mesh.vertices.push_back(f);
    for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(first + i);
}

int main() {
    using namespace fuhgame;
    static_assert(fuhgl::render::MeshData::kFloatsPerVertex == 11);
    fuhglgraphics::procedural::GeneratedWorld world;
    std::string error;
    check(project::generateFlatWorld(600.f, world, error), "flat world");
    // A house of 10 x 6 m, turned by a quarter, in the way of a walk along x.
    fuhglgraphics::procedural::PlacedMesh house;
    quad(house.mesh, {-5, 0, -3}, {5, 0, -3}, {5, 4, 3}, {-5, 4, 3});
    house.position = {0, 0, 0};
    house.rotY = 1.5707963f;
    house.scale = 1.f;
    world.buildings.push_back(house);
    // A river across the whole land with one bridge at x = 100, z = 40.
    fuhglgraphics::water::River river;
    quad(river.surface, {-300, 1, 95}, {300, 1, 95}, {300, 1, 105}, {-300, 1, 105});
    world.geoRivers.push_back(river);
    quad(world.bridges, {98, .3f, 94}, {102, .3f, 94}, {102, 1.2f, 100}, {98, 1.2f, 100});
    quad(world.bridges, {98, 1.2f, 100}, {102, 1.2f, 100}, {102, .3f, 106}, {98, .3f, 106});

    physics::CollisionWorld collision(world); // no chunk is active, nothing had to be loaded
    check(collision.addBox({{{20, 0, -1}, {22, 2, 1}}}), "box");
    runtime::NpcAgents npcs;
    const auto started = std::chrono::steady_clock::now();
    check(npcs.build({}, collision, error, {}, false, true), "land grid");
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    const auto& grid = npcs.grid();
    check(grid.width() > 1100 && grid.depth() > 1100, "covers the whole land");
    check(grid.walkableCount() > 1200000, "most of it is free");

    int x = 0, z = 0;
    const auto walkable = [&](float px, float pz) { return grid.cellAt({px, 0, pz}, x, z) && grid.walkable(x, z); };
    check(!walkable(0, 0) && !walkable(0, 4.9f) && !walkable(3.2f, 0), "nobody stands in the house or against its wall");
    check(walkable(4.5f, 0) && walkable(0, 6.5f), "beside it there is room: it stands turned");
    check(!walkable(21, 0) && walkable(24, 0), "a box blocks");
    check(!walkable(0, 100), "the river is no way");
    check(walkable(100, 100) && std::abs(grid.ground(x, z) - 1.2f) < .1f, "the deck of the bridge is, at its own height");

    std::vector<Vec3> path;
    check(grid.findPath({-20, 0, 0}, {30, 0, 0}, path, 200000), "around the house");
    for (const auto& p : path) check(walkable(p.x, p.z), "the way never leads through a wall");
    check(grid.findPath({80, 0, 60}, {80, 0, 140}, path, 400000), "across the river");
    bool bridge = false;
    for (std::size_t i = 1; i < path.size(); ++i)
        for (float t = 0; t <= 1; t += .02f) {
            const Vec3 p = path[i - 1] + (path[i] - path[i - 1]) * t;
            bridge = bridge || (std::abs(p.x - 100) < 2.f && std::abs(p.z - 100) < 2.f);
        }
    check(bridge, "only over the bridge");
    const auto searched = std::chrono::steady_clock::now();
    check(grid.findPath({-200, 0, 80}, {-200, 0, 120}, path, 1500000), "a long way round to the bridge");
    std::cout << "300 m to the bridge and back: " << std::chrono::duration<double>(std::chrono::steady_clock::now() - searched).count() << " s\n";
    check(!grid.findPath({-20, 0, 0}, {-280, 0, 280}, path, 300), "the search gives up at its limit");
    check(grid.findPath({-20, 0, 0}, {0, 0, 0}, path, 200000, false, true) && std::hypot(path.back().x, path.back().z) < 5.f, "closest place beside the house");
    // A grid made ahead is taken when it fits the bodies, otherwise a new one is built.
    runtime::NpcAgents own, given, other;
    check(own.build({}, collision, error, {}, false, true), "own grid");
    runtime::NavGrid ready, small;
    check(ready.buildLand(collision, 0.4f, 1.8f, error) && small.buildLand(collision, 0.2f, 1.8f, error), "grids made ahead");
    check(given.build({}, collision, error, {}, false, true, &ready) && given.grid().walkableCount() == own.grid().walkableCount(), "the ready grid is the same");
    check(other.build({}, collision, error, {}, false, true, &small) && other.grid().walkableCount() == own.grid().walkableCount(), "a grid for thinner bodies is not used");
    std::cout << "600 x 600 m: " << seconds << " s, " << grid.walkableCount() << " cells\n";
    return failures ? 1 : 0;
}
