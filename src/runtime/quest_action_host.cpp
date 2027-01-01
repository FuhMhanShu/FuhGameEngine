#include <fuhgame/runtime/quest_action_host.hpp>

#include <algorithm>

namespace fuhgame::runtime {
namespace {
using fuhglgraphics::io::Json;
Json text(const std::string& value) { Json result; result.type = Json::Type::String; result.str = value; return result; }

template<class Request>
std::vector<Request> take(entity::Registry& registry) {
    std::vector<Request> output;
    std::vector<entity::Entity> done; // no structural edits during each()
    registry.each<Request>([&](entity::Entity entity, Request& request) { output.push_back(std::move(request)); done.push_back(entity); });
    for (const auto entity : done) registry.destroy(entity);
    return output;
}
} // namespace

struct QuestActionHost::State {
    project::GameProject project;
    std::optional<Live> live;
    LogicRequests requests;
    std::set<std::string> anchors; ///< the placement asked for, if it exists
    std::map<std::string, HostServoBounds> servos;
};

QuestActionHost::QuestActionHost() : state_(std::make_shared<State>()) {}
void QuestActionHost::setProject(project::GameProject project) { state_->project = std::move(project); }

QuestActionBinder QuestActionHost::binder(const project::NativeModuleCatalog& modules, const project::Manifest& manifest) const {
    return [state = state_, &modules, &manifest](NarrativeFacts& facts, ActionRegistry& output, std::string& error) {
        return buildActionRegistry(modules, manifest, facts,
            [state]() -> entity::Registry* { return state->live ? state->live->registry : nullptr; }, output, error,
            [state]() { return state->live ? ActiveLegacyLogicContext{state->live->logic, state->live->level} : ActiveLegacyLogicContext{}; },
            [state]() {
                HostActionContext context;
                if (!state->live) return context;
                context.requests = &state->requests;
                context.logic = state->live->logic;
                context.project = &state->project;
                context.levelId = state->live->level;
                context.anchors = &state->anchors;
                context.servos = &state->servos;
                return context;
            });
    };
}

void QuestActionHost::begin(Live live) {
    state_->requests = {};
    state_->servos.clear();
    if (live.objects) for (const auto& joint : live.objects->connections()) {
        if (joint.broken || (joint.spec.kind != "hinge" && joint.spec.kind != "slider")) continue;
        const bool slider = joint.spec.kind == "slider";
        HostServoBounds bounds{slider ? -1000.0 : -179.0, slider ? 1000.0 : 179.0}; // as validateServo
        if (slider && joint.spec.travelMeters) bounds = {(*joint.spec.travelMeters)[0], (*joint.spec.travelMeters)[1]};
        if (!slider && joint.spec.limitDegrees) bounds = {-*joint.spec.limitDegrees, *joint.spec.limitDegrees};
        state_->servos.emplace(joint.spec.id, bounds);
    }
    state_->anchors.clear();
    const auto entry = state_->project.levelEntryPlacements.find(live.level);
    if (entry != state_->project.levelEntryPlacements.end())
        for (const auto& id : entry->second) if (!live.anchor || live.anchor(id)) state_->anchors.insert(id);
    state_->live = std::move(live);
}

LogicRequests QuestActionHost::end() {
    state_->live.reset();
    return std::exchange(state_->requests, {});
}

bool questCatalogActs(const project::QuestCatalog& catalog) {
    return std::any_of(catalog.begin(), catalog.end(), [](const auto& entry) {
        return std::any_of(entry.second.nodes.begin(), entry.second.nodes.end(), [](const auto& node) {
            return node.action || (node.kind == "schedule" && node.config && node.config->contains("action"));
        });
    });
}

QuestStrategies questStrategies(const std::map<std::string, project::NativeQuestStrategy>& native) {
    QuestStrategies result;
    for (const auto& [id, strategy] : native)
        result.emplace(id, [strategy](const QuestDecisionContext& context) {
            std::vector<std::string> options;
            for (const auto& option : context.options) if (option.available) options.push_back(option.id);
            return strategy({context.instance.id, context.tick, context.instance.parameters, context.instance.locals, options, context.facts});
        });
    return result;
}

bool collectQuestEvents(QuestHost& host, entity::Registry* registry, const LogicInput* input, const std::string& level, std::string& error) {
    std::vector<QuestEventRequest> reported;
    std::vector<QuestStartRequest> starts;
    std::vector<QuestDecisionRequest> decisions;
    if (registry) {
        reported = take<QuestEventRequest>(*registry);
        starts = take<QuestStartRequest>(*registry);
        decisions = take<QuestDecisionRequest>(*registry);
    }
    if (!host.enabled()) return true;
    const auto at = [&](const char* event, const char* field, const std::string& subject) {
        return host.post({event, 1, {{"level", text(level)}, {field, text(subject)}}}, error);
    };
    if (input) {
        for (const auto& zone : input->zones)
            if (!at(zone.npc ? "engine.npc.touched" : zone.enter ? "engine.zone.entered" : "engine.zone.left", "placement", zone.placement)) return false;
        if (input->use) for (const auto& zone : input->inside) if (!at("engine.zone.used", "placement", zone)) return false;
        for (const auto& item : input->itemUse) if (!at("engine.item.used", "item", item)) return false;
    }
    for (auto& event : reported) if (!host.post({event.id, event.version, std::move(event.payload)}, error)) return false;
    for (const auto& start : starts) {
        std::uint64_t id = 0;
        if (!host.start(start.quest, start.bindings, id, error)) return false;
    }
    for (const auto& request : decisions) { // a late click is normal, not a broken module
        std::string late;
        host.decide(request.decision, late);
    }
    return true;
}

} // namespace fuhgame::runtime
