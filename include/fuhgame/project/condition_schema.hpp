#pragma once

/// @file condition_schema.hpp
/// @brief Data-only scalar and native predicate metadata shared by quest loading and conditions.

#include <cstddef>
#include <map>
#include <string>

namespace fuhgame::project {

/// Mirrors the existing component schema scalar conventions without tying a
/// graph declaration to an ECS component factory. AssetId is an explicit
/// reference to a registered manifest asset, never a path or entity handle.
enum class QuestValueKind { Boolean, Integer, Number, String, AssetId };
/// Immutable metadata for trusted registered predicates, selected by exact
/// ID and version. All named scalar parameters are required; no implicit
/// defaults or arbitrary provider reads are permitted.
struct ConditionPredicateDescriptor {
    std::string id;
    int version = 1;
    std::map<std::string, QuestValueKind> parameters;
};
class ConditionPredicateSchemas {
public:
    static constexpr std::size_t maxDescriptors = 128, maxParameters = 16;
    bool add(ConditionPredicateDescriptor descriptor, std::string& error);
    const ConditionPredicateDescriptor* find(const std::string& id) const noexcept;
    const std::map<std::string, ConditionPredicateDescriptor>& descriptors() const noexcept { return descriptors_; }
private:
    std::map<std::string, ConditionPredicateDescriptor> descriptors_;
};

} // namespace fuhgame::project
