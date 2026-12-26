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
    if (failures == 0) std::cout << "siting: ok\n";
    return failures == 0 ? 0 : 1;
}
