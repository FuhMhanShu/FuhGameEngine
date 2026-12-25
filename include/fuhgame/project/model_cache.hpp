#pragma once

/// @file model_cache.hpp
/// @brief Keeps the meshes a game module builds in a file, so that only the first start computes them.

#include <fuhgame/project/model_mesh.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Reads the models from `file` when it was written with the same `key`, otherwise calls `build` and
/// writes the file. The key must change with everything the models depend on: the program
/// (`fileStamp(executablePath(argv[0]))`) and the data it reads. A missing, damaged or unwritable file
/// only costs time.
std::vector<ModelMesh> cachedModels(const std::filesystem::path& file, const std::string& key,
                                    const std::function<std::vector<ModelMesh>()>& build);

/// Size and time of the last change; empty when the file cannot be read.
std::string fileStamp(const std::filesystem::path& file);

} // namespace fuhgame::project
