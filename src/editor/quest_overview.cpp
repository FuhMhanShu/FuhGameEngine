#include <fuhgame/editor/quest_overview.hpp>
#include "../project/document_validation.hpp"

#include <algorithm>
#include <functional>
#include <tuple>

namespace fuhgame::editor::quests {
using namespace project;
using namespace project::detail;
namespace {

/// Calls `visit` for every fact address anywhere in a definition.
void facts(const Json& value, const std::function<void(const Json&)>& visit) {
    for (const auto& [name, child] : value.obj) {
        if (name == "fact" && child.isObject()) visit(child);
        facts(child, visit);
    }
    for (const auto& child : value.arr) facts(child, visit);
}
std::string literalOf(const Json& filter, const char* name) { return filter.at(name).at("literal").str; }

/// Every place where a quest listens: its starts and its wait-event nodes.
void listeners(const Json& quest, const std::function<void(const Json&)>& visit) {
    for (const auto& trigger : quest.at("triggers").arr) if (trigger.contains("event")) visit(trigger);
    for (const auto& node : quest.at("nodes").arr) if (node.at("kind").str == "wait-event") visit(node.at("config"));
}

/// The value an action changes: kind, owning level and name. Empty: none that a quest can read.
struct Value {
    std::string kind, level, id;
    bool operator<(const Value& o) const { return std::tie(kind, level, id) < std::tie(o.kind, o.level, o.id); }
};
Value changed(const Json& action) {
    const auto& name = action.at("id").str;
    const auto& arguments = action.at("arguments");
    const auto starts = [&](const char* prefix) { return name.rfind(prefix, 0) == 0; };
    Value value{starts("engine.legacy.variable.") ? "variable" : starts("engine.legacy.item.") ? "item" : starts("engine.legacy.timer.") ? "timer" : "",
                arguments.at("scope").str == "level" ? arguments.at("level").str : "", arguments.at("id").str};
    return value.kind.empty() || value.id.empty() ? Value{} : value;
}
Value read(const Json& fact) {
    if (fact.at("namespace").str != "legacy") return {};
    const auto& query = fact.at("query").str;
    const auto& scope = fact.at("scope");
    return {query.rfind("timer-", 0) == 0 ? "timer" : query, scope.at("kind").str == "level" ? scope.at("level").str : "", fact.at("subject").str};
}
std::string valueName(const Value& value) {
    return std::string(value.kind == "item" ? "Gegenstand " : value.kind == "timer" ? "Uhr " : "Wert ") + value.id + (value.level.empty() ? "" : " in " + value.level);
}

std::string eventWords(const std::string& id) {
    static const std::pair<const char*, const char*> names[] = {
        {"engine.item.used", "ein Gegenstand benutzt wird"}, {"engine.level.entered", "ein Level betreten wird"},
        {"engine.npc.touched", "eine Figur berührt wird"}, {"engine.quest.finished", "eine Quest endet"},
        {"engine.zone.entered", "eine Zone betreten wird"}, {"engine.zone.left", "eine Zone verlassen wird"},
        {"engine.zone.used", "an einer Zone E gedrückt wird"}};
    for (const auto& [event, words] : names) if (id == event) return words;
    return id + " gemeldet wird";
}

/// Nodes are JSON, connections "from.port>to".
bool build(const std::string& id, const std::string& nodes, std::initializer_list<const char*> ways, Json& graph, std::string& error) {
    Json list;
    if (!fuhglgraphics::io::parseJson(nodes, list, &error)) return false;
    graph = objectValue();
    graph.obj = {{"formatVersion", numberValue(1)}, {"id", stringValue(id)}, {"revision", numberValue(1)}, {"nodes", std::move(list)}, {"edges", arrayValue()}};
    for (const std::string way : ways) {
        const auto dot = way.find('.'), arrow = way.find('>');
        auto edge = objectValue(), from = objectValue(), to = objectValue();
        from.obj = {{"node", stringValue(way.substr(0, dot))}, {"port", stringValue(way.substr(dot + 1, arrow - dot - 1))}};
        to.obj = {{"node", stringValue(way.substr(arrow + 1))}, {"port", stringValue("in")}};
        edge.obj = {{"id", stringValue(way.substr(0, dot) + "-" + way.substr(dot + 1, arrow - dot - 1))}, {"from", std::move(from)}, {"to", std::move(to)}};
        graph.obj["edges"].arr.push_back(std::move(edge));
    }
    return true;
}
std::string quoted(const std::string& text) { return fuhglgraphics::io::writeJson(stringValue(text), 0); }
bool field(Json& graph, const std::string& node, const std::string& path, const std::string& value, const Palette& palette, std::string& error) {
    return setField(graph, node, path, value, palette, error);
}
} // namespace

std::vector<Rule> rules(const Definitions& quests) {
    std::vector<Rule> out;
    for (const auto& [id, quest] : quests) for (const auto& trigger : quest.at("triggers").arr) {
        std::string text = trigger.contains("event") ? "Wenn " + eventWords(trigger.at("event").at("id").str) : std::string("Sobald eine Bedingung gilt");
        std::string only;
        for (const auto& [name, source] : trigger.at("where").obj) only += (only.empty() ? "" : ", ") + name + " = " + (source.at("literal").isString() ? source.at("literal").str : sourceText(source));
        if (!only.empty()) text += " (" + only + ")";
        if (trigger.contains("event") && trigger.contains("condition")) text += " und eine Bedingung gilt";
        text += ": " + id;
        const bool once = !trigger.contains("once") || trigger.at("once").boolean;
        text += once ? ", einmal" : ", immer wieder";
        if (!once && trigger.contains("cooldownTicks")) text += ", Pause " + std::to_string(int(trigger.at("cooldownTicks").number)) + " Ticks";
        out.push_back({id, trigger.at("id").str, std::move(text)});
    }
    return out;
}

const char* linkName(LinkKind kind) noexcept {
    switch (kind) {
    case LinkKind::Subquest: return "subquest";
    case LinkKind::Event: return "event";
    case LinkKind::Ending: return "ending";
    case LinkKind::State: return "state";
    case LinkKind::Value: return "value";
    }
    return "";
}

std::vector<Link> links(const Definitions& quests) {
    std::vector<Link> out;
    const auto add = [&](const std::string& from, const std::string& to, const std::string& via, LinkKind kind) {
        const Link link{from, to, via, kind};
        if (from != to && quests.count(from) && quests.count(to) && std::find(out.begin(), out.end(), link) == out.end()) out.push_back(link);
    };
    std::map<std::string, std::set<std::string>> publishers; // event -> quests
    std::map<Value, std::set<std::string>> writers;
    for (const auto& [id, quest] : quests) for (const auto& node : quest.at("nodes").arr) {
        const auto& kind = node.at("kind").str;
        const auto& config = node.at("config");
        if (kind == "emit-event") publishers[config.at("event").at("id").str].insert(id);
        if (kind == "schedule" && config.contains("emit")) publishers[config.at("emit").at("event").at("id").str].insert(id);
        for (const auto* action : {kind == "action" ? &node.at("action") : nullptr, kind == "schedule" ? config.find("action") : nullptr})
            if (action) if (const auto value = changed(*action); !value.kind.empty()) writers[value].insert(id);
        if (kind == "subquest") add(id, config.at("quest").str, node.at("id").str, LinkKind::Subquest);
    }
    for (const auto& [id, quest] : quests) {
        const auto& reader = id;
        listeners(quest, [&](const Json& listener) {
            const auto& event = listener.at("event").at("id").str;
            for (const auto& from : publishers[event]) add(from, reader, event, LinkKind::Event);
            if (event == "engine.quest.finished")
                if (const auto other = literalOf(listener.at("where"), "quest"); !other.empty()) {
                    const auto outcome = literalOf(listener.at("where"), "outcome");
                    add(other, reader, outcome.empty() ? "finished" : outcome, LinkKind::Ending);
                }
        });
        facts(quest, [&](const Json& fact) {
            if (fact.at("namespace").str == "quest") add(fact.at("subject").str, reader, fact.at("query").str, LinkKind::State);
            const auto value = read(fact);
            if (const auto found = writers.find(value); found != writers.end()) for (const auto& from : found->second) add(from, reader, valueName(value), LinkKind::Value);
        });
    }
    std::sort(out.begin(), out.end(), [](const Link& a, const Link& b) { return std::tie(a.from, a.to, a.kind, a.via) < std::tie(b.from, b.to, b.kind, b.via); });
    return out;
}

std::vector<std::string> unstarted(const Definitions& quests) {
    std::set<std::string> started;
    for (const auto& link : links(quests)) if (link.kind == LinkKind::Subquest) started.insert(link.to);
    std::vector<std::string> out;
    for (const auto& [id, quest] : quests) if (quest.at("triggers").arr.empty() && !started.count(id)) out.push_back(id);
    return out;
}

Json picture(const Definitions& quests) {
    auto graph = objectValue();
    graph.obj = {{"id", stringValue("quest-overview")}, {"nodes", arrayValue()}, {"edges", arrayValue()}};
    std::map<std::string, std::set<std::string>> targets;
    const auto alone = unstarted(quests);
    for (const auto& link : links(quests)) targets[link.from].insert(link.to);
    for (const auto& [id, quest] : quests) {
        auto node = objectValue(), ports = arrayValue();
        for (const auto& to : targets[id]) {
            ports.arr.push_back(stringValue(to));
            auto edge = objectValue(), from = objectValue(), end = objectValue();
            from.obj = {{"node", stringValue(id)}, {"port", stringValue(to)}};
            end.obj = {{"node", stringValue(to)}, {"port", stringValue("in")}};
            edge.obj = {{"id", stringValue(id + ">" + to)}, {"from", std::move(from)}, {"to", std::move(end)}};
            graph.obj["edges"].arr.push_back(std::move(edge));
        }
        const auto starts = quest.at("triggers").size();
        node.obj = {{"id", stringValue(id)}, {"kind", stringValue("quest")}, {"ports", std::move(ports)},
                    {"note", stringValue(starts ? "startet von selbst" : std::find(alone.begin(), alone.end(), id) != alone.end() ? "nichts startet sie" : "in einer anderen Quest")}};
        graph.obj["nodes"].arr.push_back(std::move(node));
    }
    return graph;
}

std::map<std::string, Place> pictureLayout(const Json& picture) {
    // Columns by the longest way from a quest nothing leads to, without going round a cycle.
    std::map<std::string, std::vector<std::string>> next;
    std::map<std::string, std::size_t> incoming, column, ways;
    for (const auto& node : picture.at("nodes").arr) incoming[node.at("id").str] = 0, ways[node.at("id").str] = node.at("ports").size();
    for (const auto& edge : picture.at("edges").arr) next[edge.at("from").at("node").str].push_back(edge.at("to").at("node").str), ++incoming[edge.at("to").at("node").str];
    std::set<std::string> open, done;
    const std::function<void(const std::string&, std::size_t)> visit = [&](const std::string& id, std::size_t at) {
        if (open.count(id) || (done.count(id) && column[id] >= at)) return;
        column[id] = std::max(column[id], at);
        open.insert(id);
        for (const auto& to : next[id]) visit(to, column[id] + 1);
        open.erase(id);
        done.insert(id);
    };
    for (const auto& [id, count] : incoming) if (count == 0) visit(id, 0);
    for (const auto& [id, count] : incoming) { (void)count; if (!done.count(id)) visit(id, 0); } // only in a circle
    std::map<std::string, Place> places;
    std::map<std::size_t, float> bottom;
    for (const auto& [id, at] : column) {
        places[id] = {float(at) * 5.4f, bottom[at]};
        bottom[at] += 1.5f + 0.42f * float(std::max<std::size_t>(1, ways[id]));
    }
    return places;
}

const std::vector<Template>& templates() {
    static const std::vector<Template> list{
        {"empty", "Leere Quest", "Nur Anfang und Ende."},
        {"talk", "Gespräch mit Entscheidung", "Jemand fragt, der Spieler sagt ja oder nein."},
        {"bring", "Etwas bringen", "Ein Gegenstand wird verlangt und abgegeben. Nimmt den ersten Gegenstand des Spiels."},
        {"visit", "Einen Ort aufsuchen", "Eine Zone betreten, bevor die Zeit um ist. Trag danach die Zone ein."},
        {"later", "Folge nach einer Weile", "Auf eine Antwort folgt später noch etwas."},
        {"sequel", "Fortsetzung", "Startet von selbst, sobald eine andere Quest geschafft ist."},
    };
    return list;
}

bool fromTemplate(const std::string& choice, const std::string& id, const Palette& palette, const Definitions& quests, Json& graph, std::string& error) {
    Json made;
    if (choice.rfind("quest:", 0) == 0) {
        const auto found = quests.find(choice.substr(6));
        if (found == quests.end()) return fail(error, "Unknown quest: " + choice.substr(6));
        made = found->second;
        made.obj["id"] = stringValue(id);
        made.obj["revision"] = numberValue(1);
        made.obj.erase("triggers"); // two quests at once would be a surprise
        // Journal entries are shared by the whole game: the copy needs its own.
        for (auto& node : made.obj["nodes"].arr)
            if (node.at("kind").str == "journal") node.obj["config"].obj["entry"] = stringValue(id + "." + node.at("config").at("entry").str);
    } else if (choice == "empty") {
        if (!build(id, R"([{"id":"start","kind":"start"},{"id":"complete","kind":"complete"}])", {"start.next>complete"}, made, error)) return false;
        made.obj["edges"].arr.front().obj["id"] = stringValue("next"); // as ever
    } else if (choice == "talk") {
        if (!build(id, R"([{"id":"start","kind":"start"},
            {"id":"ask","kind":"choice","config":{"strategy":"player","text":"Hilfst du mir?","options":[{"id":"yes","text":"Ja, gern."},{"id":"no","text":"Nein, keine Zeit."}]}},
            {"id":"thanks","kind":"line","config":{"text":"Danke! Das vergesse ich dir nicht."}},
            {"id":"pity","kind":"line","config":{"text":"Schade. Dann frage ich jemand anderen."}},
            {"id":"done","kind":"complete"},{"id":"declined","kind":"fail"}])",
            {"start.next>ask", "ask.yes>thanks", "ask.no>pity", "thanks.next>done", "pity.next>declined"}, made, error)) return false;
    } else if (choice == "bring") {
        if (palette.items.empty()) return fail(error, "The game has no items yet (game.json): add one first");
        const auto item = quoted(palette.items.front()), entry = quoted(id);
        if (!build(id, R"([{"id":"start","kind":"start"},
            {"id":"goal","kind":"journal","config":{"entry":)" + entry + R"(,"state":"active","title":"Etwas bringen","text":"Besorge, was verlangt wird, und gib es ab."}},
            {"id":"ask","kind":"choice","config":{"strategy":"player","text":"Hast du es dabei?","options":[
                {"id":"give","text":"Ja, hier ist es.","condition":{"formatVersion":1,"root":{"kind":"compare","type":"integer","operator":"ge",
                    "left":{"fact":{"namespace":"legacy","query":"item","scope":{"kind":"game","id":"","level":"","placement":"","owner":""},"subject":)" + item + R"(}},"right":{"literal":1}}}},
                {"id":"later","text":"Noch nicht."}]}},
            {"id":"look","kind":"wait-time","config":{"seconds":30}},
            {"id":"take","kind":"action","action":{"id":"engine.legacy.item.take","version":1,"arguments":{"id":)" + item + R"(,"value":1}}},
            {"id":"over","kind":"journal","config":{"entry":)" + entry + R"(,"state":"done"}},
            {"id":"thanks","kind":"line","config":{"text":"Genau das habe ich gebraucht. Danke!"}},
            {"id":"done","kind":"complete"},{"id":"failed","kind":"fail"}])",
            {"start.next>goal", "goal.next>ask", "ask.give>take", "ask.later>look", "look.next>ask", "take.applied>over", "take.rejected>ask", "take.error>failed", "over.next>thanks", "thanks.next>done"}, made, error)) return false;
    } else if (choice == "visit") {
        const auto entry = quoted(id);
        if (!build(id, R"([{"id":"start","kind":"start"},
            {"id":"goal","kind":"journal","config":{"entry":)" + entry + R"(,"state":"active","title":"Einen Ort aufsuchen","text":"Geh hin, bevor die Zeit um ist."}},
            {"id":"arrive","kind":"wait-event","config":{"event":{"id":"engine.zone.entered","version":1},"timeoutTicks":18000}},
            {"id":"over","kind":"journal","config":{"entry":)" + entry + R"(,"state":"done"}},
            {"id":"late","kind":"journal","config":{"entry":)" + entry + R"(,"state":"failed"}},
            {"id":"done","kind":"complete"},{"id":"failed","kind":"fail"}])",
            {"start.next>goal", "goal.next>arrive", "arrive.event>over", "arrive.timeout>late", "over.next>done", "late.next>failed"}, made, error)) return false;
    } else if (choice == "later") {
        if (!build(id, R"([{"id":"start","kind":"start"},
            {"id":"ask","kind":"choice","config":{"strategy":"player","text":"Was machst du?","options":[{"id":"help","text":"Helfen"},{"id":"leave","text":"Weitergehen"}]}},
            {"id":"wait-help","kind":"wait-time","config":{"seconds":60}},{"id":"wait-leave","kind":"wait-time","config":{"seconds":60}},
            {"id":"good","kind":"line","config":{"text":"Deine Hilfe hat sich herumgesprochen."}},
            {"id":"bad","kind":"line","config":{"text":"Man erzählt sich, dass du einfach weitergegangen bist."}},
            {"id":"done","kind":"complete"}])",
            {"start.next>ask", "ask.help>wait-help", "ask.leave>wait-leave", "wait-help.next>good", "wait-leave.next>bad", "good.next>done", "bad.next>done"}, made, error)) return false;
    } else if (choice == "sequel") {
        const auto other = std::find_if(quests.begin(), quests.end(), [&](const auto& quest) { return quest.first != id; });
        if (other == quests.end()) return fail(error, "A sequel needs another quest it follows");
        if (!build(id, R"([{"id":"start","kind":"start"},{"id":"news","kind":"line","config":{"text":"Gut gemacht. Und jetzt geht es weiter."}},{"id":"done","kind":"complete"}])",
                   {"start.next>news", "news.next>done"}, made, error)) return false;
        Json trigger;
        if (!fuhglgraphics::io::parseJson(R"({"id":"after","event":{"id":"engine.quest.finished","version":1},"where":{"quest":{"literal":)" + quoted(other->first) +
                                          R"(},"outcome":{"literal":"completed"}}})", trigger, &error)) return false;
        made.obj["triggers"] = arrayValue();
        made.obj["triggers"].arr.push_back(std::move(trigger));
    } else return fail(error, "Unknown quest template: " + choice);
    graph = std::move(made);
    error.clear();
    return true;
}

bool fromRule(const std::string& id, const std::string& event, const std::string& action, bool once, const Palette& palette, Json& graph, std::string& error) {
    Json made;
    std::string node;
    if (!fromTemplate("empty", id, palette, {}, made, error)) return false;
    if (!action.empty() && (!insertNode(made, "next", "action", palette, node, error) || !field(made, node, "action.id", action, palette, error))) return false;
    if (!addEntry(made, "start", "quest.triggers", palette, error) || !field(made, "start", "quest.triggers.0.event.id", event, palette, error) ||
        (!once && !field(made, "start", "quest.triggers.0.once", "false", palette, error))) return false;
    graph = std::move(made);
    error.clear();
    return true;
}

} // namespace fuhgame::editor::quests
