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
    std::string label; ///< key of the text in the menu (texts.hpp)
    bool on = true;
    std::vector<std::string> choices = {}; ///< more than on and off, as kept in files ("auto", "75"); empty = a switch
    int chosen = 0;
    std::string detail = {};               ///< shown behind the choice, e.g. "2160 x 1350"
    std::string help = {};                 ///< key of a sentence shown while the item is selected
    bool operator==(const GraphicsOption& o) const noexcept { return id == o.id && on == o.on && chosen == o.chosen; }
};
using GraphicsOptions = std::vector<GraphicsOption>;

/// What the renderer "high" or "standard" offers, everything on.
GraphicsOptions graphicsOptions(bool high);
bool isOn(const GraphicsOptions& options, const std::string& id); ///< false for an unknown id

/// Sides of the picture as a share of the window: 1 = every pixel, 0 = "auto", the player decides.
float resolutionShare(const GraphicsOptions& options);

/// Changes options by a text such as "shadows=off,haze=on,resolution=75" or "all=off". Unknown names fail and change nothing.
bool changeGraphics(GraphicsOptions& options, const std::string& text, std::string& error);

/// graphics.cfg beside the save games. Each renderer keeps its own choice; unknown lines of other versions stay.
void loadGraphics(const std::filesystem::path& folder, bool high, GraphicsOptions& options);
bool saveGraphics(const std::filesystem::path& folder, bool high, const GraphicsOptions& options);

/// The switch between the two renderers, for a game that starts with "high": on = draw with "standard". One choice for
/// both, kept in the same file; changeGraphics("all=...") leaves it alone.
GraphicsOption simpleGraphics(bool on);
bool wantsSimpleGraphics(const std::filesystem::path& folder);
/// The whole screen instead of a window, kept in the same way.
GraphicsOption fullscreenOption(bool on);
bool wantsFullscreen(const std::filesystem::path& folder);

/// What helps to read and see, the same with every renderer: "textsize" (100, 115, 130), "clearcolours", "flashes", "camerareactions".
/// Kept in comfort.cfg beside the save games. The command line changes them with --comfort, like --graphics.
GraphicsOptions comfortOptions();
void loadComfort(const std::filesystem::path& folder, GraphicsOptions& options);
bool saveComfort(const std::filesystem::path& folder, const GraphicsOptions& options);
/// "115" -> 1.15, also "effects" of graphicsOptions; 1 for an unknown id.
float shareOf(const GraphicsOptions& options, const std::string& id);

} // namespace fuhgame::runtime
