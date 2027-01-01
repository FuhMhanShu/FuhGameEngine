#include <fuhgame/runtime/effect_render_bridge.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
namespace {
// Age curves are evaluated by Graphics at draw time, not by the effect
// timeline. Convert to its bounded descriptor without dynamic allocation.
bool convertParticleAgeCurve(const std::vector<project::EffectCurveKey>& authored,
                             fuhglgraphics::particles::ParticleLifetimeCurve& output) noexcept {
    static_assert(project::EffectLayer::maxCurveKeys ==
                  fuhglgraphics::particles::ParticleLifetimeCurve::maxKeys);
    if (!project::validParticleAgeCurve(authored)) return false;
    std::array<fuhglgraphics::particles::ParticleCurveKey,
               project::EffectLayer::maxCurveKeys> keys{};
    for (std::size_t index = 0; index < authored.size(); ++index) {
        const auto& key = authored[index];
        keys[index] = {static_cast<float>(key.progress), static_cast<float>(key.factor)};
    }
    return output.setKeys(keys.data(), authored.size());
}
// Preserve the complete RGB descriptor atomically with the scalar curves.
bool convertParticleColorCurve(const std::vector<project::EffectColorCurveKey>& authored,
                               fuhglgraphics::particles::ParticleColorCurve& output) noexcept {
    static_assert(project::EffectLayer::maxCurveKeys ==
                  fuhglgraphics::particles::ParticleColorCurve::maxKeys);
    if (!project::validParticleColorCurve(authored)) return false;
    std::array<fuhglgraphics::particles::ParticleColorCurveKey,
               project::EffectLayer::maxCurveKeys> keys{};
    for (std::size_t index = 0; index < authored.size(); ++index) {
        const auto& key = authored[index];
        keys[index] = {float(key.progress), {float(key.factor[0]), float(key.factor[1]), float(key.factor[2])}};
    }
    return output.setKeys(keys.data(), authored.size());
}
} // namespace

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
    if (layer.emitter) {
        const auto& authored = *layer.emitter;
        const auto vector = [](const std::array<double, 3>& values) {
            return fuhgl::math::Vec3{float(values[0]), float(values[1]), float(values[2])};
        };
        emitter.spawnBox = vector(authored.spawnBox);
        emitter.direction = vector(authored.direction);
        emitter.rate = float(std::clamp(authored.rate * layer.intensity, 0.0, 1000.0));
        emitter.speed = float(authored.speed);
        emitter.spread = float(authored.spread);
        emitter.lifetime = float(authored.lifetime);
        emitter.grow = float(authored.grow);
        emitter.gravity = float(authored.gravity);
        emitter.wind = vector(authored.wind);
        emitter.drag = float(authored.drag);
        emitter.blend = authored.blend == project::EffectBlend::Alpha ?
            fuhglgraphics::particles::BlendMode::Alpha : fuhglgraphics::particles::BlendMode::Additive;
        emitter.flame = authored.flame;
        emitter.temperature = float(authored.temperature);
        emitter.streak = float(authored.streak);
        emitter.volume = float(authored.volume);
        emitter.heat = float(authored.heat);
    }
    // Scale the already bounded birth rate. setEmitter updates this value
    // without resetting the live system (including its existing particles).
    // Both preview and Player advance through this same render bridge.
    emitter.rate = float(double(emitter.rate) * project::sampleEmissionCurve(layer, view.elapsed));
    // Independent envelopes, sampled from each particle's age in the same
    // Graphics billboard shader. Commit all together with the descriptor.
    if (!convertParticleAgeCurve(layer.sizeOverLife, emitter.sizeOverLife) ||
        !convertParticleAgeCurve(layer.alphaOverLife, emitter.alphaOverLife) ||
        !convertParticleColorCurve(layer.colorOverLife, emitter.colorOverLife)) return false;
    // Independent deterministic streams for concurrently running layers.
    const std::uint64_t seed = view.instance.generation * 2654435761ULL +
        view.instance.slot * 2246822519ULL + view.layerIndex * 3266489917ULL;
    emitter.seed = static_cast<unsigned>(seed ^ (seed >> 32));
    if (emitter.seed == 0) emitter.seed = 1;
    output = emitter;
    return true;
}

