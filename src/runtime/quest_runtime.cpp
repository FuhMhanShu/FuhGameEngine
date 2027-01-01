#include <fuhgame/runtime/quest_runtime.hpp>
#include <fuhgame/runtime/world_fact_observer.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace fuhgame::runtime {
namespace {
using fuhglgraphics::io::Json;
constexpr auto maxId = std::numeric_limits<std::uint64_t>::max();
constexpr auto maxTick = maxId - project::QuestGraph::maxWaitTicks;
constexpr double maxStepSeconds = 1.0;

bool fail(std::string& error, const std::string& message) { error = message; return false; }
bool terminal(QuestStatus status) {
    return status == QuestStatus::Completed || status == QuestStatus::Failed || status == QuestStatus::Cancelled;
}
const char* endName(QuestStatus status) {
    return status == QuestStatus::Completed ? "completed" : status == QuestStatus::Failed ? "failed" : "cancelled";
}
Json string(const std::string& text) { Json value; value.type = Json::Type::String; value.str = text; return value; }
const project::QuestNode* findNode(const project::QuestGraph& graph, const std::string& id) {
    const auto found = std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const auto& n) { return n.id == id; });
    return found == graph.nodes.end() ? nullptr : &*found;
}
// Exact metadata equality is required for every referenced predicate.
// A registry with a different type but the same ID/version must not execute.
bool bindGuardPredicates(const project::Condition& condition, const project::ConditionPredicateSchemas& selected,
                         const ConditionRegistry& bound, ConditionRegistry& resolved, std::string& error) {
    if (condition.predicate) {
        const auto& id = condition.predicate->id;
        const auto* expected = selected.find(id);
        const auto* actual = bound.schemas().find(id);
        const auto* callback = bound.find(id);
        if (!expected || !actual || !callback || expected->version != actual->version ||
            expected->parameters != actual->parameters)
            return fail(error, "Quest guard predicate binding mismatch: " + id);
        // Keep only used bindings, not a copy of the full module registry
        // for every guard in the catalog.
        if (!resolved.find(id) && !resolved.add(*actual, *callback, error)) return false;
    }
    for (const auto& child : condition.children)
        if (!bindGuardPredicates(child, selected, bound, resolved, error)) return false;
    return true;
}
} // namespace

bool QuestRuntime::plan(const NodeKey& key, const Json& condition, const project::QuestNodeRegistry& registry,
                        const ConditionRegistry& predicates, std::string& error) {
    project::ConditionDocument document;
    ConditionPlan plan;
    ConditionRegistry resolved;
    if (!project::decodeConditionValue(condition, document, error, registry.conditionSchemas(), assetIds_ ? &*assetIds_ : nullptr) ||
        !bindGuardPredicates(document.root, registry.conditionSchemas(), predicates, resolved, error) ||
        !plan.configure(document.root, error, assetIds_, resolved)) return false;
    guardDependencies_.insert(guardDependencies_.end(), plan.dependencies().begin(), plan.dependencies().end());
    plans_.emplace(key, std::move(plan));
    return true;
}

bool QuestRuntime::compile(const project::QuestGraph& graph, const project::QuestNodeRegistry& registry,
                           const ConditionRegistry& predicates, const QuestStrategies& strategies, std::string& error) {
    const auto depend = [&](const project::QuestValueSource& source) {
        if (source.origin == project::QuestValueOrigin::Fact) guardDependencies_.push_back(source.fact);
    };
    const auto dependAll = [&](const project::QuestValueSources& sources) { for (const auto& entry : sources) depend(entry.second); };
    const auto bindAction = [&](const project::ActionInvocation& action) {
        actionGraphs_.insert(graph.id);
        if (!actionRegistry_) return true; // authoring/legacy hosts may load but not start Action quests
        const auto* expected = registry.actionSchemas().find(action.id);
        const auto* actual = actionRegistry_->schemas().find(action.id);
        return (expected && actual && actionRegistry_->find(action.id) && expected->version == actual->version &&
                expected->parameters == actual->parameters) || fail(error, "Quest action binding mismatch: " + action.id);
    };
    for (const auto& node : graph.nodes) {
        const NodeKey key{graph.id, node.id};
        if (node.condition && !plan(key, *node.condition, registry, predicates, error)) return false;
        if (node.action) {
            if (!bindAction(*node.action)) return false;
            project::QuestValueSources sources;
            if (node.bindings && !project::parseQuestSources(*node.bindings, sources, error)) return false;
            // Dispatch always has an explicit asset catalog, even if empty.
            const std::set<std::string> noAssets;
            if (actionRegistry_ && sources.empty() &&
                !actionRegistry_->schemas().validate(*node.action, assetIds_ ? *assetIds_ : noAssets, error)) return false;
            dependAll(sources);
            configs_.emplace(key, std::move(sources));
        }
        if (!node.config) continue;
        const auto store = [&](auto settings) {
            if (!project::parseQuestConfig(*node.config, settings, error)) return false;
            configs_.emplace(key, std::move(settings));
            return true;
        };
        bool valid = true;
        if (node.kind == "assign") {
            valid = store(project::QuestAssign{});
            if (valid) depend(std::get<project::QuestAssign>(configs_.at(key)).value);
        } else if (node.kind == "wait-time") {
            double seconds = 0;
            valid = project::parseQuestSeconds(*node.config, seconds, error);
            configs_.emplace(key, seconds);
        } else if (node.kind == "unschedule") {
            std::string name;
            valid = project::parseQuestJobName(*node.config, name, error);
            configs_.emplace(key, name);
        } else if (node.kind == "wait-event") {
            valid = store(project::QuestWaitEvent{});
            if (valid) subscriptions_.insert(std::get<project::QuestWaitEvent>(configs_.at(key)).event.id);
        } else if (node.kind == "emit-event") {
            valid = store(project::QuestEmit{});
            if (valid) dependAll(std::get<project::QuestEmit>(configs_.at(key)).payload);
        } else if (node.kind == "schedule") {
            valid = store(project::QuestSchedule{});
            if (valid) {
                const auto& job = std::get<project::QuestSchedule>(configs_.at(key));
                dependAll(job.bindings);
                if (job.event) dependAll(job.event->payload);
                valid = (!job.action || bindAction(*job.action)) &&
                        (!job.condition || plan({graph.id, node.id + "#"}, *job.condition, registry, predicates, error));
            }
        } else if (node.kind == "line") {
            valid = store(project::QuestLine{});
            if (valid) dependAll(std::get<project::QuestLine>(configs_.at(key)).arguments);
        } else if (node.kind == "choice") {
            valid = store(project::QuestChoice{});
            if (valid) {
                const auto& choice = std::get<project::QuestChoice>(configs_.at(key));
                dependAll(choice.arguments);
                if (!choice.native.empty()) {
                    const auto strategy = strategies.find(choice.native);
                    if (strategy == strategies.end() || !strategy->second)
                        return fail(error, "Missing quest strategy binding: " + choice.native);
                    strategies_[choice.native] = strategy->second;
                }
                for (const auto& option : choice.options) {
                    if (option.utility) depend(*option.utility);
                    if (option.condition && !plan({graph.id, node.id + "#" + option.id}, *option.condition, registry, predicates, error))
                        return false;
                }
            }
        } else if (node.kind == "journal") {
            valid = store(project::QuestJournal{});
            if (valid) dependAll(std::get<project::QuestJournal>(configs_.at(key)).arguments);
        } else if (node.kind == "fork") valid = store(project::QuestFork{});
        else if (node.kind == "join") valid = store(project::QuestJoin{});
        else if (node.kind == "subquest") {
            valid = store(project::QuestSubquest{});
            if (valid) dependAll(std::get<project::QuestSubquest>(configs_.at(key)).bindings);
        }
        if (!valid) return false;
    }
    for (const auto& value : graph.triggers) {
        project::QuestTrigger trigger;
        if (!project::parseQuestTrigger(value, trigger, error) ||
            (trigger.condition && !plan({graph.id, "#" + trigger.id}, *trigger.condition, registry, predicates, error))) return false;
        if (trigger.event) subscriptions_.insert(trigger.event->id);
        dependAll(trigger.bindings);
        triggers_[graph.id].push_back(std::move(trigger));
    }
    for (const auto& event : graph.events)
        if (!eventSchemas_.find(event.id) && !eventSchemas_.add(event, error)) return false;
    return true;
}

