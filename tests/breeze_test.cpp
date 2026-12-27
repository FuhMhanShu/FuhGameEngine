// Wind of a level: grows with the weather, leaves whirl up now and then, figures press plants down softly.
#include "../tools/player/breeze.hpp"

#include <cmath>
#include <iostream>

using namespace fuhgame::host;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::cerr << "FAIL: " << what << '\n'; ++failures; }
}
} // namespace

int main() {
    fuhglgraphics::procedural::GeneratedWorld world;
    fuhgl::render::MeshData plant;
    plant.vertices = {0, 0, 0, 0, 1, 0, .2f, .6f, .1f, 0, 0,  1, 2, 0, 0, 1, 0, .2f, .6f, .1f, 0, 0,  0, 2, 1, 0, 1, 0, .2f, .6f, .1f, 0, 0};
    plant.indices = {0, 1, 2};
    world.vegetationPrototypes = {plant, plant};
    world.trees.emplace_back();
    world.trees.back().prototype = 0;
    world.trees.back().scale = 3.f;
    world.bushes.emplace_back();
    world.bushes.back().prototype = 1;
    world.bushes.back().scale = 1.f;

    const float fair = Breeze::speedFor(5.f, {}), rain = Breeze::speedFor(5.f, {1.f, .8f, .9f, 0.f}), storm = Breeze::speedFor(5.f, {1.f, 1.f, 1.f, 1.f});
    check(fair > 0.f && fair < rain && rain < storm, "rain and storm bring more wind");

    const auto run = [&](Breeze& breeze, const Breeze::Sky& sky) { for (int i = 0; i < 60 * 120; ++i) breeze.update(1.f / 60.f, sky, {}); };
    Breeze dry(world, 5.f, 0.f, true), wet(world, 5.f, 0.f, true), none(world, 5.f, 0.f, false);
    run(dry, {});
    run(wet, {1.f, 1.f, 1.f, 0.f});
    run(none, {});
    check(dry.whirlsSoFar() >= 2 && dry.whirlsSoFar() <= 20, "leaves whirl up now and then");
    check(wet.whirlsSoFar() == 0 && none.whirlsSoFar() == 0, "not in rain and not where nothing lives");
    check(wet.speed() > dry.speed(), "the wind follows the weather");

    Breeze grass(world, 5.f, 0.f, false);
    std::vector<Breeze::Figure> crowd;
    for (unsigned i = 0; i < 30; ++i) crowd.push_back({i + 1, {float(i), 0.f, 0.f}, 1.4f});
    grass.walk(1.f / 60.f, crowd, {});
    grass.walk(1.f / 60.f, crowd, {});
    const float first = grass.pressed().empty() ? 0.f : grass.pressed().front().w;
    for (int i = 0; i < 60; ++i) grass.walk(1.f / 60.f, crowd, {});
    check(grass.pressed().size() == 8 && first > 0.f && first < grass.pressed().front().w, "eight at most, pressed down softly");
    bool near = true;
    for (const auto& figure : grass.pressed()) near = near && figure.x < 8.f;
    check(near, "the nearest ones count");
    for (int i = 0; i < 120; ++i) grass.walk(1.f / 60.f, {}, {});
    check(grass.pressed().empty(), "plants stand up again");

    markSwayingPlants(world);
    const auto& tree = world.vegetationPrototypes[0].vertices;
    const auto& bush = world.vegetationPrototypes[1].vertices;
    check(tree[9] == 4096.f && std::fabs(tree[20] - 4102.f) < 1e-3f && std::fabs(bush[20] - 4098.f) < 1e-3f, "marks hold the height in metres");
    check(bush[21] > tree[21], "a bush bends more than a tree");
    if (!failures) std::cout << "Breeze: weather, leaf whirls, trodden plants and marks passed\n";
    return failures ? 1 : 0;
}
