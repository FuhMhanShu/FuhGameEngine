#include <fuhgame/runtime/quest_runtime.hpp>

#include <algorithm>
#include <initializer_list>
#include <limits>

// Snapshot v2 of the quest runtime: everything that decides the next tick.
namespace fuhgame::runtime {
namespace {
using fuhglgraphics::io::Json;
constexpr auto maxId = std::numeric_limits<std::uint64_t>::max();

bool fail(std::string& error, const std::string& message) { error = message; return false; }
Json object() { Json value; value.type = Json::Type::Object; return value; }
Json array() { Json value; value.type = Json::Type::Array; return value; }
Json string(const std::string& text) { Json value; value.type = Json::Type::String; value.str = text; return value; }
Json number(double n) { Json value; value.type = Json::Type::Number; value.number = n; return value; }
Json boolean(bool b) { Json value; value.type = Json::Type::Bool; value.boolean = b; return value; }
Json decimal(std::uint64_t id) { return string(std::to_string(id)); }
Json values(const std::map<std::string, Json>& map) { Json result = object(); result.obj = map; return result; }

bool terminal(QuestStatus status) { return status != QuestStatus::Running && status != QuestStatus::Waiting; }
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
bool read(const Json& value, QuestStatus& status) {
    if (!value.isString()) return false;
    for (auto candidate : {QuestStatus::Running, QuestStatus::Waiting, QuestStatus::Completed,
                           QuestStatus::Failed, QuestStatus::Cancelled})
        if (value.str == statusName(candidate)) { status = candidate; return true; }
    return false;
}
bool read(const Json& value, std::uint64_t& output) {
    if (!value.isString() || value.str.empty() || value.str.size() > 20 ||
        (value.str.size() > 1 && value.str.front() == '0')) return false;
    std::uint64_t result = 0;
    for (const char digit : value.str) {
        if (digit < '0' || digit > '9') return false;
        const auto n = static_cast<std::uint64_t>(digit - '0');
        if (result > (maxId - n) / 10) return false;
        result = result * 10 + n;
    }
    output = result;
    return true;
}
bool read(const Json& value, std::uint32_t& output) {
    std::uint64_t wide = 0;
    if (!read(value, wide) || wide > std::numeric_limits<std::uint32_t>::max()) return false;
    output = static_cast<std::uint32_t>(wide);
    return true;
}
bool read(const Json& value, bool& output) {
    if (!value.isBool()) return false;
    output = value.boolean;
    return true;
}
bool read(const Json& value, std::string& output) {
    if (!value.isString() || !project::validQuestValue(value, project::QuestValueKind::String)) return false;
    output = value.str;
    return true;
}
bool read(const Json& value, std::map<std::string, Json>& output) {
    if (!value.isObject() || value.size() > 64) return false;
    for (const auto& entry : value.obj)
        if (!entry.second.isBool() && !entry.second.isNumber() && !entry.second.isString()) return false;
    output = value.obj;
    return true;
}
bool fields(const Json& value, std::initializer_list<const char*> names) {
    if (!value.isObject() || value.size() != names.size()) return false;
    for (const auto* name : names) if (!value.contains(name)) return false;
    return true;
}
const project::QuestNode* findNode(const project::QuestGraph& graph, const std::string& id) {
    const auto found = std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const auto& n) { return n.id == id; });
    return found == graph.nodes.end() ? nullptr : &*found;
}