bool QuestRuntime::configure(const project::QuestCatalog& catalog, std::string& error,
                             std::optional<std::set<std::string>> assetIds, const project::QuestNodeRegistry& registry,
                             const ConditionRegistry& predicates, const ActionRegistry* actions, const QuestStrategies& strategies) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    if (catalog.size() > project::maxQuestAssets) return fail(error, "Too many quest definitions");
    QuestRuntime candidate;
    if (actions) candidate.actionRegistry_ = *actions;
    candidate.assetIds_ = std::move(assetIds);
    candidate.eventSchemas_ = registry.eventSchemas();
    const auto* ids = candidate.assetIds_ ? &*candidate.assetIds_ : nullptr;
    std::size_t bytes = 0;
    for (const auto& [id, graph] : catalog) {
        std::string fingerprint, encoded;
        if (id != graph.id) return fail(error, "Quest catalog key does not match definition ID: " + id);
        if (!project::validateQuestGraph(graph, error, ids) ||
            !project::validateQuestExtensions(graph, registry, error, ids) ||
            !project::questGraphFingerprint(graph, fingerprint, error) ||
            !project::encodeQuestGraph(graph, encoded, error)) return false;
        bytes += encoded.size();
        if (bytes > project::maxQuestCatalogBytes) return fail(error, "Quest catalog exceeds byte limit");
        candidate.fingerprints_.emplace(id, std::move(fingerprint));
        if (!candidate.compile(graph, registry, predicates, strategies, error)) return false;
    }
    if (!project::validateQuestCatalog(catalog, error)) return false;
    const std::set<FactAddress, FactAddressLess> unique(candidate.guardDependencies_.begin(), candidate.guardDependencies_.end());
    if (unique.size() > WorldFactObserver::maxDependencies) return fail(error, "Quest guard dependency limit exceeded");
    candidate.guardDependencies_.assign(unique.begin(), unique.end());
    candidate.catalog_ = catalog;
    *this = std::move(candidate);
    return true;
}

const QuestInstance* QuestRuntime::find(std::uint64_t id) const noexcept {
    const auto found = instances_.find(id);
    return found == instances_.end() ? nullptr : &found->second;
}

const project::QuestNode* QuestRuntime::activeNode(std::uint64_t id, std::uint32_t token) const noexcept {
    const auto* instance = find(id);
    if (!instance) return nullptr;
    const auto graph = catalog_.find(instance->graphId);
    if (graph == catalog_.end()) return nullptr;
    if (token == 0) return findNode(graph->second, instance->activeNode);
    const auto branch = instance->branches.find(token);
    return branch == instance->branches.end() ? nullptr : findNode(graph->second, branch->second.activeNode);
}

void QuestRuntime::record(const QuestInstance& instance, const QuestToken& token, const std::string& event,
                          const std::string& port, std::uint64_t cause) {
    if (trace_.size() == maxTrace) trace_.pop_front();
    trace_.push_back({tick_, instance.id, token.activeNode, event, port, token.token, cause});
}

void QuestRuntime::record(const std::string& subject, const std::string& event, std::uint64_t cause) {
    if (trace_.size() == maxTrace) trace_.pop_front();
    trace_.push_back({tick_, 0, subject, event, {}, 0, cause});
}

