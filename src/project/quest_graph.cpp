#include <fuhgame/project/quest_graph.hpp>
#include <fuhgame/project/condition.hpp>
#include <fuhgame/project/quest_config.hpp>
#include "quest_validation.hpp"
#include "document_validation.hpp"
#include "document_files.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace fuhgame::project {
namespace {
using namespace detail;

// Names are part of the persisted format; do not derive them from enum values.
const char* valueKindName(QuestValueKind kind) {
    switch (kind) {
    case QuestValueKind::Boolean: return "boolean";
    case QuestValueKind::Integer: return "integer";
    case QuestValueKind::Number: return "number";
    case QuestValueKind::String: return "string";
    case QuestValueKind::AssetId: return "asset-id";
    }
    return nullptr;
}

bool parseValueKind(const std::string& name, QuestValueKind& output) {
    for (auto kind : {QuestValueKind::Boolean, QuestValueKind::Integer, QuestValueKind::Number,
                      QuestValueKind::String, QuestValueKind::AssetId}) {
        if (name == valueKindName(kind)) { output = kind; return true; }
    }
    return false;
}

bool validValue(const Json& value, QuestValueKind kind, const std::set<std::string>* assetIds) {
    switch (kind) {
    case QuestValueKind::Boolean: return value.isBool();
    case QuestValueKind::Integer:
        return value.isNumber() && std::isfinite(value.number) &&
            std::abs(value.number) <= 9007199254740991.0 && std::trunc(value.number) == value.number;
    case QuestValueKind::Number: return value.isNumber() && std::isfinite(value.number);
    case QuestValueKind::String: return value.isString() && (value.str.empty() || validText(value.str, 4096));
    case QuestValueKind::AssetId:
        return value.isString() && validId(value.str) && (!assetIds || assetIds->count(value.str));
    }
    return false;
}

bool validateDeclarations(const std::vector<QuestValueDeclaration>& declarations, bool local,
                          std::set<std::string>& ids, const std::set<std::string>* assetIds,
                          std::string& error) {
    if (declarations.size() > QuestGraph::maxDeclarations) return fail(error, "Too many quest declarations");
    for (const auto& declaration : declarations) {
        if (!validId(declaration.id) || !ids.insert(declaration.id).second || !valueKindName(declaration.kind))
            return fail(error, "Invalid or duplicate quest declaration: " + declaration.id);
        if (local && !declaration.defaultValue) return fail(error, "Missing quest local default: " + declaration.id);
        if (declaration.defaultValue && !validValue(*declaration.defaultValue, declaration.kind, assetIds))
            return fail(error, "Invalid quest default or asset reference: " + declaration.id);
    }
    return true;
}

bool extensionKind(const std::string& kind) {
    return kind == "objective" || kind == "branch" || kind == "wait-ticks";
}

bool extensionId(const std::string& id) {
    // At least native.<module>.<node>; the catalog further checks ownership.
    const auto separator = id.find('.', 7);
    return id.compare(0, 7, "native.") == 0 && validId(id) && id.find("..") == std::string::npos && id.back() != '.' &&
           separator != std::string::npos && separator > 7 && separator + 1 < id.size();
}

const QuestPortDescriptor* findPort(const std::vector<QuestPortDescriptor>& ports, const std::string& id) {
    const auto found = std::find_if(ports.begin(), ports.end(), [&](const auto& port) { return port.id == id; });
    return found == ports.end() ? nullptr : &*found;
}

bool parseEndpoint(const Json& value, QuestEndpoint& output) {
    if (!exactFields(value, {"node", "port"}) || !value.at("node").isString() || !value.at("port").isString())
        return false;
    output = {value.at("node").str, value.at("port").str};
    return true;
}

bool parseDeclarations(const Json& value, std::vector<QuestValueDeclaration>& output, std::string& error) {
    if (!value.isArray() || value.size() > QuestGraph::maxDeclarations)
        return fail(error, "Quest declarations must be a bounded array");
    for (const auto& item : value.arr) {
        if ((!exactFields(item, {"id", "type"}) && !exactFields(item, {"id", "type", "default"})) ||
            !item.at("id").isString() || !item.at("type").isString())
            return fail(error, "Invalid quest declaration fields");
        QuestValueDeclaration declaration;
        declaration.id = item.at("id").str;
        if (!parseValueKind(item.at("type").str, declaration.kind))
            return fail(error, "Unknown quest value type: " + declaration.id);
        if (const auto* initial = item.find("default")) declaration.defaultValue = *initial;
        output.push_back(std::move(declaration));
    }
    return true;
}

Json endpointJson(const QuestEndpoint& endpoint) {
    Json value = objectValue();
    value.obj["node"] = stringValue(endpoint.node);
    value.obj["port"] = stringValue(endpoint.port);
    return value;
}

Json declarationsJson(const std::vector<QuestValueDeclaration>& declarations) {
    Json array = arrayValue();
    for (const auto& declaration : declarations) {
        Json value = objectValue();
        value.obj["id"] = stringValue(declaration.id);
        value.obj["type"] = stringValue(valueKindName(declaration.kind));
        if (declaration.defaultValue) value.obj["default"] = *declaration.defaultValue;
        array.arr.push_back(std::move(value));
    }
    return array;
}
} // namespace

