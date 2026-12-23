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
    renderer_.comicLevels = 14.f;
    renderer_.comicEdgeStrength = 0.7f;
    renderer_.comicEdgeThreshold = 0.22f;
    renderer_.comicPlantInk = 0.12f;
    renderer_.comicSaturation = 1.2f;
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
    if (daylight_ > 0.f && length(view.sunColor) > 0.f)
        view.ambient = view.ambient * (1.f - daylight_) +
                       fuhglgraphics::render::atmSkyAmbient(view.sunDirection, view.camera->eye().y, air);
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