bool QuestRuntime::launch(const std::string& graphId, const QuestBindings& values, std::uint64_t parent, std::uint64_t cause,
                          std::uint64_t& id, std::string& error) {
    const auto graph = catalog_.find(graphId);
    if (graph == catalog_.end()) return fail(error, "Unknown quest definition: " + graphId);
    if (actionGraphs_.count(graphId) && !actionRegistry_) return fail(error, "Quest actions require a bound SDK host");
    if (nextId_ == maxId) return fail(error, "Quest instance limit reached");
    QuestInstance instance;
    if (!createQuestInstance(graph->second, nextId_, values, instance, error, assetIds_ ? &*assetIds_ : nullptr))
        return false;
    if (instances_.size() >= maxInstances) { // the history keeps what matters of it
        const auto oldest = std::find_if(instances_.begin(), instances_.end(), [](const auto& entry) { return terminal(entry.second.status); });
        if (oldest == instances_.end()) return fail(error, "Quest instance limit reached");
        instances_.erase(oldest);
    }
    instance.parentInstance = parent;
    const auto inserted = instances_.emplace(nextId_, std::move(instance));
    id = nextId_++;
    auto& past = history_[graphId];
    ++past.started;
    past.lastTick = tick_;
    record(inserted.first->second, inserted.first->second, "started", {}, cause);
    return true;
}

bool QuestRuntime::start(const std::string& graphId, const QuestBindings& values, std::uint64_t& id, std::string& error) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    return launch(graphId, values, 0, 0, id, error);
}

/// Drop all branches below a token together with their attached subquests.
void QuestRuntime::release(QuestInstance& instance, std::uint32_t parent) {
    std::vector<std::uint32_t> doomed;
    for (const auto& entry : instance.branches) if (entry.second.parent == parent) doomed.push_back(entry.first);
    for (const auto token : doomed) {
        release(instance, token);
        const auto child = instance.branches.at(token).child;
        instance.branches.erase(token);
        if (const auto running = instances_.find(child); running != instances_.end() && !terminal(running->second.status)) {
            running->second.parentInstance = 0;
            finish(running->second, QuestStatus::Cancelled);
        }
    }
}

void QuestRuntime::finish(QuestInstance& instance, QuestStatus status) {
    release(instance, 0);
    const auto child = instance.child, parent = instance.parentInstance;
    QuestToken end;
    end.activeNode = instance.activeNode;
    end.activation = instance.activation;
    static_cast<QuestToken&>(instance) = std::move(end);
    instance.status = status;
    instance.parentInstance = 0;
    record(instance, instance, endName(status));
    auto& past = history_[instance.graphId];
    ++(status == QuestStatus::Completed ? past.completed : status == QuestStatus::Failed ? past.failed : past.cancelled);
    past.lastTick = tick_;
    for (auto job = jobs_.begin(); job != jobs_.end();)
        job = job->second.cancelWithQuest && job->second.instance == instance.id ? jobs_.erase(job) : std::next(job);
    offers_.erase(std::remove_if(offers_.begin(), offers_.end(), [&](const auto& offer) { return offer.instance == instance.id; }), offers_.end());
    if (const auto running = instances_.find(child); running != instances_.end() && !terminal(running->second.status)) {
        running->second.parentInstance = 0;
        finish(running->second, QuestStatus::Cancelled);
    }
    if (const auto waiting = instances_.find(parent); waiting != instances_.end()) {
        if (waiting->second.child == instance.id) waiting->second.childResult = status;
        for (auto& branch : waiting->second.branches) if (branch.second.child == instance.id) branch.second.childResult = status;
    }
    if (listens("engine.quest.finished"))
        publish({"engine.quest.finished", 1, {{"quest", string(instance.graphId)}, {"outcome", string(endName(status))},
                                             {"instance", string(std::to_string(instance.id))}}});
}

bool QuestRuntime::cancel(std::uint64_t id, std::string& error) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    const auto found = instances_.find(id);
    if (found == instances_.end() || terminal(found->second.status)) return fail(error, "Quest is not active");
    finish(found->second, QuestStatus::Cancelled);
    return true;
}

bool QuestRuntime::discard(std::uint64_t id, std::string& error) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    const auto found = instances_.find(id);
    if (found == instances_.end() || !terminal(found->second.status)) return fail(error, "Only terminal quests can be discarded");
    instances_.erase(found);
    return true;
}

const project::QuestNode& QuestRuntime::node(const QuestInstance& instance, const QuestToken& token) const {
    // All graph/instance entry points validate node IDs; the catalog is private.
    return *findNode(catalog_.at(instance.graphId), token.activeNode);
}

template<class T>
const T& QuestRuntime::config(const QuestInstance& instance, const QuestToken& token) const {
    return std::get<T>(configs_.at({instance.graphId, token.activeNode}));
}

bool QuestRuntime::ready(const QuestToken& token) const noexcept {
    if (token.status == QuestStatus::Running) return true;
    return token.status == QuestStatus::Waiting &&
        ((token.waitUntil != 0 && tick_ >= token.waitUntil) || (token.waitTime != 0 && time_ >= token.waitTime) ||
         (token.deadline != 0 && tick_ >= token.deadline) || token.objectiveResult || token.decision || token.event || token.childResult);
}

bool QuestRuntime::ready(const QuestInstance& instance) const noexcept {
    return ready(static_cast<const QuestToken&>(instance)) ||
           std::any_of(instance.branches.begin(), instance.branches.end(), [this](const auto& branch) { return ready(branch.second); });
}

QuestToken* QuestRuntime::tokenAt(QuestInstance& instance, const std::string& at, std::uint64_t activation) {
    const auto same = [&](const QuestToken& token) {
        return token.status == QuestStatus::Waiting && token.activeNode == at && token.activation == activation;
    };
    if (same(instance)) return &instance;
    for (auto& branch : instance.branches) if (same(branch.second)) return &branch.second;
    return nullptr;
}

void QuestRuntime::move(QuestInstance& instance, QuestToken& token, const std::string& port) {
    const auto& graph = catalog_.at(instance.graphId);
    const auto edge = std::find_if(graph.edges.begin(), graph.edges.end(), [&](const auto& candidate) {
        return candidate.from.node == token.activeNode && candidate.from.port == port;
    });
    // The validator guarantees exactly one connection from every required pin.
    record(instance, token, "transition", port);
    QuestToken next;
    next.token = token.token;
    next.parent = token.parent;
    next.activation = token.activation;
    next.activeNode = edge->to.node;
    token = std::move(next);
}