const char* quest::valueKindName(QuestValueKind kind) { return project::valueKindName(kind); }
bool quest::parseValueKind(const std::string& name, QuestValueKind& output) { return project::parseValueKind(name, output); }

bool validQuestValue(const Json& value, QuestValueKind kind, const std::set<std::string>* assetIds) {
    return validValue(value, kind, assetIds);
}

const std::vector<QuestNodeDescriptor>& questNodeDescriptors() {
    // Immutable descriptor table; version 1 deliberately contains no
    // callbacks or dynamically registered extensions (QE-02C).
    static const std::vector<QuestNodeDescriptor> descriptors{
        {"start", {}, {{"next"}}, {}},
        {"complete", {{"in"}}, {}, {}},
        {"fail", {{"in"}}, {}, {}},
        {"cancel", {{"in"}}, {}, {}},
        {"branch", {{"in"}}, {{"true"}, {"false"}}, {{"variable", QuestNodeFieldKind::BooleanDeclaration}}},
        {"wait-ticks", {{"in"}}, {{"next"}}, {{"ticks", QuestNodeFieldKind::PositiveTicks}}},
        {"objective", {{"in"}}, {{"success"}, {"failure"}}, {}},
        {"guard", {{"in"}}, {{"true"}, {"false"}, {"error"}}, {{"condition", QuestNodeFieldKind::ConditionDocument}}},
        {"action", {{"in"}}, {{"applied"}, {"rejected"}, {"error"}}, {{"action", QuestNodeFieldKind::ActionInvocation}}},
        {"assign", {{"in"}}, {{"next"}, {"error"}}, {{"config", QuestNodeFieldKind::Config}}},
        {"wait-time", {{"in"}}, {{"next"}}, {{"config", QuestNodeFieldKind::Config}}},
        {"wait-event", {{"in"}}, {{"event"}, {"timeout", QuestPortKind::Control, false}}, {{"config", QuestNodeFieldKind::Config}}},
        {"emit-event", {{"in"}}, {{"next"}, {"error"}}, {{"config", QuestNodeFieldKind::Config}}},
        {"schedule", {{"in"}}, {{"next"}, {"error"}}, {{"config", QuestNodeFieldKind::Config}}},
        {"unschedule", {{"in"}}, {{"next"}}, {{"config", QuestNodeFieldKind::Config}}},
        {"line", {{"in"}}, {{"next"}}, {{"config", QuestNodeFieldKind::Config}}},
        {"choice", {{"in"}}, {{"timeout", QuestPortKind::Control, false}, {"none", QuestPortKind::Control, false}},
         {{"config", QuestNodeFieldKind::Config}}, "options"},
        {"journal", {{"in"}}, {{"next"}}, {{"config", QuestNodeFieldKind::Config}}},
        {"fork", {{"in"}}, {}, {{"config", QuestNodeFieldKind::Config}}, "branches"},
        {"join", {{"in"}}, {{"next"}}, {{"config", QuestNodeFieldKind::Config}}},
        {"subquest", {{"in"}}, {{"success"}, {"failure"}, {"error"}}, {{"config", QuestNodeFieldKind::Config}}}
    };
    return descriptors;
}

const QuestNodeDescriptor* questNodeDescriptor(std::string_view kind) {
    const auto& descriptors = questNodeDescriptors();
    const auto found = std::find_if(descriptors.begin(), descriptors.end(),
        [&](const auto& descriptor) { return descriptor.kind == kind; });
    return found == descriptors.end() ? nullptr : &*found;
}

