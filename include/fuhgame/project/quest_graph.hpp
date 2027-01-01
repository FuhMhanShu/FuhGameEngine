#pragma once

/// @file quest_graph.hpp
/// @brief Versioned, renderer-independent M5 quest graph documents (QE-02A/B).
/// Definitions are data, not running instances or native callbacks.
/// The GL-free runtime executes the built-in flow described here.

#include <fuhgame/project/manifest.hpp>
#include <fuhgame/project/condition_schema.hpp>
#include <fuhgame/project/action_schema.hpp>
#include <fuhgame/project/quest_event.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace fuhgame::project {

/// The first set of flow pins is control-only; value ports come in later slices.
enum class QuestPortKind { Control };
struct QuestPortDescriptor {
    std::string id;
    QuestPortKind kind = QuestPortKind::Control;
    bool required = true;
};

/// Read-only authoring/validation metadata, shared by loader and future editor.
enum class QuestNodeFieldKind { BooleanDeclaration, PositiveTicks, ConditionDocument, ActionInvocation, Config };
struct QuestNodeFieldDescriptor {
    std::string id;
    QuestNodeFieldKind kind;
};

struct QuestNodeDescriptor {
    std::string kind;
    std::vector<QuestPortDescriptor> inputs, outputs;
    std::vector<QuestNodeFieldDescriptor> fields;
    /// Config list whose IDs are further output ports ("options", "branches").
    std::string dynamicOutputs{};
};
struct QuestNode;
/// Actual output ports of one node: built-in, optional and per option/branch.
std::vector<QuestPortDescriptor> questNodeOutputs(const QuestNode& node);
/// True if a visit always ends the work of this tick, so a cycle may pass here.
bool questNodeSuspends(const QuestNode& node);

/// Stable built-in IDs, not user-facing localized names. Null for unknown kinds.
const QuestNodeDescriptor* questNodeDescriptor(std::string_view kind);
const std::vector<QuestNodeDescriptor>& questNodeDescriptors();

/// Stable, versioned reference to a trusted native flow descriptor. The
/// built-in kind remains explicit in the document (ports and fields are
/// inherited unchanged); the reference must match a selected descriptor.
struct QuestExtensionReference {
    std::string id;
    int version = 1;
};

struct QuestExtensionDescriptor {
    std::string id;   ///< native.<module>.<node>, immutable ID
    int version = 1; ///< increment for any incompatible contract change
    std::string kind; ///< objective, branch or wait-ticks in this slice
};

/// Instance-owned registry, never a global plugin registry. Contains data
/// only; no callbacks or paths. The selected NativeModuleCatalog composes it.
class QuestNodeRegistry {
public:
    QuestNodeRegistry(); ///< includes the immutable engine action schemas
    static constexpr std::size_t maxDescriptors = 256;
    bool add(QuestExtensionDescriptor descriptor, std::string& error);
    const QuestExtensionDescriptor* find(const std::string& id) const noexcept;
    const std::map<std::string, QuestExtensionDescriptor>& descriptors() const noexcept { return descriptors_; }
    /// Selected native predicate metadata, never executable callbacks.
    bool addPredicate(ConditionPredicateDescriptor descriptor, std::string& error) {
        return conditionSchemas_.add(std::move(descriptor), error);
    }
    const ConditionPredicateSchemas& conditionSchemas() const noexcept { return conditionSchemas_; }
    /// Selected native action metadata; never executable callbacks.
    bool addAction(ActionDescriptor descriptor, std::string& error) {
        return actionSchemas_.add(std::move(descriptor), error);
    }
    const ActionSchemas& actionSchemas() const noexcept { return actionSchemas_; }
    /// Engine events are built in; selected modules add theirs.
    bool addEvent(QuestEventDescriptor descriptor, std::string& error) {
        return eventSchemas_.add(std::move(descriptor), error);
    }
    const QuestEventSchemas& eventSchemas() const noexcept { return eventSchemas_; }
    /// Names of native decision strategies (native.<module>.<strategy>).
    bool addStrategy(const std::string& id, std::string& error);
    const std::set<std::string>& strategies() const noexcept { return strategies_; }
private:
    ActionSchemas actionSchemas_;
    QuestEventSchemas eventSchemas_;
    std::set<std::string> strategies_;
    std::map<std::string, QuestExtensionDescriptor> descriptors_;
    ConditionPredicateSchemas conditionSchemas_;
};

