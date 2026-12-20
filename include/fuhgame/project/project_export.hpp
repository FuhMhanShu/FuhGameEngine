#pragma once

/// @file project_export.hpp
/// @brief M10 basis: turn a saved project into a folder that runs without the
/// editor. The folder holds the player program, the game (project.json, the
/// start level and every asset of the manifest, nothing else of the project
/// folder), start scripts, a read-me with controls and credits, and the
/// licence texts of the engine and its libraries.
///
///     <folder>/
///       fuhgame_player(.exe)   the player (renamed copies are fine)
///       game/                  project.json, levels/..., prefabs/..., sounds/...
///       start.sh, start.bat    start the player with the game folder
///       LIESMICH.txt           controls, credits ("Powered by FuhGameEngine ...")
///       licenses/              licence texts (copied from the engine build)

#include <fuhgame/project/manifest.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fuhgame::project {

struct ExportSettings {
    std::filesystem::path player;   ///< the fuhgame_player program to copy
    std::filesystem::path licenses; ///< folder with the licence texts (LICENSE, THIRD_PARTY.md, ...)
};

struct ExportReport {
    std::filesystem::path folder;
    std::vector<std::string> gameFiles; ///< relative to <folder>/game, sorted
    std::uintmax_t bytes = 0;           ///< all copied and written files
};

/// The game files of a project: project.json, the start level and the asset
/// paths of the manifest, sorted and unique. Fails for a path that leaves the
/// project, is missing, is not a regular file or is a link.
bool collectExportFiles(const std::filesystem::path& root, const Manifest& manifest,
                        std::vector<std::string>& files, std::string& error);

/// Export into `folder`, which must be an absolute path that does not exist
/// yet or is an empty folder, and must not be inside the project (nor the
/// project inside it). The copy is checked by loading its manifest and start
/// level again. On failure the partly written folder is removed again.
bool exportProject(const std::filesystem::path& root, const Manifest& manifest, const std::filesystem::path& folder,
                   const ExportSettings& settings, ExportReport& report, std::string& error);

/// The running program's own file (for finding the player and licences next
/// to the editor, and the game next to the player). `argv0` is the fallback.
std::filesystem::path executablePath(const char* argv0);

} // namespace fuhgame::project