std::optional<Json> QuestRuntime::resolve(const project::QuestValueSource& source, const QuestInstance* instance,
                                          const QuestEvent* event, const Tick& tick) const {
    const auto from = [&](const auto& values) -> std::optional<Json> {
        const auto found = values.find(source.name);
        return found == values.end() ? std::nullopt : std::optional<Json>{found->second};
    };
    switch (source.origin) {
    case project::QuestValueOrigin::Literal: return source.literal;
    case project::QuestValueOrigin::Parameter: return instance ? from(instance->parameters) : std::nullopt;
    case project::QuestValueOrigin::Local: return instance ? from(instance->locals) : std::nullopt;
    case project::QuestValueOrigin::Event: return event ? from(event->payload) : std::nullopt;
    case project::QuestValueOrigin::Fact: {
        const auto result = tick.reader ? tick.reader(source.fact) : FactResult::missing();
        return result.status == FactStatus::Value ? std::optional<Json>{result.value} : std::nullopt;
    }
    }
    return std::nullopt;
}

std::optional<QuestBindings> QuestRuntime::resolveAll(const project::QuestValueSources& sources, const QuestInstance* instance,
                                                      const QuestEvent* event, const Tick& tick) const {
    QuestBindings result;
    for (const auto& [name, source] : sources) {
        auto value = resolve(source, instance, event, tick);
        if (!value) return std::nullopt;
        result.emplace(name, std::move(*value));
    }
    return result;
}

bool QuestRuntime::matches(const project::QuestValueSources& where, const QuestInstance* instance, const QuestEvent& event) const {
    static const Tick noFacts{};
    for (const auto& [name, source] : where) {
        const auto wanted = resolve(source, instance, nullptr, noFacts);
        const auto field = event.payload.find(name);
        if (!wanted || field == event.payload.end() || wanted->type != field->second.type) return false;
        const auto& value = field->second;
        if (value.isBool() ? value.boolean != wanted->boolean : value.isNumber() ? value.number != wanted->number : value.str != wanted->str)
            return false;
    }
    return true;
}

bool QuestRuntime::publish(QuestEvent event) {
    if (events_.size() >= maxEvents) return false;
    event.sequence = nextEvent_++;
    event.tick = tick_;
    events_.push_back(std::move(event));
    return true;
}

bool QuestRuntime::post(QuestEvent event, std::string& error) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    if (!eventSchemas_.validate(event.id, event.version, event.payload, assetIds_ ? &*assetIds_ : nullptr, error)) return false;
    return !listens(event.id) || publish(std::move(event)) || fail(error, "Quest event queue is full");
}

void QuestRuntime::deliver(const QuestEvent& event, const Tick& tick) {
    for (auto& [id, instance] : instances_) {
        (void)id;
        const auto offer = [&, &quest = instance](QuestToken& token) {
            if (token.status != QuestStatus::Waiting || token.event || node(quest, token).kind != "wait-event") return;
            const auto& wait = config<project::QuestWaitEvent>(quest, token);
            if (wait.event.id != event.id || !matches(wait.where, &quest, event)) return;
            token.event = event.payload;
            record(quest, token, "event", event.id, event.sequence);
        };
        offer(instance);
        for (auto& branch : instance.branches) offer(branch.second);
    }
    fireTriggers(&event, tick);
}

void QuestRuntime::fireTriggers(const QuestEvent* event, const Tick& tick) {
    for (const auto& [graphId, triggers] : triggers_) for (const auto& trigger : triggers) {
        if (trigger.event.has_value() != (event != nullptr) || (event && (trigger.event->id != event->id || !matches(trigger.where, nullptr, *event)))) continue;
        auto& state = triggerStates_[{graphId, trigger.id}];
        if (trigger.once && state.fired != 0) continue;
        if (trigger.condition) {
            const bool holds = plans_.at({graphId, "#" + trigger.id}).evaluate(tick.reader, tick.types).truth == ConditionTruth::True;
            if (!holds) { state.armed = true; continue; }
            if (!event && !state.armed) continue; // starts once per change to true, not every tick
        }
        if (state.fired != 0 && tick_ - state.lastTick < trigger.cooldownTicks) continue;
        const auto running = std::count_if(instances_.begin(), instances_.end(), [&quest = graphId](const auto& entry) {
            return entry.second.graphId == quest && !terminal(entry.second.status);
        });
        if (static_cast<std::size_t>(running) >= trigger.maxActive) continue;
        const auto values = resolveAll(trigger.bindings, nullptr, event, tick);
        std::uint64_t id = 0;
        std::string error;
        const auto cause = event ? event->sequence : 0;
        ++lastSteps_;
        if (!values || !launch(graphId, *values, 0, cause, id, error)) {
            record(graphId + "#" + trigger.id, "trigger-rejected", cause);
            continue;
        }
        ++state.fired;
        state.lastTick = tick_;
        state.armed = false;
        record(graphId + "#" + trigger.id, "trigger", cause);
    }
}

void QuestRuntime::runJobs(const Tick& tick) {
    std::vector<std::uint64_t> due;
    for (const auto& [id, job] : jobs_)
        if (job.dueTick ? tick_ >= job.dueTick : time_ >= job.dueTime) due.push_back(id);
    for (const auto id : due) {
        if (lastSteps_ >= stepsPerTick) return; // stays due
        auto& job = jobs_.at(id);
        if (const auto guard = plans_.find({job.quest, job.node + "#"}); guard != plans_.end()) {
            const auto truth = guard->second.evaluate(tick.reader, tick.types).truth;
            if (truth == ConditionTruth::Indeterminate) continue; // e.g. the level is not loaded: wait for it
            if (truth != ConditionTruth::True) {
                record(job.name, truth == ConditionTruth::False ? "job-dropped" : "job-error", id);
                jobs_.erase(id);
                continue;
            }
        }
        ++lastSteps_;
        if (job.event) {
            record(job.name, publish(*job.event) ? "job-event" : "job-error", id);
            jobs_.erase(id);
            continue;
        }
        ActionReceipt receipt;
        std::string error;
        const auto key = "job." + std::to_string(id) + "." + std::to_string(job.attempt);
        const bool dispatched = dispatcher_ && dispatcher_->dispatch(key, *job.action, receipt, error);
        if (dispatched && receipt.result.outcome == ActionOutcome::Rejected && job.retries > 0) {
            --job.retries; // rejected means nothing happened, so a new attempt cannot pay twice
            ++job.attempt;
            job.dueTime = 0;
            job.dueTick = tick_ + job.retryTicks;
            record(job.name, "job-retry", id);
            continue;
        }
        record(job.name, !dispatched || receipt.result.outcome == ActionOutcome::Indeterminate ? "job-error" :
               receipt.result.outcome == ActionOutcome::Applied ? "job-applied" : "job-rejected", id);
        jobs_.erase(id);
    }
}

