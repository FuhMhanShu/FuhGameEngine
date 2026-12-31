#include <fuhgame/runtime/effect_mesh_draws.hpp>
#include <fuhgl/gl/loader.hpp>
#include "effect_texture_upload.hpp"
#include <fuhglgraphics/scene/scene.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace fuhgame::runtime {
using namespace fuhgl;

namespace {
struct Request {
    std::shared_ptr<const project::ImportedEffectAsset> asset;
    math::Vec3 position;
    math::Vec3 color;
    float size;
    float intensity;
};
// Enforce the GPU byte limit on actual upload sizes as well as the
// validated catalog's accounting (public callers can also supply snapshots).
bool validUploadBudget(const project::ImportedEffectMesh& mesh) {
    std::size_t remaining = EffectMeshDraws::maxGeometryBytes;
    for (const auto& primitive : mesh.primitives) {
        if (primitive.vertices.empty() || primitive.vertices.size() > remaining / sizeof(float)) return false;
        remaining -= primitive.vertices.size() * sizeof(float);
        if (primitive.indices.size() > remaining / sizeof(unsigned int)) return false;
        remaining -= primitive.indices.size() * sizeof(unsigned int);
    }
    return mesh.geometryBytes == EffectMeshDraws::maxGeometryBytes - remaining;
}
// Only opaque material factors are supported by this adapter. Snapshot
// callers can bypass the catalog, so reject inconsistent mappings and
// non-finite/out-of-range factors rather than forwarding them to a shader.
const fuhglgraphics::assets::PackedMaterial* opaqueMaterial(
    const project::ImportedEffectMesh& mesh, std::size_t primitiveIndex) {
    if (primitiveIndex >= mesh.primitives.size() || !mesh.materials ||
        mesh.materials->primitiveMaterials.size() != mesh.primitives.size())
        return nullptr;
    const auto& snapshot = *mesh.materials;
    const int index = snapshot.primitiveMaterials[primitiveIndex];
    if (index < 0 || std::size_t(index) >= snapshot.materials.size()) return nullptr;
    const auto& material = snapshot.materials[std::size_t(index)];
    const auto unit = [](float value) { return std::isfinite(value) && value >= 0.f && value <= 1.f; };
    if (material.alphaMode != 0 ||
        !unit(material.baseColor.x) || !unit(material.baseColor.y) ||
        !unit(material.baseColor.z) || !unit(material.emissive.x) ||
        !unit(material.emissive.y) || !unit(material.emissive.z) ||
        !unit(material.metallic) || !unit(material.roughness)) return nullptr;
    return &material;
}

// Upload directly from the immutable snapshot using the same unpack-state
// guard as sprites. Repeat/linear follows the existing material pipeline;
// no mip chain is allocated, so byte accounting is exact.
std::unique_ptr<Texture> uploadMaterialImage(const fuhglgraphics::assets::PackedImage& image) {
    using namespace fuhgl::gl;
    auto& api = functions();
    if (!isInitialized() || !api.glGetIntegerv || !api.glPixelStorei || !api.glBindBuffer ||
        !api.glGetError || !api.glActiveTexture || !api.glBindTexture) return {};
    auto texture = std::make_unique<Texture>();
    if (!texture->create(Texture::Target::Tex2D)) return {};
    {
        detail::EffectTextureUploadState state;
        texture->bind(state.unit());
        texture->setImage2D(0, GL_RGBA8, image.width, image.height, GL_RGBA, GL_UNSIGNED_BYTE, image.rgba.data());
        texture->setParameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        texture->setParameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        texture->setParameteri(GL_TEXTURE_WRAP_S, GL_REPEAT);
        texture->setParameteri(GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    if (api.glGetError() != GL_NO_ERROR) return {};
    return texture;
}

bool renderable(const EffectLayerView& view) {
    return view.meshAssetLease && view.layer && view.layer->kind == project::EffectLayerKind::Mesh &&
           view.layer->intensity > 0 && view.layer->color[3] > 0 &&
           std::abs(view.position.x) <= 1e6f && std::abs(view.position.y) <= 1e6f &&
           std::abs(view.position.z) <= 1e6f;
}
} // namespace

detail::EffectMeshMaterialFactors detail::effectMeshMaterialFactors(
    const project::ImportedEffectMesh& mesh, std::size_t primitiveIndex,
    math::Vec3 tint, float intensity) {
    // Layer input is already validated and intensity capped by the pool adapter.
    EffectMeshMaterialFactors factors{tint, tint * intensity};
    const auto* imported = opaqueMaterial(mesh, primitiveIndex);
    if (!imported) return factors; // exact legacy/default material, including PBR defaults
    factors.albedo = {tint.x * imported->baseColor.x,
                      tint.y * imported->baseColor.y,
                      tint.z * imported->baseColor.z};
    // Keep the existing intensity-driven glow, tint the imported emission,
    // and cap each resulting channel at the existing intensity ceiling.
    const auto glow = [&](float base, float channelTint, float emission) {
        return std::min(16.f, (base + channelTint * emission) * intensity);
    };
    factors.emissive = {glow(factors.albedo.x, tint.x, imported->emissive.x),
                        glow(factors.albedo.y, tint.y, imported->emissive.y),
                        glow(factors.albedo.z, tint.z, imported->emissive.z)};
    factors.metallic = imported->metallic;
    factors.roughness = imported->roughness;
    return factors;
}

namespace {
// Deferred's existing tangent frame uses UV derivatives. A primitive
// without a usable UV triangle must not enable that shader path. Check
// once per residency; public snapshot callers may bypass the decoder.
bool validNormalCoordinates(const render::MeshData& mesh) {
    constexpr std::size_t stride = render::MeshData::kFloatsPerVertex;
    const auto vertexCount = mesh.vertexCount();
    const auto count = mesh.indices.empty() ? vertexCount : mesh.indices.size();
    if (!vertexCount || mesh.vertices.size() % stride != 0 || !count || count % 3 != 0)
        return false;
    for (std::size_t i = 0; i < count; i += 3) {
        double u[3], v[3];
        for (std::size_t j = 0; j < 3; ++j) {
            const auto idx = mesh.indices.empty() ? i+j : std::size_t(mesh.indices[i+j]);
            if (idx >= vertexCount) return false;
            u[j] = mesh.vertices[idx*stride+9];
            v[j] = mesh.vertices[idx*stride+10];
            if (!std::isfinite(u[j]) || !std::isfinite(v[j]) ||
                std::abs(u[j]) > 1e6 || std::abs(v[j]) > 1e6) return false;
        }
        const double determinant = (u[1]-u[0])*(v[2]-v[0]) - (v[1]-v[0])*(u[2]-u[0]);
        if (std::abs(determinant) < 1e-12) return false;
    }
    return true;
}

int validatedImage(const project::ImportedEffectMesh& mesh, int imageIndex) {
    if (!mesh.materials || imageIndex < 0) return -1;
    const auto& images = mesh.materials->images;
    if (images.size() > project::ImportedEffectMeshMaterials::maxImages ||
        std::size_t(imageIndex) >= images.size()) return -1;
    const auto& image = images[std::size_t(imageIndex)];
    constexpr int extent = project::ImportedEffectMeshMaterials::maxImageExtent;
    if (image.width <= 0 || image.height <= 0 || image.width > extent || image.height > extent ||
        image.rgba.size() != std::size_t(image.width) * std::size_t(image.height) * 4) return -1;
    return imageIndex;
}
} // namespace

int detail::effectMeshBaseColorImage(const project::ImportedEffectMesh& mesh, std::size_t primitiveIndex) {
    const auto* material = opaqueMaterial(mesh, primitiveIndex);
    return material ? validatedImage(mesh, material->baseColorImage) : -1;
}

int detail::effectMeshNormalImage(const project::ImportedEffectMesh& mesh, std::size_t primitiveIndex) {
    const auto* material = opaqueMaterial(mesh, primitiveIndex);
    // Material::normalMap has no strength uniform. Do not silently treat
    // disabled, scaled or non-finite glTF normal maps as unit strength.
    if (!material || material->normalScale != 1.f) return -1;
    const int image = validatedImage(mesh, material->normalImage);
    return image >= 0 && validNormalCoordinates(mesh.primitives[primitiveIndex]) ? image : -1;
}

std::size_t EffectMeshDraws::materialTextureCount() const noexcept {
    std::size_t count = 0;
    for (const auto& resource : resources_)
        for (const auto& texture : resource.materialTextures) if (texture) ++count;
    return count;
}

std::size_t EffectMeshDraws::materialTextureBytes() const noexcept {
    std::size_t bytes = 0;
    for (const auto& resource : resources_) bytes += resource.textureBytes;
    return bytes;
}

std::size_t EffectMeshDraws::geometryBytes() const noexcept {
    std::size_t bytes = 0;
    for (const auto& resource : resources_)
        if (!resource.meshes.empty()) bytes += resource.asset->mesh->geometryBytes;
    return bytes;
}

std::size_t EffectMeshDraws::primitiveCount() const noexcept {
    std::size_t count = 0;
    for (const auto& resource : resources_) count += resource.meshes.size();
    return count;
}

void EffectMeshDraws::clear() noexcept {
    materials_.clear();
    resources_.clear();
}

std::size_t EffectMeshDraws::append(const EffectPool* pool, std::vector<render::DrawItem>& draws) {
    materials_.clear();
    if (!pool || !gl::isInitialized()) { clear(); return 0; }

    // Only copy frame-local parameters and a lifetime-owning asset lease.
    // Stable pool visit order determines which layers fit the visual budget.
    std::vector<Request> requests;
    requests.reserve(maxDrawItems);
    resources_.reserve(maxAssets);
    pool->forEachActiveLayer([&](const EffectLayerView& view) {
        if (requests.size() >= maxDrawItems || !renderable(view)) return;
        const auto& layer = *view.layer;
        requests.push_back({view.meshAssetLease, {view.position.x, view.position.y, view.position.z},
            {float(layer.color[0]), float(layer.color[1]), float(layer.color[2])},
            float(layer.size), float(std::min(layer.intensity, 16.0))});
    });
    resources_.erase(std::remove_if(resources_.begin(), resources_.end(), [&](const Resource& resource) {
        return std::none_of(requests.begin(), requests.end(), [&](const Request& request) {
            return request.asset == resource.asset;
        });
    }), resources_.end());

    std::size_t count = 0;
    for (const auto& request : requests) {
        const auto& geometry = *request.asset->mesh;
        if (geometry.primitives.empty() || geometry.primitives.size() > maxDrawItems - count) continue;
        auto found = std::find_if(resources_.begin(), resources_.end(), [&](const Resource& resource) {
            return resource.asset == request.asset;
        });
        if (found == resources_.end()) {
            if (resources_.size() >= maxAssets ||
                geometry.primitives.size() > maxPrimitives - primitiveCount() ||
                geometry.geometryBytes > maxGeometryBytes - geometryBytes() ||
                !validUploadBudget(geometry)) continue;
            // Publish all primitives together. A failed upload has an empty
            // entry, avoiding repeat allocation attempts while this asset lives.
            Resource candidate;
            candidate.asset = request.asset;
            candidate.meshes.reserve(geometry.primitives.size());
            bool ok = true;
            for (const auto& primitive : geometry.primitives) {
                render::Mesh mesh;
                if (!mesh.beginMeshData(primitive) ||
                    !mesh.continueMeshData(primitive, geometry.geometryBytes)) {
                    ok = false;
                    break;
                }
                candidate.meshes.push_back(std::move(mesh));
            }
            if (!ok) candidate.meshes.clear();
            // Only upload images used by supported opaque primitives. One
            // attempt per image in this asset's residency, including failures.
            // Keep geometry and material factors usable if the budget is full.
            if (ok && geometry.materials &&
                geometry.materials->images.size() <= project::ImportedEffectMeshMaterials::maxImages) {
                candidate.materialTextures.resize(geometry.materials->images.size());
                std::vector<bool> attempted(candidate.materialTextures.size(), false);
                auto remainingCount = maxMaterialTextures - materialTextureCount();
                auto remainingBytes = maxMaterialTextureBytes - materialTextureBytes();
                const auto acquireImage = [&](int imageIndex) {
                    if (imageIndex < 0 || attempted[std::size_t(imageIndex)]) return;
                    attempted[std::size_t(imageIndex)] = true;
                    const auto& image = geometry.materials->images[std::size_t(imageIndex)];
                    if (remainingCount == 0 || image.rgba.size() > remainingBytes) return;
                    auto texture = uploadMaterialImage(image);
                    if (!texture) return;
                    --remainingCount;
                    remainingBytes -= image.rgba.size();
                    candidate.textureBytes += image.rgba.size();
                    candidate.materialTextures[std::size_t(imageIndex)] = std::move(texture);
                };
                // Preserve base-color priority within this asset; the same
                // packed image in both roles shares one upload and budget slot.
                for (std::size_t index = 0; index < candidate.meshes.size(); ++index)
                    acquireImage(detail::effectMeshBaseColorImage(geometry, index));
                candidate.normalImages.reserve(candidate.meshes.size());
                for (std::size_t index = 0; index < candidate.meshes.size(); ++index) {
                    const int normalImage = detail::effectMeshNormalImage(geometry, index);
                    candidate.normalImages.push_back(normalImage);
                    acquireImage(normalImage);
                }
            }
            resources_.push_back(std::move(candidate));
            found = std::prev(resources_.end());
        }
        if (found->meshes.empty()) continue;
        const auto model = math::translate(request.position) *
            math::scale({request.size, request.size, request.size});
        for (std::size_t index = 0; index < found->meshes.size(); ++index) {
            auto& material = materials_.emplace_back();
            const auto factors = detail::effectMeshMaterialFactors(geometry, index, request.color, request.intensity);
            material.builtinShader = true;
            material.albedo = factors.albedo;
            material.emissive = factors.emissive;
            material.metallic = factors.metallic;
            material.roughness = factors.roughness;
            const auto imageTexture = [&](int imageIndex) -> const Texture* {
                if (imageIndex < 0 || std::size_t(imageIndex) >= found->materialTextures.size()) return nullptr;
                return found->materialTextures[std::size_t(imageIndex)].get();
            };
            material.albedoTexture = imageTexture(detail::effectMeshBaseColorImage(geometry, index));
            if (index < found->normalImages.size())
                material.normalMap = imageTexture(found->normalImages[index]);
            draws.push_back({&found->meshes[index], &material, model});
            ++count;
        }
    }
    return count;
}

std::size_t EffectMeshDraws::append(const EffectPool* pool, fuhglgraphics::scene::FrameData& frame) {
    const auto sceneCount = frame.view.items.size();
    const auto appended = append(pool, frame.view.items);
    if (!appended) return 0; // preserve the unmodified scene on a disabled or empty effect frame
    const auto total = frame.view.items.size();

    // Missing scene metadata uses the same defaults as DeferredRenderer.
    // In particular an empty shadow list means that the scene casts shadows;
    // a nonempty short list excludes its missing entries.
    frame.castShadow.resize(sceneCount, frame.castShadow.empty());
    frame.castShadow.resize(total, false);
    frame.materialIds.resize(sceneCount, 0u);
    frame.materialIds.resize(total, 0u);
    frame.skins.resize(sceneCount, nullptr);
    frame.skins.resize(total, nullptr);
    frame.subsurface.resize(sceneCount, 0.f);
    frame.subsurface.resize(total, 0.f);
    frame.simTint.resize(sceneCount, false);
    frame.simTint.resize(total, false);
    // Mover history is valid only when the original array was aligned.
    // Never use transient effect asset/material pointers as mover keys.
    if (frame.movers.size() != sceneCount) frame.movers.assign(sceneCount, nullptr);
    frame.movers.resize(total, nullptr);
    return appended;
}

} // namespace fuhgame::runtime
