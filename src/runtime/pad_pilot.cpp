#include <fuhgame/runtime/pad_pilot.hpp>
#include <fuhgame/runtime/texts.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace fuhgame::runtime {
using fuhgl::Key;
using fuhgl::PadButton;
namespace {
struct Named { const char* id; const char* name; PadButton button; };
constexpr std::array<Named, 15> buttons{{
    {"a", "A", PadButton::A}, {"b", "B", PadButton::B}, {"x", "X", PadButton::X}, {"y", "Y", PadButton::Y},
    {"leftbumper", "LB", PadButton::LeftBumper}, {"rightbumper", "RB", PadButton::RightBumper}, {"back", "engine.pad.back", PadButton::Back},
    {"start", "Start", PadButton::Start}, {"guide", "Guide", PadButton::Guide}, {"leftstick", "LS", PadButton::LeftStick}, {"rightstick", "RS", PadButton::RightStick},
    {"up", "engine.pad.up", PadButton::Up}, {"down", "engine.pad.down", PadButton::Down}, {"left", "engine.pad.left", PadButton::Left}, {"right", "engine.pad.right", PadButton::Right}}};
constexpr const char* held[] = {"leftbumper", "rightbumper"};

std::set<std::string> downNow(const fuhgl::PadState& pad) {
    std::set<std::string> out;
    for (const auto& one : buttons) if (pad.down(one.button)) out.insert(one.id);
    if (pad.leftTrigger > .5f) out.insert("lefttrigger");
    if (pad.rightTrigger > .5f) out.insert("righttrigger");
    return out;
}
/// Fine near the middle, fast at the edge.
fuhgl::PadStick curved(fuhgl::PadStick s) {
    const float length = std::sqrt(s.x * s.x + s.y * s.y);
    return {s.x * length, s.y * length};
}
} // namespace

bool validPadName(const std::string& name) {
    const auto plain = [](const std::string& id) {
        if (id == "righttrigger") return true;
        return id != "a" && id != "start" && id != "guide" && std::any_of(buttons.begin(), buttons.end(), [&](const Named& one) { return id == one.id; });
    };
    const auto plus = name.find('+');
    if (plus == std::string::npos) return plain(name);
    const auto first = name.substr(0, plus), second = name.substr(plus + 1);
    return (first == held[0] || first == held[1]) && second != first && plain(second);
}

std::string padName(const std::string& name) {
    const auto plain = [](const std::string& id) -> std::string {
        if (id == "righttrigger") return "RT";
        for (const auto& one : buttons) if (id == one.id) return text(one.name);
        return id;
    };
    const auto plus = name.find('+');
    return plus == std::string::npos ? plain(name) : plain(name.substr(0, plus)) + "+" + plain(name.substr(plus + 1));
}

void PadPilot::bind(const std::string& pad, Key key) { if (validPadName(pad)) bound_[pad] = key; }

PadActions PadPilot::step(const fuhgl::PadState* pad, float seconds, const PadSituation& where) {
    PadActions out;
    const auto now = pad ? downNow(*pad) : std::set<std::string>{};
    const auto left = pad ? fuhgl::padStick(pad->leftX, pad->leftY) : fuhgl::PadStick{};
    const auto right = pad ? curved(fuhgl::padStick(pad->rightX, pad->rightY)) : fuhgl::PadStick{};
    const auto pressed = [&](const std::string& id) { return now.count(id) && !before_.count(id); };
    out.used = std::any_of(now.begin(), now.end(), [&](const std::string& id) { return !before_.count(id); }) || left.x != 0.f || left.y != 0.f || right.x != 0.f || right.y != 0.f;

    if (holding_ && (where.menu || !now.count("a"))) out.release = true, holding_ = false;
    if (walked_ && (where.menu || !where.walking || (left.x == 0.f && left.y == 0.f))) out.halt = where.walking, walked_ = false;
    if (pressed("start")) out.keys.push_back(Key::Escape);

    if (where.menu) {
        if (pressed("a")) out.keys.push_back(Key::Enter);
        if (pressed("b")) out.keys.push_back(Key::Escape);
        Key way = Key::Unknown;
        if (now.count("up") || left.y > .5f) way = Key::Up;
        else if (now.count("down") || left.y < -.5f) way = Key::Down;
        else if (now.count("left") || left.x < -.5f) way = Key::Left;
        else if (now.count("right") || left.x > .5f) way = Key::Right;
        wait_ -= seconds;
        if (way != Key::Unknown && (way != repeated_ || wait_ <= 0.f)) {
            out.keys.push_back(way);
            wait_ = way == repeated_ ? .12f : .4f;
        }
        repeated_ = way;
    } else {
        repeated_ = Key::Unknown;
        if (pressed("a")) out.press = holding_ = true;
        for (const auto& id : now) {
            if (!pressed(id)) continue;
            auto found = bound_.end();
            for (const char* with : held) if (found == bound_.end() && id != with && now.count(with)) found = bound_.find(std::string(with) + "+" + id);
            if (found == bound_.end()) found = bound_.find(id);
            if (found != bound_.end()) out.keys.push_back(found->second);
        }
        if (now.count("lefttrigger")) out.turn = right.x, out.zoom = right.y;
        else out.pointerX = right.x * seconds * 1.3f, out.pointerY = -right.y * seconds * 1.3f;
        if (left.x != 0.f || left.y != 0.f) out.walk = left, walked_ = where.walking;
    }
    before_ = now;
    return out;
}

} // namespace fuhgame::runtime
