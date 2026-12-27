#include <fuhgame/runtime/graphics_options.hpp>

#include <algorithm>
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
constexpr const char* simple = "simple";
std::string prefix(bool high) { return high ? "high." : "standard."; }
} // namespace

GraphicsOptions graphicsOptions(bool high) {
    if (high) return {{"shadows", "Schatten"}, {"lampshadows", "Lampenschatten"}, {"occlusion", "Umgebungsschatten"}, {"glow", "Lichtschein"},
                      {"rays", "Sonnenstrahlen"}, {"mood", "Dunst und Stimmung"}, {"outlines", "Konturen"}, {"smoothing", "Kantenglättung"},
                      {"grass", "Gras"}, {"particles", "Partikel"}, {"automatic", "Automatisch anpassen"}};
    return {{"shadows", "Schatten"}, {"ground", "Bodenstruktur"}, {"sky", "Himmel"}, {"haze", "Dunst"}, {"light", "Licht und Farbe"},
            {"particles", "Partikel"},            {"automatic", "Automatisch anpassen"}};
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
            if ((name == "all" && option.id != simple) || option.id == name) { option.on = value == "on"; found = true; }
        if (found && (value == "on" || value == "off")) continue;
        error = "Unknown graphics option \"" + part + "\", known are all";
        for (const auto& option : options) error += ", " + option.id;
        error += " with =on or =off";
        return false;
    }
    options = std::move(changed);
    return true;
}

void loadGraphics(const std::filesystem::path& folder, bool high, GraphicsOptions& options) {
    const auto kept = read(folder / "graphics.cfg");
    for (auto& option : options)
        if (const auto found = kept.find(prefix(high) + option.id); found != kept.end() && (found->second == "on" || found->second == "off"))
            option.on = found->second == "on";
}

bool saveGraphics(const std::filesystem::path& folder, bool high, const GraphicsOptions& options) {
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    auto kept = read(folder / "graphics.cfg");
    for (const auto& option : options) kept[option.id == simple ? option.id : prefix(high) + option.id] = option.on ? "on" : "off";
    std::ofstream file(folder / "graphics.cfg", std::ios::trunc);
    for (const auto& [name, value] : kept) file << name << ' ' << value << '\n';
    return bool(file);
}

GraphicsOption simpleGraphics(bool on) { return {simple, "Einfache Grafik (schneller)", on}; }

bool wantsSimpleGraphics(const std::filesystem::path& folder) {
    const auto kept = read(folder / "graphics.cfg");
    const auto found = kept.find(simple);
    return found != kept.end() && found->second == "on";
}

} // namespace fuhgame::runtime
