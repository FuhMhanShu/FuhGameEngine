#include <fuhgame/project/mesh_library.hpp>
#include <fuhgl/render/sculpt.hpp>
#include <fuhglgraphics/procedural/building_materials.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhglgraphics/io/gltf.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <set>
#include <sstream>

namespace fuhgame::project {
namespace {
namespace fs = std::filesystem;
namespace io = fuhglgraphics::io;
namespace math = fuhgl::math;
using fuhgl::render::MeshData;
using namespace detail;

constexpr int floats = MeshData::kFloatsPerVertex;

math::Vec3 point(const math::Mat4& m, float x, float y, float z) {
    const auto v = m * math::Vec4{x, y, z, 1.f};
    return {v.x, v.y, v.z};
}

float linearToDisplay(float value) { return std::pow(std::clamp(value, 0.f, 1.f), 1.f / 2.2f); }

/// Nearest texel with repeat wrapping, as display colour (glTF base colours are sRGB).
bool texel(const io::GltfImage& image, float u, float v, math::Vec3& color) {
    if (!image.decoded || image.width <= 0 || image.height <= 0 ||
        image.rgba.size() < std::size_t(image.width) * std::size_t(image.height) * 4 ||
        !std::isfinite(u) || !std::isfinite(v)) return false;
    const int x = std::min(image.width - 1, int((u - std::floor(u)) * float(image.width)));
    const int y = std::min(image.height - 1, int((v - std::floor(v)) * float(image.height)));
    const auto* c = &image.rgba[(std::size_t(y) * std::size_t(image.width) + std::size_t(x)) * 4];
    color = {c[0] / 255.f, c[1] / 255.f, c[2] / 255.f};
    return true;
}

std::string settingsKey(const MeshSettings& s) {
    std::ostringstream key;
    key.precision(17);
    key << s.file << '|' << s.percent << '|' << s.scale << '|' << s.yaw << '|' << s.tint[0] << '|' << s.tint[1] << '|' << s.tint[2];
    return key.str();
}

const MeshSettings* settingsOf(const Manifest& manifest, const std::string& id) {
    for (const auto& mesh : manifest.meshes) if (mesh.id == id) return &mesh;
    return nullptr;
}

math::Mat4 worldOf(const fuhglgraphics::scene::Node& node) {
    math::Mat4 world = node.localMatrix();
    for (auto* parent = node.parent(); parent; parent = parent->parent()) world = parent->localMatrix() * world;
    return world;
}
} // namespace

bool importGltfMesh(const fs::path& file, MeshData& output, std::string& error, MeshImportNotes* notes) {
    io::GltfAsset asset;
    std::string detail;
    if (!io::loadGltf(file.u8string(), asset, &detail))
        return fail(error, "Cannot read the glTF file: " + (detail.empty() ? std::string("unknown format") : detail));
    MeshImportNotes found;
    found.animations = asset.animations.size();
    found.skeletons = asset.skins.size();
    std::set<int> textures;
    MeshData mesh;
    bool tooLarge = false, broken = false;
    // glTF colours are linear and models face +Z; the engine's own exporter writes display colours and -Z.
    const bool ownExport = asset.generator.find("fuhglgraphics") != std::string::npos;
    const auto display = [&](float value) { return ownExport ? value : linearToDisplay(value); };

    const auto addMesh = [&](const io::GltfMesh& source, const math::Mat4& world) {
        for (std::size_t p = 0; p < source.primitives.size() && !tooLarge; ++p) {
            // Without normals in the file the loader sets all of them to +Y; glTF asks for flat shading then.
            bool noNormals = true;
            const auto& stored = source.primitives[p].vertices;
            for (std::size_t v = 0; v + floats <= stored.size() && noNormals; v += floats)
                noNormals = stored[v + 3] == 0.f && stored[v + 4] == 1.f && stored[v + 5] == 0.f;
            const MeshData flat = noNormals ? fuhgl::render::flatShaded(source.primitives[p], false) : MeshData{};
            const auto& primitive = noNormals ? flat : source.primitives[p];
            const std::size_t count = primitive.vertexCount();
            const std::size_t used = primitive.indices.empty() ? count - count % 3 : primitive.indices.size() - primitive.indices.size() % 3;
            if ((mesh.indices.size() + used) / 3 > maxImportTriangles) { tooLarge = true; return; }
            const int materialIndex = p < source.primitiveMaterials.size() ? source.primitiveMaterials[p] : -1;
            const io::GltfMaterial* material = materialIndex >= 0 && std::size_t(materialIndex) < asset.materials.size()
                ? &asset.materials[std::size_t(materialIndex)] : nullptr;
            const io::GltfImage* image = nullptr;
            if (material && material->baseColorTexture >= 0 && std::size_t(material->baseColorTexture) < asset.textures.size()) {
                const int index = asset.textures[std::size_t(material->baseColorTexture)].source;
                if (index >= 0 && std::size_t(index) < asset.images.size()) {
                    if (asset.images[std::size_t(index)].decoded) image = &asset.images[std::size_t(index)];
                    if (textures.insert(index).second) ++(image ? found.textures : found.undecodedTextures);
                }
            }
            math::Vec3 factor{1.f, 1.f, 1.f};
            if (material) factor = {display(material->baseColorFactor.x), display(material->baseColorFactor.y),
                                    display(material->baseColorFactor.z)};
            // Normals: rotate with the inverse transpose, here the cofactor matrix.
            const math::Vec3 cx{world(0, 0), world(0, 1), world(0, 2)}, cy{world(1, 0), world(1, 1), world(1, 2)},
                             cz{world(2, 0), world(2, 1), world(2, 2)};
            const math::Vec3 nx = math::cross(cy, cz), ny = math::cross(cz, cx), nz = math::cross(cx, cy);
            const bool mirrored = math::dot(cx, nx) < 0.f;
            const auto base = static_cast<unsigned>(mesh.vertexCount());
            for (std::size_t v = 0; v < count; ++v) {
                const float* in = &primitive.vertices[v * floats];
                const auto position = point(world, in[0], in[1], in[2]);
                auto normal = nx * in[3] + ny * in[4] + nz * in[5];
                const float length = math::length(normal);
                normal = length > 1e-20f ? normal * ((mirrored ? -1.f : 1.f) / length) : math::Vec3{0.f, 1.f, 0.f};
                math::Vec3 color{display(in[6]) * factor.x, display(in[7]) * factor.y, display(in[8]) * factor.z}, sampled;
                if (image && texel(*image, in[9], in[10], sampled))
                    color = {color.x * sampled.x, color.y * sampled.y, color.z * sampled.z};
                if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) { broken = true; return; }
                mesh.vertices.insert(mesh.vertices.end(), {position.x, position.y, position.z, normal.x, normal.y, normal.z,
                                                           color.x, color.y, color.z, in[9], in[10]});
            }
            for (std::size_t i = 0; i + 2 < used; i += 3) {
                unsigned t[3];
                for (int k = 0; k < 3; ++k) t[k] = primitive.indices.empty() ? unsigned(i) + unsigned(k) : primitive.indices[i + std::size_t(k)];
                if (t[0] >= count || t[1] >= count || t[2] >= count) { broken = true; return; }
                if (mirrored) std::swap(t[1], t[2]);
                for (unsigned index : t) mesh.indices.push_back(base + index);
            }
        }
    };
    const auto isMesh = [&](int index) { return index >= 0 && std::size_t(index) < asset.meshes.size(); };
    std::vector<char> visiting(asset.nodes.size(), 0); // a broken file may contain a cycle
    std::function<void(int, const math::Mat4&)> visit = [&](int index, const math::Mat4& parent) {
        if (index < 0 || std::size_t(index) >= asset.nodes.size() || visiting[std::size_t(index)]) return;
        visiting[std::size_t(index)] = 1;
        const auto& node = asset.nodes[std::size_t(index)];
        const auto world = parent * math::translate(node.translation) * math::toMat4(node.rotation) * math::scale(node.scale);
        // glTF: the node transform of a skinned mesh does not apply; its rest pose is in the mesh.
        if (isMesh(node.mesh)) addMesh(asset.meshes[std::size_t(node.mesh)], node.skin >= 0 ? math::Mat4{} : world);
        for (int child : node.children) visit(child, world);
        visiting[std::size_t(index)] = 0;
    };
    const int scene = asset.defaultScene >= 0 ? asset.defaultScene : 0;
    if (std::size_t(scene) < asset.scenes.size()) for (int root : asset.scenes[std::size_t(scene)]) visit(root, math::Mat4{});
    else for (const auto& source : asset.meshes) addMesh(source, math::Mat4{});
    if (tooLarge) return fail(error, "The mesh has more than 2 million triangles");
    if (broken) return fail(error, "The glTF file contains invalid vertices or indices");
    if (mesh.indices.empty()) return fail(error, "The glTF file contains no triangles");

