#include <fuhgame/runtime/quest_runtime.hpp>
#include <fuhgame/runtime/world_fact_observer.hpp>

#include <algorithm>
#include <initializer_list>
#include <limits>
#include <utility>

namespace fuhgame::runtime {
namespace {
using fuhglgraphics::io::Json;
constexpr auto maxId = std::numeric_limits<std::uint64_t>::max();
constexpr auto maxTick = maxId - project::QuestGraph::maxWaitTicks;

bool fail(std::string& error, const std::string& message) { error = message; return false; }
bool terminal(QuestStatus status) {
    return status == QuestStatus::Completed || status == QuestStatus::Failed || status == QuestStatus::Cancelled;
}
const char* statusName(QuestStatus status) {
    switch (status) {
    case QuestStatus::Running: return "running";
    case QuestStatus::Waiting: return "waiting";
    case QuestStatus::Completed: return "completed";
    case QuestStatus::Failed: return "failed";
    case QuestStatus::Cancelled: return "cancelled";
    }
    return "";
}
bool statusFrom(const Json& value, QuestStatus& status) {
    if (!value.isString()) return false;
    for (auto candidate : {QuestStatus::Running, QuestStatus::Waiting, QuestStatus::Completed,
                           QuestStatus::Failed, QuestStatus::Cancelled})
        if (value.str == statusName(candidate)) { status = candidate; return true; }
    return false;
}
Json object() { Json value; value.type = Json::Type::Object; return value; }
Json array() { Json value; value.type = Json::Type::Array; return value; }
Json string(const std::string& text) { Json value; value.type = Json::Type::String; value.str = text; return value; }
Json number(double n) { Json value; value.type = Json::Type::Number; value.number = n; return value; }
Json boolean(bool b) { Json value; value.type = Json::Type::Bool; value.boolean = b; return value; }
Json decimal(std::uint64_t id) { return string(std::to_string(id)); }
bool readDecimal(const Json& value, std::uint64_t& output) {
    if (!value.isString() || value.str.empty() || value.str.size() > 20 ||
        (value.str.size() > 1 && value.str.front() == '0')) return false;
    std::uint64_t result = 0;
    for (const char digit : value.str) {
        if (digit < '0' || digit > '9') return false;
        const auto n = static_cast<std::uint64_t>(digit - '0');
        if (result > (maxId - n) / 10) return false;
        result = result * 10 + n;
    }
    output = result; return true;
}
bool fields(const Json& value, std::initializer_list<const char*> names) {
    if (!value.isObject() || value.size() != names.size()) return false;
    for (const auto* name : names) if (!value.contains(name)) return false;
    return true;
}
Json bindings(const QuestBindings& values) { Json result = object(); result.obj = values; return result; }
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

bool QuestRuntime::configure(const project::QuestCatalog& catalog, std::string& error,
                             std::optional<std::set<std::string>> assetIds, const project::QuestNodeRegistry& registry,
                             const ConditionRegistry& predicates, const ActionRegistry* actions) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    if (catalog.size() > project::maxQuestAssets) return fail(error, "Too many quest definitions");
    QuestRuntime candidate;
    if (actions) candidate.actionRegistry_ = *actions;
    candidate.assetIds_ = std::move(assetIds);
    const auto* ids = candidate.assetIds_ ? &*candidate.assetIds_ : nullptr;
    std::size_t bytes = 0;
    std::set<FactAddress, FactAddressLess> dependencies;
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
        for (const auto& node : graph.nodes) if (node.action) {
            candidate.actionGraphs_.insert(id);
            if (!actions) continue; // authoring/legacy hosts may load but not start Action quests
            const auto* expected = registry.actionSchemas().find(node.action->id);
            const auto* actual = actions->schemas().find(node.action->id);
            if (!expected || !actual || !actions->find(node.action->id) ||
                expected->version != actual->version || expected->parameters != actual->parameters)
                return fail(error, "Quest action binding mismatch: " + node.action->id);
            // Dispatch always has an explicit asset catalog, even if empty.
            const std::set<std::string> noAssets;
            if (!actions->schemas().validate(*node.action, ids ? *ids : noAssets, error)) return false;
        }
        for (const auto& node : graph.nodes) if (node.condition) {
            project::ConditionDocument document;
            ConditionPlan plan;
            ConditionRegistry resolved;
            if (!project::decodeConditionValue(*node.condition, document, error, registry.conditionSchemas(), ids) ||
                !bindGuardPredicates(document.root, registry.conditionSchemas(), predicates, resolved, error) ||
                !plan.configure(document.root, error, candidate.assetIds_, resolved)) return false;
            dependencies.insert(plan.dependencies().begin(), plan.dependencies().end());
            if (dependencies.size() > WorldFactObserver::maxDependencies)
                return fail(error, "Quest guard dependency limit exceeded");
            candidate.guards_.emplace(std::make_pair(id, node.id), std::move(plan));
        }
    }
    candidate.guardDependencies_.assign(dependencies.begin(), dependencies.end());
    candidate.catalog_ = catalog;
    *this = std::move(candidate);
    return true;
}

