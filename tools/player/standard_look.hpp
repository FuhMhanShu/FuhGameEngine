#pragma once

/// @file standard_look.hpp
/// @brief The picture "standard" for small graphics chips such as the Raspberry Pi 5: one shadow map around
/// the place looked at, sky, haze and light from above, all computed while a surface is drawn
/// (fuhgl::render::ForwardLook). Every part can be switched off and is dropped by itself when pictures take too long.

#include "fluency.hpp"
#include "town_look.hpp"

#include <fuhgame/runtime/graphics_options.hpp>
#include <fuhgl/cam/camera.hpp>
#include <fuhgl/render/forward_renderer.hpp>
#include <fuhglgraphics/scene/item_batcher.hpp>
#include <fuhglgraphics/scene/scene.hpp>

namespace fuhgame::host {

class StandardLook {
public:
    /// `oldGraphics`: below OpenGL 3.3, a smaller shadow map that is drawn every other picture.
    explicit StandardLook(bool oldGraphics) : old_(oldGraphics) {}
    void setOptions(const runtime::GraphicsOptions& options);
    bool ground() const { return ground_; } ///< textures on the ground wanted

    struct Scene {
        fuhgl::math::Vec3 focus{};  ///< what the camera looks at
        float distance = 40.f;      ///< of the camera from it
        float ground = 0.f;         ///< height of the land there, where the haze lies
        fuhgl::math::Vec3 sky{};    ///< plain sky colour of this moment
        SkyLight light;
        float clouds = 0.f, rain = 0.f, seconds = 0.f;
        float fog = 0.f;            ///< runtime::Daylight::fog
        float exposure = 1.f;       ///< of a cutscene
        bool outside = true;        ///< false: no sky, haze and sun
        float wind = 0.f, windDirection = 0.f; ///< m/s, radians it blows toward (0 = +Z); moves plants marked by markSwayingPlants()
        const std::vector<fuhgl::math::Vec4>* pressed = nullptr; ///< figures in the bushes: feet and radius
    };
    /// Before anything else is drawn: the shadow map (from `graph`, whatever the camera sees) and the look of the
    /// next picture. Uses the lights of the renderer; the sun is the first of them.
    void prepare(fuhgl::render::ForwardRenderer& renderer, fuhglgraphics::scene::Scene& graph, const fuhgl::Camera& eye, const Scene& scene);
    /// Once per picture shown to the player, see Fluency. True when something was dropped or came back.
    bool keepFluent(double now);
    int savings() const { return savings_; } ///< 0 = everything .. 3
    std::size_t casters() const { return casters_; }

private:
    bool old_ = false;
    bool shadows_ = true, ground_ = true, relief_ = true, sky_ = true, haze_ = true, light_ = true, automatic_ = true;
    int savings_ = 0;
    std::size_t casters_ = 0;
    unsigned picture_ = 0;
    fuhgl::math::Vec3 drawnFor_{};  ///< centre of the shadow map as it is
    float drawnRadius_ = 0.f;
    fuhglgraphics::scene::FrameData frame_;
    fuhglgraphics::scene::ItemBatcher batcher_;
    Fluency fluency_{0.036};        ///< 30 pictures a second are fine here
};

} // namespace fuhgame::host
