#pragma once

#include <fuhgame/project/level.hpp>
#include <fuhgame/project/scene_prefab.hpp>

namespace fuhgame::project {

/// The anchor owns the placement transform; the native prefab retains its
/// own local transform underneath it. Neither is copied into an ECS TRS.
/// Effective authored fields of a linked module (never live ECS state).
struct NativeFieldInfo {
    std::string entityId, componentType;
    FieldSchema schema;
    fuhglgraphics::io::Json value;
    bool overridden = false;
};

struct LevelPlacementInstance {
    entity::Entity anchor;
    PrefabInstance entities;
    std::vector<NativeFieldInfo> nativeFields;
    int meshDetail = 100; ///< LevelPlacement::meshDetail, used by bakeLevelPeriodProps()
};

struct LevelInstance {
    entity::Entity root;
    std::map<std::string, LevelPlacementInstance> placements;
};

/// Resolve the level, read and validate the referenced prefab/variant JSON
/// documents, then materialize under the existing scene parent. The asset
/// database follows instantiateScenePrefab's prepared-cache contract.
/// Each new anchor and prefab node has a SceneBinding. Failure removes only
/// the new subtree and entities and preserves output. On success, destroy
/// the returned root entity and synchronize bindings to unload the level.
/// Call on the scene thread outside registry queries; trusted adapters
/// and generators must honor their contracts.
bool instantiateLevel(const LevelDocument& level, const Manifest& manifest,
    const LevelGenerators& generators, const ComponentSchemas& schemas,
    const std::filesystem::path& projectRoot,
    const fuhglgraphics::assets::AssetDatabase& database,
    const SceneComponentFactories& sceneFactories, entity::SceneBindings& bindings,
    fuhglgraphics::scene::Node& parent, LevelInstance& output, std::string& error);

} // namespace fuhgame::project
