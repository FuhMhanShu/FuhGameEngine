#include "standard_look.hpp"

#include <algorithm>
#include <cmath>

namespace fuhgame::host {
using fuhgl::math::Mat4;
using fuhgl::math::Vec3;

namespace {
/// Sees the box the sun's shadow map covers, to leave out what cannot throw a shadow into it.
class SunBox final : public fuhgl::Camera {
public:
    SunBox(Vec3 centre, Vec3 toSun, float radius) : centre_(centre), toSun_(toSun), radius_(radius) {}
    Mat4 view() const override { return fuhgl::math::lookAt(eye(), centre_, std::abs(toSun_.y) > 0.99f ? Vec3{1.f, 0.f, 0.f} : Vec3{0.f, 1.f, 0.f}); }
    Mat4 projection(float) const override { return fuhgl::math::ortho(-radius_, radius_, -radius_, radius_, 0.f, 2.f * radius_); }
    Vec3 eye() const override { return centre_ + toSun_ * radius_; }
    void update(float) override {}
private:
    Vec3 centre_, toSun_;
    float radius_;
};
Vec3 mixed(const Vec3& a, const Vec3& b, float t) { return a * (1.f - t) + b * t; }
Vec3 times(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
} // namespace

void StandardLook::setOptions(const runtime::GraphicsOptions& options) {
    shadows_ = runtime::isOn(options, "shadows");
    ground_ = runtime::isOn(options, "ground");
    relief_ = runtime::isOn(options, "relief");
    sky_ = runtime::isOn(options, "sky");
    haze_ = runtime::isOn(options, "haze");
    light_ = runtime::isOn(options, "light");
    automatic_ = runtime::isOn(options, "automatic");
    if (!automatic_) savings_ = 0;
}

bool StandardLook::keepFluent(double now) {
    const int level = automatic_ ? fluency_.step(now, savings_, 3) : 0;
    if (level == savings_) return false;
    savings_ = level;
    return true;
}

void StandardLook::prepare(fuhgl::render::ForwardRenderer& renderer, fuhglgraphics::scene::Scene& graph, const fuhgl::Camera& eye, const Scene& scene) {
    if (!shadows_ && !sky_ && !haze_ && !light_) { // the plain picture
        renderer.disableShadows();
        renderer.setLook(nullptr);
        return;
    }
    const float day = scene.light.daylight, grey = std::clamp(0.7f * scene.rain + 0.5f * scene.clouds, 0.f, 1.f);
    const float low = std::clamp(1.f - scene.light.toLight.y / 0.45f, 0.f, 1.f) * day; // morning and evening
    fuhgl::render::ForwardLook look;
    if (scene.outside) {
        look.wind = scene.wind / 8.f;
        look.windX = std::sin(scene.windDirection);
        look.windZ = std::cos(scene.windDirection);
        look.seconds = scene.seconds;
        if (scene.pressed)
            for (const auto& figure : *scene.pressed)
                if (look.pushCount < fuhgl::render::ForwardLook::maxPushes) look.pushes[look.pushCount++] = figure;
        look.sky = sky_;
        look.zenith = mixed(times(scene.sky, {0.46f, 0.68f, 0.98f}), scene.sky, grey);
        look.horizon = mixed(times(scene.sky, {1.22f, 1.12f, 1.02f}), times(scene.light.color, {0.95f, 0.72f, 0.50f}), 0.45f * low * (1.f - grey));
        look.toSun = normalize(scene.light.toLight);
        look.sunColor = times(scene.light.color, {1.f, 0.92f, 0.75f}) * ((0.35f + 0.65f * day) * (1.f - 0.85f * grey));
        look.clouds = std::clamp(0.35f + 0.6f * grey, 0.f, 1.f) * (savings_ < 3 ? 1.f : 0.f);
        look.cloudColor = mixed(scene.sky, Vec3{1.f, 0.98f, 0.95f} * (0.12f + 0.88f * day), 0.75f) * (1.f - 0.35f * grey);
        look.seconds = scene.seconds;
        if (haze_) {
            look.haze = 0.0016f * (1.f + 1.6f * grey + 0.7f * low) * (1.f + 0.4f * (1.f - day));
            look.hazeStart = scene.distance * 0.9f; // what the player works with stays clear
            look.hazeBase = scene.ground;
            look.hazeTop = 70.f;
            if (scene.fog > 0.f) { // one thick low layer instead of drifting banks
                look.haze += 0.016f * scene.fog;
                look.horizon = look.horizon + Vec3{0.10f, 0.125f, 0.14f} * (scene.fog * (1.f - 0.6f * day)); // pale even in the dark
                look.hazeStart *= 1.f - 0.45f * scene.fog;
                look.hazeTop = 70.f - 62.f * scene.fog;
            }
        }
    }
    if (light_) {
        look.skyTint = scene.outside ? mixed(Vec3{1.08f, 1.20f, 1.42f}, Vec3{1.16f, 1.18f, 1.22f}, grey) : Vec3{1.12f, 1.12f, 1.16f};
        look.groundTint = scene.outside ? Vec3{0.78f, 0.68f, 0.52f} : Vec3{0.82f, 0.74f, 0.64f};
        look.grade = true;
        look.exposure = (1.06f - 0.13f * day) * scene.exposure;
        look.contrast = 1.13f;
        look.saturation = 1.18f - 0.38f * (1.f - day); // the eye sees little colour in the dark
    }
    look.relief = relief_ && savings_ < 2 ? 60.f : 0.f; // joints and tiles near the eye, farther away nobody sees them
    const bool shadows = shadows_ && scene.outside && savings_ < 2 && !renderer.lights().empty();
    if (shadows) {
        const int size = old_ ? 1024 : 2048;
        if (!renderer.shadowsEnabled() || !renderer.shadowMap() || renderer.shadowMap()->size() != size) { renderer.enableShadows(size); drawnRadius_ = 0.f; }
        renderer.setShadowStrength(0.30f + 0.52f * day * (1.f - 0.6f * grey) + 0.18f * (1.f - day)); // clouds scatter the light
        look.shadowTaps = old_ && savings_ > 0 ? 1 : 4;
        const float radius = std::clamp(scene.distance * 0.95f, 26.f, 95.f);
        const Vec3 way = scene.focus - eye.eye(), ahead = normalize(Vec3{way.x, 0.f, way.z + 1e-4f});
        const Vec3 centre = scene.focus + ahead * (radius * 0.35f); // more lies behind the focus than in front of it
        const unsigned every = !old_ ? 1u : savings_ > 0 ? 4u : 2u;
        const bool away = length(centre - drawnFor_) > radius * 0.25f || std::abs(radius - drawnRadius_) > radius * 0.2f;
        if (away || drawnRadius_ <= 0.f || ++picture_ % every == 0) {
            const float reach = away || drawnRadius_ <= 0.f ? radius : drawnRadius_; // the same size while it can: edges stay calm
            const SunBox box(centre, look.toSun, reach);
            graph.fillFrame(frame_, &box, 256, 256);
            auto& items = frame_.view.items;
            std::size_t kept = 0;
            for (std::size_t i = 0; i < items.size(); ++i)
                if (i >= frame_.castShadow.size() || frame_.castShadow[i]) items[kept++] = items[i];
            items.resize(kept);
            frame_.castShadow.clear(); // a depth map knows no materials, so more can be merged
            frame_.materialIds.clear();
            frame_.subsurface.clear();
            frame_.simTint.clear();
            frame_.skins.clear();
            const SunBox judge(scene.focus + (eye.eye() - scene.focus) * (old_ ? 2.5f : 1.6f), Vec3{0.f, 1.f, 0.f}, 0.f); // a shadow needs less detail
            batcher_.merge(frame_, judge.eye());
            casters_ = items.size();
            if (renderer.drawShadows(judge, items, renderer.lights().front(), centre, reach)) { drawnFor_ = centre; drawnRadius_ = reach; }
            batcher_.clear(); // the picture merges the same meshes its own way
        }
    } else renderer.disableShadows();
    renderer.setLook(&look);
}

} // namespace fuhgame::host
