// Checks the shipped base human: what every figure, animation and later texture mask relies on.
#include <fuhglgraphics/io/gltf.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <string>

static int failures = 0;
#define CHECK(ok) do { if (!(ok)) { std::cerr << __LINE__ << ": " #ok "\n"; ++failures; } } while (false)

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    fuhglgraphics::io::GltfAsset human;
    std::string error;
    if (!fuhglgraphics::io::loadGltf(argv[1], human, &error)) { std::cerr << error << '\n'; return 1; }

    CHECK(human.skins.size() == 1 && human.skins[0].joints.size() == 71);
    std::set<std::string> joints;
    for (const int j : human.skins[0].joints) joints.insert(human.nodes.at(std::size_t(j)).name);
    for (const char* name : {"root", "spine01", "head", "jaw", "eye.L", "upperarm01.L", "lowerarm01.R", "wrist.L", "finger2-3.R", "upperleg01.L", "lowerleg01.R", "foot.L", "toe1-1.R"})
        CHECK(joints.count(name) == 1);

    // finest first; budgets of the quality levels High, Medium, Low and of two far levels
    const int budgets[] = {60000, 25000, 10000, 3000, 1000};
    CHECK(human.meshes.size() == 5);
    for (std::size_t level = 0; level < human.meshes.size() && level < 5; ++level) {
        std::size_t triangles = 0;
        for (const auto& part : human.meshes[level].primitives) {
            triangles += part.indices.size() / 3;
            CHECK(part.vertices == human.meshes[0].primitives[0].vertices); // one vertex order for all levels
        }
        CHECK(triangles > 0 && triangles <= std::size_t(budgets[level]));
    }
    const auto& vertices = human.meshes.at(0).primitives.at(0).vertices;
    const auto& weights = human.meshes[0].primitiveWeights.at(0);
    const std::size_t count = vertices.size() / 11;
    CHECK(count < 65536 && weights.size() == count * 4); // four bones per vertex
    float low = 1e9f, high = -1e9f;
    bool sums = true, uvs = true, normals = true;
    for (std::size_t v = 0; v < count; ++v) {
        const float* at = &vertices[v * 11];
        low = std::min(low, at[1]);
        high = std::max(high, at[1]);
        sums = sums && std::fabs(weights[v * 4] + weights[v * 4 + 1] + weights[v * 4 + 2] + weights[v * 4 + 3] - 1.f) < .002f;
        uvs = uvs && at[9] >= 0.f && at[9] <= 1.f && at[10] >= 0.f && at[10] <= 1.f;
        normals = normals && std::fabs(at[3] * at[3] + at[4] * at[4] + at[5] * at[5] - 1.f) < .01f;
    }
    CHECK(sums); CHECK(uvs); CHECK(normals);
    CHECK(high - low > 1.5f && high - low < 1.9f); // metres, an adult
    std::set<std::string> materials;
    for (const auto& m : human.materials) materials.insert(m.name);
    CHECK(materials == (std::set<std::string>{"eyes", "mouth", "skin", "underwear"}));
    CHECK(human.images.size() == 1 && human.images[0].decoded);
    if (!failures) std::cout << count << " vertices, height " << high - low << " m\n";
    return failures ? 1 : 0;
}
