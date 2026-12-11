#include <fuhgame/project/scene_prefab.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include "document_validation.hpp"

#include <exception>
#include <utility>

namespace fuhgame::project {
namespace {
namespace scene = fuhglgraphics::scene;
namespace assets = fuhglgraphics::assets;
using namespace detail;

// Materialize only the selected variant's referenced assets. This is a
// per-operation lookup, not a second persistent asset database.
bool loadAssets(const Prefab& resolved, const ComponentSchemas& schemas,
                const Manifest& manifest, const std::filesystem::path& root,
                const assets::AssetDatabase& database, PrefabAssets& output,
                std::string& error) {
    std::map<std::string, std::string> paths;
    // Snapshot IDs once so even a malformed persisted index cannot make
    // lookup-by-path and load-by-ID disagree about the underlying record.
    std::map<assets::AssetId, std::size_t> idCounts;
    for (const auto& reference : manifest.assets) paths.emplace(reference.id, reference.path);
    for (const auto& authored : resolved.entities) {
        for (const auto& component : authored.components) {
            for (const auto& field : schemas.find(component.type)->fields) {
                if (field.kind != FieldKind::AssetId) continue;
                const auto& id = component.fields.at(field.id).str;
                if (output.count(id)) continue;
                auto failAsset = [&](const std::string& reason) {
                    return fail(error, "Asset " + id + ": " + reason);
                };
                const auto& path = paths.at(id); // validated by resolvePrefab
                std::filesystem::path file;
                if (!resolveProjectFile(root, path, file, error)) return failAsset(error);
                ImportedPrefabAsset imported;
                if (!database.isOpen() || !database.findByPath(path, imported.record) ||
                    imported.record.path != path || !imported.record.id.valid())
                    return failAsset("Not indexed in the project asset database");
                if (idCounts.empty())
                    for (const auto& record : database.records()) ++idCounts[record.id];
                assets::AssetRecord byId;
                if (idCounts[imported.record.id] != 1 ||
                    !database.find(imported.record.id, byId) || byId.path != path)
                    return failAsset("Ambiguous database asset ID");
                if (!imported.record.error.empty())
                    return failAsset(imported.record.error);
                for (const auto& dependency : imported.record.dependencies)
                    if (!resolveProjectFile(root, dependency, file, error)) return failAsset(error);
                if (!imported.record.derivedKey || !database.load(imported.record.id, imported.bytes))
                    return failAsset("Imported data missing; refresh the asset database");
                output.emplace(id, std::move(imported));
            }
        }
    }
    return true;
}

fuhgl::math::Vec3 vector(const Json& value) {
    return {static_cast<float>(value.arr[0].number),
            static_cast<float>(value.arr[1].number),
            static_cast<float>(value.arr[2].number)};
}

Json vectorValue(double x, double y, double z) {
    Json result = arrayValue();
    result.arr = {numberValue(x), numberValue(y), numberValue(z)};
    return result;
}
} // namespace

bool instantiateScenePrefab(const Prefab& base, const PrefabVariant* variant,
    const ComponentSchemas& schemas, const Manifest& manifest,
    const std::filesystem::path& projectRoot,
    const assets::AssetDatabase& database,
    const SceneComponentFactories& sceneFactories,
    entity::SceneBindings& bindings, scene::Node& parent,
    PrefabInstance& output, std::string& error) {
    error.clear();
    auto& registry = bindings.registry();
    if (!registry.canEditStructure()) return fail(error, "Cannot instantiate scene prefab during ECS query");

    Prefab resolved;
    if (!resolvePrefab(base, variant, schemas, manifest, resolved, error)) return false;
    PrefabAssets imported;
    PrefabInstance handles;
    std::vector<entity::Entity> bound;
    scene::Node* published = nullptr;
    auto rollback = [&]() noexcept {
        // Explicit unbind, rather than global synchronize(), ensures unrelated
        // stale bindings are not processed as a side effect of this operation.
        for (auto handle : bound) bindings.unbind(handle);
        if (published) parent.removeChild(published);
        for (const auto& entry : handles) registry.destroy(entry.second);
    };
    try {
        if (!loadAssets(resolved, schemas, manifest, projectRoot, database, imported, error)) return false;

        // Build a detached subtree. Parent lookup is independent of authored
        // order and no externally visible node exists until every adapter succeeds.
        std::map<std::string, const PrefabEntity*> authored;
        std::map<std::string, scene::Node*> nodes;
        const PrefabEntity* root = nullptr;
        for (const auto& member : resolved.entities) {
            authored.emplace(member.id, &member);
            if (member.parent.empty()) root = &member;
        }
        auto subtree = std::make_unique<scene::Node>(root->id);
        nodes.emplace(root->id, subtree.get());
        // Validated hierarchy contains exactly one root and no cycles.
        // Resolve chains iteratively so child-first input works without recursion.
        for (const auto& member : resolved.entities) {
            std::vector<const PrefabEntity*> chain;
            const auto* current = &member;
            while (!nodes.count(current->id)) {
                chain.push_back(current);
                current = authored.at(current->parent);
            }
            while (!chain.empty()) {
                const auto* next = chain.back();
                chain.pop_back();
                auto& node = nodes.at(next->parent)->createChild(next->id);
                nodes.emplace(next->id, &node);
            }
        }
        for (const auto& member : resolved.entities) {
            for (const auto& component : member.components) {
                const auto factory = sceneFactories.find(component.type);
                if (factory == sceneFactories.end()) continue; // gameplay-only component
                if (!factory->second || !factory->second(*nodes.at(member.id),
                                                         component.fields, imported, error)) {
                    if (error.empty()) error = "Scene adapter failed: " + component.type;
                    return false;
                }
            }
        }

        // Reuse the native prefab transaction; defaults and overrides are
        // already resolved. Reserve binding bookkeeping before publication.
        bound.reserve(resolved.entities.size());
        if (!instantiatePrefab(resolved, nullptr, schemas, manifest, registry, handles, error)) return false;
        published = &parent.addChild(std::move(subtree));
        for (const auto& member : resolved.entities) {
            const auto handle = handles.at(member.id);
            if (!bindings.bind(handle, *nodes.at(member.id))) {
                rollback();
                return fail(error, "Cannot bind scene prefab entity: " + member.id);
            }
            bound.push_back(handle);
        }
        output = std::move(handles);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        rollback();
        return fail(error, std::string("Scene prefab instantiation failed: ") + exception.what());
    } catch (...) {
        rollback();
        return fail(error, "Scene prefab instantiation failed");
    }
}

bool registerSceneTransform(ComponentSchemas& schemas, SceneComponentFactories& factories,
                            std::string& error) {
    constexpr const char* type = "scene.transform";
    error.clear();
    if (factories.count(type)) return fail(error, "Duplicate scene transform adapter");
    // All values are finite and bounded before narrowing to floats.
    auto factory = [](scene::Node& node, const Json& fields, const PrefabAssets&, std::string&) {
        node.translation = vector(fields.at("translation"));
        node.scale = vector(fields.at("scale"));
        const auto degrees = vector(fields.at("rotation-degrees"));
        constexpr float radiansPerDegree = 0.01745329251994329577f;
        const auto x = fuhgl::math::fromAxisAngle(degrees.x * radiansPerDegree, {1.f, 0.f, 0.f});
        const auto y = fuhgl::math::fromAxisAngle(degrees.y * radiansPerDegree, {0.f, 1.f, 0.f});
        const auto z = fuhgl::math::fromAxisAngle(degrees.z * radiansPerDegree, {0.f, 0.f, 1.f});
        node.rotation = fuhgl::math::normalize(z * y * x);
        node.touch();
        return true;
    };
    factories.emplace(type, factory);
    try {
        if (!schemas.add({type, 1, {
            {"translation", FieldKind::Vec3, vectorValue(0, 0, 0), -1000000.0, 1000000.0},
            {"rotation-degrees", FieldKind::Vec3, vectorValue(0, 0, 0), -360.0, 360.0},
            {"scale", FieldKind::Vec3, vectorValue(1, 1, 1), 0.0001, 10000.0}
        }}, [](entity::Registry&, entity::Entity, const Json&, std::string&) {
            // Scene-only schema; the authoritative transform is on the Node.
            return true;
        }, error)) {
            factories.erase(type);
            return false;
        }
    } catch (...) {
        factories.erase(type);
        throw;
    }
    return true;
}

} // namespace fuhgame::project
