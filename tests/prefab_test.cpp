#include <fuhgame/project/prefab.hpp>

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace fuhgame;
using namespace fuhgame::project;
using fuhglgraphics::io::Json;

namespace {
Json json(const char* text) {
    Json result;
    if (!fuhglgraphics::io::parseJson(text, result)) throw std::runtime_error("Invalid test JSON");
    return result;
}

struct Door { bool locked; double speed; std::string mesh; };
struct Marker { int value; };

bool check(bool condition, const char* message, const std::string& error) {
    if (!condition) std::cerr << message << ": " << error << '\n';
    return condition;
}
} // namespace

int main() {
    std::string error;
    ComponentSchemas schemas;
    ComponentSchema door{"door", 1, {
        {"locked", FieldKind::Boolean, json("false"), {}, {}},
        {"speed", FieldKind::Number, json("2"), 0.1, 10.0},
        {"mesh", FieldKind::AssetId, {}, {}, {}},
        {"offset", FieldKind::Vec3, json("[0,0,0]"), -10.0, 10.0},
    }};
    const auto doorFactory = [](entity::Registry& registry, entity::Entity handle,
                                const Json& fields, std::string&) {
        return registry.emplace<Door>(handle, Door{fields.at("locked").asBool(),
            fields.at("speed").asNumber(), fields.at("mesh").str}) != nullptr;
    };
    if (!check(schemas.add(door, doorFactory, error) && !schemas.add(door, doorFactory, error) &&
               schemas.find("door")->fields.size() == 4, "Register schema once", error)) return 1;
    auto badSchema = door;
    badSchema.id = "bad";
    badSchema.fields[1].defaultValue = json("11");
    if (!check(!schemas.add(badSchema, {}, error) && !schemas.find("bad"),
               "Reject invalid default", error)) return 1;
    badSchema = door;
    badSchema.id = "bad";
    badSchema.fields.push_back(badSchema.fields.front());
    if (!check(!schemas.add(badSchema, {}, error), "Reject duplicate field schema", error)) return 1;

    ComponentSchema marker{"marker", 1, {{"value", FieldKind::Integer, json("4"), 0.0, 10.0}}};
    if (!check(schemas.add(marker, [](entity::Registry& registry, entity::Entity handle,
                                      const Json& fields, std::string&) {
            return registry.emplace<Marker>(handle, Marker{fields.at("value").asInt()}) != nullptr;
        }, error), "Marker adapter", error)) return 1;

    ComponentSchema label{"label", 1, {{"text", FieldKind::String, json("\"\""), {}, {}}}};
    Json normalized;
    if (!check(schemas.add(label, {}, error) &&
               schemas.normalize("label", 1, json("{}"), {}, normalized, error) &&
               normalized.at("text").str.empty() &&
               schemas.normalize("label", 1, json(R"({"text":"Door label"})"), {}, normalized, error) &&
               normalized.at("text").str == "Door label" &&
               !schemas.normalize("label", 1, json(R"({"text":23})"), {}, normalized, error) &&
               normalized.at("text").str == "Door label", "String field/default/type", error)) return 1;

    Manifest project;
    project.projectId = "test";
    project.name = "Prefab test";
    project.engineVersion = "0.1.0";
    project.assets = {{"door-mesh", "assets/door.fasset"}};
    Prefab base;
    base.id = "door-prefab";
    // Child first: authored ordering does not require parent-first input.
    base.entities = {{"handle", "frame", {{"marker", 1, json("{}")}}},
                     {"frame", "", {{"door", 1, json(R"({"mesh":"door-mesh"})")}}}};
    PrefabVariant variant;
    variant.id = "locked-door";
    variant.basePrefabId = base.id;
    variant.overrides = {{"frame", "door", "locked", json("true")},
                         {"frame", "door", "speed", json("3.5")}};

    std::string encoded, encodedAgain, variantJson;
    Prefab decoded, resolved;
    PrefabVariant decodedVariant;
    if (!check(encodePrefab(base, schemas, project, encoded, error) &&
               decodePrefab(encoded, schemas, project, decoded, error) &&
               encodePrefab(decoded, schemas, project, encodedAgain, error) &&
               encoded == encodedAgain && !decoded.entities[1].components[0].fields.contains("locked") &&
               encodeVariant(variant, base, schemas, project, variantJson, error) &&
               decodeVariant(variantJson, base, schemas, project, decodedVariant, error) &&
               encodeVariant(decodedVariant, base, schemas, project, encodedAgain, error) &&
               encodedAgain == variantJson &&
               resolvePrefab(base, &decodedVariant, schemas, project, resolved, error) &&
               resolved.entities[1].components[0].fields.at("locked").asBool() &&
               resolved.entities[1].components[0].fields.at("speed").asNumber() == 3.5 &&
               !base.entities[1].components[0].fields.contains("locked"),
               "Roundtrip/defaults/variant/base immutable", error)) return 1;

    auto rejects = [&](const Prefab& candidate, const PrefabVariant* change = nullptr) {
        return !resolvePrefab(candidate, change, schemas, project, resolved, error) &&
            !error.empty() && resolved.id == base.id &&
            resolved.entities[1].components[0].fields.at("locked").asBool();
    };
    auto invalid = base;
    invalid.entities[0].parent = "missing";
    if (!check(rejects(invalid), "Missing parent", error)) return 1;
    invalid = base;
    invalid.entities.push_back({"loop", "handle", {}});
    invalid.entities[0].parent = "loop";
    if (!check(rejects(invalid), "Disconnected parent cycle", error)) return 1;
    invalid = base;
    invalid.entities[0].parent.clear();
    if (!check(rejects(invalid), "Multiple roots", error)) return 1;
    invalid = base;
    invalid.entities[0].id = "frame";
    if (!check(rejects(invalid), "Duplicate entity IDs", error)) return 1;
    invalid = base;
    invalid.entities[1].components.push_back(invalid.entities[1].components.front());
    if (!check(rejects(invalid), "Duplicate components", error)) return 1;
    invalid = base;
    invalid.entities[1].components[0].version = 2;
    if (!check(rejects(invalid), "Unsupported component version", error)) return 1;
    invalid = base;
    invalid.entities[1].components[0].type = "unknown";
    if (!check(rejects(invalid), "Unknown component", error)) return 1;
    for (const auto* fields : {R"({})", R"({"mesh":"absent"})", R"({"mesh":"door-mesh","unknown":1})",
             R"({"mesh":"door-mesh","locked":1})", R"({"mesh":"door-mesh","speed":20})",
             R"({"mesh":"door-mesh","offset":[1,2]})", R"({"mesh":"door-mesh","offset":[1,2,99]})"}) {
        invalid = base;
        invalid.entities[1].components[0].fields = json(fields);
        if (!check(rejects(invalid), fields, error)) return 1;
    }
    invalid = base;
    invalid.entities[0].components[0].fields = json(R"({"value":1.5})");
    if (!check(rejects(invalid), "Reject fractional integer", error)) return 1;

    auto badVariant = variant;
    badVariant.overrides.push_back(variant.overrides.front());
    if (!check(rejects(base, &badVariant), "Duplicate override", error)) return 1;
    badVariant = variant;
    badVariant.overrides[0].fieldId = "unknown";
    if (!check(rejects(base, &badVariant), "Unknown override target", error)) return 1;
    badVariant = variant;
    badVariant.overrides[1].value = json("100");
    if (!check(rejects(base, &badVariant), "Invalid override value", error)) return 1;
    badVariant = variant;
    badVariant.basePrefabId = "wrong-base";
    if (!check(rejects(base, &badVariant), "Wrong variant base", error)) return 1;

    if (!check(!decodePrefab(R"({"formatVersion":2,"id":"x","entities":[]})", schemas, project,
                             decoded, error) && decoded.id == base.id &&
               !decodePrefab(R"({"formatVersion":1,"id":"x","id":"y","entities":[]})", schemas, project,
                             decoded, error) &&
               !decodeVariant(R"({"formatVersion":1,"id":"x","basePrefabId":"door-prefab","overrides":[],"extra":1})",
                              base, schemas, project, decodedVariant, error) &&
               decodedVariant.id == variant.id, "Strict versioned JSON preserves old state", error)) return 1;

    entity::Registry registry;
    const auto existing = registry.create();
    registry.emplace<Marker>(existing, Marker{9});
    PrefabInstance instance, second;
    if (!check(instantiatePrefab(base, &variant, schemas, project, registry, instance, error) &&
               instantiatePrefab(base, nullptr, schemas, project, registry, second, error) &&
               registry.size() == 5 && instance.at("frame") != second.at("frame") &&
               registry.get<Door>(instance.at("frame"))->locked &&
               registry.get<Door>(instance.at("frame"))->speed == 3.5 &&
               !registry.get<Door>(second.at("frame"))->locked &&
               registry.get<Marker>(instance.at("handle"))->value == 4,
               "Materialize separate typed ECS instances", error)) return 1;

    ComponentSchema failure{"failure", 1, {}};
    if (!schemas.add(failure, [](entity::Registry&, entity::Entity, const Json&, std::string& diagnostic) {
        diagnostic = "intentional failure"; return false;
    }, error)) return 1;
    invalid = base;
    invalid.entities[1].components.push_back({"failure", 1, json("{}")});
    const auto previous = instance;
    if (!check(!instantiatePrefab(invalid, nullptr, schemas, project, registry, instance, error) &&
               registry.size() == 5 && registry.get<Marker>(existing)->value == 9 &&
               instance == previous && error == "intentional failure", "Rollback on adapter failure", error)) return 1;
    if (!schemas.add({"throwing", 1, {}}, [](entity::Registry&, entity::Entity, const Json&, std::string&) -> bool {
        throw std::runtime_error("failure");
    }, error)) return 1;
    invalid.entities[1].components.back().type = "throwing";
    if (!check(!instantiatePrefab(invalid, nullptr, schemas, project, registry, instance, error) &&
               registry.size() == 5 && instance == previous, "Rollback on adapter exception", error)) return 1;
    if (!schemas.add({"inspection-only", 1, {}}, {}, error)) return 1;
    invalid.entities[1].components.back().type = "inspection-only";
    if (!check(!instantiatePrefab(invalid, nullptr, schemas, project, registry, instance, error) &&
               registry.size() == 5 && instance == previous, "Missing adapter prevents mutation", error)) return 1;
    bool queryRejected = false;
    registry.each<Marker>([&](entity::Entity, Marker&) {
        queryRejected = !instantiatePrefab(base, nullptr, schemas, project, registry, instance, error);
    });
    if (!check(queryRejected && registry.size() == 5 && instance == previous,
               "Reject ECS query-time structural edits", error)) return 1;

    std::cout << "Prefab schema, roundtrip, variants, native ECS and rollback checks passed\n";
    return 0;
}
