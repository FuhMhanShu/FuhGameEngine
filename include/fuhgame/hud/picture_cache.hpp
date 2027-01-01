#pragma once

/// @file picture_cache.hpp
/// @brief Keeps the HUD pictures a game draws in a file, so that only the first start draws them.

#include <fuhgame/hud/game_hud.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace fuhgame::hud {

/// Reads the pictures from `file` when it was written with the same `key`, otherwise calls `draw` and writes the file.
/// The key must change with everything the pictures depend on, at least the program, as for project::cachedModels().
/// A missing, damaged or unwritable file only costs time.
std::vector<HudPicture> cachedPictures(const std::filesystem::path& file, const std::string& key,
                                       const std::function<std::vector<HudPicture>()>& draw);

} // namespace fuhgame::hud
