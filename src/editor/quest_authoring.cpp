#include <fuhgame/editor/quest_authoring.hpp>
#include "../project/document_validation.hpp"

#include <fuhgame/project/condition.hpp>
#include <fuhgame/project/quest_config.hpp>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <cmath>
#include <cstdlib>
#include <functional>

namespace fuhgame::editor::quests {
using namespace project;
using namespace project::detail;
namespace {

Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json of(std::initializer_list<std::pair<const std::string, Json>> fields) { auto out = objectValue(); out.obj = fields; return out; }
Json list(std::initializer_list<Json> entries = {}) { auto out = arrayValue(); out.arr = entries; return out; }
Json literal(Json value) { return of({{"literal", std::move(value)}}); }

Json* entry(Json& entries, const std::string& id) {
    for (auto& item : entries.arr) if (item.at("id").str == id) return &item;
    return nullptr;
}
const Json* entry(const Json& entries, const std::string& id) {
    for (const auto& item : entries.arr) if (item.at("id").str == id) return &item;
    return nullptr;
}
std::string unique(const Json& entries, const std::string& wish) {
    if (!entry(entries, wish)) return wish;
    for (std::size_t n = 2;; ++n) if (const auto id = wish + "-" + std::to_string(n); !entry(entries, id)) return id;
}
Json edgeJson(const std::string& id, const std::string& from, const std::string& port, const std::string& to) {
    return of({{"id", stringValue(id)}, {"from", of({{"node", stringValue(from)}, {"port", stringValue(port)}})},
               {"to", of({{"node", stringValue(to)}, {"port", stringValue("in")}})}});
}
bool isEnd(const std::string& kind) { return kind == "complete" || kind == "fail" || kind == "cancel"; }

std::vector<std::string> portsOf(const Json& node) {
    QuestNode parsed{node.at("id").str, node.at("kind").str};
    if (const auto* config = node.find("config")) parsed.config = *config;
    std::vector<std::string> result;
    for (const auto& port : questNodeOutputs(parsed)) result.push_back(port.id);
    // The authored order is the reading order: options and branches first.
    std::stable_partition(result.begin(), result.end(), [](const auto& id) { return id != "timeout" && id != "none" && id != "error"; });
    return result;
}
std::string targetOf(const Json& graph, const std::string& node, const std::string& port) {
    for (const auto& edge : graph.at("edges").arr)
        if (edge.at("from").at("node").str == node && edge.at("from").at("port").str == port) return edge.at("to").at("node").str;
    return {};
}
/// Where a node leads first; empty for an end.
std::string onward(const Json& graph, const Json& node) {
    for (const auto& port : portsOf(node)) if (const auto to = targetOf(graph, node.at("id").str, port); !to.empty()) return to;
    for (const auto& edge : graph.at("edges").arr) if (edge.at("from").at("node").str == node.at("id").str) return edge.at("to").at("node").str;
    return {};
}
void prune(Json& graph) {
    std::set<std::string> reached;
    std::vector<std::string> pending;
    for (const auto& node : graph.at("nodes").arr) if (node.at("kind").str == "start") pending.push_back(node.at("id").str);
    while (!pending.empty()) {
        const auto id = pending.back();
        pending.pop_back();
        if (!reached.insert(id).second) continue;
        for (const auto& edge : graph.at("edges").arr) if (edge.at("from").at("node").str == id) pending.push_back(edge.at("to").at("node").str);
    }
    auto& nodes = graph.obj["nodes"].arr;
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const Json& node) { return !reached.count(node.at("id").str); }), nodes.end());
    auto& edges = graph.obj["edges"].arr;
    edges.erase(std::remove_if(edges.begin(), edges.end(), [&](const Json& edge) { return !reached.count(edge.at("from").at("node").str); }), edges.end());
}
/// Make the connections of a node match its ports.
void fitPorts(Json& graph, const std::string& id, const std::string& fallback) {
    const auto* node = entry(graph.at("nodes"), id);
    if (!node) return;
    const auto wanted = portsOf(*node);
    auto next = onward(graph, *node);
    if (next.empty()) next = fallback;
    auto& edges = graph.obj["edges"].arr;
    edges.erase(std::remove_if(edges.begin(), edges.end(), [&](const Json& edge) {
        return edge.at("from").at("node").str == id && std::find(wanted.begin(), wanted.end(), edge.at("from").at("port").str) == wanted.end();
    }), edges.end());
    for (const auto& port : wanted)
        if (targetOf(graph, id, port).empty()) edges.push_back(edgeJson(unique(graph.at("edges"), id + "-" + port), id, port, next));
}

const char* kindToken(QuestValueKind kind) {
    switch (kind) {
    case QuestValueKind::Boolean: return "boolean";
    case QuestValueKind::Integer: return "integer";
    case QuestValueKind::Number: return "number";
    case QuestValueKind::String: return "string";
    case QuestValueKind::AssetId: return "asset-id";
    }
    return "";
}
Json initial(QuestValueKind kind, const Palette& palette) {
    switch (kind) {
    case QuestValueKind::Boolean: return boolean(false);
    case QuestValueKind::Integer: case QuestValueKind::Number: return numberValue(0);
    case QuestValueKind::AssetId: return stringValue(palette.assets.empty() ? "" : palette.assets.front().first);
    default: return stringValue("");
    }
}
Json always() {
    return of({{"formatVersion", numberValue(1)}, {"root", of({{"kind", stringValue("compare")}, {"type", stringValue("boolean")},
        {"operator", stringValue("eq")}, {"left", literal(boolean(true))}, {"right", literal(boolean(true))}})}});
}

using Contract = std::map<std::string, QuestValueKind>;
struct EventInfo { int version = 1; Contract fields; };
std::map<std::string, EventInfo> eventsOf(const Json& graph, const Palette& palette) {
    std::map<std::string, EventInfo> result;
    if (palette.registry) for (const auto& [id, event] : palette.registry->eventSchemas().descriptors()) result[id] = {event.version, event.fields};
    for (const auto& event : graph.at("events").arr) {
        auto& info = result[event.at("id").str];
        info.version = int(event.at("version").number);
        for (const auto& [name, kind] : event.at("fields").obj)
            for (auto value : {QuestValueKind::Boolean, QuestValueKind::Integer, QuestValueKind::Number, QuestValueKind::String, QuestValueKind::AssetId})
                if (kind.str == kindToken(value)) info.fields[name] = value;
    }
    return result;
}
std::vector<std::string> idsOf(const Json& entries) { std::vector<std::string> out; for (const auto& item : entries.arr) out.push_back(item.at("id").str); return out; }
template<class Map> std::vector<std::string> keysOf(const Map& map) { std::vector<std::string> out; for (const auto& item : map) out.push_back(item.first); return out; }

