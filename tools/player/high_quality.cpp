#include "high_quality.hpp"

#include <fuhgl/gl/state.hpp>
#include <fuhglgraphics/render/atmosphere.hpp>

#include <algorithm>

namespace fuhgame::host {
using fuhglgraphics::render::Effect;

bool HighQuality::create(int width, int height, bool comic, std::string& error) {
    // Below 3.3 the deferred renderer drops every effect, tonemap included: too dark.
    if (!fuhgl::gl::version().atLeast(3, 3)) {
        error = "needs OpenGL 3.3";
        return false;
    }
    if (!renderer_.create(width, height, 0)) {
        error = renderer_.createError().empty() ? "needs OpenGL 3.3" : renderer_.createError();
        return false;
    }
    width_ = width;
    height_ = height;
    for (const auto effect : {Effect::Tonemap, Effect::Taa, Effect::CsmShadows, Effect::ContactShadows,
                              Effect::Hbao, Effect::Bloom, Effect::Atmosphere,
                              Effect::VegetationWind, Effect::ShadowCulling, Effect::Water})
        renderer_.setEffectEnabled(effect, true);
    renderer_.setEffectEnabled(Effect::ComicLook, comic);
    // Softer than the renderer defaults: at strategy distance those turn trees and walls black.
    renderer_.comicLevels = 10.f;
    renderer_.comicEdgeStrength = 1.f;
    renderer_.comicEdgeThreshold = 0.16f;
    renderer_.comicPlantInk = 0.2f;
    renderer_.comicInkFade = 30.f; // half-timbered walls have more lines than pixels from far away
    renderer_.comicKeepHue = true;
    renderer_.comicSaturation = 1.27f;
    renderer_.enableCsmShadows(4096, 4);
    renderer_.setShadowZRange(0.5f, 300.f);
    renderer_.shadowFilter = fuhgl::render::ShadowFilter::PoissonPcf;
    renderer_.shadowCascadeBlend = 0.1f;
    renderer_.contactShadowsEnabled = true;
    renderer_.hbaoDirections = 12;
    renderer_.hbaoSteps = 6;
    return true;
}

void HighQuality::render(fuhgl::render::SceneView& view, fuhgl::Framebuffer* target) {
    if (view.width != width_ || view.height != height_) {
        width_ = view.width;
        height_ = view.height;
        renderer_.resize(width_, height_);
    }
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
    renderer_.render(view);
    if (target) {
        renderer_.output().blitTo(*target, width_, height_, width_, height_, fuhgl::gl::GL_COLOR_BUFFER_BIT);
        target->bind();
    } else {
        fuhgl::Framebuffer::blitToDefault(renderer_.output(), width_, height_);
        fuhgl::Framebuffer::unbind();
    }
}

} // namespace fuhgame::host
