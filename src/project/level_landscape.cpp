#include <fuhgame/project/level_landscape.hpp>
#include "document_validation.hpp"

#include <fuhglgraphics/procedural/era.hpp>

#include <cmath>
#include <map>

namespace fuhgame::project {
using namespace detail;
using fuhglgraphics::io::Json;

namespace {
bool integer(const Json& value, double low, double high) {
    return value.isNumber() && value.number >= low && value.number <= high && std::floor(value.number) == value.number;
}
} // namespace

bool LevelLandscape::valid() const noexcept {
    fuhglgraphics::procedural::Era parsed;
    const auto in = [](double value, double low, double high) { return std::isfinite(value) && value >= low && value <= high; };
    return fuhglgraphics::procedural::eraFromName(era.c_str(), parsed) && in(trees, 0, 20000) && in(bushes, 0, 20000) &&
           in(treeSpacing, 2, 50) && in(treeSize, 1, 4) && in(variants, 1, 16) && in(grass, 0, 200000) && in(clearRadius, 0, 50) &&
           in(wind, 0, 30) && in(windDirection, -360, 360);
}

Json levelLandscapeJson(const LevelLandscape& l) {
    Json value = objectValue();
    value.obj["era"] = stringValue(l.era);
    value.obj["trees"] = numberValue(l.trees);
    value.obj["bushes"] = numberValue(l.bushes);
    value.obj["treeSpacing"] = numberValue(l.treeSpacing);
    value.obj["treeSize"] = numberValue(l.treeSize);
    value.obj["variants"] = numberValue(l.variants);
    value.obj["grass"] = numberValue(l.grass);
    value.obj["clearRadius"] = numberValue(l.clearRadius);
    value.obj["wind"] = numberValue(l.wind);
    value.obj["windDirection"] = numberValue(l.windDirection);
    Json life; life.type = Json::Type::Bool; life.boolean = l.life;
    value.obj["life"] = life;
    return value;
}

bool parseLevelLandscape(const Json& value, LevelLandscape& output, std::string& error) {
    if (!value.isObject()) return fail(error, "Landscape must be an object");
    LevelLandscape l;
    const std::map<std::string, int*> counts{{"trees", &l.trees}, {"bushes", &l.bushes}, {"variants", &l.variants}, {"grass", &l.grass}};
    const std::map<std::string, double*> numbers{{"treeSpacing", &l.treeSpacing}, {"treeSize", &l.treeSize}, {"clearRadius", &l.clearRadius},
                                                 {"wind", &l.wind}, {"windDirection", &l.windDirection}};
    for (const auto& [name, member] : value.obj) {
        if (name == "era" && member.isString()) l.era = member.str;
        else if (name == "life" && member.type == Json::Type::Bool) l.life = member.boolean;
        else if (counts.count(name) && integer(member, 0, 200000)) *counts.at(name) = static_cast<int>(member.number);
        else if (numbers.count(name) && member.isNumber()) *numbers.at(name) = member.number;
        else return fail(error, "Landscape: unknown or invalid member " + name);
    }
    if (!l.valid()) return fail(error, "Landscape: value out of range, see docs/concepts/levels.md");
    output = std::move(l);
    return true;
}

} // namespace fuhgame::project
