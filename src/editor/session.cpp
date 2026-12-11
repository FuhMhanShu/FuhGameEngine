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
constexpr std::size_t historyLimit = 32;
constexpr std::size_t requestLimit = 65536;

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
void pushHistory(std::vector<LevelDocument>& history, LevelDocument document) {
    if (history.size() == historyLimit) history.erase(history.begin());
    history.push_back(std::move(document));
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
Session::Session() = default;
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
    savedDocument_ = std::move(encoded); undo_.clear(); redo_.clear();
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
bool Session::edit(LevelDocument document, std::string& error) {
    std::string previous, next;
    if (!encodeLevel(level_, manifest_, previous, error) || !encodeLevel(document, manifest_, next, error)) return false;
    if (previous == next) return true;
    auto old = level_;
    if (!replace(std::move(document), error)) return false;
    pushHistory(undo_, std::move(old)); redo_.clear();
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
    } else if (tool == "level_set_transform" && exactFields(args, {"id", "translation", "rotation-degrees", "scale"}) &&
               args.at("id").isString()) {
        const auto* existing = findPlacement(placements_, args.at("id").str);
        if (!existing) return fail(error, "Unknown placement");
        auto placement = *existing;
        if (!readVector(args.at("translation"), placement.transform.translation) ||
            !readVector(args.at("rotation-degrees"), placement.transform.rotationDegrees) ||
            !readVector(args.at("scale"), placement.transform.scale)) return fail(error, "Expected three finite numbers per TRS field");
        auto document = level_;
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
        if (!edit(std::move(document), error)) return false;
        response = placementJson(placement);
    } else if ((tool == "command_undo" || tool == "command_redo") && noArgs()) {
        auto& from = tool == "command_undo" ? undo_ : redo_;
        auto& to = tool == "command_undo" ? redo_ : undo_;
        if (from.empty()) return fail(error, "No command in history");
        auto old = level_;
        if (!replace(from.back(), error)) return false;
        from.pop_back(); pushHistory(to, std::move(old));
        response = object({{"dirty", boolean(dirty())}});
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
