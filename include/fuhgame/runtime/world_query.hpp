#pragma once

/// @file world_query.hpp
/// @brief Read-only typed world facts (QE-03A). No storage of gameplay values,
/// graphics, scheduling or mutation. Providers borrow their respective owner.

#include <fuhgame/project/quest_graph.hpp>

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace fuhgame::runtime {

/// Scopes never implicitly fall back to another scope. Entity addresses carry
/// the stable level, placement and prefab entity IDs, not an ECS handle.
enum class FactScopeKind { Game, Level, Region, Faction, Quest, Instance, Entity };
struct FactScope {
    FactScopeKind kind = FactScopeKind::Game;
    std::string id;        ///< empty for Game; stable scope ID otherwise
    std::string level;     ///< Entity only: owning level ID
    std::string placement; ///< Entity only: owning placement ID
};

/// Namespace + query select a registered typed contract; subject selects the
/// fact inside that contract (e.g. legacy / variable / game / health).
struct FactAddress {
    std::string nameSpace, query;
    FactScope scope;
    std::string subject;
};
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

/// Reuses the existing QuestValueKind and scalar validation rules. Descriptors
/// are keyed by namespace, query and scope; same names in distinct scopes
/// remain separate. No implicit conversions or provider fallback.
struct FactDescriptor {
    std::string nameSpace, query;
    FactScopeKind scope = FactScopeKind::Game;
    project::QuestValueKind type = project::QuestValueKind::String;
};
using FactReader = std::function<FactResult(const FactAddress&)>;

class WorldQueries {
public:
    static constexpr std::size_t maxProviders = 256;
    /// Optional manifest asset set, copied for lifetime safety. An AssetId
    /// value requires that catalog; without it the result is ProviderError.
    explicit WorldQueries(std::optional<std::set<std::string>> assets = std::nullopt)
        : assets_(std::move(assets)) {}
    /// Register one descriptor and its read-only callback. Failures never
    /// replace an existing provider. Registry belongs to one host context.
    bool add(FactDescriptor descriptor, FactReader reader, std::string& error);
    const FactDescriptor* describe(const FactAddress& address) const;
    std::vector<FactDescriptor> descriptors() const;
    /// Validate the address and the provider result. No exception or invalid
    /// value from a callback becomes a fact. Read only on the owning thread
    /// at a consistent tick boundary, not while the world is being rebuilt.
    FactResult read(const FactAddress& address) const;
private:
    using Key = std::tuple<std::string, std::string, FactScopeKind>;
    struct Entry { FactDescriptor descriptor; FactReader reader; };
    std::map<Key, Entry> entries_;
    std::optional<std::set<std::string>> assets_;
};

} // namespace fuhgame::runtime