QuestNodeRegistry::QuestNodeRegistry() {
    // All engine descriptors share the action catalog used by the SDK binder.
    std::string error;
    for (const auto& descriptor : narrativeActionDescriptors()) actionSchemas_.add(descriptor.action, error);
    for (const auto& descriptor : legacyStateActionDescriptors()) actionSchemas_.add(descriptor.action, error);
    for (const auto& descriptor : hostRequestActionDescriptors()) actionSchemas_.add(descriptor.action, error);
    for (const auto& descriptor : engineQuestEvents()) eventSchemas_.add(descriptor, error);
}

bool QuestNodeRegistry::addStrategy(const std::string& id, std::string& error) {
    if (!extensionId(id) || strategies_.size() >= 64 || !strategies_.insert(id).second)
        return fail(error, "Invalid, duplicate or excessive quest strategy: " + id);
    error.clear();
    return true;
}

bool QuestNodeRegistry::add(QuestExtensionDescriptor descriptor, std::string& error) {
    error.clear();
    if (!extensionId(descriptor.id) || descriptor.version < 1 || !extensionKind(descriptor.kind))
        return fail(error, "Invalid native quest descriptor: " + descriptor.id);
    if (descriptors_.size() >= maxDescriptors)
        return fail(error, "Too many native quest descriptors");
    const auto id = descriptor.id;
    if (!descriptors_.emplace(id, std::move(descriptor)).second)
        return fail(error, "Duplicate native quest descriptor: " + id);
    return true;
}

const QuestExtensionDescriptor* QuestNodeRegistry::find(const std::string& id) const noexcept {
    const auto found = descriptors_.find(id);
    return found == descriptors_.end() ? nullptr : &found->second;
}

bool validateQuestExtensions(const QuestGraph& graph, const QuestNodeRegistry& registry, std::string& error,
                             const std::set<std::string>* assetIds) {
    error.clear();
    for (const auto& node : graph.nodes) {
        if (node.condition) {
            ConditionDocument document;
            if (!decodeConditionValue(*node.condition, document, error, registry.conditionSchemas(), assetIds))
                return fail(error, "Quest guard " + node.id + ": " + error);
        }
        if (!quest::validateContracts(graph, node, registry, assetIds, error))
            return fail(error, "Quest node " + node.id + ": " + error);
        if (!node.extension) continue;
        const auto* descriptor = registry.find(node.extension->id);
        if (!descriptor || descriptor->version != node.extension->version || descriptor->kind != node.kind)
            return fail(error, "Missing or incompatible native quest descriptor " + node.extension->id + " on node " + node.id);
    }
    if (!quest::validateTriggerContracts(graph, registry, assetIds, error)) return false;
    error.clear();
    return true;
}

