#pragma once

/// @file world_fact.hpp
/// @brief Data-only world-query contract shared by project module descriptors
/// and runtime providers; no dependency on the runtime or any callback.

#include <fuhgame/project/quest_graph.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <optional>
#include <set>
#include <utility>

namespace fuhgame::project {

/// Scopes never implicitly fall back to another scope. Entity addresses carry
/// the stable level, placement and prefab entity IDs, not an ECS handle.
enum class FactScopeKind { Game, Level, Region, Faction, Quest, Instance, Entity, DynamicEntity, SpawnedNpc };
struct FactScope {
    FactScopeKind kind = FactScopeKind::Game;
    std::string id;        ///< empty for Game; stable scope ID otherwise
    std::string level;     ///< Entity/DynamicEntity/SpawnedNpc: owning level ID
    std::string placement; ///< Entity only: owning placement ID
    std::string owner{};   ///< DynamicEntity only: exact native module ID; id is an incarnation ID
};

/// Namespace + query select a registered typed contract; subject selects the
/// fact inside that contract (e.g. legacy / variable / game / health).
struct FactAddress {
    std::string nameSpace, query;
    FactScope scope;
    std::string subject;
};

/// Structural order shared by module metadata and run observers.
struct FactAddressLess {
    bool operator()(const FactAddress& left, const FactAddress& right) const noexcept;
};
inline constexpr std::size_t maxWorldFactDependencies = 256;

/// Validate the complete stable address without invoking a reader.
bool validFactAddress(const FactAddress& address) noexcept;

/// Non-value states are not interchangeable, and never mean false or zero.
/// Unknown: no such descriptor/subject; Unloaded: known but not materialized;
/// Destroyed: owner explicitly knows the target was destroyed; Unavailable:
/// known but not currently readable; InvalidAddress/ProviderError: diagnostics.
enum class FactStatus { Value, Unknown, Unloaded, Destroyed, Unavailable, InvalidAddress, ProviderError };
struct FactResult {
    FactStatus status = FactStatus::Unknown;
    fuhglgraphics::io::Json value;
    static FactResult known(fuhglgraphics::io::Json value) { return {FactStatus::Value, std::move(value)}; }
    static FactResult missing(FactStatus status = FactStatus::Unknown) { return {status, {}}; }
};

/// Immutable-by-contract change snapshot for one successful world tick.
struct WorldFactChange {
    std::uint64_t tick = 0;
    FactAddress address;
    FactResult previous, current;
};

/// Reuses the existing QuestValueKind and scalar validation rules. Descriptors
/// are keyed by namespace, query and scope; same names in distinct scopes
/// remain separate. No implicit conversions or provider fallback.
struct FactDescriptor {
    std::string nameSpace, query;
    FactScopeKind scope = FactScopeKind::Game;
    QuestValueKind type = project::QuestValueKind::String;
};
/// Five scalar lanes for each of seven stable narrative scopes. This
/// reservation does not reduce the existing native provider budget.
inline constexpr std::size_t maxNarrativeWorldQueries = 35;
inline constexpr std::size_t maxWorldFactProviders = 261 + maxNarrativeWorldQueries;
inline constexpr std::size_t maxNarrativeFacts = 1024;

/// Declarative metadata; the runtime owns only these narrative values.
/// Absence of an initial value means explicitly unset, not false or zero.
struct NarrativeFactDefinition {
    FactAddress address;
    std::optional<fuhglgraphics::io::Json> initial;
};

/// The reserved narrative namespace supports stable game/level/region/faction/
/// quest/instance/authored-entity scopes and five typed query lanes.
/// Dynamic/spawned incarnation lifetime is not a persistence contract yet.
std::optional<QuestValueKind> narrativeFactKind(const FactAddress& address) noexcept;
bool validNarrativeFactDefinition(const NarrativeFactDefinition& definition,
    const std::set<std::string>* assetIds = nullptr);
/// Validate descriptor metadata without activating or executing a provider.
bool validFactDescriptor(const FactDescriptor& descriptor) noexcept;

} // namespace fuhgame::project
