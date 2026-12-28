#include <fuhgame/project/level_landscape.hpp>
#include "document_validation.hpp"

#include <fuhgame/project/field_mesh.hpp>
#include <fuhglgraphics/procedural/era.hpp>

#include <algorithm>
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
    return fuhglgraphics::procedural::eraFromName(era.c_str(), parsed) && (climate == "zones" || climate == "temperate") && in(trees, 0, 20000) && in(bushes, 0, 20000) &&
           in(treeSpacing, 2, 50) && in(treeSize, 1, 4) && in(conifers, 0, 1) && in(variants, 1, 16) && in(grass, 0, 200000) && in(flowers, 0, 40000) && in(clearRadius, 0, 50) &&
           in(wind, 0, 30) && in(windDirection, -360, 360) && in(colour, 0.5, 2) && in(mood, 0, 1) && in(settle, 0, 10) && in(roadWear, 0, 1) && pads.size() <= 1024 &&
           std::all_of(pads.begin(), pads.end(), [&](const LevelPad& p) { return in(p.x, -50000, 50000) && in(p.z, -50000, 50000) && in(p.radius, 1, 40); }) && fields.size() <= 128 && paths.size() <= 128 && scenery.size() <= 1024 &&
           std::all_of(fields.begin(), fields.end(), [&](const LevelField& f) {
               return validCrop(f.crop) && in(f.x, -50000, 50000) && in(f.z, -50000, 50000) && in(f.width, 4, 200) && in(f.length, 4, 200) &&
                      in(f.turn, -360, 360) && in(f.seed, 0, 100000); }) &&
           std::all_of(paths.begin(), paths.end(), [&](const LevelPath& p) {
               return in(p.width, 0.6, 8) && p.points.size() >= 2 && p.points.size() <= 256 && std::all_of(p.points.begin(), p.points.end(), [&](const auto& q) {
                   return in(q[0], -50000, 50000) && in(q[1], -50000, 50000); }); }) &&
           std::all_of(scenery.begin(), scenery.end(), [&](const LevelScenery& s) {
               return !s.model.empty() && s.model.size() <= 64 && in(s.x, -50000, 50000) && in(s.z, -50000, 50000) && in(s.turn, -360, 360) && in(s.size, 0.2, 5) && in(s.roam, 0, 80) && in(s.speed, 0.1, 8) && s.walk.size() <= 64; }) &&
           plants.size() <= 2048 && std::all_of(plants.begin(), plants.end(), [&](const LevelPlant& p) {
               return in(p.x, -50000, 50000) && in(p.z, -50000, 50000) && in(p.height, 1, 30); }) &&
           flocks.size() <= 16 && std::all_of(flocks.begin(), flocks.end(), [&](const LevelFlock& f) {
               return in(f.x, -50000, 50000) && in(f.z, -50000, 50000) && in(f.height, 3, 200) && in(f.radius, 5, 200) && in(f.count, 1, 60) && in(f.size, 0.3, 5); });
}

