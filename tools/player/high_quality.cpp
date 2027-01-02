#include "high_quality.hpp"
#include "living_landscape.hpp"

#include <fuhgl/gl/info.hpp>
#include <fuhgl/gl/state.hpp>
#include <fuhglgraphics/render/atmosphere.hpp>
#include <fuhglgraphics/procedural/detail_materials.hpp>

#include <fuhglgraphics/scene/effects.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::host {
using fuhglgraphics::render::Effect;

bool HighQuality::create(int width, int height, float comic, std::string& error) {
    // Below 3.3 the deferred renderer drops every effect, tonemap included: too dark.
    if (!fuhgl::gl::version().atLeast(3, 3)) {
        error = "needs OpenGL 3.3";
        return false;
    }
    moodReady_ = mood_.add(renderer_);
    if (!renderer_.create(width, height, 0)) {
        error = renderer_.createError().empty() ? "the renderer could not start, see above" : renderer_.createError();
        return false;
    }
    width_ = width;
    height_ = height;
    for (const auto effect : {Effect::Tonemap, Effect::Taa, Effect::CsmShadows, Effect::ContactShadows,
                              Effect::Hbao, Effect::Bloom, Effect::Atmosphere,
                              Effect::VegetationWind, Effect::Impostors, Effect::ShadowCulling, Effect::Water})
        renderer_.setEffectEnabled(effect, true);
    comic_ = std::clamp(comic, 0.f, 1.f);
    renderer_.setEffectEnabled(Effect::ComicLook, comic_ > 0.f);
    // Softer than the renderer defaults: at strategy distance those turn trees and walls black.
    renderer_.comicEdgeStrength = comic_;
    renderer_.comicEdgeThreshold = 0.16f;
    renderer_.comicPlantInk = 0.2f * comic_;
    renderer_.comicInkFade = 30.f; // half-timbered walls have more lines than pixels from far away
    renderer_.comicKeepHue = true;
    // Rain: paving mirrors, plaster soaks, roofs drain; grass and leaves stay matt by their colour.
    using fuhglgraphics::render::WetSurface;
    renderer_.setWetSurface(0, WetSurface::porous());
    renderer_.setWetSurface(SurfaceTextures::streetId, WetSurface::sealed());
    renderer_.setWetSurface(SurfaceTextures::facadeId, {0.2f, 0.25f, 0.f});
    // The shared grid must match the atlas baked by the graphics library.
    renderer_.detailAtlasGrid = fuhglgraphics::procedural::kDetailGrid;
    renderer_.detailAtlasMaterialId = SurfaceTextures::detailId;
    renderer_.detailAtlasMaterialLast = SurfaceTextures::figureDetailId;
    renderer_.comicFigureFirst = SurfaceTextures::figureDetailId;
    renderer_.comicFigureLast = SurfaceTextures::figureId;
    renderer_.setWetSurface(SurfaceTextures::roofId, {0.6f, 0.35f, 0.f});
    renderer_.enableCsmShadows(4096, 4);
    renderer_.setShadowZRange(0.5f, 300.f);
    renderer_.shadowFilter = fuhgl::render::ShadowFilter::PoissonPcf;
    renderer_.shadowCascadeBlend = 0.1f;
    renderer_.shadowMinTexels = 2.f; // nobody sees the shadow of a nail
    renderer_.shadowLodBias = 1;
    renderer_.contactShadowsEnabled = true;
    renderer_.lampShadowNear = 0.55f; // the basket of a torch must not darken the ground below
    renderer_.enableLampShadows(6, 256); // two of them are drawn again per picture
    renderer_.lighting.clusteredLights = true; // every pixel reckons with the lamps in its reach only
    renderer_.hbaoDirections = 12;
    renderer_.hbaoSteps = 6;
    renderer_.voxelGi.followCamera = false; // the camera may hang high above the place it shows
    renderer_.voxelGi.resolution = 128;
    renderer_.voxelGi.specular = 0.f; // nothing here is polished
    renderer_.voxelGi.updateInterval = 3; // houses stand still, the light itself follows in every picture
    renderer_.voxelGi.intensity = 6.f; // old stone and earth are dark: as strong as in nature nobody would see it
    renderer_.voxelGi.occlusion = 0.4f; // the shade in corners has its own switch
    return true;
}