Json fill(const Contract& fields, const Palette& palette) {
    auto out = objectValue();
    for (const auto& [name, kind] : fields) out.obj[name] = literal(initial(kind, palette));
    return out;
}
Json invocation(const ActionDescriptor& action, const Palette& palette) {
    auto arguments = objectValue();
    for (const auto& [name, kind] : action.parameters) arguments.obj[name] = initial(kind, palette);
    if (arguments.contains("level") && !palette.levels.empty()) arguments.obj["level"] = stringValue(palette.levels.front());
    if (arguments.contains("scope")) arguments.obj["scope"] = stringValue("game"), arguments.obj["level"] = stringValue("");
    return of({{"id", stringValue(action.id)}, {"version", numberValue(action.version)}, {"arguments", std::move(arguments)}});
}
/// Follows "config.options.1.text"; list entries by index.
Json* at(Json& root, const std::string& path, bool create = false) {
    auto* here = &root;
    for (std::size_t from = 0; from <= path.size();) {
        const auto dot = std::min(path.find('.', from), path.size());
        const auto part = path.substr(from, dot - from);
        if (here->isArray()) {
            const auto index = std::size_t(std::strtoul(part.c_str(), nullptr, 10));
            if (index >= here->arr.size()) return nullptr;
            here = &here->arr[index];
        } else {
            if (!here->contains(part)) { if (!create) return nullptr; if (!here->isObject()) *here = objectValue(); here->obj[part]; }
            here = &here->obj[part];
        }
        from = dot + 1;
    }
    return here;
}
std::pair<std::string, std::string> split(const std::string& path) {
    const auto dot = path.rfind('.');
    return dot == std::string::npos ? std::make_pair(std::string{}, path) : std::make_pair(path.substr(0, dot), path.substr(dot + 1));
}
Json* parentOf(Json& root, const std::string& path, std::string& name, bool create) {
    const auto parts = split(path);
    name = parts.second;
    return parts.first.empty() ? &root : at(root, parts.first, create);
}
std::string plain(const Json& value) {
    if (value.isNull()) return {};
    return value.isString() ? value.str : fuhglgraphics::io::writeJson(value, 0);
}
constexpr const char* arguments = "argument."; ///< an action parameter, literal or bound
constexpr const char* quest = "quest.";        ///< path into the graph instead of the node
bool begins(const std::string& text, const std::string& with) { return text.compare(0, with.size(), with) == 0; }
} // namespace

std::vector<std::string> ports(const Json& node) { return portsOf(node); }

std::string sourceText(const Json& source) {
    if (!source.isObject() || source.size() != 1) return {};
    const auto& [kind, value] = *source.obj.begin();
    if (kind == "literal") return fuhglgraphics::io::writeJson(value, 0);
    if (kind != "fact") return kind + ":" + value.str;
    std::string out = "fact:" + value.at("namespace").str + "|" + value.at("query").str;
    for (const auto* name : {"kind", "id", "level", "placement", "owner"}) out += "|" + value.at("scope").at(name).str;
    return out + "|" + value.at("subject").str;
}

bool parseSource(const std::string& text, Json& source) {
    for (const auto* kind : {"parameter", "local", "event"})
        if (begins(text, std::string(kind) + ":")) { source = of({{kind, stringValue(text.substr(std::string(kind).size() + 1))}}); return true; }
    if (begins(text, "fact:")) {
        std::vector<std::string> parts{""};
        for (const char c : text.substr(5)) if (c == '|') parts.emplace_back(); else parts.back() += c;
        if (parts.size() != 8) return false;
        source = of({{"fact", of({{"namespace", stringValue(parts[0])}, {"query", stringValue(parts[1])}, {"subject", stringValue(parts[7])},
            {"scope", of({{"kind", stringValue(parts[2])}, {"id", stringValue(parts[3])}, {"level", stringValue(parts[4])},
                          {"placement", stringValue(parts[5])}, {"owner", stringValue(parts[6])}})}})}});
        return true;
    }
    Json value;
    if (!fuhglgraphics::io::parseJson(text, value) || (!value.isBool() && !value.isNumber() && !value.isString())) value = stringValue(text); // bare words
    source = literal(std::move(value));
    return true;
}