Json levelLandscapeJson(const LevelLandscape& l) {
    Json value = objectValue();
    value.obj["era"] = stringValue(l.era);
    if (l.climate != "zones") value.obj["climate"] = stringValue(l.climate);
    value.obj["trees"] = numberValue(l.trees);
    value.obj["bushes"] = numberValue(l.bushes);
    value.obj["treeSpacing"] = numberValue(l.treeSpacing);
    value.obj["treeSize"] = numberValue(l.treeSize);
    if (l.conifers != 0) value.obj["conifers"] = numberValue(l.conifers);
    value.obj["variants"] = numberValue(l.variants);
    value.obj["grass"] = numberValue(l.grass);
    if (l.flowers != 0) value.obj["flowers"] = numberValue(l.flowers);
    value.obj["clearRadius"] = numberValue(l.clearRadius);
    value.obj["wind"] = numberValue(l.wind);
    value.obj["windDirection"] = numberValue(l.windDirection);
    Json life; life.type = Json::Type::Bool; life.boolean = l.life;
    value.obj["life"] = life;
    if (l.walkAll) { life.boolean = true; value.obj["walkAll"] = life; }
    if (l.roadWear != 0) value.obj["roadWear"] = numberValue(l.roadWear);
    if (l.colour != 1) value.obj["colour"] = numberValue(l.colour);
    if (l.mood != 0) value.obj["mood"] = numberValue(l.mood);
    if (l.settle != 0) value.obj["settle"] = numberValue(l.settle);
    Json list; list.type = Json::Type::Array;
    if (!l.pads.empty()) {
        auto pads = list;
        for (const auto& p : l.pads) {
            Json item = objectValue();
            for (const auto& [name, number] : {std::pair{"x", p.x}, {"z", p.z}, {"radius", p.radius}}) item.obj[name] = numberValue(number);
            pads.arr.push_back(std::move(item));
        }
        value.obj["pads"] = std::move(pads);
    }
    if (!l.fields.empty()) {
        auto fields = list;
        for (const auto& f : l.fields) {
            Json item = objectValue();
            item.obj["crop"] = stringValue(f.crop);
            for (const auto& [name, number] : std::map<std::string, double>{{"x", f.x}, {"z", f.z}, {"width", f.width}, {"length", f.length}, {"turn", f.turn}, {"seed", double(f.seed)}})
                item.obj[name] = numberValue(number);
            fields.arr.push_back(std::move(item));
        }
        value.obj["fields"] = std::move(fields);
    }
    if (!l.paths.empty()) {
        auto paths = list;
        for (const auto& p : l.paths) {
            Json item = objectValue();
            item.obj["width"] = numberValue(p.width);
            auto points = list;
            for (const auto& q : p.points) {
                auto pair = list;
                pair.arr = {numberValue(q[0]), numberValue(q[1])};
                points.arr.push_back(std::move(pair));
            }
            item.obj["points"] = std::move(points);
            paths.arr.push_back(std::move(item));
        }
        value.obj["paths"] = std::move(paths);
    }
    if (!l.scenery.empty()) {
        auto scenery = list;
        for (const auto& s : l.scenery) {
            Json item = objectValue();
            item.obj["model"] = stringValue(s.model);
            item.obj["x"] = numberValue(s.x);
            item.obj["z"] = numberValue(s.z);
            item.obj["turn"] = numberValue(s.turn);
            if (s.size != 1) item.obj["size"] = numberValue(s.size);
            if (s.roam > 0) {
                item.obj["roam"] = numberValue(s.roam);
                item.obj["speed"] = numberValue(s.speed);
                if (!s.walk.empty()) item.obj["walk"] = stringValue(s.walk);
                if (s.dayOnly) {
                    item.obj["day"].type = Json::Type::Bool;
                    item.obj["day"].boolean = true;
                }
            }
            scenery.arr.push_back(std::move(item));
        }
        value.obj["scenery"] = std::move(scenery);
    }
    if (!l.plants.empty()) {
        auto plants = list;
        for (const auto& p : l.plants) {
            Json item = objectValue();
            for (const auto& [name, number] : {std::pair{"x", p.x}, {"z", p.z}, {"height", p.height}}) item.obj[name] = numberValue(number);
            plants.arr.push_back(std::move(item));
        }
        value.obj["plants"] = std::move(plants);
    }
    if (!l.flocks.empty()) {
        auto flocks = list;
        for (const auto& f : l.flocks) {
            Json item = objectValue();
            for (const auto& [name, number] : {std::pair{"x", f.x}, {"z", f.z}, {"height", f.height}, {"radius", f.radius}, {"count", double(f.count)}, {"size", f.size}})
                item.obj[name] = numberValue(number);
            flocks.arr.push_back(std::move(item));
        }
        value.obj["flocks"] = std::move(flocks);
    }
    return value;
}

