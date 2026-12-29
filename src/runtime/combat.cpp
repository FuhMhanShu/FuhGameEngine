#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/runtime/hero.hpp>
#include <fuhgame/runtime/module_bodies.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
using fuhgl::math::Vec3;
namespace {
constexpr float kCatch = 0.45f, kFlames = 0.5f, kPlace = 0.16f, kBurnBeat = 0.5f, kPierce = 0.75f; // metres beside a bolt that flies on; seconds before: until a neighbour catches fire, between two bursts of flames on someone and on a place, between two hits
float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

/// Free ground `past` metres behind `target` as seen from the thrower, with a way to its goal: not a closed yard.
bool behind(NpcAgents& npcs, const NpcAgents::Agent& agent, Vec3 target, float past, Vec3& at) {
    const float far = flat(agent.feet, target);
    if (far < 0.1f) return false;
    int x = 0, z = 0;
    if (!npcs.grid().nearestWalkable(agent.feet + (target - agent.feet) * ((far + past) / far), 4, x, z)) return false;
    at = npcs.grid().center(x, z);
    std::vector<Vec3> way;
    return flat(agent.feet, at) > far && (agent.route.empty() || npcs.routePath(at, {agent.route.back()}, way));
}

/// Speed over the ground and upwards: the direction a projectile points in.
Vec3 heading(const Projectile& p) {
    const Vec3 way = p.to - p.from;
    const float share = p.duration > 0.f ? p.time / p.duration : 1.f;
    return {way.x, way.y + 4.f * p.by.arc * flat(p.from, p.to) * (1.f - 2.f * share), way.z};
}
}

Vec3 Projectile::position() const noexcept {
    const float share = duration > 0.f ? std::min(1.f, time / duration) : 1.f;
    Vec3 at = from + (to - from) * share;
    at.y += 4.f * by.arc * flat(from, to) * share * (1.f - share);
    return at;
}
float Projectile::yaw() const noexcept { return std::atan2(from.x - to.x, from.z - to.z); }
float Projectile::pitch() const noexcept {
    const Vec3 way = heading(*this);
    return std::atan2(way.y, std::hypot(way.x, way.z));
}

