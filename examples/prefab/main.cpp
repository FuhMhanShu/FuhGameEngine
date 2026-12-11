#include <fuhgame/project/prefab.hpp>

#include <iostream>
#include <stdexcept>

using namespace fuhgame;
using namespace fuhgame::project;
using fuhglgraphics::io::Json;

namespace {
struct DoorState { bool locked; double speed; std::string mesh; };
struct Handle { int action; };

Json json(const char* text) {
    Json result;
    if (!fuhglgraphics::io::parseJson(text, result)) throw std::runtime_error("Invalid demo JSON");
    return result;
}
} // namespace

int main() {
    ComponentSchemas schemas;
    std::string error;
    if (!schemas.add({"door.state", 1, {
        {"locked", FieldKind::Boolean, json("false"), {}, {}},
        {"speed", FieldKind::Number, json("2"), 0.1, 10.0},
        {"mesh", FieldKind::AssetId, {}, {}, {}}
    }}, [](entity::Registry& registry, entity::Entity handle, const Json& fields, std::string&) {
        return registry.emplace<DoorState>(handle, DoorState{fields.at("locked").asBool(),
            fields.at("speed").asNumber(), fields.at("mesh").str}) != nullptr;
    }, error) || !schemas.add({"handle.action", 1, {
        {"action", FieldKind::Integer, json("1"), 0.0, 3.0}
    }}, [](entity::Registry& registry, entity::Entity handle, const Json& fields, std::string&) {
        return registry.emplace<Handle>(handle, Handle{fields.at("action").asInt()}) != nullptr;
    }, error)) {
        std::cerr << error << '\n'; return 1;
    }

    Manifest project;
    project.projectId = "door-demo";
    project.name = "Door Demo";
    project.engineVersion = "0.1.0";
    project.assets = {{"door-mesh", "assets/door.fasset"}};
    Prefab base;
    base.id = "door";
    base.entities = {{"frame", "", {{"door.state", 1, json(R"({"mesh":"door-mesh"})")}}},
                     {"handle", "frame", {{"handle.action", 1, json("{}")}}}};
    PrefabVariant variant;
    variant.id = "secure-door";
    variant.basePrefabId = base.id;
    variant.overrides = {{"frame", "door.state", "locked", json("true")},
                         {"frame", "door.state", "speed", json("3.5")}};

    std::string serialized, serializedVariant, reencoded;
    Prefab loaded;
    PrefabVariant loadedVariant;
    entity::Registry registry;
    PrefabInstance normal, secure;
    if (!encodePrefab(base, schemas, project, serialized, error) ||
        !decodePrefab(serialized, schemas, project, loaded, error) ||
        !encodePrefab(loaded, schemas, project, reencoded, error) || reencoded != serialized ||
        !encodeVariant(variant, base, schemas, project, serializedVariant, error) ||
        !decodeVariant(serializedVariant, loaded, schemas, project, loadedVariant, error) ||
        !instantiatePrefab(loaded, nullptr, schemas, project, registry, normal, error) ||
        !instantiatePrefab(loaded, &loadedVariant, schemas, project, registry, secure, error)) {
        std::cerr << error << '\n'; return 1;
    }
    const auto* normalDoor = registry.get<DoorState>(normal.at("frame"));
    const auto* secureDoor = registry.get<DoorState>(secure.at("frame"));
    if (!normalDoor || !secureDoor || !registry.get<Handle>(secure.at("handle"))) return 1;
    std::cout << "PREFAB v" << loaded.formatVersion << ": " << loaded.id << '\n'
              << "Schema: " << schemas.find("door.state")->id
              << " v" << schemas.find("door.state")->version << '\n'
              << "Hierarchy: " << loaded.entities[0].id << " -> " << loaded.entities[1].id << '\n'
              << "Asset: " << normalDoor->mesh << '\n'
              << "JSON roundtrip: identical\n\n"
              << std::boolalpha
              << "Base instance       locked=" << normalDoor->locked << ", speed=" << normalDoor->speed << '\n'
              << "Variant instance    locked=" << secureDoor->locked << ", speed=" << secureDoor->speed << '\n'
              << "Native ECS entities: " << registry.size() << " (two independent instances)\n\n"
              << "Variant JSON:\n" << serializedVariant;
    auto invalid = variant;
    invalid.overrides[1].value = json("100");
    if (instantiatePrefab(loaded, &invalid, schemas, project, registry, secure, error)) return 1;
    std::cout << "\nRejected override: " << error << '\n'
              << "ECS entities after error: " << registry.size() << '\n';
    return registry.size() == 4 ? 0 : 1;
}
