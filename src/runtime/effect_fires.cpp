#include <fuhgame/runtime/effect_fires.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {

bool effectFireSource(const EffectLayerView& view, double seconds, fuhglgraphics::render::FireSource& output) noexcept {
    if (!view.layer) return false;
    const auto& layer = *view.layer;
    const bool flames = layer.kind == project::EffectLayerKind::Fire;
    if (!flames && layer.kind != project::EffectLayerKind::Haze) return false;
    const double soft = std::min(0.3, (layer.end - layer.start) * 0.5);
    double share = 1.0;
    if (layer.start > 0.0 || !view.looping) share *= std::clamp((view.elapsed - layer.start) / soft, 0.0, 1.0);
    if (!view.looping || layer.end < view.duration) share *= std::clamp((layer.end - view.elapsed) / soft, 0.0, 1.0);
    const float strength = float(layer.intensity * share), size = float(layer.size);
    if (!(strength > 0.f)) return false;
    fuhglgraphics::render::FireSource source;
    source.position = {view.position.x, view.position.y, view.position.z};
    if (flames) {
        source.height = size * float(0.3 + 0.7 * share);
        source.radius = 0.3f * size;
        source.plumeHeight = 2.5f * size;
        source.intensity = strength;
        source.hazeStrength = 0.6f * effectHazeScale * float(share);
    } else {
        source.visible = false;
        source.height = 0.45f * size; // the hottest part, above it the air cools down
        source.radius = 0.2f * size;
        source.plumeHeight = 0.55f * size;
        source.hazeStrength = effectHazeScale * strength;
    }
    source.eddyScale = std::clamp(0.06f * size, 0.03f, 0.4f);
    source.time = float(std::fmod(std::max(seconds, 0.0), 600.0)); // the noise needs small numbers
    source.seed = unsigned((view.instance.slot * 7 + view.layerIndex * 3) % 61 + 1);
    output = source;
    return true;
}

std::vector<fuhglgraphics::render::FireSource> gatherEffectFires(const EffectPool& pool, const fuhgl::math::Vec3& eye, double seconds,
                                                                 std::size_t most) {
    std::vector<fuhglgraphics::render::FireSource> sources;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        fuhglgraphics::render::FireSource source;
        if (effectFireSource(view, seconds, source)) sources.push_back(source);
    });
    if (sources.size() > most) {
        const auto distance = [&](const fuhglgraphics::render::FireSource& source) {
            const double x = double(source.position.x) - eye.x, y = double(source.position.y) - eye.y, z = double(source.position.z) - eye.z;
            return x * x + y * y + z * z;
        };
        std::stable_sort(sources.begin(), sources.end(), [&](const auto& a, const auto& b) { return distance(a) < distance(b); });
        sources.resize(most);
    }
    return sources;
}

project::EffectLayer effectFireStandIn(const project::EffectLayer& fire) {
    auto layer = fire;
    layer.kind = project::EffectLayerKind::Particles;
    layer.assetId.clear();
    layer.color = {1.0, 0.72, 0.30, 0.24};
    layer.intensity = std::min(fire.intensity, 2.0);
    layer.size = 1.7 * fire.size;
    // Wide and yellow at the bottom, a thin red tip: tongues without a picture file.
    layer.sizeOverLife = {{0.0, 0.75}, {0.25, 1.0}, {1.0, 0.1}};
    layer.alphaOverLife = {{0.0, 0.3}, {0.15, 1.0}, {1.0, 0.0}};
    layer.colorOverLife = {{0.0, {1.0, 1.0, 0.8}}, {0.45, {1.0, 0.6, 0.35}}, {1.0, {0.8, 0.2, 0.1}}};
    project::EffectEmitterParameters flame;
    flame.spawnBox = {std::min(0.15 * fire.size, 1000.0), std::min(0.03 * fire.size, 1000.0), std::min(0.15 * fire.size, 1000.0)};
    flame.rate = 90.0;
    flame.speed = std::min(1.5 * fire.size, 100.0);
    flame.spread = 0.14;
    flame.lifetime = 0.8;
    flame.grow = 0.0;
    flame.gravity = 0.25 * std::min(fire.size, 10.0);
    layer.emitter = flame;
    return layer;
}

} // namespace fuhgame::runtime
