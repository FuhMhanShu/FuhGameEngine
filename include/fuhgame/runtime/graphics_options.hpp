#pragma once

/// @file graphics_options.hpp
/// @brief Parts of the picture the player may switch on and off in the menu, for each of the two renderers,
/// and how the choice is kept for the next start. GL-free.

#include <filesystem>
#include <string>
#include <vector>

namespace fuhgame::runtime {

struct GraphicsOption {
    std::string id;    ///< for files and the command line, e.g. "shadows"
    std::string label; ///< in the menu
    bool on = true;
    bool operator==(const GraphicsOption& o) const noexcept { return id == o.id && on == o.on; }
};
using GraphicsOptions = std::vector<GraphicsOption>;

/// What the renderer "high" or "standard" offers, everything on.
GraphicsOptions graphicsOptions(bool high);
bool isOn(const GraphicsOptions& options, const std::string& id); ///< false for an unknown id

/// Changes options by a text such as "shadows=off,haze=on" or "all=off". Unknown names fail and change nothing.
bool changeGraphics(GraphicsOptions& options, const std::string& text, std::string& error);

/// graphics.cfg beside the save games. Each renderer keeps its own choice; unknown lines of other versions stay.
void loadGraphics(const std::filesystem::path& folder, bool high, GraphicsOptions& options);
bool saveGraphics(const std::filesystem::path& folder, bool high, const GraphicsOptions& options);

/// The switch between the two renderers, for a game that starts with "high": on = draw with "standard". One choice for
/// both, kept in the same file; changeGraphics("all=...") leaves it alone.
GraphicsOption simpleGraphics(bool on);
bool wantsSimpleGraphics(const std::filesystem::path& folder);

} // namespace fuhgame::runtime
