#include <fuhgame/runtime/module_scene.hpp>
#include <fuhgame/runtime/hero.hpp>
#include <fuhgame/runtime/pickup.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace fuhgame::runtime {
using fuhgl::math::Vec3;
namespace {
// Same timing as the Player: a death lies a while, a blow at the goal ends with its clip.
constexpr float deathPlay = 0.8f, deathStay = 3.f, strikePlay = 1.2f, turretCycle = 0.6f, impactPlay = 0.7f, projectileCycle = 0.8f;
constexpr std::size_t maxProblems = 32;
}

ModuleAnchors moduleAnchors(const std::vector<project::LevelPlacement>& placements) {
    ModuleAnchors anchors;
    for (const auto& placement : placements) {
        const auto& t = placement.transform;
        anchors[placement.id] = {{float(t.translation[0]), float(t.translation[1]), float(t.translation[2])},
                                 fuhgl::math::radians(float(t.rotationDegrees[1]))};
    }
    return anchors;
}

bool heroVisual(const Hero& hero, ModelVisual& visual, bool allowHitstop) {
    if (!hero.placed) return false;
    visual = {};
    visual.position = hero.feet;
    visual.yaw = hero.yaw;
    visual.wears = hero.wears;
    visual.clip = ModelVisual::Clip::Once;
    const auto loop = [](float share) { return share - std::floor(share); };
    if (hero.health <= 0.f && !hero.deathModel.empty()) {
        visual.model = hero.deathModel;
        visual.progress = std::min(hero.time / 0.8f, 0.999f);
    } else if (hero.health > 0.f && allowHitstop && hero.hitstop.active() && !hero.walking && !hero.attackModel.empty()) {
        // Authored strike starts at contact. Keep that pose, not the hero’s position.
        visual.model = hero.attackModel;
        visual.progress = 0.f;
    } else if (!hero.striking.empty() && !hero.attackModel.empty()) { // a round starts with the blow
        visual.model = hero.attackModel;
        visual.progress = loop(1.f - hero.cooldown / std::max(hero.interval, 0.01f));
    } else if (hero.locomotion.enabled() && hero.locomotionState.mode == HeroLocomotionState::Mode::Bridge &&
               hero.locomotionState.anchor < hero.locomotion.bridges.size()) {
        visual.model = hero.locomotion.bridges[hero.locomotionState.anchor];
        visual.progress = hero.locomotionState.progress;
    } else if (hero.walking || hero.idleModel.empty()) {
        visual.model = hero.model;
        visual.clip = hero.walking ? ModelVisual::Clip::Walk : ModelVisual::Clip::Frame;
        visual.progress = hero.walked - (hero.locomotion.enabled() ? hero.locomotionState.walkOffset : 0.f);
    } else {
        visual.model = hero.idleModel;
        visual.progress = loop((hero.time - (hero.locomotion.enabled() ? hero.locomotionState.idleOrigin : 0.f)) / 2.5f);
    }
    return true;
}

std::size_t visualFrame(const ModelVisual& visual, std::size_t frames, float stride) noexcept {
    if (frames < 2) return 0;
    if (visual.clip == ModelVisual::Clip::Frame) return std::min(visual.frame, frames - 1);
    if (visual.clip == ModelVisual::Clip::Once)
        return std::min(frames - 1, std::size_t(std::max(0.f, visual.progress) * float(frames)));
    if (stride <= 0.f) return 0;
    const float phase = visual.progress / stride;
    return std::size_t((phase - std::floor(phase)) * float(frames)) % frames;
}

void collectProps(entity::Registry& registry, const ModuleAnchors& anchors, std::vector<ModelVisual>& output) {
    registry.each<Prop>([&](entity::Entity, Prop& prop) {
        const auto anchor = anchors.find(propPlace(prop.at));
        if (anchor == anchors.end() || prop.model.empty()) return;
        ModelVisual visual;
        visual.placement = prop.at;
        visual.model = prop.model;
        visual.position = anchor->second.position;
        visual.yaw = anchor->second.yaw;
        visual.frame = prop.frame;
        output.push_back(std::move(visual));
    });
}

void ModuleScene::clear() { *this = ModuleScene{}; }

const std::string& ModuleScene::modelOf(const std::string& npc) const noexcept {
    static const std::string none;
    const auto found = figures_.find(npc);
    return found == figures_.end() ? none : found->second.model;
}

void ModuleScene::problem(std::string text) {
    if (problems_.size() < maxProblems && std::find(problems_.begin(), problems_.end(), text) == problems_.end())
        problems_.push_back(std::move(text));
}

