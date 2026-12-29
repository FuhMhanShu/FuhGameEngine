#pragma once

/// @file module_scene.hpp
/// @brief What a native module shows in a level, without a graphics context:
/// its `Prop`s, spawned NPCs, attackers and the bodies of defeated NPCs as a plain
/// list of named models. The editor draws it in the build view and while playing.

#include <fuhgame/project/game_components.hpp>
#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/runtime/module_bodies.hpp>
#include <fuhgame/runtime/obstacles.hpp>
#include <fuhgame/runtime/spawn.hpp>

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fuhgame::runtime {

/// Where a placement stands and how far it is turned around the vertical axis.
struct ModuleAnchor {
    fuhgl::math::Vec3 position{};
    float yaw = 0.f; ///< radians
};
using ModuleAnchors = std::map<std::string, ModuleAnchor>;
ModuleAnchors moduleAnchors(const std::vector<project::LevelPlacement>& placements);

/// One model of a module at a place.
struct ModelVisual {
    enum class Clip {
        Frame, ///< `frame` as chosen by the module
        Walk,  ///< `progress` = metres walked, one cycle per stride of the model
        Once   ///< `progress` = 0 .. 1 of a clip that plays one time
    };
    std::string placement; ///< placement it stands on, or the name of an NPC
    std::string model;     ///< ID in the mesh library
    fuhgl::math::Vec3 position{};
    float yaw = 0.f;       ///< radians; 0 looks along -Z
    float pitch = 0.f;     ///< radians upwards, for projectiles and rolling bodies
    fuhgl::math::Vec3 scale{1.f, 1.f, 1.f};
    Clip clip = Clip::Frame;
    std::size_t frame = 0;
    float progress = 0.f;
    std::vector<Wear> wears; ///< at the sockets of `model`, in the same frame
};
/// Frame to draw of a model with `frames` frames and this `stride`; 0 for a still one.
struct Hero;
/// What to draw of a hero: standing, walking, striking or lying. False while he has no place.
bool heroVisual(const Hero& hero, ModelVisual& visual, bool allowHitstop = true);
std::size_t visualFrame(const ModelVisual& visual, std::size_t frames, float stride) noexcept;

/// Append every `Prop` that stands on a known placement.
void collectProps(entity::Registry& registry, const ModuleAnchors& anchors, std::vector<ModelVisual>& output);

/// Runs the requests of the modules in a play run: spawns and removes NPCs, pays, lets attackers
/// shoot, closes the way at obstacles, and keeps `visuals()` up to date. Call it once after each tick of the module systems.
class ModuleScene {
public:
    /// The NPC settings of a prefab, by manifest ID.
    using Blueprint = std::function<bool(const std::string& asset, project::PlacedNpc& output, std::string& error)>;
    struct Tick { std::size_t shots = 0, defeats = 0; };

    void clear();
    Tick step(entity::Registry& registry, NpcAgents& npcs, GameLogic& logic, const ModuleAnchors& anchors,
              const Blueprint& blueprint, float seconds, physics::CollisionWorld& world);

    const std::vector<ModelVisual>& visuals() const noexcept { return visuals_; }
    /// The way of the modules' `RoutePreview`; empty without one or when no way is free.
    const std::vector<fuhgl::math::Vec3>& route() const noexcept { return route_; }
    /// Changes whenever route() does.
    std::size_t routeVersion() const noexcept { return routeVersion_; }
    /// Name of the model an NPC is drawn with; empty = the engine's own figure.
    const std::string& modelOf(const std::string& npc) const noexcept;
    /// Shots and hits of the last step.
    const std::vector<Shot>& shots() const noexcept { return shots_; }
    const std::vector<Impact>& impacts() const noexcept { return impacts_; }
    std::size_t spawned() const noexcept { return spawned_; }
    std::size_t removed() const noexcept { return removed_; }
    /// Requests that could not be carried out, each text once (unknown prefab, placement, variable).
    const std::vector<std::string>& problems() const noexcept { return problems_; }

private:
    struct Figure {
        std::string model, death, strike;
        fuhgl::math::Vec3 feet{};
        float walked = 0.f, struck = 0.f;
        Leave leave;
        std::vector<Wear> wears;
        std::shared_ptr<const NpcMotionProfile> motion;
        NpcMotionState motionState;
    };
    struct Remains { ModelVisual visual; float time = 0.f, play = 1.f, stay = 1.f; Leave leave; };
    struct Turret { float yaw = 0.f, time = 0.f; };
    void problem(std::string text);
    void applySpawns(entity::Registry& registry, NpcAgents& npcs, GameLogic& logic, const ModuleAnchors& anchors,
                     const Blueprint& blueprint, Tick& tick);
    void updateObstacles(entity::Registry& registry, NpcAgents& npcs, const ModuleAnchors& anchors, float seconds);
    Obstacles obstacles_;
    std::vector<fuhgl::math::Vec3> route_;
    std::size_t routeVersion_ = 0, routeRevision_ = std::size_t(-1); ///< grid revision route_ belongs to
    std::map<std::string, Figure> figures_; ///< by NPC name
    std::vector<Remains> remains_;
    std::map<std::string, Turret> turrets_; ///< by placement
    std::map<std::string, project::PlacedNpc> blueprints_;
    std::vector<ModelVisual> visuals_;
    std::vector<std::string> problems_;
    std::vector<Shot> shots_;
    Throwers throwers_;
    ModuleBodies bodies_;
    std::vector<Impact> impacts_;
    std::size_t spawned_ = 0, removed_ = 0;
};

} // namespace fuhgame::runtime
