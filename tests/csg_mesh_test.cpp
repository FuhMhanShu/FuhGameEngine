// The CSG example of docs/concepts/csg-meshes.md: FuhGLCore solids must stay
// usable through the engine, without a graphics context.
#include <fuhgl/render/lod.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhgl/render/solid.hpp>

#include <cmath>
#include <iostream>
#include <map>
#include <utility>

using namespace fuhgl::render;

namespace {
bool check(bool ok, const char* what) {
    if (!ok) std::cerr << "FAILED: " << what << '\n';
    return ok;
}
bool valid(const MeshData& mesh) {
    if (mesh.indices.empty() || mesh.indices.size() % 3 != 0) return false;
    for (float value : mesh.vertices) if (!std::isfinite(value)) return false;
    for (unsigned index : mesh.indices) if (index >= mesh.vertexCount()) return false;
    return true;
}
// Neighbouring triangles run along their common edge in opposite directions. An
// edge used twice in the same direction means a reversed triangle: a visible hole.
int reversedEdges(const MeshData& mesh) {
    std::map<std::pair<unsigned, unsigned>, int> edges;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
        for (std::size_t k = 0; k < 3; ++k) ++edges[{mesh.indices[i + k], mesh.indices[i + (k + 1) % 3]}];
    int count = 0;
    for (const auto& edge : edges) count += edge.second > 1;
    return count;
}
} // namespace

int main() {
    SolidPtr leg = translated(makeCylinder(0.09f, 0.8f), {0.f, 0.4f, 0.f});
    SolidPtr torso = translated(makeCube({0.27f, 0.33f, 0.16f}), {0.f, 1.1f, 0.f});
    SolidPtr helmet = makeCube({0.16f, 0.18f, 0.16f})
                    - translated(makeCube({0.11f, 0.03f, 0.1f}), {0.f, 0.03f, -0.16f});

    bool ok = check((leg | torso)->inside({0.f, 0.4f, 0.f}) && (leg | torso)->inside({0.f, 1.1f, 0.f}), "union keeps both parts");
    ok &= check(!helmet->inside({0.f, 0.03f, -0.12f}), "difference cuts the visor");
    ok &= check(helmet->inside({0.f, 0.03f, 0.12f}), "difference keeps the back of the helmet");
    ok &= check(!(leg & torso)->inside({0.f, 0.4f, 0.f}), "intersection keeps only the common part");

    const MeshData legMesh = leg->buildMeshData(10, {0.25f, 0.27f, 0.32f});
    const MeshData torsoMesh = torso->buildMeshData(8, {0.25f, 0.3f, 0.45f});
    const MeshData helmetMesh = helmet->buildMeshData(12, {0.7f, 0.72f, 0.76f});
    for (const MeshData* mesh : {&legMesh, &torsoMesh, &helmetMesh})
        ok &= check(valid(*mesh) && reversedEdges(*mesh) == 0, "closed mesh without reversed triangles");
    // Thin parts and cuts into round bodies had holes before FuhGLCore PR #68.
    SolidPtr legs = translated(leg, {-0.13f, 0.f, 0.f}) | translated(leg, {0.13f, 0.f, 0.f});
    SolidPtr roundHelmet = makeSphere(0.2f) - translated(makeCube({0.14f, 0.03f, 0.1f}), {0.f, 0.02f, -0.18f});
    for (int resolution : {8, 12, 16, 24}) {
        ok &= check(reversedEdges((legs | torso)->buildMeshData(resolution)) == 0, "thin legs without holes");
        ok &= check(reversedEdges(roundHelmet->buildMeshData(resolution)) == 0, "round helmet without holes");
    }
    // Budget of the guide: old PCs and the Raspberry Pi must be able to draw it.
    const std::size_t triangles = (2 * legMesh.indices.size() + torsoMesh.indices.size() + helmetMesh.indices.size()) / 3;
    ok &= check(triangles < 10000, "triangle budget");
    std::cout << "CSG knight: " << triangles << " triangles\n";
    // Detail levels for distance (docs/concepts/lod.md), also without a graphics context.
    const auto chain = buildLodChain(helmetMesh, 3, 0.35f);
    ok &= check(chain.size() == 3, "three detail levels");
    for (std::size_t i = 0; i < chain.size(); ++i) {
        ok &= check(valid(chain[i]) && reversedEdges(chain[i]) == 0, "closed detail level without reversed triangles");
        ok &= check(i == 0 || triangleCount(chain[i]) * 2 < triangleCount(chain[i - 1]), "each level is less than half");
        std::cout << "Helmet level " << i << ": " << triangleCount(chain[i]) << " triangles\n";
    }
    // Fewer polygons at the same look (docs/concepts/lod.md).
    SimplifyStats stats;
    const auto reduced = reduceMesh(helmetMesh, {}, &stats);
    ok &= check(valid(reduced) && reversedEdges(reduced) == 0, "reduced helmet without reversed triangles");
    ok &= check(stats.trianglesOut * 2 < stats.trianglesIn, "reduceMesh halves the helmet at least");
    std::cout << "Reduced helmet: " << stats.trianglesIn << " -> " << stats.trianglesOut << " triangles\n";
    return ok ? 0 : 1;
}