const QuestInstance* QuestRuntime::find(std::uint64_t id) const noexcept {
    const auto found = instances_.find(id);
    return found == instances_.end() ? nullptr : &found->second;
}

const project::QuestNode* QuestRuntime::activeNode(std::uint64_t id) const noexcept {
    const auto* instance = find(id);
    if (!instance) return nullptr;
    const auto graph = catalog_.find(instance->graphId);
    if (graph == catalog_.end()) return nullptr;
    const auto found = std::find_if(graph->second.nodes.begin(), graph->second.nodes.end(),
        [&](const auto& candidate) { return candidate.id == instance->activeNode; });
    return found == graph->second.nodes.end() ? nullptr : &*found;
}

void QuestRuntime::record(const QuestInstance& instance, const std::string& event, const std::string& port) {
    if (trace_.size() == maxTrace) trace_.pop_front();
    trace_.push_back({tick_, instance.id, instance.activeNode, event, port});
}

bool QuestRuntime::start(const std::string& graphId, const QuestBindings& values, std::uint64_t& id, std::string& error) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    const auto graph = catalog_.find(graphId);
    if (graph == catalog_.end()) return fail(error, "Unknown quest definition: " + graphId);
    if (actionGraphs_.count(graphId) && !actionRegistry_) return fail(error, "Quest actions require a bound SDK host");
    if (instances_.size() >= maxInstances || nextId_ == maxId) return fail(error, "Quest instance limit reached");
    QuestInstance instance;
    if (!createQuestInstance(graph->second, nextId_, values, instance, error, assetIds_ ? &*assetIds_ : nullptr))
        return false;
    const auto inserted = instances_.emplace(nextId_, std::move(instance));
    id = nextId_++;
    record(inserted.first->second, "started");
    return true;
}

bool QuestRuntime::cancel(std::uint64_t id, std::string& error) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    const auto found = instances_.find(id);
    if (found == instances_.end() || terminal(found->second.status)) return fail(error, "Quest is not active");
    auto& instance = found->second;
    instance.status = QuestStatus::Cancelled;
    instance.waitUntil = 0;
    instance.objectiveResult.reset();
    record(instance, "cancelled");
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

const project::QuestNode& QuestRuntime::node(const QuestInstance& instance) const {
    // All graph/instance entry points validate node IDs; the catalog is private.
    return *findNode(catalog_.at(instance.graphId), instance.activeNode);
}

bool QuestRuntime::ready(const QuestInstance& instance) const noexcept {
    if (instance.status == QuestStatus::Running) return true;
    return instance.status == QuestStatus::Waiting &&
        ((instance.waitUntil != 0 && tick_ >= instance.waitUntil) || instance.objectiveResult.has_value());
}

void QuestRuntime::move(QuestInstance& instance, const std::string& port) {
    const auto& graph = catalog_.at(instance.graphId);
    const auto edge = std::find_if(graph.edges.begin(), graph.edges.end(), [&](const auto& candidate) {
        return candidate.from.node == instance.activeNode && candidate.from.port == port;
    });
    // The validator guarantees exactly one connection from every required pin.
    record(instance, "transition", port);
    instance.activeNode = edge->to.node;
    instance.status = QuestStatus::Running;
    instance.waitUntil = 0;
    instance.objectiveResult.reset();
}

