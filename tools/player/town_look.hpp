#pragma once

#include <fuhgame/physics/streamed_scene.hpp>
#include <fuhgame/runtime/spawn.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhglgraphics/scene/scene.hpp>
#include <fuhglgraphics/world/streaming.hpp>
#include <fuhgl/render/light.hpp>

#include <deque>
#include <map>
#include <utility>
#include <functional>
#include <vector>

namespace fuhgame::host {

/// Number a split road part carries as `building`: the pavement of the era or a dirt track.
constexpr int pavedRoad = 0, dirtRoad = 1;
/// Masonry of a stone bridge (its deck becomes pavedRoad); UVs in metres / `masonryTile`.
constexpr int bridgeStone = 2;
/// Wood of a bridge on a worn road; UVs in metres along the grain.
constexpr int bridgeWood = 3;
constexpr float masonryTile = 2.4f;
/// The same for the panes of a lit window.
constexpr int litWindow = -2;

/// CPU, thread safe: splits the road mesh of a chunk into pavement and dirt with UVs
/// from the map, one texture per `pavementTile` or `dirtTile` metres, so crossings have no seam, and picks the windows that are lit at night.
/// Colour of the drawn ground at X/Z, for what grows out of it (`world` must outlive the function).
std::function<fuhgl::math::Vec3(float, float)> groundColour(const fuhglgraphics::procedural::GeneratedWorld& world);
fuhgl::math::Vec3 meadowTone(const fuhgl::math::Vec3& ground);
/// `worn` (LevelLandscape::roadWear): the roads become a "worn surface" of the renderers, which needs roadTint() as the
/// colour of the entry, the ground beside them turns to earth, and masonry is made of boulders.
void prepareTownChunk(fuhglgraphics::world::ChunkData& chunk, float pavementTile, float dirtTile,
                      const fuhglgraphics::procedural::GeneratedWorld* worn = nullptr);
fuhgl::math::Vec3 roadTint(bool dirt);

/// What gathers along worn roads: tufts of grass, flowers and loose stones at the edges, puddles in the holes.
class Wayside {
public:
    /// Computes on any thread; upload() and attach() belong to the GL thread, like those of LivingLandscape.
    Wayside(const fuhglgraphics::procedural::GeneratedWorld& world, bool high);
    bool upload();
    void attach(fuhglgraphics::scene::Node& parent);

private:
    struct Tile { fuhgl::render::MeshData data; bool wet; };
    std::vector<Tile> tiles_;
    std::deque<fuhgl::render::Mesh> meshes_; ///< of the first tiles
};

/// Joins the walls, roofs, details and panes of neighbouring houses that look alike to one mesh each:
/// a town then takes a few hundred draw calls instead of thousands, in every pass. `cell` in metres keeps
/// the joined meshes small enough to be left out when they are not in view. Call it after prepareTownChunk().
void joinHouses(fuhglgraphics::world::ChunkData& chunk, const fuhglgraphics::procedural::GeneratedWorld& world, float cell = 40.f);

/// Rivers and lakes of a geo world. "high" draws them with the flowing-water pass of
/// FuhGlGraphics, "standard" as a plain tinted surface.
class TownWater {
public:
    TownWater(const fuhglgraphics::procedural::GeneratedWorld& world, fuhglgraphics::scene::Node& parent, bool high);
    void update(float seconds, float rain);
    /// Once per frame: rebuilds the small mesh of the drifting foam.
    void draw();
    /// Shows the water where the ground is loaded; elsewhere it would hang in the air.
    void sync(const physics::StreamedScene& chunks);

private:
    /// One square of `tileSize` metres of a river or lake.
    struct Tile {
        fuhgl::render::Mesh mesh;
        float x = 0.f, z = 0.f; ///< centre
        fuhglgraphics::scene::FlowWaterComponent* flowing = nullptr;
        fuhglgraphics::scene::MeshEntry* plain = nullptr;
    };
    /// Streaks of foam drifting downstream: they show the current from far above, and in "standard" as well.
    struct Streak { fuhgl::math::Vec3 at; float age = 0.f, life = 1.f; };
    struct Flow { fuhgl::math::Vec3 velocity; float height = 0.f; };
    const Flow* flowAt(float x, float z) const;
    std::map<std::pair<int, int>, Flow> flow_; ///< per square of `flowCell` metres of a river
    std::vector<std::pair<int, int>> springs_;
    std::vector<Streak> streaks_;
    fuhgl::render::Mesh streakMesh_;
    fuhglgraphics::scene::MeshEntry* streakEntry_ = nullptr;
    unsigned random_ = 1;
    std::deque<Tile> tiles_; ///< deque: the scene keeps the mesh addresses
    std::size_t revision_ = 0;
};

/// Sun, moon and sky for a brightness of 1 = day .. 0 = night: the sun sinks and turns orange at
/// dusk, a bluish moon takes over at night.
struct SkyLight {
    fuhgl::math::Vec3 toLight, color; ///< direction towards sun or moon; 1 = full daylight
    fuhgl::math::Vec3 sky, ambient;   ///< factors for the sky and ambient colour
    fuhgl::math::Vec3 rim;            ///< backlight along silhouettes (comic look)
    float daylight = 1.f;             ///< 1 = noon .. 0 = the moon has taken over
};
SkyLight skyLight(float day, float rain);

/// Flat arrows on the ground along a way, one every three metres.
/// A flat ring on the ground, e.g. how far something reaches.
fuhgl::render::MeshData groundRing(fuhgl::math::Vec3 middle, float radius, const std::function<float(float, float)>& ground);
fuhgl::render::MeshData routeArrows(const std::vector<fuhgl::math::Vec3>& path, const std::function<float(float, float)>& ground);

/// Torches along the roads of a world older than the modern era.
std::vector<fuhgl::math::Vec3> roadTorches(const fuhglgraphics::procedural::GeneratedWorld& world);

/// A light that may flicker; the ones nearest to `focus` are appended to `lights`.
struct TownLamp {
    fuhgl::math::Vec3 position, color;
    float intensity = 0.f, radius = 0.f;
    bool nightOnly = true, flicker = true;
};
void appendTownLamps(std::vector<TownLamp> lamps, const fuhgl::math::Vec3& focus, float day, double seconds,
                     std::vector<fuhgl::render::Light>& lights, std::size_t most = 64); ///< at most `most` lamps

} // namespace fuhgame::host