Json tokenJson(const QuestToken& token) {
    Json item = object();
    item.obj = {{"token", decimal(token.token)}, {"parent", decimal(token.parent)}, {"node", string(token.activeNode)},
        {"status", string(statusName(token.status))}, {"waitUntil", decimal(token.waitUntil)},
        {"waitTime", decimal(token.waitTime)}, {"deadline", decimal(token.deadline)}, {"activation", decimal(token.activation)},
        {"objectiveResult", token.objectiveResult ? boolean(*token.objectiveResult) : Json{}},
        {"decision", token.decision ? string(*token.decision) : Json{}}, {"event", token.event ? values(*token.event) : Json{}},
        {"childResult", token.childResult ? string(statusName(*token.childResult)) : Json{}},
        {"child", decimal(token.child)}, {"arrived", decimal(token.arrived)}, {"forked", boolean(token.forked)}};
    return item;
}
Json eventJson(const QuestEvent& event) {
    Json item = object();
    item.obj = {{"id", string(event.id)}, {"version", number(event.version)}, {"payload", values(event.payload)},
                {"sequence", decimal(event.sequence)}, {"tick", decimal(event.tick)}};
    return item;
}
bool read(const Json& value, QuestEvent& event) {
    if (!fields(value, {"id", "version", "payload", "sequence", "tick"}) || !read(value.at("id"), event.id) ||
        !value.at("version").isNumber() || !(value.at("version").number >= 1 && value.at("version").number <= 2147483647.0) ||
        !read(value.at("payload"), event.payload) || !read(value.at("sequence"), event.sequence) ||
        !read(value.at("tick"), event.tick)) return false;
    event.version = static_cast<int>(value.at("version").number);
    return true;
}
} // namespace

Json QuestRuntime::snapshot() const {
    Json result = object(), list = array(), events = array(), jobs = array(), journal = array(), history = object(), triggers = array();
    for (const auto& [id, instance] : instances_) {
        Json item = tokenJson(instance), branches = array();
        item.obj["id"] = decimal(id);
        item.obj["graph"] = string(instance.graphId);
        item.obj["revision"] = number(instance.graphRevision);
        item.obj["fingerprint"] = string(instance.graphFingerprint);
        item.obj["parameters"] = values(instance.parameters);
        item.obj["locals"] = values(instance.locals);
        item.obj["nextToken"] = decimal(instance.nextToken);
        item.obj["tokenCursor"] = decimal(instance.tokenCursor);
        item.obj["parentInstance"] = decimal(instance.parentInstance);
        for (const auto& branch : instance.branches) branches.arr.push_back(tokenJson(branch.second));
        item.obj["branches"] = std::move(branches);
        list.arr.push_back(std::move(item));
    }
    for (const auto& event : events_) events.arr.push_back(eventJson(event));
    for (const auto& [id, job] : jobs_) {
        Json item = object(), action;
        if (job.action) {
            action = object();
            action.obj = {{"id", string(job.action->id)}, {"version", number(job.action->version)}, {"arguments", values(job.action->arguments)}};
        }
        item.obj = {{"id", decimal(id)}, {"instance", decimal(job.instance)}, {"name", string(job.name)}, {"quest", string(job.quest)},
            {"node", string(job.node)}, {"dueTick", decimal(job.dueTick)}, {"dueTime", decimal(job.dueTime)}, {"action", std::move(action)},
            {"event", job.event ? eventJson(*job.event) : Json{}}, {"cancelWithQuest", boolean(job.cancelWithQuest)},
            {"retryTicks", decimal(job.retryTicks)}, {"retries", decimal(job.retries)}, {"attempt", decimal(job.attempt)}};
        jobs.arr.push_back(std::move(item));
    }
    for (const auto& [id, entry] : journal_) {
        Json item = object();
        item.obj = {{"entry", string(id)}, {"quest", string(entry.quest)}, {"title", string(entry.title)}, {"text", string(entry.text)},
            {"state", string(project::questJournalStateName(entry.state))}, {"arguments", values(entry.arguments)},
            {"instance", decimal(entry.instance)}, {"tick", decimal(entry.tick)}};
        journal.arr.push_back(std::move(item));
    }
    for (const auto& [id, past] : history_) {
        Json item = object();
        item.obj = {{"started", decimal(past.started)}, {"completed", decimal(past.completed)}, {"failed", decimal(past.failed)},
                    {"cancelled", decimal(past.cancelled)}, {"lastTick", decimal(past.lastTick)}};
        history.obj[id] = std::move(item);
    }
    for (const auto& [key, state] : triggerStates_) {
        Json item = object();
        item.obj = {{"quest", string(key.first)}, {"trigger", string(key.second)}, {"fired", decimal(state.fired)},
                    {"lastTick", decimal(state.lastTick)}, {"armed", boolean(state.armed)}};
        triggers.arr.push_back(std::move(item));
    }
    result.obj = {{"formatVersion", number(2)}, {"tick", decimal(tick_)}, {"time", decimal(time_)}, {"nextId", decimal(nextId_)},
        {"cursor", decimal(cursor_)}, {"nextEvent", decimal(nextEvent_)}, {"nextJob", decimal(nextJob_)}, {"random", decimal(random_)},
        {"instances", std::move(list)}, {"events", std::move(events)}, {"jobs", std::move(jobs)}, {"journal", std::move(journal)},
        {"history", std::move(history)}, {"triggers", std::move(triggers)}};
    return result;
}