bool makeNode(const Json& graph, const std::string& kind, const Palette& palette, Json& node, Json& companion, std::string& error) {
    if (!questNodeDescriptor(kind) || kind == "start" || kind == "join") return fail(error, "This node cannot be added by itself: " + kind);
    const auto id = unique(graph.at("nodes"), kind);
    auto made = of({{"id", stringValue(id)}, {"kind", stringValue(kind)}});
    Json config;
    if (kind == "wait-ticks") made.obj["ticks"] = numberValue(60);
    else if (kind == "guard") made.obj["condition"] = always();
    else if (kind == "branch") {
        for (const auto* name : {"locals", "parameters"}) for (const auto& value : graph.at(name).arr)
            if (value.at("type").str == "boolean" && !made.contains("variable")) made.obj["variable"] = value.at("id");
        if (!made.contains("variable")) return fail(error, "A branch needs a boolean value: add one at the start node first");
    } else if (kind == "assign") {
        if (graph.at("locals").arr.empty()) return fail(error, "There is no local value to change: add one at the start node first");
        const auto& local = graph.at("locals").arr.front();
        config = of({{"local", local.at("id")}, {"value", literal(local.at("default"))}});
    } else if (kind == "action") {
        const ActionDescriptor* first = palette.registry ? palette.registry->actionSchemas().find("engine.legacy.item.give") : nullptr;
        if (!first) return fail(error, "No action available");
        made.obj["action"] = invocation(*first, palette);
        made.obj["action"].obj["arguments"].obj["value"] = numberValue(1);
    } else if (kind == "wait-time") config = of({{"seconds", numberValue(2)}});
    else if (kind == "wait-event") config = of({{"event", of({{"id", stringValue("engine.zone.entered")}, {"version", numberValue(1)}})}});
    else if (kind == "emit-event" || kind == "schedule") {
        if (graph.at("events").arr.empty()) {
            if (kind == "emit-event") return fail(error, "There is no project event to publish: add one at the start node first");
            const auto* first = palette.registry ? palette.registry->actionSchemas().find("engine.legacy.item.give") : nullptr;
            if (!first) return fail(error, "No action available");
            config = of({{"name", stringValue(id)}, {"seconds", numberValue(10)}, {"action", invocation(*first, palette)}});
            config.obj["action"].obj["arguments"].obj["value"] = numberValue(1);
        } else {
            const auto event = graph.at("events").arr.front().at("id").str;
            const auto info = eventsOf(graph, palette).at(event);
            auto emit = of({{"event", of({{"id", stringValue(event)}, {"version", numberValue(info.version)}})}, {"payload", fill(info.fields, palette)}});
            config = kind == "emit-event" ? emit : of({{"name", stringValue(id)}, {"seconds", numberValue(10)}, {"emit", emit}});
        }
    } else if (kind == "unschedule") config = of({{"name", stringValue("job")}});
    else if (kind == "line") config = of({{"text", stringValue("...")}});
    else if (kind == "choice") config = of({{"strategy", stringValue("player")}, {"text", stringValue("?")},
        {"options", list({of({{"id", stringValue("yes")}, {"text", stringValue("Ja")}}), of({{"id", stringValue("no")}, {"text", stringValue("Nein")}})})}});
    else if (kind == "journal") config = of({{"entry", stringValue(graph.at("id").str)}, {"state", stringValue("active")}, {"title", stringValue("...")}});
    else if (kind == "fork") {
        const auto join = unique(graph.at("nodes"), "join");
        config = of({{"branches", list({stringValue("a"), stringValue("b")})}});
        companion = of({{"id", stringValue(join)}, {"kind", stringValue("join")}, {"config", of({{"fork", stringValue(id)}})}});
    } else if (kind == "subquest") {
        for (const auto& [asset, path] : palette.assets)
            if (isQuestPath(path) && asset != graph.at("id").str && config.isNull()) config = of({{"quest", stringValue(asset)}});
        if (config.isNull()) return fail(error, "The project has no other quest");
    }
    if (!config.isNull()) made.obj["config"] = std::move(config);
    node = std::move(made);
    error.clear();
    return true;
}

bool insertNode(Json& graph, const std::string& edge, const std::string& kind, const Palette& palette, std::string& inserted, std::string& error) {
    Json node, companion;
    if (!entry(graph.at("edges"), edge)) return fail(error, "Unknown quest edge: " + edge);
    if (!makeNode(graph, kind, palette, node, companion, error)) return false;
    auto candidate = graph;
    auto& changed = *entry(candidate.obj["edges"], edge);
    const auto next = changed.at("to").at("node").str, id = node.at("id").str;
    changed.obj["to"].obj["node"] = stringValue(id);
    candidate.obj["nodes"].arr.push_back(std::move(node));
    if (!companion.isNull()) {
        const auto join = companion.at("id").str;
        candidate.obj["nodes"].arr.push_back(std::move(companion));
        fitPorts(candidate, id, join);
        fitPorts(candidate, join, next);
    } else if (isEnd(kind)) prune(candidate);
    else fitPorts(candidate, id, next);
    graph = std::move(candidate);
    inserted = id;
    error.clear();
    return true;
}

bool deleteNode(Json& graph, const std::string& id, std::string& error) {
    const auto* node = entry(graph.at("nodes"), id);
    if (!node) return fail(error, "Unknown quest node: " + id);
    const auto& kind = node->at("kind").str;
    if (kind == "start") return fail(error, "A quest always has its start");
    if (kind == "join") return fail(error, "A join goes with its fork: " + node->at("config").at("fork").str);
    auto next = onward(graph, *node);
    if (kind == "fork") for (const auto& other : graph.at("nodes").arr)
        if (other.at("kind").str == "join" && other.at("config").at("fork").str == id) next = onward(graph, other);
    auto candidate = graph;
    if (isEnd(kind)) { // what ended here ends at another end
        for (const auto& other : graph.at("nodes").arr) if (isEnd(other.at("kind").str) && other.at("id").str != id && next.empty()) next = other.at("id").str;
        if (next.empty()) return fail(error, "A quest needs at least one end");
    }
    if (next == id) return fail(error, "This node only leads to itself");
    auto& edges = candidate.obj["edges"].arr;
    edges.erase(std::remove_if(edges.begin(), edges.end(), [&](const Json& edge) { return edge.at("from").at("node").str == id; }), edges.end());
    for (auto& edge : edges) if (edge.at("to").at("node").str == id) edge.obj["to"].obj["node"] = stringValue(next);
    prune(candidate);
    graph = std::move(candidate);
    error.clear();
    return true;
}

bool configureNode(Json& graph, const Json& node, std::string& error) {
    auto* old = entry(graph.obj["nodes"], node.at("id").str);
    if (!old) return fail(error, "Unknown quest node: " + node.at("id").str);
    *old = node;
    fitPorts(graph, node.at("id").str, {});
    prune(graph);
    error.clear();
    return true;
}

bool connect(Json& graph, const std::string& edge, const std::string& target, std::string& error) {
    auto* changed = entry(graph.obj["edges"], edge);
    const auto* node = entry(graph.at("nodes"), target);
    if (!changed || !node || node->at("kind").str == "start") return fail(error, "This connection is not possible");
    changed->obj["to"] = of({{"node", stringValue(target)}, {"port", stringValue("in")}});
    error.clear();
    return true;
}