    // Stand centred on the ground and face -Z, like every engine model (glTF: front is +Z).
    if (!ownExport)
        for (std::size_t v = 0; v < mesh.vertices.size(); v += floats)
            for (std::size_t k : {0u, 2u, 3u, 5u}) mesh.vertices[v + k] = -mesh.vertices[v + k];
    const float inf = std::numeric_limits<float>::infinity();
    math::Vec3 low{inf, inf, inf}, high{-inf, -inf, -inf};
    for (unsigned index : mesh.indices) {
        const float* v = &mesh.vertices[std::size_t(index) * floats];
        low = {std::min(low.x, v[0]), std::min(low.y, v[1]), std::min(low.z, v[2])};
        high = {std::max(high.x, v[0]), std::max(high.y, v[1]), std::max(high.z, v[2])};
    }
    for (std::size_t v = 0; v < mesh.vertices.size(); v += floats) {
        mesh.vertices[v] -= (low.x + high.x) * 0.5f;
        mesh.vertices[v + 1] -= low.y;
        mesh.vertices[v + 2] -= (low.z + high.z) * 0.5f;
    }
    output = std::move(mesh);
    if (notes) *notes = found;
    error.clear();
    return true;
}

void applyMeshSettings(const MeshSettings& settings, ModelMesh& model) {
    if (settings.percent < 100 && !model.frames.empty()) {
        fuhgl::render::SimplifyOptions options;
        options.targetRatio = float(settings.percent) / 100.f;
        options.preserveDetail = 1.f;
        model.frames = fuhgl::render::simplifyFrames(model.frames, options);
        if (!model.surface.vertices.empty()) model.surface = fuhgl::render::simplifyMesh(model.surface, options);
    }
    const float scale = float(settings.scale), angle = math::radians(float(settings.yaw));
    const float c = std::cos(angle), s = std::sin(angle);
    const bool turned = settings.yaw != 0.0, tinted = settings.tint != MeshSettings{}.tint;
    if (scale == 1.f && !turned && !tinted) return;
    const auto change = [&](fuhgl::render::MeshData& frame) {
        for (std::size_t i = 0; i + floats <= frame.vertices.size(); i += floats) {
            float* v = &frame.vertices[i];
            for (int k = 0; k < 3; ++k) v[k] *= scale;
            if (turned)
                for (int k : {0, 3}) {
                    const float x = v[k], z = v[k + 2];
                    v[k] = c * x + s * z; v[k + 2] = c * z - s * x;
                }
            if (tinted) for (std::size_t k = 0; k < 3; ++k) v[6 + k] = std::min(1.f, v[6 + k] * float(settings.tint[k]));
        }
    };
    for (auto& frame : model.frames) change(frame);
    change(model.surface);
    for (std::size_t i = 0; i + floats <= model.surface.vertices.size(); i += floats) { // stones keep their size
        model.surface.vertices[i + 9] *= scale;
        model.surface.vertices[i + 10] *= scale;
    }
    model.stride *= scale;
}