bool QuestRuntime::restoreToken(const Json& saved, const project::QuestGraph& graph, QuestToken& token) const {
    const auto optional = [&](const char* name, auto& output) {
        const auto& value = saved.at(name);
        if (value.isNull()) return true;
        output.emplace();
        return read(value, *output);
    };
    if (!read(saved.at("token"), token.token) || !read(saved.at("parent"), token.parent) || !read(saved.at("node"), token.activeNode) ||
        !read(saved.at("status"), token.status) || !read(saved.at("waitUntil"), token.waitUntil) ||
        !read(saved.at("waitTime"), token.waitTime) || !read(saved.at("deadline"), token.deadline) ||
        !read(saved.at("activation"), token.activation) || !optional("objectiveResult", token.objectiveResult) ||
        !optional("decision", token.decision) || !optional("event", token.event) || !optional("childResult", token.childResult) ||
        !read(saved.at("child"), token.child) || !read(saved.at("arrived"), token.arrived) || !read(saved.at("forked"), token.forked)) return false;
    const auto* current = findNode(graph, token.activeNode);
    if (!current) return false;
    const auto& kind = current->kind;
    const bool waiting = token.status == QuestStatus::Waiting;
    if (!waiting && (token.waitUntil || token.waitTime || token.deadline || token.objectiveResult || token.decision || token.event ||
                     token.childResult || token.child || token.forked || token.arrived)) return false;
    const auto within = [&](std::uint64_t until, std::uint64_t span) { return until != 0 && until - 1 < tick_ + span; };
    if ((token.objectiveResult && kind != "objective") || (token.event && kind != "wait-event") ||
        (token.decision && kind != "line" && kind != "choice") || (token.forked != (waiting && kind == "fork")) ||
        ((token.child || token.childResult) && kind != "subquest") || (token.deadline && kind != "choice" && kind != "wait-event")) return false;
    if (!waiting) return token.status == QuestStatus::Running ||
        (token.token == 0 && (token.status == QuestStatus::Cancelled ||
         (token.status == QuestStatus::Completed && kind == "complete") || (token.status == QuestStatus::Failed && (kind == "fail" || kind == "fork"))));
    if (kind == "wait-ticks") return within(token.waitUntil, current->ticks);
    if (kind == "guard") return within(token.waitUntil, 1);
    if (kind == "wait-time") return token.waitTime != 0;
    if (kind == "objective") return token.activation != 0 && token.waitUntil == 0;
    if (kind == "line" || kind == "choice") return token.activation != 0;
    if (kind == "wait-event") return token.waitUntil == 0;
    if (kind == "subquest") return token.child != 0;
    return kind == "fork";
}

