#pragma once

/// @file entity_world_query.hpp
/// @brief Resolve stable authored entity references against the current ECS
/// materialization, without owning component data or serializing ECS handles.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/runtime/world_query.hpp>

namespace fuhgame::runtime {

/// Lookup in the owner's existing placement/prefab map. Do not retain or
/// copy live component pointers. Empty means the authored ID is unknown in
/// this materialization; a stale handle is deliberately different.
using PlacedEntityLookup = std::function<std::optional<entity::Entity>(
    const std::string& placementId, const std::string& entityId)>;

struct EntityResolution {
    FactStatus status = FactStatus::Unknown;
    std::optional<entity::Entity> handle; ///< transient, present only for Value
};
using EntityFactReader = std::function<FactResult(
    const entity::Registry&, entity::Entity, const FactAddress&)>;

/// Borrowed, single-threaded view of one materialized level. The registry and
/// lookup owner must outlive the resolver and any registered queries.
/// A captured root generation guards against reuse of the level instance
/// after unload; retire all views before destroying the registry itself.
class EntityFactResolver {
public:
    /// knownLevels contains document IDs (not paths); root must be live.
    static std::optional<EntityFactResolver> create(const entity::Registry& registry, entity::Entity root,
        std::string activeLevel, std::set<std::string> knownLevels, PlacedEntityLookup lookup, std::string& error);

    /// Resolve only in a consistent, fully materialized world. For a known
    /// but inactive level, Unloaded refers to the level; no claim is made
    /// that its requested placement/entity actually exists.
    EntityResolution resolve(const FactScope& scope) const;
    /// Reject accidentally composing views from independent level registries.
    bool matches(const entity::Registry& registry, const std::string& activeLevel,
                 const std::set<std::string>& knownLevels) const {
        return registry_ == &registry && registry.alive(root_) && activeLevel_ == activeLevel && knownLevels_ == knownLevels;
    }

    /// Register a typed entity-scoped reader. It runs only for a live,
    /// resolved target, with a const registry. Core value validation still
    /// belongs to WorldQueries. The captured resolver borrows the same owner.
    bool add(WorldQueries& queries, FactDescriptor descriptor, EntityFactReader reader, std::string& error) const;

    /// ecs.exists / Entity / self: true if live, otherwise the resolution
    /// status (not false). No component data is copied.
    bool addPresence(WorldQueries& queries, std::string& error) const;
private:
    EntityFactResolver(const entity::Registry& registry, entity::Entity root,
        std::string activeLevel, std::set<std::string> knownLevels, PlacedEntityLookup lookup)
        : registry_(&registry), root_(root), activeLevel_(std::move(activeLevel)),
          knownLevels_(std::move(knownLevels)), lookup_(std::move(lookup)) {}

    const entity::Registry* registry_;
    entity::Entity root_;
    std::string activeLevel_;
    std::set<std::string> knownLevels_;
    PlacedEntityLookup lookup_;
};

} // namespace fuhgame::runtime