bool validateQuestGraph(const QuestGraph& graph, std::string& error, const std::set<std::string>* assetIds) {
    error.clear();
    if (graph.formatVersion != QuestGraph::currentFormatVersion || !validId(graph.id) || graph.revision < 1)
        return fail(error, "Invalid quest ID, revision or format version");
    if (graph.nodes.empty() || graph.nodes.size() > QuestGraph::maxNodes || graph.edges.size() > QuestGraph::maxEdges)
        return fail(error, "Quest exceeds graph size limits");
    std::set<std::string> declarations;
    if (!validateDeclarations(graph.parameters, false, declarations, assetIds, error) ||
        !validateDeclarations(graph.locals, true, declarations, assetIds, error)) return false;

    if (!quest::validateEvents(graph, error)) return false;
    // Ports of a choice or fork depend on its settings, so resolve them per node.
    struct Resolved { const QuestNodeDescriptor* descriptor; std::vector<QuestPortDescriptor> outputs; bool suspends; };
    std::map<std::string, Resolved> nodes;
    std::map<std::string, QuestValueKind> valueKinds;
    for (const auto& declaration : graph.parameters) valueKinds.emplace(declaration.id, declaration.kind);
    for (const auto& declaration : graph.locals) valueKinds.emplace(declaration.id, declaration.kind);
    std::string entry;
    bool terminal = false;
    for (const auto& node : graph.nodes) {
        const auto* descriptor = questNodeDescriptor(node.kind);
        if (!validId(node.id) || !descriptor || nodes.count(node.id))
            return fail(error, "Invalid, duplicate or unknown quest node: " + node.id + " (" + node.kind + ")");
        if (node.extension && (!extensionKind(node.kind) || !extensionId(node.extension->id) || node.extension->version < 1))
            return fail(error, "Invalid native quest descriptor reference: " + node.id);
        if (node.kind == "branch") {
            const auto variable = valueKinds.find(node.variable);
            if (variable == valueKinds.end() || variable->second != QuestValueKind::Boolean)
                return fail(error, "Quest branch needs a boolean declaration: " + node.id);
        } else if (!node.variable.empty()) return fail(error, "Unexpected quest variable field: " + node.id);
        if (node.kind == "wait-ticks") {
            if (node.ticks == 0 || node.ticks > QuestGraph::maxWaitTicks)
                return fail(error, "Invalid quest wait duration: " + node.id);
        } else if (node.ticks != 0) return fail(error, "Unexpected quest ticks field: " + node.id);
        if (node.kind == "guard") {
            ConditionDocument document;
            if (!node.condition) return fail(error, "Quest guard requires a condition: " + node.id);
            if (!decodeConditionStructure(*node.condition, document, error, assetIds)) return false;
        } else if (node.condition) return fail(error, "Unexpected quest condition field: " + node.id);
        if (node.kind == "action") {
            if (!node.action) return fail(error, "Quest action requires an invocation: " + node.id);
            if (!validateActionStructure(*node.action, error)) return false;
        } else if (node.action) return fail(error, "Unexpected quest action field: " + node.id);
        if (!quest::validateConfig(graph, node, error)) return fail(error, "Quest node " + node.id + ": " + error);
        nodes.emplace(node.id, Resolved{descriptor, questNodeOutputs(node), questNodeSuspends(node)});
        if (node.kind == "complete" || node.kind == "fail" || node.kind == "cancel") terminal = true;
        if (node.kind == "start") {
            if (!entry.empty()) return fail(error, "Quest has more than one start node: " + node.id);
            entry = node.id;
        }
    }
    if (entry.empty() || !terminal) return fail(error, "Quest needs a start and a terminal node");

    using PortKey = std::pair<std::string, std::string>;
    std::set<std::string> edgeIds;
    std::set<PortKey> connectedInputs, connectedOutputs;
    std::map<std::string, std::vector<std::string>> successors;
    for (const auto& edge : graph.edges) {
        if (!validId(edge.id) || !edgeIds.insert(edge.id).second)
            return fail(error, "Invalid or duplicate quest edge: " + edge.id);
        const auto from = nodes.find(edge.from.node), to = nodes.find(edge.to.node);
        if (from == nodes.end() || to == nodes.end())
            return fail(error, "Unknown node on quest edge: " + edge.id);
        const auto* output = findPort(from->second.outputs, edge.from.port);
        const auto* input = findPort(to->second.descriptor->inputs, edge.to.port);
        if (!output || !input || output->kind != input->kind)
            return fail(error, "Invalid port connection on quest edge: " + edge.id);
        if (!connectedOutputs.emplace(edge.from.node, edge.from.port).second)
            return fail(error, "Multiple edges on quest output: " + edge.id);
        connectedInputs.emplace(edge.to.node, edge.to.port);
        successors[edge.from.node].push_back(edge.to.node);
    }
    for (const auto& [id, resolved] : nodes) {
        for (const auto& port : resolved.descriptor->inputs)
            if (port.required && !connectedInputs.count({id, port.id}))
                return fail(error, "Missing quest input: " + id + "." + port.id);
        for (const auto& port : resolved.outputs)
            if (port.required && !connectedOutputs.count({id, port.id}))
                return fail(error, "Missing quest output: " + id + "." + port.id);
    }
    // Iterative reachability avoids recursion even at the document size limit.
    std::set<std::string> reached;
    std::vector<std::string> pending{entry};
    for (std::size_t index = 0; index < pending.size(); ++index) {
        const std::string id = pending[index];
        if (!reached.insert(id).second) continue;
        const auto next = successors.find(id);
        if (next != successors.end()) pending.insert(pending.end(), next->second.begin(), next->second.end());
    }
    for (const auto& [id, descriptor] : nodes) {
        (void)descriptor;
        if (!reached.count(id)) return fail(error, "Unreachable quest node: " + id);
    }
    // Remove suspending nodes, then topologically consume the remaining
    // graph. Anything left contains an immediate (non-yielding) cycle.
    std::map<std::string, std::size_t> incoming;
    for (const auto& [id, resolved] : nodes)
        if (!resolved.suspends) incoming[id] = 0;
    for (const auto& edge : graph.edges)
        if (incoming.count(edge.from.node) && incoming.count(edge.to.node)) ++incoming[edge.to.node];
    pending.clear();
    for (const auto& [id, count] : incoming) if (count == 0) pending.push_back(id);
    for (std::size_t index = 0; index < pending.size(); ++index) {
        const auto next = successors.find(pending[index]);
        if (next != successors.end()) for (const auto& id : next->second) {
            auto found = incoming.find(id);
            if (found != incoming.end() && --found->second == 0) pending.push_back(id);
        }
    }
    if (pending.size() != incoming.size()) return fail(error, "Quest contains an immediate cycle");
    return quest::validateForks(graph, error) && quest::validateTriggers(graph, error);
}

