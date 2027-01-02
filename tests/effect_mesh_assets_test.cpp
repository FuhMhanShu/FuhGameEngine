#include <fuhgame/project/effect_assets.hpp>
#include <fuhgame/runtime/effect_mesh_draws.hpp>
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
    // Existing FGGX writer/reader with a shared embedded image and distinct
    // material/default slots. No GPU or new test assets are needed.
    assets::GltfExtras extras;
    extras.images.push_back({2, 1, {1,2,3,4,5,6,7,8}});
    assets::PackedMaterial material;
    material.name = "test";
    material.baseColor = {.25f, .5f, .75f, 1.f};
    material.baseColorImage = 0;
    material.roughness = .4f;
    extras.materials.push_back(material);
    extras.primitiveMaterials = {0, -1};
    const auto packExtras = [&](const assets::GltfExtras& data) {
        asset.bytes = savedBytes;
        assets::appendGltfExtras(asset.bytes, data);
    };
    packExtras(extras);
    CHECK(pr::decodeImportedEffectMesh(asset, result, error));
    CHECK(result.materials && result.materials->images.size() == 1 &&
          result.materials->materials.size() == 1 &&
          result.materials->primitiveMaterials == extras.primitiveMaterials);
    if (!result.materials || result.materials->materials.empty() || result.materials->images.empty()) return 1;
    CHECK(result.materials->images[0].rgba == extras.images[0].rgba &&
          result.materials->materials[0].baseColor.x == .25f &&
          result.materials->materials[0].baseColorImage == 0 &&
          result.materials->decodedBytes >= extras.images[0].rgba.size());
    {
        using fuhgame::runtime::detail::effectMeshMaterialFactors;
        using fuhgame::runtime::detail::effectMeshBaseColorImage;
        CHECK(effectMeshBaseColorImage(result, 0) == 0);
        CHECK(effectMeshBaseColorImage(result, 1) == -1);
        CHECK(effectMeshBaseColorImage(result, 2) == -1);
        auto& image = result.materials->images[0];
        image.rgba.pop_back(); CHECK(effectMeshBaseColorImage(result, 0) == -1);
        image.rgba.push_back(8);
        image.width = -1; CHECK(effectMeshBaseColorImage(result, 0) == -1);
        image.width = pr::ImportedEffectMeshMaterials::maxImageExtent + 1;
        CHECK(effectMeshBaseColorImage(result, 0) == -1);
        image.width = 2;
        auto& imageMaterial = result.materials->materials[0];
        imageMaterial.baseColorImage = 1; CHECK(effectMeshBaseColorImage(result, 0) == -1);
        imageMaterial.baseColorImage = -1; CHECK(effectMeshBaseColorImage(result, 0) == -1);
        imageMaterial.baseColorImage = 0;
        imageMaterial.alphaMode = 1; CHECK(effectMeshBaseColorImage(result, 0) == 0);
        imageMaterial.alphaMode = 2; CHECK(effectMeshBaseColorImage(result, 0) == 0);
        imageMaterial.alphaMode = 3; CHECK(effectMeshBaseColorImage(result, 0) == -1);
        imageMaterial.alphaMode = 0;
        CHECK(effectMeshBaseColorImage(result, 0) == 0);
        using fuhgame::runtime::detail::effectMeshNormalImage;
        CHECK(effectMeshNormalImage(result, 0) == -1);
        imageMaterial.normalImage = 0;
        CHECK(effectMeshNormalImage(result, 0) == 0);
        CHECK(effectMeshNormalImage(result, 1) == -1);
        CHECK(effectMeshNormalImage(result, 2) == -1);
        imageMaterial.normalScale = 0.f;
        CHECK(effectMeshNormalImage(result, 0) == -1);
        imageMaterial.normalScale = .5f;
        CHECK(effectMeshNormalImage(result, 0) == -1);
        imageMaterial.normalScale = std::numeric_limits<float>::quiet_NaN();
        CHECK(effectMeshNormalImage(result, 0) == -1);
        imageMaterial.normalScale = 1.f;
        imageMaterial.normalImage = 1;
        CHECK(effectMeshNormalImage(result, 0) == -1);
        imageMaterial.normalImage = 0;
        image.rgba.pop_back();
        CHECK(effectMeshNormalImage(result, 0) == -1);
        image.rgba.push_back(8);
        imageMaterial.alphaMode = 3;
        CHECK(effectMeshNormalImage(result, 0) == -1);
        imageMaterial.alphaMode = 0;
        CHECK(effectMeshNormalImage(result, 0) == 0);
        auto& primitive = result.primitives[0];
        const auto savedVertices = primitive.vertices;
        primitive.vertices[20] = 0.f;
        CHECK(effectMeshNormalImage(result, 0) == -1);
        primitive.vertices = savedVertices;
        primitive.vertices[20] = std::numeric_limits<float>::quiet_NaN();
        CHECK(effectMeshNormalImage(result, 0) == -1);
        primitive.vertices = savedVertices;
        primitive.indices[2] = 99;
        CHECK(effectMeshNormalImage(result, 0) == -1);
        primitive.indices[2] = 2;
        CHECK(effectMeshNormalImage(result, 0) == 0);
        imageMaterial.normalImage = -1;
        auto& snapshot = *result.materials;
        auto& factors = snapshot.materials[0];
        factors.baseColor = {.5f, .25f, .75f, 1.f};
        factors.emissive = {.25f, .5f, .125f};
        factors.metallic = .25f;
        factors.roughness = .75f;
        const auto color = effectMeshMaterialFactors(result, 0, {.5f,1.f,1.f}, 2.f);
        CHECK(color.albedo.x == .25f && color.albedo.y == .25f && color.albedo.z == .75f);
        CHECK(color.emissive.x == .75f && color.emissive.y == 1.5f && color.emissive.z == 1.75f);
        CHECK(color.metallic == .25f && color.roughness == .75f);
        const auto capped = effectMeshMaterialFactors(result, 0, {1,1,1}, 16.f);
        CHECK(capped.emissive.x == 12.f && capped.emissive.y == 12.f && capped.emissive.z == 14.f);
        factors.emissive = {1,1,1};
        CHECK(effectMeshMaterialFactors(result, 0, {1,1,1}, 16.f).emissive.z == 16.f);
        const auto fallback = [&](std::size_t index) {
            const auto value = effectMeshMaterialFactors(result,index,{.5f,1.f,1.f},2.f);
            CHECK(value.albedo.x == .5f && value.emissive.x == 1.f &&
                  value.metallic == 0.f && value.roughness == .5f);
        };
        fallback(1); fallback(2);
        factors.alphaMode = 3; fallback(0);
        factors.emissive = {.25f, .5f, .125f};
        // Cut-out: MASK with its own limit relative to the alpha factor, BLEND at one half.
        factors.alphaMode = 1; factors.alphaCutoff = .4f; factors.baseColor.w = .8f;
        CHECK(std::abs(effectMeshMaterialFactors(result,0,{1,1,1},1.f).alphaCutoff - .5f) < 1e-6f);
        factors.baseColor.w = 0.f;
        CHECK(effectMeshMaterialFactors(result,0,{1,1,1},1.f).alphaCutoff > 1.f);
        factors.baseColor.w = 1.f;
        factors.alphaMode = 2; CHECK(effectMeshMaterialFactors(result,0,{1,1,1},1.f).alphaCutoff == .5f);
        factors.alphaMode = 0; CHECK(effectMeshMaterialFactors(result,0,{1,1,1},1.f).alphaCutoff == 0.f);
        // Remaining maps: only the emission of the material glows, pairs are told apart.
        using namespace fuhgame::runtime::detail;
        CHECK(effectMeshEmissiveImage(result, 0) == -1 && effectMeshSurfaceImages(result, 0).empty());
        factors.emissiveImage = 0; factors.metallicRoughnessImage = 0;
        CHECK(effectMeshEmissiveImage(result, 0) == 0 && effectMeshEmissiveImage(result, 1) == -1);
        CHECK(effectMeshSurfaceImages(result, 0).occlusion == -1 && effectMeshSurfaceImages(result, 0).metallicRoughness == 0);
        CHECK(effectMeshSurfaceImages(result, 1).empty());
        const auto mapped = effectMeshMaterialFactors(result, 0, {.5f,1.f,1.f}, 2.f);
        CHECK(mapped.emissive.x == .25f && mapped.emissive.y == 1.f && mapped.emissive.z == .25f);
        factors.emissiveImage = 7; CHECK(effectMeshEmissiveImage(result, 0) == -1);
        factors.emissiveImage = factors.metallicRoughnessImage = -1;
        const auto mean = effectImageAverage({0,51,255,0, 255,51,255,0});
        CHECK(std::abs(mean.x - .5f) < 1e-6f && std::abs(mean.y - .2f) < 1e-6f && mean.z == 1.f);
        factors.metallic = std::numeric_limits<float>::quiet_NaN(); fallback(0);
        factors.metallic = 1.f;
        snapshot.primitiveMaterials[0] = 100; fallback(0);
        snapshot.primitiveMaterials.clear(); fallback(0);
        CHECK(pr::decodeImportedEffectMesh(asset, result, error)); // restore original snapshot
    }
    const auto validTrailer = asset.bytes;
    const auto rejectMaterial = [&] {
        CHECK(!pr::decodeImportedEffectMesh(asset, result, error) && !error.empty());
        CHECK(result.materials && result.materials->primitiveMaterials == extras.primitiveMaterials &&
              result.materials->images[0].rgba == extras.images[0].rgba &&
              result.materials->materials[0].baseColor.x == .25f);
    };
    for (std::size_t length = savedBytes.size() + 1; length < validTrailer.size(); ++length) {
        asset.bytes.assign(validTrailer.begin(), validTrailer.begin() + length);
        rejectMaterial();
    }
    asset.bytes = validTrailer; asset.bytes.push_back(0); rejectMaterial();
    asset.bytes = validTrailer; asset.bytes.insert(asset.bytes.begin() + savedBytes.size(), 0); rejectMaterial();
    asset.bytes = validTrailer; asset.bytes.back() ^= 1; rejectMaterial();
    auto invalid = extras; invalid.primitiveMaterials = {0}; packExtras(invalid); rejectMaterial();
    invalid = extras; invalid.primitiveMaterials[0] = 1; packExtras(invalid); rejectMaterial();
    invalid = extras; invalid.materials[0].baseColorImage = 1; packExtras(invalid); rejectMaterial();
    invalid = extras; invalid.materials[0].alphaMode = 3; packExtras(invalid); rejectMaterial();
    invalid = extras; invalid.materials[0].roughness = std::numeric_limits<float>::quiet_NaN();
    packExtras(invalid); rejectMaterial();
    invalid = extras; invalid.materials[0].baseColor.w = -1; packExtras(invalid); rejectMaterial();
    invalid = extras; invalid.materials[0].name.assign(pr::ImportedEffectMeshMaterials::maxNameBytes + 1, 'x');
    packExtras(invalid); rejectMaterial();
    invalid = extras; invalid.images.resize(pr::ImportedEffectMeshMaterials::maxImages + 1, extras.images[0]);
    packExtras(invalid); rejectMaterial();
    invalid = extras; invalid.materials.resize(pr::ImportedEffectMeshMaterials::maxMaterials + 1, material);
    packExtras(invalid); rejectMaterial();
    invalid = extras; invalid.images[0].width = pr::ImportedEffectMeshMaterials::maxImageExtent + 1;
    invalid.images[0].rgba.resize(static_cast<std::size_t>(invalid.images[0].width) * 4);
    packExtras(invalid); rejectMaterial();
    // Geometry-only legacy data resets the optional snapshot.
    asset.bytes = savedBytes;
    CHECK(pr::decodeImportedEffectMesh(asset, result, error) && !result.materials);
    assets::GltfExtras defaults; defaults.primitiveMaterials = {-1, -1};
    packExtras(defaults);
    CHECK(pr::decodeImportedEffectMesh(asset, result, error) && result.materials &&
          result.materials->primitiveMaterials == defaults.primitiveMaterials);
    // The verified extent describes the original shared pack, not a second image.
    pr::ImportedEffectTexture texture;
    asset.record.type = assets::AssetType::Texture;
    const auto pixels = assets::packTextureRGBA8(2, 1, {1,2,3,4,5,6,7,8});
    asset.bytes = pixels;
    CHECK(pr::validateImportedEffectTexture(asset, texture, error));
    CHECK(texture.width == 2 && texture.height == 1 && asset.bytes == pixels);
    const auto rejectTexture = [&] {
        CHECK(!pr::validateImportedEffectTexture(asset, texture, error) && !error.empty());
        CHECK(texture.width == 2 && texture.height == 1);
    };
    asset.record.type = assets::AssetType::Gltf; rejectTexture();
    asset.record.type = assets::AssetType::Texture;
    for (std::size_t length = 0; length < pixels.size(); ++length) {
        asset.bytes.assign(pixels.begin(), pixels.begin() + length);
        rejectTexture();
    }
    asset.bytes = pixels; asset.bytes.push_back(0); rejectTexture();
    asset.bytes = pixels; asset.bytes[0] ^= 1; rejectTexture();
    asset.bytes = pixels; asset.bytes[4] ^= 1; rejectTexture();
    asset.bytes = pixels; asset.bytes[8] = 0; rejectTexture();
    asset.bytes = pixels; asset.bytes[11] = 255; rejectTexture();
    asset.bytes.assign(pr::ImportedEffectTexture::maxPackedBytes + 1, 0); rejectTexture();
    const int limit = pr::ImportedEffectTexture::maxExtent;
    asset.bytes = assets::packTextureRGBA8(limit + 1, 1, std::vector<unsigned char>((limit + 1) * 4, 17));
    rejectTexture();
    asset.bytes = assets::packTextureRGBA8(1, limit + 1, std::vector<unsigned char>((limit + 1) * 4, 17));
    rejectTexture();
    asset.bytes = assets::packTextureRGBA8(limit, limit, std::vector<unsigned char>(std::size_t(limit) * limit * 4, 17));
    CHECK(pr::validateImportedEffectTexture(asset, texture, error) && texture.width == limit && texture.height == limit);
    if (!failures) std::cout << "Bounded static VFX mesh and texture snapshots passed\n";
    return failures ? 1 : 0;
}
