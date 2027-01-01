#pragma once

/// @file narrative_facts.hpp
/// @brief Run-owned typed narrative data, independent of gameplay/ECS owners.
///
/// The store accepts only explicitly declared addresses in the reserved
/// narrative namespace. Queries cannot mutate it. The trusted owner API is
/// the target of the validated Action owner adapter (QE-05B), not a script interface.

#include <fuhgame/runtime/world_query.hpp>

namespace fuhgame::runtime {

struct NarrativeFactWrite {
    FactAddress address;
    std::optional<fuhglgraphics::io::Json> value; ///< nullopt explicitly unsets
};

class NarrativeFacts {
public:
    static constexpr std::size_t maxWrites = 256;

    /// Configure an entire schema and manifest asset set transactionally.
    /// On success defaults become the fresh run's values.
    bool configure(const std::vector<project::NarrativeFactDefinition>& definitions,
                   const std::set<std::string>& assetIds, std::string& error);
    bool empty() const noexcept { return defaults_.empty(); }
    std::size_t size() const noexcept { return defaults_.size(); }
    /// Fresh run: discard overrides, keep declarations and initial values.
    void resetRun() noexcept { overrides_.clear(); }
    /// Invalid address, unknown declaration and declared-but-unset are distinct.
    FactResult read(const FactAddress& address) const;
    /// Unique type/scope descriptors for the configured declarations.
    const std::vector<FactDescriptor>& descriptors() const noexcept { return descriptors_; }
    /// Trusted owner transaction between ticks. All addresses must exist and
    /// be distinct. Type/asset validation precedes publication of any write.
    bool apply(const std::vector<NarrativeFactWrite>& writes, std::string& error);

    /// Versioned deterministic data-only snapshot, not a save-file format.
    /// Restore requires the same exact declared addresses/types, validates all
    /// entries and replaces only current values. File I/O/migration: QE-10.
    fuhglgraphics::io::Json snapshot() const;
    bool restore(const fuhglgraphics::io::Json& snapshot, std::string& error);
    /// As restore, but for a changed project: known facts take their saved
    /// value, new ones their default, and removed ones are counted.
    bool fit(const fuhglgraphics::io::Json& snapshot, std::size_t& gone, std::string& error);

private:
    using Values = std::map<FactAddress, std::optional<fuhglgraphics::io::Json>, project::FactAddressLess>;
    Values defaults_, overrides_;
    std::vector<FactDescriptor> descriptors_;
    std::set<std::string> assets_;
    const std::optional<fuhglgraphics::io::Json>& current(const Values::value_type& definition) const;
};

/// Add a read-only provider view; borrows the owner until the view is discarded.
/// The existing query facade is unchanged if any descriptor collides.
bool addNarrativeWorldQueries(WorldQueries& queries, const NarrativeFacts& owner, std::string& error);

} // namespace fuhgame::runtime