void runAttacks(entity::Registry& registry, NpcAgents& npcs, const LocatePlacement& locate, float seconds,
                std::vector<Shot>& shots, std::vector<Impact>* impacts, const TurnOfPlacement& turn, const CameraKick& cameraKick) {
    shots.clear();
    npcs.spreadAuras();
    std::vector<Defeated> defeated; // no structural edits during each()
    std::vector<Hurt> hurt;
    std::vector<std::pair<Vec3, Attacker>> bursts;
    const auto hit = [&](const NpcAgents::Agent& agent, const Attacker& by, Vec3 push = {}, bool critical = false, float kick = 0.f, float hold = 0.f,
                         std::optional<entity::Entity> heroSource = {}) {
        const std::string name = agent.placement;
        if (push.x != 0.f || push.z != 0.f) npcs.shove(name, push);
        if (by.slow > 0.f) npcs.slow(name, by.slow, by.slowSeconds);
        const float previousHealth = agent.health;
        if (npcs.damage(name, by.damage, critical, hold)) {
            defeated.push_back({name, agent.feet});
            if (agent.burstRadius > 0.f) {
                Attacker burst;
                burst.splash = agent.burstRadius;
                burst.damage = agent.burstDamage;
                burst.impact = agent.burstImpact;
                bursts.emplace_back(agent.feet, std::move(burst));
            }
        }
        if (agent.health < previousHealth) {
            if (cameraKick && kick > 0.f) cameraKick(agent.feet, kick);
            if (heroSource && hold > 0.f)
                if (auto* hero = registry.get<Hero>(*heroSource); hero && hero->health > 0.f) hero->hitstop.request(hold);
        }
        hurt.push_back({name, std::max(0.f, agent.health)});
    };
    const auto ignite = [&](std::size_t i, const Flames& flames) {
        if (flames.seconds > 0.f) npcs.ignite(i, flames.seconds, flames.damage, flames.spread, flames.chain, flames.model);
    };
    const auto land = [&](Vec3 at, const std::string& target, const Attacker& by, float kick = 0.f, float hold = 0.f) {
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& agent = npcs.agent(i);
            if (agent.removed || agent.health <= 0.f) continue;
            const float away = flat(agent.feet, at);
            const bool caught = by.splash <= 0.f ? agent.placement == target : away <= by.splash;
            if (caught) ignite(i, by.flames);
            if (by.splash <= 0.f) { if (caught) hit(agent, by, {}, false, kick, hold); }
            else if (caught) { // in the middle each its own direction
                const float turn = 2.4f * float(i), far = by.push * (1.f - 0.5f * away / by.splash);
                hit(agent, by, (away > 0.1f ? Vec3{(agent.feet.x - at.x) / away, 0.f, (agent.feet.z - at.z) / away} : Vec3{std::sin(turn), 0.f, std::cos(turn)}) * far, false, kick, hold);
            }
        }
        if (impacts) impacts->push_back({at, by.impact});
    };

    std::vector<entity::Entity> landed;
    registry.each<Blast>([&](entity::Entity entity, Blast& blast) {
        landed.push_back(entity);
        Vec3 at;
        if (blast.point) at = *blast.point;
        else if (!locate(blast.at, at)) return;
        Attacker by;
        by.splash = blast.radius;
        by.damage = blast.damage;
        by.push = blast.push;
        by.impact = blast.impact;
        by.flames = blast.flames;
        by.slow = blast.slow;
        by.slowSeconds = blast.slowSeconds;
        land(at, {}, by, blast.cameraKick, blast.hitstopSeconds);
    });
    registry.each<Strike>([&](entity::Entity entity, Strike& strike) {
        landed.push_back(entity);
        Attacker by;
        by.damage = strike.damage;
        for (std::size_t i = 0; i < npcs.count(); ++i)
            if (const auto& agent = npcs.agent(i); !agent.removed && agent.health > 0.f && agent.placement == strike.id) hit(agent, by, strike.push, strike.critical, strike.cameraKick, strike.hitstopSeconds, strike.heroSource);
    });
    // Fire: whoever touches it burns, whoever burns takes damage and passes the flames on.
    struct Burning { Vec3 at; float radius, halfX, halfZ, c, s;
        /// Metres from its rim, 0 inside.
        float away(Vec3 to) const {
            const float x = to.x - at.x, z = to.z - at.z;
            if (halfX <= 0.f) return std::max(0.f, std::hypot(x, z) - radius);
            return std::hypot(std::max(0.f, std::fabs(c * x - s * z) - halfX), std::max(0.f, std::fabs(s * x + c * z) - halfZ));
        }
    };
    std::vector<Burning> places;
    registry.each<Fire>([&](entity::Entity entity, Fire& fire) {
        const float before = fire.age;
        fire.age += seconds;
        if (fire.age >= fire.seconds) { landed.push_back(entity); return; }
        Vec3 at;
        if (fire.point) at = *fire.point;
        else if (!locate(fire.at, at)) return;
        const bool box = fire.halfX > 0.f && fire.halfZ > 0.f;
        const float yaw = box && turn && !fire.point ? turn(fire.at) : 0.f;
        const Burning place{at, fire.radius, box ? fire.halfX : 0.f, box ? fire.halfZ : 0.f, std::cos(yaw), std::sin(yaw)};
        places.push_back(place);
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& agent = npcs.agent(i);
            if (!agent.removed && !agent.defeated && std::fabs(agent.feet.y - at.y) < 2.5f && place.away(agent.feet) <= 0.f) ignite(i, fire.flames);
        }
        if (impacts && !fire.shown && !fire.model.empty() && fire.age < fire.seconds - kPlace && std::floor(before / kPlace) != std::floor(fire.age / kPlace)) {
            const auto spots = fireSpots(fire, at, yaw);
            impacts->push_back({spots[std::size_t(fire.age / kPlace) % spots.size()], fire.model});
        }
    });
    std::vector<std::size_t> caught;
    const std::size_t sparse = 1 + burningCount(npcs) / 16; // in a burning crowd every second or third shows flames, that is enough
    for (std::size_t i = 0; i < npcs.count(); ++i) {
        const auto& agent = npcs.agent(i);
        if (agent.removed || agent.defeated || agent.burnLeft <= 0.f) continue;
        const float before = agent.burnAge;
        npcs.cool(i, seconds);
        // Flames take a moment to reach the neighbour, so a fire runs through a crowd instead of being everywhere at once.
        if (agent.burnFuel > 0 && agent.burnSpread > 0.f && before < kCatch && agent.burnAge >= kCatch) caught.push_back(i);
        // Each at its own moment: damage twice a second, so that the numbers shown stay readable.
        const auto beat = [&](float every) { const float shift = every * float(i % 8) / 8.f; return std::floor((before + shift) / every) != std::floor((agent.burnAge + shift) / every); };
        if (impacts && !agent.burnModel.empty() && i % sparse == 0 && beat(kFlames)) impacts->push_back({agent.feet, agent.burnModel});
        if (beat(kBurnBeat)) {
            Attacker by;
            by.damage = agent.burnDamage * kBurnBeat;
            hit(agent, by);
        }
    }
    for (const auto from : caught)
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& source = npcs.agent(from);
            if (i == from || npcs.agent(i).burnLeft > 0.f || flat(npcs.agent(i).feet, source.feet) > source.burnSpread) continue;
            npcs.ignite(i, source.burnLeft + kCatch, source.burnDamage, source.burnSpread, source.burnFuel - 1, source.burnModel);
        }
    registry.each<Sensor>([&](entity::Entity, Sensor& sensor) {
        Vec3 at;
        if (!sensor.fire || sensor.hit || !locate(sensor.at, at)) return;
        for (const auto& place : places) sensor.hit = sensor.hit || place.away(at) <= sensor.radius;
        for (std::size_t i = 0; i < npcs.count() && !sensor.hit; ++i) sensor.hit = !npcs.agent(i).removed && npcs.agent(i).burnLeft > 0.f && flat(npcs.agent(i).feet, at) <= sensor.radius;
    });
    std::vector<Landed> arrived;
    std::vector<Projectile> launched;
    std::vector<Fire> lit;
    registry.each<Projectile>([&](entity::Entity entity, Projectile& flying) {
        const Vec3 before = flying.position();
        flying.time += seconds;
        if (flying.through) { // everyone it passes, each once
            const Vec3 now = flying.position(), way = now - before;
            const float length = way.x * way.x + way.z * way.z;
            for (std::size_t i = 0; i < npcs.count(); ++i) {
                const auto& agent = npcs.agent(i);
                if (agent.removed || agent.health <= 0.f || int(flying.struck.size()) > flying.by.pierce || std::fabs(agent.feet.y - now.y) > 3.f) continue;
                const float share = length > 0.f ? std::clamp(((agent.feet.x - before.x) * way.x + (agent.feet.z - before.z) * way.z) / length, 0.f, 1.f) : 0.f;
                if (flat(before + way * share, agent.feet) > kPierce || std::find(flying.struck.begin(), flying.struck.end(), agent.placement) != flying.struck.end()) continue;
                flying.struck.push_back(agent.placement);
                if (impacts) impacts->push_back({agent.feet, flying.by.impact});
                hit(agent, flying.by);
                ignite(i, flying.by.flames);
            }
            if (flying.time >= flying.duration || int(flying.struck.size()) > flying.by.pierce) landed.push_back(entity);
            return;
        }
        if (!flying.target.empty())
            for (std::size_t i = 0; i < npcs.count(); ++i)
                if (const auto& agent = npcs.agent(i); !agent.removed && agent.placement == flying.target)
                    flying.to = agent.feet + Vec3{0.f, float(agent.npc.height) * 0.6f, 0.f};
        if (flying.time < flying.duration) return;
        if (!flying.carrier.empty()) {
            arrived.push_back({flying.carrier, flying.to});
            if (impacts) impacts->push_back({flying.to, flying.by.impact});
        } else if (flying.obstacle.empty()) {
            land(flying.to, flying.target, flying.by);
            const auto& by = flying.by;
            const float far = flat(flying.from, flying.to);
            if (by.splash <= 0.f && by.pierce > 0 && far > 0.1f) { // on behind the target, level with the ground
                Projectile on = flying;
                on.through = true;
                on.struck = {flying.target};
                on.target.clear();
                on.by.arc = 0.f;
                on.from = flying.to;
                on.to = flying.to + Vec3{flying.to.x - flying.from.x, 0.f, flying.to.z - flying.from.z} * (by.pierceReach / far);
                on.time = 0.f;
                on.duration = by.pierceReach / std::max(1.f, by.speed);
                launched.push_back(std::move(on));
            }
            for (int i = 0; by.splash > 0.f && i < by.pieces; ++i) {
                const float a = 6.2831853f * (float(i) + 0.5f) / float(by.pieces);
                Projectile bit;
                bit.by.damage = by.damage * by.pieceShare;
                bit.by.splash = by.pieceSplash;
                bit.by.push = by.push * by.pieceShare;
                bit.by.arc = 0.35f;
                bit.by.projectile = by.piece;
                bit.by.impact = by.pieceImpact;
                bit.from = flying.to + Vec3{0.f, 0.3f, 0.f};
                bit.to = flying.to + Vec3{std::cos(a), 0.f, std::sin(a)} * by.pieceReach;
                bit.duration = 0.45f;
                launched.push_back(std::move(bit));
            }
            if (by.splash > 0.f && by.fireSeconds > 0.f) {
                Fire place;
                place.point = flying.to;
                place.radius = by.splash;
                place.seconds = by.fireSeconds;
                place.flames = by.flames;
                place.model = by.fireModel;
                lit.push_back(std::move(place));
            }
        }
        else {
            registry.each<Obstacle>([&](entity::Entity, Obstacle& obstacle) { // at 0 `Obstacles` reports it as broken
                if (obstacle.at == flying.obstacle && obstacle.health > 0.f && !obstacle.shielded) obstacle.health = std::max(0.f, obstacle.health - flying.by.damage);
            });
            if (impacts) impacts->push_back({flying.to, flying.by.impact});
        }
        landed.push_back(entity);
    });
    for (const auto entity : landed) registry.destroy(entity);
    for (auto& cargo : arrived) registry.emplace<Landed>(registry.create(), std::move(cargo));

    for (auto& place : lit) registry.emplace<Fire>(registry.create(), std::move(place));

    registry.each<Attacker>([&](entity::Entity, Attacker& attacker) {
        attacker.cooldown = std::max(0.f, attacker.cooldown - seconds);
        const std::size_t crew = std::max<std::size_t>(1, attacker.crew.size());
        if (!attacker.crew.empty() && attacker.crewWait.size() != crew) { // not all at once
            attacker.crewWait.resize(crew);
            for (std::size_t who = 0; who < crew; ++who) attacker.crewWait[who] = attacker.interval * float(who) / float(crew);
        }
        for (auto& wait : attacker.crewWait) wait = std::max(0.f, wait - seconds);
        Vec3 from;
        if (!locate(attacker.at, from)) return;
        for (std::size_t who = 0; who < crew; ++who) {
            float& wait = attacker.crew.empty() ? attacker.cooldown : attacker.crewWait[who];
            if (wait > 0.f) continue;
            std::vector<std::size_t> taken; // the first aims at the best target, the second at the next one, ...
            for (std::size_t rank = 0; rank <= who; ++rank) {
                std::size_t best = npcs.count(), leg = 0;
                float left = 0.f, health = 0.f;
                bool fresh = false; // not slowed yet; only counts for attackers that slow
                for (std::size_t i = 0; i < npcs.count(); ++i) {
                    const auto& agent = npcs.agent(i);
                    const float distance = flat(agent.feet, from);
                    if (agent.removed || agent.health <= 0.f || distance > attacker.range || distance < attacker.minRange) continue;
                    if (std::find(taken.begin(), taken.end(), i) != taken.end()) continue;
                    const float rest = agent.routeLeg < agent.route.size() ? flat(agent.feet, agent.route[agent.routeLeg]) : 0.f;
                    const bool unslowed = attacker.slow > 0.f && agent.slowLeft <= 0.f;
                    const bool first = agent.routeLeg > leg || (agent.routeLeg == leg && rest < left);
                    const bool ahead = attacker.strongest && agent.health != health ? agent.health > health : first;
                    if (best == npcs.count() || (unslowed != fresh ? unslowed : ahead)) {
                        best = i;
                        leg = agent.routeLeg;
                        left = rest;
                        health = agent.health;
                        fresh = unslowed;
                    }
                }
                if (best == npcs.count()) break;
                taken.push_back(best);
            }
            if (taken.empty()) return;
            const std::size_t best = taken.back();
            wait = attacker.interval;
            const Vec3 stand = attacker.crew.empty() ? from : from + attacker.crew[who];
            const auto& target = npcs.agent(best);
            if (attacker.speed <= 0.f) {
                shots.push_back({stand, target.feet, attacker.at, who});
                land(target.feet, target.placement, attacker);
                continue;
            }
            Projectile flying;
            flying.by = attacker;
            flying.by.crew.clear();
            flying.by.crewWait.clear();
            flying.from = stand + Vec3{0.f, attacker.turretHeight + attacker.muzzle, 0.f};
            flying.to = target.feet;
            flying.duration = flat(stand, flying.to) / attacker.speed;
            if (attacker.splash > 0.f) { // where the target will be
                for (int i = 0; i < 2; ++i) {
                    flying.to = npcs.ahead(best, flying.duration);
                    flying.duration = flat(stand, flying.to) / attacker.speed;
                }
            } else flying.target = target.placement;
            shots.push_back({stand, flying.to, attacker.at, who});
            launched.push_back(std::move(flying));
        }
    });
    for (auto& flying : launched) registry.emplace<Projectile>(registry.create(), std::move(flying));
    for (std::size_t i = 0; i < bursts.size(); ++i) { // grows while one sets off the next
        const auto burst = bursts[i];
        land(burst.first, {}, burst.second);
        registry.each<Obstacle>([&](entity::Entity, Obstacle& obstacle) {
            Vec3 at;
            if (obstacle.health > 0.f && !obstacle.shielded && locate(obstacle.at, at) && flat(at, burst.first) <= burst.second.splash)
                obstacle.health = std::max(0.f, obstacle.health - burst.second.damage);
        });
    }
    for (auto& event : hurt)
        for (std::size_t i = 0; i < npcs.count(); ++i)
            if (const auto& agent = npcs.agent(i); !agent.removed && agent.reportHurt && agent.placement == event.id) {
                registry.emplace<Hurt>(registry.create(), std::move(event));
                break;
            }
    for (auto& event : defeated) registry.emplace<Defeated>(registry.create(), std::move(event));
    registry.each<Lookout>([&](entity::Entity, Lookout& lookout) {
        lookout.seen.clear();
        if (Vec3 at; !lookout.at.empty() && locate(lookout.at, at)) lookout.point = at;
        for (std::size_t i = 0; i < npcs.count(); ++i)
            if (const auto& agent = npcs.agent(i); !agent.removed && !agent.defeated && agent.health > 0.f &&
                (!lookout.point || lookout.radius <= 0.f || flat(agent.feet, *lookout.point) <= lookout.radius))
                lookout.seen.push_back({agent.placement, agent.feet, agent.health});
    });
}