fuhgl::render::MeshData wholeFrame(const ModelMesh& model, std::size_t frame) {
    auto whole = model.frames.at(frame);
    if (model.surface.vertices.empty()) return whole;
    namespace procedural = fuhglgraphics::procedural;
    math::Vec3 color{1.f, 1.f, 1.f};
    int index = 0;
    for (const char* name : {"brick", "plaster", "stone", "wood", "adobe", "concrete"}) { // order of FacadeMaterial
        if (model.surfaceMaterial == name) color = procedural::facadeAverageColor(static_cast<procedural::FacadeMaterial>(index));
        ++index;
    }
    const auto first = whole.vertices.size();
    fuhgl::render::sculpt::append(whole, model.surface);
    for (std::size_t i = first; i + floats <= whole.vertices.size(); i += floats) {
        whole.vertices[i + 6] *= color.x; whole.vertices[i + 7] *= color.y; whole.vertices[i + 8] *= color.z;
    }
    return whole;
}

bool MeshLibrary::loadModules(const Manifest& manifest, std::string& error) {
    if (modulesLoaded_ && loadedFor_ == manifest.modules) return true;
    std::vector<ModelMesh> models;
    if (!modules_.models(manifest, models, error)) return false;
    moduleMeshes_.clear();
    for (auto& model : models) moduleMeshes_.push_back(std::make_shared<const ModelMesh>(std::move(model)));
    changed_.clear();
    loadedFor_ = manifest.modules;
    modulesLoaded_ = true;
    return true;
}

