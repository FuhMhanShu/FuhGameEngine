#pragma once

/// @file action_schema.hpp
/// @brief Data-only contracts for resolved quest/world commands (QE-05A).
/// No callbacks, game state, GL, filesystem access or implicit conversions.
#include <fuhgame/project/condition_schema.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <set>
#include <vector>

namespace fuhgame::project {

/// Exact versioned capability and its required named scalar inputs.
/// engine.<action> is reserved for engine adapters; native.<module>.<action>
/// is reserved for trusted game adapters. No executable code in a schema.
struct ActionDescriptor {
    std::string id;
    int version = 1;
    std::map<std::string, QuestValueKind> parameters;
};

/// Result data shared by host-owned callbacks and the run dispatcher.
/// Rejected guarantees no mutation; Indeterminate forbids a blind retry.
enum class ActionOutcome { Applied, Rejected, Indeterminate };
struct ActionResult {
    ActionOutcome outcome = ActionOutcome::Indeterminate;
    std::string diagnostic;
};

using ActionArguments = std::map<std::string, fuhglgraphics::io::Json>;

/// A resolved invocation, not an authored expression or a runtime binding.
/// Later graph/host adapters resolve facts and variables before dispatch.
struct ActionInvocation {
    std::string id;
    int version = 1;
    ActionArguments arguments;
};

/// Validate only the bounded scalar invocation shape, without a selected
/// capability or asset catalog. Used by the portable quest graph codec.
bool validateActionStructure(const ActionInvocation& invocation, std::string& error);

/// Strict JSON form {"id","version","arguments"}; structure only, as above.
bool decodeActionInvocation(const fuhglgraphics::io::Json& value, ActionInvocation& output, std::string& error);

class ActionSchemas {
public:
    static constexpr std::size_t maxDescriptors = 128, maxParameters = 16, maxArgumentBytes = 8192;

    /// Duplicate IDs (even different versions) and malformed schemas fail
    /// without changing the catalog. Incompatible contracts need a new version.
    bool add(ActionDescriptor descriptor, std::string& error);
    const ActionDescriptor* find(const std::string& id) const noexcept;
    const std::map<std::string, ActionDescriptor>& descriptors() const noexcept { return descriptors_; }

    /// Require exact ID/version, parameter names, scalar types and existing
    /// asset IDs. No handler or owner is consulted. A missing asset is invalid
    /// even if the set is empty; it is not equivalent to unrestricted access.
    bool validate(const ActionInvocation& invocation, const std::set<std::string>& assetIds,
                  std::string& error) const;

    /// Authoring validation: nullptr defers asset existence to project load.
    bool validateDefinition(const ActionInvocation& invocation, const std::set<std::string>* assetIds,
                            std::string& error) const;

private:
    std::map<std::string, ActionDescriptor> descriptors_;
};

/// Built-in narrative capabilities; the query lane is fixed by the schema,
/// not supplied by an untrusted argument. Shared by discovery and binding.
struct NarrativeActionDescriptor {
    ActionDescriptor action;
    std::string query;
    bool writesValue = false;
};
inline constexpr std::size_t narrativeActionCount = 10;
const std::vector<NarrativeActionDescriptor>& narrativeActionDescriptors();

/// Existing GameLogic state commands. The legacy kind is fixed by the
/// capability, never selected by a user argument.
struct LegacyStateActionDescriptor {
    ActionDescriptor action;
    std::string kind;
};
inline constexpr std::size_t legacyStateActionCount = 6;
/// Host request capabilities are fixed by their descriptor, never by input.
enum class HostRequestKind { LevelLoad, Teleport, EffectStart, EffectStop, SoundPlay, ServoSet, CinematicPlay };
struct HostRequestActionDescriptor {
    ActionDescriptor action;
    HostRequestKind kind;
};
inline constexpr std::size_t hostRequestActionCount = 7;
inline constexpr std::size_t builtinActionCount = narrativeActionCount + legacyStateActionCount + hostRequestActionCount;
const std::vector<HostRequestActionDescriptor>& hostRequestActionDescriptors();
const std::vector<LegacyStateActionDescriptor>& legacyStateActionDescriptors();

} // namespace fuhgame::project
