#pragma once

#include <fuhgame/runtime/spawn.hpp>
#include <fuhgl/render/mesh.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhglgraphics/scene/scene.hpp>
#include <fuhglgraphics/weather/weather.hpp>

namespace fuhgame::host {

/// The sky of a module's runtime::Daylight: feeds the weather system of FuhGlGraphics (sun, moon,
/// stars, clouds, wet ground, lightning) and shows a bolt for every strike.
class PlayWeather {
public:
    explicit PlayWeather(fuhglgraphics::scene::Node& parent);
    /// Once per tick. True when a lightning strikes; `strikeDistance()` is for the thunder.
    /// `viewer`/`look`: strikes land where the player can see them.
    bool update(float seconds, const runtime::Daylight& light, fuhgl::math::Vec3 viewer, fuhgl::math::Vec3 look, float ground);
    const fuhglgraphics::weather::WeatherSystem& system() const { return system_; }
    float seconds() const { return seconds_; }       ///< clock of the drifting clouds
    float flash() const { return system_.lightningFlash(); } ///< 0..1
    float strikeDistance() const { return distance_; } ///< metres

    /// Weather of a Daylight without the slow parts (wet ground); pure, for tests.
    static fuhglgraphics::weather::WeatherParams params(const runtime::Daylight& light);
    /// Hour of the day: Daylight::hour or, when it is not set, from the brightness.
    static float hour(const runtime::Daylight& light);

private:
    fuhglgraphics::weather::WeatherSystem system_{7u};
    fuhgl::render::Mesh bolt_;
    fuhglgraphics::scene::Node& node_;
    fuhglgraphics::scene::MeshEntry* entry_ = nullptr;
    float seconds_ = 0.f, distance_ = 0.f, rumble_ = 5.f;
    unsigned strikes_ = 0;
    bool flashing_ = false;
};

/// Hills around a geo world and a coarse copy of its ground, so a low camera sees a horizon instead
/// of the edge of the map. Only a picture: no collision, about 20,000 triangles.
fuhgl::render::MeshData surroundings(const fuhglgraphics::procedural::GeneratedWorld& world);
/// Up to `count` places in the woods of those hills, at most about 1,300 m from the map.
struct HorizonTree { fuhgl::math::Vec3 at; float variety; }; ///< variety 0..1
std::vector<HorizonTree> horizonTrees(const fuhglgraphics::procedural::GeneratedWorld& world, int count);

} // namespace fuhgame::host