std::shared_ptr<const ModelMesh> MeshLibrary::import(const fs::path& root, const MeshSettings& settings, std::string& error) {
    fs::path file;
    if (!resolveProjectFile(root, settings.file, file, error)) return nullptr;
    std::error_code ec;
    const auto time = fs::last_write_time(file, ec);
    const auto size = ec ? 0 : fs::file_size(file, ec);
    if (ec) { fail(error, "Cannot read " + settings.file); return nullptr; }
    auto& cached = imported_[file.u8string()];
    if (cached.mesh && cached.time == time && cached.size == size) return cached.mesh;
    ModelMesh model;
    model.name = settings.id;
    model.frames.emplace_back();
    if (!importGltfMesh(file, model.frames[0], error)) { error = settings.file + ": " + error; return nullptr; }
    cached = {time, size, std::make_shared<const ModelMesh>(std::move(model))};
    changed_.clear();
    return cached.mesh;
}

bool MeshLibrary::list(const fs::path& root, const Manifest& manifest, std::vector<Entry>& output, std::string& error) {
    if (!loadModules(manifest, error)) return false;
    std::vector<Entry> entries;
    for (const auto& mesh : moduleMeshes_) {
        Entry entry;
        entry.settings.id = mesh->name;
        entry.fromModule = true;
        entry.source = mesh;
        entries.push_back(std::move(entry));
    }
    for (const auto& settings : manifest.meshes) {
        auto found = std::find_if(entries.begin(), entries.end(), [&](const auto& e) { return e.settings.id == settings.id; });
        if (found == entries.end()) { entries.emplace_back(); found = entries.end() - 1; }
        found->settings = settings;
        if (!settings.file.empty()) found->source = import(root, settings, found->problem);
        else if (!found->fromModule) found->problem = "No linked game module builds this mesh";
    }
    output = std::move(entries);
    error.clear();
    return true;
}

