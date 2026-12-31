#pragma once

/// @file condition_native_adapter.hpp
/// @brief Select trusted registered predicate bindings from the same
/// manifest-selected native catalog used by Player and PlaySession.

#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/runtime/condition.hpp>

namespace fuhgame::runtime {

/// Atomic composition, no predicate execution. SDK hosts and the future
/// quest guards use this path; the data-only codec sees only schemas().
inline bool buildConditionRegistry(const project::NativeModuleCatalog& modules,
    const project::Manifest& manifest, ConditionRegistry& output, std::string& error) {
    std::vector<project::NativeConditionPredicate> selected;
    if (!modules.conditionPredicates(manifest, selected, error)) return false;
    ConditionRegistry candidate;
    for (auto& predicate : selected)
        if (!candidate.add(std::move(predicate.descriptor), std::move(predicate.callback), error)) return false;
    output = std::move(candidate);
    return true;
}

} // namespace fuhgame::runtime