void QuestRuntime::execute(QuestInstance& instance, const FactReader& reader, const ConditionTypeLookup& typeLookup) {
    const auto& current = node(instance);
    if (instance.status == QuestStatus::Waiting) {
        if (current.kind == "objective") move(instance, *instance.objectiveResult ? "success" : "failure");
        else if (current.kind == "guard") {
            // Missing facts are not false. Retry next tick, never spin.
            const auto result = guards_.at({instance.graphId, current.id}).evaluate(reader, typeLookup);
            switch (result.truth) {
            case ConditionTruth::True: move(instance, "true"); break;
            case ConditionTruth::False: move(instance, "false"); break;
            case ConditionTruth::Indeterminate:
                instance.waitUntil = tick_ + 1;
                record(instance, "guard-indeterminate");
                break;
            case ConditionTruth::Error:
                record(instance, "guard-error");
                move(instance, "error");
                break;
            }
        } else move(instance, "next");
        return;
    }
    record(instance, "entered");
    if (current.kind == "start") move(instance, "next");
    else if (current.kind == "branch") {
        const auto local = instance.locals.find(current.variable);
        const auto& value = local == instance.locals.end() ? instance.parameters.at(current.variable) : local->second;
        move(instance, value.boolean ? "true" : "false");
    } else if (current.kind == "guard") {
        instance.status = QuestStatus::Waiting;
        instance.waitUntil = tick_ + 1;
        record(instance, "guard-waiting");
    } else if (current.kind == "action") {
        // Tick + scheduler ordinal is unique for each visit, even after a
        // loop or a different instance visits the same node. No retries.
        const auto key = "quest." + std::to_string(instance.id) + "." +
            std::to_string(tick_) + "." + std::to_string(lastSteps_);
        ActionReceipt receipt;
        std::string error;
        if (!dispatcher_ || !dispatcher_->dispatch(key, *current.action, receipt, error)) {
            record(instance, "action-dispatch-error");
            move(instance, "error");
        } else {
            switch (receipt.result.outcome) {
            case ActionOutcome::Applied: record(instance, "action-applied"); move(instance, "applied"); break;
            case ActionOutcome::Rejected: record(instance, "action-rejected"); move(instance, "rejected"); break;
            case ActionOutcome::Indeterminate: record(instance, "action-indeterminate"); move(instance, "error"); break;
            }
        }
    } else if (current.kind == "wait-ticks") {
        instance.status = QuestStatus::Waiting;
        instance.waitUntil = tick_ + current.ticks;
        record(instance, "waiting");
    } else if (current.kind == "objective") {
        instance.status = QuestStatus::Waiting;
        ++instance.activation; // at most one new objective per instance per run tick
        record(instance, "objective");
    } else {
        instance.status = current.kind == "complete" ? QuestStatus::Completed :
            current.kind == "fail" ? QuestStatus::Failed : QuestStatus::Cancelled;
        record(instance, statusName(instance.status));
    }
}

void QuestRuntime::resetRun() noexcept {
    if (stepping_) return;
    dispatcher_.reset();
    instances_.clear();
    trace_.clear();
    tick_ = cursor_ = 0;
    nextId_ = 1;
    lastSteps_ = 0;
}

bool QuestRuntime::accepts(const QuestObjectiveSignal& signal) const {
    const auto* instance = find(signal.instance);
    return instance && instance->status == QuestStatus::Waiting &&
           node(*instance).kind == "objective" && instance->activeNode == signal.node &&
           instance->activation == signal.activation && !instance->objectiveResult.has_value();
}

bool QuestRuntime::step(const std::vector<QuestObjectiveSignal>& signals, std::string& error,
                        const FactReader& reader, const ConditionTypeLookup& typeLookup) {
    error.clear();
    if (stepping_) return fail(error, "Nested quest tick is forbidden");
    if (tick_ >= maxTick) return fail(error, "Quest run tick limit reached");
    if (signals.size() > maxInstances) return fail(error, "Too many quest objective signals");
    std::set<std::uint64_t> seen;
    for (const auto& signal : signals) {
        if (!accepts(signal) || !seen.insert(signal.instance).second)
            return fail(error, "Invalid, duplicate or stale quest objective signal");
    }
    // Allocate before changing tick state, and create a fresh ledger after
    // resetRun rather than reusing receipt keys from a previous game.
    if (actionRegistry_ && !dispatcher_)
        dispatcher_ = std::make_unique<ActionDispatcher>(*actionRegistry_, assetIds_.value_or(std::set<std::string>{}));
    struct StepScope {
        bool& active;
        explicit StepScope(bool& flag) : active(flag) { active = true; }
        ~StepScope() { active = false; }
    } scope(stepping_);
    ++tick_;
    for (const auto& signal : signals) instances_.at(signal.instance).objectiveResult = signal.success;
    lastSteps_ = 0;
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
        execute(next->second, reader, typeLookup);
        ++lastSteps_;
    }
    return true;
}

Json QuestRuntime::snapshot() const {
    Json result = object(), list = array();
    result.obj["formatVersion"] = number(1);
    result.obj["tick"] = decimal(tick_);
    result.obj["nextId"] = decimal(nextId_);
    result.obj["cursor"] = decimal(cursor_);
    for (const auto& [id, instance] : instances_) {
        Json item = object();
        item.obj["id"] = decimal(id);
        item.obj["graph"] = string(instance.graphId);
        item.obj["revision"] = number(instance.graphRevision);
        item.obj["fingerprint"] = string(instance.graphFingerprint);
        item.obj["node"] = string(instance.activeNode);
        item.obj["status"] = string(statusName(instance.status));
        item.obj["parameters"] = bindings(instance.parameters);
        item.obj["locals"] = bindings(instance.locals);
        item.obj["waitUntil"] = decimal(instance.waitUntil);
        item.obj["activation"] = decimal(instance.activation);
        item.obj["objectiveResult"] = instance.objectiveResult ? boolean(*instance.objectiveResult) : Json{};
        list.arr.push_back(std::move(item));
    }
    result.obj["instances"] = std::move(list);
    return result;
}

