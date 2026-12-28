#include <fuhgame/hud/game_hud.hpp>
#include <fuhgame/runtime/key_map.hpp>
#include <fuhgame/runtime/pad_pilot.hpp>
#include <fuhgame/runtime/texts.hpp>

#include <algorithm>
#include <array>
#include <fstream>
#include <utility>

namespace fuhgame::runtime {
using fuhgl::Key;
namespace {
struct Named { Key key; const char* id; const char* name; }; ///< name: on the key, or a text
constexpr std::array<Named, 18> named{{
    {Key::Space, "space", "engine.key.space"}, {Key::Left, "left", "engine.key.left"}, {Key::Right, "right", "engine.key.right"},
    {Key::Up, "up", "engine.key.up"}, {Key::Down, "down", "engine.key.down"}, {Key::LeftShift, "leftshift", "engine.key.leftshift"},
    {Key::RightShift, "rightshift", "engine.key.rightshift"}, {Key::LeftControl, "leftcontrol", "engine.key.leftcontrol"},
    {Key::RightControl, "rightcontrol", "engine.key.rightcontrol"}, {Key::Backspace, "backspace", "engine.key.backspace"},
    {Key::Delete, "delete", "engine.key.delete"}, {Key::Insert, "insert", "engine.key.insert"}, {Key::Tab, "tab", "Tab"},
    {Key::Home, "home", "engine.key.home"}, {Key::End, "end", "engine.key.end"}, {Key::PageUp, "pageup", "engine.key.pageup"},
    {Key::PageDown, "pagedown", "engine.key.pagedown"}, {Key::LeftAlt, "leftalt", "Alt"}}};
bool within(Key key, Key first, Key last) { return int(key) >= int(first) && int(key) <= int(last); }
} // namespace

std::string keyId(Key key) {
    if (within(key, Key::A, Key::Z)) return std::string(1, char('a' + int(key) - int(Key::A)));
    if (within(key, Key::Digit0, Key::Digit9)) return std::string(1, char('0' + int(key) - int(Key::Digit0)));
    if (within(key, Key::F1, Key::F12) && key != Key::F11) return "f" + std::to_string(int(key) - int(Key::F1) + 1);
    for (const auto& one : named) if (one.key == key) return one.id;
    return {};
}

std::optional<Key> keyFromId(const std::string& id) {
    if (id.empty()) return std::nullopt;
    for (int key = 1; key <= int(Key::F12); ++key) if (keyId(Key(key)) == id) return Key(key);
    return std::nullopt;
}

std::string keyName(Key key) {
    for (const auto& one : named) if (one.key == key) return text(one.name);
    auto id = keyId(key);
    for (char& c : id) if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return id;
}

void KeyMap::add(const std::string& key, std::string title, std::string pad) {
    const auto first = keyFromId(key);
    if (!first || std::any_of(controls_.begin(), controls_.end(), [&](const Control& one) { return one.first == *first; })) return;
    controls_.push_back({std::move(title), *first, *first, std::move(pad)});
}

Key KeyMap::meaning(Key pressed) const noexcept {
    for (const auto& one : controls_) if (one.chosen == pressed) return one.first;
    for (const auto& one : controls_) if (one.first == pressed) return Key::Unknown;
    return pressed;
}

bool KeyMap::choose(std::size_t control, Key key) {
    if (control >= controls_.size() || keyId(key).empty()) return false;
    for (auto& one : controls_) if (one.chosen == key) one.chosen = controls_[control].chosen;
    controls_[control].chosen = key;
    return true;
}

void KeyMap::reset() { for (auto& one : controls_) one.chosen = one.first; }

void KeyMap::announce(bool pad) const {
    for (const auto& one : controls_) {
        const auto shown = pad && !one.pad.empty() ? padName(one.pad) : keyName(one.chosen);
        setTextConstant("key:" + keyId(one.first), shown);
        hud::setShownKey(keyName(one.first), shown);
    }
}

void KeyMap::load(const std::filesystem::path& folder) {
    std::ifstream file(folder / "controls.cfg");
    // Through choose(): whatever stands in the file, no key is given twice.
    for (std::string first, chosen; file >> first >> chosen;) {
        const auto from = keyFromId(first), to = keyFromId(chosen);
        for (std::size_t i = 0; from && to && i < controls_.size(); ++i) if (controls_[i].first == *from) choose(i, *to);
    }
}

bool KeyMap::save(const std::filesystem::path& folder) const {
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    std::ofstream file(folder / "controls.cfg", std::ios::trunc);
    for (const auto& one : controls_) if (one.chosen != one.first) file << keyId(one.first) << ' ' << keyId(one.chosen) << '\n';
    return bool(file);
}

} // namespace fuhgame::runtime
