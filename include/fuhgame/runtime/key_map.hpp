#pragma once

/// @file key_map.hpp
/// @brief Keys the player may choose. A game lists its controls in game.json, each under the key it has at first:
///
///     "controls": [{"key": "n", "title": "control.night"}, {"key": "f5", "title": "control.save"}]
///
/// Everything behind it (native modules, camera, player) goes on asking for the first key; only the key under the finger
/// changes. Texts name the chosen key with {key:n}, pictures of keys in the HUD follow by themselves. GL-free.

#include <fuhgl/window.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// "n", "5", "space", "f5", "pageup"; "" for keys that cannot be chosen: Esc, Enter and F11 always mean the same.
std::string keyId(fuhgl::Key key);
std::optional<fuhgl::Key> keyFromId(const std::string& id);
/// As printed on it: "N", "Leertaste".
std::string keyName(fuhgl::Key key);

struct Control {
    std::string title;                      ///< text or key of a text
    fuhgl::Key first = fuhgl::Key::Unknown; ///< what the game asks for
    fuhgl::Key chosen = fuhgl::Key::Unknown;
    std::string pad;                        ///< button of a controller (pad_pilot.hpp), empty = none
};

class KeyMap {
public:
    /// Unknown or repeated keys are left out.
    void add(const std::string& key, std::string title, std::string pad = {});
    const std::vector<Control>& controls() const noexcept { return controls_; }
    /// What the pressed key means. Unknown when it was given away and nothing took its place.
    fuhgl::Key meaning(fuhgl::Key pressed) const noexcept;
    /// Whoever had the key gets the old one of this control, so that nothing is ever without a key.
    bool choose(std::size_t control, fuhgl::Key key);
    void reset();
    /// Tells the texts and the HUD ({key:n}); call after every change and every change of language.
    /// `pad`: with the buttons of the controller, because the player is using it.
    void announce(bool pad = false) const;
    /// controls.cfg beside the save games; lines of other versions and broken ones are skipped.
    void load(const std::filesystem::path& folder);
    bool save(const std::filesystem::path& folder) const;

private:
    std::vector<Control> controls_;
};

} // namespace fuhgame::runtime
