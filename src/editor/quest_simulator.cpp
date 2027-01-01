#include <fuhgame/editor/quest_simulator.hpp>
#include "../project/document_validation.hpp"

#include <fuhgame/project/condition.hpp>

#include <algorithm>
#include <functional>

namespace fuhgame::editor {
using namespace project;
using namespace project::detail;
using runtime::ActionOutcome;
namespace {
Json truth(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
FactAddress gameFact(const std::string& query, const std::string& subject) { return {"legacy", query, {}, subject}; }
FactScopeKind scopeKind(const std::string& name) {
    for (const auto& [kind, text] : std::initializer_list<std::pair<FactScopeKind, const char*>>{{FactScopeKind::Game, "game"}, {FactScopeKind::Level, "level"},
             {FactScopeKind::Region, "region"}, {FactScopeKind::Faction, "faction"}, {FactScopeKind::Quest, "quest"}, {FactScopeKind::Instance, "instance"}, {FactScopeKind::Entity, "entity"}})
        if (name == text) return kind;
    return FactScopeKind::Game;
}
Json values(const runtime::QuestInstance& instance) { // what decides how it goes on
    auto out = arrayValue(), locals = objectValue();
    locals.obj = instance.locals;
    out.arr = {stringValue(instance.activeNode), std::move(locals)};
    for (const auto& branch : instance.branches) out.arr.push_back(stringValue(branch.second.activeNode));
    return out;
}
std::string brief(const Json& value) { return value.isString() ? value.str : fuhglgraphics::io::writeJson(value, 0); }
} // namespace

bool QuestSimulator::configure(const QuestCatalog& catalog, const QuestNodeRegistry& registry, const runtime::ConditionRegistry& predicates,
                               const GameDefinition& game, const std::vector<NarrativeFactDefinition>& definitions,
                               std::optional<std::set<std::string>> assets, std::string& error) {
    runtime::ActionRegistry actions;
    for (const auto& [id, schema] : registry.actionSchemas().descriptors())
        if (!actions.add(schema, [this, name = id](const ActionArguments& arguments) { return act(name, arguments); }, error)) return false;
    runtime::QuestStrategies strategies;
    for (const auto& id : registry.strategies())
        strategies[id] = [](const runtime::QuestDecisionContext& context) -> std::optional<std::string> {
            for (const auto& option : context.options) if (option.available) return option.id;
            return std::nullopt;
        };
    runtime::QuestRuntime run;
    if (!run.configure(catalog, error, std::move(assets), registry, predicates, &actions, strategies)) return false;
    run_ = std::move(run);
    events_.clear();
    for (const auto& [id, schema] : registry.eventSchemas().descriptors()) events_.emplace(id, schema);
    for (const auto& [id, graph] : catalog) for (const auto& own : graph.events) events_.emplace(own.id, own);
    initial_.clear();
    given_.clear();
    types_.clear();
    limits_.clear();
    for (const auto& item : game.items) {
        initial_[gameFact("item", item.id)] = numberValue(item.initial);
        types_[gameFact("item", item.id)] = QuestValueKind::Integer;
        limits_[item.id] = {0, item.maximum};
    }
    for (const auto& variable : game.logic.variables) {
        initial_[gameFact("variable", variable.id)] = numberValue(variable.initial);
        types_[gameFact("variable", variable.id)] = QuestValueKind::Number;
    }
    // Values of game modules have no table here: the comparisons say what they are.
    const std::function<void(const Json&)> learn = [&](const Json& part) {
        if (part.isObject() && part.at("kind").str == "compare") for (const auto* side : {"left", "right"}) {
            FactAddress address;
            const auto& type = part.at("type").str;
            if (decodeFactAddress(part.at(side).at("fact"), address) && !types_.count(address))
                types_[address] = type == "integer" ? QuestValueKind::Integer : type == "number" ? QuestValueKind::Number : type == "boolean" ? QuestValueKind::Boolean :
                                  type == "asset-id" ? QuestValueKind::AssetId : QuestValueKind::String;
        }
        for (const auto& entry : part.arr) learn(entry);
        for (const auto& entry : part.obj) learn(entry.second);
    };
    for (const auto& [id, graph] : catalog) {
        for (const auto& node : graph.nodes) { if (node.condition) learn(*node.condition); if (node.config) learn(*node.config); }
        for (const auto& trigger : graph.triggers) learn(trigger);
    }
    for (const auto& definition : definitions) {
        types_[definition.address] = narrativeFactKind(definition.address).value_or(QuestValueKind::String);
        if (definition.initial) initial_[definition.address] = *definition.initial;
    }
    breakpoints_.clear();
    outcomes_.clear();
    active_ = true;
    reset();
    return true;
}

void QuestSimulator::reset() {
    run_.resetRun();
    run_.seed(1);
    facts_ = initial_;
    actions_.clear();
    signals_.clear();
    history_.clear();
    stoppedAt_.clear();
}

/// The engine's own actions change the fact table as the game would change its
/// state; everything else is only recorded.
runtime::ActionResult QuestSimulator::act(const std::string& id, const ActionArguments& arguments) {
    const auto wish = outcomes_.find(id);
    auto outcome = forced_ ? *forced_ : wish == outcomes_.end() ? ActionOutcome::Applied : wish->second;
    if (outcome == ActionOutcome::Applied) {
        const auto text = [&](const char* name) { const auto found = arguments.find(name); return found == arguments.end() ? std::string{} : found->second.str; };
        const auto value = arguments.find("value");
        if (id == "engine.legacy.item.give" || id == "engine.legacy.item.take") {
            auto fact = facts_.find(gameFact("item", text("id")));
            const double change = value->second.number * (id.back() == 'e' && id.find("give") != std::string::npos ? 1 : -1);
            if (fact == facts_.end() || fact->second.number + change < 0 || fact->second.number + change > limits_[text("id")].second) outcome = ActionOutcome::Rejected;
            else fact->second.number += change;
        } else if (id == "engine.legacy.variable.set" || id == "engine.legacy.variable.add") {
            auto address = gameFact("variable", text("id"));
            if (text("scope") == "level") address.scope = {FactScopeKind::Level, text("level"), {}, {}, {}};
            types_[address] = QuestValueKind::Number;
            auto& fact = facts_[address];
            const double before = fact.isNumber() ? fact.number : 0;
            fact = numberValue(value->second.number + (id.back() == 'd' ? before : 0));
        } else if (id.compare(0, 17, "engine.narrative.") == 0) {
            FactAddress address{"narrative", id.substr(id.rfind('.') + 1), {scopeKind(text("scope")), text("id"), text("level"), text("placement"), {}}, text("subject")};
            if (!types_.count(address)) outcome = ActionOutcome::Rejected; // not declared, as in the game
            else if (value != arguments.end()) facts_[address] = value->second;
            else facts_.erase(address);
        }
    }
    std::string words = id + "(";
    for (const auto& [name, argument] : arguments) words += (words.back() == '(' ? "" : ", ") + name + "=" + brief(argument);
    if (actions_.size() < maxActions) actions_.push_back({run_.tick(), words + ")", outcome == ActionOutcome::Applied ? "applied" : outcome == ActionOutcome::Rejected ? "rejected" : "error"});
    return {outcome, {}};
}

runtime::FactResult QuestSimulator::read(const FactAddress& address) const {
    const auto found = facts_.find(address);
    return found == facts_.end() || found->second.isNull() ? FactResult::missing(FactStatus::Unavailable) : FactResult::known(found->second);
}

bool QuestSimulator::start(const std::string& quest, const runtime::QuestBindings& bindings, std::string& error) {
    std::uint64_t id = 0;
    return run_.start(quest, bindings, id, error);
}

bool QuestSimulator::tick(std::string& error) {
    history_.push_back({run_.snapshot(), facts_, actions_.size()});
    if (history_.size() > maxRewind) history_.pop_front();
    const auto signals = std::exchange(signals_, {});
    return run_.step(signals, error, [this](const FactAddress& address) { return read(address); },
        [this](const FactAddress& address) -> std::optional<QuestValueKind> {
            const auto type = types_.find(address);
            return type == types_.end() ? std::nullopt : std::optional<QuestValueKind>{type->second};
        });
}

int QuestSimulator::advance(int ticks, std::string& error) {
    error.clear();
    stoppedAt_.clear();
    ticks = std::clamp(ticks, 0, maxTicks);
    for (int done = 0; done < ticks; ++done) {
        const auto before = run_.tick();
        if (!tick(error)) return -1;
        for (auto entry = run_.trace().rbegin(); entry != run_.trace().rend() && entry->tick > before; ++entry) {
            const auto* instance = entry->event == "entered" ? run_.find(entry->instance) : nullptr;
            if (instance && breakpoints_.count(instance->graphId + "/" + entry->node)) stoppedAt_ = instance->graphId + "/" + entry->node;
        }
        if (!stoppedAt_.empty()) return done + 1;
    }
    return ticks;
}

bool QuestSimulator::decide(const std::string& option, std::string& error) {
    if (run_.offers().empty()) return fail(error, "Nobody waits for an answer");
    const auto& offer = run_.offers().front();
    return run_.decide({offer.instance, offer.node, offer.activation, option}, error);
}

bool QuestSimulator::objective(const std::string& node, bool success, std::string& error) {
    for (const auto& [id, instance] : run_.instances()) {
        const auto waits = [&, number = id](const runtime::QuestToken& token) {
            const runtime::QuestObjectiveSignal signal{number, node, token.activation, success};
            if (token.activeNode != node || !run_.accepts(signal)) return false;
            signals_.push_back(signal);
            return true;
        };
        if (waits(instance)) { error.clear(); return true; }
        for (const auto& branch : instance.branches) if (waits(branch.second)) { error.clear(); return true; }
    }
    return fail(error, "No objective waits at " + node);
}

bool QuestSimulator::post(runtime::QuestEvent event, std::string& error) { return run_.post(std::move(event), error); }

bool QuestSimulator::setFact(const FactAddress& address, const Json& value, std::string& error) {
    if (!validFactAddress(address) || address.nameSpace == "quest") return fail(error, "This fact cannot be set");
    const auto known = types_.find(address);
    const auto kind = known != types_.end() ? known->second : value.isBool() ? QuestValueKind::Boolean : value.isNumber() ? QuestValueKind::Number : QuestValueKind::String;
    if (!value.isNull() && !validQuestValue(value, kind)) return fail(error, "The value does not fit this fact");
    types_[address] = kind;
    facts_[address] = given_[address] = value;
    error.clear();
    return true;
}

bool QuestSimulator::rewind(std::size_t ticks, std::string& error) {
    if (ticks == 0 || ticks > history_.size()) return fail(error, "Only " + std::to_string(history_.size()) + " ticks can be taken back");
    const auto& to = history_[history_.size() - ticks];
    if (!run_.restore(to.run, error)) return false;
    facts_ = to.facts;
    actions_.resize(std::min(actions_.size(), to.actions));
    signals_.clear();
    stoppedAt_.clear();
    history_.erase(history_.end() - std::ptrdiff_t(ticks), history_.end());
    return true;
}

std::map<std::string, std::string> QuestSimulator::facts() const {
    std::map<std::string, std::string> out;
    for (const auto& [address, value] : facts_) {
        const auto& scope = address.scope;
        auto name = address.nameSpace + "/" + address.query + "/" + address.subject;
        if (!scope.id.empty()) name += " (" + scope.id + (scope.placement.empty() ? "" : ", " + scope.placement) + ")";
        out[name] = value.isNull() ? "nicht lesbar" : brief(value);
    }
    return out;
}

std::optional<runtime::QuestEvent> QuestSimulator::expected(std::uint64_t id, const std::string& name) const {
    const auto* instance = run_.find(id);
    const auto graph = instance ? run_.catalog().find(instance->graphId) : run_.catalog().end();
    if (graph == run_.catalog().end()) return std::nullopt;
    for (const auto& node : graph->second.nodes) if (node.id == name && node.kind == "wait-event") {
        QuestWaitEvent wait;
        std::string ignored;
        if (!node.config || !parseQuestConfig(*node.config, wait, ignored)) return std::nullopt;
        const auto schema = events_.find(wait.event.id);
        if (schema == events_.end()) return std::nullopt;
        runtime::QuestEvent event{wait.event.id, wait.event.version, {}};
        for (const auto& [field, kind] : schema->second.fields)
            event.payload[field] = kind == QuestValueKind::Boolean ? truth(false) : kind == QuestValueKind::Integer || kind == QuestValueKind::Number ? numberValue(1) : stringValue("x");
        for (const auto& [field, source] : wait.where) {
            const auto& values = source.origin == QuestValueOrigin::Local ? instance->locals : instance->parameters;
            if (source.origin == QuestValueOrigin::Literal) event.payload[field] = source.literal;
            else if (const auto value = values.find(source.name); value != values.end()) event.payload[field] = value->second;
        }
        return event;
    }
    return std::nullopt;
}
QuestSimulator::Exploration QuestSimulator::explore(const std::string& quest, const runtime::QuestBindings& bindings, std::string& error) {
    Exploration result;
    const auto graph = run_.catalog().find(quest);
    if (graph == run_.catalog().end()) { fail(error, "Unknown quest: " + quest); return result; }
    const Checkpoint before{run_.snapshot(), facts_, actions_.size()};
    const auto keptActions = actions_;
    const auto keptHistory = history_;
    const auto keptBreaks = std::exchange(breakpoints_, {});
    std::uint64_t id = 0;
    std::set<std::string> visited;
    std::size_t budget = 4096; // stops over all paths
    std::set<std::string> seen; // a state met before brings nothing new
    const auto look = [&] { for (const auto& entry : run_.trace()) if (entry.instance == id) visited.insert(entry.node); run_.clearTrace(); };
    for (const auto outcome : {runtime::ActionOutcome::Applied, runtime::ActionOutcome::Rejected, runtime::ActionOutcome::Indeterminate}) {
        reset();
        seen.clear();
        for (const auto& [address, value] : given_) facts_[address] = value;
        forced_ = outcome;
        const bool listed = outcome == runtime::ActionOutcome::Applied;
        if (!run_.start(quest, bindings, id, error)) break;
        std::function<void(Path)> follow = [&](Path path) {
            // Run on until something from outside is needed.
            for (int quiet = 0; quiet < maxTicks; ++quiet) {
                std::string problem;
                if (!tick(problem)) { path.end = problem; break; }
                look();
                const auto* instance = run_.find(id);
                if (!instance) { path.end = "gone"; break; }
                if (instance->status != runtime::QuestStatus::Running && instance->status != runtime::QuestStatus::Waiting) {
                    path.end = instance->status == runtime::QuestStatus::Completed ? "completed" : instance->status == runtime::QuestStatus::Failed ? "failed" : "cancelled";
                    break;
                }
                struct Try { std::string name; std::function<bool()> apply; bool skipToDeadline = false; };
                std::vector<Try> tries;
                bool timed = false;
                const auto consider = [&](const runtime::QuestToken& token) {
                    if (token.status != runtime::QuestStatus::Waiting) { timed = true; return; }
                    const auto* node = run_.activeNode(id, token.token);
                    const auto name = token.activeNode;
                    if (token.deadline || token.waitTime || (token.waitUntil && node->kind != "guard" && node->kind != "choice")) timed = true;
                    if (node->kind == "objective") for (const bool good : {true, false})
                        tries.push_back({name + (good ? ": success" : ": failure"), [this, name, good] { std::string e; return objective(name, good, e); }});
                    if (node->kind == "wait-event") {
                        const auto event = expected(id, name);
                        tries.push_back({name + ": " + node->config->at("event").at("id").str, [this, event] { std::string why; return event && run_.post(*event, why); }});
                    }
                    for (const auto& offer : run_.offers()) if (offer.instance == id && offer.node == name && offer.activation == token.activation) {
                        if (offer.options.empty()) tries.push_back({"", [this, offer] { std::string e; return run_.decide({offer.instance, offer.node, offer.activation, {}}, e); }});
                        for (const auto& option : offer.options) if (option.available)
                            tries.push_back({name + ": " + option.id, [this, offer, option] { std::string e; return run_.decide({offer.instance, offer.node, offer.activation, option.id}, e); }});
                    }
                };
                consider(*instance);
                for (const auto& branch : instance->branches) consider(branch.second);
                if (tries.empty()) {
                    if (timed) continue;
                    if (quiet < 3) continue; // guards and choices settle within a few ticks
                    path.end = "waits for ever";
                    break;
                }
                // Same place, same values: the rest of this way is known.
                auto key = fuhglgraphics::io::writeJson(values(*instance), 0);
                for (const auto& [address, value] : facts_) key += address.subject + fuhglgraphics::io::writeJson(value, 0);
                if (!seen.insert(key).second) { path.end = "repeats"; break; }
                if (tries.size() == 1 && tries[0].name.empty() && !timed) { tries[0].apply(); quiet = 0; continue; } // just a line
                if (timed) tries.push_back({"time passes", [] { return true; }, true});
                const Checkpoint here{run_.snapshot(), facts_, 0};
                for (const auto& attempt : tries) {
                    if (result.paths.size() >= maxPaths || budget == 0) { result.complete = false; return; }
                    --budget;
                    std::string problem2;
                    if (!run_.restore(here.run, problem2)) { result.complete = false; return; }
                    facts_ = here.facts;
                    auto next = path;
                    if (!attempt.name.empty()) next.steps.push_back(attempt.name);
                    if (attempt.skipToDeadline) {
                        bool moved = false;
                        const auto place = [&] { std::string at; const auto* now = run_.find(id); if (!now) return at; at = now->activeNode + std::to_string(int(now->status)); for (const auto& branch : now->branches) at += "," + branch.second.activeNode; return at; };
                        const auto from = place();
                        for (int wait = 0; wait < maxTicks && !moved; ++wait) { if (!tick(problem2)) break; look(); moved = place() != from; }
                        if (!moved) { next.end = "waits for ever"; if (listed) result.paths.push_back(next); continue; }
                    } else if (!attempt.apply()) { next.end = "cannot go on here"; if (listed) result.paths.push_back(next); continue; }
                    follow(next);
                }
                return;
            }
            if (path.end.empty()) path.end = "takes too long", result.complete = false;
            if (listed) result.paths.push_back(std::move(path));
        };
        follow({});
        error.clear();
    }
    forced_.reset();
    if (!visited.empty()) for (const auto& node : graph->second.nodes) if (!visited.count(node.id)) result.unvisited.push_back(node.id);
    std::string ignored;
    run_.restore(before.run, ignored);
    facts_ = before.facts;
    actions_ = keptActions;
    history_ = keptHistory;
    breakpoints_ = keptBreaks;
    return result;
}

} // namespace fuhgame::editor
