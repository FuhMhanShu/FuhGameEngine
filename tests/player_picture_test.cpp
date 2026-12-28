// What keeps the picture of the player fluent: the saving levels, the pixel limit and joined houses.
#include "../tools/player/fluency.hpp"
#include "../tools/player/town_look.hpp"

#include <cstdio>

using namespace fuhgame::host;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

/// Level after `pictures`, when a picture takes `seconds(level)`.
template <class Seconds> static int levelAfter(int pictures, int level, const Seconds& seconds, int* highest = nullptr) {
    Fluency fluency;
    double now = 10.0;
    for (int i = 0; i < pictures; ++i) {
        level = fluency.step(now += seconds(level), level, 3);
        if (highest) *highest = std::max(*highest, level);
    }
    return level;
}

static fuhglgraphics::world::ChunkMeshData part(fuhglgraphics::world::ChunkMeshKind kind, int building, float x, int levels = 1) {
    fuhglgraphics::world::ChunkMeshData mesh;
    mesh.kind = kind;
    mesh.building = building;
    for (int i = 0; i < levels; ++i) {
        fuhgl::render::MeshData data;
        for (const float at : {x, x + 1.f, x + 2.f}) for (const float value : {at, 0.f, at - x, 0.f, 1.f, 0.f, 1.f, 1.f, 1.f, 0.f, 0.f}) data.vertices.push_back(value);
        data.indices = {0, 1, 2};
        mesh.lods.push_back(data);
    }
    if (levels > 1) mesh.distances = {90.f};
    return mesh;
}

int main() {
    CHECK(levelAfter(2000, 0, [](int) { return 1.0 / 60.0; }) == 0);
    CHECK(levelAfter(2000, 0, [](int level) { return level < 2 ? 0.034 : 0.017; }) == 2); // stops when it is fluent
    CHECK(levelAfter(2000, 0, [](int level) { return 0.060 - 0.008 * level; }) == 3);      // helps, though not enough
    int highest = 0;
    CHECK(levelAfter(5000, 0, [](int) { return 0.040; }, &highest) == 0 && highest == 3);  // the processor is too slow: full picture again
    CHECK(levelAfter(5000, 1, [](int) { return 0.040; }) == 1);                            // back to where it started
    { // The processor was the limit by day; at night, or in a crypt, the graphics are: it tries again and stays.
        Fluency fluency;
        double now = 10.0;
        int level = 0;
        for (int i = 0; i < 3000; ++i) level = fluency.step(now += 0.033, level, 3);
        CHECK(level == 0);
        for (int i = 0; i < 600; ++i) level = fluency.step(now += 0.066 - 0.015 * level, level, 3);
        CHECK(level == 3);
        // The same after another place was entered, without a heavier picture.
        Fluency other;
        level = 0;
        for (int i = 0; i < 3000; ++i) level = other.step(now += 0.033, level, 3);
        other.renew();
        for (int i = 0; i < 600; ++i) level = other.step(now += 0.033 - 0.005 * level, level, 3);
        CHECK(level == 2);
        // Far too slow: two levels at once.
        Fluency slow;
        level = 0;
        for (int i = 0; i < Fluency::settle + Fluency::measured + 2; ++i) level = slow.step(now += 0.1, level, 4);
        CHECK(level == 2);
    }
    CHECK(levelAfter(200, 0, [](int) { return 0.8; }) == 0);                               // loading does not count

    CHECK(pixelScale(1920, 1080, 2.3e6) == 1.f && pixelScale(5120, 2880, 0.0) == 1.f);
    const float retina = pixelScale(2880, 1800, 2.3e6);
    CHECK(retina > 0.6f && retina < 0.7f && 2880.f * retina * 1800.f * retina < 2.31e6f);

    using Kind = fuhglgraphics::world::ChunkMeshKind;
    fuhglgraphics::procedural::GeneratedWorld world;
    world.buildings.resize(4);
    world.buildings[2].facade = 3; // another wall
    fuhglgraphics::world::ChunkData chunk;
    chunk.meshes = {part(Kind::Terrain, -1, 0.f), part(Kind::BuildingWalls, 0, 1.f), part(Kind::BuildingWalls, 1, 8.f), part(Kind::BuildingWalls, 2, 9.f),
                    part(Kind::BuildingWalls, 3, 200.f), part(Kind::BuildingDetail, 0, 1.f), part(Kind::BuildingDetail, 1, 5.f, 2),
                    part(Kind::BuildingGlass, 0, 1.f), part(Kind::BuildingGlass, litWindow, 1.f), part(Kind::BuildingGlass, litWindow, 8.f)};
    joinHouses(chunk, world);
    CHECK(chunk.meshes.size() == 7); // walls 0+1, 2 (other look), 3 (far away), details, dark panes, lit panes and the ground
    std::size_t walls = 0, triangles = 0;
    for (const auto& mesh : chunk.meshes) {
        triangles += mesh.lods.front().indices.size() / 3;
        for (const auto& lod : mesh.lods) for (const unsigned index : lod.indices) CHECK(index < lod.vertexCount());
        if (mesh.kind == Kind::BuildingWalls) ++walls;
        if (mesh.kind == Kind::BuildingDetail) CHECK(mesh.lods.size() == 2 && mesh.distances.size() == 1 && mesh.lods[1].indices.size() == 6);
        if (mesh.kind == Kind::BuildingGlass && mesh.building == litWindow) CHECK(mesh.lods.front().indices.size() == 6);
    }
    CHECK(walls == 3 && triangles == 10); // nothing lost
    // Resolution: what the player chose counts, the automatic keeps figures recognisable on a large window.
    CHECK(drawScale(2880, 1800, 2.1e6, 0.5f, 0.75f) == 0.75f);
    CHECK(drawScale(960, 540, 2.1e6, 1.f, 1.5f) == 1.5f && drawScale(960, 540, 2.1e6, 1.f, 9.f) == 2.f);
    CHECK(drawScale(2880, 1800, 2.1e6, 0.5f, 0.f) * drawScale(2880, 1800, 2.1e6, 0.5f, 0.f) * 2880.f * 1800.f > 0.91e6f);
    CHECK(drawScale(2880, 1800, 2.1e6, 1.f, 0.f) < 1.f);
    CHECK(drawScale(960, 540, 2.1e6, 1.f, 0.f) == 1.f);
    if (!failures) std::puts("player_picture_test: all checks passed");
    return failures ? 1 : 0;
}
