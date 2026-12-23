#include <fuhgame/project/level_scene.hpp>
#include <fuhgame/project/period_prop.hpp>
#include <fuhgame/project/game_components.hpp>
#include <fuhgame/project/native_modules.hpp>
#include <algorithm>
#include "document_files.hpp"
#include "document_validation.hpp"
#include "node_transform.hpp"

#include <exception>
#include <utility>

namespace fuhgame::project {
namespace {
namespace scene = fuhglgraphics::scene;
using namespace detail;
constexpr std::size_t maxPrefabDocumentBytes = 1024 * 1024;
constexpr std::size_t maxTotalDocumentBytes = 16 * 1024 * 1024;
constexpr std::size_t maxLevelEntities = 8192;

fuhgl::math::Vec3 vector(const std::array<double, 3>& values) {
    return {static_cast<float>(values[0]), static_cast<float>(values[1]), static_cast<float>(values[2])};
}

struct PreparedPlacement {
    const LevelPlacement* placement;
    const Prefab* prefab;
    const PrefabVariant* variant;
    std::optional<Prefab> resolved;
    std::vector<NativeFieldInfo> nativeFields;
};

// Cache parsed source documents only within this materialization transaction.
struct PreparedLevel {
    std::map<std::string, Prefab> prefabs;
    std::map<std::pair<std::string, std::string>, PrefabVariant> variants;
    std::vector<PreparedPlacement> placements;
};

bool prepare(const std::vector<LevelPlacement>& placements, const Manifest& manifest,
    const ComponentSchemas& schemas, const std::filesystem::path& root,
    PreparedLevel& output, std::string& error) {
    std::map<std::string, std::string> paths;
    for (const auto& reference : manifest.assets) paths.emplace(reference.id, reference.path);
    std::size_t bytes = 0, entities = 1; // level anchor
    auto read = [&](const std::string& id, std::string& json) {
        if (!readProjectDocument(root, paths.at(id), maxPrefabDocumentBytes, json, error)) return false;
        bytes += json.size();
        return bytes <= maxTotalDocumentBytes || fail(error, "Level prefab documents exceed total byte limit");
    };
    for (const auto& placement : placements) {
        auto failPlacement = [&]() { error = "Placement " + placement.id + ": " + error; return false; };
        auto prefab = output.prefabs.find(placement.prefabAssetId);
        if (prefab == output.prefabs.end()) {
            std::string json;
            Prefab document;
            if (!read(placement.prefabAssetId, json) || !decodePrefab(json, schemas, manifest, document, error))
                return failPlacement();
            prefab = output.prefabs.emplace(placement.prefabAssetId, std::move(document)).first;
        }
        const PrefabVariant* variant = nullptr;
        if (!placement.variantAssetId.empty()) {
            const auto key = std::make_pair(placement.prefabAssetId, placement.variantAssetId);
            auto found = output.variants.find(key);
            if (found == output.variants.end()) {
                std::string json;
                PrefabVariant document;
                if (!read(placement.variantAssetId, json) ||
                    !decodeVariant(json, prefab->second, schemas, manifest, document, error)) return failPlacement();
                found = output.variants.emplace(key, std::move(document)).first;
            }
            variant = &found->second;
        }
        entities += 1 + prefab->second.entities.size(); // placement anchor + prefab
        if (entities > maxLevelEntities) return fail(error, "Level exceeds runtime entity limit");
        PreparedPlacement prepared{&placement, &prefab->second, variant, {}, {}};
        if (hasNativeModules(manifest) || !placement.nativeFields.empty()) {
            Prefab effective;
            if (!resolvePrefab(prefab->second, variant, schemas, manifest, effective, error)) return failPlacement();
            // The same variant resolver validates changes after the original
            // variant. Built-in components retain their dedicated inspectors.
            PrefabVariant instance;
            instance.id = effective.id == "instance-local" ? "instance-override" : "instance-local";
            instance.basePrefabId = effective.id;
            instance.overrides = placement.nativeFields;
            for (const auto& change : instance.overrides)
                if (!schemas.isNativeModule(change.componentType))
                    return fail(error, "Placement " + placement.id + ": native override requires a linked module component");
            if (!instance.overrides.empty()) {
                Prefab modified;
                if (!resolvePrefab(effective, &instance, schemas, manifest, modified, error)) return failPlacement();
                effective = std::move(modified);
            }
            for (const auto& member : effective.entities)
                for (const auto& component : member.components) {
                    if (!schemas.isNativeModule(component.type)) continue;
                    for (const auto& field : schemas.find(component.type)->fields) {
                        const bool overridden = std::any_of(instance.overrides.begin(), instance.overrides.end(),
                            [&](const auto& change) { return change.entityId == member.id &&
                                change.componentType == component.type && change.fieldId == field.id; });
                        prepared.nativeFields.push_back({member.id, component.type, field,
                            component.fields.at(field.id), overridden});
                    }
                }
            prepared.resolved = std::move(effective);
        }
        output.placements.push_back(std::move(prepared));
    }
    return true;
}
} // namespace

bool instantiateLevel(const LevelDocument& level, const Manifest& manifest,
    const LevelGenerators& generators, const ComponentSchemas& schemas,
    const std::filesystem::path& projectRoot,
    const fuhglgraphics::assets::AssetDatabase& database,
    const SceneComponentFactories& sceneFactories, entity::SceneBindings& bindings,
    scene::Node& parent, LevelInstance& output, std::string& error) {
    error.clear();
    auto& registry = bindings.registry();
    if (!registry.canEditStructure()) return fail(error, "Cannot instantiate level during ECS query");

    LevelInstance candidate;
    scene::Node* levelNode = nullptr;
    auto rollback = [&]() noexcept {
        // Only our handles are unbound; do not globally synchronize unrelated
        // stale bindings. Remove the entire newly published subtree in one step.
        for (const auto& entry : candidate.placements) {
            for (const auto& prefab : entry.second.entities) {
                bindings.unbind(prefab.second);
                registry.destroy(prefab.second);
            }
            bindings.unbind(entry.second.anchor);
            registry.destroy(entry.second.anchor);
        }
        bindings.unbind(candidate.root);
        registry.destroy(candidate.root);
        if (levelNode) parent.removeChild(levelNode);
    };
    try {
        std::vector<LevelPlacement> placements;
        PreparedLevel prepared;
        if (!resolveLevel(level, manifest, generators, placements, error) ||
            !prepare(placements, manifest, schemas, projectRoot, prepared, error)) return false;
        // Preflight has validated every source file. Bind nodes only after
        // attachment to their final root; moving a bound detached tree would
        // invalidate the existing SceneBindings lifetime tokens.
        levelNode = &parent.createChild(level.id);
        candidate.root = registry.create();
        if (!registry.alive(candidate.root) || !bindings.bind(candidate.root, *levelNode)) {
            rollback();
            return fail(error, "Cannot bind level root");
        }
        for (const auto& item : prepared.placements) {
            const auto& placement = *item.placement;
            // Allocate tracking before mutating; a later exception can always
            // find every successfully created entity and binding.
            auto& target = candidate.placements.try_emplace(placement.id).first->second;
            auto& anchor = levelNode->createChild(placement.id);
            applyNodeTransform(anchor, vector(placement.transform.translation),
                               vector(placement.transform.rotationDegrees), vector(placement.transform.scale));
            target.anchor = registry.create();
            if (!registry.alive(target.anchor) || !bindings.bind(target.anchor, anchor)) {
                rollback();
                return fail(error, "Cannot bind level placement: " + placement.id);
            }
            if (!instantiateScenePrefab(item.resolved ? *item.resolved : *item.prefab,
                item.resolved ? nullptr : item.variant, schemas, manifest,
                projectRoot, database, sceneFactories, bindings, anchor, target.entities, error)) {
                rollback();
                return fail(error, "Placement " + placement.id + ": " + error);
            }
            target.nativeFields = item.nativeFields;
            target.meshDetail = placement.meshDetail;
            if (placement.meshDetail != 100 &&
                std::none_of(target.entities.begin(), target.entities.end(),
                             [&](const auto& member) { return registry.get<PeriodProp>(member.second) != nullptr; })) {
                rollback();
                return fail(error, "Placement " + placement.id + ": mesh detail needs a period prop (prop.period)");
            }
            // Overrides are applied only to the new instance after all prefab
            // and variant fields resolve. The same transaction builds the
            // editor preview and standalone player; unrelated instances and
            // prefab documents remain untouched. Roll back on stale entity IDs.
            for (const auto& entry : placement.bodyProperties) {
                const auto found = target.entities.find(entry.first);
                auto* body = found == target.entities.end() ? nullptr : registry.get<GameBody>(found->second);
                if (!body || body->stationary || !entry.second.valid()) {
                    rollback();
                    return fail(error, "Placement " + placement.id + ": body override needs a dynamic body entity: " + entry.first);
                }
                const auto& settings = entry.second;
                body->mass = settings.mass;
                body->bounce = settings.bounce;
                body->friction = settings.friction;
                body->continuousCollision = settings.continuousCollision;
            }
            // Contact overrides are resolved after complete dynamic settings.
            // Fixed bodies may also have an explicit surface material.
            for (const auto& entry : placement.bodyMaterials) {
                const auto found = target.entities.find(entry.first);
                auto* body = found == target.entities.end() ? nullptr : registry.get<GameBody>(found->second);
                if (!body || !entry.second.valid()) {
                    rollback();
                    return fail(error, "Placement " + placement.id + ": material needs a physics.body entity: " + entry.first);
                }
                body->friction = entry.second.friction;
                body->bounce = entry.second.bounce;
                body->materialOverride = entry.second;
            }
            // Geometry is an independent override: resetting it never
            // discards material settings, even in a multi-body variant.
            for (const auto& entry : placement.colliders) {
                const auto found = target.entities.find(entry.first);
                auto* body = found == target.entities.end() ? nullptr : registry.get<GameBody>(found->second);
                if (!body || !entry.second.valid()) {
                    rollback();
                    return fail(error, "Placement " + placement.id + ": collider override needs a physics.body entity: " + entry.first);
                }
                body->shape = entry.second.shape;
                body->size = vector(entry.second.size);
                body->colliderOffset = vector(entry.second.offset);
                if (!validateGameBody(*body, error)) {
                    rollback();
                    return false;
                }
            }
        }
        output = std::move(candidate);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        rollback();
        return fail(error, std::string("Level materialization failed: ") + exception.what());
    } catch (...) {
        rollback();
        return fail(error, "Level materialization failed");
    }
}
} // namespace fuhgame::project
