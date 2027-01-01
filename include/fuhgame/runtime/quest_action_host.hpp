#pragma once

/// @file quest_action_host.hpp
/// @brief Connects quest actions to the live owners of Player and PlaySession
/// (QE-05C.2) and turns what happened in a tick into quest events (QE-06).

#include <fuhgame/runtime/action_native_adapter.hpp>
#include <fuhgame/runtime/play_objects.hpp>
#include <fuhgame/runtime/quest_host.hpp>

#include <memory>

namespace fuhgame::runtime {

/// The actions of a quest run reach the current level only through this
/// object. Owners are borrowed for one quest tick; outside of it every level
/// bound action is rejected without touching anything.
class QuestActionHost {
public:
    struct Live {
        entity::Registry* registry = nullptr;
        GameLogic* logic = nullptr;
        std::string level;
        const PlayObjects* objects = nullptr; ///< joints with a servo target
        std::function<bool(const std::string&)> anchor{}; ///< is this a placement of the level?
    };
    QuestActionHost();
    /// Level list and entry placements for level changes; kept for the whole run.
    void setProject(project::GameProject project);
    /// All engine and selected native actions, bound to this object.
    QuestActionBinder binder(const project::NativeModuleCatalog& modules, const project::Manifest& manifest) const;
    void begin(Live live);
    /// End of the quest tick: forget the owners and return what the host has to carry out now.
    LogicRequests end();
private:
    struct State;
    std::shared_ptr<State> state_; ///< shared with the bound handlers
};

/// True if any quest of the catalog changes the world, now or later.
bool questCatalogActs(const project::QuestCatalog& catalog);
QuestStrategies questStrategies(const std::map<std::string, project::NativeQuestStrategy>& native);

/// A module reports an event of its contract (NativeModule::questEvents) by
/// creating an own entity with this component; the host takes it.
struct QuestEventRequest {
    std::string id;
    int version = 1;
    project::QuestEventPayload payload;
};
/// A module starts a quest without waiting for the answer.
struct QuestStartRequest {
    std::string quest;
    QuestBindings bindings;
};
/// The answer of the player to a QuestOffer, from a module with its own screen.
struct QuestDecisionRequest {
    QuestDecision decision;
};
/// Read-only view for modules, on one entity of the host while quests exist.
struct QuestView {
    const QuestRuntime* quests = nullptr;
};

/// Everything the shared tick needs besides the read-only world.
struct QuestTickLink {
    entity::Registry* registry = nullptr;
    GameLogic* logic = nullptr;
    const LogicInput* input = nullptr; ///< zones, NPC touches, used things of this tick
    QuestActionHost* actions = nullptr;
    const PlayObjects* objects = nullptr;
    std::function<bool(const std::string&)> anchor{};
    LogicRequests* requests = nullptr; ///< output: carry out like those of the rules
    double seconds = 1.0 / 60.0;
};

/// Post the events of this tick and take the requests of the modules. Runs
/// also when the level is being left, so nothing that happened is lost.
bool collectQuestEvents(QuestHost& host, entity::Registry* registry, const LogicInput* input,
                        const std::string& level, std::string& error);

} // namespace fuhgame::runtime
