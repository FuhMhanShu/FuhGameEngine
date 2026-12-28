#pragma once

#include <fuhgame/project/level.hpp>
#include <fuhglgraphics/procedural/dungeon_level.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <filesystem>
#include <string>

namespace fuhgame::project {

/// Build the terrain, water, roads, buildings and land use of a level's geo
/// world from its manifest assets with the FuhGlGraphics geo import. The
/// heightmap's sidecar JSON is read from next to the heightmap file. Paths are
/// resolved inside the project root; the output is unchanged on failure.
/// Deterministic for the same files and parameters. Can take seconds for a
/// town-sized area; call it off the frame loop where possible.
bool generateLevelWorld(const std::filesystem::path& projectRoot, const Manifest& manifest,
                        const LevelWorld& world, fuhglgraphics::procedural::GeneratedWorld& output,
                        std::string& error);

/// Sets the authored placements on the ground as LevelLandscape::settle says. Call it on a copy, before the level is used.
void settlePlacements(LevelDocument& level, const fuhglgraphics::procedural::GeneratedWorld& ground);

/// Removes trees, bushes, rocks and clutter closer than `radius` to one of `places`, so
/// buildings and spawn points of a level stay free.
void clearLandscape(fuhglgraphics::procedural::GeneratedWorld& world, const std::vector<fuhgl::math::Vec3>& places, float radius);

/// A lighter plant with at most `maxTriangles`. The generator's trees
/// have up to 28,000, mostly loose leaves that fuhgl::render::reduceMesh cannot merge: keep the thick
/// branches and fewer, larger leaves of 4 triangles. Plants without leaves use reduceMesh.
fuhgl::render::MeshData simplifiedPlant(const fuhgl::render::MeshData& plant, std::size_t maxTriangles);
/// simplifiedPlant() for every shared plant mesh of the world.
/// `leafCards`: see leafyPlant(); only for the picture "high".
void simplifyPlants(fuhglgraphics::procedural::GeneratedWorld& world, std::size_t maxTriangles, bool leafCards = false);
/// The same plant with a full crown of leaf cards (fuhglgraphics/procedural/foliage.hpp) instead of few large leaves.
/// Only the deferred renderer cuts leaves out of the cards. Plants without loose leaves use simplifiedPlant().
fuhgl::render::MeshData leafyPlant(const fuhgl::render::MeshData& plant, std::size_t maxTriangles, bool needles = false);
/// A detail level of a leafyPlant(): `share` of its cards and wood; other plants use simplifiedPlant().
fuhgl::render::MeshData distantPlant(const fuhgl::render::MeshData& plant, float share);

/// Flat, empty ground for levels without a world: a square of `size` world
/// units at height 0 (no vegetation, buildings or water), built through the
/// same imported-terrain path, so play and collision behave the same way.
/// Deterministic; used by play sessions and the player.
bool generateFlatWorld(float size, fuhglgraphics::procedural::GeneratedWorld& output, std::string& error);

/// One furnished prop of a generated dungeon, baked into a single prop-space
/// mesh (LOD 0) and placed by position and yaw (radians about +Y).
struct DungeonPropMesh {
    fuhgl::render::MeshData mesh;
    fuhgl::math::Vec3 position{};
    float yaw = 0.f;
    fuhglgraphics::procedural::AssetBounds footprint; ///< world space
    bool door = false;                                ///< closes a portal
};

/// A level's dungeon world: rooms, portals, architecture meshes, lights and
/// the baked props. Floors are at y = 0 and the layout is centered near the
/// origin.
struct LevelDungeonContent {
    fuhgl::render::MeshData water, glow; ///< caves: water surfaces, shining crystals and mushrooms; nothing collides with them
    fuhglgraphics::procedural::DungeonLevel level; ///< room overrides applied (props/lights filtered)
    std::vector<DungeonPropMesh> props;
    std::vector<std::string> roomTags;             ///< per room id; "" = no tag
    /// Placements from the spawn rules on room spawn sockets, facing the room
    /// center. IDs "dungeon-r<room>-s<socket>" are stable for one layout.
    std::vector<LevelPlacement> spawns;
    std::vector<unsigned> spawnRooms;              ///< room of each spawn
};

/// Add the dungeon's spawns to a copy of the level as authored placements, so
/// resolveLevel/instantiateLevel materialize them for a game run. Fails when an
/// authored placement already uses a spawn ID.
bool appendDungeonSpawns(LevelDocument& level, const LevelDungeonContent& dungeon, std::string& error);

/// Generate a dungeon world (kind Dungeon) with the FuhGlGraphics modular
/// dungeon generator and apply its room overrides (which must match the
/// generated topology hash). Deterministic for the same parameters and seed;
/// the output is unchanged on failure.
bool generateLevelDungeon(const LevelWorld& world, LevelDungeonContent& output, std::string& error);

} // namespace fuhgame::project