std::vector<QuestOfferOption> QuestRuntime::options(const QuestInstance& instance, const QuestToken& token,
                                                    const project::QuestChoice& choice, const Tick& tick) const {
    std::vector<QuestOfferOption> result;
    for (const auto& option : choice.options) {
        const auto truth = !option.condition ? ConditionTruth::True :
            plans_.at({instance.graphId, token.activeNode + "#" + option.id}).evaluate(tick.reader, tick.types).truth;
        result.push_back({option.id, option.text, truth == ConditionTruth::True, truth != ConditionTruth::Indeterminate});
    }
    return result;
}

double QuestRuntime::draw() noexcept { // SplitMix64, 53 random bits: the same numbers on every platform
    random_ += 0x9e3779b97f4a7c15ull;
    auto value = random_;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return double((value ^ (value >> 31)) >> 11) / 9007199254740992.0;
}

void QuestRuntime::decideNow(QuestInstance& instance, QuestToken& token, const Tick& tick) {
    const auto& choice = config<project::QuestChoice>(instance, token);
    const auto offered = options(instance, token, choice, tick);
    const auto available = [&](const std::string& id) {
        return std::any_of(offered.begin(), offered.end(), [&](const auto& option) { return option.id == id && option.available; });
    };
    if (token.decision) {
        const auto chosen = *token.decision;
        token.decision.reset();
        if (available(chosen)) { record(instance, token, "decided", chosen); move(instance, token, chosen); return; }
        record(instance, token, "decision-rejected", chosen); // its condition changed since it was offered
    }
    if (token.deadline != 0 && tick_ >= token.deadline) {
        record(instance, token, "decision-timeout", choice.fallback);
        move(instance, token, choice.fallback.empty() ? "timeout" : choice.fallback);
        return;
    }
    token.waitUntil = 0;
    if (std::none_of(offered.begin(), offered.end(), [](const auto& option) { return option.available; })) {
        if (std::any_of(offered.begin(), offered.end(), [](const auto& option) { return !option.settled; })) {
            token.waitUntil = tick_ + 1; // missing is not false: look again
            return;
        }
        move(instance, token, "none");
        return;
    }
    std::optional<std::string> chosen;
    switch (choice.strategy) {
    case project::QuestStrategy::Player: case project::QuestStrategy::External:
        // Only a choice that can lock completely has to look again by itself.
        if (std::all_of(choice.options.begin(), choice.options.end(), [](const auto& option) { return option.condition.has_value(); }))
            token.waitUntil = tick_ + 1;
        return;
    case project::QuestStrategy::First:
        for (const auto& option : offered) if (option.available && !chosen) chosen = option.id;
        break;
    case project::QuestStrategy::Weighted: {
        double total = 0;
        for (const auto& option : choice.options) if (available(option.id)) total += option.weight;
        double rest = draw() * total;
        for (const auto& option : choice.options) if (available(option.id) && (option.weight > 0 || total <= 0)) {
            chosen = option.id; // the last candidate absorbs rounding
            if ((rest -= option.weight) < 0) break;
        }
        break;
    }
    case project::QuestStrategy::Utility: {
        double best = 0;
        for (const auto& option : choice.options) if (available(option.id)) {
            const auto value = resolve(*option.utility, &instance, nullptr, tick);
            if (!value || !value->isNumber() || !std::isfinite(value->number) || (chosen && value->number <= best)) continue;
            best = value->number;
            chosen = option.id;
        }
        break;
    }
    case project::QuestStrategy::Native:
        try { chosen = strategies_.at(choice.native)({instance, offered, tick.reader, tick_}); }
        catch (...) { record(instance, token, "decision-error"); }
        if (chosen && !available(*chosen)) { record(instance, token, "decision-rejected", *chosen); chosen.reset(); }
        break;
    }
    if (chosen) { record(instance, token, "decided", *chosen); move(instance, token, *chosen); }
    else token.waitUntil = tick_ + 1; // nothing readable or still thinking
}

void QuestRuntime::schedule(QuestInstance& instance, QuestToken& token, const Tick& tick) {
    const auto& settings = config<project::QuestSchedule>(instance, token);
    const auto values = resolveAll(settings.event ? settings.event->payload : settings.bindings, &instance, nullptr, tick);
    if (!values || jobs_.size() >= maxJobs || nextJob_ == maxId) {
        record(instance, token, "schedule-error");
        move(instance, token, "error");
        return;
    }
    QuestJob job;
    job.id = nextJob_++;
    job.instance = instance.id;
    job.name = settings.name;
    job.quest = instance.graphId;
    job.node = token.activeNode;
    if (settings.ticks) job.dueTick = tick_ + settings.ticks;
    else job.dueTime = time_ + static_cast<std::uint64_t>(std::llround(settings.seconds * 1e6));
    if (settings.event) job.event = QuestEvent{settings.event->event.id, settings.event->event.version, *values};
    else {
        job.action = settings.action;
        job.action->arguments.insert(values->begin(), values->end());
    }
    job.cancelWithQuest = settings.cancelWithQuest;
    job.retryTicks = settings.retryTicks;
    job.retries = settings.retries;
    record(instance, token, "scheduled", settings.name, job.id);
    jobs_.emplace(job.id, std::move(job));
    move(instance, token, "next");
}

