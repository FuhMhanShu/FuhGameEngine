#include <fuhgame/project/game_components.hpp>
#include <fuhgame/project/mesh_library.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include "document_validation.hpp"

#include <cmath>

namespace fuhgame::project {
namespace {
namespace math = fuhgl::math;
using namespace detail;
using fuhglgraphics::io::Json;

Json vec(double x, double y, double z) {
    Json result = arrayValue();
    result.arr = {numberValue(x), numberValue(y), numberValue(z)};
    return result;
}
math::Vec3 toVec(const Json& value) {
    return {float(value.arr[0].number), float(value.arr[1].number), float(value.arr[2].number)};
}
Json flag(bool value) { Json result; result.type = Json::Type::Bool; result.boolean = value; return result; }

math::Mat4 worldOf(const fuhglgraphics::scene::Node& node) {
    math::Mat4 world = node.localMatrix();
    for (auto* parent = node.parent(); parent; parent = parent->parent()) world = parent->localMatrix() * world;
    return world;
}

bool sizeOk(math::Vec3 size) {
    for (float v : {size.x, size.y, size.z})
        if (!(v >= 0.1f && v <= 100.f)) return false;
    return true;
}
} // namespace

bool validateGameBody(const GameBody& body, std::string& error) {
    error.clear();
    if (body.shape != "box" && body.shape != "ball" && body.shape != "capsule" && body.shape != "cylinder")
        return fail(error, "physics.body: shape must be box, ball, capsule or cylinder");
    if ((body.shape == "capsule" || body.shape == "cylinder") && body.size.x != body.size.z)
        return fail(error, "physics.body: round bodies require equal X/Z diameter");
    if (body.shape == "capsule" && body.size.y < body.size.x)
        return fail(error, "physics.body: capsule total height must be at least its diameter");
    for (float value : {body.colliderOffset.x, body.colliderOffset.y, body.colliderOffset.z})
        if (!(value >= -100.f && value <= 100.f)) return fail(error, "physics.body: collider offset must be -100 .. 100 m");
    if (body.stationary && body.shape != "box") return fail(error, "physics.body: stationary bodies must be boxes");
    if (!sizeOk(body.size)) return fail(error, "physics.body: size must be 0.1 .. 100 per axis");
    if (!(body.mass >= 0.05 && body.mass <= 1000.0)) return fail(error, "physics.body: mass must be 0.05 .. 1000");
    if (!(body.bounce >= 0.0 && body.bounce <= 1.0) || !(body.friction >= 0.0 && body.friction <= 1.0))
        return fail(error, "physics.body: bounce and friction must be 0..1");
    return true;
}

bool validateGameTrigger(const GameTrigger& trigger, std::string& error) {
    error.clear();
    if (!sizeOk(trigger.size)) return fail(error, "trigger.zone: size must be 0.1 .. 100 per axis");
    if (trigger.who != "player" && trigger.who != "things" && trigger.who != "any")
        return fail(error, "trigger.zone: who must be player, things or any");
    if (!trigger.message.empty() && !validText(trigger.message, 200))
        return fail(error, "trigger.zone: message must be plain text of at most 200 bytes");
    return true;
}

bool validateGameAudioSource(const GameAudioSource& source, std::string& error) {
    error.clear();
    if (!validId(source.sound)) return fail(error, "audio.source: sound must name a project asset ID");
    if (source.bus != "effects" && source.bus != "music" && source.bus != "voice" && source.bus != "ambient")
        return fail(error, "audio.source: bus must be effects, music, voice or ambient");
    if (!(source.gain >= 0.0 && source.gain <= 2.0)) return fail(error, "audio.source: gain must be 0 .. 2");
    if (!(source.minDistance >= 0.1 && source.minDistance <= 1000.0) ||
        !(source.maxDistance > source.minDistance && source.maxDistance <= 1000.0))
        return fail(error, "audio.source: distances must satisfy 0.1 <= min < max <= 1000");
    return true;
}

bool validateGameNpc(const GameNpc& npc, std::string& error) {
    error.clear();
    if (npc.behavior != "patrol" && npc.behavior != "chase" && npc.behavior != "guard")
        return fail(error, "npc.agent: behavior must be patrol, chase or guard");
    if (!(npc.speed >= 0.5 && npc.speed <= 8.0)) return fail(error, "npc.agent: speed must be 0.5 .. 8 m/s");
    if (!(npc.sight >= 1.0 && npc.sight <= 60.0)) return fail(error, "npc.agent: sight must be 1 .. 60 m");
    for (float v : {npc.patrol.x, npc.patrol.y, npc.patrol.z})
        if (!(v >= -100.f && v <= 100.f)) return fail(error, "npc.agent: patrol must be -100 .. 100 m per axis");
    if (!(npc.radius >= 0.2 && npc.radius <= 2.0)) return fail(error, "npc.agent: radius must be 0.2 .. 2 m");
    if (!(npc.height >= 0.5 && npc.height <= 4.0) || npc.height < 2.0 * npc.radius)
        return fail(error, "npc.agent: height must be 0.5 .. 4 m and at least the diameter");
    return true;
}

bool registerGameComponents(ComponentSchemas& schemas, std::string& error) {
    if (!registerMeshModel(schemas, error)) return false;
    if (!schemas.add({"physics.body", 1, {
            {"shape", FieldKind::String, stringValue("box"), std::nullopt, std::nullopt},
            {"size", FieldKind::Vec3, vec(1, 1, 1), 0.1, 100.0},
            {"mass", FieldKind::Number, numberValue(1), 0.05, 1000.0},
            {"bounce", FieldKind::Number, numberValue(0.3), 0.0, 1.0},
            {"friction", FieldKind::Number, numberValue(0.5), 0.0, 1.0},
            {"ccd", FieldKind::Boolean, flag(true), std::nullopt, std::nullopt},
            {"stationary", FieldKind::Boolean, flag(false), std::nullopt, std::nullopt}
        }}, [](entity::Registry& registry, entity::Entity entity, const Json& fields, std::string& error) {
            GameBody body;
            body.shape = fields.at("shape").str;
            body.size = toVec(fields.at("size"));
            body.mass = fields.at("mass").number;
            body.bounce = fields.at("bounce").number;
            body.friction = fields.at("friction").number;
            body.continuousCollision = fields.at("ccd").boolean;
            body.stationary = fields.at("stationary").boolean;
            if (!validateGameBody(body, error)) return false;
            if (!registry.emplace<GameBody>(entity, std::move(body))) return fail(error, "physics.body: cannot add component");
            return true;
        }, error)) return false;
    if (!schemas.add({"audio.source", 1, {
            {"sound", FieldKind::String, stringValue(""), std::nullopt, std::nullopt},
            {"bus", FieldKind::String, stringValue("effects"), std::nullopt, std::nullopt},
            {"gain", FieldKind::Number, numberValue(1), 0.0, 2.0},
            {"loop", FieldKind::Boolean, flag(true), std::nullopt, std::nullopt},
            {"min-distance", FieldKind::Number, numberValue(2), 0.1, 1000.0},
            {"max-distance", FieldKind::Number, numberValue(30), 0.1, 1000.0},
            {"occlusion", FieldKind::Boolean, flag(true), std::nullopt, std::nullopt}
        }}, [](entity::Registry& registry, entity::Entity entity, const Json& fields, std::string& error) {
            GameAudioSource source;
            source.sound = fields.at("sound").str;
            source.bus = fields.at("bus").str;
            source.gain = fields.at("gain").number;
            source.loop = fields.at("loop").boolean;
            source.minDistance = fields.at("min-distance").number;
            source.maxDistance = fields.at("max-distance").number;
            source.occlusion = fields.at("occlusion").boolean;
            if (!validateGameAudioSource(source, error)) return false;
            if (!registry.emplace<GameAudioSource>(entity, std::move(source))) return fail(error, "audio.source: cannot add component");
            return true;
        }, error)) return false;
    if (!schemas.add({"npc.agent", 1, {
            {"behavior", FieldKind::String, stringValue("patrol"), std::nullopt, std::nullopt},
            {"speed", FieldKind::Number, numberValue(2), 0.5, 8.0},
            {"sight", FieldKind::Number, numberValue(8), 1.0, 60.0},
            {"patrol", FieldKind::Vec3, vec(4, 0, 0), -100.0, 100.0},
            {"radius", FieldKind::Number, numberValue(0.4), 0.2, 2.0},
            {"height", FieldKind::Number, numberValue(1.8), 0.5, 4.0}
        }}, [](entity::Registry& registry, entity::Entity entity, const Json& fields, std::string& error) {
            GameNpc npc;
            npc.behavior = fields.at("behavior").str;
            npc.speed = fields.at("speed").number;
            npc.sight = fields.at("sight").number;
            npc.patrol = toVec(fields.at("patrol"));
            npc.radius = fields.at("radius").number;
            npc.height = fields.at("height").number;
            if (!validateGameNpc(npc, error)) return false;
            if (!registry.emplace<GameNpc>(entity, std::move(npc))) return fail(error, "npc.agent: cannot add component");
            return true;
        }, error)) return false;
    return schemas.add({"trigger.zone", 1, {
            {"size", FieldKind::Vec3, vec(2, 2, 2), 0.1, 100.0},
            {"once", FieldKind::Boolean, flag(true), std::nullopt, std::nullopt},
            {"message", FieldKind::String, stringValue(""), std::nullopt, std::nullopt},
            {"who", FieldKind::String, stringValue("player"), std::nullopt, std::nullopt}
        }}, [](entity::Registry& registry, entity::Entity entity, const Json& fields, std::string& error) {
            GameTrigger trigger;
            trigger.size = toVec(fields.at("size"));
            trigger.once = fields.at("once").boolean;
            trigger.message = fields.at("message").str;
            trigger.who = fields.at("who").str;
            if (!validateGameTrigger(trigger, error)) return false;
            if (!registry.emplace<GameTrigger>(entity, std::move(trigger))) return fail(error, "trigger.zone: cannot add component");
            return true;
        }, error);
}

bool collectGameObjects(const entity::Registry& registry, const LevelInstance& level,
                        std::vector<PlacedGameObject>& output, std::string& error) {
    std::vector<PlacedGameObject> found;
    for (const auto& placement : level.placements)
        for (const auto& member : placement.second.entities) {
            const auto* body = registry.get<GameBody>(member.second);
            const auto* trigger = registry.get<GameTrigger>(member.second);
            if (!body && !trigger) continue;
            const auto* binding = registry.get<entity::SceneBinding>(member.second);
            const auto* node = binding ? binding->node() : nullptr;
            if (!node) return fail(error, "Game component on entity " + member.first + " without scene node");
            PlacedGameObject item;
            item.placement = placement.first;
            item.entity = member.first;
            item.model = worldOf(*node);
            item.origin = {item.model(3, 0), item.model(3, 1), item.model(3, 2)};
            for (int c = 0; c < 3; ++c) {
                const float s = std::sqrt(item.model(c, 0) * item.model(c, 0) + item.model(c, 1) * item.model(c, 1) +
                                          item.model(c, 2) * item.model(c, 2));
                (c == 0 ? item.scale.x : c == 1 ? item.scale.y : item.scale.z) = s;
            }
            if (body) item.body = *body;
            if (trigger) item.trigger = *trigger;
            found.push_back(std::move(item));
        }
    output = std::move(found);
    error.clear();
    return true;
}

bool collectAudioSources(const entity::Registry& registry, const LevelInstance& level,
                         std::vector<PlacedAudioSource>& output, std::string& error) {
    std::vector<PlacedAudioSource> found;
    for (const auto& placement : level.placements)
        for (const auto& member : placement.second.entities) {
            const auto* source = registry.get<GameAudioSource>(member.second);
            if (!source) continue;
            const auto* binding = registry.get<entity::SceneBinding>(member.second);
            const auto* node = binding ? binding->node() : nullptr;
            if (!node) return fail(error, "Audio source on entity " + member.first + " without scene node");
            const auto model = worldOf(*node);
            found.push_back({placement.first, member.first, {model(3, 0), model(3, 1), model(3, 2)}, *source});
        }
    output = std::move(found);
    error.clear();
    return true;
}

bool collectNpcs(const entity::Registry& registry, const LevelInstance& level,
                 std::vector<PlacedNpc>& output, std::string& error) {
    std::vector<PlacedNpc> found;
    for (const auto& placement : level.placements)
        for (const auto& member : placement.second.entities) {
            const auto* npc = registry.get<GameNpc>(member.second);
            if (!npc) continue;
            const auto* binding = registry.get<entity::SceneBinding>(member.second);
            const auto* node = binding ? binding->node() : nullptr;
            if (!node) return fail(error, "NPC on entity " + member.first + " without scene node");
            const auto model = worldOf(*node);
            // Heading from the node's -Z column projected on the ground.
            const float fx = -model(2, 0), fz = -model(2, 2);
            const float yaw = (fx * fx + fz * fz) > 1e-8f ? std::atan2(-fx, -fz) : 0.f;
            // The patrol point turns (and scales) with the node: it is in the node's frame.
            GameNpc placed = *npc;
            const auto& p = npc->patrol;
            placed.patrol = {model(0, 0) * p.x + model(1, 0) * p.y + model(2, 0) * p.z,
                             model(0, 1) * p.x + model(1, 1) * p.y + model(2, 1) * p.z,
                             model(0, 2) * p.x + model(1, 2) * p.y + model(2, 2) * p.z};
            found.push_back({placement.first, member.first, {model(3, 0), model(3, 1), model(3, 2)}, yaw, placed});
        }
    output = std::move(found);
    error.clear();
    return true;
}

} // namespace fuhgame::project