/// Validate a typed value; if assetIds is supplied, resolve asset references.
bool validQuestValue(const fuhglgraphics::io::Json& value, QuestValueKind kind,
                     const std::set<std::string>* assetIds = nullptr);

struct QuestValueDeclaration {
    std::string id;
    QuestValueKind kind = QuestValueKind::String;
    /// Parameters without defaults require a caller binding; locals require one.
    std::optional<fuhglgraphics::io::Json> defaultValue;
};

struct QuestNode {
    std::string id, kind;
    std::string variable{}; ///< branch: ID of a boolean parameter or local
    std::uint32_t ticks = 0; ///< wait-ticks: positive fixed ticks
    std::optional<QuestExtensionReference> extension{}; ///< optional registered specialization
    std::optional<fuhglgraphics::io::Json> condition{}; ///< guard: embedded ConditionDocument v1
    std::optional<ActionInvocation> action{}; ///< action: exact capability version and literal scalar arguments
    std::optional<fuhglgraphics::io::Json> bindings{}; ///< action: further arguments, see QuestValueSource
    std::optional<fuhglgraphics::io::Json> config{}; ///< settings of the kinds in quest_config.hpp
};
struct QuestEndpoint {
    std::string node, port;
};
struct QuestEdge {
    std::string id;
    QuestEndpoint from, to;
};

/// Order in the arrays is authored order; IDs, not indices, identify elements.
/// Exactly one entry; cycles must contain a suspending node.
struct QuestGraph {
    static constexpr int currentFormatVersion = 1;
    static constexpr std::size_t maxDocumentBytes = 256 * 1024;
    static constexpr std::size_t maxNodes = 256, maxEdges = 512, maxDeclarations = 64;
    static constexpr std::uint32_t maxWaitTicks = 1000000;
    int formatVersion = currentFormatVersion;
    std::string id;
    int revision = 1; ///< positive content revision, separate from schema version
    std::vector<QuestNode> nodes;
    std::vector<QuestEdge> edges;
    std::vector<QuestValueDeclaration> parameters, locals;
    std::vector<fuhglgraphics::io::Json> triggers{}; ///< optional starts, see QuestTrigger
    std::vector<QuestEventDescriptor> events{};      ///< contracts of the project.* events this graph uses
    /// Places in the graph view by node ID. Not part of the fingerprint: moving
    /// a node never makes a save game an old version.
    std::map<std::string, std::pair<double, double>> layout{};
};

/// Validate schema, unique IDs, types, declared ports, entry/exit, reachability
/// and asset defaults if a project ID set is supplied. No output is modified.
bool validateQuestGraph(const QuestGraph& graph, std::string& error,
                        const std::set<std::string>* assetIds = nullptr);

/// Resolve all authored extension requirements against the selected host.
/// Context-free graph decode/encode only validate structure; project loading
/// and runtime configuration also require this check, including version/kind.
bool validateQuestExtensions(const QuestGraph& graph, const QuestNodeRegistry& registry, std::string& error,
                             const std::set<std::string>* assetIds = nullptr);

/// Checks across graphs: subquests exist and do not contain themselves, their
/// parameters are bound, and project events have one contract.
bool validateQuestCatalog(const std::map<std::string, QuestGraph>& catalog, std::string& error);

/// Strict JSON: rejects unknown/duplicate members, unsupported versions and
/// invalid graph data. Failed decode/encode leaves output unchanged.
bool decodeQuestGraph(const std::string& text, QuestGraph& output, std::string& error);
bool encodeQuestGraph(const QuestGraph& graph, std::string& output, std::string& error);

/// Stable non-cryptographic fingerprint of valid semantic data (including
/// revision, types and bindings). Independent of authored array order and
/// formatting; used to reject changed definitions during snapshot restore.
bool questGraphFingerprint(const QuestGraph& graph, std::string& output, std::string& error);

bool isQuestPath(std::string_view path) noexcept;

/// Immutable-by-convention source catalog; no runtime starts or editor writes.
/// A graph's stable ID must match its manifest asset ID. The optional project
/// must have a game document if any quest assets exist. All reads are bounded
/// and use the normal project path validation. Failed load leaves output intact.
using QuestCatalog = std::map<std::string, QuestGraph>;
inline constexpr std::size_t maxQuestAssets = 128;
inline constexpr std::size_t maxQuestCatalogBytes = 8 * 1024 * 1024;
bool loadQuestCatalog(const std::filesystem::path& root, const Manifest& manifest,
                      QuestCatalog& output, std::string& error,
                      const QuestNodeRegistry& registry = {});

} // namespace fuhgame::project
