#pragma once

#include "fluency.hpp"

#include <fuhgame/project/cinematic.hpp>
#include <fuhgame/runtime/graphics_options.hpp>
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
    /// Where the figures stand that scene::ItemBatcher merged, see DeferredRenderer::setItemPlaces().
    void setItemPlaces(const fuhglgraphics::render::DeferredRenderer::ItemPlaces* places) { renderer_.setItemPlaces(places); }
    /// Rivers and lakes of the next pictures (null = none); they must outlive render().
    void setWater(const std::vector<fuhglgraphics::water::FlowWaterItem>* items) { renderer_.setFlowWater(items); }
    /// Daylight of the next pictures: 1 = noon .. 0 = night. Dims the sky, which otherwise takes the
    /// moon for the sun, and colours the rim light of the comic look.
    void setDaylight(float brightness, fuhgl::math::Vec3 rim) { daylight_ = brightness; renderer_.comicRimColor = rim * comic_; }
    /// Wind that bends the plants: m/s and the direction it blows toward (radians, 0 = +Z); the level knows the weather.
    /// `pressed`: feet and radius of figures that bend grass and bushes aside.
    void setWind(float speed, float direction, float seconds, const std::vector<fuhgl::math::Vec4>& pressed) {
        auto& wind = renderer_.vegetationWind;
        renderer_.windTime = seconds; // the clock of the game: the same picture for the same tick
        wind.followWeather = false;
        wind.speed = speed;
        wind.direction = direction;
        wind.pushes = pressed;
    }
    /// The lamps nearest to this point throw shadows.
    void setLampFocus(const fuhgl::math::Vec3& at) { renderer_.lampShadowFocus = at; renderer_.voxelGi.center = at; }
    /// Strength of the mood pass 0..1 (0 = off) and the height its mist lies on.
    void setMood(float strength, float ground) { moodStrength_ = strength; mood_.mood.ground = ground; }
    /// Fog on the ground of the next pictures (runtime::Daylight::fog); `land` is read once per scene, null = none.
    void setGroundFog(float strength, fuhgl::math::Vec3 color, float seconds, const fuhglgraphics::procedural::GeneratedWorld* land) {
        fog_ = land ? strength : 0.f;
        mood_.mood.seconds = seconds;
        fogColor_ = color;
        if (fog_ > 0.f && !mood_.hasLand()) mood_.setLand(*land);
    }
    /// How a cutscene wants the next pictures: brightness, glow, corners and grain, and what is soft beside the focus. null, 0 = as in the game.
    void setScene(const project::CinematicLook* look, float blur, float focus) { scene_ = look ? *look : project::CinematicLook{}; blur_ = blur; focus_ = focus; }
    /// Strength of all colours of the next pictures, 1 = as set by the comic look.
    void setColour(float strength) { colour_ = strength; }
    /// What the player switched on or off in the menu (runtime::graphicsOptions(true)).
    void setOptions(const runtime::GraphicsOptions& options);
    static constexpr int mostSavings = 4;
    /// Whether this graphics card can do "bounce", light thrown back by walls and ground (compute shaders, 32 textures).
    static bool bouncePossible();
    /// No graphics card: the processor draws, "bounce" would take most of the time.
    static bool drawnBySoftware();
    /// Less work per picture: 0 = everything .. 3 = small shadow maps, about a third of the pixels ..
    /// 4 = a quarter of the pixels, without lamp shadows, shade in corners, sun rays and mist.
    void setSavings(int level);
    int savings() const { return savings_; }
    /// So many lamps of the scene are worth their time at this level.
    /// No sun below the ground: its large shadow maps are saved, lamps keep theirs.
    void setUnderground(bool below) { if (below != underground_) { underground_ = below; applyOptions(); } }
    int lamps() const { return savings_ == 0 ? 64 : savings_ == 1 ? 40 : savings_ == 2 ? 24 : savings_ == 3 ? 14 : 8; }
    /// At most so many pixels are drawn (0 = no limit); a larger window gets the picture enlarged, the
    /// HUD stays sharp. Screens with a high density have four times the pixels, which nobody tells apart.
    void setPixelLimit(double pixels) { pixelLimit_ = pixels; applyScale(); }
    /// Once per picture shown to the player, with the time now in seconds, see Fluency. Returns true
    /// when the level changed.
    bool keepFluent(double now);
    /// Another scene begins: the savings stay, the automatic may try again.
    void newScene() { fluency_.renew(); mood_.forgetLand(); }
    /// Whether the current High configuration can present G8 decals.
    bool decalsEnabled() const;
    /// Renders `frame` and copies the picture into `target` (null = the window).
    /// Optional decals borrow context-owned textures only for this call.
    void render(fuhglgraphics::scene::FrameData& frame, fuhgl::Framebuffer* target,
                const std::vector<fuhglgraphics::render::RibbonDraw>* ribbons = nullptr,
                const std::vector<fuhglgraphics::render::Decal>* decals = nullptr);

private:
    MoodPass mood_; ///< before the renderer, which calls it
    fuhglgraphics::render::DeferredRenderer renderer_;
    float moodStrength_ = 0.f, fog_ = 0.f;
    fuhgl::math::Vec3 fogColor_{};
    bool moodReady_ = false;
    int width_ = 0, height_ = 0;
    void applyScale();

    void applyOptions();
    runtime::GraphicsOptions options_ = runtime::graphicsOptions(true);
    bool on(const char* id) const { return runtime::isOn(options_, id); }

    bool underground_ = false;
    project::CinematicLook scene_;
    float blur_ = 0.f, focus_ = 0.f;
    int savings_ = 0;
    float planScale_ = 1.f;
    int lampShadows_ = 6;
    double pixelLimit_ = 0.0;
    Fluency fluency_;
    float daylight_ = 1.f, comic_ = 0.f, colour_ = 1.f;
    const fuhglgraphics::weather::WeatherSystem* weather_ = nullptr;
};

} // namespace fuhgame::host