void QuestRuntime::arrive(QuestInstance& instance, QuestToken& token) {
    const auto at = token.activeNode;
    const auto parentId = token.parent;
    auto& parent = parentId ? instance.branches.at(parentId) : static_cast<QuestToken&>(instance);
    const auto& join = config<project::QuestJoin>(instance, token);
    const auto branches = config<project::QuestFork>(instance, parent).branches.size();
    record(instance, token, "arrived");
    instance.branches.erase(token.token);
    if (++parent.arrived < (join.count ? join.count : branches)) return;
    release(instance, parentId); // an earlier join ends the remaining branches
    parent.activeNode = at;
    move(instance, parent, "next");
}

void QuestRuntime::resume(QuestInstance& instance, QuestToken& token, const project::QuestNode& current, const Tick& tick) {
    if (current.kind == "objective") move(instance, token, *token.objectiveResult ? "success" : "failure");
    else if (current.kind == "guard") {
        // Missing facts are not false. Retry next tick, never spin.
        switch (plans_.at({instance.graphId, current.id}).evaluate(tick.reader, tick.types).truth) {
        case ConditionTruth::True: move(instance, token, "true"); break;
        case ConditionTruth::False: move(instance, token, "false"); break;
        case ConditionTruth::Indeterminate:
            token.waitUntil = tick_ + 1;
            record(instance, token, "guard-indeterminate");
            break;
        case ConditionTruth::Error:
            record(instance, token, "guard-error");
            move(instance, token, "error");
            break;
        }
    } else if (current.kind == "wait-event") {
        if (!token.event) { move(instance, token, "timeout"); return; }
        for (const auto& [local, field] : config<project::QuestWaitEvent>(instance, token).store)
            instance.locals.at(local) = token.event->at(field);
        move(instance, token, "event");
    } else if (current.kind == "choice") decideNow(instance, token, tick);
    else if (current.kind == "subquest") move(instance, token, *token.childResult == QuestStatus::Completed ? "success" : "failure");
    else move(instance, token, "next");
}

void QuestRuntime::execute(QuestInstance& instance, QuestToken& token, const Tick& tick) {
    const auto& current = node(instance, token);
    if (token.status == QuestStatus::Waiting) { resume(instance, token, current, tick); return; }
    record(instance, token, "entered");
    const auto wait = [&](const char* event) {
        token.status = QuestStatus::Waiting;
        record(instance, token, event);
    };
    const auto activate = [&](const char* event) {
        // Unique within the instance, and above every earlier visit of any branch.
        auto last = instance.activation;
        for (const auto& branch : instance.branches) last = std::max(last, branch.second.activation);
        token.activation = last + 1;
        wait(event);
    };
    const auto& kind = current.kind;
    if (kind == "start") move(instance, token, "next");
    else if (kind == "branch") {
        const auto local = instance.locals.find(current.variable);
        const auto& value = local == instance.locals.end() ? instance.parameters.at(current.variable) : local->second;
        move(instance, token, value.boolean ? "true" : "false");
    } else if (kind == "guard") {
        token.waitUntil = tick_ + 1;
        wait("guard-waiting");
    } else if (kind == "action") {
        // Tick + scheduler ordinal is unique for each visit, even after a
        // loop or a different instance visits the same node. No retries.
        const auto key = "quest." + std::to_string(instance.id) + "." +
            std::to_string(tick_) + "." + std::to_string(lastSteps_);
        ActionReceipt receipt;
        std::string error;
        auto action = *current.action;
        const auto values = resolveAll(config<project::QuestValueSources>(instance, token), &instance, nullptr, tick);
        if (values) action.arguments.insert(values->begin(), values->end());
        if (!values) { record(instance, token, "action-binding-error"); move(instance, token, "error"); }
        else if (!dispatcher_ || !dispatcher_->dispatch(key, action, receipt, error)) {
            record(instance, token, "action-dispatch-error");
            move(instance, token, "error");
        } else {
            switch (receipt.result.outcome) {
            case ActionOutcome::Applied: record(instance, token, "action-applied"); move(instance, token, "applied"); break;
            case ActionOutcome::Rejected: record(instance, token, "action-rejected"); move(instance, token, "rejected"); break;
            case ActionOutcome::Indeterminate: record(instance, token, "action-indeterminate"); move(instance, token, "error"); break;
            }
        }
    } else if (kind == "wait-ticks") {
        token.waitUntil = tick_ + current.ticks;
        wait("waiting");
    } else if (kind == "wait-time") {
        token.waitTime = time_ + static_cast<std::uint64_t>(std::llround(config<double>(instance, token) * 1e6));
        wait("waiting");
    } else if (kind == "objective") activate("objective");
    else if (kind == "wait-event") {
        const auto& settings = config<project::QuestWaitEvent>(instance, token);
        if (settings.timeoutTicks) token.deadline = tick_ + settings.timeoutTicks;
        wait("event-waiting");
    } else if (kind == "line") {
        const auto& line = config<project::QuestLine>(instance, token);
        if (line.ticks) token.waitUntil = tick_ + line.ticks;
        activate("line");
    } else if (kind == "choice") {
        const auto& choice = config<project::QuestChoice>(instance, token);
        if (choice.timeoutTicks) token.deadline = tick_ + choice.timeoutTicks;
        token.waitUntil = tick_ + 1; // decide on the world of a complete tick
        activate("choice");
    } else if (kind == "assign") {
        const auto& assign = config<project::QuestAssign>(instance, token);
        auto value = resolve(assign.value, &instance, nullptr, tick);
        auto& local = instance.locals.at(assign.local);
        if (value && assign.add && value->isNumber()) value->number += local.number;
        const auto& declarations = catalog_.at(instance.graphId).locals;
        const auto declared = std::find_if(declarations.begin(), declarations.end(), [&](const auto& item) { return item.id == assign.local; });
        const bool valid = value && project::validQuestValue(*value, declared->kind, assetIds_ ? &*assetIds_ : nullptr);
        if (valid) local = std::move(*value);
        else record(instance, token, "assign-error");
        move(instance, token, valid ? "next" : "error");
    } else if (kind == "emit-event") {
        const auto& emit = config<project::QuestEmit>(instance, token);
        auto payload = resolveAll(emit.payload, &instance, nullptr, tick);
        std::string error;
        const bool valid = payload && eventSchemas_.validate(emit.event.id, emit.event.version, *payload, assetIds_ ? &*assetIds_ : nullptr, error) &&
            (!listens(emit.event.id) || publish({emit.event.id, emit.event.version, std::move(*payload)}));
        record(instance, token, valid ? "emitted" : "emit-error", emit.event.id, valid && listens(emit.event.id) ? nextEvent_ - 1 : 0);
        move(instance, token, valid ? "next" : "error");
    } else if (kind == "schedule") schedule(instance, token, tick);
    else if (kind == "unschedule") {
        const auto& name = config<std::string>(instance, token);
        for (auto job = jobs_.begin(); job != jobs_.end();) job = job->second.name == name ? jobs_.erase(job) : std::next(job);
        record(instance, token, "unscheduled", name);
        move(instance, token, "next");
    } else if (kind == "journal") {
        const auto& settings = config<project::QuestJournal>(instance, token);
        auto found = journal_.find(settings.entry);
        if (found == journal_.end() && journal_.size() < maxJournal) found = journal_.emplace(settings.entry, QuestJournalEntry{}).first;
        if (found == journal_.end()) record(instance, token, "journal-full");
        else {
            auto& entry = found->second;
            entry.entry = settings.entry;
            entry.quest = instance.graphId;
            entry.instance = instance.id;
            entry.tick = tick_;
            entry.state = settings.state;
            if (!settings.title.empty()) entry.title = settings.title;
            if (!settings.text.empty()) entry.text = settings.text;
            for (const auto& [name, source] : settings.arguments)
                if (auto value = resolve(source, &instance, nullptr, tick)) entry.arguments[name] = std::move(*value);
            record(instance, token, "journal", settings.entry);
        }
        move(instance, token, "next");
    } else if (kind == "fork") {
        const auto& branches = config<project::QuestFork>(instance, token).branches;
        if (instance.branches.size() + branches.size() > maxTokens) {
            record(instance, token, "token-limit");
            finish(instance, QuestStatus::Failed);
            return;
        }
        token.forked = true;
        token.arrived = 0;
        wait("forked");
        for (const auto& branch : branches) {
            QuestToken child;
            child.token = instance.nextToken++;
            child.parent = token.token;
            child.activeNode = token.activeNode;
            child.activation = token.activation;
            move(instance, instance.branches.emplace(child.token, std::move(child)).first->second, branch);
        }
    } else if (kind == "join") arrive(instance, token);
    else if (kind == "subquest") {
        const auto& settings = config<project::QuestSubquest>(instance, token);
        const auto values = resolveAll(settings.bindings, &instance, nullptr, tick);
        std::uint64_t child = 0;
        std::string error;
        if (!values || !launch(settings.quest, *values, settings.detached ? 0 : instance.id, 0, child, error)) {
            record(instance, token, "subquest-error");
            move(instance, token, "error");
        } else if (settings.detached) move(instance, token, "success");
        else {
            token.child = child;
            wait("subquest");
        }
    } else {
        instance.activeNode = token.activeNode; // a branch ends the whole quest
        finish(instance, kind == "complete" ? QuestStatus::Completed : kind == "fail" ? QuestStatus::Failed : QuestStatus::Cancelled);
    }
}

