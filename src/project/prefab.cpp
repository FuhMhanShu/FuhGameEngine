#include <fuhgame/project/prefab.hpp>
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <tuple>
#include <utility>

namespace fuhgame::project {
namespace {
using namespace detail;
constexpr std::size_t maxDocumentBytes = 1024 * 1024;
constexpr std::size_t maxEntities = 1024;
constexpr std::size_t maxComponents = 256;
constexpr std::size_t maxOverrides = 4096;

bool integerVersion(const Json& value, int& version) {
    if (!value.isNumber() || !std::isfinite(value.number) || value.number < 1 ||
        value.number > std::numeric_limits<int>::max() || std::trunc(value.number) != value.number)
        return false;
    version = static_cast<int>(value.number);
    return true;
}

bool parseDocument(const std::string& json, Json& output, std::string& error) {
    error.clear();
    if (json.size() > maxDocumentBytes) return fail(error, "Prefab document exceeds 1 MiB");
    return fuhglgraphics::io::parseJson(json, output, &error) && uniqueObjectKeys(json, error);
}

bool writeDocument(const Json& root, std::string& output, std::string& error) {
    auto candidate = fuhglgraphics::io::writeJson(root) + "\n";
    if (candidate.size() > maxDocumentBytes) return fail(error, "Prefab document exceeds 1 MiB");
    output = std::move(candidate);
    return true;
}

bool validateTree(const Prefab& prefab, std::string& error) {
    if (prefab.formatVersion != Prefab::currentFormatVersion || !validId(prefab.id))
        return fail(error, "Invalid prefab version or ID");
    if (prefab.entities.empty() || prefab.entities.size() > maxEntities)
        return fail(error, "Prefab requires 1-1024 entities");
    std::map<std::string, const PrefabEntity*> entities;
    std::size_t roots = 0;
    for (const auto& member : prefab.entities) {
        if (!validId(member.id) || !entities.emplace(member.id, &member).second)
            return fail(error, "Invalid or duplicate prefab entity: " + member.id);
        if (member.parent.empty()) ++roots;
        else if (!validId(member.parent)) return fail(error, "Invalid parent ID: " + member.id);
        if (member.components.size() > maxComponents)
            return fail(error, "Too many components: " + member.id);
        std::set<std::string> components;
        for (const auto& component : member.components)
            if (!validId(component.type) || !components.insert(component.type).second)
                return fail(error, "Invalid or duplicate component: " + member.id + "." + component.type);
    }
    if (roots != 1) return fail(error, "Prefab requires exactly one root");
    // Follow each bounded parent chain. The visited set detects cycles even
    // when the cyclic subtree is disconnected from the single valid root.
    for (const auto& member : prefab.entities) {
        std::set<std::string> visited;
        auto current = &member;
        while (!current->parent.empty()) {
            if (!visited.insert(current->id).second)
                return fail(error, "Prefab parent cycle: " + member.id);
            const auto parent = entities.find(current->parent);
            if (parent == entities.end()) return fail(error, "Unknown prefab parent: " + current->parent);
            current = parent->second;
        }
    }
    return true;
}

ComponentDocument* findComponent(Prefab& prefab, const std::string& entityId,
                                 const std::string& componentType) {
    for (auto& member : prefab.entities) {
        if (member.id != entityId) continue;
        for (auto& component : member.components)
            if (component.type == componentType) return &component;
    }
    return nullptr;
}

bool normalizeComponents(Prefab& prefab, const ComponentSchemas& schemas,
                         const std::set<std::string>& assetIds, std::string& error) {
    for (auto& member : prefab.entities) {
        for (auto& component : member.components) {
            if (!schemas.normalize(component.type, component.version, component.fields,
                                   assetIds, component.fields, error)) {
                error = member.id + ": " + error;
                return false;
            }
        }
    }
    return true;
}

bool parseComponent(const Json& json, ComponentDocument& output) {
    if (!exactFields(json, {"type", "version", "fields"}) || !json.at("type").isString() ||
        !json.at("fields").isObject() || !integerVersion(json.at("version"), output.version))
        return false;
    output.type = json.at("type").str;
    output.fields = json.at("fields");
    return true;
}

Json componentJson(const ComponentDocument& component) {
    Json json = objectValue();
    json.obj["type"] = stringValue(component.type);
    json.obj["version"] = numberValue(component.version);
    json.obj["fields"] = component.fields;
    return json;
}
} // namespace

bool resolvePrefab(const Prefab& base, const PrefabVariant* variant,
                   const ComponentSchemas& schemas, const Manifest& manifest,
                   Prefab& output, std::string& error) {
    error.clear();
    if (!validateManifest(manifest, error) || !validateTree(base, error)) return false;
    std::set<std::string> assetIds;
    for (const auto& asset : manifest.assets) assetIds.insert(asset.id);
    Prefab candidate = base;
    // The base must be valid in its own right; a variant cannot hide an
    // invalid default or an invalid base field.
    if (!normalizeComponents(candidate, schemas, assetIds, error)) return false;
    if (variant) {
        if (variant->formatVersion != Prefab::currentFormatVersion || !validId(variant->id) ||
            variant->id == base.id || variant->basePrefabId != base.id ||
            variant->overrides.size() > maxOverrides)
            return fail(error, "Invalid prefab variant version, ID or base");
        std::set<std::tuple<std::string, std::string, std::string>> targets;
        for (const auto& change : variant->overrides) {
            if (!targets.emplace(change.entityId, change.componentType, change.fieldId).second)
                return fail(error, "Duplicate prefab override: " + change.fieldId);
            auto* component = findComponent(candidate, change.entityId, change.componentType);
            if (!component || !component->fields.contains(change.fieldId))
                return fail(error, "Unknown prefab override target: " + change.entityId + "." + change.fieldId);
            component->fields.obj[change.fieldId] = change.value;
        }
        if (!normalizeComponents(candidate, schemas, assetIds, error)) return false;
    }
    output = std::move(candidate);
    return true;
}

bool decodePrefab(const std::string& json, const ComponentSchemas& schemas,
                  const Manifest& manifest, Prefab& output, std::string& error) {
    Json root;
    if (!parseDocument(json, root, error)) return false;
    Prefab candidate;
    if (!exactFields(root, {"formatVersion", "id", "entities"}) ||
        !integerVersion(root.at("formatVersion"), candidate.formatVersion) ||
        !root.at("id").isString() || !root.at("entities").isArray() ||
        root.at("entities").arr.size() > maxEntities)
        return fail(error, "Invalid prefab document");
    candidate.id = root.at("id").str;
    for (const auto& member : root.at("entities").arr) {
        if (!exactFields(member, {"id", "parent", "components"}) ||
            !member.at("id").isString() || !member.at("components").isArray() ||
            member.at("components").arr.size() > maxComponents ||
            (!member.at("parent").isNull() && !member.at("parent").isString()))
            return fail(error, "Invalid prefab entity");
        PrefabEntity authored;
        authored.id = member.at("id").str;
        authored.parent = member.at("parent").asString();
        if (member.at("parent").isString() && authored.parent.empty())
            return fail(error, "Use null for the prefab root parent");
        for (const auto& value : member.at("components").arr) {
            ComponentDocument component;
            if (!parseComponent(value, component)) return fail(error, "Invalid component document");
            authored.components.push_back(std::move(component));
        }
        candidate.entities.push_back(std::move(authored));
    }
    Prefab resolved;
    if (!resolvePrefab(candidate, nullptr, schemas, manifest, resolved, error)) return false;
    output = std::move(candidate);
    return true;
}

bool encodePrefab(const Prefab& prefab, const ComponentSchemas& schemas,
                  const Manifest& manifest, std::string& output, std::string& error) {
    Prefab resolved;
    if (!resolvePrefab(prefab, nullptr, schemas, manifest, resolved, error)) return false;
    Json root = objectValue();
    root.obj["formatVersion"] = numberValue(prefab.formatVersion);
    root.obj["id"] = stringValue(prefab.id);
    root.obj["entities"] = arrayValue();
    for (const auto& member : prefab.entities) {
        Json json = objectValue();
        json.obj["id"] = stringValue(member.id);
        json.obj["parent"] = member.parent.empty() ? Json{} : stringValue(member.parent);
        json.obj["components"] = arrayValue();
        for (const auto& component : member.components)
            json.obj["components"].arr.push_back(componentJson(component));
        root.obj["entities"].arr.push_back(std::move(json));
    }
    return writeDocument(root, output, error);
}

bool decodeVariant(const std::string& json, const Prefab& base,
                   const ComponentSchemas& schemas, const Manifest& manifest,
                   PrefabVariant& output, std::string& error) {
    Json root;
    if (!parseDocument(json, root, error)) return false;
    PrefabVariant candidate;
    if (!exactFields(root, {"formatVersion", "id", "basePrefabId", "overrides"}) ||
        !integerVersion(root.at("formatVersion"), candidate.formatVersion) ||
        !root.at("id").isString() || !root.at("basePrefabId").isString() ||
        !root.at("overrides").isArray() || root.at("overrides").arr.size() > maxOverrides)
        return fail(error, "Invalid prefab variant document");
    candidate.id = root.at("id").str;
    candidate.basePrefabId = root.at("basePrefabId").str;
    for (const auto& change : root.at("overrides").arr) {
        if (!exactFields(change, {"entityId", "componentType", "fieldId", "value"}) ||
            !change.at("entityId").isString() || !change.at("componentType").isString() ||
            !change.at("fieldId").isString())
            return fail(error, "Invalid prefab override document");
        candidate.overrides.push_back({change.at("entityId").str, change.at("componentType").str,
                                      change.at("fieldId").str, change.at("value")});
    }
    Prefab resolved;
    if (!resolvePrefab(base, &candidate, schemas, manifest, resolved, error)) return false;
    output = std::move(candidate);
    return true;
}

bool encodeVariant(const PrefabVariant& variant, const Prefab& base,
                   const ComponentSchemas& schemas, const Manifest& manifest,
                   std::string& output, std::string& error) {
    Prefab resolved;
    if (!resolvePrefab(base, &variant, schemas, manifest, resolved, error)) return false;
    Json root = objectValue();
    root.obj["formatVersion"] = numberValue(variant.formatVersion);
    root.obj["id"] = stringValue(variant.id);
    root.obj["basePrefabId"] = stringValue(variant.basePrefabId);
    root.obj["overrides"] = arrayValue();
    for (const auto& change : variant.overrides) {
        Json json = objectValue();
        json.obj["entityId"] = stringValue(change.entityId);
        json.obj["componentType"] = stringValue(change.componentType);
        json.obj["fieldId"] = stringValue(change.fieldId);
        json.obj["value"] = change.value;
        root.obj["overrides"].arr.push_back(std::move(json));
    }
    return writeDocument(root, output, error);
}

bool instantiatePrefab(const Prefab& base, const PrefabVariant* variant,
                       const ComponentSchemas& schemas, const Manifest& manifest,
                       entity::Registry& registry, PrefabInstance& output,
                       std::string& error) {
    error.clear();
    if (!registry.canEditStructure()) return fail(error, "Cannot instantiate prefab during ECS query");
    Prefab resolved;
    if (!resolvePrefab(base, variant, schemas, manifest, resolved, error)) return false;
    for (const auto& member : resolved.entities)
        for (const auto& component : member.components)
            if (!schemas.factory(component.type))
                return fail(error, "Missing native component adapter: " + component.type);
    // Reserve all tracking before creating entities so every created handle
    // is recorded immediately and can be reverted even on an exception.
    std::vector<entity::Entity> created;
    created.reserve(resolved.entities.size());
    PrefabInstance candidate;
    auto rollback = [&]() noexcept {
        for (auto iterator = created.rbegin(); iterator != created.rend(); ++iterator)
            registry.destroy(*iterator);
    };
    try {
        for (const auto& member : resolved.entities) {
            const auto handle = registry.create();
            if (!registry.alive(handle)) {
                rollback();
                return fail(error, "Cannot create prefab entity: " + member.id);
            }
            created.push_back(handle);
            candidate.emplace(member.id, handle);
            for (const auto& component : member.components) {
                if (!(*schemas.factory(component.type))(registry, handle, component.fields, error)) {
                    rollback();
                    if (error.empty()) error = "Native adapter failed: " + component.type;
                    return false;
                }
            }
        }
    } catch (const std::exception& exception) {
        rollback();
        return fail(error, std::string("Prefab instantiation failed: ") + exception.what());
    } catch (...) {
        rollback();
        return fail(error, "Prefab instantiation failed");
    }
    error.clear();
    output = std::move(candidate);
    return true;
}

} // namespace fuhgame::project