bool decodeQuestGraph(const std::string& text, QuestGraph& output, std::string& error) {
    error.clear();
    if (text.size() > QuestGraph::maxDocumentBytes) return fail(error, "Quest document exceeds byte limit");
    Json root;
    if (!fuhglgraphics::io::parseJson(text, root, &error) || !uniqueObjectKeys(text, error)) return false;
    if (!root.isObject()) return fail(error, "Expected quest JSON object");
    for (const auto* name : {"formatVersion", "id", "revision", "nodes", "edges"})
        if (!root.contains(name)) return fail(error, std::string("Missing quest field: ") + name);
    for (const auto& [name, value] : root.obj) {
        (void)value;
        if (name != "formatVersion" && name != "id" && name != "revision" && name != "nodes" &&
            name != "edges" && name != "parameters" && name != "locals" && name != "triggers" && name != "events" && name != "layout")
            return fail(error, "Unknown quest field: " + name);
    }
    const auto& version = root.at("formatVersion");
    const auto& revision = root.at("revision");
    if (!version.isNumber() || version.number != QuestGraph::currentFormatVersion)
        return fail(error, "Unsupported quest format version");
    if (!root.at("id").isString() || !revision.isNumber() || !std::isfinite(revision.number) ||
        revision.number < 1 || revision.number > 2147483647.0 || std::trunc(revision.number) != revision.number)
        return fail(error, "Invalid quest ID or revision");
    QuestGraph candidate;
    candidate.id = root.at("id").str;
    candidate.revision = static_cast<int>(revision.number);
    const auto& nodes = root.at("nodes");
    const auto& edges = root.at("edges");
    if (!nodes.isArray() || !edges.isArray() || nodes.size() > QuestGraph::maxNodes || edges.size() > QuestGraph::maxEdges)
        return fail(error, "Quest nodes and edges must be bounded arrays");
    for (const auto& node : nodes.arr) {
        if (!node.at("id").isString() || !node.at("kind").isString())
            return fail(error, "Invalid quest node fields");
        QuestNode parsed{node.at("id").str, node.at("kind").str, {}, 0};
        // Check the optional extension separately so strict built-in field
        // validation still rejects every other unknown member.
        auto coreFields = node;
        if (node.contains("extension")) {
            const auto& extension = node.at("extension");
            const auto& version = extension.at("version");
            if (!exactFields(extension, {"id", "version"}) || !extension.at("id").isString() ||
                !version.isNumber() || !std::isfinite(version.number) || version.number < 1 ||
                version.number > 2147483647.0 || std::trunc(version.number) != version.number)
                return fail(error, "Invalid native quest descriptor reference: " + parsed.id);
            parsed.extension = QuestExtensionReference{extension.at("id").str, static_cast<int>(version.number)};
            coreFields.obj.erase("extension");
        }
        if (node.contains("config")) { // checked per kind by validateQuestGraph
            parsed.config = node.at("config");
            coreFields.obj.erase("config");
        }
        if (parsed.kind == "action" && node.contains("bindings")) {
            parsed.bindings = node.at("bindings");
            coreFields.obj.erase("bindings");
        }
        if (parsed.kind == "branch") {
            if (!exactFields(coreFields, {"id", "kind", "variable"}) || !node.at("variable").isString())
                return fail(error, "Invalid quest branch fields: " + parsed.id);
            parsed.variable = node.at("variable").str;
        } else if (parsed.kind == "wait-ticks") {
            const auto& ticks = node.at("ticks");
            if (!exactFields(coreFields, {"id", "kind", "ticks"}) || !ticks.isNumber() ||
                !std::isfinite(ticks.number) || ticks.number < 1 || ticks.number > QuestGraph::maxWaitTicks ||
                std::trunc(ticks.number) != ticks.number)
                return fail(error, "Invalid quest wait fields: " + parsed.id);
            parsed.ticks = static_cast<std::uint32_t>(ticks.number);
        } else if (parsed.kind == "guard") {
            if (!exactFields(coreFields, {"id", "kind", "condition"}))
                return fail(error, "Invalid quest guard fields: " + parsed.id);
            parsed.condition = node.at("condition");
        } else if (parsed.kind == "action") {
            ActionInvocation action;
            if (!exactFields(coreFields, {"id", "kind", "action"}) || !decodeActionInvocation(node.at("action"), action, error))
                return fail(error, "Invalid quest action fields: " + parsed.id);
            parsed.action = std::move(action);
        } else if (!exactFields(coreFields, {"id", "kind"})) return fail(error, "Unknown quest node fields: " + parsed.id);
        candidate.nodes.push_back(std::move(parsed));
    }
    for (const auto& edge : edges.arr) {
        QuestEdge parsed;
        if (!exactFields(edge, {"id", "from", "to"}) || !edge.at("id").isString() ||
            !parseEndpoint(edge.at("from"), parsed.from) || !parseEndpoint(edge.at("to"), parsed.to))
            return fail(error, "Invalid quest edge fields");
        parsed.id = edge.at("id").str;
        candidate.edges.push_back(std::move(parsed));
    }
    if ((root.contains("parameters") && !parseDeclarations(root.at("parameters"), candidate.parameters, error)) ||
        (root.contains("locals") && !parseDeclarations(root.at("locals"), candidate.locals, error))) return false;
    if (root.contains("triggers")) {
        if (!root.at("triggers").isArray()) return fail(error, "Quest triggers must be an array");
        candidate.triggers = root.at("triggers").arr;
    }
    if (const auto* places = root.find("layout")) {
        if (!places->isObject() || places->size() > QuestGraph::maxNodes) return fail(error, "Quest layout must be a bounded object");
        for (const auto& [id, at] : places->obj) {
            if (!at.isArray() || at.size() != 2 || !at.arr[0].isNumber() || !at.arr[1].isNumber() ||
                !(std::abs(at.arr[0].number) <= 1e5) || !(std::abs(at.arr[1].number) <= 1e5)) return fail(error, "Invalid quest layout: " + id);
            const bool known = std::any_of(candidate.nodes.begin(), candidate.nodes.end(), [&key = id](const auto& node) { return node.id == key; });
            if (known) candidate.layout[id] = {at.arr[0].number, at.arr[1].number}; // places of removed nodes go with them
        }
    }
    if (root.contains("events") && !quest::parseEvents(root.at("events"), candidate.events, error)) return false;
    if (!validateQuestGraph(candidate, error)) return false;
    output = std::move(candidate);
    return true;
}

