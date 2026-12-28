#pragma once

#include <fuhglgraphics/io/json.hpp>

#include <array>
#include <string>
#include <vector>

namespace fuhgame::project {

/// A field on the ground of a geo world: a turned rectangle that follows the terrain.
struct LevelField {
    /// "strips" (narrow strips with different crops), "wheat", "rye", "plough", "stubble", "cabbage", "flax" or "flowers"
    std::string crop = "strips";
    double x = 0, z = 0;              ///< middle, world units
    double width = 40, length = 60;   ///< 4..200; furrows run along the length
    double turn = 0;                  ///< degrees around the vertical axis, 0 = length along Z
    int seed = 1;                     ///< crops of the strips, 0..100000
    bool operator==(const LevelField& o) const noexcept {
        return crop == o.crop && x == o.x && z == o.z && width == o.width && length == o.length && turn == o.turn && seed == o.seed;
    }
};

/// A dirt track with wheel ruts over the fields. Only drawn: it does not change the ways of NPCs.
struct LevelPath {
    double width = 2.6;                            ///< 0.6..8
    std::vector<std::array<double, 2>> points;     ///< 2..256 points X/Z, rounded when drawn
    bool operator==(const LevelPath& o) const noexcept { return width == o.width && points == o.points; }
};

/// A model that only decorates: a farmhouse, a cow. It stands on the ground. Nobody walks through
/// models with ModelMesh::solid; all others have no collision. Several frames play in a loop.
struct LevelScenery {
    std::string model;                ///< `runtime::Model` of a native module or mesh of the project
    double x = 0, z = 0, turn = 0;    ///< world units, degrees
    double roam = 0;                  ///< strolls this many metres around its place, 0..80 (runtime::Roamer)
    double speed = 1;                 ///< m/s, 0.1..8
    std::string walk;                 ///< model while it walks; empty = the same
    bool dayOnly = false;             ///< "day": goes home at dusk
    double size = 1;                  ///< scale, 0.2..5: e.g. trees of different height
    bool operator==(const LevelScenery& o) const noexcept {
        return model == o.model && x == o.x && z == o.z && turn == o.turn && roam == o.roam && speed == o.speed && size == o.size && walk == o.walk && dayOnly == o.dayOnly;
    }
};

/// One tree at a chosen place, taken from the generated wood of the level: same mesh, wind, distant picture and batches.
struct LevelPlant {
    double x = 0, z = 0;
    double height = 8;                ///< metres, 1..30
    bool operator==(const LevelPlant& o) const noexcept { return x == o.x && z == o.z && height == o.height; }
};

/// Birds circling over a place, by day and not in heavy rain. The world generator adds its own over lakes and woods.
struct LevelFlock {
    double x = 0, z = 0, height = 25;  ///< centre, metres above the ground 3..200
    double radius = 25;                ///< 5..200
    int count = 12;                    ///< 1..60
    double size = 1;                   ///< larger than life for a camera far away, 0.3..5
    bool operator==(const LevelFlock& o) const noexcept {
        return x == o.x && z == o.z && height == o.height && radius == o.radius && count == o.count && size == o.size;
    }
};

/// Level ground for something wide, e.g. a tower or a house on a slope. Around it the ground runs out softly.
struct LevelPad {
    double x = 0, z = 0, radius = 4;  ///< the flat part, 1..40
    bool operator==(const LevelPad& o) const noexcept { return x == o.x && z == o.z && radius == o.radius; }
};

/// How densely a geo world is planted and what lives in it. Optional member "landscape" of a
/// geo "world"; absent = the sparse defaults of the world generator, no textures, no life.
struct LevelLandscape {
    std::string era = "modern"; ///< houses, roads, bridges: "modern", "medieval" or "antique"
    std::string climate = "zones"; ///< plants: "zones" (warm in the middle, cold at the north and south edge) or "temperate" (central Europe everywhere)
    int trees = 1500;           ///< at most; placed where land use and climate allow, 0..20000
    int bushes = 2000;          ///< at most, 0..20000
    double treeSpacing = 5;     ///< smallest distance between two trees in units, 2..50
    double treeSize = 1;        ///< enlarges trees, at most to about 20 units, 1..4 (generator: mostly 3 to 5)
    double conifers = 0;        ///< share of spruces and firs among the trees of a "temperate" climate, in groups, 0..1
    int variants = 3;           ///< shared plant meshes per climate and habit, 1..16
    int grass = 40000;          ///< grass tufts around the placements (picture "high"), 0..200000
    int flowers = 0;            ///< clumps of wild flowers in patches on open grass, 0..40000; the picture "standard" shows a third
    double clearRadius = 6;     ///< no plants this close to a placement, 0..50
    double wind = 4;            ///< m/s; bends plants and drives leaves, 0..30
    double windDirection = 45;  ///< degrees the wind blows toward, 0 = +Z, -360..360
    bool life = true;           ///< birds, insects, fireflies, drifting leaves
    double mood = 0;            ///< the engine's post pass in the picture "high": mist, colours of the hour, crisp relief, 0..1
    double colour = 1;          ///< strength of all colours in the picture "high", 0.5..2
    double settle = 0;          ///< placements at most this far above or below the ground are set on it, 0..10; 0 = they keep their height
    double roadWear = 0;        ///< before the modern era, 0..1: roads grow into the land (loose edges, potholes, puddles, weeds), paved ones get old stone bridges, tracks wooden ones; 0 = clean ribbons
    bool walkAll = false;       ///< heroes and NPCs find their way across the whole level, not only around the placements
    std::vector<LevelPad> pads;         ///< at most 1024
    std::vector<LevelField> fields;     ///< at most 128
    std::vector<LevelPath> paths;       ///< at most 128
    std::vector<LevelScenery> scenery;  ///< at most 1024
    std::vector<LevelPlant> plants;     ///< at most 2048; needs `trees` above 0
    std::vector<LevelFlock> flocks;     ///< at most 16
    bool valid() const noexcept;
    bool operator==(const LevelLandscape& o) const noexcept {
        return era == o.era && climate == o.climate && trees == o.trees && bushes == o.bushes && treeSpacing == o.treeSpacing && treeSize == o.treeSize && conifers == o.conifers &&
               variants == o.variants && grass == o.grass && flowers == o.flowers && roadWear == o.roadWear && walkAll == o.walkAll && clearRadius == o.clearRadius && wind == o.wind &&
               windDirection == o.windDirection && life == o.life && colour == o.colour && mood == o.mood && fields == o.fields && paths == o.paths && scenery == o.scenery && plants == o.plants && flocks == o.flocks && settle == o.settle && pads == o.pads;
    }
};

fuhglgraphics::io::Json levelLandscapeJson(const LevelLandscape& landscape);
/// Strict: only known members, each optional, values in range.
bool parseLevelLandscape(const fuhglgraphics::io::Json& value, LevelLandscape& output, std::string& error);

} // namespace fuhgame::project