void QuestRuntime::executeNext(QuestInstance& instance, const Tick& tick) {
    // One token per turn; branches take turns in token order.
    std::vector<QuestToken*> tokens;
    if (ready(static_cast<QuestToken&>(instance))) tokens.push_back(&instance);
    for (auto& branch : instance.branches) if (ready(branch.second)) tokens.push_back(&branch.second);
    const auto next = std::find_if(tokens.begin(), tokens.end(), [&](const auto* token) { return token->token > instance.tokenCursor; });
    auto& token = **(next == tokens.end() ? tokens.begin() : next);
    instance.tokenCursor = token.token;
    execute(instance, token, tick);
}

void QuestRuntime::resetRun() noexcept {
    if (stepping_) return;
    dispatcher_.reset();
    instances_.clear();
    triggerStates_.clear();
    events_.clear();
    jobs_.clear();
    journal_.clear();
    history_.clear();
    offers_.clear();
    trace_.clear();
    tick_ = time_ = cursor_ = 0;
    nextId_ = nextEvent_ = nextJob_ = 1;
    lastSteps_ = 0;
}

bool QuestRuntime::accepts(const QuestObjectiveSignal& signal) const {
    const auto instance = instances_.find(signal.instance);
    if (instance == instances_.end()) return false;
    const auto* token = const_cast<QuestRuntime*>(this)->tokenAt(const_cast<QuestInstance&>(instance->second), signal.node, signal.activation);
    return token && !token->objectiveResult && node(instance->second, *token).kind == "objective";
}

bool QuestRuntime::accepts(const QuestDecision& decision) const {
    const auto instance = instances_.find(decision.instance);
    if (instance == instances_.end()) return false;
    const auto* token = const_cast<QuestRuntime*>(this)->tokenAt(const_cast<QuestInstance&>(instance->second), decision.node, decision.activation);
    if (!token || token->decision) return false;
    const auto& kind = node(instance->second, *token).kind;
    if (kind == "line") return decision.option.empty();
    if (kind != "choice") return false;
    const auto& choice = config<project::QuestChoice>(instance->second, *token);
    return (choice.strategy == project::QuestStrategy::Player || choice.strategy == project::QuestStrategy::External) &&
        std::any_of(choice.options.begin(), choice.options.end(), [&](const auto& option) { return option.id == decision.option; });
}

bool QuestRuntime::decide(const QuestDecision& decision, std::string& error) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    if (!accepts(decision)) return fail(error, "Invalid, duplicate or stale quest decision");
    tokenAt(instances_.at(decision.instance), decision.node, decision.activation)->decision = decision.option;
    return true;
}