bool encodeQuestGraph(const QuestGraph& graph, std::string& output, std::string& error) {
    if (!validateQuestGraph(graph, error)) return false;
    Json value = objectValue(), nodes = arrayValue(), edges = arrayValue();
    value.obj["formatVersion"] = numberValue(graph.formatVersion);
    value.obj["id"] = stringValue(graph.id);
    value.obj["revision"] = numberValue(graph.revision);
    for (const auto& node : graph.nodes) {
        Json item = objectValue();
        item.obj["id"] = stringValue(node.id);
        item.obj["kind"] = stringValue(node.kind);
        if (node.kind == "branch") item.obj["variable"] = stringValue(node.variable);
        if (node.kind == "wait-ticks") item.obj["ticks"] = numberValue(node.ticks);
        if (node.condition) item.obj["condition"] = *node.condition;
        if (node.action) {
            Json action = objectValue(), arguments = objectValue();
            arguments.obj = node.action->arguments;
            action.obj = {{"id", stringValue(node.action->id)}, {"version", numberValue(node.action->version)},
                          {"arguments", std::move(arguments)}};
            item.obj["action"] = std::move(action);
        }
        if (node.bindings) item.obj["bindings"] = *node.bindings;
        if (node.config) item.obj["config"] = *node.config;
        if (node.extension) {
            Json extension = objectValue();
            extension.obj["id"] = stringValue(node.extension->id);
            extension.obj["version"] = numberValue(node.extension->version);
            item.obj["extension"] = std::move(extension);
        }
        nodes.arr.push_back(std::move(item));
    }
    for (const auto& edge : graph.edges) {
        Json item = objectValue();
        item.obj["id"] = stringValue(edge.id);
        item.obj["from"] = endpointJson(edge.from);
        item.obj["to"] = endpointJson(edge.to);
        edges.arr.push_back(std::move(item));
    }
    value.obj["nodes"] = std::move(nodes);
    value.obj["edges"] = std::move(edges);
    if (!graph.parameters.empty()) value.obj["parameters"] = declarationsJson(graph.parameters);
    if (!graph.locals.empty()) value.obj["locals"] = declarationsJson(graph.locals);
    if (!graph.triggers.empty()) { value.obj["triggers"] = arrayValue(); value.obj["triggers"].arr = graph.triggers; }
    if (!graph.events.empty()) value.obj["events"] = quest::eventsJson(graph.events);
    if (!graph.layout.empty()) {
        auto places = objectValue();
        for (const auto& [id, at] : graph.layout) {
            auto place = arrayValue();
            place.arr = {numberValue(at.first), numberValue(at.second)};
            places.obj[id] = std::move(place);
        }
        value.obj["layout"] = std::move(places);
    }
    auto text = fuhglgraphics::io::writeJson(value) + "\n";
    if (text.size() > QuestGraph::maxDocumentBytes) return fail(error, "Quest document exceeds byte limit");
    output = std::move(text);
    return true;
}

