#include <fuhgame/runtime/module_bodies.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace fuhgame::runtime {
using fuhgl::math::Vec3;

void ModuleBodies::update(entity::Registry& registry, NpcAgents& npcs, physics::CollisionWorld& world, const Locate& locate,
                          float seconds, std::vector<Impact>& impacts) {
    const auto retire = [&](std::size_t index) {
        auto state = bodies_.state(index);
        state.lost = true;
        bodies_.restore(index, state, world);
    };
    const auto key = [](entity::Entity e) { return std::uint64_t(e.generation) << 32 | e.index; };
    std::set<std::uint64_t> present;
    registry.each<Body>([&](entity::Entity entity, Body& body) {
        present.insert(key(entity));
        if (body.started) return;
        body.started = true;
        Vec3 at;
        float turn = 0.f;
        std::size_t index = 0;
        const auto turned = [&](Vec3 v) {
            const float s = std::sin(turn), c = std::cos(turn);
            return Vec3{c * v.x + s * v.z, v.y, c * v.z - s * v.x};
        };
        if (!locate(body.at, at, turn) || !bodies_.add(body.settings, at + turned(body.offset), world, index)) {
            body.done = true;
            return;
        }
        body.position = at + turned(body.offset);
        body.yaw = turn;
        bodies_.push(index, turned(body.velocity));
        live_[key(entity)] = {entity, index, {}};
    });
    for (auto live = live_.begin(); live != live_.end();) { // destroyed by the module
        if (present.count(live->first)) { ++live; continue; }
        retire(live->second.index);
        live = live_.erase(live);
    }
    std::vector<std::pair<Vec3, float>> reach; // where bodies are and blasts go off now
    if (!live_.empty()) bodies_.step(world, std::min(seconds, 0.1f));
    std::vector<Strike> strikes;
    for (auto live = live_.begin(); live != live_.end();) {
        auto& body = *registry.get<Body>(live->second.entity);
        const auto& state = bodies_.state(live->second.index);
        const Vec3 moved = state.center - body.position;
        const float metres = std::hypot(moved.x, moved.z), radius = body.settings.halfExtents.x;
        if (metres > 1e-4f) body.yaw = std::atan2(-moved.x, -moved.z);
        if (body.settings.shape == physics::BodyShape::Ball) body.roll += metres / std::max(0.05f, radius);
        body.position = state.center;
        body.age += seconds;
        const float speed = metres / std::max(1e-4f, seconds);
        live->second.still = speed < 0.7f ? live->second.still + seconds : 0.f;
        reach.emplace_back(state.center, radius);
        if (body.damage > 0.f && speed > 1.5f)
            for (std::size_t i = 0; i < npcs.count(); ++i) {
                const auto& agent = npcs.agent(i);
                if (agent.removed || agent.health <= 0.f ||
                    std::hypot(agent.feet.x - state.center.x, agent.feet.z - state.center.z) > radius + float(agent.npc.radius)) continue;
                const float low = state.center.y - radius;
                if (agent.feet.y > state.center.y + radius || agent.feet.y + float(agent.npc.height) < low) continue; // flies over
                if (live->second.struck.insert(agent.placement).second) {
                    const Vec3 ahead{-std::sin(body.yaw), 0.f, -std::cos(body.yaw)}, aside{agent.feet.x - state.center.x, 0.f, agent.feet.z - state.center.z};
                    const Vec3 way = ahead + aside * (1.f / std::max(0.1f, std::hypot(aside.x, aside.z)));
                    strikes.push_back({agent.placement, body.damage, way * (body.push / std::max(0.1f, std::hypot(way.x, way.z)))});
                }
            }
        body.done = state.lost || live->second.still > 0.5f || body.age >= body.seconds || npcs.grid().forbidden(state.center);
        if (!body.done) { ++live; continue; }
        impacts.push_back({state.center - Vec3{0.f, radius, 0.f}, body.impact});
        retire(live->second.index);
        live = live_.erase(live);
    }
    std::set<std::uint64_t> swinging;
    registry.each<Swing>([&](entity::Entity entity, Swing& swing) {
        swinging.insert(key(entity));
        if (swing.done) return;
        if (!swing.started) {
            swing.started = true;
            Vec3 at;
            float turn = 0.f;
            if (!locate(swing.at, at, turn) || swing.speed == 0.f || !(swing.turns > 0.f)) { swing.done = true; return; }
            const float s = std::sin(turn), c = std::cos(turn);
            swing.position = at + Vec3{c * swing.offset.x + s * swing.offset.z, swing.offset.y, c * swing.offset.z - s * swing.offset.x};
            swing.yaw = turn;
        }
        constexpr float full = 6.2831853f;
        const float top = std::abs(swing.speed), side = swing.speed < 0.f ? -1.f : 1.f;
        swing.pace = std::min(top, swing.pace + top * seconds / std::max(0.01f, swing.spinUp));
        const float before = swing.yaw, step = std::min(swing.pace * seconds, swing.turns * full - swing.angle);
        swing.angle += step;
        swing.yaw += side * step;
        auto& struck = swung_[key(entity)];
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& agent = npcs.agent(i);
            if (agent.removed || agent.health <= 0.f) continue;
            const float x = agent.feet.x - swing.position.x, z = agent.feet.z - swing.position.z, away = std::hypot(x, z);
            const float body = float(agent.npc.radius);
            if (away > swing.length + body || agent.feet.y > swing.position.y + swing.radius ||
                agent.feet.y + float(agent.npc.height) < swing.position.y - swing.radius) continue;
            // Angle from the beam's place before this tick to the NPC, widened by the thickness of both.
            const float width = std::asin(std::min(1.f, (swing.radius + body) / std::max(0.01f, away)));
            const float ahead = std::remainder(side * (std::atan2(-x, -z) - before), full);
            if (ahead < -width || ahead > step + width) continue;
            const auto last = struck.find(agent.placement);
            if (last != struck.end() && swing.angle - last->second < 0.75f * full) continue;
            struck[agent.placement] = swing.angle;
            const Vec3 out{x / std::max(0.1f, away), 0.f, z / std::max(0.1f, away)};
            strikes.push_back({agent.placement, swing.damage, Vec3{0.5f * out.x + 0.87f * side * out.z, 0.f, 0.5f * out.z - 0.87f * side * out.x} * swing.push});
            swing.pace *= 1.f - std::clamp(swing.brake, 0.f, 1.f);
            if (!swing.impact.empty()) impacts.push_back({{agent.feet.x, swing.position.y, agent.feet.z}, swing.impact});
        }
        const Vec3 front{-std::sin(swing.yaw), 0.f, -std::cos(swing.yaw)};
        for (float out = swing.radius; out <= swing.length; out += std::max(0.2f, swing.radius)) reach.emplace_back(swing.position + front * out, swing.radius);
        swing.done = swing.angle >= swing.turns * full - 1e-4f;
    });
    for (auto entry = swung_.begin(); entry != swung_.end();) entry = swinging.count(entry->first) ? std::next(entry) : swung_.erase(entry);
    for (auto& strike : strikes) registry.emplace<Strike>(registry.create(), std::move(strike));
    std::vector<std::pair<Vec3, float>> hot; // blasts that burn; everything else that does: runAttacks()
    registry.each<Blast>([&](entity::Entity, Blast& blast) {
        Vec3 at;
        float turn = 0.f;
        if (blast.point) reach.emplace_back(*blast.point, blast.radius);
        else if (locate(blast.at, at, turn)) reach.emplace_back(at, blast.radius);
        else return;
        if (blast.flames.seconds > 0.f) hot.push_back(reach.back());
    });
    registry.each<Sensor>([&](entity::Entity, Sensor& sensor) {
        Vec3 at;
        float turn = 0.f;
        if (sensor.hit || !locate(sensor.at, at, turn)) return;
        for (const auto& [center, radius] : sensor.fire ? hot : reach)
            sensor.hit = sensor.hit || std::hypot(center.x - at.x, center.z - at.z) <= radius + sensor.radius;
    });
}

} // namespace fuhgame::runtime