std::map<std::string, Place> layout(const Json& graph) {
    // Columns by the longest way from the start without going round a cycle,
    // rows by the average row of what leads there.
    std::map<std::string, std::vector<std::string>> next;
    std::map<std::string, int> column;
    std::string start;
    for (const auto& node : graph.at("nodes").arr) {
        if (node.at("kind").str == "start") start = node.at("id").str;
        for (const auto& port : ports(node)) if (const auto to = targetOf(graph, node.at("id").str, port); !to.empty()) next[node.at("id").str].push_back(to);
    }
    std::set<std::string> open, closed;
    std::vector<std::string> order; // reverse postorder; back edges are left out
    std::set<std::pair<std::string, std::string>> back;
    struct Frame { std::string id; std::size_t child; };
    std::vector<Frame> stack{{start, 0}};
    open.insert(start);
    while (!stack.empty()) {
        auto& frame = stack.back();
        if (frame.child == next[frame.id].size()) { closed.insert(frame.id); open.erase(frame.id); order.push_back(frame.id); stack.pop_back(); continue; }
        const auto child = next[frame.id][frame.child++];
        if (open.count(child)) back.emplace(frame.id, child);
        else if (!closed.count(child)) { open.insert(child); stack.push_back({child, 0}); }
    }
    std::reverse(order.begin(), order.end());
    for (const auto& id : order) for (const auto& to : next[id]) if (!back.count({id, to})) column[to] = std::max(column[to], column[id] + 1);
    std::map<int, std::vector<std::string>> columns;
    for (const auto& id : order) columns[column[id]].push_back(id);
    std::map<std::string, Place> places;
    const auto rows = [&](const std::string& id) { // room for one line per port
        const auto* node = entry(graph.at("nodes"), id);
        return node ? 1.3f + 0.42f * float(std::max<std::size_t>(1, ports(*node).size())) : 2.f;
    };
    for (auto& [index, ids] : columns) {
        std::vector<std::pair<float, std::string>> wish;
        for (const auto& id : ids) {
            float sum = 0.f, count = 0.f;
            for (const auto& [from, targets] : next) for (std::size_t k = 0; k < targets.size(); ++k)
                if (targets[k] == id && places.count(from) && !back.count({from, id})) sum += places.at(from).y + 0.3f * float(k), count += 1.f;
            wish.emplace_back(count > 0.f ? sum / count : 0.f, id);
        }
        std::stable_sort(wish.begin(), wish.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        float bottom = -1e9f;
        for (const auto& [y, id] : wish) {
            const float top = std::max(y, bottom);
            places[id] = {float(index) * 5.4f, top};
            bottom = top + rows(id);
        }
    }
    for (const auto& [id, place] : graph.at("layout").obj) if (places.count(id)) places[id] = {float(place.arr.at(0).number), float(place.arr.at(1).number)};
    return places;
}

std::vector<Field> form(const Json& graph, const std::string& id, const Palette& palette) {
    std::vector<Field> rows;
    const auto* found = entry(graph.at("nodes"), id);
    if (!found) return rows;
    auto node = *found;
    auto whole = graph;
    const auto& kind = found->at("kind").str;
    const auto value = [&](const std::string& path) -> const Json& {
        static const Json none;
        const auto* there = begins(path, quest) ? at(whole, path.substr(6)) : at(node, path);
        return there ? *there : none;
    };
    std::set<std::string> keys;
    for (const auto& language : palette.texts) keys.insert(language.second.begin(), language.second.end());
    const auto add = [&](const std::string& path, const std::string& label, FieldKind type, bool required = false, std::vector<std::string> choices = {}) -> Field& {
        const auto last = path.substr(path.rfind('.') + 1);
        if (type == FieldKind::Words && choices.empty() && (last == "text" || last == "title")) choices.assign(keys.begin(), keys.end());
        rows.push_back({path, label, type == FieldKind::Source ? sourceText(value(path)) : type == FieldKind::Condition ? (value(path).isNull() ? "" : "gesetzt") :
                        type == FieldKind::Header ? std::string{} : plain(value(path)), type, required, false, false, std::move(choices)});
        return rows.back();
    };
    const auto locals = idsOf(graph.at("locals")), parameters = idsOf(graph.at("parameters"));
    std::vector<std::string> suggestions;
    for (const auto& name : parameters) suggestions.push_back("parameter:" + name);
    for (const auto& name : locals) suggestions.push_back("local:" + name);
    const auto events = eventsOf(graph, palette);
    std::vector<std::string> own, questIds, sounds, strategies{"player", "external", "first", "weighted", "utility"};
    for (const auto& event : graph.at("events").arr) own.push_back(event.at("id").str);
    for (const auto& [asset, path] : palette.assets) {
        if (isQuestPath(path) && asset != graph.at("id").str) questIds.push_back(asset);
        if (isSoundPath(path)) sounds.push_back(asset);
    }
    if (palette.registry) strategies.insert(strategies.end(), palette.registry->strategies().begin(), palette.registry->strategies().end());
    /// A map of value sources with known or free names.
    const auto sources = [&](const std::string& path, const std::string& label, const std::vector<std::string>& names, bool free) {
        if (free) add(path, label, FieldKind::Header).growable = true;
        auto all = names;
        if (free) all = keysOf(value(path).obj);
        for (const auto& name : all) add(path + "." + name, free ? "  " + name : label + " " + name, FieldKind::Source, false, suggestions).removable = free;
    };
    const auto action = [&](const std::string& path) {
        add(path + ".id", "Aktion", FieldKind::Select, true, palette.registry ? keysOf(palette.registry->actionSchemas().descriptors()) : std::vector<std::string>{});
        const auto* schema = palette.registry ? palette.registry->actionSchemas().find(value(path + ".id").str) : nullptr;
        const std::string bindings = path == "action" ? "bindings" : "config.bindings";
        if (schema) for (const auto& [name, type] : schema->parameters) {
            auto choices = suggestions;
            if (type == QuestValueKind::AssetId) for (const auto& asset : palette.assets) choices.push_back('"' + asset.first + '"');
            if (name == "level" || name == "destination") for (const auto& level : palette.levels) choices.push_back('"' + level + '"');
            if (name == "scope") choices.insert(choices.end(), {"\"game\"", "\"level\""});
            auto& row = add(arguments + name, "  " + name + " (" + kindToken(type) + ")", FieldKind::Source, true, choices);
            const auto& bound = value(bindings + "." + name);
            row.value = bound.isNull() ? plain(value(path + ".arguments." + name)) : sourceText(bound);
        }
    };
    const auto talk = [&] {
        add("config.speaker", "Sprecher", FieldKind::Id);
        add("config.text", "Text oder Textschlüssel", FieldKind::Words, kind == "line");
        sources("config.arguments", "Platzhalter", {}, true);
    };
    const auto eventRow = [&](const std::string& path, const std::vector<std::string>& choices) -> Contract {
        add(path + ".id", "Ereignis", FieldKind::Select, true, choices);
        const auto event = events.find(value(path + ".id").str);
        return event == events.end() ? Contract{} : event->second.fields;
    };
    add("id", "Name des Knotens", FieldKind::Id, true);
    if (kind == "wait-ticks") add("ticks", "Ticks (60 = 1 Sekunde)", FieldKind::Whole, true);
    else if (kind == "branch") {
        std::vector<std::string> names;
        for (const auto* part : {"parameters", "locals"}) for (const auto& item : graph.at(part).arr) if (item.at("type").str == "boolean") names.push_back(item.at("id").str);
        add("variable", "Wahr oder falsch nach", FieldKind::Select, true, names);
    } else if (kind == "guard") add("condition", "Bedingung", FieldKind::Condition, true);
    else if (kind == "action") action("action");
    else if (kind == "assign") {
        add("config.local", "Variable", FieldKind::Select, true, locals);
        add("config.value", "Wert", FieldKind::Source, true, suggestions);
        add("config.add", "Dazuzählen statt setzen", FieldKind::Switch);
    } else if (kind == "wait-time") add("config.seconds", "Sekunden Spielzeit", FieldKind::Real, true);
    else if (kind == "wait-event") {
        const auto fields = eventRow("config.event", keysOf(events));
        sources("config.where", "Nur wenn", keysOf(fields), false);
        for (const auto& name : locals) add("config.store." + name, "Merken in " + name, FieldKind::Select, false, keysOf(fields));
        add("config.timeoutTicks", "Frist in Ticks", FieldKind::Whole);
    } else if (kind == "emit-event") sources("config.payload", "Feld", keysOf(eventRow("config.event", own)), false);
    else if (kind == "schedule") {
        add("config.name", "Name der Folge", FieldKind::Id, true);
        add("config.seconds", "Nach Sekunden", FieldKind::Real);
        add("config.ticks", "oder nach Ticks", FieldKind::Whole);
        auto& what = add("config.does", "Was geschieht", FieldKind::Select, true, {"action", "emit"});
        what.value = value("config.action").isNull() ? "emit" : "action";
        if (what.value == "action") {
            action("config.action");
            add("config.retries", "Wiederholungen nach Ablehnung", FieldKind::Whole);
            add("config.retryTicks", "Ticks dazwischen", FieldKind::Whole);
        } else sources("config.emit.payload", "Feld", keysOf(eventRow("config.emit.event", own)), false);
        add("config.condition", "Nur wenn dann gilt", FieldKind::Condition);
        add("config.cancelWithQuest", "Endet mit der Quest", FieldKind::Switch);
    } else if (kind == "unschedule") add("config.name", "Name der Folge", FieldKind::Id, true);
    else if (kind == "line") {
        talk();
        add("config.voice", "Stimme", FieldKind::Select, false, sounds);
        add("config.animation", "Animation", FieldKind::Id);
        add("config.ticks", "Von selbst weiter nach Ticks", FieldKind::Whole);
    } else if (kind == "choice") {
        add("config.strategy", "Wer entscheidet", FieldKind::Select, true, strategies);
        talk();
        add("config.options", "Antworten", FieldKind::Header).growable = true;
        const auto& options = value("config.options").arr;
        for (std::size_t i = 0; i < options.size(); ++i) {
            const auto path = "config.options." + std::to_string(i);
            add(path + ".id", std::to_string(i + 1) + ". Name", FieldKind::Id, true).removable = options.size() > 1;
            add(path + ".text", "   Text", FieldKind::Words);
            if (value("config.strategy").str == "weighted") add(path + ".weight", "   Gewicht", FieldKind::Real);
            if (value("config.strategy").str == "utility") add(path + ".utility", "   Nutzen", FieldKind::Source, true, suggestions);
            add(path + ".condition", "   Nur wenn", FieldKind::Condition);
        }
        add("config.timeoutTicks", "Frist in Ticks", FieldKind::Whole);
        std::vector<std::string> names;
        for (const auto& option : options) if (!option.contains("condition")) names.push_back(option.at("id").str);
        if (!value("config.timeoutTicks").isNull()) add("config.fallback", "Nach der Frist gilt", FieldKind::Select, false, names);
    } else if (kind == "journal") {
        add("config.entry", "Eintrag", FieldKind::Id, true);
        add("config.state", "Zustand", FieldKind::Select, true, {"active", "done", "failed", "hidden"});
        add("config.title", "Titel", FieldKind::Words);
        add("config.text", "Text", FieldKind::Words);
        sources("config.arguments", "Platzhalter", {}, true);
    } else if (kind == "fork") {
        add("config.branches", "Zweige", FieldKind::Header).growable = true;
        const auto count = value("config.branches").arr.size();
        for (std::size_t i = 0; i < count; ++i) add("config.branches." + std::to_string(i), "  Zweig " + std::to_string(i + 1), FieldKind::Id, true).removable = count > 2;
    } else if (kind == "join") add("config.count", "Wie viele Zweige (leer: alle)", FieldKind::Whole);
    else if (kind == "subquest") {
        add("config.quest", "Andere Quest", FieldKind::Select, true, questIds);
        const auto other = palette.questParameters.find(value("config.quest").str);
        sources("config.bindings", "Ihr Wert", other == palette.questParameters.end() ? std::vector<std::string>{} : other->second, false);
        add("config.detached", "Nicht auf ihr Ende warten", FieldKind::Switch);
    } else if (kind == "start") {
        const std::vector<std::string> types{"boolean", "integer", "number", "string", "asset-id"};
        for (const auto& [part, label] : {std::pair<std::string, std::string>{"parameters", "Werte von außen"}, {"locals", "Eigene Variablen"}}) {
            add(quest + part, label, FieldKind::Header).growable = true;
            for (std::size_t i = 0; i < graph.at(part).arr.size(); ++i) {
                const auto path = quest + part + "." + std::to_string(i);
                add(path + ".id", "  Name", FieldKind::Id, true).removable = true;
                add(path + ".type", "  Art", FieldKind::Select, true, types);
                add(path + ".default", "  Startwert", FieldKind::Words, part == "locals");
            }
        }
        add(quest + std::string("events"), "Eigene Ereignisse", FieldKind::Header).growable = true;
        for (std::size_t i = 0; i < graph.at("events").arr.size(); ++i) {
            const auto path = quest + std::string("events.") + std::to_string(i);
            add(path + ".id", "  Name", FieldKind::Id, true).removable = true;
            add(path + ".fields", "  Felder", FieldKind::Header).growable = true;
            for (const auto& name : keysOf(graph.at("events").arr[i].at("fields").obj)) add(path + ".fields." + name, "    " + name, FieldKind::Select, true, types).removable = true;
        }
        add(quest + std::string("triggers"), "Startet von selbst", FieldKind::Header).growable = true;
        for (std::size_t i = 0; i < graph.at("triggers").arr.size(); ++i) {
            const auto path = quest + std::string("triggers.") + std::to_string(i);
            add(path + ".id", "  Name", FieldKind::Id, true).removable = true;
            const auto fields = eventRow(path + ".event", keysOf(events));
            sources(path + ".where", "  Nur wenn", keysOf(fields), false);
            add(path + ".condition", "  Nur wenn gilt", FieldKind::Condition);
            auto given = suggestions;
            given.clear();
            for (const auto& name : keysOf(fields)) given.push_back("event:" + name);
            for (const auto& name : parameters) add(path + ".bindings." + name, "  Wert für " + name, FieldKind::Source, false, given);
            add(path + ".once", "  Nur einmal", FieldKind::Switch);
            add(path + ".cooldownTicks", "  Pause in Ticks", FieldKind::Whole);
            add(path + ".maxActive", "  Höchstens gleichzeitig", FieldKind::Whole);
        }
    }
    return rows;
}

bool setField(Json& graph, const std::string& id, const std::string& path, const std::string& text, const Palette& palette, std::string& error) {
    const auto rows = form(graph, id, palette);
    const auto row = std::find_if(rows.begin(), rows.end(), [&](const auto& field) { return field.path == path; });
    if (row == rows.end() || row->kind == FieldKind::Header) return fail(error, "Unknown field: " + path);
    if (text.empty() && row->required) return fail(error, "This field needs a value: " + row->label);
    auto candidate = graph;
    auto& node = *entry(candidate.obj["nodes"], id);
    const bool global = begins(path, quest);
    auto& root = global ? candidate : node;
    const auto inside = global ? path.substr(6) : path;
    Json value;
    switch (row->kind) {
    case FieldKind::Source: if (!text.empty() && !parseSource(text, value)) return fail(error, "Not a value: " + text); break;
    case FieldKind::Whole: case FieldKind::Real:
        if (!text.empty() && (!fuhglgraphics::io::parseJson(text, value) || !value.isNumber())) return fail(error, "Not a number: " + text);
        break;
    case FieldKind::Switch: if (text == "true") value = boolean(true); break; // false is the same as not set
    case FieldKind::Condition: if (!text.empty()) value = always(); break;    // edited in the condition editor
    default: if (!text.empty()) value = stringValue(text);
    }
    if (path == "id") { // the name is used by edges, joins and the layout
        if (!validId(text) || (text != id && entry(candidate.at("nodes"), text))) return fail(error, "This name is taken or invalid: " + text);
        for (auto& edge : candidate.obj["edges"].arr) for (const auto* end : {"from", "to"})
            if (edge.at(end).at("node").str == id) edge.obj[end].obj["node"] = value;
        for (auto& other : candidate.obj["nodes"].arr)
            if (other.at("kind").str == "join" && other.at("config").at("fork").str == id) other.obj["config"].obj["fork"] = value;
        if (auto* place = at(candidate, "layout"); place && place->contains(id)) { place->obj[text] = place->at(id); place->obj.erase(id); }
        node.obj["id"] = value;
        graph = std::move(candidate);
        error.clear();
        return true;
    }
    const auto events = eventsOf(graph, palette);
    const auto newAction = [&](Json& holder, const std::string& name) {
        const auto* schema = palette.registry ? palette.registry->actionSchemas().find(name) : nullptr;
        if (!schema) return fail(error, "Unknown action: " + name);
        auto made = invocation(*schema, palette);
        for (auto& [parameter, argument] : made.obj["arguments"].obj) // keep what still fits
            if (const auto old = holder.at("action").at("arguments").at(parameter); old.type == argument.type) argument = old;
        holder.obj["action"] = std::move(made);
        return true;
    };
    std::string name;
    if (begins(path, arguments)) {
        auto& holder = node.at("kind").str == "action" ? node : node.obj["config"];
        name = path.substr(9);
        auto& literals = holder.obj["action"].obj["arguments"].obj;
        literals.erase(name);
        if (auto* bound = at(holder, "bindings")) { bound->obj.erase(name); if (bound->obj.empty()) holder.obj.erase("bindings"); }
        if (value.contains("literal")) literals[name] = value.at("literal");
        else holder.obj["bindings"].type = Json::Type::Object, holder.obj["bindings"].obj[name] = value;
    } else if (path == "action.id" || path == "config.action.id") {
        auto& holder = path == "action.id" ? node : node.obj["config"];
        if (!newAction(holder, text)) return false;
        holder.obj.erase("bindings");
    } else if (path == "config.does") {
        auto& config = node.obj["config"];
        for (const auto* old : {"action", "emit", "bindings", "retries", "retryTicks"}) config.obj.erase(old);
        if (text == "action") { if (!newAction(config, "engine.legacy.item.give")) return false; config.obj["action"].obj["arguments"].obj["value"] = numberValue(1); }
        else {
            if (graph.at("events").arr.empty()) return fail(error, "There is no project event to publish: add one at the start node first");
            const auto event = graph.at("events").arr.front().at("id").str;
            config.obj["emit"] = of({{"event", of({{"id", stringValue(event)}, {"version", numberValue(events.at(event).version)}})}, {"payload", fill(events.at(event).fields, palette)}});
        }
    } else if (inside.size() > 9 && inside.compare(inside.size() - 9, 9, ".event.id") == 0) {
        const auto event = events.find(text);
        if (event == events.end()) return fail(error, "Unknown event: " + text);
        auto& holder = *at(root, inside.substr(0, inside.size() - 9));
        holder.obj["event"] = of({{"id", value}, {"version", numberValue(event->second.version)}});
        for (const auto* old : {"where", "store"}) holder.obj.erase(old);
        if (holder.contains("payload")) holder.obj["payload"] = fill(event->second.fields, palette);
        if (begins(inside, "triggers.")) holder.obj.erase("bindings");
    } else {
        if (row->label == "  Startwert") { // typed by the declaration
            std::string key;
            const auto type = parentOf(root, inside, key, false)->at("type").str;
            if (type != "string" && type != "asset-id" && !text.empty() && (!fuhglgraphics::io::parseJson(text, value) || (type == "boolean") != value.isBool())) return fail(error, "Not a " + type + ": " + text);
        }
        if (row->label == "  Art") { // another type starts with its own default
            std::string key;
            for (auto kind : {QuestValueKind::Boolean, QuestValueKind::Integer, QuestValueKind::Number, QuestValueKind::String, QuestValueKind::AssetId})
                if (text == kindToken(kind)) { auto& holder = *parentOf(root, inside, key, false); if (holder.contains("default")) holder.obj["default"] = initial(kind, palette); }
        }
        auto* parent = parentOf(root, inside, name, !value.isNull());
        if (parent && parent->isArray()) parent->arr[std::size_t(std::strtoul(name.c_str(), nullptr, 10))] = value;
        else if (parent && value.isNull()) {
            parent->obj.erase(name);
            const auto holder = split(inside).first; // no empty maps in the document
            if (const auto last = split(holder).second; parent->obj.empty() && (last == "where" || last == "store" || last == "bindings" || last == "arguments")) {
                std::string key;
                if (auto* above = parentOf(root, holder, key, false)) above->obj.erase(key);
            }
        } else if (parent) {
            if (!parent->isObject()) *parent = objectValue();
            parent->obj[name] = value;
        }
        auto& config = node.obj.count("config") ? node.obj["config"] : node;
        if (path == "config.seconds" && node.at("kind").str == "schedule" && !value.isNull()) config.obj.erase("ticks");
        if (path == "config.ticks" && node.at("kind").str == "schedule" && !value.isNull()) config.obj.erase("seconds");
        if (path == "config.timeoutTicks" && value.isNull()) config.obj.erase("fallback");
        if ((path == "config.retries" || path == "config.retryTicks")) { // only together
            const auto* other = path == "config.retries" ? "retryTicks" : "retries";
            if (value.isNull()) config.obj.erase(other); else if (!config.contains(other)) config.obj[other] = numberValue(path == "config.retries" ? 60 : 1);
        }
        if (path == "config.strategy") for (auto& option : config.obj["options"].arr) {
            option.obj.erase("weight"); option.obj.erase("utility");
            if (text == "utility") option.obj["utility"] = literal(numberValue(1));
        }
        if (global && begins(inside, "triggers.") && name == "once" && value.isNull()) parent->obj["once"] = boolean(false); // once is the default
    }
    if ((begins(path, "config.options.") && name == "id") || begins(path, "config.branches.")) // a new name for the same way out
        for (auto& edge : candidate.obj["edges"].arr)
            if (edge.at("from").at("node").str == id && edge.at("from").at("port").str == row->value) edge.obj["from"].obj["port"] = value;
    fitPorts(candidate, id, {});
    graph = std::move(candidate);
    error.clear();
    return true;
}

bool addEntry(Json& graph, const std::string& id, const std::string& path, const Palette& palette, std::string& error) {
    auto candidate = graph;
    auto* node = entry(candidate.obj["nodes"], id);
    if (!node) return fail(error, "Unknown quest node: " + id);
    const bool global = begins(path, quest);
    const auto inside = global ? path.substr(6) : path;
    auto* target = at(global ? candidate : *node, inside, true);
    const auto name = split(inside).second;
    if (!target) return fail(error, "Nothing can be added here");
    if (name == "options") {
        auto option = of({{"id", stringValue(unique(*target, "answer"))}, {"text", stringValue("...")}});
        if (node->at("config").at("strategy").str == "utility") option.obj["utility"] = literal(numberValue(1));
        target->arr.push_back(std::move(option));
    } else if (name == "branches") {
        for (char c = 'a'; c <= 'z'; ++c)
            if (std::none_of(target->arr.begin(), target->arr.end(), [&](const Json& branch) { return branch.str == std::string(1, c); })) { target->arr.push_back(stringValue(std::string(1, c))); break; }
        fitPorts(candidate, id, {});
        // A new branch goes straight to the join until something stands in it.
        for (auto& edge : candidate.obj["edges"].arr) if (edge.at("from").at("node").str == id && edge.at("from").at("port").str == node->at("config").at("branches").arr.back().str)
            for (const auto& other : candidate.at("nodes").arr) if (other.at("kind").str == "join" && other.at("config").at("fork").str == id) edge.obj["to"].obj["node"] = other.at("id");
    } else if (name == "parameters" || name == "locals") {
        if (!target->isArray()) *target = arrayValue();
        auto both = candidate.at("parameters").isArray() ? candidate.at("parameters") : arrayValue();
        for (const auto& item : candidate.at("locals").arr) both.arr.push_back(item);
        target->arr.push_back(of({{"id", stringValue(unique(both, "value"))}, {"type", stringValue("boolean")}, {"default", boolean(false)}}));
    } else if (name == "events") {
        if (!target->isArray()) *target = arrayValue();
        target->arr.push_back(of({{"id", stringValue(unique(*target, "project." + candidate.at("id").str))}, {"version", numberValue(1)}, {"fields", objectValue()}}));
    } else if (name == "triggers") {
        if (!target->isArray()) *target = arrayValue();
        auto trigger = of({{"id", stringValue(unique(*target, "start"))}, {"event", of({{"id", stringValue("engine.level.entered")}, {"version", numberValue(1)}})}});
        for (const auto& parameter : candidate.at("parameters").arr) if (!parameter.contains("default"))
            return fail(error, "Give every value from outside a start value first: " + parameter.at("id").str);
        target->arr.push_back(std::move(trigger));
    } else { // named values: placeholders, bindings, event fields
        if (!target->isObject()) *target = objectValue();
        std::string key = "value";
        for (int n = 2; target->contains(key); ++n) key = "value-" + std::to_string(n);
        target->obj[key] = name == "fields" ? stringValue("string") : literal(stringValue(""));
    }
    (void)palette;
    fitPorts(candidate, id, {});
    graph = std::move(candidate);
    error.clear();
    return true;
}

bool removeEntry(Json& graph, const std::string& id, const std::string& path, std::string& error) {
    auto candidate = graph;
    auto* node = entry(candidate.obj["nodes"], id);
    if (!node) return fail(error, "Unknown quest node: " + id);
    const bool global = begins(path, quest);
    auto inside = global ? path.substr(6) : path;
    if (split(inside).second == "id") inside = split(inside).first; // the whole option, value, event or start
    std::string name;
    auto* parent = parentOf(global ? candidate : *node, inside, name, false);
    if (!parent) return fail(error, "Nothing to remove here");
    if (parent->isArray()) {
        const auto index = std::size_t(std::strtoul(name.c_str(), nullptr, 10));
        if (index >= parent->arr.size()) return fail(error, "Nothing to remove here");
        parent->arr.erase(parent->arr.begin() + std::ptrdiff_t(index));
        if (global && parent->arr.empty()) candidate.obj.erase(split(inside).first);
    } else parent->obj.erase(name);
    fitPorts(candidate, id, {});
    prune(candidate);
    graph = std::move(candidate);
    error.clear();
    return true;
}

std::map<std::string, std::set<std::string>> textKeys(const std::filesystem::path& game) {
    namespace fs = std::filesystem;
    std::map<std::string, std::set<std::string>> out;
    const auto read = [&](const fs::path& file, const std::string& language) {
        std::ifstream in(file, std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(in), {}};
        Json words;
        if (fuhglgraphics::io::parseJson(bytes, words, nullptr)) for (const auto& [key, value] : words.obj) out[language].insert(key);
    };
    std::error_code ec;
    for (fs::directory_iterator it(game / "texts", ec), end; !ec && it != end; it.increment(ec)) {
        const auto path = it->path();
        if (path.extension() == ".json" && path.filename() != "languages.json") read(path, path.stem().string());
        else if (fs::is_directory(path)) {
            std::error_code inner;
            for (fs::directory_iterator part(path, inner); !inner && part != end; part.increment(inner)) if (part->path().extension() == ".json") read(part->path(), path.filename().string());
        }
    }
    return out;
}

std::vector<Warning> review(const QuestGraph& graph, const std::map<std::string, std::set<std::string>>& texts) {
    std::vector<Warning> out;
    const auto known = [&](const std::string& node, const std::string& words) { // "ferry.ask" is a key, "Hallo." is not
        const bool key = words.find('.') != std::string::npos && words.back() != '.' && words.front() != '.' &&
            std::all_of(words.begin(), words.end(), [](unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_'; });
        if (key && !begins(words, "engine.")) for (const auto& [language, keys] : texts)
            if (!keys.count(words) && !keys.count(words + ".other")) out.push_back({node, "Der Text " + words + " fehlt in der Sprache " + language});
    };
    std::string everything;
    for (const auto& node : graph.nodes) {
        everything += " " + node.variable;
        for (const auto* part : {&node.config, &node.bindings}) if (*part) everything += fuhglgraphics::io::writeJson(**part, 0);
    }
    for (const auto& value : graph.parameters) if (everything.find('"' + value.id + '"') == std::string::npos && everything.find(" " + value.id) == std::string::npos) out.push_back({"", "Der Wert " + value.id + " wird nirgends benutzt"});
    for (const auto& value : graph.locals) if (everything.find('"' + value.id + '"') == std::string::npos && everything.find(" " + value.id) == std::string::npos) out.push_back({"", "Die Variable " + value.id + " wird nirgends benutzt"});
    std::map<std::string, std::vector<std::string>> targets, sources;
    for (const auto& edge : graph.edges) { targets[edge.from.node].push_back(edge.to.node); sources[edge.to.node].push_back(edge.from.node); }
    // Can the end be reached from everywhere? Otherwise it waits in circles for ever.
    std::set<std::string> ends;
    std::vector<std::string> pending;
    for (const auto& node : graph.nodes) if (isEnd(node.kind)) pending.push_back(node.id);
    while (!pending.empty()) { const auto id = pending.back(); pending.pop_back(); if (ends.insert(id).second) for (const auto& from : sources[id]) pending.push_back(from); }
    bool completes = false;
    std::set<std::string> started;
    for (const auto& node : graph.nodes) {
        completes = completes || node.kind == "complete";
        if (!ends.count(node.id)) out.push_back({node.id, "Von hier führt kein Weg zu einem Ende"});
        const auto& next = targets[node.id];
        if (next.size() > 1 && node.kind != "fork" && std::all_of(next.begin(), next.end(), [&](const auto& to) { return to == next.front(); }))
            out.push_back({node.id, "Alle Ausgänge führen zum selben Knoten"});
        if (node.kind == "guard" && node.condition) {
            ConditionDocument document;
            std::vector<FactAddress> facts;
            std::string error;
            if (decodeConditionStructure(*node.condition, document, error) && validateConditionStructure(document.root, facts, error) && facts.empty())
                out.push_back({node.id, "Diese Bedingung liest nichts aus dem Spiel"});
        }
        if (!node.config) continue;
        if (node.kind == "choice") {
            QuestChoice choice;
            std::string error;
            if (!parseQuestConfig(*node.config, choice, error)) continue;
            if (choice.options.size() == 1) out.push_back({node.id, "Nur eine Antwort zur Wahl"});
            if (choice.strategy == QuestStrategy::External && !choice.timeoutTicks) out.push_back({node.id, "Entscheidet ein Dienst außerhalb, fehlt eine Frist"});
        }
        if (node.kind == "line" || node.kind == "choice" || node.kind == "journal") for (const auto* field : {"text", "title"}) {
            const auto& words = node.config->at(field).str;
            known(node.id, words);
            for (std::size_t from = words.find('{'); from != std::string::npos; from = words.find('{', from + 1)) {
                const auto name = words.substr(from + 1, words.find('}', from) - from - 1);
                if (!begins(name, "key:") && !node.config->at("arguments").contains(name)) out.push_back({node.id, "Für {" + name + "} fehlt ein Wert"});
            }
        }
    }
    for (const auto& node : graph.nodes) if (node.kind == "choice" && node.config) for (const auto& option : node.config->at("options").arr) known(node.id, option.at("text").str);
    if (!completes) out.push_back({"", "Diese Quest kann nicht gelingen: complete fehlt"});
    return out;
}

} // namespace fuhgame::editor::quests