bool questGraphFingerprint(const QuestGraph& graph, std::string& output, std::string& error) {
    if (!validateQuestGraph(graph, error)) return false;
    // FNV-1a, fixed-width little-endian lengths/integers, UTF-8 bytes and
    // IEEE binary64 bits (normalize negative zero). Not an authenticity hash.
    std::uint64_t hash = 14695981039346656037ull;
    const auto byte = [&](unsigned char value) { hash ^= value; hash *= 1099511628211ull; };
    const auto integer = [&](std::uint64_t value) {
        for (int i = 0; i < 8; ++i) { byte(static_cast<unsigned char>(value & 255)); value >>= 8; }
    };
    const auto string = [&](const std::string& value) {
        integer(value.size()); for (unsigned char ch : value) byte(ch);
    };
    const auto scalar = [&](const Json& value) {
        if (value.isBool()) { byte(1); byte(value.boolean ? 1 : 0); }
        else if (value.isNumber()) {
            byte(2); const double number = value.number == 0.0 ? 0.0 : value.number;
            static_assert(sizeof(double) == sizeof(std::uint64_t) && std::numeric_limits<double>::is_iec559,
                          "Quest fingerprint requires IEEE binary64");
            std::uint64_t bits = 0; std::memcpy(&bits, &number, sizeof(bits)); integer(bits);
        } else { byte(3); string(value.str); }
    };
    string("fuhgame.quest.fingerprint.v1");
    integer(graph.formatVersion); string(graph.id); integer(graph.revision);
    std::map<std::string, const QuestNode*> nodes;
    for (const auto& node : graph.nodes) nodes.emplace(node.id, &node);
    integer(nodes.size());
    for (const auto& [id, node] : nodes) {
        string(id); string(node->kind); string(node->variable); integer(node->ticks);
    }
    std::map<std::string, const QuestEdge*> edges;
    for (const auto& edge : graph.edges) edges.emplace(edge.id, &edge);
    integer(edges.size());
    for (const auto& [id, edge] : edges) {
        string(id); string(edge->from.node); string(edge->from.port); string(edge->to.node); string(edge->to.port);
    }
    const auto declarations = [&](const auto& values) {
        std::map<std::string, const QuestValueDeclaration*> sorted;
        for (const auto& value : values) sorted.emplace(value.id, &value);
        integer(sorted.size());
        for (const auto& [id, value] : sorted) {
            string(id); string(valueKindName(value->kind)); byte(value->defaultValue ? 1 : 0);
            if (value->defaultValue) scalar(*value->defaultValue);
        }
    };
    declarations(graph.parameters); declarations(graph.locals);
    // Preserve all existing v1 fingerprints if there are no extensions.
    // Append a domain-separated, sorted descriptor section otherwise.
    const auto count = std::count_if(graph.nodes.begin(), graph.nodes.end(), [](const auto& node) { return node.extension.has_value(); });
    if (count) {
        string("native-quest-extension.v1"); integer(static_cast<std::uint64_t>(count));
        for (const auto& [id, node] : nodes) if (node->extension) {
            string(id); string(node->extension->id); integer(node->extension->version);
        }
    }
    // Domain separation preserves fingerprints of existing v1 graphs.
    const auto guardCount = std::count_if(graph.nodes.begin(), graph.nodes.end(),
        [](const auto& node) { return node.condition.has_value(); });
    const auto hashValue = [&](const auto& self, const Json& value) -> void {
        if (value.isObject()) {
            byte(4); integer(value.obj.size());
            for (const auto& [key, child] : value.obj) { string(key); self(self, child); }
        } else if (value.isArray()) {
            byte(5); integer(value.arr.size());
            for (const auto& child : value.arr) self(self, child);
        } else if (value.isNull()) byte(6);
        else scalar(value);
    };
    if (guardCount) {
        string("quest-guard.v1"); integer(static_cast<std::uint64_t>(guardCount));
        for (const auto& [id, node] : nodes) if (node->condition) {
            string(id); hashValue(hashValue, *node->condition);
        }
    }
    const auto actionCount = std::count_if(graph.nodes.begin(), graph.nodes.end(),
        [](const auto& node) { return node.action.has_value(); });
    if (actionCount) {
        string("quest-action.v1"); integer(static_cast<std::uint64_t>(actionCount));
        for (const auto& [id, node] : nodes) if (node->action) {
            string(id); string(node->action->id); integer(node->action->version);
            integer(node->action->arguments.size());
            for (const auto& [name, value] : node->action->arguments) { string(name); scalar(value); }
        }
    }
    for (const auto& [id, node] : nodes) {
        if (node->bindings) { string("quest-bindings.v1"); string(id); hashValue(hashValue, *node->bindings); }
        if (node->config) { string("quest-config.v1"); string(id); hashValue(hashValue, *node->config); }
    }
    if (!graph.triggers.empty()) {
        string("quest-triggers.v1"); integer(graph.triggers.size());
        for (const auto& trigger : graph.triggers) hashValue(hashValue, trigger); // authored order decides
    }
    if (!graph.events.empty()) {
        string("quest-events.v1"); hashValue(hashValue, quest::eventsJson(graph.events));
    }
    std::string result(16, '0');
    constexpr char digits[] = "0123456789abcdef";
    for (std::size_t i = result.size(); i > 0; --i) { result[i - 1] = digits[hash & 15]; hash >>= 4; }
    output = std::move(result);
    return true;
}