int effectBurstCount(const EffectLayerView& view) noexcept {
    if (!view.layer || view.layer->kind != project::EffectLayerKind::Particles) return 0;
    const auto& layer = *view.layer;
    if (view.elapsed <= view.previousElapsed || view.elapsed <= layer.start ||
        view.elapsed >= layer.end) return 0;
    // The logical scheduler reports the previous cycle position, including
    // wraps. Never infer it by subtracting the full advance (which may span
    // multiple cycles). Drop births older than the bounded presentation window.
    const double from = std::max(view.previousElapsed, view.elapsed - effectPresentationCatchup);
    const double fromRelative = from - layer.start;
    const double toRelative = view.elapsed - layer.start;
    int total = 0;
    for (const auto& burst : layer.bursts) {
        if (burst.seconds > toRelative) break;
        // The ordinary interval is open on the left. At the layer start,
        // zero is special: start itself emits nothing until time advances.
        if (burst.seconds > fromRelative || (burst.seconds == 0.0 && fromRelative == 0.0)) {
            total += std::min(burst.count, project::EffectLayer::maxBurstCount - total);
            if (total == project::EffectLayer::maxBurstCount) break;
        }
    }
    return total;
}

bool effectPointLight(const EffectLayerView& view, fuhgl::render::Light& output, bool steady) noexcept {
    if (!view.layer || view.layer->kind != project::EffectLayerKind::Light) return false;
    const auto& layer = *view.layer;
    fuhgl::render::Light light;
    light.type = fuhgl::render::LightType::Point;
    light.position = {view.position.x, view.position.y, view.position.z};
    light.color = {float(layer.color[0]), float(layer.color[1]), float(layer.color[2])};
    // Modulate the authored strength by the current normalized layer time.
    // Preview and Player both use this bridge; a zero factor emits no light.
    double share = project::sampleIntensityCurve(layer, view.elapsed);
    if (steady) {
        constexpr double shortest = 0.5, fade = 0.5;
        const double length = layer.end - layer.start;
        if (length < shortest) return false;
        constexpr int samples = 32;
        share = 0.0;
        for (int i = 0; i < samples; ++i) share += project::sampleIntensityCurve(layer, layer.start + length * (i + 0.5) / samples) / samples;
        // Soft ends, except where a loop joins its own beginning.
        const double soft = std::min(fade, length * 0.5);
        if (layer.start > 0.0 || !view.looping) share *= std::clamp((view.elapsed - layer.start) / soft, 0.0, 1.0);
        if (!view.looping || layer.end < view.duration) share *= std::clamp((layer.end - view.elapsed) / soft, 0.0, 1.0);
        if (share <= 0.0) return false;
    }
    light.intensity = float(layer.intensity * layer.color[3] * share);
    light.range = float(std::clamp(4.0 * layer.size, 0.01, 100.0));
    output = light;
    return true;
}

std::vector<EffectRibbonPath> gatherEffectRibbons(const EffectPool& pool, const EffectTrails* trails) {
    using namespace fuhglgraphics::render;
    static_assert(project::EffectRibbon::maxPoints == maxRibbonPoints);
    std::vector<EffectRibbonPath> paths;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        if (paths.size() >= maxFrameRibbons || !view.layer ||
            view.layer->kind != project::EffectLayerKind::Trail || !view.layer->ribbon) return;
        const auto& layer = *view.layer;
        const auto& ribbon = *layer.ribbon;
        const float alpha = float(std::clamp(layer.color[3] * layer.intensity, 0.0, 1.0));
        if (alpha <= 0) return;
        EffectRibbonPath path;
        path.count = ribbon.points.size();
        path.instance = view.instance;
        path.layerIndex = view.layerIndex;
        path.textureAsset = view.spriteAssetLease;
        path.blend = ribbon.blend == project::EffectBlend::Additive ? RibbonBlend::Additive : RibbonBlend::Alpha;
        if (ribbon.seconds > 0.0) {
            static_assert(EffectTrails::maxPoints <= maxRibbonPoints);
            const auto* points = trails ? trails->find(view.instance, view.layerIndex) : nullptr;
            if (!points || points->size() < 2) return;
            path.count = 0;
            for (const auto& point : *points)
                for (const float component : {point.at.x, point.at.y, point.at.z})
                    if (!std::isfinite(component) || std::abs(component) > 1e6f) return;
            const auto place = [&](std::ptrdiff_t index) {
                const auto& at = (*points)[std::size_t(std::clamp<std::ptrdiff_t>(index, 0, std::ptrdiff_t(points->size()) - 1))].at;
                return fuhgl::math::Vec3{at.x, at.y, at.z};
            };
            const auto add = [&](const fuhgl::math::Vec3& at, double age) {
                // Standing still leaves points in one spot: they make no band.
                if (path.count) { const auto way = at - path.points[path.count - 1].position; if (way.x * way.x + way.y * way.y + way.z * way.z < 1e-6f) return; }
                const float rest = float(std::clamp(1.0 - age / ribbon.seconds, 0.0, 1.0));
                path.points[path.count++] = {at, std::max(1e-4f, float(ribbon.width * layer.size) * rest),
                                             {float(layer.color[0]), float(layer.color[1]), float(layer.color[2]), alpha * rest}};
            };
            // A quick blow has only a handful of steps: a curve through them
            // (Catmull-Rom) instead of corners.
            const std::size_t spans = points->size() - 1, parts = std::clamp<std::size_t>((maxRibbonPoints - 1) / spans, 1, 4);
            for (std::size_t span = 0; span < spans; ++span) {
                const auto i = std::ptrdiff_t(span);
                const auto a = place(i - 1), b = place(i), c = place(i + 1), d = place(i + 2);
                for (std::size_t part = 0; part < parts; ++part) {
                    const float t = float(part) / float(parts);
                    add((b * 2.f + (c - a) * t + (a * 2.f - b * 5.f + c * 4.f - d) * (t * t) + (b * 3.f - a - c * 3.f + d) * (t * t * t)) * 0.5f,
                        (*points)[span].age + ((*points)[span + 1].age - (*points)[span].age) * double(t));
                }
            }
            add(place(std::ptrdiff_t(spans)), points->back().age);
            if (path.count >= 2) paths.push_back(std::move(path));
            return;
        }
        for (std::size_t index = 0; index < path.count; ++index) {
            const auto& offset = ribbon.points[index];
            const std::array<double, 3> position{view.position.x + offset[0],
                                                 view.position.y + offset[1],
                                                 view.position.z + offset[2]};
            for (double component : position)
                if (!std::isfinite(component) || std::abs(component) > 1e6) return;
            path.points[index] = {{float(position[0]), float(position[1]), float(position[2])},
                                  float(ribbon.width * layer.size),
                                  {float(layer.color[0]), float(layer.color[1]), float(layer.color[2]), alpha}};
        }
        paths.push_back(std::move(path));
    });
    return paths;
}

