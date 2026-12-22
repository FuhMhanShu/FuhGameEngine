// The CSG example of docs/concepts/csg-meshes.md: FuhGLCore solids must stay
// usable through the engine, without a graphics context.
#include <fuhgl/render/lod.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhgl/render/solid.hpp>

#include <cmath>
#include <iostream>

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
} // namespace

int main() {
    SolidPtr legs = translated(makeCylinder(0.09f, 0.8f), {-0.13f, 0.4f, 0.f})
                  | translated(makeCylinder(0.09f, 0.8f), { 0.13f, 0.4f, 0.f});
    SolidPtr torso = translated(makeCube({0.27f, 0.33f, 0.16f}), {0.f, 1.1f, 0.f});
    SolidPtr helmet = translated(makeSphere(0.2f), {0.f, 1.6f, 0.f})
                    - translated(makeCube({0.14f, 0.03f, 0.1f}), {0.f, 1.62f, -0.18f});
    SolidPtr both = legs | torso;

    bool ok = check(both->inside({0.13f, 0.4f, 0.f}) && both->inside({0.f, 1.1f, 0.f}), "union keeps both parts");
    ok &= check(!helmet->inside({0.f, 1.62f, -0.15f}), "difference cuts the visor");
    ok &= check(helmet->inside({0.f, 1.62f, 0.15f}), "difference keeps the back of the helmet");
    ok &= check(!(legs & torso)->inside({0.13f, 0.4f, 0.f}), "intersection keeps only the common part");

    const MeshData body = both->buildMeshData(16, {0.25f, 0.27f, 0.32f});
    const MeshData head = helmet->buildMeshData(12, {0.7f, 0.72f, 0.76f});
    ok &= check(valid(body), "body mesh");
    ok &= check(valid(head), "head mesh");
    ok &= check(head.indices != translated(makeSphere(0.2f), {0.f, 1.6f, 0.f})->buildMeshData(12).indices,
                "the visor changes the mesh");
    // Budget of the guide: old PCs and the Raspberry Pi must be able to draw it.
    ok &= check((body.indices.size() + head.indices.size()) / 3 < 10000, "triangle budget");
    // Detail levels for distance (docs/concepts/lod.md), also without a graphics context.
    const auto chain = buildLodChain(head, 3, 0.35f);
    ok &= check(chain.size() == 3, "three detail levels");
    for (std::size_t i = 0; i < chain.size(); ++i) {
        ok &= check(valid(chain[i]), "detail level mesh");
        ok &= check(i == 0 || triangleCount(chain[i]) * 2 < triangleCount(chain[i - 1]), "each level is less than half");
        std::cout << "Helmet level " << i << ": " << triangleCount(chain[i]) << " triangles\n";
    }
    std::cout << "CSG knight: " << (body.indices.size() + head.indices.size()) / 3 << " triangles\n";
    return ok ? 0 : 1;
}
