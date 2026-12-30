#pragma once

/// @file level_entity_query.hpp
/// @brief Bridge from the existing LevelInstance placement/prefab identity
/// map to the GL-free entity query resolver. No secondary entity map.

#include <fuhgame/project/level_scene.hpp>
#include <fuhgame/runtime/entity_world_query.hpp>

namespace fuhgame::runtime {

/// The LevelInstance and registry must outlive every query registered through
/// this view. The resolver captures the current root handle by value, so
/// destroying that root makes the old view Unloaded even when the map is
/// subsequently reused. No call is permitted during materialization.
inline std::optional<EntityFactResolver> levelEntityResolver(const entity::Registry& registry,
    const project::LevelInstance& level, const std::string& activeLevel,
    const std::set<std::string>& knownLevels, std::string& error) {
    return EntityFactResolver::create(registry, level.root, activeLevel, knownLevels,
        [&level, root = level.root](const std::string& placementId, const std::string& entityId) -> std::optional<entity::Entity> {
            // Never read a replacement materialization through an old view.
            if (level.root != root) return std::nullopt;
            const auto placement = level.placements.find(placementId);
            if (placement == level.placements.end()) return std::nullopt;
            const auto member = placement->second.entities.find(entityId);
            if (member == placement->second.entities.end()) return std::nullopt;
            return member->second;
        }, error);
}

} // namespace fuhgame::runtime
