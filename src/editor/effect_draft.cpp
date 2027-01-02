#include <fuhgame/editor/effect_draft.hpp>
#include <fuhgame/project/effect_assets.hpp>
#include "../project/document_validation.hpp"
#include "../project/document_files.hpp"

#include <algorithm>
#include <cmath>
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
        } else if (tool == "effect_set_timeline" && exactFields(args, {"duration", "loop"}) &&
                   args.at("duration").isNumber() && args.at("loop").isBool()) {
            // Keep every authored window exactly as written. In particular,
            // shortening the duration must not silently trim or delete layers.
            Json document;
            if (!documentJson(definition_, document, error)) return false;
            document.obj["duration"] = args.at("duration");
            document.obj["loop"] = args.at("loop");
            if (!edit(root, manifest, document, error)) return false;
        } else if (tool == "effect_patch_layer" && exactFields(args, {"layer", "changes"}) &&
                   args.at("layer").isString() && args.at("changes").isObject()) {
            Json document;
            if (!documentJson(definition_, document, error)) return false;
            auto& layers = document.obj["layers"].arr;
            const auto found = std::find_if(layers.begin(), layers.end(), [&](const Json& layer) {
                return layer.at("id").str == args.at("layer").str;
            });
            if (found == layers.end()) return fail(error, "Unknown effect layer ID");
            // New explicit asset assignments must be compatible with the
            // same source-type classifier used by the import catalog. Keep
            // legacy unchanged references editable; the catalog still checks
            // every reference, freshness and decoded bytes on load.
            const auto& requestedAsset = args.at("changes").at("asset");
            if (requestedAsset.isString() && !requestedAsset.str.empty() &&
                requestedAsset.str != found->at("asset").str) {
                const auto* reference = asset(manifest, requestedAsset.str);
                const auto layerIndex = std::size_t(found - layers.begin());
                if (!reference || !isImportedEffectReferenceCompatible(
                        definition_.layers[layerIndex].kind, *reference))
                    return fail(error, "Effect layer asset has an incompatible source type: " + requestedAsset.str);
            }
            // Stable layer identity/kind cannot be accidentally changed by a
            // slider. The expert replacement command can restructure layers.
            for (const auto& member : args.at("changes").obj) {
                const auto& key = member.first;
                if (key == "id" || key == "kind") return fail(error, "Layer identity and kind cannot be patched");
                if ((key == "asset" || key == "emitter" || key == "ribbon" || key == "sound") && member.second.isNull()) {
                    found->obj.erase(key);
                } else if ((key == "emitter" || key == "sound") && member.second.isObject()) {
                    if (!found->contains(key)) found->obj[key] = objectValue();
                    for (const auto& parameter : member.second.obj)
                        found->obj[key].obj[parameter.first] = parameter.second;
                } else found->obj[key] = member.second;
            }
            if (!edit(root, manifest, document, error)) return false;
        } else if (tool == "effect_add_layer" && args.at("id").isString() && args.at("kind").isString()) {
            // Decals, meshes and sounds are nothing without their registered file.
            // Other starters remain reference-free; reject unexpected fields atomically.
            const auto& kind = args.at("kind").str;
            const auto referenced = kind == "decal" ? EffectLayerKind::Decal : kind == "mesh" ? EffectLayerKind::Mesh : EffectLayerKind::Sound;
            const bool needsAsset = kind == "decal" || kind == "mesh" || kind == "sound";
            if (needsAsset ? !exactFields(args, {"id", "kind", "asset"}) :
                        !exactFields(args, {"id", "kind"}))
                return fail(error, "Decal, mesh and sound layers require an asset; other starter layers accept only id and kind");
            auto candidate = definition_;
            EffectLayer layer;
            layer.id = args.at("id").str;
            if (kind == "particles") layer.kind = EffectLayerKind::Particles;
            else if (kind == "light") layer.kind = EffectLayerKind::Light;
            else if (kind == "shake") layer.kind = EffectLayerKind::Shake;
            else if (kind == "fire") layer.kind = EffectLayerKind::Fire;
            else if (kind == "haze") layer.kind = EffectLayerKind::Haze;
            else if (kind == "trail") {
                layer.kind = EffectLayerKind::Trail;
                layer.ribbon = starterEffectRibbon();
            } else if (needsAsset) {
                const auto& requested = args.at("asset");
                if (!requested.isString() || requested.str.empty())
                    return fail(error, "A " + kind + " layer requires a registered asset ID");
                const auto* reference = asset(manifest, requested.str);
                if (!reference || !isImportedEffectReferenceCompatible(referenced, *reference))
                    return fail(error, "Effect layer asset has an incompatible source type: " + requested.str);
                layer.kind = referenced;
                layer.assetId = requested.str;
            } else return fail(error, "New starter layer kind must be particles, light, trail, shake, fire, haze, decal, mesh or sound");
            layer.end = candidate.duration;
            layer.size = layer.kind == EffectLayerKind::Particles ? 0.25 : layer.kind == EffectLayerKind::Shake ? 10.0 :
                         layer.kind == EffectLayerKind::Haze ? 3.0 : 1.0;
            if (layer.kind == EffectLayerKind::Shake) layer.intensity = 0.5;
            candidate.layers.push_back(std::move(layer));
            Json document;
            if (!documentJson(candidate, document, error) || !edit(root, manifest, document, error)) return false;
        } else if ((tool == "effect_remove_layer" && exactFields(args, {"layer"})) ||
                   (tool == "effect_move_layer" && exactFields(args, {"layer", "index"}))) {
            if (!args.at("layer").isString()) return fail(error, "Layer ID must be a string");
            auto candidate = definition_;
            auto& layers = candidate.layers;
            const auto found = std::find_if(layers.begin(), layers.end(), [&](const EffectLayer& layer) {
                return layer.id == args.at("layer").str;
            });
            if (found == layers.end()) return fail(error, "Unknown effect layer ID");
            if (tool == "effect_remove_layer") layers.erase(found);
            else {
                // Index is the final zero-based position, not an offset. Check
                // the bounds before converting a JSON number to an integer.
                const auto& target = args.at("index");
                if (!target.isNumber() || !std::isfinite(target.number) ||
                    target.number != std::floor(target.number) || target.number < 0 ||
                    target.number >= static_cast<double>(layers.size()))
                    return fail(error, "Layer index must be an integer within the current list");
                const auto destination = layers.begin() + static_cast<std::size_t>(target.number);
                if (found < destination) std::rotate(found, found + 1, destination + 1);
                else if (found > destination) std::rotate(destination, found, found + 1);
            }
            // Commit through the same full-recipe validation and bounded history,
            // including no-op moves. Removing the last layer leaves an empty draft.
            Json document;
            if (!documentJson(candidate, document, error) || !edit(root, manifest, document, error)) return false;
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