bool QuestRuntime::restoreInstance(const Json& saved, QuestRuntime& into, std::string& error, std::vector<std::string>* report) const {
    QuestInstance instance;
    std::uint64_t id = 0;
    if (!fields(saved, {"id", "graph", "revision", "fingerprint", "parameters", "locals", "nextToken", "tokenCursor", "parentInstance",
                        "branches", "token", "parent", "node", "status", "waitUntil", "waitTime", "deadline", "activation",
                        "objectiveResult", "decision", "event", "childResult", "child", "arrived", "forked"}) ||
        !read(saved.at("id"), id) || id == 0 || id >= into.nextId_ || into.instances_.count(id) || !saved.at("graph").isString() ||
        !saved.at("revision").isNumber() || !saved.at("fingerprint").isString() || !saved.at("parameters").isObject() ||
        !saved.at("locals").isObject() || !saved.at("branches").isArray() || saved.at("branches").size() > maxTokens)
        return fail(error, "Invalid quest snapshot instance");
    const auto& name = saved.at("graph").str;
    const auto dropped = [&](const char* reason) {
        if (!report) return false;
        report->push_back("Quest " + name + " cannot go on: " + reason);
        ++into.history_[name].cancelled;
        return true;
    };
    const auto graph = catalog_.find(name);
    if (graph == catalog_.end()) return dropped("it no longer exists") || fail(error, "Quest definition changed or missing: " + name);
    const bool same = saved.at("revision").number == graph->second.revision && saved.at("fingerprint").str == fingerprints_.at(name);
    if (!same && !report) return fail(error, "Quest definition changed or missing: " + name);
    const auto* ids = assetIds_ ? &*assetIds_ : nullptr;
    auto parameters = saved.at("parameters").obj;
    if (!same) for (auto entry = parameters.begin(); entry != parameters.end();) {
        const auto& declared = graph->second.parameters;
        const auto found = std::find_if(declared.begin(), declared.end(), [&](const auto& item) { return item.id == entry->first; });
        entry = found != declared.end() && project::validQuestValue(entry->second, found->kind, ids) ? std::next(entry) : parameters.erase(entry);
    }
    if (!createQuestInstance(graph->second, id, parameters, instance, error, ids))
        return !same && dropped("a parameter is missing");
    if (same && (saved.at("parameters").size() != instance.parameters.size() || saved.at("locals").size() != graph->second.locals.size()))
        return fail(error, "Incomplete quest snapshot bindings");
    for (const auto& declaration : graph->second.locals) {
        const auto* local = saved.at("locals").find(declaration.id);
        if (local && project::validQuestValue(*local, declaration.kind, ids)) instance.locals.at(declaration.id) = *local;
        else if (same) return fail(error, "Invalid quest snapshot local: " + declaration.id);
    }
    if (!into.restoreToken(saved, graph->second, instance) || instance.token != 0 || instance.parent != 0 ||
        !read(saved.at("nextToken"), instance.nextToken) || instance.nextToken == 0 ||
        !read(saved.at("tokenCursor"), instance.tokenCursor) || !read(saved.at("parentInstance"), instance.parentInstance) ||
        instance.parentInstance >= into.nextId_)
        return (!same && dropped("its current step has changed")) || fail(error, "Invalid quest snapshot step: " + name);
    for (const auto& item : saved.at("branches").arr) {
        QuestToken branch;
        if (!fields(item, {"token", "parent", "node", "status", "waitUntil", "waitTime", "deadline", "activation", "objectiveResult",
                           "decision", "event", "childResult", "child", "arrived", "forked"}) ||
            !into.restoreToken(item, graph->second, branch) || branch.token == 0 || branch.token >= instance.nextToken ||
            !instance.branches.emplace(branch.token, branch).second)
            return (!same && dropped("a parallel branch has changed")) || fail(error, "Invalid quest snapshot branch: " + name);
    }
    for (const auto& entry : instance.branches) {
        const auto parent = entry.second.parent ? instance.branches.find(entry.second.parent) : instance.branches.end();
        const QuestToken* above = entry.second.parent ? (parent == instance.branches.end() ? nullptr : &parent->second) : &instance;
        if (!above || !above->forked || above->token >= entry.first) return fail(error, "Invalid quest snapshot branch: " + name);
    }
    const auto complete = [&](const QuestToken& token) { // a fork waits for at least one running branch
        return !token.forked || std::any_of(instance.branches.begin(), instance.branches.end(), [&](const auto& entry) { return entry.second.parent == token.token; });
    };
    if (!complete(instance) || !std::all_of(instance.branches.begin(), instance.branches.end(), [&](const auto& entry) { return complete(entry.second); }))
        return fail(error, "Invalid quest snapshot branch: " + name);
    if (!same && !terminal(instance.status)) report->push_back("Quest " + name + " goes on in its new version");
    into.instances_.emplace(id, std::move(instance));
    return true;
}

