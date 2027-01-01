// quest_sim and game_quests: the quest debugger for the editor, the MCP
// server and tests (QE-13).
#include <fuhgame/editor/session.hpp>
#include "../project/document_validation.hpp"

#include <fuhgame/project/condition.hpp>
#include <fuhgame/runtime/condition_native_adapter.hpp>
#include <fuhgame/runtime/quest_screen.hpp>
#include <fuhgame/runtime/texts.hpp>

#include <algorithm>

namespace fuhgame::editor {
using namespace project;
using namespace project::detail;
namespace {
Json object(std::initializer_list<std::pair<const std::string, Json>> fields) { auto out = objectValue(); out.obj = fields; return out; }
Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json decimal(std::uint64_t value) { return stringValue(std::to_string(value)); }
const char* statusName(runtime::QuestStatus status) {
    switch (status) {
    case runtime::QuestStatus::Running: return "running";
    case runtime::QuestStatus::Waiting: return "waiting";
    case runtime::QuestStatus::Completed: return "completed";
    case runtime::QuestStatus::Failed: return "failed";
    case runtime::QuestStatus::Cancelled: return "cancelled";
    }
    return "";
}

/// The same view of a run for the simulator and for the running game.
Json runJson(const runtime::QuestRuntime& run, std::size_t traceLimit) {
    auto instances = arrayValue(), offers = arrayValue(), journal = arrayValue(), jobs = arrayValue(), trace = arrayValue();
    for (const auto& [id, instance] : run.instances()) {
        auto at = arrayValue();
        const auto token = [&](const runtime::QuestToken& value) {
            at.arr.push_back(object({{"node", stringValue(value.activeNode)}, {"status", stringValue(statusName(value.status))}, {"activation", decimal(value.activation)}}));
        };
        token(instance);
        for (const auto& branch : instance.branches) token(branch.second);
        auto locals = objectValue(), parameters = objectValue();
        locals.obj = instance.locals, parameters.obj = instance.parameters;
        instances.arr.push_back(object({{"id", decimal(id)}, {"quest", stringValue(instance.graphId)}, {"status", stringValue(statusName(instance.status))},
                                        {"at", std::move(at)}, {"parameters", std::move(parameters)}, {"locals", std::move(locals)}}));
    }
    for (const auto& offer : run.offers()) {
        auto options = arrayValue();
        for (const auto& option : offer.options)
            options.arr.push_back(object({{"id", stringValue(option.id)}, {"text", stringValue(runtime::questText(option.text, offer.arguments))}, {"available", boolean(option.available)}}));
        offers.arr.push_back(object({{"instance", decimal(offer.instance)}, {"quest", stringValue(offer.quest)}, {"node", stringValue(offer.node)},
            {"activation", decimal(offer.activation)}, {"audience", stringValue(offer.audience)}, {"speaker", stringValue(offer.speaker)},
            {"text", stringValue(runtime::questText(offer.text, offer.arguments))}, {"options", std::move(options)}}));
    }
    for (const auto& [id, entry] : run.journal())
        journal.arr.push_back(object({{"entry", stringValue(id)}, {"state", stringValue(questJournalStateName(entry.state))},
            {"title", stringValue(runtime::questText(entry.title, entry.arguments))}, {"text", stringValue(runtime::questText(entry.text, entry.arguments))}}));
    for (const auto& [id, job] : run.jobs())
        jobs.arr.push_back(object({{"id", decimal(id)}, {"name", stringValue(job.name)}, {"what", stringValue(job.action ? job.action->id : job.event->id)},
            {"in", stringValue(job.dueTick ? std::to_string(job.dueTick > run.tick() ? job.dueTick - run.tick() : 0) + " ticks" :
                                             std::to_string(std::max(0.0, double(job.dueTime) * 1e-6 - run.playSeconds())) + " s")}}));
    const auto& all = run.trace();
    for (std::size_t i = all.size() > traceLimit ? all.size() - traceLimit : 0; i < all.size(); ++i)
        trace.arr.push_back(object({{"tick", decimal(all[i].tick)}, {"instance", decimal(all[i].instance)}, {"node", stringValue(all[i].node)},
                                    {"event", stringValue(all[i].event)}, {"port", stringValue(all[i].port)}, {"cause", decimal(all[i].cause)}}));
    return object({{"tick", decimal(run.tick())}, {"instances", std::move(instances)}, {"offers", std::move(offers)}, {"journal", std::move(journal)},
                   {"jobs", std::move(jobs)}, {"waitingEvents", numberValue(double(run.pendingEvents()))}, {"trace", std::move(trace)}});
}
bool eventFrom(const Json& args, runtime::QuestEvent& event, std::string& error) {
    if (!args.at("event").isString() || (args.contains("payload") && !args.at("payload").isObject()))
        return fail(error, "An event needs its name and payload");
    event.id = args.at("event").str;
    event.payload = args.at("payload").obj;
    return true;
}
runtime::QuestBindings bindingsFrom(const Json& args) { return args.at("bindings").isObject() ? args.at("bindings").obj : runtime::QuestBindings{}; }
} // namespace

bool Session::questDebug(const std::string& tool, const Json& args, Json& response, std::string& error) {
    if (tool == "game_quests") {
        const auto* run = play_.quests();
        if (!run) return fail(error, "No game with quests is running");
        const auto& what = args.at("do").str;
        if (what == "start") {
            std::uint64_t id = 0;
            if (!play_.startQuest(args.at("quest").str, bindingsFrom(args), id, error)) return false;
        } else if (what == "decide") {
            const auto* offer = runtime::shownQuestOffer(*run);
            if (!offer) return fail(error, "Nobody waits for an answer");
            if (!play_.decideQuest({offer->instance, offer->node, offer->activation, args.at("option").str}, error)) return false;
        } else if (what == "event") {
            runtime::QuestEvent event;
            if (!eventFrom(args, event, error) || !play_.postQuestEvent(std::move(event), error)) return false;
        } else if (!what.empty() && what != "show") return fail(error, "game_quests can show, start, decide or event");
        response = runJson(*run, 60);
        return true;
    }
    const auto& what = args.at("do").str;
    if (what == "open") {
        QuestNodeRegistry registry;
        QuestCatalog catalog;
        GameDefinition game;
        std::vector<NarrativeFactDefinition> facts;
        runtime::ConditionRegistry predicates;
        if (!modules_.questNodes(manifest_, registry, error) || !loadQuestCatalog(root_, manifest_, catalog, error, registry) ||
            !loadGameDefinition(root_, manifest_, game, error) || !modules_.narrativeFacts(manifest_, facts, error) ||
            !runtime::buildConditionRegistry(modules_, manifest_, predicates, error)) return false;
        if (!questDraft_.assetId().empty()) { // what is on the screen, saved or not
            QuestGraph open;
            if (!decodeQuestGraph(fuhglgraphics::io::writeJson(questDraft_.definition(), 0), open, error)) return false;
            catalog[open.id] = std::move(open);
        }
        std::set<std::string> assets;
        for (const auto& asset : manifest_.assets) assets.insert(asset.id);
        auto fresh = std::make_unique<QuestSimulator>();
        if (!fresh->configure(catalog, registry, predicates, game, facts, std::move(assets), error)) return false;
        std::string plain; // without texts the keys are shown
        runtime::loadTexts(root_, plain);
        questSimulator_ = std::move(fresh);
    } else if (what == "close") {
        questSimulator_.reset();
        response = object({{"open", boolean(false)}});
        return true;
    }
    if (!questSimulator_) return fail(error, "Open the simulator first: quest_sim {\"do\":\"open\"}");
    auto& sim = *questSimulator_;
    if (what == "start") { if (!sim.start(args.at("quest").str, bindingsFrom(args), error) || sim.advance(1, error) < 0) return false; }
    else if (what == "step") { if (sim.advance(args.at("ticks").isNumber() ? int(std::clamp(args.at("ticks").number, 1.0, double(QuestSimulator::maxTicks))) : 1, error) < 0) return false; }
    else if (what == "decide") { if (!sim.decide(args.at("option").str, error) || sim.advance(1, error) < 0) return false; }
    else if (what == "objective") { if (!sim.objective(args.at("node").str, args.at("success").asBool(), error) || sim.advance(1, error) < 0) return false; }
    else if (what == "event") {
        runtime::QuestEvent event;
        if (!eventFrom(args, event, error) || !sim.post(std::move(event), error) || sim.advance(1, error) < 0) return false;
    } else if (what == "fact") {
        FactAddress address;
        if (!decodeFactAddress(args.at("fact"), address)) return fail(error, "Invalid fact address");
        if (!sim.setFact(address, args.at("value"), error)) return false;
    } else if (what == "outcome") {
        const auto& wish = args.at("outcome").str;
        if (wish != "applied" && wish != "rejected" && wish != "error") return fail(error, "An action can be applied, rejected or error");
        sim.setOutcome(args.at("action").str, wish == "applied" ? runtime::ActionOutcome::Applied : wish == "rejected" ? runtime::ActionOutcome::Rejected : runtime::ActionOutcome::Indeterminate);
    } else if (what == "break") {
        std::set<std::string> nodes;
        for (const auto& node : args.at("nodes").arr) nodes.insert(node.str);
        sim.setBreakpoints(std::move(nodes));
    } else if (what == "rewind") { if (!sim.rewind(args.at("ticks").isNumber() && args.at("ticks").number >= 1 ? std::size_t(args.at("ticks").number) : 1, error)) return false; }
    else if (what == "seed") sim.seed(std::uint64_t(std::max(0.0, args.at("seed").number)));
    else if (what == "reset") sim.reset();
    else if (what == "explore") {
        const auto found = sim.explore(args.at("quest").str, bindingsFrom(args), error);
        if (!error.empty()) return false;
        auto paths = arrayValue(), unvisited = arrayValue();
        for (const auto& path : found.paths) {
            auto steps = arrayValue();
            for (const auto& step : path.steps) steps.arr.push_back(stringValue(step));
            paths.arr.push_back(object({{"steps", std::move(steps)}, {"end", stringValue(path.end)}}));
        }
        for (const auto& node : found.unvisited) unvisited.arr.push_back(stringValue(node));
        response = object({{"paths", std::move(paths)}, {"unvisited", std::move(unvisited)}, {"complete", boolean(found.complete)}});
        return true;
    } else if (what != "open" && what != "show") return fail(error, "Unknown simulator command: " + what);
    response = runJson(sim.run(), 60);
    auto facts = objectValue(), actions = arrayValue(), breaks = arrayValue();
    for (const auto& [name, value] : sim.facts()) facts.obj[name] = stringValue(value);
    for (const auto& action : sim.actions()) actions.arr.push_back(object({{"tick", decimal(action.tick)}, {"action", stringValue(action.text)}, {"outcome", stringValue(action.outcome)}}));
    for (const auto& node : sim.breakpoints()) breaks.arr.push_back(stringValue(node));
    auto events = arrayValue(); // ready to post: what the waiting nodes would accept
    for (const auto& [id, instance] : sim.run().instances()) {
        const auto wait = [&](const runtime::QuestToken& token) {
            if (const auto event = sim.expected(id, token.activeNode)) {
                auto payload = objectValue();
                payload.obj = event->payload;
                events.arr.push_back(object({{"quest", stringValue(instance.graphId)}, {"node", stringValue(token.activeNode)}, {"event", stringValue(event->id)}, {"payload", std::move(payload)}}));
            }
        };
        wait(instance);
        for (const auto& branch : instance.branches) wait(branch.second);
    }
    response.obj["events"] = std::move(events);
    response.obj["facts"] = std::move(facts);
    response.obj["actions"] = std::move(actions);
    response.obj["breakpoints"] = std::move(breaks);
    response.obj["stoppedAt"] = stringValue(sim.stoppedAt());
    return true;
}

} // namespace fuhgame::editor
