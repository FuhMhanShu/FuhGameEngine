#pragma once

#include <fuhgame/project/level.hpp>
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

} // namespace fuhgame::project