std::vector<Vec3> fireSpots(const Fire& fire, Vec3 at, float turn) {
    if (fire.halfX <= 0.f || fire.halfZ <= 0.f) return {at};
    const int count = std::max(1, int(std::round(2.f * fire.halfX / 3.f)));
    std::vector<Vec3> spots;
    for (int i = 0; i < count; ++i) {
        const float along = fire.halfX * (2.f * (float(i) + 0.5f) / float(count) - 1.f);
        spots.push_back(at + Vec3{std::cos(turn) * along, 0.f, -std::sin(turn) * along});
    }
    return spots;
}

std::size_t burningCount(const NpcAgents& npcs) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < npcs.count(); ++i) count += !npcs.agent(i).removed && !npcs.agent(i).defeated && npcs.agent(i).burnLeft > 0.f;
    return count;
}

void applyFightValues(const SpawnRequest& request, NpcAgents& npcs, std::size_t slot, Throwers& throwers) {
    npcs.setHealth(slot, request.health);
    npcs.setStrength(slot, request.strength);
    npcs.setReportHurt(slot, request.reportHurt);
    npcs.setHunt(slot, request.hunt);
    npcs.setSpace(slot, request.space);
    npcs.setBurst(slot, request.burst.radius, request.burst.damage, request.burst.impact);
    npcs.setAura(slot, request.aura.radius, request.aura.speed, request.aura.strength, request.aura.armour);
    if (request.arriveDistance > 0.f) npcs.setArriveDistance(slot, request.arriveDistance);
    if (request.ranged.range > 0.f) throwers[request.id] = {request.ranged};
}

