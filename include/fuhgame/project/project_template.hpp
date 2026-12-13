#pragma once

/// @file project_template.hpp
/// @brief Create a new, ready-to-edit project folder from a built-in template.

#include <filesystem>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Built-in starting points. Every template has a marker prefab and a start
/// level; Empty adds a "spawn" placement on flat ground, Dungeon a generated
/// medieval dungeon (seed 1) whose entrance is the start.
enum class ProjectTemplate { Empty, Dungeon };

/// Stable template key ("leer", "dungeon") and its inverse.
const char* projectTemplateName(ProjectTemplate kind) noexcept;
bool projectTemplateFromName(const std::string& name, ProjectTemplate& out) noexcept;

/// A project ID from a display name: lowercase ASCII letters and digits,
/// German umlauts transliterated (ä -> ae, ß -> ss), everything else becomes
/// one '-'. Empty when nothing usable remains.
std::string projectIdFromName(const std::string& name);

/// Create `folder` (it must not exist, or be an empty directory) with
/// project.json, levels/start.json and prefabs/marker.json. `name` is the
/// display name (1..64 bytes of valid text). On failure every created file
/// and directory is removed again and error describes the reason.
bool createProject(const std::filesystem::path& folder, const std::string& name,
                   ProjectTemplate kind, const std::string& engineVersion, std::string& error);

/// Subfolders of `parent` that contain a project.json, sorted by name
/// (no recursion; unreadable folders are skipped).
std::vector<std::filesystem::path> findProjects(const std::filesystem::path& parent);

} // namespace fuhgame::project