bool parseLevelLandscape(const Json& value, LevelLandscape& output, std::string& error) {
    if (!value.isObject()) return fail(error, "Landscape must be an object");
    LevelLandscape l;
    const std::map<std::string, int*> counts{{"trees", &l.trees}, {"bushes", &l.bushes}, {"variants", &l.variants}, {"grass", &l.grass}, {"flowers", &l.flowers}};
    const std::map<std::string, double*> numbers{{"treeSpacing", &l.treeSpacing}, {"treeSize", &l.treeSize}, {"conifers", &l.conifers}, {"clearRadius", &l.clearRadius},
                                                 {"wind", &l.wind}, {"windDirection", &l.windDirection}, {"colour", &l.colour}, {"mood", &l.mood}, {"settle", &l.settle}, {"roadWear", &l.roadWear}};
    // One object of a list: `text` is its string member, all others are numbers.
    const auto read = [](const Json& item, const char* textName, std::string& text, const std::map<std::string, double*>& members) {
        if (!item.isObject()) return false;
        for (const auto& [name, member] : item.obj) {
            if (name == textName && member.isString()) text = member.str;
            else if (members.count(name) && member.isNumber()) *members.at(name) = member.number;
            else return false;
        }
        return true;
    };
    for (const auto& [name, member] : value.obj) {
        if (name == "era" && member.isString()) l.era = member.str;
        else if (name == "climate" && member.isString()) l.climate = member.str;
        else if (name == "walkAll" && member.type == Json::Type::Bool) l.walkAll = member.boolean;
        else if (name == "life" && member.type == Json::Type::Bool) l.life = member.boolean;
        else if (name == "fields" && member.isArray() && member.size() <= 128) {
            for (const auto& item : member.arr) {
                LevelField f;
                double seed = f.seed;
                if (!read(item, "crop", f.crop, {{"x", &f.x}, {"z", &f.z}, {"width", &f.width}, {"length", &f.length}, {"turn", &f.turn}, {"seed", &seed}}) ||
                    !(seed >= 0 && seed <= 100000) || std::floor(seed) != seed) return fail(error, "Landscape: invalid field");
                f.seed = int(seed);
                l.fields.push_back(std::move(f));
            }
        } else if (name == "paths" && member.isArray() && member.size() <= 128) {
            for (const auto& item : member.arr) {
                LevelPath p;
                if (!item.isObject()) return fail(error, "Landscape: invalid path");
                for (const auto& [key, part] : item.obj) {
                    if (key == "width" && part.isNumber()) p.width = part.number;
                    else if (key == "points" && part.isArray() && part.size() <= 256) {
                        for (const auto& q : part.arr) {
                            if (!q.isArray() || q.size() != 2 || !q.arr[0].isNumber() || !q.arr[1].isNumber()) return fail(error, "Landscape: invalid path");
                            p.points.push_back({q.arr[0].number, q.arr[1].number});
                        }
                    } else return fail(error, "Landscape: invalid path");
                }
                l.paths.push_back(std::move(p));
            }
        } else if (name == "scenery" && member.isArray() && member.size() <= 1024) {
            for (const auto& item : member.arr) {
                LevelScenery s;
                Json plain = item; // without the members that `read` does not know
                if (item.isObject()) {
                    if (item.contains("walk")) {
                        if (!item.at("walk").isString()) return fail(error, "Landscape: invalid scenery");
                        s.walk = item.at("walk").str;
                        plain.obj.erase("walk");
                    }
                    if (item.contains("day")) {
                        if (item.at("day").type != Json::Type::Bool) return fail(error, "Landscape: invalid scenery");
                        s.dayOnly = item.at("day").boolean;
                        plain.obj.erase("day");
                    }
                }
                if (!read(plain, "model", s.model, {{"x", &s.x}, {"z", &s.z}, {"turn", &s.turn}, {"size", &s.size}, {"roam", &s.roam}, {"speed", &s.speed}})) return fail(error, "Landscape: invalid scenery");
                l.scenery.push_back(std::move(s));
            }
        } else if (name == "pads" && member.isArray() && member.size() <= 1024) {
            for (const auto& item : member.arr) {
                LevelPad p;
                std::string none;
                if (!read(item, "", none, {{"x", &p.x}, {"z", &p.z}, {"radius", &p.radius}})) return fail(error, "Landscape: invalid pad");
                l.pads.push_back(p);
            }
        } else if (name == "plants" && member.isArray() && member.size() <= 2048) {
            for (const auto& item : member.arr) {
                LevelPlant p;
                std::string none;
                if (!read(item, "", none, {{"x", &p.x}, {"z", &p.z}, {"height", &p.height}})) return fail(error, "Landscape: invalid plant");
                l.plants.push_back(p);
            }
        } else if (name == "flocks" && member.isArray() && member.size() <= 16) {
            for (const auto& item : member.arr) {
                LevelFlock f;
                double count = f.count;
                std::string none;
                if (!read(item, "", none, {{"x", &f.x}, {"z", &f.z}, {"height", &f.height}, {"radius", &f.radius}, {"count", &count}, {"size", &f.size}}) ||
                    !(count >= 1 && count <= 60) || std::floor(count) != count) return fail(error, "Landscape: invalid flock");
                f.count = int(count);
                l.flocks.push_back(f);
            }
        } else if (counts.count(name) && integer(member, 0, 200000)) *counts.at(name) = static_cast<int>(member.number);
        else if (numbers.count(name) && member.isNumber()) *numbers.at(name) = member.number;
        else return fail(error, "Landscape: unknown or invalid member " + name);
    }
    if (!l.valid()) return fail(error, "Landscape: value out of range, see docs/concepts/levels.md");
    output = std::move(l);
    return true;
}

} // namespace fuhgame::project
