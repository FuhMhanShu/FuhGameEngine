#pragma once

/// @file quest_overview.hpp
/// @brief The quests of a game as a whole (QE-12): what starts by itself,
/// which quest sets off or needs which, and templates for new ones. GL-free,
/// without files; shared by the editor page, MCP and SDK tools.

#include <fuhgame/editor/quest_authoring.hpp>

namespace fuhgame::editor::quests {

/// Quest ID -> definition, with unsaved changes if the caller wants them seen.
using Definitions = std::map<std::string, Json>;

/// One automatic start, in words.
struct Rule { std::string quest, id, text; };
std::vector<Rule> rules(const Definitions& quests);

enum class LinkKind {
    Subquest, ///< `from` runs `to` as a part of itself
    Event,    ///< `from` publishes a project event that `to` starts on or waits for
    Ending,   ///< `to` starts on or waits for the end of `from`
    State,    ///< `to` asks whether `from` runs or how it ended
    Value     ///< `from` changes a variable, item or timer that `to` reads
};
struct Link {
    std::string from, to, via; ///< via: event, value or state, for people
    LinkKind kind = LinkKind::Subquest;
    bool operator==(const Link& o) const noexcept { return from == o.from && to == o.to && via == o.via && kind == o.kind; }
};
/// Ordered and without duplicates; what a quest does to itself is left out.
/// Found in the documents: values changed by level rules or game modules are not in them.
std::vector<Link> links(const Definitions& quests);
const char* linkName(LinkKind kind) noexcept;
/// Quests nothing starts: no automatic start and no other quest. The game module may still do it.
std::vector<std::string> unstarted(const Definitions& quests);
/// The overview in the shape of a quest graph, for the same view: nodes of the
/// kind "quest" with a note and their ways out, named after the quests they lead to.
Json picture(const Definitions& quests);
std::map<std::string, Place> pictureLayout(const Json& picture);

/// A starting point for a new quest. Texts are examples in plain words.
struct Template { std::string id, name, description; };
const std::vector<Template>& templates();
/// A complete, valid quest. `choice` is one of templates() or "quest:<id>" for
/// a copy of another quest of the game (without its automatic starts).
bool fromTemplate(const std::string& choice, const std::string& id, const Palette& palette, const Definitions& quests, Json& graph, std::string& error);
/// "When <event>, then <action>" as a quest of its own. Empty action: start only.
bool fromRule(const std::string& id, const std::string& event, const std::string& action, bool once, const Palette& palette, Json& graph, std::string& error);

} // namespace fuhgame::editor::quests