bool QuestRuntime::restore(const Json& value, std::string& error) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    if (!actionGraphs_.empty()) return fail(error, "Action quest restore requires receipt persistence (QE-10)");
    std::uint64_t tick = 0, nextId = 0, cursor = 0;
    if (!fields(value, {"formatVersion", "tick", "nextId", "cursor", "instances"}) ||
        !value.at("formatVersion").isNumber() || value.at("formatVersion").number != 1 ||
        !readDecimal(value.at("tick"), tick) || tick > maxTick ||
        !readDecimal(value.at("nextId"), nextId) || nextId == 0 ||
        !readDecimal(value.at("cursor"), cursor) || cursor >= nextId ||
        !value.at("instances").isArray() || value.at("instances").size() > maxInstances)
        return fail(error, "Invalid quest snapshot header");
    std::map<std::uint64_t, QuestInstance> candidate;
    const auto* ids = assetIds_ ? &*assetIds_ : nullptr;
    for (const auto& saved : value.at("instances").arr) {
        std::uint64_t id = 0, waitUntil = 0, activation = 0;
        QuestStatus status;
        if (!fields(saved, {"id", "graph", "revision", "fingerprint", "node", "status", "parameters",
                            "locals", "waitUntil", "activation", "objectiveResult"}) ||
            !readDecimal(saved.at("id"), id) || id == 0 || id >= nextId || candidate.count(id) ||
            !saved.at("graph").isString() || !saved.at("node").isString() ||
            !saved.at("revision").isNumber() || !saved.at("fingerprint").isString() ||
            !statusFrom(saved.at("status"), status) || !saved.at("parameters").isObject() ||
            !saved.at("locals").isObject() || !readDecimal(saved.at("waitUntil"), waitUntil) ||
            !readDecimal(saved.at("activation"), activation) || activation > tick ||
            (!saved.at("objectiveResult").isNull() && !saved.at("objectiveResult").isBool()))
            return fail(error, "Invalid quest snapshot instance");
        const auto graph = catalog_.find(saved.at("graph").str);
        if (graph == catalog_.end() || saved.at("revision").number != graph->second.revision ||
            saved.at("fingerprint").str != fingerprints_.at(graph->first))
            return fail(error, "Quest definition changed or missing: " + saved.at("graph").str);
        const auto* current = findNode(graph->second, saved.at("node").str);
        if (!current) return fail(error, "Unknown quest snapshot node");
        QuestInstance instance;
        if (!createQuestInstance(graph->second, id, saved.at("parameters").obj, instance, error, ids)) return false;
        if (saved.at("parameters").size() != instance.parameters.size() ||
            saved.at("locals").size() != graph->second.locals.size())
            return fail(error, "Incomplete quest snapshot bindings");
        for (const auto& declaration : graph->second.locals) {
            const auto* local = saved.at("locals").find(declaration.id);
            if (!local || !project::validQuestValue(*local, declaration.kind, ids))
                return fail(error, "Invalid quest snapshot local: " + declaration.id);
            instance.locals.at(declaration.id) = *local;
        }
        const bool hasResult = saved.at("objectiveResult").isBool();
        if (status == QuestStatus::Waiting) {
            if (current->kind == "wait-ticks") {
                if (waitUntil == 0 || waitUntil > tick + current->ticks || hasResult)
                    return fail(error, "Invalid quest snapshot tick wait");
            } else if (current->kind == "guard") {
                if (waitUntil == 0 || waitUntil > tick + 1 || hasResult)
                    return fail(error, "Invalid quest snapshot guard wait");
            } else if (current->kind == "objective") {
                if (waitUntil != 0 || activation == 0) return fail(error, "Invalid quest snapshot objective");
            } else return fail(error, "Invalid quest snapshot waiting node");
        } else if (waitUntil != 0 || hasResult ||
                   (status == QuestStatus::Completed && current->kind != "complete") ||
                   (status == QuestStatus::Failed && current->kind != "fail"))
            return fail(error, "Inconsistent quest snapshot status");
        instance.activeNode = current->id;
        instance.status = status;
        instance.waitUntil = waitUntil;
        instance.activation = activation;
        if (hasResult) instance.objectiveResult = saved.at("objectiveResult").boolean;
        candidate.emplace(id, std::move(instance));
    }
    instances_ = std::move(candidate);
    tick_ = tick; nextId_ = nextId; cursor_ = cursor; lastSteps_ = 0; trace_.clear();
    return true;
}

} // namespace fuhgame::runtime
