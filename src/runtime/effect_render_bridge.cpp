#include <fuhgame/runtime/effect_render_bridge.hpp>

#include <algorithm>

namespace fuhgame::runtime {

bool effectEmitterConfig(const EffectLayerView& view, fuhglgraphics::particles::EmitterConfig& output) noexcept {
    if (!view.layer || view.layer->kind != project::EffectLayerKind::Particles) return false;
    const auto& layer = *view.layer;
    fuhglgraphics::particles::EmitterConfig emitter;
    emitter.position = {view.position.x, view.position.y, view.position.z};
    emitter.color = {float(layer.color[0]), float(layer.color[1]), float(layer.color[2])};
    emitter.alpha = float(layer.color[3]);
    // Bound a recipe's emission rate and billboard size before handing them
    // to the existing simulation; the renderer still owns its particle cap.
    emitter.rate = float(std::clamp(80.0 * layer.intensity, 0.0, 1000.0));
    emitter.size = float(std::clamp(0.12 * layer.size, 0.001, 5.0));
    // Independent deterministic streams for concurrently running layers.
    const std::uint64_t seed = view.instance.generation * 2654435761ULL +
        view.instance.slot * 2246822519ULL + view.layerIndex * 3266489917ULL;
    emitter.seed = static_cast<unsigned>(seed ^ (seed >> 32));
    if (emitter.seed == 0) emitter.seed = 1;
    output = emitter;
    return true;
}

bool effectPointLight(const EffectLayerView& view, fuhgl::render::Light& output) noexcept {
    if (!view.layer || view.layer->kind != project::EffectLayerKind::Light) return false;
    const auto& layer = *view.layer;
    fuhgl::render::Light light;
    light.type = fuhgl::render::LightType::Point;
    light.position = {view.position.x, view.position.y, view.position.z};
    light.color = {float(layer.color[0]), float(layer.color[1]), float(layer.color[2])};
    light.intensity = float(layer.intensity * layer.color[3]);
    light.range = float(std::clamp(4.0 * layer.size, 0.01, 100.0));
    output = light;
    return true;
}

std::size_t appendEffectLights(const EffectPool& pool, std::vector<fuhgl::render::Light>& lights, std::size_t budget) {
    budget = std::min(budget, static_cast<std::size_t>(fuhgl::render::kMaxLights));
    const auto previousCount = lights.size();
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        if (lights.size() >= budget) return;
        fuhgl::render::Light light;
        if (effectPointLight(view, light)) lights.push_back(light);
    });
    return lights.size() - previousCount;
}
} // namespace fuhgame::runtime