std::vector<EffectDecalBox> gatherEffectDecals(const EffectPool& pool) {
    using namespace fuhglgraphics::render;
    std::vector<EffectDecalBox> boxes;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        if (boxes.size() >= static_cast<std::size_t>(kMaxDecals) || !view.layer ||
            view.layer->kind != project::EffectLayerKind::Decal || !view.spriteAssetLease) return;
        const auto& layer = *view.layer;
        const float opacity = float(std::clamp(layer.color[3] * layer.intensity, 0.0, 1.0));
        if (opacity <= 0.f) return;
        // The same finite world bound as the ribbon bridge. A decal without a
        // verified texture must never become an opaque untextured stain.
        for (float component : {view.position.x, view.position.y, view.position.z})
            if (!std::isfinite(component) || std::abs(component) > 1e6f) return;
        EffectDecalBox box;
        box.instance = view.instance;
        box.layerIndex = view.layerIndex;
        box.textureAsset = view.spriteAssetLease;
        box.decal.world = fuhgl::math::translate({view.position.x, view.position.y, view.position.z});
        const float halfSize = float(layer.size * .5);
        box.decal.halfExtents = {halfSize, halfSize, halfSize};
        box.decal.albedo = {float(layer.color[0]), float(layer.color[1]), float(layer.color[2])};
        box.decal.opacity = opacity;
        // The existing Graphics default mask excludes material ID zero.
        boxes.push_back(std::move(box));
    });
    return boxes;
}

std::size_t appendEffectLights(const EffectPool& pool, std::vector<fuhgl::render::Light>& lights, std::size_t budget, bool steady) {
    budget = std::min(budget, static_cast<std::size_t>(fuhgl::render::kMaxLights));
    const auto previousCount = lights.size();
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        if (lights.size() >= budget) return;
        fuhgl::render::Light light;
        if (effectPointLight(view, light, steady)) lights.push_back(light);
    });
    return lights.size() - previousCount;
}

std::size_t appendEffectLights(const EffectPool& pool, std::vector<fuhgl::render::Light>& lights, const EffectBudget& budget) {
    const auto before = lights.size();
    std::vector<fuhgl::render::Light> all;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        fuhgl::render::Light light;
        if (effectPointLight(view, light, budget.steadyLight)) all.push_back(light);
    });
    const std::size_t room = lights.size() < std::size_t(fuhgl::render::kMaxLights) ? std::size_t(fuhgl::render::kMaxLights) - lights.size() : 0;
    const std::size_t count = std::min({all.size(), budget.lights, room});
    if (budget.eye && count < all.size()) std::stable_sort(all.begin(), all.end(), [&](const auto& a, const auto& b) {
        const auto far = [&](const auto& light) { const auto way = light.position - *budget.eye; return way.x * way.x + way.y * way.y + way.z * way.z; };
        return far(a) < far(b);
    });
    lights.insert(lights.end(), all.begin(), all.begin() + std::ptrdiff_t(count));
    return lights.size() - before;
}
} // namespace fuhgame::runtime
