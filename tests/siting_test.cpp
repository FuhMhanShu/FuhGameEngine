// Free building: places made at run time, and where something fits.
#include <fuhgame/runtime/siting.hpp>


#include <fuhglgraphics/procedural/worldgen.hpp>

#include <cmath>
#include <iostream>

int main() {
    using namespace fuhgame;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; } };

    entity::Registry registry;
    runtime::ModuleAnchors anchors{{"base", {{1.f, 0.f, 1.f}, 0.f}}};
    std::map<std::string, bool> own;
    const auto tower = registry.create(), wrong = registry.create();
    registry.emplace<runtime::Site>(tower, runtime::Site{"tower-1", {5.f, 2.f, -3.f}, 90.f});
    registry.emplace<runtime::Site>(wrong, runtime::Site{"base", {9.f, 9.f, 9.f}, 0.f});
    runtime::syncSites(registry, anchors, own);
    check(anchors.count("tower-1") && anchors["tower-1"].position.x == 5.f && std::abs(anchors["tower-1"].yaw - 1.5707963f) < 1e-4f, "a site becomes a placement");
    check(anchors["base"].position.x == 1.f, "placements of the level stay where they are");
    registry.get<runtime::Site>(tower)->at.x = 6.f;
    runtime::syncSites(registry, anchors, own);
    check(anchors["tower-1"].position.x == 6.f, "it can move");
    registry.destroy(tower);
    registry.destroy(wrong);
    runtime::syncSites(registry, anchors, own);
    check(anchors.size() == 1 && own.empty(), "it goes with its entity, the level's placement does not");

    // Flat ground up to z = 10, a steep bank behind it, and a wall.
    fuhglgraphics::procedural::GeneratedWorld ground;
    ground.gridW = ground.gridH = 41;
    ground.sizeX = ground.sizeZ = 40.f;
    ground.heightScale = 1.f;
    ground.waterLevelWorld = -5.f;
    ground.heightmap.assign(41 * 41, 0.f);
    for (int row = 30; row < 41; ++row)
        for (int column = 0; column < 41; ++column) ground.heightmap[std::size_t(row * 41 + column)] = 0.6f * float(row - 30);
    physics::CollisionWorld world(ground);
    check(world.addBox({{{9.f, 0.f, -10.f}, {10.f, 3.f, 10.f}}}), "wall");
    runtime::NavGrid grid;
    std::string error;
    check(grid.build(world, {-15.f, -15.f}, {15.f, 15.f}, {{0.f, 0.f, 0.f}}, 0.4f, 1.8f, error), "grid");
    runtime::Siting siting;
    fuhgl::math::Vec3 at{0.f, 7.f, 0.f};
    check(runtime::siteFits(grid, at, siting) && std::abs(at.y) < 0.05f, "fits on open ground and stands on it");
    at = {8.f, 0.f, 0.f};
    check(!runtime::siteFits(grid, at, siting), "not into a wall");
    at = {0.f, 0.f, 12.f};
    check(!runtime::siteFits(grid, at, siting), "not on a steep bank");
    at = {0.f, 0.f, 10.5f};
    check(runtime::siteFits(grid, at, siting) && at.y > 0.3f, "on a gentle one at its highest point");
    at = {-200.f, 0.f, 0.f};
    check(!runtime::siteFits(grid, at, siting), "not outside the grid");
    grid.setObstacle("tower", {3.f, 0.f, 0.f}, 1.4f, 1.4f, 0.f);
    at = {0.5f, 0.f, 0.f};
    check(!runtime::siteFits(grid, at, siting), "not into something else");
    siting.halfX = 0.4f;
    siting.halfZ = 3.f;
    check(runtime::siteFits(grid, at, siting), "a narrow one fits beside it");
    siting.turn = 90.f;
    check(!runtime::siteFits(grid, at, siting), "turned it does not");
    // Collision of the whole body: walls, eaves and roofs, not only the ground.
    siting = {};
    siting.height = 7.f;
    check(runtime::siteClear(world, {0.f, 0.f, 0.f}, siting), "clear in the open");
    check(!runtime::siteClear(world, {8.f, 0.f, 0.f}, siting), "a wall within the footprint");
    check(world.addBox({{{-12.f, 4.f, -3.f}, {-6.f, 4.3f, 3.f}}}), "roof on posts");
    at = {-9.f, 0.f, 0.f};
    check(runtime::siteFits(grid, at, siting) && !runtime::siteClear(world, at, siting), "the ground is free, but there is an eave in the way");
    siting.height = 1.f;
    check(!runtime::siteClear(world, at, siting), "nothing is built under a roof, however low");
    std::vector<physics::CollisionTriangle> house; // hollow, of triangles like the houses of a world
    const auto wall = [&](fuhgl::math::Vec3 a, fuhgl::math::Vec3 b) {
        const fuhgl::math::Vec3 up{0.f, 5.f, 0.f};
        house.push_back({a, b, b + up, physics::staticLayer});
        house.push_back({a, b + up, a + up, physics::staticLayer});
    };
    wall({-3.f, 0.f, -12.f}, {3.f, 0.f, -12.f});
    wall({3.f, 0.f, -12.f}, {3.f, 0.f, -7.f});
    wall({3.f, 0.f, -7.f}, {-3.f, 0.f, -7.f});
    wall({-3.f, 0.f, -7.f}, {-3.f, 0.f, -12.f});
    house.push_back({{-3.f, 5.f, -12.f}, {3.f, 5.f, -12.f}, {3.f, 5.f, -7.f}, physics::staticLayer});
    house.push_back({{-3.f, 5.f, -12.f}, {3.f, 5.f, -7.f}, {-3.f, 5.f, -7.f}, physics::staticLayer});
    physics::TriangleBvh solid;
    check(solid.build(house) && world.addMesh(std::move(solid)), "house");
    siting.height = 7.f;
    check(!runtime::siteClear(world, {0.f, 0.f, -9.5f}, siting), "not inside a house");
    check(!runtime::siteClear(world, {3.5f, 0.f, -9.5f}, siting), "not through its wall");
    check(runtime::siteClear(world, {5.f, 0.f, -9.5f}, siting), "beside it");
    // Lines: pieces without gaps that end at the mouse.
    siting = {};
    siting.piece = 7.f;
    siting.halfX = 3.5f;
    siting.halfZ = 0.5f;
    fuhgl::math::Vec3 end{-14.f, 0.f, 0.f};
    auto line = runtime::linePieces({4.f, 0.f, 0.f}, end, siting);
    check(line.size() == 3 && std::abs(line.front().at.x - 0.5f) < 1e-3f && std::abs(line.back().at.x + 10.5f) < 1e-3f && std::abs(end.x + 14.f) < 1e-3f, "18 m are three pieces that overlap");
    check(std::abs(std::abs(line[0].turn) - 180.f) < 1e-3f, "turned along the line");
    end = {4.f, 0.f, -2.f};
    line = runtime::linePieces({4.f, 0.f, 0.f}, end, siting);
    check(line.size() == 1 && std::abs(end.z + 7.f) < 1e-3f && std::abs(line[0].turn - 90.f) < 1e-3f, "at least one whole piece");
    siting.most = 2;
    end = {104.f, 0.f, 0.f};
    check(runtime::linePieces({4.f, 0.f, 0.f}, end, siting).size() == 2 && std::abs(end.x - 18.f) < 1e-3f, "no longer than allowed");
    runtime::SitePiece piece{{5.4f, 0.f, -5.f}, 0.f, false}; // from 1.9 to 8.9, the wall begins at 9
    check(runtime::pieceFits(grid, world, piece, siting), "a wall may touch a house");
    piece.at.x = 7.5f;
    check(!runtime::pieceFits(grid, world, piece, siting), "but not run through it");
    check(std::abs(runtime::pieceDistance({{0.f, 0.f, 0.f}, 90.f, true}, siting, {2.f, 0.f, 3.f}) - 2.f) < 1e-3f, "distance to its line");
    if (failures == 0) std::cout << "siting: ok\n";
    return failures == 0 ? 0 : 1;
}
