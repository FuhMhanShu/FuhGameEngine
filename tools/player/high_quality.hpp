#pragma once

#include "mood_pass.hpp"

#include <fuhglgraphics/render/deferred_renderer.hpp>
#include <fuhglgraphics/scene/scene.hpp>
#include <fuhglgraphics/weather/weather.hpp>
#include <fuhgl/render/scene.hpp>
#include <fuhgl/gl/framebuffer.hpp>

#include <string>

namespace fuhgame::host {

/// The "high" picture of the player: deferred renderer with cascaded and contact
/// shadows, ambient occlusion, bloom, TAA and a physical atmosphere. No screen
/// space reflections: the level materials carry no roughness, grass would mirror.
/// Needs OpenGL 3.3; create() fails below, the caller then stays on "standard".
class HighQuality {
public:
    /// `comic` 0..1: colour steps and ink outlines as the last pass, 0 = off.
    bool create(int width, int height, float comic, std::string& error);
    /// Sun, moon, stars, clouds, wet ground and lightning of the next pictures (null = plain sky);
    /// `seconds` moves the clouds. Replaces the sun, ambient light and daylight of the view.
    void setWeather(const fuhglgraphics::weather::WeatherSystem* weather, float seconds) { weather_ = weather; renderer_.skyTime = seconds; }
    /// Instanced plants drawn with the next pictures (null = none); they must outlive render().
    void setPlants(const std::vector<fuhglgraphics::render::InstanceBatch*>* batches) { renderer_.setInstanceBatches(batches); }
    /// Rivers and lakes of the next pictures (null = none); they must outlive render().
    void setWater(const std::vector<fuhglgraphics::water::FlowWaterItem>* items) { renderer_.setFlowWater(items); }
    /// Daylight of the next pictures: 1 = noon .. 0 = night. Dims the sky, which otherwise takes the
    /// moon for the sun, and colours the rim light of the comic look.
    void setDaylight(float brightness, fuhgl::math::Vec3 rim) { daylight_ = brightness; renderer_.comicRimColor = rim * comic_; }
    /// Wind that bends the plants: m/s and the direction it blows toward (radians, 0 = +Z).
    void setWind(float speed, float direction) { renderer_.vegetationWind.speed = speed; renderer_.vegetationWind.direction = direction; }
    /// The lamps nearest to this point throw shadows.
    void setLampFocus(const fuhgl::math::Vec3& at) { renderer_.lampShadowFocus = at; }
    /// Strength of the mood pass 0..1 (0 = off) and the height its mist lies on.
    void setMood(float strength, float ground) { moodStrength_ = strength; mood_.mood.ground = ground; }
    /// Strength of all colours of the next pictures, 1 = as set by the comic look.
    void setColour(float strength) { colour_ = strength; }
    /// Less work per picture: 0 = everything .. 3 = small shadow maps, about a third of the pixels.
    void setSavings(int level);
    int savings() const { return savings_; }
    /// So many lamps of the scene are worth their time at this level.
    int lamps() const { return savings_ == 0 ? 64 : savings_ == 1 ? 40 : savings_ == 2 ? 24 : 14; }
    /// Once per picture shown to the player, with the time now in seconds: saves one level more when the
    /// last 40 pictures took longer than 45 ms on average. Returns true when the level changed.
    bool keepFluent(double now);
    /// Renders `frame` and copies the picture into `target` (null = the window).
    void render(fuhglgraphics::scene::FrameData& frame, fuhgl::Framebuffer* target);

private:
    MoodPass mood_; ///< before the renderer, which calls it
    fuhglgraphics::render::DeferredRenderer renderer_;
    float moodStrength_ = 0.f;
    bool moodReady_ = false;
    int width_ = 0, height_ = 0;
    int savings_ = 0, pictures_ = 0;
    double since_ = 0.0, last_ = 0.0;
    float daylight_ = 1.f, comic_ = 0.f, colour_ = 1.f;
    const fuhglgraphics::weather::WeatherSystem* weather_ = nullptr;
};

} // namespace fuhgame::host
