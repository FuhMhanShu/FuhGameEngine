#include <fuhgame/project/effect_definition.hpp>
#include "document_files.hpp"
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string_view>
#include <utility>

namespace fuhgame::project {
namespace {
using namespace detail;

constexpr EffectLayerKind layerKinds[] = {
    EffectLayerKind::Particles, EffectLayerKind::Light, EffectLayerKind::Mesh,
    EffectLayerKind::Trail, EffectLayerKind::Decal, EffectLayerKind::Sound
};

bool inRange(double value, double minimum, double maximum) noexcept {
    return std::isfinite(value) && value >= minimum && value <= maximum;
}

bool knownFields(const Json& value, std::initializer_list<const char*> names,
                 const std::string& context, std::string& error) {
    if (!value.isObject()) return fail(error, context + ": expected an object");
    for (const auto& member : value.obj) {
        const auto known = std::find_if(names.begin(), names.end(), [&](const char* name) {
            return member.first == name;
        });
        if (known == names.end()) return fail(error, context + ": unknown field " + member.first);
    }
    return true;
}

bool readNumber(const Json& value, const char* field, double& output, bool required,
                const std::string& context, std::string& error) {
    if (!required && !value.contains(field)) return true;
    if (!value.at(field).isNumber()) return fail(error, context + ": " + field + " must be a number");
    output = value.at(field).number;
    return true;
}

bool readLayer(const Json& value, EffectLayer& layer, std::string& error) {
    const std::string context = "Effect layer";
    if (!knownFields(value, {"id", "kind", "start", "end", "asset", "intensity", "size", "color"},
                     context, error)) return false;
    if (!value.at("id").isString() || !value.at("kind").isString())
        return fail(error, context + ": id and kind must be strings");
    layer.id = value.at("id").str;
    const auto kindName = value.at("kind").str;
    const auto kind = std::find_if(std::begin(layerKinds), std::end(layerKinds), [&](EffectLayerKind entry) {
        return kindName == effectLayerKindName(entry);
    });
    if (kind == std::end(layerKinds)) return fail(error, context + ": unknown kind " + kindName);
    layer.kind = *kind;
    const auto description = context + " " + layer.id;
    if (!readNumber(value, "start", layer.start, true, description, error) ||
        !readNumber(value, "end", layer.end, true, description, error) ||
        !readNumber(value, "intensity", layer.intensity, false, description, error) ||
        !readNumber(value, "size", layer.size, false, description, error)) return false;
    if (value.contains("asset")) {
        if (!value.at("asset").isString() || value.at("asset").str.empty())
            return fail(error, description + ": asset must be a non-empty ID");
        layer.assetId = value.at("asset").str;
    }
    if (value.contains("color")) {
        const auto& color = value.at("color");
        if (!color.isArray() || color.arr.size() != layer.color.size())
            return fail(error, description + ": color must be a four-component array");
        for (std::size_t index = 0; index < layer.color.size(); ++index) {
            if (!color.arr[index].isNumber()) return fail(error, description + ": color must contain numbers");
            layer.color[index] = color.arr[index].number;
        }
    }
    return true;
}

Json layerJson(const EffectLayer& layer) {
    auto output = objectValue();
    output.obj["id"] = stringValue(layer.id);
    output.obj["kind"] = stringValue(effectLayerKindName(layer.kind));
    output.obj["start"] = numberValue(layer.start);
    output.obj["end"] = numberValue(layer.end);
    if (!layer.assetId.empty()) output.obj["asset"] = stringValue(layer.assetId);
    if (layer.intensity != 1.0) output.obj["intensity"] = numberValue(layer.intensity);
    if (layer.size != 1.0) output.obj["size"] = numberValue(layer.size);
    if (layer.color != std::array<double, 4>{1.0, 1.0, 1.0, 1.0}) {
        auto color = arrayValue();
        for (double component : layer.color) color.arr.push_back(numberValue(component));
        output.obj["color"] = std::move(color);
    }
    return output;
}

const AssetReference* assetById(const Manifest& manifest, const std::string& id) {
    const auto found = std::find_if(manifest.assets.begin(), manifest.assets.end(), [&](const auto& asset) {
        return asset.id == id;
    });
    return found == manifest.assets.end() ? nullptr : &*found;
}

// Compare portable paths conservatively, including case aliases on Windows.
std::string lowercasePath(std::string path) {
    for (char& character : path)
        if (character >= 'A' && character <= 'Z') character = char(character - 'A' + 'a');
    return path;
}

const AssetReference* recipeAsset(const Manifest& manifest, const std::string& id, std::string& error) {
    const auto* asset = assetById(manifest, id);
    if (!asset || !isEffectPath(asset->path)) {
        fail(error, "Effect asset " + id + ": expected a registered .vfx.json file");
        return nullptr;
    }
    // A recipe must never replace a level or the game document.
    const auto levels = playableLevels(manifest);
    const auto recipePath = lowercasePath(asset->path);
    if (recipePath == lowercasePath(manifest.game) ||
        std::any_of(levels.begin(), levels.end(), [&](const std::string& path) {
            return recipePath == lowercasePath(path);
        })) {
        fail(error, "Effect asset " + id + ": path is already used by a game or level document");
        return nullptr;
    }
    return asset;
}

bool checkDependencies(const std::filesystem::path& root, const Manifest& manifest,
                       const EffectDefinition& effect, std::string& error) {
    for (const auto& layer : effect.layers) {
        if (layer.assetId.empty()) continue;
        const auto* asset = assetById(manifest, layer.assetId);
        if (!asset) return fail(error, "Effect layer " + layer.id + ": missing asset ID " + layer.assetId);
        if (isEffectPath(asset->path))
            return fail(error, "Effect layer " + layer.id + ": nested effect recipes are not supported");
        if (isSoundPath(asset->path) != (layer.kind == EffectLayerKind::Sound))
            return fail(error, "Effect layer " + layer.id + ": incompatible sound/visual asset " + layer.assetId);
        std::filesystem::path resolved;
        if (!resolveProjectFile(root, asset->path, resolved, error)) {
            error = "Effect layer " + layer.id + ": " + error;
            return false;
        }
    }
    error.clear();
    return true;
}

bool loadRecipe(const std::filesystem::path& root, const Manifest& manifest, const std::string& id,
                EffectDefinition& output, std::string& error) {
    const auto* asset = recipeAsset(manifest, id, error);
    if (!asset) return false;
    std::string text;
    EffectDefinition candidate;
    if (!readProjectDocument(root, asset->path, EffectDefinition::maxDocumentBytes, text, error) ||
        !decodeEffectDefinition(text, candidate, error) ||
        !checkDependencies(root, manifest, candidate, error)) {
        error = asset->path + ": " + error;
        return false;
    }
    output = std::move(candidate);
    return true;
}
} // namespace

bool isEffectPath(const std::string& path) {
    constexpr std::string_view suffix = ".vfx.json";
    if (path.size() < suffix.size()) return false;
    const auto begin = path.size() - suffix.size();
    for (std::size_t index = 0; index < suffix.size(); ++index) {
        char character = path[begin + index];
        if (character >= 'A' && character <= 'Z') character = char(character - 'A' + 'a');
        if (character != suffix[index]) return false;
    }
    return true;
}

const char* effectLayerKindName(EffectLayerKind kind) noexcept {
    switch (kind) {
        case EffectLayerKind::Particles: return "particles";
        case EffectLayerKind::Light: return "light";
        case EffectLayerKind::Mesh: return "mesh";
        case EffectLayerKind::Trail: return "trail";
        case EffectLayerKind::Decal: return "decal";
        case EffectLayerKind::Sound: return "sound";
    }
    return "";
}

bool validateEffectDefinition(const EffectDefinition& effect, std::string& error) {
    if (!validText(effect.name, 256)) return fail(error, "Effect name must be visible UTF-8 (1..256 bytes)");
    if (!inRange(effect.duration, 0.001, EffectDefinition::maxDuration))
        return fail(error, "Effect duration must be 0.001..600 seconds");
    if (effect.layers.size() > EffectDefinition::maxLayers)
        return fail(error, "Effect supports at most 64 layers");
    std::set<std::string> layerIds;
    for (const auto& layer : effect.layers) {
        const auto context = "Effect layer " + layer.id;
        if (!validId(layer.id) || !layerIds.insert(layer.id).second)
            return fail(error, context + ": invalid or duplicate ID");
        if (*effectLayerKindName(layer.kind) == '\0') return fail(error, context + ": invalid kind");
        if (!inRange(layer.start, 0.0, effect.duration) ||
            !inRange(layer.end, 0.0, effect.duration) || layer.start >= layer.end)
            return fail(error, context + ": require 0 <= start < end <= duration");
        if (!inRange(layer.intensity, 0.0, 100.0) || !inRange(layer.size, 0.001, 1000.0))
            return fail(error, context + ": intensity must be 0..100 and size 0.001..1000");
        for (double component : layer.color)
            if (!inRange(component, 0.0, 1.0)) return fail(error, context + ": color components must be 0..1");
        if (!layer.assetId.empty() && !validId(layer.assetId))
            return fail(error, context + ": invalid asset ID");
        const bool required = layer.kind == EffectLayerKind::Mesh ||
                              layer.kind == EffectLayerKind::Decal || layer.kind == EffectLayerKind::Sound;
        if (required && layer.assetId.empty()) return fail(error, context + ": asset ID required for this kind");
        if (layer.kind == EffectLayerKind::Light && !layer.assetId.empty())
            return fail(error, context + ": light has no asset reference");
    }
    error.clear();
    return true;
}

bool decodeEffectDefinition(const std::string& text, EffectDefinition& output, std::string& error) {
    if (text.size() > EffectDefinition::maxDocumentBytes) return fail(error, "Effect document exceeds 1 MiB");
    Json value;
    if (!fuhglgraphics::io::parseJson(text, value, &error) || !uniqueObjectKeys(text, error)) return false;
    if (!knownFields(value, {"formatVersion", "name", "duration", "loop", "layers"}, "Effect document", error))
        return false;
    if (!value.at("formatVersion").isNumber() || value.at("formatVersion").number != EffectDefinition::currentFormatVersion)
        return fail(error, "Effect document: unsupported formatVersion (expected 1)");
    if (!value.at("name").isString() || !value.at("layers").isArray() ||
        value.at("layers").arr.size() > EffectDefinition::maxLayers)
        return fail(error, "Effect document: name and at most 64 layers required");
    EffectDefinition candidate;
    candidate.name = value.at("name").str;
    if (!readNumber(value, "duration", candidate.duration, true, "Effect document", error)) return false;
    if (value.contains("loop")) {
        if (!value.at("loop").isBool()) return fail(error, "Effect document: loop must be a boolean");
        candidate.loop = value.at("loop").boolean;
    }
    for (const auto& entry : value.at("layers").arr) {
        EffectLayer layer;
        if (!readLayer(entry, layer, error)) return false;
        candidate.layers.push_back(std::move(layer));
    }
    if (!validateEffectDefinition(candidate, error)) return false;
    output = std::move(candidate);
    return true;
}

bool encodeEffectDefinition(const EffectDefinition& effect, std::string& output, std::string& error) {
    if (!validateEffectDefinition(effect, error)) return false;
    auto value = objectValue(), layers = arrayValue();
    value.obj["formatVersion"] = numberValue(EffectDefinition::currentFormatVersion);
    value.obj["name"] = stringValue(effect.name);
    value.obj["duration"] = numberValue(effect.duration);
    if (effect.loop) {
        Json loop; loop.type = Json::Type::Bool; loop.boolean = true;
        value.obj["loop"] = loop;
    }
    for (const auto& layer : effect.layers) layers.arr.push_back(layerJson(layer));
    value.obj["layers"] = std::move(layers);
    auto text = fuhglgraphics::io::writeJson(value) + "\n";
    if (text.size() > EffectDefinition::maxDocumentBytes) return fail(error, "Effect document exceeds 1 MiB");
    output = std::move(text);
    return true;
}

bool loadEffectDefinition(const std::filesystem::path& root, const Manifest& manifest,
                          const std::string& assetId, EffectDefinition& output, std::string& error) {
    return validateManifest(manifest, error) && loadRecipe(root, manifest, assetId, output, error);
}

bool saveEffectDefinition(const std::filesystem::path& root, const Manifest& manifest,
                          const std::string& assetId, const EffectDefinition& effect, std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    const auto* asset = recipeAsset(manifest, assetId, error);
    if (!asset) return false;
    std::string text;
    return encodeEffectDefinition(effect, text, error) && checkDependencies(root, manifest, effect, error) &&
           writeProjectDocument(root, asset->path, text, error);
}

bool validateEffectAssets(const std::filesystem::path& root, const Manifest& manifest, std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    for (const auto& asset : manifest.assets) {
        if (!isEffectPath(asset.path)) continue;
        EffectDefinition effect;
        if (!loadRecipe(root, manifest, asset.id, effect, error)) return false;
    }
    error.clear();
    return true;
}
} // namespace fuhgame::project
