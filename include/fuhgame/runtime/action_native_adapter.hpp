#pragma once

/// @file action_native_adapter.hpp
/// @brief Compose selected native actions and the narrative owner adapter.
/// This is the shared SDK binding boundary; the automatic QuestHost/Player
/// invocation path will follow with the action node and fixed-tick contract.
#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/runtime/action.hpp>
#include <fuhgame/runtime/action_legacy_adapter.hpp>
#include <fuhgame/runtime/action_host_adapter.hpp>
#include <fuhgame/runtime/narrative_facts.hpp>

namespace fuhgame::runtime {

/// Borrow the currently materialized level registry for one synchronous
/// invocation, or nullptr during travel/unload. Called on dispatch only,
/// never cached. The host must keep its resolver and narrative owner alive
/// for the lifetime of the resulting registry/dispatcher.
using ActiveActionRegistry = std::function<entity::Registry*()>;

/// Add all ten versioned, typed narrative Set/Unset capabilities to the
/// existing registry, transactionally. No writes occur during registration.
/// The owner must have been configured with the run's approved declarations.
bool addNarrativeActions(ActionRegistry& registry, NarrativeFacts& owner, std::string& error);

/// Select the manifest's native action bindings and built-ins, then publish
/// one complete registry. A selected native action requires an ECS resolver.
/// An absent legacy resolver leaves state capabilities discoverable but their
/// dispatch is explicitly Rejected; no stale level is captured.
/// Callbacks receive only resolved scalar arguments and the current registry;
/// no global state, files, raw handles in arguments or implicit host calls.
bool buildActionRegistry(const project::NativeModuleCatalog& modules, const project::Manifest& manifest,
                         NarrativeFacts& owner, const ActiveActionRegistry& activeRegistry,
                         ActionRegistry& output, std::string& error,
                         const ActiveLegacyLogic& activeLogic = {}, const ActiveHostRequests& activeHost = {});

} // namespace fuhgame::runtime