std::shared_ptr<const ModelMesh> MeshLibrary::find(const fs::path& root, const Manifest& manifest, const std::string& id,
                                                   std::string& error) {
    const auto* settings = settingsOf(manifest, id);
    std::shared_ptr<const ModelMesh> source;
    if (settings && !settings->file.empty()) {
        source = import(root, *settings, error);
        if (!source) return nullptr;
    } else {
        if (!loadModules(manifest, error)) return nullptr;
        for (const auto& mesh : moduleMeshes_) if (mesh->name == id) source = mesh;
        if (!source) { fail(error, "Unknown mesh: " + id); return nullptr; }
    }
    if (!settings || settings->unchanged()) return source;
    auto& cached = changed_[id];
    const auto key = settingsKey(*settings);
    if (!cached.second || cached.first != key) {
        auto model = *source;
        applyMeshSettings(*settings, model);
        cached = {key, std::make_shared<const ModelMesh>(std::move(model))};
    }
    return cached.second;
}

bool MeshLibrary::apply(const fs::path& root, const Manifest& manifest, ModelMesh& model, std::string& error) {
    error.clear();
    const auto* settings = settingsOf(manifest, model.name);
    if (!settings) return true;
    if (!settings->file.empty()) {
        const auto source = import(root, *settings, error);
        if (!source) return false;
        model.frames = source->frames;
        model.surface = {};
        model.surfaceMaterial.clear();
    }
    applyMeshSettings(*settings, model);
    return true;
}

bool registerMeshModel(ComponentSchemas& schemas, std::string& error) {
    return schemas.add({"mesh.model", 1, {{"mesh", FieldKind::String, std::nullopt, std::nullopt, std::nullopt}}},
        [](entity::Registry& registry, entity::Entity entity, const fuhglgraphics::io::Json& fields, std::string& error) {
            MeshModel model{fields.at("mesh").str};
            if (!validId(model.mesh)) return fail(error, "mesh.model: mesh must be a stable ID");
            if (!registry.emplace<MeshModel>(entity, std::move(model))) return fail(error, "mesh.model: cannot add component");
            return true;
        }, error);
}

bool bakeLevelMeshes(MeshLibrary& library, const fs::path& root, const Manifest& manifest, const entity::Registry& registry,
                     const LevelInstance& level, std::vector<PlacedPeriodProp>& output, std::vector<std::string>& warnings,
                     std::string& error) {
    std::vector<PlacedPeriodProp> baked;
    for (const auto& placement : level.placements)
        for (const auto& member : placement.second.entities) {
            const auto* model = registry.get<MeshModel>(member.second);
            if (!model) continue;
            const auto* binding = registry.get<entity::SceneBinding>(member.second);
            const auto* node = binding ? binding->node() : nullptr;
            if (!node) return fail(error, "mesh.model: entity " + member.first + " has no scene node");
            std::string problem;
            const auto mesh = library.find(root, manifest, model->mesh, problem);
            if (!mesh || mesh->frames.empty()) { warnings.push_back(placement.first + ": " + problem); continue; }
            PlacedPeriodProp item;
            item.placement = placement.first;
            item.detailPercent = 0; // percent is a property of the mesh, not of the placement
            item.mesh = wholeFrame(*mesh);
            item.model = worldOf(*node);
            const float inf = std::numeric_limits<float>::infinity();
            item.bounds.minimum = {inf, inf, inf}; item.bounds.maximum = {-inf, -inf, -inf};
            for (std::size_t i = 0; i + floats <= item.mesh.vertices.size(); i += floats) {
                const auto p = point(item.model, item.mesh.vertices[i], item.mesh.vertices[i + 1], item.mesh.vertices[i + 2]);
                item.bounds.minimum = {std::min(item.bounds.minimum.x, p.x), std::min(item.bounds.minimum.y, p.y), std::min(item.bounds.minimum.z, p.z)};
                item.bounds.maximum = {std::max(item.bounds.maximum.x, p.x), std::max(item.bounds.maximum.y, p.y), std::max(item.bounds.maximum.z, p.z)};
            }
            baked.push_back(std::move(item));
        }
    for (auto& item : baked) output.push_back(std::move(item));
    error.clear();
    return true;
}

} // namespace fuhgame::project
