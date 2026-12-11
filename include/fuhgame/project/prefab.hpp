#pragma once

#include <fuhgame/project/component_schema.hpp>
#include <fuhgame/project/manifest.hpp>

namespace fuhgame::project {

/// Authored component values. Defaults are resolved only for an instance and
/// are not silently written back into the authored prefab.
struct ComponentDocument {
    std::string type;
    int version = 1;
    fuhglgraphics::io::Json fields;
};

struct PrefabEntity {
    std::string id;
    std::string parent; // empty for the single root
    std::vector<ComponentDocument> components;
};

struct Prefab {
    static constexpr int currentFormatVersion = 1;
    int formatVersion = currentFormatVersion;
    std::string id;
    std::vector<PrefabEntity> entities;
};

/// One variant / instance field override. The base is immutable, including
/// its structural hierarchy, component types and versions.
struct FieldOverride {
    std::string entityId;
    std::string componentType;
    std::string fieldId;
    fuhglgraphics::io::Json value;
};

struct PrefabVariant {
    int formatVersion = Prefab::currentFormatVersion;
    std::string id;
    std::string basePrefabId;
    std::vector<FieldOverride> overrides;
};

/// Resolve authored data, hierarchy, defaults and optional variant overrides.
/// Reject missing/unknown IDs, cycles, duplicate fields and incompatible
/// types/versions. Asset references must exist in the manifest (no file I/O).
/// On failure output remains unchanged.
bool resolvePrefab(const Prefab& base, const PrefabVariant* variant,
                   const ComponentSchemas& schemas, const Manifest& manifest,
                   Prefab& output, std::string& error);

/// Strict, versioned JSON roundtrip. Validate against the same schemas and
/// manifest used by instantiation. Preserve authored (not default-filled) data.
bool decodePrefab(const std::string& json, const ComponentSchemas& schemas,
                  const Manifest& manifest, Prefab& output, std::string& error);
bool encodePrefab(const Prefab& prefab, const ComponentSchemas& schemas,
                  const Manifest& manifest, std::string& output, std::string& error);
bool decodeVariant(const std::string& json, const Prefab& base,
                   const ComponentSchemas& schemas, const Manifest& manifest,
                   PrefabVariant& output, std::string& error);
bool encodeVariant(const PrefabVariant& variant, const Prefab& base,
                   const ComponentSchemas& schemas, const Manifest& manifest,
                   std::string& output, std::string& error);

/// Maps stable authored local IDs to freshly allocated ECS handles. The
/// hierarchy stays in the document for native-only instances. The separate
/// instantiateScenePrefab adapter adds actual nodes and SceneBindings,
/// avoiding a second runtime scene graph.
using PrefabInstance = std::map<std::string, entity::Entity>;

/// Instantiate through explicitly registered native component adapters.
/// Validate before modifying the registry; roll back newly created entities
/// on failure. Cannot run during Registry::each. Existing entities and output
/// are preserved, assuming adapters honor the ComponentFactory contract.
bool instantiatePrefab(const Prefab& base, const PrefabVariant* variant,
                       const ComponentSchemas& schemas, const Manifest& manifest,
                       entity::Registry& registry, PrefabInstance& output,
                       std::string& error);

} // namespace fuhgame::project
