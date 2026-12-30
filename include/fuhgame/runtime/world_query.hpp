#pragma once

/// @file world_query.hpp
/// @brief Read-only typed world facts (QE-03A). No storage of gameplay values,
/// graphics, scheduling or mutation. Providers borrow their respective owner.

#include <fuhgame/project/world_fact.hpp>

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

// Backward-compatible SDK names from QE-03A. The shared data contract now
// lives in project so NativeModuleCatalog need not depend on runtime.
using project::FactScopeKind;
using project::FactScope;
using project::FactAddress;
using project::FactStatus;
using project::FactResult;
using project::FactDescriptor;
using project::validFactAddress;
using FactReader = std::function<FactResult(const FactAddress&)>;

class WorldQueries {
public:
    static constexpr std::size_t maxProviders = project::maxWorldFactProviders;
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
