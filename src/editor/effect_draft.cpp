#include <fuhgame/editor/effect_draft.hpp>
#include "../project/document_validation.hpp"
#include "../project/document_files.hpp"

#include <algorithm>
#include <utility>

namespace fuhgame::editor {
using namespace project;
using namespace project::detail;
namespace io = fuhglgraphics::io;

namespace {
const AssetReference* asset(const Manifest& manifest, const std::string& id) {
    const auto found = std::find_if(manifest.assets.begin(), manifest.assets.end(),
        [&](const AssetReference& entry) { return entry.id == id; });
    return found == manifest.assets.end() ? nullptr : &*found;
}
Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
bool documentJson(const EffectDefinition& definition, Json& output, std::string& error) {
    std::string text;
    return encodeEffectDefinition(definition, text, error) && io::parseJson(text, output, &error);
}
}

void EffectDraft::reset() {
    assetId_.clear(); relativePath_.clear(); diskBytes_.clear();
    definition_ = {}; saved_ = {};
    undo_.clear(); redo_.clear();
}

void EffectDraft::remember(std::vector<EffectDefinition>& history, const EffectDefinition& definition) {
    history.push_back(definition);
    if (history.size() > historyLimit) history.erase(history.begin());
}

bool EffectDraft::snapshot(Json& result, std::string& error) const {
    Json response = objectValue(), document;
    if (!assetId_.empty() && !documentJson(definition_, document, error)) return false;
    response.obj = {{"asset", stringValue(assetId_)}, {"definition", std::move(document)},
                    {"dirty", boolean(dirty())}, {"canUndo", boolean(!undo_.empty())},
                    {"canRedo", boolean(!redo_.empty())}};
    result = std::move(response);
    error.clear();
    return true;
}

bool EffectDraft::edit(const std::filesystem::path& root, const Manifest& manifest,
                       const Json& document, std::string& error) {
    EffectDefinition candidate;
    // The full versioned recipe validator is the sole authority, including
    // ranges, finite values, layer IDs and type-compatible asset references.
    if (!decodeEffectDefinition(io::writeJson(document, 0), candidate, error) ||
        !validateEffectDefinitionReferences(root, manifest, candidate, error)) return false;
    if (candidate == definition_) return true; // no-op preserves redo history
    remember(undo_, definition_);
    definition_ = std::move(candidate);
    redo_.clear();
    return true;
}

bool EffectDraft::save(const std::filesystem::path& root, const Manifest& manifest, std::string& error) {
    // Refuse to save to a reassigned asset or over independently edited bytes.
    // The shared writer performs the atomic replacement and path checks.
    const auto* current = asset(manifest, assetId_);
    Manifest diskManifest;
    if (!current || current->path != relativePath_ ||
        !loadManifest(root, diskManifest, error)) return fail(error, "Effect asset mapping changed or manifest is unreadable");
    const auto* stored = asset(diskManifest, assetId_);
    if (!stored || stored->path != relativePath_)
        return fail(error, "Effect asset mapping changed on disk; reopen the recipe");
    std::string bytes;
    if (!readProjectDocument(root, relativePath_, EffectDefinition::maxDocumentBytes, bytes, error)) return false;
    if (bytes != diskBytes_) return fail(error, "Effect recipe changed on disk; save refused");
    if (!validateEffectDefinitionReferences(root, manifest, definition_, error) ||
        !validateEffectDefinitionReferences(root, diskManifest, definition_, error)) return false;
    if (!dirty()) return true;
    std::string encoded;
    if (!encodeEffectDefinition(definition_, encoded, error) ||
        !saveEffectDefinition(root, diskManifest, assetId_, definition_, error)) return false;
    diskBytes_ = std::move(encoded);
    saved_ = definition_;
    return true;
}

bool EffectDraft::call(const std::filesystem::path& root, const Manifest& manifest,
                       const std::string& tool, const Json& args, Json& result, std::string& error) {
    error.clear();
    if (tool == "effect_open" && exactFields(args, {"asset"}) && args.at("asset").isString()) {
        if (dirty()) return fail(error, "Save or explicitly discard the unsaved effect before opening another");
        const auto id = args.at("asset").str;
        const auto* entry = asset(manifest, id);
        EffectDefinition loaded, checked;
        std::string bytes;
        if (!entry || !loadEffectDefinition(root, manifest, id, loaded, error))
            return fail(error, error.empty() ? "Unknown registered effect asset" : error);
        // Keep the exact original bytes, not just a semantic version, for
        // detecting external changes before saving; do not rewrite on open.
        if (!readProjectDocument(root, entry->path, EffectDefinition::maxDocumentBytes, bytes, error) ||
            !decodeEffectDefinition(bytes, checked, error)) return false;
        if (!(checked == loaded)) return fail(error, "Effect changed while opening; retry");
        reset();
        assetId_ = id; relativePath_ = entry->path; diskBytes_ = std::move(bytes);
        definition_ = std::move(loaded); saved_ = definition_;
    } else if (tool == "effect_inspect" && exactFields(args, {})) {
        return snapshot(result, error);
    } else if (tool == "effect_close" && exactFields(args, {"discard"}) && args.at("discard").isBool()) {
        if (dirty() && !args.at("discard").boolean) return fail(error, "Unsaved effect; explicit discard required");
        reset();
    } else {
        if (assetId_.empty()) return fail(error, "Open a registered effect first");
        if (tool == "effect_replace" && exactFields(args, {"definition"}) && args.at("definition").isObject()) {
            if (!edit(root, manifest, args.at("definition"), error)) return false;
        } else if (tool == "effect_patch_layer" && exactFields(args, {"layer", "changes"}) &&
                   args.at("layer").isString() && args.at("changes").isObject()) {
            Json document;
            if (!documentJson(definition_, document, error)) return false;
            auto& layers = document.obj["layers"].arr;
            const auto found = std::find_if(layers.begin(), layers.end(), [&](const Json& layer) {
                return layer.at("id").str == args.at("layer").str;
            });
            if (found == layers.end()) return fail(error, "Unknown effect layer ID");
            // Stable layer identity/kind cannot be accidentally changed by a
            // slider. The expert replacement command can restructure layers.
            for (const auto& member : args.at("changes").obj) {
                const auto& key = member.first;
                if (key == "id" || key == "kind") return fail(error, "Layer identity and kind cannot be patched");
                if ((key == "asset" || key == "emitter") && member.second.isNull()) {
                    found->obj.erase(key);
                } else if (key == "emitter" && member.second.isObject()) {
                    if (!found->contains("emitter")) found->obj[key] = objectValue();
                    for (const auto& parameter : member.second.obj)
                        found->obj[key].obj[parameter.first] = parameter.second;
                } else found->obj[key] = member.second;
            }
            if (!edit(root, manifest, document, error)) return false;
        } else if ((tool == "effect_undo" || tool == "effect_redo") && exactFields(args, {})) {
            auto& from = tool == "effect_undo" ? undo_ : redo_;
            auto& to = tool == "effect_undo" ? redo_ : undo_;
            if (from.empty()) return fail(error, "No effect edit to undo or redo");
            if (!validateEffectDefinitionReferences(root, manifest, from.back(), error)) return false;
            remember(to, definition_);
            definition_ = std::move(from.back()); from.pop_back();
        } else if (tool == "effect_save" && exactFields(args, {})) {
            if (!save(root, manifest, error)) return false;
        } else return fail(error, "Unknown effect tool or invalid arguments");
    }
    return snapshot(result, error);
}

} // namespace fuhgame::editor
