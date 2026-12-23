#pragma once

#include <fuhglgraphics/io/json.hpp>

#include <string>

namespace fuhgame::project {

/// How densely a geo world is planted and what lives in it. Optional member "landscape" of a
/// geo "world"; absent = the sparse defaults of the world generator, no textures, no life.
struct LevelLandscape {
    std::string era = "modern"; ///< houses, roads, bridges: "modern", "medieval" or "antique"
    int trees = 1500;           ///< at most; placed where land use and climate allow, 0..20000
    int bushes = 2000;          ///< at most, 0..20000
    double treeSpacing = 5;     ///< smallest distance between two trees in units, 2..50
    double treeSize = 1;        ///< enlarges trees, at most to about 20 units, 1..4 (generator: mostly 3 to 5)
    int variants = 3;           ///< shared plant meshes per climate and habit, 1..16
    int grass = 40000;          ///< grass tufts around the placements (picture "high"), 0..200000
    double clearRadius = 6;     ///< no plants this close to a placement, 0..50
    double wind = 4;            ///< m/s; bends plants and drives leaves, 0..30
    double windDirection = 45;  ///< degrees the wind blows toward, 0 = +Z, -360..360
    bool life = true;           ///< birds, insects, fireflies, drifting leaves
    bool valid() const noexcept;
    bool operator==(const LevelLandscape& o) const noexcept {
        return era == o.era && trees == o.trees && bushes == o.bushes && treeSpacing == o.treeSpacing && treeSize == o.treeSize &&
               variants == o.variants && grass == o.grass && clearRadius == o.clearRadius && wind == o.wind &&
               windDirection == o.windDirection && life == o.life;
    }
};

fuhglgraphics::io::Json levelLandscapeJson(const LevelLandscape& landscape);
/// Strict: only known members, each optional, values in range.
bool parseLevelLandscape(const fuhglgraphics::io::Json& value, LevelLandscape& output, std::string& error);

} // namespace fuhgame::project
