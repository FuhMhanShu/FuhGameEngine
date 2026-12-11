#pragma once

#include <fuhgame/entity/scene_binding.hpp>
#include <fuhgame/project/prefab.hpp>
#include <fuhglgraphics/assets/asset_database.hpp>

namespace fuhgame::project {

/// One imported asset, resolved from the project's logical ID via its
/// manifest path. The graphics database retains ownership of its cache.
struct ImportedPrefabAsset {
    fuhglgraphics::assets::AssetRecord record;
    std::vector<unsigned char> bytes;
};
using PrefabAssets = std::map<std::string, ImportedPrefabAsset>;

/// Trusted native scene adapter for a component. It receives the validated
/// fields (including defaults and overrides) and imported assets. It may
/// only configure its supplied, unpublished scene node; it must not change
/// its parent, children, the registry or other nodes. Do not retain references
/// to the transient fields/assets. GPU uploads, if any, are caller-provided.
using SceneComponentFactory = std::function<bool(fuhglgraphics::scene::Node&,
    const fuhglgraphics::io::Json&, const PrefabAssets&, std::string&)>;
using SceneComponentFactories = std::map<std::string, SceneComponentFactory>;

/// Materialize a prefab in the caller's existing graphics scene and ECS.
/// The supplied graphics database must already be opened, scanned and
/// imported for this project root, and must not be changed concurrently.
/// Only referenced assets are loaded; missing/failed imports or invalid
/// paths fail before any runtime mutation. No scan or import is triggered.
/// The scene parent and adapter must outlive the operation; run on the scene
/// thread outside a registry query. On failure, the new subtree and entities
/// are rolled back and output remains unchanged (trusted adapter contract).
bool instantiateScenePrefab(const Prefab& base, const PrefabVariant* variant,
    const ComponentSchemas& schemas, const Manifest& manifest,
    const std::filesystem::path& projectRoot,
    const fuhglgraphics::assets::AssetDatabase& database,
    const SceneComponentFactories& sceneFactories,
    entity::SceneBindings& bindings, fuhglgraphics::scene::Node& parent,
    PrefabInstance& output, std::string& error);

/// Register a reusable v1 scene.transform component. The graphics Node is
/// the sole owner of its transform. Its ECS adapter intentionally stores no
/// duplicate transform; the SceneBinding is the runtime access point.
/// Fields: translation, rotation-degrees (XYZ local Euler), scale.
bool registerSceneTransform(ComponentSchemas& schemas,
                            SceneComponentFactories& sceneFactories,
                            std::string& error);

} // namespace fuhgame::project
