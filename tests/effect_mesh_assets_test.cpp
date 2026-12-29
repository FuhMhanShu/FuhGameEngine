#include <fuhgame/project/effect_assets.hpp>
#include <fuhglgraphics/assets/mesh_pack.hpp>

#include <cmath>
#include <iostream>
#include <limits>

namespace pr = fuhgame::project;
namespace assets = fuhglgraphics::assets;
using fuhgl::render::MeshData;

int main() {
    int failures = 0;
    std::string error;
#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "FAIL " << __LINE__ << ": " << #condition << ": " << error << '\n'; ++failures; \
} } while (0)
    MeshData triangle;
    triangle.vertices = {0,0,0, 0,0,1, 1,0,0, 0,0,
                         1,0,0, 0,0,1, 0,1,0, 1,0,
                         0,1,0, 0,0,1, 0,0,1, 0,1};
    triangle.indices = {0,1,2};
    pr::ImportedEffectAsset asset;
    asset.record.type = assets::AssetType::Gltf;
    asset.bytes = assets::packMeshDataList({triangle, triangle});
    pr::ImportedEffectMesh result;
    CHECK(pr::decodeImportedEffectMesh(asset, result, error));
    CHECK(result.primitives.size() == 2);
    if (result.primitives.size() != 2) return 1;
    CHECK(result.primitives[0].vertices == triangle.vertices);
    CHECK(result.primitives[1].indices == triangle.indices);
    CHECK(result.geometryBytes == 2 * (triangle.vertices.size() * sizeof(float) + triangle.indices.size() * sizeof(unsigned int)));
    const auto savedBytes = asset.bytes;
    const auto savedGeometryBytes = result.geometryBytes;
    const auto reject = [&] {
        CHECK(!pr::decodeImportedEffectMesh(asset, result, error) && !error.empty());
        CHECK(result.primitives.size() == 2 && result.geometryBytes == savedGeometryBytes &&
              result.primitives.front().vertices == triangle.vertices);
    };
    asset.record.type = assets::AssetType::Texture; reject();
    asset.record.type = assets::AssetType::Gltf;
    for (std::size_t length = 0; length < savedBytes.size(); ++length) {
        asset.bytes.assign(savedBytes.begin(), savedBytes.begin() + length);
        reject();
    }
    asset.bytes.assign(pr::ImportedEffectMesh::maxPackedBytes + 1, 0); reject();
    asset.bytes = assets::packMeshDataList({}); reject();
    asset.bytes = assets::packMeshDataList(std::vector<MeshData>(pr::ImportedEffectMesh::maxPrimitives + 1, triangle)); reject();
    MeshData broken = triangle;
    broken.indices = {0,1,3}; asset.bytes = assets::packMeshData(broken); reject();
    broken = triangle; broken.indices.pop_back(); asset.bytes = assets::packMeshData(broken); reject();
    broken = triangle; broken.vertices[0] = 10001.f; asset.bytes = assets::packMeshData(broken); reject();
    broken = triangle; broken.vertices[3] = std::numeric_limits<float>::quiet_NaN(); asset.bytes = assets::packMeshData(broken); reject();
    broken = triangle; broken.vertices[10] = std::numeric_limits<float>::infinity(); asset.bytes = assets::packMeshData(broken); reject();
    broken = triangle; broken.indices.assign(pr::ImportedEffectMesh::maxIndices + 3, 0);
    asset.bytes = assets::packMeshData(broken); reject();
    broken = triangle; broken.vertices.clear(); broken.indices.clear(); asset.bytes = assets::packMeshData(broken); reject();
    broken = triangle; broken.indices.clear(); asset.bytes = assets::packMeshData(broken);
    CHECK(pr::decodeImportedEffectMesh(asset, result, error) && result.primitives.size() == 1 &&
          result.primitives.front().indices.empty());
    if (!failures) std::cout << "Bounded static VFX mesh snapshots passed\n";
    return failures ? 1 : 0;
}