bool placeNear(const NpcAgents& npcs, const std::string& name, Vec3& position, std::vector<Vec3>& route) {
    for (std::size_t i = 0; i < npcs.count(); ++i) {
        const auto& agent = npcs.agent(i);
        if (agent.removed || agent.placement != name) continue;
        position = agent.feet;
        // Eight places around it; the number of NPCs decides where to start, so a group spreads out.
        for (std::size_t k = 0; k < 8; ++k) {
            const float turn = 0.7853982f * float((npcs.present() * 3 + k) % 8);
            const Vec3 place = agent.feet + Vec3{1.8f * std::cos(turn), 0.f, 1.8f * std::sin(turn)};
            if (npcs.grid().clearLine(agent.feet, place)) { position = place; break; }
        }
        route.assign(agent.route.begin() + std::ptrdiff_t(std::min(agent.routeLeg, agent.route.size())), agent.route.end());
        return true;
    }
    return false;
}

void applyChanges(entity::Registry& registry, NpcAgents& npcs) {
    std::vector<entity::Entity> done;
    registry.each<ChangeRequest>([&](entity::Entity entity, ChangeRequest& request) {
        done.push_back(entity);
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            if (npcs.agent(i).removed || npcs.agent(i).placement != request.id) continue;
            npcs.setPace(i, std::max(0.f, request.speed));
            if (request.strength >= 0.f) npcs.setStrength(i, request.strength);
        }
    });
    for (const auto entity : done) registry.destroy(entity);
}

