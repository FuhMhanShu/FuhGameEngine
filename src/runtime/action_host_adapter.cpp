#include <fuhgame/runtime/action_host_adapter.hpp>
#include <fuhgame/project/cinematic.hpp>
#include <fuhgame/project/effect_definition.hpp>

#include <algorithm>
#include <cmath>
#include <memory>

namespace fuhgame::runtime {
namespace {
using Kind = project::HostRequestKind;
struct AssetKinds {
    std::set<std::string> effects, sounds, cinematics;
};

ActionResult reject(const char* diagnostic) { return {ActionOutcome::Rejected, diagnostic}; }

ActionResult enqueue(const ActiveHostRequests& active, const AssetKinds& assets, Kind kind,
                     const project::ActionArguments& arguments) {
    if (!active) return reject("No active host request resolver");
    const auto context = active();
    if (!context.requests || !context.logic || !context.project ||
        context.logic->outcome() != GameOutcome::Playing)
        return reject("No active playing host request batch");
    const auto& level = arguments.at("level").str;
    if (level.empty() || level != context.levelId || !context.project->levelPaths.count(level))
        return reject("Host action source differs from the active level");
    auto& batch = *context.requests;
    // Travel takes priority in the existing hosts. Do not silently discard
    // local requests or overwrite a request from an earlier legacy rule.
    if (batch.levelLoad) return reject("Level travel already pending");
    if (batch.effects.size() >= maxHostRequestsPerTick || batch.sounds.size() >= maxHostRequestsPerTick ||
        batch.servos.size() >= maxHostRequestsPerTick ||
        batch.effects.size() + batch.sounds.size() + batch.servos.size() +
            static_cast<std::size_t>(batch.teleport.has_value()) >= maxHostRequestsPerTick)
        return reject("Host request budget exhausted");
    const auto validAnchor = [&](const std::string& anchor, bool allowEmpty) {
        return anchor.empty() ? allowEmpty : context.anchors && context.anchors->count(anchor);
    };
    switch (kind) {
    case Kind::LevelLoad: {
        if (batch.teleport || !batch.effects.empty() || !batch.sounds.empty() ||
            !batch.servos.empty() || !batch.cinematics.empty() || batch.hiddenChanged)
            return reject("Local requests already pending");
        const auto& destination = arguments.at("destination").str;
        const auto& at = arguments.at("at").str;
        if (!context.project->levelPaths.count(destination)) return reject("Unknown destination level");
        const auto entries = context.project->levelEntryPlacements.find(destination);
        if (!at.empty() && (entries == context.project->levelEntryPlacements.end() || !entries->second.count(at)))
            return reject("Unknown authored destination placement");
        batch.levelLoad = LevelLoadRequest{destination, at, std::nullopt};
        break;
    }
    case Kind::Teleport: {
        const auto& anchor = arguments.at("anchor").str;
        if (batch.teleport || !validAnchor(anchor, false)) return reject("Invalid or conflicting teleport");
        batch.teleport = anchor;
        break;
    }
    case Kind::EffectStart:
    case Kind::EffectStop: {
        const auto& asset = arguments.at("asset").str;
        const bool stop = kind == Kind::EffectStop;
        const auto anchor = stop ? std::string{} : arguments.at("anchor").str;
        if (!assets.effects.count(asset) || !validAnchor(anchor, true)) return reject("Invalid effect asset or anchor");
        batch.effects.push_back({asset, anchor, stop});
        break;
    }
    case Kind::SoundPlay: {
        const auto& asset = arguments.at("asset").str;
        const auto& anchor = arguments.at("anchor").str;
        if (!assets.sounds.count(asset) || !validAnchor(anchor, true)) return reject("Invalid sound asset or anchor");
        batch.sounds.push_back({asset, anchor});
        break;
    }
    case Kind::CinematicPlay: {
        const auto& asset = arguments.at("asset").str;
        if (!assets.cinematics.count(asset)) return reject("Invalid cinematic asset");
        if (batch.cinematics.size() >= 8) return reject("Too many cinematics at once");
        batch.cinematics.push_back(asset);
        break;
    }
    case Kind::ServoSet: {
        const auto& joint = arguments.at("joint").str;
        const auto value = arguments.at("value").number;
        if (!context.servos) return reject("No usable servo catalog");
        const auto bounds = context.servos->find(joint);
        if (bounds == context.servos->end() || !std::isfinite(bounds->second.minimum) ||
            !std::isfinite(bounds->second.maximum) || !std::isfinite(value) ||
            value < bounds->second.minimum || value > bounds->second.maximum ||
            std::any_of(batch.servos.begin(), batch.servos.end(),
                        [&](const auto& request) { return request.first == joint; }))
            return reject("Unknown, out-of-range or conflicting servo target");
        batch.servos.emplace_back(joint, value);
        break;
    }
    }
    return {ActionOutcome::Applied, {}};
}
} // namespace

bool addHostRequestActions(ActionRegistry& registry, const project::Manifest& manifest,
                           const ActiveHostRequests& active, std::string& error) {
    auto assets = std::make_shared<AssetKinds>();
    for (const auto& asset : manifest.assets) {
        if (project::isEffectPath(asset.path)) assets->effects.insert(asset.id);
        if (project::isSoundPath(asset.path)) assets->sounds.insert(asset.id);
        if (project::isCinematicPath(asset.path)) assets->cinematics.insert(asset.id);
    }
    auto candidate = registry;
    for (const auto& descriptor : project::hostRequestActionDescriptors()) {
        if (!candidate.add(descriptor.action, [active, assets, kind = descriptor.kind](const project::ActionArguments& arguments) {
            return enqueue(active, *assets, kind, arguments);
        }, error)) return false;
    }
    registry = std::move(candidate);
    error.clear();
    return true;
}
} // namespace fuhgame::runtime