void ModuleScene::applySpawns(entity::Registry& registry, NpcAgents& npcs, GameLogic& logic, const ModuleAnchors& anchors,
                              const Blueprint& blueprint, Tick& tick) {
    std::vector<SpawnRequest> spawns;
    std::vector<DespawnRequest> despawns;
    std::vector<VariableRequest> variables;
    takeSpawnRequests(registry, spawns, despawns, variables);
    for (const auto& request : variables)
        if (!logic.addLater(request.variable, request.add)) problem("Unknown variable " + request.variable);
    applySpending(registry, logic);
    for (const auto& name : npcs.takeArrivals()) registry.emplace<Arrived>(registry.create(), Arrived{name});

    for (const auto& request : despawns) {
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& agent = npcs.agent(i);
            if (agent.removed || agent.placement != request.id) continue;
            const auto found = figures_.find(request.id);
            if (agent.health <= 0.f) ++tick.defeats;
            if (found == figures_.end()) break;
            const bool arrived = !agent.route.empty() && agent.routeLeg == agent.route.size();
            const bool fell = agent.health <= 0.f && !found->second.death.empty();
            if (fell || (arrived && !found->second.strike.empty())) {
                Remains remains;
                remains.visual.placement = request.id;
                remains.visual.model = fell ? found->second.death : found->second.strike;
                if (fell && found->second.motion) {
                    if (const auto* variant = found->second.motionState.deathVariant(*found->second.motion))
                        remains.visual.model = *variant;
                }
                remains.visual.position = agent.feet;
                remains.visual.yaw = agent.yaw;
                remains.visual.wears = found->second.wears;
                remains.visual.clip = ModelVisual::Clip::Once;
                remains.play = fell ? deathPlay : strikePlay;
                remains.stay = !fell ? strikePlay : found->second.leave.way == Leave::Way::Vanish ? deathStay : deathPlay + found->second.leave.rest + found->second.leave.seconds;
                if (fell) remains.leave = found->second.leave;
                remains_.push_back(std::move(remains));
            }
            break;
        }
        figures_.erase(request.id);
        if (npcs.remove(request.id)) ++removed_;
        else problem("Cannot remove unknown NPC " + request.id);
    }

    for (const auto& request : spawns) {
        std::string error;
        const auto refuse = [&] { problem("Cannot spawn " + request.asset + ": " + error); };
        const auto anchor = anchors.find(request.at);
        Vec3 position;
        std::vector<Vec3> route;
        if (request.point) position = *request.point;
        else if (!request.near.empty()) {
            if (!placeNear(npcs, request.near, position, route)) { error = "unknown NPC " + request.near; refuse(); continue; }
        } else if (anchor == anchors.end()) { error = "unknown placement " + request.at; refuse(); continue; }
        else position = anchor->second.position;
        auto known = blueprints_.find(request.asset);
        if (known == blueprints_.end()) {
            project::PlacedNpc made;
            if (!blueprint || !blueprint(request.asset, made, error)) { refuse(); continue; }
            known = blueprints_.emplace(request.asset, std::move(made)).first;
        }
        auto placed = known->second;
        placed.placement = request.id;
        placed.origin = position;
        const std::size_t rest = route.size();
        for (const auto& id : request.route) {
            const auto goal = anchors.find(id);
            if (goal == anchors.end()) error = "unknown route point " + id;
            else route.push_back(goal->second.position);
        }
        std::size_t slot = 0;
        if (route.size() != rest + request.route.size() || !npcs.add(placed, slot, error, std::move(route))) { refuse(); continue; }
        ++spawned_;
        applyFightValues(request, npcs, slot, throwers_);
        figures_[request.id] = {request.model, request.deathModel, request.arriveModel, npcs.agent(slot).feet, 0.f, 0.f, request.leave, request.wears,
                                request.ranged.range <= 0.f && request.motion && request.motion->valid() ? request.motion : nullptr, {}};
    }
}

