#pragma once

/// @file quest_graph.hpp
/// @brief Versioned, renderer-independent M5 quest graph documents (QE-02A/B).
/// Definitions are data, not running instances or native callbacks.
/// The GL-free runtime executes the built-in flow described here.

#include <fuhgame/project/manifest.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace fuhgame::project {

/// The first set of flow pins is control-only; value ports come in later slices.
enum class QuestPortKind { Control };
struct QuestPortDescriptor {
    std::string id;
    QuestPortKind kind = QuestPortKind::Control;
    bool required = true;
};

/// Read-only authoring/validation metadata, shared by loader and future editor.
enum class QuestNodeFieldKind { BooleanDeclaration, PositiveTicks };
struct QuestNodeFieldDescriptor {
    std::string id;
    QuestNodeFieldKind kind;
};

struct QuestNodeDescriptor {
    std::string kind;
    std::vector<QuestPortDescriptor> inputs, outputs;
    std::vector<QuestNodeFieldDescriptor> fields;
};

/// Stable built-in IDs, not user-facing localized names. Null for unknown kinds.
const QuestNodeDescriptor* questNodeDescriptor(std::string_view kind);
const std::vector<QuestNodeDescriptor>& questNodeDescriptors();

/// Mirrors the existing component schema scalar conventions without tying a
/// graph declaration to an ECS component factory. AssetId is an explicit
/// reference to a registered manifest asset, never a path or entity handle.
enum class QuestValueKind { Boolean, Integer, Number, String, AssetId };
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
};

/// Validate schema, unique IDs, types, declared ports, entry/exit, reachability
/// and asset defaults if a project ID set is supplied. No output is modified.
bool validateQuestGraph(const QuestGraph& graph, std::string& error,
                        const std::set<std::string>* assetIds = nullptr);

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
                      QuestCatalog& output, std::string& error);

} // namespace fuhgame::project
