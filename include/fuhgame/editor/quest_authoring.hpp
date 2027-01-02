#pragma once

/// @file quest_authoring.hpp
/// @brief Edits of a quest graph that always end in a complete graph, and a
/// form for every node built from schemas (QE-11/12). GL-free, without files;
/// shared by the graph view, the MCP batch operations and SDK tools.

#include <fuhgame/project/quest_graph.hpp>

namespace fuhgame::editor::quests {

using fuhglgraphics::io::Json;

/// What the selected host offers; filled from QuestNodeRegistry and the project.
struct Palette {
    const project::QuestNodeRegistry* registry = nullptr;
    std::vector<std::pair<std::string, std::string>> assets; ///< manifest ID, path
    std::vector<std::string> levels;
    std::vector<std::string> items; ///< of the game document
    std::map<std::string, std::vector<std::string>> questParameters; ///< of the other quests
    std::map<std::string, std::set<std::string>> texts; ///< language -> keys the game has in it
};

/// A new valid node of this kind with its defaults (and, for a fork, its join
/// in `companion`). IDs are unique in the graph. False: unknown kind, or a
/// kind that needs something the project does not have.
bool makeNode(const Json& graph, const std::string& kind, const Palette& palette, Json& node, Json& companion, std::string& error);

/// Put a node into a connection. Its first output goes on to the old target,
/// so do its others; an end node (complete, fail, cancel) replaces the target.
bool insertNode(Json& graph, const std::string& edge, const std::string& kind, const Palette& palette, std::string& inserted, std::string& error);
/// Take a node out: what led to it goes on where its first output led. A fork
/// goes with its branches and join. Nodes nobody reaches any more go, too.
bool deleteNode(Json& graph, const std::string& id, std::string& error);
/// Replace a node and make its connections fit its ports: surplus ones go,
/// new ports lead where the first one leads.
bool configureNode(Json& graph, const Json& node, std::string& error);
bool connect(Json& graph, const std::string& edge, const std::string& target, std::string& error);

/// Output ports of a node in reading order: ways on first, then timeout and errors.
std::vector<std::string> ports(const Json& node);

/// Positions in units of one node height; authored ones win, the others are
/// laid out from left to right without overlaps. Deterministic.
struct Place { float x = 0.f, y = 0.f; };
std::map<std::string, Place> layout(const Json& graph);

enum class FieldKind { Header, Id, Words, Whole, Real, Switch, Select, Source, Condition };
/// One row of the form. An empty value is a field that is not set.
struct Field {
    std::string path;    ///< e.g. "config.options.1.text"; stable while the form is shown
    std::string label;   ///< German, for the editor
    std::string value;
    FieldKind kind = FieldKind::Words;
    bool required = false;
    bool growable = false, removable = false; ///< add to this list / take out this entry
    std::vector<std::string> choices;         ///< of Select, suggestions otherwise
};
/// The form of a node; for the start node also the values, events and
/// automatic starts of the quest itself.
std::vector<Field> form(const Json& graph, const std::string& node, const Palette& palette);
/// Set one field from text. A value source is written 3, true, "words",
/// parameter:id, local:id, event:field or fact:ns|query|scope|id|level|placement|owner|subject.
bool setField(Json& graph, const std::string& node, const std::string& path, const std::string& value, const Palette& palette, std::string& error);
bool addEntry(Json& graph, const std::string& node, const std::string& path, const Palette& palette, std::string& error);
bool removeEntry(Json& graph, const std::string& node, const std::string& path, std::string& error);

std::string sourceText(const Json& source);
bool parseSource(const std::string& text, Json& source);

/// Findings that do not stop a quest but are probably mistakes (QE-14).
struct Warning { std::string node, text; };
/// `texts` (see Palette): also names text keys that a language lacks.
std::vector<Warning> review(const project::QuestGraph& graph, const std::map<std::string, std::set<std::string>>& texts = {});
/// The keys of texts/<language>.json and texts/<language>/*.json of a game folder.
std::map<std::string, std::set<std::string>> textKeys(const std::filesystem::path& game);

} // namespace fuhgame::editor::quests