bool HighQuality::drawnBySoftware() {
    const auto name = fuhgl::gl::queryDeviceInfo().renderer;
    for (const char* known : {"llvmpipe", "softpipe", "SwiftShader", "Software", "Basic Render"})
        if (name.find(known) != std::string::npos) return true;
    return false;
}

bool HighQuality::bouncePossible() {
    return fuhgl::gl::version().atLeast(4, 3) && fuhgl::gl::queryDeviceInfo().limits.maxTextureImageUnits > fuhglgraphics::render::kVoxelGiUnit;
}

void HighQuality::setSavings(int level) {
    savings_ = std::clamp(level, 0, mostSavings);
    const struct { int shadowMap, cascades, directions, steps, lamps; float scale; } plans[] = {
        {4096, 4, 12, 6, 6, 1.f}, {2048, 4, 8, 4, 4, 1.f}, {2048, 3, 6, 4, 4, 0.75f}, {1024, 3, 6, 3, 2, 0.58f}, {1024, 2, 4, 2, 1, 0.5f}};
    const auto& plan = plans[savings_];
    renderer_.enableCsmShadows(plan.shadowMap, plan.cascades);
    lampShadows_ = plan.lamps;
    renderer_.hbaoDirections = plan.directions;
    renderer_.hbaoSteps = plan.steps;
    applyOptions();
    planScale_ = plan.scale;
    applyScale();
}

void HighQuality::setOptions(const runtime::GraphicsOptions& options) {
    options_ = options;
    if (!on("automatic")) fluency_ = Fluency(); // starts anew when it is switched on again
    applyOptions();
    applyScale();
}

void HighQuality::applyOptions() {
    renderer_.setEffectEnabled(Effect::CsmShadows, on("shadows") && !underground_);
    if (on("lampshadows") && savings_ < 4) renderer_.enableLampShadows(lampShadows_, 256); else renderer_.disableLampShadows();
    renderer_.setEffectEnabled(Effect::Hbao, on("occlusion") && savings_ < 4);
    renderer_.contactShadowsEnabled = on("shadows") && savings_ < 2;
    renderer_.setEffectEnabled(Effect::ContactShadows, renderer_.contactShadowsEnabled);
    renderer_.setEffectEnabled(Effect::Bloom, on("glow"));
    renderer_.setEffectEnabled(Effect::Decals, on("particles"));
    renderer_.setEffectEnabled(Effect::Fire, on("particles"));
    renderer_.setEffectEnabled(Effect::HeatHaze, on("particles") && savings_ < 2);
    renderer_.setEffectEnabled(Effect::VoxelGi, on("bounce") && savings_ == 0);
    renderer_.setEffectEnabled(Effect::Taa, on("smoothing"));
    renderer_.comicEdgeStrength = on("outlines") ? comic_ : 0.f;
    renderer_.comicPlantInk = on("outlines") ? 0.2f * comic_ : 0.f;
}

void HighQuality::applyScale() { if (width_ > 0 && height_ > 0) renderer_.setRenderScale(drawScale(width_, height_, pixelLimit_, planScale_, runtime::resolutionShare(options_))); }

bool HighQuality::keepFluent(double now) {
    if (!on("automatic")) return false;
    const int level = fluency_.step(now, savings_, mostSavings);
    if (level == savings_) return false;
    setSavings(level);
    return true;
}

bool HighQuality::decalsEnabled() const {
    return renderer_.effectSupported(Effect::Decals) && renderer_.effectEnabled(Effect::Decals);
}

