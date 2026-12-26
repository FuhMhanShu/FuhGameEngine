// Drawing order and savings of the standard renderer, without a graphics context.
#include "../tools/player/draw_order.hpp"
#include "../tools/player/town_look.hpp"

#include <cstdio>
#include <string>
#include <vector>

using fuhgl::math::Vec4;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

struct Thing { char name; Vec4 sphere; bool known = true; };

static std::string order(std::vector<Thing> things) {
    fuhgame::host::sortFrontToBack(things, {0.f, 0.f, 0.f}, [](const Thing& thing, Vec4& sphere) { sphere = thing.sphere; return thing.known; });
    std::string names;
    for (const auto& thing : things) names += thing.name;
    return names;
}

int main() {
    using namespace fuhgame::host;
    CHECK(standardLamps(false) == 10 && standardObjectLods(false) == 1); // newer graphics lose nothing
    CHECK(standardLamps(true) == 3 && standardObjectLods(true) == 3);

    CHECK(order({}).empty());
    CHECK(order({{'c', {0, 0, 30, 1}}, {'a', {0, 0, 5, 1}}, {'b', {10, 0, 0, 1}}}) == "abc");
    CHECK(order({{'b', {0, 0, 20, 1}}, {'a', {0, 0, 40, 30}}}) == "ab"); // the near edge counts, not the middle
    CHECK(order({{'x', {}, false}, {'b', {0, 0, 9, 1}}, {'y', {}, false}, {'a', {0, 0, 3, 1}}}) == "abxy"); // unknown: last, as they were
    CHECK(order({{'a', {0, 0, 5, 1}}, {'b', {0, 5, 0, 1}}, {'c', {5, 0, 0, 1}}}) == "abc"); // ties keep their order

    std::vector<fuhgl::render::DrawItem> items(3); // no detail levels, no size: nothing moves
    items[1].model.m[12] = 7.f;
    fuhgame::host::sortFrontToBack(items, {});
    CHECK(items.size() == 3 && items[1].model.m[12] == 7.f);

    // Lit windows survive detail levels whose panes were simplified away (--object-lod 2|3).
    fuhglgraphics::world::ChunkMeshData glass;
    glass.kind = fuhglgraphics::world::ChunkMeshKind::BuildingGlass;
    glass.building = 4;
    glass.lods.resize(2);
    for (int pane = 0; pane < 60; ++pane) {
        const float x = 1.5f * float(pane);
        const auto first = unsigned(glass.lods[0].vertexCount());
        for (const auto& [dx, y] : {std::pair{0.f, 1.f}, std::pair{.4f, 1.f}, std::pair{.4f, 1.6f}})
            for (const float value : {x + dx, y, 0.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f, 0.f, 0.f}) glass.lods[0].vertices.push_back(value);
        for (unsigned k = 0; k < 3; ++k) glass.lods[0].indices.push_back(first + k);
    }
    glass.lods[1].vertices.assign(glass.lods[0].vertices.begin(), glass.lods[0].vertices.begin() + 33);
    glass.lods[1].indices = {0, 1, 2};
    glass.distances = {90.f};
    fuhglgraphics::world::ChunkData chunk;
    chunk.meshes.push_back(glass);
    fuhgame::host::prepareTownChunk(chunk, 1.f, 1.f);
    std::size_t lit = 0, dark = 0;
    for (const auto& mesh : chunk.meshes) {
        CHECK(mesh.lods.size() == 1 && mesh.distances.empty());
        (mesh.building == fuhgame::host::litWindow ? lit : dark) += mesh.lods[0].indices.size() / 3;
    }
    CHECK(lit > 0 && dark > lit && lit + dark == 60);

    if (!failures) std::puts("draw order ok");
    return failures ? 1 : 0;
}