bool isQuestPath(std::string_view path) noexcept {
    constexpr std::string_view suffix = ".quest.json";
    if (path.size() < suffix.size()) return false;
    path.remove_prefix(path.size() - suffix.size());
    for (std::size_t i = 0; i < suffix.size(); ++i) {
        const char c = path[i];
        if ((c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c) != suffix[i]) return false;
    }
    return true;
}

bool loadQuestCatalog(const std::filesystem::path& root, const Manifest& manifest,
                      QuestCatalog& output, std::string& error, const QuestNodeRegistry& registry) {
    error.clear();
    if (!validateManifest(manifest, error)) return false;
    QuestCatalog candidate;
    std::set<std::string> assetIds;
    for (const auto& asset : manifest.assets) assetIds.insert(asset.id);
    std::size_t totalBytes = 0;
    for (const auto& asset : manifest.assets) {
        if (!isQuestPath(asset.path)) continue;
        if (manifest.game.empty()) return fail(error, "Quest assets require a game document");
        if (candidate.empty()) {
            std::filesystem::path gamePath;
            if (!resolveProjectFile(root, manifest.game, gamePath, error)) return false;
        }
        if (candidate.size() >= maxQuestAssets) return fail(error, "Too many quest assets");
        std::string text;
        if (!readProjectDocument(root, asset.path, QuestGraph::maxDocumentBytes, text, error)) return false;
        totalBytes += text.size();
        if (totalBytes > maxQuestCatalogBytes) return fail(error, "Quest catalog exceeds byte limit");
        QuestGraph graph;
        if (!decodeQuestGraph(text, graph, error) || !validateQuestGraph(graph, error, &assetIds) ||
            !validateQuestExtensions(graph, registry, error, &assetIds))
            return fail(error, asset.path + ": " + error);
        if (graph.id != asset.id) return fail(error, "Quest graph ID must match manifest asset ID: " + asset.id);
        candidate.emplace(asset.id, std::move(graph));
    }
    if (!validateQuestCatalog(candidate, error)) return false;
    output = std::move(candidate);
    return true;
}

} // namespace fuhgame::project
