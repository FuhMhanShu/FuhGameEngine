#include <fuhgame/runtime/hero.hpp>

#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/runtime/strategy_view.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
namespace {
/// Cells one search may visit: a whole build() grid, or in a wide land the way to a bridge some 200 m off (about 0.1 s).
constexpr std::size_t heroSearch = 600000;
static_assert(heroSearch >= std::size_t(NavGrid::maxSide) * NavGrid::maxSide);
using fuhgl::math::Vec3;

float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
bool fightable(const NpcAgents::Agent& agent) { return !agent.removed && !agent.defeated && agent.health > 0.f; }

void order(Hero& hero, Hero::Order kind) {
    hero.order = kind;
    hero.done = hero.failed = false;
    hero.path.clear();
    hero.next = 0;
    hero.replan = 0;
}

void finish(Hero& hero, bool failed) {
    hero.done = true;
    hero.post = hero.feet;
    hero.failed = failed;
    hero.order = Hero::Order::Stay;
    hero.path.clear();
}
} // namespace

void sendTo(Hero& hero, Vec3 ground) { order(hero, Hero::Order::Ground); hero.point = ground; }
void sendTo(Hero& hero, const std::string& placement, float stop) {
    order(hero, Hero::Order::Place);
    hero.target = placement;
    hero.stop = stop;
}
void sendAgainst(Hero& hero, const std::string& npc) { order(hero, Hero::Order::Fight); hero.target = npc; }

bool HeroLocomotion::enabled() const noexcept {
    return !bridges.empty() && std::isfinite(stride) && stride > 0.f &&
           std::isfinite(seconds) && seconds > 0.f &&
           std::all_of(bridges.begin(), bridges.end(), [](const auto& model) { return !model.empty(); });
}

void advanceHeroLocomotion(Hero& hero, float seconds) {
    using Mode = HeroLocomotionState::Mode;
    const auto& config = hero.locomotion;
    auto& motion = hero.locomotionState;
    // Attacks and death keep their existing timing. The visual state never
    // postpones damage, movement, pathfinding or collision.
    if (!hero.placed || hero.health <= 0.f || !hero.striking.empty() || !config.enabled() ||
        hero.model.empty() || hero.idleModel.empty()) {
        motion = {};
        return;
    }
    const auto count = config.bridges.size();
    if (motion.mode == Mode::Uninitialized || motion.anchor >= count) {
        motion = {};
        motion.mode = hero.walking ? Mode::Walk : Mode::Idle;
        return;
    }
    if (motion.mode == Mode::Idle && hero.walking) {
        motion.mode = Mode::Bridge;
        motion.anchor = 0; // the first authored clip ends at walk phase zero
        motion.progress = 0.f;
        return;
    }
    if (motion.mode == Mode::Walk && !hero.walking) {
        // Choose the closest authored gait anchor, including the loop seam.
        // Animation stays independent of the actual distance travelled.
        const float cycles = (hero.walked - motion.walkOffset) / config.stride;
        const float phase = cycles - std::floor(cycles);
        motion.anchor = std::size_t(std::floor(phase * float(count) + .5f)) % count;
        motion.mode = Mode::Bridge;
        motion.progress = 1.f;
        return;
    }
    if (motion.mode != Mode::Bridge || !std::isfinite(seconds) || seconds <= 0.f) return;
    // If an order changes midway through the bridge, simply reverse its
    // playback. This uses exactly the same mesh and sockets, with no reset.
    const float step = seconds / config.seconds;
    motion.progress = std::clamp(motion.progress + (hero.walking ? step : -step), 0.f, 1.f);
    if (hero.walking && motion.progress >= 1.f) {
        motion.mode = Mode::Walk;
        const float anchorPhase = float(motion.anchor) / float(count);
        motion.walkOffset = hero.walked - anchorPhase * config.stride;
    } else if (!hero.walking && motion.progress <= 0.f) {
        motion.mode = Mode::Idle;
        motion.idleOrigin = hero.time;
    }
}

