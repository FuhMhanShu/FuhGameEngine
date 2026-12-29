#include <fuhgame/project/quest_graph.hpp>
#include "document_validation.hpp"
#include "document_files.hpp"

#include <algorithm>
#include <cmath>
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

bool validQuestValue(const Json& value, QuestValueKind kind, const std::set<std::string>* assetIds) {
    return validValue(value, kind, assetIds);
}

const std::vector<QuestNodeDescriptor>& questNodeDescriptors() {
    // Immutable descriptor table; version 1 deliberately contains no
    // callbacks or dynamically registered extensions (QE-02C).
    static const std::vector<QuestNodeDescriptor> descriptors{
        {"start", {}, {{"next", QuestPortKind::Control, true}}},
        {"complete", {{"in", QuestPortKind::Control, true}}, {}},
        {"fail", {{"in", QuestPortKind::Control, true}}, {}}
    };
    return descriptors;
}

const QuestNodeDescriptor* questNodeDescriptor(std::string_view kind) {
    const auto& descriptors = questNodeDescriptors();
    const auto found = std::find_if(descriptors.begin(), descriptors.end(),
        [&](const auto& descriptor) { return descriptor.kind == kind; });
    return found == descriptors.end() ? nullptr : &*found;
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

    std::map<std::string, const QuestNodeDescriptor*> nodes;
    std::string entry;
    for (const auto& node : graph.nodes) {
        const auto* descriptor = questNodeDescriptor(node.kind);
        if (!validId(node.id) || !descriptor || !nodes.emplace(node.id, descriptor).second)
            return fail(error, "Invalid, duplicate or unknown quest node: " + node.id + " (" + node.kind + ")");
        if (node.kind == "start") {
            if (!entry.empty()) return fail(error, "Quest has more than one start node: " + node.id);
            entry = node.id;
        }
    }
    if (entry.empty()) return fail(error, "Quest has no start node");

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
        const auto* output = findPort(from->second->outputs, edge.from.port);
        const auto* input = findPort(to->second->inputs, edge.to.port);
        if (!output || !input || output->kind != input->kind)
            return fail(error, "Invalid port connection on quest edge: " + edge.id);
        if (!connectedOutputs.emplace(edge.from.node, edge.from.port).second)
            return fail(error, "Multiple edges on quest output: " + edge.id);
        connectedInputs.emplace(edge.to.node, edge.to.port);
        successors[edge.from.node].push_back(edge.to.node);
    }
    for (const auto& [id, descriptor] : nodes) {
        for (const auto& port : descriptor->inputs)
            if (port.required && !connectedInputs.count({id, port.id}))
                return fail(error, "Missing quest input: " + id + "." + port.id);
        for (const auto& port : descriptor->outputs)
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
    return true;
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
            name != "edges" && name != "parameters" && name != "locals")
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
        if (!exactFields(node, {"id", "kind"}) || !node.at("id").isString() || !node.at("kind").isString())
            return fail(error, "Invalid quest node fields");
        candidate.nodes.push_back({node.at("id").str, node.at("kind").str});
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
    auto text = fuhglgraphics::io::writeJson(value) + "\n";
    if (text.size() > QuestGraph::maxDocumentBytes) return fail(error, "Quest document exceeds byte limit");
    output = std::move(text);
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
                      QuestCatalog& output, std::string& error) {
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
        if (!decodeQuestGraph(text, graph, error) || !validateQuestGraph(graph, error, &assetIds))
            return fail(error, asset.path + ": " + error);
        if (graph.id != asset.id) return fail(error, "Quest graph ID must match manifest asset ID: " + asset.id);
        candidate.emplace(asset.id, std::move(graph));
    }
    output = std::move(candidate);
    return true;
}

} // namespace fuhgame::project
