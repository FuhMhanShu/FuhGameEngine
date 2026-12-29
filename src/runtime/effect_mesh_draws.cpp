#include <fuhgame/runtime/effect_mesh_draws.hpp>
#include <fuhgl/gl/loader.hpp>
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
bool renderable(const EffectLayerView& view) {
    return view.meshAssetLease && view.layer && view.layer->kind == project::EffectLayerKind::Mesh &&
           view.layer->intensity > 0 && view.layer->color[3] > 0 &&
           std::abs(view.position.x) <= 1e6f && std::abs(view.position.y) <= 1e6f &&
           std::abs(view.position.z) <= 1e6f;
}
} // namespace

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
            Resource candidate{request.asset, {}};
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
            resources_.push_back(std::move(candidate));
            found = std::prev(resources_.end());
        }
        if (found->meshes.empty()) continue;
        auto& material = materials_.emplace_back();
        material.builtinShader = true;
        material.albedo = request.color;
        material.emissive = request.color * request.intensity;
        const auto model = math::translate(request.position) *
            math::scale({request.size, request.size, request.size});
        for (const auto& mesh : found->meshes) {
            draws.push_back({&mesh, &material, model});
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
