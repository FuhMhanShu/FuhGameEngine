#include <fuhgame/editor/session.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include "../project/document_validation.hpp"

#include <algorithm>
#include <cmath>

namespace fuhgame::editor {
using namespace project;
using namespace project::detail;
namespace io = fuhglgraphics::io;
namespace scene = fuhglgraphics::scene;

namespace {
constexpr std::size_t requestLimit = 65536;
constexpr std::size_t logLimit = 256;
constexpr std::size_t batchLimit = 64;
constexpr std::size_t labelLimit = 128;

Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json object(std::initializer_list<std::pair<const std::string, Json>> members) {
    auto result = objectValue(); result.obj = members; return result;
}
Json vector(const std::array<double, 3>& values) {
    auto result = arrayValue();
    for (double value : values) result.arr.push_back(numberValue(value));
    return result;
}
Json placementJson(const LevelPlacement& placement) {
    return object({{"id", stringValue(placement.id)}, {"prefabAsset", stringValue(placement.prefabAssetId)},
        {"variantAsset", stringValue(placement.variantAssetId)},
        {"translation", vector(placement.transform.translation)},
        {"rotation-degrees", vector(placement.transform.rotationDegrees)}, {"scale", vector(placement.transform.scale)}});
}
bool readVector(const Json& value, std::array<double, 3>& target) {
    if (!value.isArray() || value.size() != 3) return false;
    for (std::size_t i = 0; i < 3; ++i) {
        if (!value[i].isNumber() || !std::isfinite(value[i].number)) return false;
        target[i] = value[i].number;
    }
    return true;
}
bool mutating(const std::string& tool) { return tool == "level_set_transform"; }
const char* actionName(fuhglgraphics::command::LogEntry::Action action) {
    using Action = fuhglgraphics::command::LogEntry::Action;
    return action == Action::Undo ? "undo" : action == Action::Redo ? "redo" : "execute";
}
const LevelPlacement* findPlacement(const std::vector<LevelPlacement>& placements, const std::string& id) {
    const auto found = std::find_if(placements.begin(), placements.end(), [&](const auto& item) { return item.id == id; });
    return found == placements.end() ? nullptr : &*found;
}
} // namespace

struct Session::Runtime {
    entity::Registry registry;
    scene::Node graph{"editor-root"};
    entity::SceneBindings bindings{registry};
    LevelInstance instance;
};
/// One undoable document edit: complete before/after snapshots of the level
/// document (no runtime handles), plus the selection at both points. Undo and
/// redo rematerialize through Session::replace, so a failure leaves the live
/// document untouched; the session reports it via historyFault_.
class Session::DocumentEdit final : public fuhglgraphics::command::Command {
public:
    DocumentEdit(Session& session, std::string tool, Json arguments, LevelDocument after)
        : session_(session), tool_(std::move(tool)), arguments_(std::move(arguments)),
          before_(session.level_), after_(std::move(after)), selectionBefore_(session.selection_) {}
    std::string name() const override { return tool_; }
    bool execute(std::string* err) override {
        std::string error;
        if (!session_.replace(after_, error)) { if (err) *err = error; return false; }
        selectionAfter_ = session_.selection_;
        return true;
    }
    void undo() override { restore(before_, selectionBefore_); }
    bool redo() override { return restore(after_, selectionAfter_); }
    bool toJson(Json& out) const override {
        out = object({{"cmd", stringValue(tool_)}, {"arguments", arguments_}});
        return true;
    }
private:
    bool restore(const LevelDocument& document, const std::string& selection) {
        std::string error;
        if (!session_.replace(document, error)) { session_.historyFault_ = error; return false; }
        if (findPlacement(session_.placements_, selection)) session_.selection_ = selection;
        return true;
    }
    Session& session_;
    std::string tool_;
    Json arguments_;
    LevelDocument before_, after_;
    std::string selectionBefore_, selectionAfter_;
};

Session::Session() {
    history_.setLimit(historyLimit);
    history_.setLogLimit(logLimit);
}
Session::~Session() = default;

bool Session::prepare(const LevelDocument& document, const Manifest& manifest,
    const std::filesystem::path& root, const LevelGenerators& generators,
    std::unique_ptr<Runtime>& runtime, std::vector<LevelPlacement>& placements, std::string& error) const {
    ComponentSchemas schemas;
    SceneComponentFactories factories;
    // The preview has no asset import side effects and registers only the
    // supported native transform adapter. Unsupported components fail cleanly.
    fuhglgraphics::assets::AssetDatabase database;
    auto candidate = std::make_unique<Runtime>();
    if (!registerSceneTransform(schemas, factories, error) ||
        !resolveLevel(document, manifest, generators, placements, error) ||
        !instantiateLevel(document, manifest, generators, schemas, root, database, factories,
                          candidate->bindings, candidate->graph, candidate->instance, error)) return false;
    runtime = std::move(candidate);
    return true;
}
bool Session::open(const std::filesystem::path& root, std::string& error, LevelGenerators generators) {
    Manifest manifest;
    LevelDocument document;
    std::string encoded;
    std::vector<LevelPlacement> placements;
    std::unique_ptr<Runtime> runtime;
    if (!loadManifest(root, manifest, error) || !loadStartLevel(root, manifest, document, error) ||
        !encodeLevel(document, manifest, encoded, error) ||
        !prepare(document, manifest, root, generators, runtime, placements, error)) return false;
    std::error_code fileError;
    auto canonicalRoot = std::filesystem::canonical(root, fileError);
    if (fileError) return fail(error, "Cannot resolve project root");
    root_ = std::move(canonicalRoot); manifest_ = std::move(manifest); level_ = std::move(document);
    generators_ = std::move(generators); runtime_ = std::move(runtime); placements_ = std::move(placements);
    savedDocument_ = std::move(encoded); history_.clear(); history_.clearLog();
    selection_ = placements_.empty() ? "" : placements_.front().id;
    return true;
}
bool Session::dirty() const {
    if (!runtime_) return false;
    std::string encoded, error;
    return !encodeLevel(level_, manifest_, encoded, error) || encoded != savedDocument_;
}
const scene::Node* Session::anchor(const std::string& id) const {
    if (!runtime_) return nullptr;
    auto found = runtime_->instance.placements.find(id);
    if (found == runtime_->instance.placements.end()) return nullptr;
    auto* binding = runtime_->registry.get<entity::SceneBinding>(found->second.anchor);
    return binding ? binding->node() : nullptr;
}
std::vector<std::string> Session::entityIds(const std::string& id) const {
    std::vector<std::string> ids;
    if (runtime_) {
        auto found = runtime_->instance.placements.find(id);
        if (found != runtime_->instance.placements.end())
            for (const auto& item : found->second.entities) ids.push_back(item.first);
    }
    return ids;
}
bool Session::replace(LevelDocument document, std::string& error) {
    std::unique_ptr<Runtime> runtime;
    std::vector<LevelPlacement> placements;
    if (!prepare(document, manifest_, root_, generators_, runtime, placements, error)) return false;
    runtime_ = std::move(runtime); placements_ = std::move(placements); level_ = std::move(document);
    if (!findPlacement(placements_, selection_)) selection_.clear();
    return true;
}
bool Session::commit(const std::string& tool, const Json& arguments, LevelDocument document, std::string& error) {
    std::string previous, next;
    if (!encodeLevel(level_, manifest_, previous, error) || !encodeLevel(document, manifest_, next, error)) return false;
    if (previous == next) return true; // A no-op edit adds no history entry.
    return history_.execute(std::make_unique<DocumentEdit>(*this, tool, arguments, std::move(document)), &error);
}
bool Session::step(bool undo, std::string& error) {
    historyFault_.clear();
    if (!(undo ? history_.undo(&error) : history_.redo(&error))) {
        if (!historyFault_.empty()) error = "Redo failed, document unchanged: " + historyFault_;
        return false;
    }
    if (historyFault_.empty()) return true;
    // CommandStack::undo cannot report failure. The live document is still the
    // edited state, so move the stack back to it; drop history only if even
    // that fails (the live document is kept, nothing is lost silently).
    const auto fault = historyFault_;
    if (!history_.redo()) history_.clear();
    return fail(error, "Undo failed, document unchanged: " + fault);
}
bool Session::mutate(const std::string& tool, const Json& args, const std::vector<LevelPlacement>& placements,
                     LevelDocument& document, Json& response, std::string& error) const {
    if (tool == "level_set_transform" && exactFields(args, {"id", "translation", "rotation-degrees", "scale"}) &&
        args.at("id").isString()) {
        const auto* existing = findPlacement(placements, args.at("id").str);
        if (!existing) return fail(error, "Unknown placement");
        auto placement = *existing;
        if (!readVector(args.at("translation"), placement.transform.translation) ||
            !readVector(args.at("rotation-degrees"), placement.transform.rotationDegrees) ||
            !readVector(args.at("scale"), placement.transform.scale)) return fail(error, "Expected three finite numbers per TRS field");
        auto authored = std::find_if(document.authored.begin(), document.authored.end(),
            [&](const auto& item) { return item.id == placement.id; });
        if (authored != document.authored.end()) *authored = placement;
        else {
            // Generated content is immutable; persist an explicit hybrid override.
            document.mode = LevelMode::Hybrid;
            auto change = std::find_if(document.overrides.begin(), document.overrides.end(),
                [&](const auto& item) { return item.targetId == placement.id; });
            if (change == document.overrides.end()) document.overrides.push_back({placement.id, placement});
            else change->replacement = placement;
        }
        response = placementJson(placement);
        return true;
    }
    return fail(error, "Unknown tool or invalid arguments: " + tool);
}
bool Session::batch(const Json& args, Json& response, std::string& error) {
    const auto& commands = args.at("commands");
    const bool labelled = args.contains("label");
    if (args.size() != (labelled ? 2u : 1u) || !commands.isArray() || commands.size() == 0 ||
        (labelled && (!args.at("label").isString() || args.at("label").str.size() > labelLimit)))
        return fail(error, "command_batch expects commands (1-64 entries) and an optional label (max 128 chars)");
    if (commands.size() > batchLimit) return fail(error, "command_batch accepts at most 64 commands");
    // All steps edit one working copy; nothing is materialized until every
    // step validated, then the result replaces the live scene as one edit.
    auto document = level_;
    auto placements = placements_;
    auto results = arrayValue();
    for (std::size_t i = 0; i < commands.size(); ++i) {
        const auto& entry = commands[i];
        const auto prefix = "command_batch[" + std::to_string(i) + "]: ";
        const bool hasArguments = entry.isObject() && entry.contains("arguments");
        if (!entry.isObject() || entry.size() != (hasArguments ? 2u : 1u) || !entry.at("tool").isString())
            return fail(error, prefix + "expected {\"tool\": name, \"arguments\": {...}}");
        const auto& tool = entry.at("tool").str;
        if (!mutating(tool)) return fail(error, prefix + "tool not allowed in a batch: " + tool);
        const auto arguments = hasArguments ? entry.at("arguments") : objectValue();
        if (!arguments.isObject()) return fail(error, prefix + "arguments must be an object");
        Json result;
        if ((i > 0 && !resolveLevel(document, manifest_, generators_, placements, error)) ||
            !mutate(tool, arguments, placements, document, result, error)) return fail(error, prefix + error);
        results.arr.push_back(std::move(result));
    }
    if (!commit("command_batch", args, std::move(document), error)) return false;
    response = object({{"results", results}, {"dirty", boolean(dirty())}});
    return true;
}
bool Session::call(const std::string& tool, const Json& args, Json& result, std::string& error) {
    error.clear();
    if (!runtime_) return fail(error, "No project open");
    if (!args.isObject()) return fail(error, "Arguments must be an object");
    const auto noArgs = [&] { return args.size() == 0; };
    Json response;
    if (tool == "project_info" && noArgs()) {
        auto assets = arrayValue();
        for (const auto& asset : manifest_.assets) {
            std::filesystem::path path; std::string diagnostic;
            assets.arr.push_back(object({{"id", stringValue(asset.id)}, {"path", stringValue(asset.path)},
                {"present", boolean(resolveProjectFile(root_, asset.path, path, diagnostic))}}));
        }
        response = object({{"name", stringValue(manifest_.name)}, {"projectId", stringValue(manifest_.projectId)},
            {"level", stringValue(level_.id)}, {"dirty", boolean(dirty())}, {"assets", assets}});
    } else if (tool == "level_list" && noArgs()) {
        auto list = arrayValue();
        for (const auto& item : placements_) list.arr.push_back(placementJson(item));
        response = object({{"placements", list}, {"selection", stringValue(selection_)}});
    } else if ((tool == "level_select" || tool == "level_inspect") && exactFields(args, {"id"}) && args.at("id").isString()) {
        const auto* item = findPlacement(placements_, args.at("id").str);
        if (!item) return fail(error, "Unknown placement");
        response = placementJson(*item);
        auto ids = arrayValue();
        for (const auto& id : entityIds(item->id)) ids.arr.push_back(stringValue(id));
        response.obj["entities"] = std::move(ids);
        if (tool == "level_select") selection_ = item->id;
    } else if (mutating(tool)) {
        auto document = level_;
        if (!mutate(tool, args, placements_, document, response, error) ||
            !commit(tool, args, std::move(document), error)) return false;
    } else if (tool == "command_batch") {
        if (!batch(args, response, error)) return false;
    } else if ((tool == "command_undo" || tool == "command_redo") && noArgs()) {
        if (!step(tool == "command_undo", error)) return false;
        response = object({{"dirty", boolean(dirty())}, {"selection", stringValue(selection_)},
            {"canUndo", boolean(canUndo())}, {"canRedo", boolean(canRedo())}});
    } else if (tool == "command_history" && noArgs()) {
        auto log = arrayValue();
        for (const auto& entry : history_.log())
            log.arr.push_back(object({{"sequence", numberValue(static_cast<double>(entry.sequence))},
                {"command", stringValue(entry.command)}, {"action", stringValue(actionName(entry.action))},
                {"ok", boolean(entry.ok)}, {"error", stringValue(entry.err)}}));
        auto replay = arrayValue();
        for (auto& record : replayLog()) replay.arr.push_back(std::move(record));
        response = object({{"depth", numberValue(static_cast<double>(history_.depth()))},
            {"limit", numberValue(static_cast<double>(historyLimit))},
            {"canUndo", boolean(canUndo())}, {"canRedo", boolean(canRedo())}, {"log", log}, {"replay", replay}});
    } else if (tool == "project_save" && noArgs()) {
        std::string encoded;
        if (!encodeLevel(level_, manifest_, encoded, error) ||
            !saveLevel(root_, manifest_.startLevel, level_, manifest_, error)) return false;
        savedDocument_ = std::move(encoded);
        response = object({{"dirty", boolean(false)}});
    } else return fail(error, "Unknown tool or invalid arguments: " + tool);
    result = std::move(response);
    return true;
}
bool Session::console(const std::string& line, Json& result, std::string& error) {
    if (line.size() > requestLimit) return fail(error, "Request too large");
    const auto space = line.find(' ');
    const auto name = line.substr(0, space);
    Json args = objectValue();
    if (space != std::string::npos) {
        auto json = line.substr(space + 1);
        if (!io::parseJson(json, args, &error) || !uniqueObjectKeys(json, error)) return false;
    }
    return call(name, args, result, error);
}
} // namespace fuhgame::editor