bool QuestRuntime::restoreRun(const Json& value, QuestRuntime& into, std::string& error, std::vector<std::string>* report) const {
    if (!fields(value, {"formatVersion", "tick", "time", "nextId", "cursor", "nextEvent", "nextJob", "random", "instances", "events",
                        "jobs", "journal", "history", "triggers"}) ||
        !value.at("formatVersion").isNumber() || value.at("formatVersion").number != 2 ||
        !read(value.at("tick"), into.tick_) || into.tick_ > maxId - project::QuestGraph::maxWaitTicks || !read(value.at("time"), into.time_) ||
        !read(value.at("nextId"), into.nextId_) || into.nextId_ == 0 || !read(value.at("cursor"), into.cursor_) || into.cursor_ >= into.nextId_ ||
        !read(value.at("nextEvent"), into.nextEvent_) || !read(value.at("nextJob"), into.nextJob_) || !read(value.at("random"), into.random_) ||
        !value.at("instances").isArray() || value.at("instances").size() > maxInstances ||
        !value.at("events").isArray() || value.at("events").size() > maxEvents || !value.at("jobs").isArray() || value.at("jobs").size() > maxJobs ||
        !value.at("journal").isArray() || value.at("journal").size() > maxJournal || !value.at("history").isObject() ||
        value.at("history").size() > 4096 || !value.at("triggers").isArray() || value.at("triggers").size() > 4096)
        return fail(error, "Invalid quest snapshot header");
    for (const auto& [id, item] : value.at("history").obj) {
        QuestHistory past;
        if (!fields(item, {"started", "completed", "failed", "cancelled", "lastTick"}) || !read(item.at("started"), past.started) ||
            !read(item.at("completed"), past.completed) || !read(item.at("failed"), past.failed) ||
            !read(item.at("cancelled"), past.cancelled) || !read(item.at("lastTick"), past.lastTick))
            return fail(error, "Invalid quest snapshot history");
        into.history_[id] = past;
    }
    for (const auto& saved : value.at("instances").arr) if (!restoreInstance(saved, into, error, report)) return false;
    // Links between quests: a parent and its attached child name each other.
    const auto linked = [&](const QuestInstance& parent, const QuestToken& token) {
        if (!token.child || token.childResult) return true;
        const auto child = into.instances_.find(token.child);
        return child != into.instances_.end() && !terminal(child->second.status) && child->second.parentInstance == parent.id;
    };
    for (auto& [id, instance] : into.instances_) {
        (void)id;
        const auto repair = [&, &parent = instance](QuestToken& token) {
            if (linked(parent, token)) return true;
            if (!report) return false;
            token.childResult = QuestStatus::Cancelled; // its subquest was given up above
            return true;
        };
        if (!repair(instance)) return fail(error, "Invalid quest snapshot subquest");
        for (auto& branch : instance.branches) if (!repair(branch.second)) return fail(error, "Invalid quest snapshot subquest");
        if (instance.parentInstance && !into.instances_.count(instance.parentInstance)) {
            if (!report) return fail(error, "Invalid quest snapshot subquest");
            instance.parentInstance = 0;
        }
    }
    const auto* ids = assetIds_ ? &*assetIds_ : nullptr;
    std::uint64_t sequence = 0;
    for (const auto& item : value.at("events").arr) {
        QuestEvent event;
        if (!read(item, event) || event.sequence <= sequence || event.sequence >= into.nextEvent_) return fail(error, "Invalid quest snapshot event");
        sequence = event.sequence;
        if (eventSchemas_.validate(event.id, event.version, event.payload, ids, error)) into.events_.push_back(std::move(event));
        else if (!report) return false;
    }
    for (const auto& item : value.at("jobs").arr) {
        QuestJob job;
        if (!fields(item, {"id", "instance", "name", "quest", "node", "dueTick", "dueTime", "action", "event", "cancelWithQuest",
                           "retryTicks", "retries", "attempt"}) ||
            !read(item.at("id"), job.id) || job.id == 0 || job.id >= into.nextJob_ || !read(item.at("instance"), job.instance) ||
            !read(item.at("name"), job.name) || !read(item.at("quest"), job.quest) || !read(item.at("node"), job.node) ||
            !read(item.at("dueTick"), job.dueTick) || !read(item.at("dueTime"), job.dueTime) || (job.dueTick != 0) == (job.dueTime != 0) ||
            !read(item.at("cancelWithQuest"), job.cancelWithQuest) || !read(item.at("retryTicks"), job.retryTicks) ||
            !read(item.at("retries"), job.retries) || !read(item.at("attempt"), job.attempt) ||
            item.at("action").isNull() == item.at("event").isNull()) return fail(error, "Invalid quest snapshot job");
        const auto graph = catalog_.find(job.quest);
        const auto* origin = graph == catalog_.end() ? nullptr : findNode(graph->second, job.node);
        bool valid = origin && origin->kind == "schedule";
        if (!item.at("event").isNull()) {
            QuestEvent event;
            if (!read(item.at("event"), event)) return fail(error, "Invalid quest snapshot job");
            valid = valid && eventSchemas_.validate(event.id, event.version, event.payload, ids, error);
            job.event = std::move(event);
        } else {
            project::ActionInvocation action;
            if (!project::decodeActionInvocation(item.at("action"), action, error)) return fail(error, "Invalid quest snapshot job");
            const std::set<std::string> noAssets;
            valid = valid && actionRegistry_ && actionRegistry_->schemas().validate(action, ids ? *ids : noAssets, error);
            job.action = std::move(action);
        }
        if (!valid) {
            if (!report) return fail(error, "Quest job no longer fits: " + job.name);
            report->push_back("Delayed consequence " + job.name + " no longer exists");
            continue;
        }
        const auto id = job.id;
        if (!into.jobs_.emplace(id, std::move(job)).second) return fail(error, "Invalid quest snapshot job");
    }
    for (const auto& item : value.at("journal").arr) {
        QuestJournalEntry entry;
        std::string state;
        if (!fields(item, {"entry", "quest", "title", "text", "state", "arguments", "instance", "tick"}) ||
            !read(item.at("entry"), entry.entry) || !read(item.at("quest"), entry.quest) || !read(item.at("title"), entry.title) ||
            !read(item.at("text"), entry.text) || !read(item.at("state"), state) || !read(item.at("arguments"), entry.arguments) ||
            !read(item.at("instance"), entry.instance) || !read(item.at("tick"), entry.tick)) return fail(error, "Invalid quest snapshot journal");
        bool known = false;
        for (auto option : {project::QuestJournalState::Active, project::QuestJournalState::Done, project::QuestJournalState::Failed,
                            project::QuestJournalState::Hidden})
            if (state == project::questJournalStateName(option)) { entry.state = option; known = true; }
        const auto id = entry.entry;
        if (!known || !into.journal_.emplace(id, std::move(entry)).second) return fail(error, "Invalid quest snapshot journal");
    }
    for (const auto& item : value.at("triggers").arr) {
        TriggerState state;
        std::string quest, trigger;
        if (!fields(item, {"quest", "trigger", "fired", "lastTick", "armed"}) || !read(item.at("quest"), quest) ||
            !read(item.at("trigger"), trigger) || !read(item.at("fired"), state.fired) || !read(item.at("lastTick"), state.lastTick) ||
            state.lastTick > into.tick_ || !read(item.at("armed"), state.armed) ||
            !into.triggerStates_.emplace(NodeKey{quest, trigger}, state).second) return fail(error, "Invalid quest snapshot trigger");
    }
    return true;
}