void runThrowers(entity::Registry& registry, NpcAgents& npcs, Throwers& throwers, const LocatePlacement& locate,
                 float seconds, std::size_t* thrown) {
    if (thrown) *thrown = 0;
    if (throwers.empty()) return;
    struct Target { std::string first; Vec3 second; float high; bool wall; };
    std::vector<Target> targets;
    registry.each<Obstacle>([&](entity::Entity, Obstacle& obstacle) {
        Vec3 at;
        if (obstacle.health > 0.f && !obstacle.shielded && locate(obstacle.at, at))
            targets.push_back({obstacle.at, at, obstacle.target ? 3.f : 0.5f * obstacle.top, !obstacle.target});
    });
    std::vector<Projectile> launched;
    Throwers present;
    for (std::size_t i = 0; i < npcs.count(); ++i) {
        const auto& agent = npcs.agent(i);
        const auto found = throwers.find(agent.placement);
        if (agent.removed || agent.defeated || found == throwers.end()) continue;
        auto& thrower = present[agent.placement] = found->second;
        const auto& attack = thrower.attack;
        thrower.cooldown = std::max(0.f, thrower.cooldown - seconds);
        const Target* best = nullptr;
        const bool empty = attack.rounds > 0 && thrower.throws >= attack.rounds;
        if (!empty) for (const auto& target : targets)
            if ((attack.walls || !target.wall) && flat(agent.feet, target.second) <= attack.range && (!best || flat(agent.feet, target.second) < flat(agent.feet, best->second)))
                best = &target;
        if (!best) {
            thrower.throwing = false;
            npcs.resume(i);
            continue;
        }
        if (!thrower.throwing) { // picks up a stone first
            thrower.throwing = true;
            thrower.cooldown = attack.interval;
        }
        npcs.halt(i, best->second);
        if (thrower.cooldown > 0.f) continue;
        thrower.cooldown = attack.interval;
        Projectile stone;
        stone.obstacle = best->first;
        stone.by.damage = attack.damage;
        stone.by.arc = attack.arc;
        stone.by.projectile = attack.projectile;
        stone.by.impact = attack.impact;
        stone.from = agent.feet + Vec3{0.f, attack.muzzle, 0.f};
        stone.to = best->second + Vec3{0.f, best->high, 0.f};
        if (++thrower.throws; attack.cargoEvery > 0 && thrower.throws % attack.cargoEvery == 0)
            if (Vec3 at; behind(npcs, agent, best->second, attack.cargoPast, at)) {
                stone.obstacle.clear();
                stone.carrier = agent.placement;
                stone.by.projectile = attack.cargo;
                stone.to = at;
            }
        stone.duration = flat(stone.from, stone.to) / std::max(0.1f, attack.speed);
        launched.push_back(std::move(stone));
    }
    throwers = std::move(present);
    if (thrown) *thrown = launched.size();
    for (auto& stone : launched) registry.emplace<Projectile>(registry.create(), std::move(stone));
}

} // namespace fuhgame::runtime
