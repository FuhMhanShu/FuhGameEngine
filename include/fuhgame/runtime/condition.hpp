#pragma once

/// @file condition.hpp
/// @brief Pure evaluation of a validated condition tree (QE-04A).

#include <fuhgame/project/condition.hpp>
#include <fuhgame/runtime/world_query.hpp>

namespace fuhgame::runtime {

/// Indeterminate is a normal missing-data state; Error is a diagnostic.
/// Only True authorizes a decision. Never coerce Indeterminate/Error to False.
enum class ConditionTruth { True, False, Indeterminate, Error };
struct ConditionResult {
    ConditionTruth truth = ConditionTruth::Error;
    std::optional<FactAddress> address{};
    std::optional<FactStatus> status{};
    std::string message{};
};

/// Optional type lookup for a custom SDK reader. WorldQueries supplies it
/// automatically, allowing Number vs Integer and String vs AssetId checks.
/// A plain reader can only check the declared type against the returned value.
using ConditionTypeLookup = std::function<std::optional<project::QuestValueKind>(const FactAddress&)>;

/// Trusted pure function: resolved typed scalar inputs only, no registry,
/// query or action handle. It must not access mutable external world state.
using ConditionPredicateCallback = std::function<bool(const std::map<std::string, fuhglgraphics::io::Json>&)>;
class ConditionRegistry {
public:
    bool add(project::ConditionPredicateDescriptor descriptor, ConditionPredicateCallback callback, std::string& error);
    const project::ConditionPredicateSchemas& schemas() const noexcept { return schemas_; }
    const ConditionPredicateCallback* find(const std::string& id) const noexcept;
private:
    project::ConditionPredicateSchemas schemas_;
    std::map<std::string, ConditionPredicateCallback> callbacks_;
};

class ConditionPlan {
public:
    /// Validate and privately copy; a failure retains the previous plan.
    bool configure(const project::Condition& condition, std::string& error,
                   std::optional<std::set<std::string>> assetIds = std::nullopt,
                   const ConditionRegistry& predicates = {});
    const std::vector<FactAddress>& dependencies() const noexcept { return dependencies_; }
    /// Ordered, short-circuit evaluation. Each visited exact address is read
    /// at most once per evaluation; no value cache survives the call.
    /// Reader and type lookup must be read-only and stable throughout a call.
    ConditionResult evaluate(const FactReader& reader, const ConditionTypeLookup& typeLookup = {}) const;
    ConditionResult evaluate(const WorldQueries& queries) const;
private:
    std::optional<project::Condition> condition_;
    std::optional<std::set<std::string>> assets_;
    std::vector<FactAddress> dependencies_;
    ConditionRegistry predicates_;
};

} // namespace fuhgame::runtime
