#pragma once

#include <fuhgl/gl/texture.hpp>
#include <fuhgl/math.hpp>
#include <fuhgl/render/material.hpp>

namespace fuhglgraphics::render { class DeferredRenderer; }
namespace fuhglgraphics::procedural { struct GeneratedWorld; }

namespace fuhgame::host {

/// The engine's own post pass (DeferredRenderer::addPostPass, between tone mapping and comic look).
/// One full-screen triangle for five things: a little sharpening that brings out the relief of the
/// materials, fog that creeps over the ground (runtime::Daylight::fog), mist that lies low in the morning and at night, colours that follow the time of day, and
/// slightly darker corners.
class MoodPass {
public:
    /// What the next picture shows. Strengths 0..1.
    struct Mood {
        float night = 0.f;  ///< cool shadows, lamps keep their warmth
        float golden = 0.f; ///< low sun: warm light, cool shadows
        float mist = 0.f;
        float ground = 0.f; ///< height the mist lies on
        fuhgl::math::Vec3 mistColor{0.6f, 0.66f, 0.74f};
        float fog = 0.f;    ///< needs setLand()
        fuhgl::math::Vec3 fogColor{0.6f, 0.66f, 0.7f};
        float seconds = 0.f; ///< moves the fog
    } mood;
    /// Before or after DeferredRenderer::create(). False: the shader does not compile, nothing changes.
    /// This object must outlive the renderer.
    bool add(fuhglgraphics::render::DeferredRenderer& renderer);
    /// The shape of the land the fog follows; uploads one small texture.
    void setLand(const fuhglgraphics::procedural::GeneratedWorld& world);
    bool hasLand() const { return hasLand_; }
    void forgetLand() { hasLand_ = false; }
    void setView(const fuhgl::math::Mat4& viewProj, fuhgl::math::Vec3 eye, int width, int height);

private:
    fuhgl::render::Material material_;
    fuhgl::math::Mat4 inverse_{};
    fuhgl::math::Vec3 eye_{};
    int width_ = 1, height_ = 1;
    fuhgl::Texture land_;
    fuhgl::math::Vec2 landSize_{1.f, 1.f};
    bool hasLand_ = false;
};

} // namespace fuhgame::host
