#include <fuhgame/editor/quest_draft.hpp>
#include "../project/document_validation.hpp"
#include "../project/document_files.hpp"

#include <algorithm>
#include <utility>

namespace fuhgame::editor {
using namespace project;
using namespace project::detail;
namespace io = fuhglgraphics::io;
namespace fs = std::filesystem;

namespace {
Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
const AssetReference* asset(const Manifest& manifest, const std::string& id) {
    const auto found = std::find_if(manifest.assets.begin(), manifest.assets.end(),
        [&](const auto& entry) { return entry.id == id; });
    return found == manifest.assets.end() ? nullptr : &*found;
}
bool validate(const std::string& text, const Manifest& manifest, const QuestNodeRegistry& registry,
              QuestGraph& graph, std::string& error) {
    std::set<std::string> assetIds;
    for (const auto& entry : manifest.assets) assetIds.insert(entry.id);
    return decodeQuestGraph(text, graph, error) && validateQuestGraph(graph, error, &assetIds) &&
           validateQuestExtensions(graph, registry, error, &assetIds);
}
bool canonical(const Json& document, const Manifest& manifest, const QuestNodeRegistry& registry,
               const std::string& id, std::string& output, std::string& error) {
    QuestGraph graph;
    if (!validate(io::writeJson(document, 0), manifest, registry, graph, error)) return false;
    if (!id.empty() && id != graph.id) return fail(error, "Quest graph ID must match its registered asset");
    return encodeQuestGraph(graph, output, error);
}

// Check the whole on-disk catalog and the byte limit with one candidate
// replacement (or a new asset). Use actual file sizes, not just normalized JSON.
bool catalogFits(const fs::path& root, const Manifest& manifest, const QuestNodeRegistry& registry,
                 const std::string& id, std::size_t bytes, bool creating, std::string& error) {
    QuestCatalog catalog;
    if (!loadQuestCatalog(root, manifest, catalog, error, registry)) return false;
    if (creating && catalog.size() >= maxQuestAssets) return fail(error, "Too many quest assets");
    for (const auto& entry : manifest.assets) {
        if (!isQuestPath(entry.path) || entry.id == id) continue;
        std::string contents;
        if (!readProjectDocument(root, entry.path, QuestGraph::maxDocumentBytes, contents, error)) return false;
        bytes += contents.size();
        if (bytes > maxQuestCatalogBytes) return fail(error, "Quest catalog exceeds byte limit");
    }
    return true;
}

Json descriptorJson(const QuestNodeDescriptor& descriptor) {
    auto entry = objectValue(), inputs = arrayValue(), outputs = arrayValue(), fields = arrayValue();
    const auto ports = [](const auto& source, Json& destination) {
        for (const auto& port : source) {
            auto value = objectValue();
            value.obj = {{"id", stringValue(port.id)}, {"kind", stringValue("control")}, {"required", boolean(port.required)}};
            destination.arr.push_back(std::move(value));
        }
    };
    ports(descriptor.inputs, inputs); ports(descriptor.outputs, outputs);
    for (const auto& field : descriptor.fields) {
        auto value = objectValue();
        value.obj = {{"id", stringValue(field.id)}, {"kind", stringValue(field.kind == QuestNodeFieldKind::BooleanDeclaration
                                                                        ? "boolean-declaration" : field.kind == QuestNodeFieldKind::PositiveTicks ? "positive-ticks" :
                                                                          field.kind == QuestNodeFieldKind::ActionInvocation ? "action-invocation" :
                                                                          field.kind == QuestNodeFieldKind::Config ? "config" : "condition-document")}};
        fields.arr.push_back(std::move(value));
    }
    entry.obj = {{"kind", stringValue(descriptor.kind)}, {"inputs", std::move(inputs)}, {"outputs", std::move(outputs)}, {"fields", std::move(fields)}};
    if (!descriptor.dynamicOutputs.empty()) entry.obj["dynamicOutputs"] = stringValue(descriptor.dynamicOutputs);
    return entry;
}

// Apply one structural operation to a private JSON candidate. No implicit
// incident-edge deletion: a caller must explicitly remove/rewire connections.
// The final strict graph codec validates all kinds, ports, cycles and IDs.
// The guided operations below keep the graph complete on their own.
bool applyOperation(Json& graph, const Json& operation, const quests::Palette& palette, std::string& error) {
    if (!operation.at("op").isString()) return fail(error, "Quest batch operation needs op");
    const auto& op = operation.at("op").str;
    const auto words = [&](std::initializer_list<const char*> names) {
        std::size_t count = 1;
        for (const auto* name : names) { ++count; if (!operation.at(name).isString()) return false; }
        return operation.size() == count;
    };
    if (op == "node_insert") {
        std::string inserted;
        return words({"edge", "kind"}) ? quests::insertNode(graph, operation.at("edge").str, operation.at("kind").str, palette, inserted, error) :
                                         fail(error, "node_insert needs edge and kind");
    }
    if (op == "node_delete") return words({"id"}) ? quests::deleteNode(graph, operation.at("id").str, error) : fail(error, "node_delete needs id");
    if (op == "node_configure")
        return exactFields(operation, {"op", "node"}) && operation.at("node").at("id").isString() && operation.at("node").at("kind").isString() ?
            quests::configureNode(graph, operation.at("node"), error) : fail(error, "node_configure needs a complete node");
    if (op == "connect") return words({"edge", "target"}) ? quests::connect(graph, operation.at("edge").str, operation.at("target").str, error) : fail(error, "connect needs edge and target");
    if (op == "field_set") return words({"node", "path", "value"}) ? quests::setField(graph, operation.at("node").str, operation.at("path").str, operation.at("value").str, palette, error) :
                                                                   fail(error, "field_set needs node, path and value");
    if (op == "entry_add") return words({"node", "path"}) ? quests::addEntry(graph, operation.at("node").str, operation.at("path").str, palette, error) : fail(error, "entry_add needs node and path");
    if (op == "entry_remove") return words({"node", "path"}) ? quests::removeEntry(graph, operation.at("node").str, operation.at("path").str, error) : fail(error, "entry_remove needs node and path");
    if (op == "layout_set") {
        if (!exactFields(operation, {"op", "places"}) || !operation.at("places").isObject()) return fail(error, "layout_set needs places");
        graph.obj["layout"] = operation.at("places"); // {} lays everything out automatically again
        return true;
    }
    if (op == "set_triggers" || op == "set_events") {
        if (!exactFields(operation, {"op", "values"}) || !operation.at("values").isArray()) return fail(error, "Quest starts and events must be an array");
        const auto* name = op == "set_triggers" ? "triggers" : "events";
        if (operation.at("values").arr.empty()) graph.obj.erase(name); else graph.obj[name] = operation.at("values");
        return true;
    }
    if (op == "set_parameters" || op == "set_locals") {
        if (!exactFields(operation, {"op", "values"}) || !operation.at("values").isArray())
            return fail(error, "Quest declarations must be an array");
        graph.obj[op == "set_parameters" ? "parameters" : "locals"] = operation.at("values");
        return true;
    }
    if (op == "set_revision") {
        if (!exactFields(operation, {"op", "revision"}) || !operation.at("revision").isNumber())
            return fail(error, "Quest revision must be a number");
        graph.obj["revision"] = operation.at("revision");
        return true;
    }
    const bool node = op == "node_add" || op == "node_replace" || op == "node_remove";
    const bool edge = op == "edge_add" || op == "edge_replace" || op == "edge_remove";
    if (!node && !edge) return fail(error, "Unknown quest batch operation: " + op);
    auto& entries = graph.obj[node ? "nodes" : "edges"].arr;
    const bool remove = op == "node_remove" || op == "edge_remove";
    const bool add = op == "node_add" || op == "edge_add";
    const char* field = node ? "node" : "edge";
    if (remove) {
        if (!exactFields(operation, {"op", "id"}) || !operation.at("id").isString())
            return fail(error, "Quest removal needs a stable ID");
    } else if (!exactFields(operation, {"op", field}) || !operation.at(field).isObject() ||
               !operation.at(field).at("id").isString()) return fail(error, "Quest add/replace needs an object with a stable ID");
    const auto& id = (remove ? operation.at("id") : operation.at(field).at("id")).str;
    if (!validId(id)) return fail(error, "Invalid quest node or edge ID: " + id);
    const auto found = std::find_if(entries.begin(), entries.end(), [&](const Json& value) { return value.at("id").str == id; });
    if (add) {
        if (found != entries.end()) return fail(error, "Duplicate quest node or edge: " + id);
        // Temporary candidates are bounded as well; delete before adding if
        // working at the full size limit.
        if (entries.size() >= (node ? QuestGraph::maxNodes : QuestGraph::maxEdges))
            return fail(error, "Quest batch exceeds graph size limit");
        entries.push_back(operation.at(field));
    } else {
        if (found == entries.end()) return fail(error, "Unknown quest node or edge: " + id);
        if (remove) entries.erase(found);
        else *found = operation.at(field);
    }
    return true;
}
} // namespace

void QuestDraft::reset() {
    assetId_.clear(); relativePath_.clear(); diskBytes_.clear(); definition_.clear(); saved_.clear();
    undo_.clear(); redo_.clear();
}
void QuestDraft::remember(std::vector<std::string>& history, const std::string& definition) {
    history.push_back(definition);
    if (history.size() > historyLimit) history.erase(history.begin());
}

bool QuestDraft::createTemplate(const fs::path& root, const Manifest& manifest, const QuestNodeRegistry& registry,
                                const std::string& id, Manifest& output, std::string& error, const Json& definition) {
    if (!validId(id) || id.size() > 64) return fail(error, "Quest asset ID must be stable (max 64 characters)");
    fs::path gamePath;
    if (manifest.game.empty()) return fail(error, "Quest assets require a game document");
    if (!resolveProjectFile(root, manifest.game, gamePath, error)) return false;
    const auto path = "quests/" + id + ".quest.json";
    Manifest candidate = manifest;
    candidate.assets.push_back({id, path, "", {}, {}});
    QuestGraph graph;
    graph.id = id;
    graph.nodes = {{"start", "start"}, {"complete", "complete"}};
    graph.edges = {{"next", {"start", "next"}, {"complete", "in"}}};
    std::string text;
    if (!validateManifest(candidate, error) || !(definition.isNull() ? encodeQuestGraph(graph, text, error) : canonical(definition, candidate, registry, id, text, error)) ||
        !catalogFits(root, manifest, registry, id, text.size(), true, error)) return false;
    std::error_code fileError;
    const auto canonicalRoot = fs::canonical(root, fileError);
    if (fileError) return fail(error, "Cannot resolve project root");
    const auto folder = canonicalRoot / "quests";
    const auto status = fs::symlink_status(folder, fileError);
    if (fileError && fileError != std::errc::no_such_file_or_directory)
        return fail(error, "Cannot inspect quests folder");
    if (fs::exists(status) && !fs::is_directory(status)) return fail(error, "Quests folder must be a real directory, not a link");
    fileError.clear();
    fs::create_directory(folder, fileError);
    if (fileError || fs::canonical(folder, fileError) != folder || fileError)
        return fail(error, "Quests folder must be inside the project and not linked");
    const auto filename = id + ".quest.json";
    for (fs::directory_iterator it(folder, fileError), end; !fileError && it != end; it.increment(fileError)) {
        auto existing = it->path().filename().u8string();
        for (auto& ch : existing) if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
        if (existing == filename) return fail(error, "Quest file already exists: " + path);
    }
    if (fileError) return fail(error, "Cannot inspect quests folder");
    if (!createProjectDocument(canonicalRoot, path, text, error)) return false;
    output = std::move(candidate);
    return true;
}

Json QuestDraft::definition() const {
    Json document;
    io::parseJson(definition_, document);
    return document;
}

bool QuestDraft::snapshot(Json& result, std::string& error) const {
    auto response = objectValue();
    Json document;
    if (!assetId_.empty() && !io::parseJson(definition_, document, &error)) return false;
    response.obj = {{"asset", stringValue(assetId_)}, {"path", stringValue(relativePath_)}, {"definition", std::move(document)},
                    {"dirty", boolean(dirty())}, {"canUndo", boolean(!undo_.empty())}, {"canRedo", boolean(!redo_.empty())}};
    result = std::move(response);
    error.clear();
    return true;
}

bool QuestDraft::edit(const Manifest& manifest, const QuestNodeRegistry& registry, const Json& candidate, std::string& error) {
    std::string encoded;
    if (!canonical(candidate, manifest, registry, assetId_, encoded, error)) return false;
    if (encoded == definition_) return true; // no-op preserves redo
    remember(undo_, definition_);
    definition_ = std::move(encoded);
    redo_.clear();
    return true;
}

bool QuestDraft::save(const fs::path& root, const Manifest& manifest, const QuestNodeRegistry& registry, std::string& error) {
    const auto* current = asset(manifest, assetId_);
    Manifest disk;
    if (!current || current->path != relativePath_ || !loadManifest(root, disk, error))
        return fail(error, "Quest asset mapping changed or manifest is unreadable");
    const auto* stored = asset(disk, assetId_);
    if (!stored || stored->path != relativePath_ || disk.projectId != manifest.projectId || disk.modules != manifest.modules)
        return fail(error, "Quest asset mapping or native modules changed on disk; reopen the project");
    std::string bytes;
    if (!readProjectDocument(root, relativePath_, QuestGraph::maxDocumentBytes, bytes, error)) return false;
    if (bytes != diskBytes_) return fail(error, "Quest file changed on disk; save refused");
    QuestGraph checked;
    if (!validate(definition_, manifest, registry, checked, error) ||
        !validate(definition_, disk, registry, checked, error) ||
        !catalogFits(root, disk, registry, assetId_, definition_.size(), false, error)) return false;
    if (!dirty()) return true;
    if (!writeProjectDocument(root, relativePath_, definition_, error)) return false;
    diskBytes_ = definition_;
    saved_ = definition_;
    return true;
}

bool QuestDraft::call(const fs::path& root, const Manifest& manifest, const QuestNodeRegistry& registry,
                      const std::string& tool, const Json& args, Json& result, std::string& error, const quests::Palette& palette) {
    error.clear();
    if (tool == "quest_list" && exactFields(args, {})) {
        auto response = arrayValue();
        for (const auto& entry : manifest.assets) if (isQuestPath(entry.path)) {
            auto value = objectValue();
            value.obj = {{"id", stringValue(entry.id)}, {"path", stringValue(entry.path)}};
            response.arr.push_back(std::move(value));
        }
        result = std::move(response);
        return true;
    }
    if (tool == "quest_node_catalog" && exactFields(args, {})) {
        auto response = arrayValue();
        for (const auto& descriptor : questNodeDescriptors()) {
            auto value = descriptorJson(descriptor);
            if (descriptor.kind == "wait-event") {
                auto events = arrayValue();
                for (const auto& [id, event] : registry.eventSchemas().descriptors()) {
                    auto item = objectValue(), names = objectValue();
                    for (const auto& [name, type] : event.fields)
                        names.obj[name] = stringValue(type == QuestValueKind::Boolean ? "boolean" : type == QuestValueKind::Integer ? "integer" :
                            type == QuestValueKind::Number ? "number" : type == QuestValueKind::String ? "string" : "asset-id");
                    item.obj = {{"id", stringValue(id)}, {"version", numberValue(event.version)}, {"fields", std::move(names)}};
                    events.arr.push_back(std::move(item));
                }
                value.obj["events"] = std::move(events);
            }
            if (descriptor.kind == "choice") {
                auto strategies = arrayValue();
                for (const auto& id : registry.strategies()) strategies.arr.push_back(stringValue(id));
                value.obj["nativeStrategies"] = std::move(strategies);
            }
            if (descriptor.kind == "guard" || descriptor.kind == "action") {
                // Data-only capability discovery for condition/action inspectors.
                auto schemas = arrayValue();
                const auto appendMetadata = [&](const auto& entries) {
                    for (const auto& [id, schema] : entries) {
                        auto metadata = objectValue(), parameters = objectValue();
                        for (const auto& [name, type] : schema.parameters) {
                            const char* token = nullptr;
                            switch (type) {
                            case QuestValueKind::Boolean: token = "boolean"; break;
                            case QuestValueKind::Integer: token = "integer"; break;
                            case QuestValueKind::Number: token = "number"; break;
                            case QuestValueKind::String: token = "string"; break;
                            case QuestValueKind::AssetId: token = "asset-id"; break;
                            }
                            parameters.obj[name] = stringValue(token);
                        }
                        metadata.obj = {{"id", stringValue(id)}, {"version", numberValue(schema.version)},
                                        {"parameters", std::move(parameters)}};
                        schemas.arr.push_back(std::move(metadata));
                    }
                };
                if (descriptor.kind == "guard") appendMetadata(registry.conditionSchemas().descriptors());
                else appendMetadata(registry.actionSchemas().descriptors());
                value.obj[descriptor.kind == "guard" ? "predicates" : "actions"] = std::move(schemas);
            }
            response.arr.push_back(std::move(value));
        }
        for (const auto& [id, descriptor] : registry.descriptors()) {
            auto value = descriptorJson(*questNodeDescriptor(descriptor.kind));
            auto extension = objectValue();
            extension.obj = {{"id", stringValue(id)}, {"version", numberValue(descriptor.version)}};
            value.obj["extension"] = std::move(extension);
            response.arr.push_back(std::move(value));
        }
        result = std::move(response);
        return true;
    }
    if (tool == "quest_validate" && (exactFields(args, {}) || exactFields(args, {"definition"}))) {
        const auto text = args.contains("definition") ? io::writeJson(args.at("definition"), 0) : definition_;
        QuestGraph graph;
        std::string fingerprint;
        if (!validate(text, manifest, registry, graph, error) || !questGraphFingerprint(graph, fingerprint, error)) return false;
        auto response = objectValue();
        auto warnings = arrayValue();
        for (const auto& warning : quests::review(graph, palette.texts)) {
            auto item = objectValue();
            item.obj = {{"node", stringValue(warning.node)}, {"text", stringValue(warning.text)}};
            warnings.arr.push_back(std::move(item));
        }
        response.obj = {{"valid", boolean(true)}, {"warnings", std::move(warnings)}, {"fingerprint", stringValue(fingerprint)}, {"id", stringValue(graph.id)}};
        result = std::move(response);
        return true;
    }
    if (tool == "quest_open" && exactFields(args, {"asset"}) && args.at("asset").isString()) {
        if (dirty()) return fail(error, "Save or explicitly discard the unsaved quest before opening another");
        const auto id = args.at("asset").str;
        const auto* entry = asset(manifest, id);
        QuestCatalog catalog;
        if (!entry || !isQuestPath(entry->path)) return fail(error, "Unknown registered quest asset: " + id);
        if (!loadQuestCatalog(root, manifest, catalog, error, registry)) return false;
        std::string bytes, encoded, checkedEncoding;
        QuestGraph graph;
        if (!readProjectDocument(root, entry->path, QuestGraph::maxDocumentBytes, bytes, error) ||
            !validate(bytes, manifest, registry, graph, error) ||
            !encodeQuestGraph(graph, encoded, error) ||
            !encodeQuestGraph(catalog.at(id), checkedEncoding, error)) return false;
        if (encoded != checkedEncoding) return fail(error, "Quest file changed while opening; retry");
        reset();
        assetId_ = id; relativePath_ = entry->path; diskBytes_ = std::move(bytes);
        definition_ = std::move(encoded); saved_ = definition_;
    } else if (tool == "quest_form" && exactFields(args, {"node"}) && args.at("node").isString()) {
        auto rows = arrayValue();
        static constexpr const char* kinds[] = {"header", "id", "text", "integer", "number", "boolean", "select", "source", "condition"};
        for (const auto& field : quests::form(definition(), args.at("node").str, palette)) {
            auto row = objectValue(), choices = arrayValue();
            for (const auto& choice : field.choices) choices.arr.push_back(stringValue(choice));
            row.obj = {{"path", stringValue(field.path)}, {"label", stringValue(field.label)}, {"value", stringValue(field.value)},
                       {"kind", stringValue(kinds[std::size_t(field.kind)])}, {"required", boolean(field.required)}, {"choices", std::move(choices)},
                       {"growable", boolean(field.growable)}, {"removable", boolean(field.removable)}};
            rows.arr.push_back(std::move(row));
        }
        result = std::move(rows);
        return true;
    } else if (tool == "quest_layout" && exactFields(args, {})) {
        auto places = objectValue();
        if (!assetId_.empty()) for (const auto& [id, at] : quests::layout(definition())) {
            auto place = arrayValue();
            place.arr = {numberValue(at.x), numberValue(at.y)};
            places.obj[id] = std::move(place);
        }
        result = std::move(places);
        return true;
    } else if (tool == "quest_inspect" && exactFields(args, {})) {
        return snapshot(result, error);
    } else if (tool == "quest_close" && exactFields(args, {"discard"}) && args.at("discard").isBool()) {
        if (dirty() && !args.at("discard").boolean) return fail(error, "Unsaved quest; explicit discard required");
        reset();
    } else {
        if (assetId_.empty()) return fail(error, "Open a registered quest first");
        if (tool == "quest_replace" && exactFields(args, {"definition"}) && args.at("definition").isObject()) {
            if (!edit(manifest, registry, args.at("definition"), error)) return false;
        } else if (tool == "quest_batch" && exactFields(args, {"operations"}) && args.at("operations").isArray()) {
            const auto& operations = args.at("operations").arr;
            if (operations.empty() || operations.size() > maxOperations) return fail(error, "Quest batch needs 1..128 operations");
            Json candidate;
            if (!io::parseJson(definition_, candidate, &error)) return false;
            for (std::size_t i = 0; i < operations.size(); ++i)
                if (!applyOperation(candidate, operations[i], palette, error))
                    return fail(error, "Quest operation " + std::to_string(i + 1) + ": " + error);
            if (!edit(manifest, registry, candidate, error)) return false;
        } else if ((tool == "quest_undo" || tool == "quest_redo") && exactFields(args, {})) {
            auto& from = tool == "quest_undo" ? undo_ : redo_;
            auto& to = tool == "quest_undo" ? redo_ : undo_;
            if (from.empty()) return fail(error, "No quest edit to undo or redo");
            QuestGraph checked;
            if (!validate(from.back(), manifest, registry, checked, error)) return false;
            remember(to, definition_);
            definition_ = std::move(from.back()); from.pop_back();
        } else if (tool == "quest_save" && exactFields(args, {})) {
            if (!save(root, manifest, registry, error)) return false;
        } else return fail(error, "Unknown quest tool or invalid arguments");
    }
    return snapshot(result, error);
}

} // namespace fuhgame::editor