void runHeroes(entity::Registry& registry, NpcAgents& npcs, const physics::CollisionWorld& collision,
               const LocateHero& locate, float seconds) {
    const NavGrid& grid = npcs.grid();
    std::vector<Strike> blows;
    std::vector<Blast> wounds; // only pictures
    registry.each<Hero>([&](entity::Entity source, Hero& hero) {
        hero.hitstop.advance(seconds);
        if (!hero.placed) {
            if (!locate(hero.at, hero.feet, hero.yaw)) return;
            hero.placed = true;
            hero.locomotionState = {};
            hero.hitstop.clear();
            hero.time = 0.f;
            finish(hero, false);
            int x, z; // off the placement when something stands there
            if (grid.nearestWalkable(hero.feet, 12, x, z, true)) hero.feet = grid.center(x, z);
            hero.post = hero.feet;
        }
        hero.time += seconds;
        hero.walking = false;
        hero.striking.clear();
        hero.cooldown = std::max(0.f, hero.cooldown - seconds);
        const bool shaken = hero.flinch > 0.f;
        hero.flinch = std::max(0.f, hero.flinch - 4.f * seconds);
        if (hero.health <= 0.f) { hero.hitstop.clear(); hero.path.clear(); return; }

        const NpcAgents::Agent* foe = nullptr; // the one he was sent against, else the nearest in reach
        const NpcAgents::Agent* close = nullptr;
        const NpcAgents::Agent* near = nullptr; // to guard his post against
        for (std::size_t i = 0; i < npcs.count(); ++i) {
            const auto& agent = npcs.agent(i);
            if (!fightable(agent)) continue;
            const float distance = flat(agent.feet, hero.feet);
            float pain = 0.f;
            if ((distance <= hero.touch || agent.blow >= 0.f || agent.blowRest > 0.f) &&
                npcs.attack(i, hero.feet, distance <= hero.touch, hero.touch + hero.dodge, seconds, pain)) {
                hero.health -= pain * (1.f - std::clamp(hero.armour, 0.f, 1.f));
                ++hero.blows;
                hero.flinch = 1.f;
                if (!hero.hurtImpact.empty() && !shaken && wounds.empty()) {
                    Blast wound;
                    wound.point = hero.feet + (agent.feet - hero.feet) * 0.3f + Vec3{0.f, 0.8f, 0.f};
                    wound.radius = 0.01f;
                    wound.damage = 0.f;
                    wound.impact = hero.hurtImpact;
                    wounds.push_back(std::move(wound));
                }
            }
            if (hero.order == Hero::Order::Fight && agent.placement == hero.target) foe = &agent;
            if (flat(agent.feet, hero.post) <= hero.guard && (!near || distance < flat(near->feet, hero.feet))) near = &agent;
            if (distance <= hero.reach && (!close || distance < flat(close->feet, hero.feet))) close = &agent;
        }
        if (hero.health <= 0.f) { hero.health = hero.time = 0.f; finish(hero, false); return; }

        Vec3 goal = hero.point;
        float stop = 0.05f, yaw = 0.f;
        if (hero.order == Hero::Order::Fight) {
            if (!foe) finish(hero, false);
            else { goal = foe->feet; stop = hero.reach * 0.8f; }
        } else if (hero.order == Hero::Order::Place) {
            if (!locate(hero.target, goal, yaw)) finish(hero, true);
            else stop = hero.stop;
        }
        const bool idle = hero.order == Hero::Order::Stay;
        bool there = !idle && flat(hero.feet, goal) <= stop;
        if (there && hero.order != Hero::Order::Fight) finish(hero, false);
        if (idle) { // to somebody near his post or back to it
            goal = near ? near->feet : hero.post;
            stop = near ? hero.reach * 0.8f : 0.3f;
            there = (near && close) || flat(hero.feet, goal) <= stop;
            if (there) hero.path.clear();
        }
        const bool follows = idle || hero.order == Hero::Order::Fight;
        if ((idle || hero.order != Hero::Order::Stay) && !there) {
            // Again when walls change; a walking foe is followed four times a second.
            if (hero.path.empty() || hero.revision != grid.revision() || (follows && --hero.replan <= 0)) {
                hero.revision = grid.revision();
                hero.replan = 15;
                hero.next = 1;
                if (!grid.findPath(hero.feet, goal, hero.path, heroSearch, true, hero.order == Hero::Order::Ground)) {
                    if (idle) hero.post = hero.feet, hero.path.clear();
                    else finish(hero, true);
                } else if (hero.order == Hero::Order::Ground && hero.path.size() < 2 && flat(hero.feet, goal) > 2.f) finish(hero, true); // already as close as he can get
            }
            float budget = hero.speed * seconds;
            const Vec3 before = hero.feet;
            while (budget > 0.f && hero.next < hero.path.size()) {
                const Vec3 to = hero.path[hero.next];
                const float length = flat(hero.feet, to);
                if (length > 1e-4f) {
                    const float step = std::min(budget, length);
                    const Vec3 way{(to.x - hero.feet.x) / length, 0.f, (to.z - hero.feet.z) / length};
                    hero.feet.x += way.x * step;
                    hero.feet.z += way.z * step;
                    hero.yaw = std::atan2(-way.x, -way.z);
                    budget -= step;
                    if (step < length) break;
                }
                ++hero.next;
            }
            hero.walking = flat(before, hero.feet) > 1e-5f;
            hero.walked += flat(before, hero.feet);
            hero.feet.y = grid.follow(collision, hero.feet);
            // The end of the path is the nearest free cell: closer he cannot get.
            if (hero.order != Hero::Order::Stay && hero.next >= hero.path.size() && !follows)
                finish(hero, hero.order == Hero::Order::Place && flat(hero.feet, goal) > stop + 2.f);
        }
        if (hero.order == Hero::Order::Fight) close = foe && flat(foe->feet, hero.feet) <= hero.reach ? foe : nullptr;
        else if (!idle) close = nullptr; // on his way he does not stop
        if (!close) return;
        hero.striking = close->placement;
        hero.yaw = std::atan2(hero.feet.x - close->feet.x, hero.feet.z - close->feet.z);
        if (hero.cooldown > 0.f) return;
        hero.cooldown = hero.interval;
        const auto hit = rollCriticalHit(hero.damage, hero.criticalHits);
        blows.push_back({close->placement, hit.damage, {}, hit.critical, hit.critical ? hero.criticalCameraKick : 0.f,
                         hit.critical ? hero.criticalHitstopSeconds : 0.f, source});
    });
    bool standing = false;
    registry.each<Hero>([&](entity::Entity, Hero& hero) {
        advanceHeroLocomotion(hero, seconds);
        hero.nearby.clear();
        hero.seen.clear();
        if (!hero.placed || hero.health <= 0.f) return;
        standing = true;
        npcs.setPrey(true, hero.feet);
        if (hero.sight > 0.f) {
            for (std::size_t i = 0; i < npcs.count(); ++i)
                if (const auto& agent = npcs.agent(i); fightable(agent) && flat(agent.feet, hero.feet) <= hero.sight)
                    hero.seen.push_back({agent.placement, agent.feet, flat(agent.feet, hero.feet), agent.health});
            const auto nearer = [](const Hero::Seen& a, const Hero::Seen& b) { return a.distance != b.distance ? a.distance < b.distance : a.id < b.id; };
            const auto most = std::min<std::size_t>(hero.seen.size(), 64);
            std::partial_sort(hero.seen.begin(), hero.seen.begin() + std::ptrdiff_t(most), hero.seen.end(), nearer);
            hero.seen.resize(most);
        }
        if (hero.notice <= 0.f) return;
        registry.each<PickTarget>([&](entity::Entity, PickTarget& target) {
            Vec3 at;
            float yaw = 0.f;
            if (locate(target.id, at, yaw) && flat(at, hero.feet) <= hero.notice) hero.nearby.push_back(target.id);
        });
    });
    if (!standing) npcs.setPrey(false);
    npcs.endBlows();
    for (auto& wound : wounds) registry.emplace<Blast>(registry.create(), std::move(wound));
    for (auto& blow : blows) registry.emplace<Strike>(registry.create(), std::move(blow));
}

std::string pickNpc(const NpcAgents& npcs, Vec3 origin, Vec3 direction) {
    std::vector<PickSphere> bodies;
    for (std::size_t i = 0; i < npcs.count(); ++i)
        if (const auto& agent = npcs.agent(i); fightable(agent))
            bodies.push_back({agent.placement, agent.feet + Vec3{0.f, float(agent.npc.height) * 0.5f, 0.f}, std::max(1.f, float(agent.npc.height) * 0.6f)});
    return pick(origin, direction, bodies);
}

} // namespace fuhgame::runtime
