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
    fuhglgraphics::procedural::DungeonLevel level; ///< room overrides applied (props/lights filtered)
    std::vector<DungeonPropMesh> props;
    std::vector<std::string> roomTags;             ///< per room id; "" = no tag
};

/// Generate a dungeon world (kind Dungeon) with the FuhGlGraphics modular
/// dungeon generator and apply its room overrides (which must match the
/// generated topology hash). Deterministic for the same parameters and seed;
/// the output is unchanged on failure.
bool generateLevelDungeon(const LevelWorld& world, LevelDungeonContent& output, std::string& error);

} // namespace fuhgame::project
