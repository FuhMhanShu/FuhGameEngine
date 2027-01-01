#include <fuhgame/runtime/graphics_options.hpp>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

namespace fuhgame::runtime {
namespace {
using Kept = std::map<std::string, std::string>; // "standard.shadows" -> "on"
Kept read(const std::filesystem::path& file) {
    Kept kept;
    std::ifstream in(file);
    std::string name, value;
    while (in >> name >> value) kept[name] = value;
    return kept;
}
constexpr const char *simple = "simple", *fullscreen = "fullscreen";
bool forBoth(const std::string& id) { return id == simple || id == fullscreen; } ///< not per renderer, untouched by "all"
bool keptOn(const std::filesystem::path& folder, const char* id) {
    const auto kept = read(folder / "graphics.cfg");
    const auto found = kept.find(id);
    return found != kept.end() && found->second == "on";
}
std::string prefix(bool high) { return high ? "high." : "standard."; }
} // namespace

namespace {
GraphicsOption resolution() { return {"resolution", "engine.graphics.resolution", true, {"auto", "150", "125", "100", "85", "75", "65", "50"}}; }
/// How many particles; "particles" switches them off altogether.
GraphicsOption effects() { return {"effects", "engine.graphics.effects", true, {"100", "60", "30"}, 0, "", "engine.graphics.effects.help"}; }
bool choose(GraphicsOption& option, const std::string& value) {
    const auto found = std::find(option.choices.begin(), option.choices.end(), value);
    if (found == option.choices.end()) return false;
    option.chosen = int(found - option.choices.begin());
    return true;
}
} // namespace

float resolutionShare(const GraphicsOptions& options) {
    for (const auto& option : options)
        if (option.id == "resolution" && option.chosen > 0 && option.chosen < int(option.choices.size())) return float(std::atoi(option.choices[std::size_t(option.chosen)].c_str())) / 100.f;
    return 0.f;
}

GraphicsOptions graphicsOptions(bool high) {
    if (high) return {{"shadows", "engine.graphics.shadows"}, {"lampshadows", "engine.graphics.lampshadows"}, {"occlusion", "engine.graphics.occlusion"}, {"bounce", "engine.graphics.bounce"}, {"glow", "engine.graphics.glow"},
                      {"rays", "engine.graphics.rays"}, {"mood", "engine.graphics.mood"}, {"outlines", "engine.graphics.outlines"}, {"smoothing", "engine.graphics.smoothing"},
                      {"grass", "engine.graphics.grass"}, {"particles", "engine.graphics.particles"}, effects(), {"automatic", "engine.graphics.automatic"}, resolution()};
    return {{"shadows", "engine.graphics.shadows"}, {"ground", "engine.graphics.ground"}, {"relief", "engine.graphics.relief"}, {"sky", "engine.graphics.sky"}, {"haze", "engine.graphics.haze"}, {"light", "engine.graphics.light"},
            {"smoothing", "engine.graphics.smoothing4", false}, {"particles", "engine.graphics.particles"}, effects(), {"automatic", "engine.graphics.automatic"}, resolution()};
}

bool isOn(const GraphicsOptions& options, const std::string& id) {
    return std::any_of(options.begin(), options.end(), [&](const auto& option) { return option.id == id && option.on; });
}

bool changeGraphics(GraphicsOptions& options, const std::string& text, std::string& error) {
    auto changed = options;
    std::stringstream parts(text);
    std::string part;
    while (std::getline(parts, part, ',')) {
        const auto equals = part.find('=');
        const auto name = part.substr(0, equals), value = equals == std::string::npos ? std::string() : part.substr(equals + 1);
        bool found = false;
        for (auto& option : changed)
            if (!option.choices.empty()) { if (option.id == name) found = choose(option, value); }
            else if ((name == "all" && !forBoth(option.id)) || option.id == name) found = value == "on" || value == "off", option.on = value == "on";
        if (found) continue;
        error = "Unknown option \"" + part + "\", known are all";
        for (const auto& option : options) {
            error += ", " + option.id;
            for (std::size_t i = 0; i < option.choices.size(); ++i) error += (i ? "|" : "=") + option.choices[i];
        }
        error += "; the others with =on or =off";
        return false;
    }
    options = std::move(changed);
    return true;
}

void loadGraphics(const std::filesystem::path& folder, bool high, GraphicsOptions& options) {
    const auto kept = read(folder / "graphics.cfg");
    for (auto& option : options)
        if (const auto found = kept.find(prefix(high) + option.id); !option.choices.empty()) { if (found != kept.end()) choose(option, found->second); }
        else if (found != kept.end() && (found->second == "on" || found->second == "off"))
            option.on = found->second == "on";
}

bool saveGraphics(const std::filesystem::path& folder, bool high, const GraphicsOptions& options) {
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    auto kept = read(folder / "graphics.cfg");
    for (const auto& option : options) kept[forBoth(option.id) ? option.id : prefix(high) + option.id] = !option.choices.empty() ? option.choices[std::size_t(option.chosen)] : option.on ? "on" : "off";
    std::ofstream file(folder / "graphics.cfg", std::ios::trunc);
    for (const auto& [name, value] : kept) file << name << ' ' << value << '\n';
    return bool(file);
}

GraphicsOption simpleGraphics(bool on) { return {simple, "engine.graphics.simple", on}; }

GraphicsOption fullscreenOption(bool on) { return {fullscreen, "engine.graphics.fullscreen", on}; }

bool wantsSimpleGraphics(const std::filesystem::path& folder) { return keptOn(folder, simple); }
bool wantsFullscreen(const std::filesystem::path& folder) { return keptOn(folder, fullscreen); }

GraphicsOptions comfortOptions() {
    return {{"textsize", "engine.comfort.textsize", true, {"100", "115", "130"}, 0, "", "engine.comfort.textsize.help"},
            {"clearcolours", "engine.comfort.colours", false, {}, 0, "", "engine.comfort.colours.help"},
            {"flashes", "engine.comfort.flashes", true, {}, 0, "", "engine.comfort.flashes.help"},
            {"camerareactions", "engine.comfort.camerareactions", true, {}, 0, "", "engine.comfort.camerareactions.help"},
            {"hitstop", "engine.comfort.hitstop", true, {}, 0, "", "engine.comfort.hitstop.help"}};
}

void loadComfort(const std::filesystem::path& folder, GraphicsOptions& options) {
    const auto kept = read(folder / "comfort.cfg");
    for (auto& option : options)
        if (const auto found = kept.find(option.id); found == kept.end()) continue;
        else if (!option.choices.empty()) choose(option, found->second);
        else if (found->second == "on" || found->second == "off") option.on = found->second == "on";
}

bool saveComfort(const std::filesystem::path& folder, const GraphicsOptions& options) {
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    std::ofstream file(folder / "comfort.cfg", std::ios::trunc);
    for (const auto& option : options) file << option.id << ' ' << (!option.choices.empty() ? option.choices[std::size_t(option.chosen)] : option.on ? "on" : "off") << '\n';
    return bool(file);
}

float shareOf(const GraphicsOptions& options, const std::string& id) {
    for (const auto& option : options)
        if (option.id == id && option.chosen < int(option.choices.size())) return float(std::atoi(option.choices[std::size_t(option.chosen)].c_str())) / 100.f;
    return 1.f;
}

} // namespace fuhgame::runtime