void QuestRuntime::refreshOffers(const Tick& tick) {
    offers_.clear();
    for (const auto& [id, instance] : instances_) {
        const auto add = [&, &quest = instance, number = id](const QuestToken& token) {
            if (token.status != QuestStatus::Waiting || token.decision) return;
            const auto& kind = node(quest, token).kind;
            if (kind != "line" && kind != "choice") return;
            QuestOffer offer;
            offer.instance = number;
            offer.activation = token.activation;
            offer.quest = quest.graphId;
            offer.node = token.activeNode;
            offer.deadline = token.deadline;
            const auto show = [&](const auto& settings) {
                offer.speaker = settings.speaker;
                offer.text = settings.text;
                for (const auto& [name, source] : settings.arguments)
                    if (auto value = resolve(source, &quest, nullptr, tick)) offer.arguments.emplace(name, std::move(*value));
            };
            if (kind == "line") {
                const auto& line = config<project::QuestLine>(quest, token);
                show(line);
                offer.audience = "line";
                offer.voice = line.voice;
                offer.animation = line.animation;
            } else {
                const auto& choice = config<project::QuestChoice>(quest, token);
                if (choice.strategy != project::QuestStrategy::Player && choice.strategy != project::QuestStrategy::External) return;
                show(choice);
                offer.audience = choice.strategy == project::QuestStrategy::Player ? "player" : "external";
                offer.options = options(quest, token, choice, tick);
            }
            offers_.push_back(std::move(offer));
        };
        add(instance);
        for (const auto& branch : instance.branches) add(branch.second);
    }
}

FactReader QuestRuntime::questFacts(FactReader next) const {
    return [this, next = std::move(next)](const FactAddress& address) {
        if (address.nameSpace != "quest") return next ? next(address) : FactResult::missing();
        if (address.scope.kind != FactScopeKind::Game || !catalog_.count(address.subject)) return FactResult::missing();
        Json value;
        if (address.query == "active") {
            value.type = Json::Type::Bool;
            value.boolean = std::any_of(instances_.begin(), instances_.end(), [&](const auto& entry) {
                return entry.second.graphId == address.subject && !terminal(entry.second.status);
            });
            return FactResult::known(std::move(value));
        }
        const auto past = history_.find(address.subject);
        const QuestHistory none;
        const auto& count = past == history_.end() ? none : past->second;
        value.type = Json::Type::Number;
        if (address.query == "started") value.number = double(count.started);
        else if (address.query == "completed") value.number = double(count.completed);
        else if (address.query == "failed") value.number = double(count.failed);
        else if (address.query == "cancelled") value.number = double(count.cancelled);
        else return FactResult::missing();
        return FactResult::known(std::move(value));
    };
}

ConditionTypeLookup QuestRuntime::questFactTypes(ConditionTypeLookup next) const {
    return [next = std::move(next)](const FactAddress& address) -> std::optional<project::QuestValueKind> {
        if (address.nameSpace != "quest") return next ? next(address) : std::nullopt;
        return address.query == "active" ? project::QuestValueKind::Boolean : project::QuestValueKind::Integer;
    };
}

bool QuestRuntime::step(const std::vector<QuestObjectiveSignal>& signals, std::string& error,
                        const FactReader& reader, const ConditionTypeLookup& typeLookup, double seconds) {
    error.clear();
    if (stepping_) return fail(error, "Nested quest tick is forbidden");
    if (tick_ >= maxTick || time_ > (maxId >> 1)) return fail(error, "Quest run tick limit reached");
    if (!(seconds >= 0 && seconds <= maxStepSeconds)) return fail(error, "Invalid quest tick duration");
    if (signals.size() > maxInstances) return fail(error, "Too many quest objective signals");
    std::set<std::pair<std::uint64_t, std::uint64_t>> seen;
    for (const auto& signal : signals) {
        if (!accepts(signal) || !seen.emplace(signal.instance, signal.activation).second)
            return fail(error, "Invalid, duplicate or stale quest objective signal");
    }
    // Allocate before changing tick state, and create a fresh ledger after
    // resetRun rather than reusing receipt keys from a previous game.
    if (actionRegistry_ && !dispatcher_)
        dispatcher_ = std::make_unique<ActionDispatcher>(*actionRegistry_, assetIds_.value_or(std::set<std::string>{}), true);
    struct StepScope {
        bool& active;
        explicit StepScope(bool& flag) : active(flag) { active = true; }
        ~StepScope() { active = false; }
    } scope(stepping_);
    ++tick_;
    time_ += static_cast<std::uint64_t>(std::llround(seconds * 1e6));
    lastSteps_ = 0;
    if (catalog_.empty()) return true;
    // Without facts keep the types empty too: conditions then diagnose the missing host.
    const Tick tick{questFacts(reader), questFactTypes(typeLookup)};
    for (const auto& signal : signals)
        tokenAt(instances_.at(signal.instance), signal.node, signal.activation)->objectiveResult = signal.success;
    // Seal this batch: what these events cause is published for the next tick.
    std::vector<QuestEvent> batch;
    while (!events_.empty() && batch.size() < eventsPerTick) {
        batch.push_back(std::move(events_.front()));
        events_.pop_front();
    }
    for (const auto& event : batch) deliver(event, tick);
    fireTriggers(nullptr, tick);
    runJobs(tick);
    // At most one node per instance per turn; scan in circular ID order.
    // The cursor survives budget exhaustion; input-vector order cannot affect
    // scheduling. Sleeping/terminal instances do not consume execution steps.
    while (lastSteps_ < stepsPerTick && !instances_.empty()) {
        auto next = instances_.upper_bound(cursor_);
        if (next == instances_.end()) next = instances_.begin();
        std::size_t searched = 0;
        while (searched < instances_.size() && !ready(next->second)) {
            ++searched; if (++next == instances_.end()) next = instances_.begin();
        }
        if (searched == instances_.size()) break;
        cursor_ = next->first;
        executeNext(next->second, tick);
        ++lastSteps_;
    }
    refreshOffers(tick);
    return true;
}

} // namespace fuhgame::runtime