void ModuleScene::updateObstacles(entity::Registry& registry, NpcAgents& npcs, const ModuleAnchors& anchors, float seconds) {
    obstacles_.update(registry, npcs, [&](const std::string& id, Vec3& at, float& yaw) {
        const auto anchor = anchors.find(id);
        if (anchor == anchors.end()) return false;
        at = anchor->second.position;
        yaw = anchor->second.yaw;
        return true;
    }, seconds);

    std::optional<RoutePreview> shown;
    registry.each<RoutePreview>([&](entity::Entity, RoutePreview& value) { shown = value; });
    if (!shown) {
        if (!route_.empty()) { route_.clear(); ++routeVersion_; }
        routeRevision_ = std::size_t(-1);
        return;
    }
    if (routeRevision_ == npcs.grid().revision()) return;
    routeRevision_ = npcs.grid().revision();
    ++routeVersion_;
    route_.clear();
    std::vector<Vec3> goals;
    for (const auto& id : shown->route)
        if (const auto goal = anchors.find(id); goal != anchors.end()) goals.push_back(goal->second.position);
    const auto from = anchors.find(shown->from);
    if (from == anchors.end() || !npcs.routePath(from->second.position, goals, route_)) route_.clear();
}

ModuleScene::Tick ModuleScene::step(entity::Registry& registry, NpcAgents& npcs, GameLogic& logic, const ModuleAnchors& anchors,
                                    const Blueprint& blueprint, float seconds, physics::CollisionWorld& world) {
    Tick tick;
    applySpawns(registry, npcs, logic, anchors, blueprint, tick);
    updateObstacles(registry, npcs, anchors, seconds);
    applyChanges(registry, npcs);
    const auto locate = [&](const std::string& id, Vec3& at) {
        const auto found = anchors.find(id);
        if (found == anchors.end()) return false;
        at = found->second.position;
        return true;
    };
    impacts_.clear();
    bodies_.update(registry, npcs, world, [&](const std::string& id, Vec3& at, float& yaw) {
        const auto found = anchors.find(id);
        if (found == anchors.end()) return false;
        at = found->second.position;
        yaw = found->second.yaw;
        return true;
    }, seconds, impacts_);
    runHeroes(registry, npcs, world, [&](const std::string& id, Vec3& at, float& yaw) {
        if (!locate(id, at)) return false;
        yaw = anchors.at(id).yaw;
        return true;
    }, seconds);
    runPickups(registry, seconds, &impacts_);
    runThrowers(registry, npcs, throwers_, locate, seconds);
    runAttacks(registry, npcs, locate, seconds, shots_, &impacts_, [&](const std::string& id) {
        const auto found = anchors.find(id);
        return found == anchors.end() ? 0.f : found->second.yaw;
    });
    for (const auto& impact : impacts_) {
        if (impact.model.empty()) continue;
        Remains burst;
        burst.visual.model = impact.model;
        burst.visual.position = impact.at;
        burst.visual.clip = ModelVisual::Clip::Once;
        burst.play = burst.stay = impactPlay;
        remains_.push_back(std::move(burst));
    }
    tick.shots = shots_.size();

    visuals_.clear();
    collectProps(registry, anchors, visuals_);
    registry.each<Hero>([&](entity::Entity, Hero& hero) {
        ModelVisual visual;
        if (heroVisual(hero, visual)) visuals_.push_back(std::move(visual));
    });
    registry.each<Body>([&](entity::Entity, Body& body) {
        if (body.model.empty() || !body.started || body.done) return;
        ModelVisual visual;
        visual.model = body.model;
        visual.position = body.position;
        visual.yaw = body.yaw;
        visual.pitch = -body.roll;
        visuals_.push_back(std::move(visual));
    });
    registry.each<Swing>([&](entity::Entity, Swing& swing) {
        if (swing.model.empty() || !swing.started || swing.done) return;
        ModelVisual visual;
        visual.model = swing.model;
        visual.position = swing.position;
        visual.yaw = swing.yaw;
        visuals_.push_back(std::move(visual));
    });
    registry.each<Pickup>([&](entity::Entity, Pickup& pickup) {
        if (pickup.model.empty() || !pickup.visible()) return;
        ModelVisual visual;
        visual.model = pickup.model;
        visual.position = pickup.position();
        visual.yaw = pickup.yaw();
        visual.clip = ModelVisual::Clip::Once;
        visual.progress = pickup.age / projectileCycle - std::floor(pickup.age / projectileCycle);
        visuals_.push_back(std::move(visual));
    });
    registry.each<Projectile>([&](entity::Entity, Projectile& flying) {
        if (flying.by.projectile.empty()) return;
        ModelVisual visual;
        visual.model = flying.by.projectile;
        visual.position = flying.position();
        visual.yaw = flying.yaw();
        visual.pitch = flying.pitch();
        visual.clip = ModelVisual::Clip::Once;
        visual.progress = flying.time / projectileCycle - std::floor(flying.time / projectileCycle);
        visuals_.push_back(std::move(visual));
    });
    for (const auto& shot : shots_) {
        const auto aim = shot.to - shot.from;
        turrets_[shot.at + '/' + std::to_string(shot.who)] = {std::atan2(-aim.x, -aim.z), -seconds}; // starts with its first frame below
    }
    registry.each<Attacker>([&](entity::Entity, Attacker& attacker) {
        const auto anchor = anchors.find(attacker.at);
        if (anchor == anchors.end()) return;
        ModelVisual tower;
        tower.placement = attacker.at;
        tower.model = attacker.model; // empty: the host draws a plain tower
        tower.position = anchor->second.position;
        visuals_.push_back(tower);
        if (attacker.turret.empty()) return;
        for (std::size_t who = 0; who < std::max<std::size_t>(1, attacker.crew.size()); ++who) {
            auto& turret = turrets_.emplace(attacker.at + '/' + std::to_string(who), Turret{0.f, turretCycle}).first->second;
            turret.time = std::min(turret.time + seconds, turretCycle);
            ModelVisual top = tower;
            top.model = attacker.turret;
            if (!attacker.crew.empty()) top.position += attacker.crew[who];
            top.position.y += attacker.turretHeight;
            top.yaw = turret.yaw;
            top.clip = ModelVisual::Clip::Once;
            top.progress = turret.time < turretCycle ? turret.time / turretCycle : 0.f; // rests in its first frame
            visuals_.push_back(std::move(top));
        }
    });
    for (std::size_t i = 0; i < npcs.count(); ++i) {
        const auto& agent = npcs.agent(i);
        const auto found = agent.removed ? figures_.end() : figures_.find(agent.placement);
        if (found == figures_.end()) continue;
        auto& figure = found->second;
        figure.walked += std::min(fuhgl::math::length(agent.feet - figure.feet), 1.f);
        figure.feet = agent.feet;
        if (figure.model.empty()) continue;
        ModelVisual visual;
        visual.placement = agent.placement;
        visual.model = figure.model;
        visual.wears = figure.wears;
        visual.position = agent.feet;
        visual.yaw = agent.yaw;
        visual.clip = ModelVisual::Clip::Walk;
        visual.progress = figure.walked;
        const auto thrower = throwers_.find(agent.placement);
        if (thrower != throwers_.end() && thrower->second.throwing && !figure.strike.empty()) { // one round per throw
            visual.model = figure.strike;
            visual.clip = ModelVisual::Clip::Once;
            visual.progress = 1.f - thrower->second.cooldown / thrower->second.attack.interval;
        } else if (agent.striking && !figure.strike.empty()) { // blows at a wall go by time
            // The authored entry clip needs the first pose of a wall swing.
            // Wall damage still follows the original gameplay clock.
            if (figure.motion && !figure.motionState.attacking()) figure.struck = 0.f;
            else figure.struck += seconds;
            const float phase = agent.blow >= 0.f ? std::min(agent.blow / NpcAgents::blowSeconds, 0.999f)
                : figure.struck / strikePlay + (figure.motion ? 0.f : 0.37f * float(i));
            visual.model = figure.strike;
            visual.clip = ModelVisual::Clip::Once;
            visual.progress = phase - std::floor(phase);
        }
        if (figure.motion) {
            const bool attacking = visual.clip == ModelVisual::Clip::Once;
            const auto sample = figure.motionState.advance(*figure.motion, attacking, visual.progress, figure.walked, seconds);
            if (sample.restartWalk) figure.walked = visual.progress = 0.f;
            if (sample.variant) {
                visual.model = *sample.variant;
                visual.clip = ModelVisual::Clip::Once;
                visual.progress = sample.phase;
            }
        }
        visuals_.push_back(std::move(visual));
    }
    for (auto& remains : remains_) {
        remains.time += seconds;
        remains.visual.progress = remains.time / remains.play;
        if (remains.time >= remains.stay) continue;
        visuals_.push_back(remains.visual);
        if (remains.leave.way == Leave::Way::Vanish) continue;
        const auto pose = leavePose(remains.leave.way, (remains.time - remains.stay) / remains.leave.seconds + 1.f);
        auto& shown = visuals_.back();
        shown.position = shown.position + pose.move;
        shown.scale = pose.scale;
        shown.yaw += pose.turn;
        shown.pitch += pose.tilt;
    }
    remains_.erase(std::remove_if(remains_.begin(), remains_.end(), [](const Remains& r) { return r.time >= r.stay; }), remains_.end());
    return tick;
}

} // namespace fuhgame::runtime