bool QuestRuntime::restore(const Json& value, std::string& error, std::vector<std::string>* report) {
    error.clear();
    if (stepping_) return fail(error, "Quest runtime is executing");
    QuestRuntime candidate; // only run state; the compiled definitions stay here
    std::vector<std::string> notes;
    if (!restoreRun(value, candidate, error, report ? &notes : nullptr)) return false;
    if (!actionRegistry_ && !actionGraphs_.empty())
        for (const auto& [id, instance] : candidate.instances_) {
            (void)id;
            if (!terminal(instance.status) && actionGraphs_.count(instance.graphId)) return fail(error, "Quest actions require a bound SDK host");
        }
    resetRun();
    instances_ = std::move(candidate.instances_);
    triggerStates_ = std::move(candidate.triggerStates_);
    events_ = std::move(candidate.events_);
    jobs_ = std::move(candidate.jobs_);
    journal_ = std::move(candidate.journal_);
    history_ = std::move(candidate.history_);
    tick_ = candidate.tick_;
    time_ = candidate.time_;
    nextId_ = candidate.nextId_;
    cursor_ = candidate.cursor_;
    nextEvent_ = candidate.nextEvent_;
    nextJob_ = candidate.nextJob_;
    random_ = candidate.random_;
    refreshOffers({questFacts({}), questFactTypes({})});
    if (report) *report = std::move(notes);
    error.clear();
    return true;
}

} // namespace fuhgame::runtime