void HighQuality::render(fuhglgraphics::scene::FrameData& frame, fuhgl::Framebuffer* target,
                         const std::vector<fuhglgraphics::render::RibbonDraw>* ribbons,
                         const std::vector<fuhglgraphics::render::Decal>* decals) {
    auto& view = frame.view;
    // As much of the place as the picture shows, in steps: every other size starts the light anew.
    {
        const float seen = 1.3f * length(view.camera->eye() - renderer_.voxelGi.center);
        float& extent = renderer_.voxelGi.extent;
        if (extent < std::min(seen, 160.f) || seen < 0.55f * extent) { // not back and forth at the edge of a step
            extent = 40.f;
            while (extent < seen && extent < 160.f) extent *= 1.5f;
            extent = std::min(extent, 160.f);
        }
    }
    // The eye sees little colour in the dark, and steps of light would draw rings around every lamp.
    const float dark = weather_ ? weather_->nightFactor() : 1.f - daylight_;
    renderer_.comicLevels = (10.f + 90.f * (1.f - comic_) * (1.f - comic_)) * (1.f + 4.f * dark);
    renderer_.comicSaturation = (1.f + 0.27f * comic_) * colour_ * (1.f - 0.35f * (weather_ ? dark : 0.f)); // fire light under the ground stays warm
    if (view.width != width_ || view.height != height_) {
        width_ = view.width;
        height_ = view.height;
        renderer_.resize(width_, height_);
        applyScale();
    }
    for (const auto effect : {Effect::Sky, Effect::Lightning, Effect::CloudShadows, Effect::Wetness, Effect::LensFlare, Effect::Anamorphic})
        renderer_.setEffectEnabled(effect, weather_ != nullptr);
    renderer_.setEffectEnabled(Effect::Atmosphere, weather_ != nullptr || daylight_ > 0.f); // no air and haze of the open land underground
    if (weather_) {
        renderer_.wetnessAmount = 0.f; // only what the weather brings
        renderer_.atmosphere.ambientFromSky = true;
        renderer_.atmosphere.sunIntensity = 3.f;
        renderer_.atmosphere.aerialScale = 1.6f; // thin haze: the map must stay clear
        renderer_.cloudShadows.strength = 0.55f;
        // A real night would be black; the player has to see the map.
        const float night = weather_->nightFactor(), cover = weather_->params().cloudCoverage;
        const float grey = std::clamp((cover - 0.45f) / 0.25f, 0.f, 1.f);
        renderer_.exposure = 1.2f * (1.f + 2.f * night) * (1.f + 0.9f * grey * (1.f - night)) / (1.f + 2.5f * weather_->lightningFlash()); // the eye is dazzled, no white screen
        // Real sky light turns walls in the shade deep blue: take half of it and add a neutral light from
        // above for what the ground reflects. At night it is cool and stronger under clouds, which hide the moon.
        renderer_.atmosphere.ambientStrength = 0.55f;
        if (view.lights.size() < std::size_t(fuhgl::render::kMaxLights)) {
            const float day = 1.f - night;
            const fuhgl::math::Vec3 color = fuhgl::math::Vec3{0.55f, 0.68f, 1.f} * (night * (0.07f + 0.09f * cover)) +
                                            fuhgl::math::Vec3{1.04f, 1.f, 0.92f} * (day * 0.22f);
            auto fill = fuhgl::render::Light::point(view.camera->eye() + fuhgl::math::Vec3{120.f, 400.f, 160.f}, color, 1.f, 4000.f);
            fill.attenuationLinear = fill.attenuationQuadratic = 0.f;
            view.lights.push_back(fill);
        }
        // Under clouds the air is grey, not blue.
        renderer_.atmosphere.rayleigh = 1.f - 0.93f * grey;
        renderer_.atmosphere.haze = 1.f + 7.f * grey;
        // The weather decides when: rays at a low sun behind broken clouds, flares only with a visible sun.
        fuhglgraphics::scene::EffectParams optics;
        optics.godRayStrength = 0.09f; // more hides the map at sunrise
        optics.lensFlareStrength = 0.2f;
        optics.anamorphicStrength = 0.15f;
        weather_->applyTo(optics);
        renderer_.godRays.enabled = on("rays") && savings_ < 4 && optics.godRayStrength > 0.01f;
        renderer_.godRays.strength = optics.godRayStrength;
        renderer_.lensFlareStrength = on("rays") && savings_ < 4 ? optics.lensFlareStrength : 0.f;
        renderer_.anamorphicStrength = on("rays") && savings_ < 4 ? optics.anamorphicStrength : 0.f;
        renderer_.wetnessPuddle = optics.wetnessPuddle;
    } else {
    renderer_.godRays.enabled = false;
    renderer_.exposure = 1.f; // not that of the night above
    if (daylight_ <= 0.f) renderer_.skyTop = renderer_.skyBottom = view.clearColor; // nothing but dark beyond the walls
    // The renderer's own sky ambient knows only the direction of the light: a high moon would be noon.
    auto& air = renderer_.atmosphere;
    air.ambientFromSky = false;
    air.sunIntensity = 3.f * std::max(daylight_, 0.05f);
    if (daylight_ > 0.f && length(view.sunColor) > 0.f) {
        fuhgl::math::Vec3 sky = fuhglgraphics::render::atmSkyAmbient(view.sunDirection, view.camera->eye().y, air);
        // Real sky light turns white walls in the shade deep blue; light bounced off the ground is missing.
        const float grey = 0.3f * sky.x + 0.59f * sky.y + 0.11f * sky.z;
        sky = (sky * 0.35f + fuhgl::math::Vec3{1.04f, 1.f, 0.92f} * (0.65f * grey)) * 1.3f;
        view.ambient = view.ambient * (1.f - daylight_) + sky;
    }
    }
    renderer_.exposure *= float(scene_.exposure);
    const float glow = renderer_.bloomStrength;
    renderer_.bloomStrength = glow * float(scene_.glow);
    renderer_.setEffectEnabled(Effect::Vignette, scene_.vignette > 0.0);
    renderer_.setEffectEnabled(Effect::FilmGrain, scene_.grain > 0.0);
    renderer_.cameraLook.vignette = float(scene_.vignette);
    renderer_.cameraLook.grain = 0.08f * float(scene_.grain);
    const bool soft = blur_ > 0.01f && savings_ < 3; // costs one pass over the whole picture
    renderer_.setEffectEnabled(Effect::Dof, soft);
    if (soft) {
        renderer_.dofFocusDist = std::max(0.1f, focus_);
        renderer_.dofMaxCoC = 0.011f * float(height_) * blur_; // the same softness at every resolution
        renderer_.dofStrength = 0.0045f * float(height_) * blur_; // full blur two and a half metres beside the focus
    }
    // Whoever moves has to be seen: less ink, at night a cool rim and glowing eyes.
    renderer_.comicFigureRim = fuhgl::math::Vec3{0.30f, 0.42f, 0.62f} * dark + fuhgl::math::Vec3{0.10f, 0.09f, 0.06f} * (1.f - dark);
    renderer_.comicFigureLift = 0.15f + 0.45f * dark;
    renderer_.detailGlow = 1.2f + 5.f * dark;
    renderer_.setPostPassEnabled("mood", moodReady_ && (moodStrength_ > 0.f || fog_ > 0.f) && on("mood") && savings_ < 4);
    if ((moodStrength_ > 0.f || fog_ > 0.f) && on("mood") && savings_ < 4) {
        const float up = weather_ ? weather_->sunDirection().y : daylight_, cover = weather_ ? weather_->params().cloudCoverage : 0.3f;
        auto& m = mood_.mood;
        m.night = dark * moodStrength_;
        m.golden = std::clamp(1.f - std::abs(up - 0.14f) / 0.24f, 0.f, 1.f) * (1.f - 0.3f * cover) * (1.f - 0.6f * dark) * moodStrength_;
        // Mist belongs to the cool hours and to rain; a little is left at noon and gives depth.
        m.mist = std::clamp(0.14f + 0.5f * dark + 0.25f * std::clamp(1.f - up / 0.3f, 0.f, 1.f) * (1.f - dark) + 0.25f * cover, 0.f, 0.8f) * moodStrength_;
        const fuhgl::math::Vec3 day{0.72f, 0.78f, 0.84f}, evening{0.86f, 0.70f, 0.58f}, moon{0.17f, 0.22f, 0.33f};
        m.mistColor = (day * (1.f - m.golden) + evening * m.golden) * (1.f - dark) + moon * dark;
        m.fog = fog_;
        m.fogColor = fogColor_ * (0.44f + 0.21f * (1.f - dark));
        mood_.setView(view.camera->viewProj(float(width_) / float(height_)), view.camera->eye(), width_, height_);
    }
    renderer_.setMovers(&frame.movers);
    renderer_.setFires(frame.fires.empty() ? nullptr : &frame.fires);
    renderer_.render(view, &frame.materialIds, &frame.castShadow, &frame.particleSystems, nullptr,
                     decalsEnabled() ? decals : nullptr, nullptr, nullptr,
                     &frame.subsurface, weather_, nullptr, ribbons);
    renderer_.bloomStrength = glow;
    if (target) {
        renderer_.output().blitTo(*target, width_, height_, width_, height_, fuhgl::gl::GL_COLOR_BUFFER_BIT);
        target->bind();
    } else {
        fuhgl::Framebuffer::blitToDefault(renderer_.output(), width_, height_);
        fuhgl::Framebuffer::unbind();
    }
}

} // namespace fuhgame::host
