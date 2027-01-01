#include <fuhgame/project/quest_config.hpp>
#include <fuhgame/project/condition.hpp>
#include <fuhgame/project/quest_graph.hpp>
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>

namespace fuhgame::project {
namespace {
using namespace detail;
using Names = std::initializer_list<const char*>;

bool shape(const Json& value, Names required, Names optional) {
    if (!value.isObject()) return false;
    for (const auto* name : required) if (!value.contains(name)) return false;
    for (const auto& [name, child] : value.obj) {
        (void)child;
        const auto same = [&key = name](const char* other) { return key == other; };
        if (std::none_of(required.begin(), required.end(), same) &&
            std::none_of(optional.begin(), optional.end(), same)) return false;
    }
    return true;
}

bool id(const Json& value, std::string& output) {
    if (!value.isString() || !validId(value.str)) return false;
    output = value.str;
    return true;
}

bool text(const Json& value, std::string& output) {
    if (!value.isString() || (!value.str.empty() && !validText(value.str, 4096))) return false;
    output = value.str;
    return true;
}

template<class Number>
bool whole(const Json& value, double low, double high, Number& output) {
    if (!value.isNumber() || !std::isfinite(value.number) || value.number < low || value.number > high ||
        std::trunc(value.number) != value.number) return false;
    output = static_cast<Number>(value.number);
    return true;
}

bool ticks(const Json& value, std::uint32_t& output) { return whole(value, 1, QuestGraph::maxWaitTicks, output); }

bool boolean(const Json& value, bool& output) {
    if (!value.isBool()) return false;
    output = value.boolean;
    return true;
}

bool seconds(const Json& value, double& output) {
    if (!value.isNumber() || !std::isfinite(value.number) || value.number <= 0 ||
        value.number > QuestConfigLimits::maxSeconds) return false;
    output = value.number;
    return true;
}

bool eventReference(const Json& value, QuestEventReference& output) {
    return shape(value, {"id", "version"}, {}) && id(value.at("id"), output.id) &&
           whole(value.at("version"), 1, 2147483647.0, output.version);
}

bool idMap(const Json& value, std::map<std::string, std::string>& output) {
    if (!value.isObject() || value.size() > QuestConfigLimits::maxSources) return false;
    for (const auto& [name, child] : value.obj) {
        std::string target;
        if (!validId(name) || !id(child, target)) return false;
        output.emplace(name, std::move(target));
    }
    return true;
}

bool condition(const Json& value, std::optional<Json>& output, std::string& error) {
    ConditionDocument document;
    if (!decodeConditionStructure(value, document, error, nullptr)) return false;
    output = value;
    return true;
}

bool sources(const Json& value, const char* name, QuestValueSources& output, std::string& error) {
    const auto* found = value.find(name);
    return !found || parseQuestSources(*found, output, error);
}

/// Publish only a completely valid candidate.
template<class T>
bool publish(bool valid, T& candidate, T& output, std::string& error, const char* message) {
    if (!valid) return fail(error, message);
    output = std::move(candidate);
    error.clear();
    return true;
}
} // namespace

bool parseQuestSource(const Json& value, QuestValueSource& output, std::string& error) {
    QuestValueSource candidate;
    bool valid = value.isObject() && value.size() == 1;
    if (valid) {
        const auto& [kind, content] = *value.obj.begin();
        if (kind == "literal") {
            candidate.literal = content;
            valid = (content.isBool() || content.isNumber() || content.isString()) &&
                validQuestValue(content, content.isBool() ? QuestValueKind::Boolean :
                    content.isNumber() ? QuestValueKind::Number : QuestValueKind::String);
        } else if (kind == "fact") {
            candidate.origin = QuestValueOrigin::Fact;
            valid = decodeFactAddress(content, candidate.fact);
        } else {
            candidate.origin = kind == "parameter" ? QuestValueOrigin::Parameter :
                kind == "local" ? QuestValueOrigin::Local : QuestValueOrigin::Event;
            valid = (kind == "parameter" || kind == "local" || kind == "event") && id(content, candidate.name);
        }
    }
    return publish(valid, candidate, output, error, "Invalid quest value source");
}

bool parseQuestSources(const Json& value, QuestValueSources& output, std::string& error) {
    if (!value.isObject() || value.size() > QuestConfigLimits::maxSources)
        return fail(error, "Quest value sources must be a bounded object");
    QuestValueSources candidate;
    for (const auto& [name, child] : value.obj) {
        QuestValueSource source;
        if (!validId(name)) return fail(error, "Invalid quest value name: " + name);
        if (!parseQuestSource(child, source, error)) return fail(error, error + ": " + name);
        candidate.emplace(name, std::move(source));
    }
    output = std::move(candidate);
    error.clear();
    return true;
}

bool parseQuestConfig(const Json& value, QuestAssign& output, std::string& error) {
    QuestAssign candidate;
    if (!shape(value, {"local", "value"}, {"add"}) || !id(value.at("local"), candidate.local) ||
        (value.contains("add") && !boolean(value.at("add"), candidate.add)))
        return fail(error, "Invalid quest assign settings");
    return parseQuestSource(value.at("value"), candidate.value, error) &&
           publish(true, candidate, output, error, "");
}

bool parseQuestConfig(const Json& value, QuestWaitEvent& output, std::string& error) {
    QuestWaitEvent candidate;
    if (!shape(value, {"event"}, {"where", "store", "timeoutTicks"}) ||
        !eventReference(value.at("event"), candidate.event) ||
        (value.contains("store") && !idMap(value.at("store"), candidate.store)) ||
        (value.contains("timeoutTicks") && !ticks(value.at("timeoutTicks"), candidate.timeoutTicks)))
        return fail(error, "Invalid quest wait-event settings");
    return sources(value, "where", candidate.where, error) && publish(true, candidate, output, error, "");
}

bool parseQuestConfig(const Json& value, QuestEmit& output, std::string& error) {
    QuestEmit candidate;
    if (!shape(value, {"event"}, {"payload"}) || !eventReference(value.at("event"), candidate.event))
        return fail(error, "Invalid quest event settings");
    return sources(value, "payload", candidate.payload, error) && publish(true, candidate, output, error, "");
}

bool parseQuestConfig(const Json& value, QuestSchedule& output, std::string& error) {
    QuestSchedule candidate;
    if (!shape(value, {"name"}, {"ticks", "seconds", "action", "bindings", "emit", "condition", "cancelWithQuest",
                                 "retryTicks", "retries"}) ||
        !id(value.at("name"), candidate.name) || value.contains("ticks") == value.contains("seconds") ||
        value.contains("action") == value.contains("emit") ||
        value.contains("retryTicks") != value.contains("retries") ||
        (value.contains("retries") && !value.contains("action")) ||
        (value.contains("bindings") && !value.contains("action")) ||
        (value.contains("ticks") && !ticks(value.at("ticks"), candidate.ticks)) ||
        (value.contains("seconds") && !seconds(value.at("seconds"), candidate.seconds)) ||
        (value.contains("cancelWithQuest") && !boolean(value.at("cancelWithQuest"), candidate.cancelWithQuest)) ||
        (value.contains("retryTicks") && !ticks(value.at("retryTicks"), candidate.retryTicks)) ||
        (value.contains("retries") && !whole(value.at("retries"), 1, 1000, candidate.retries)))
        return fail(error, "Invalid quest schedule settings");
    if (value.contains("condition") && !condition(value.at("condition"), candidate.condition, error)) return false;
    if (value.contains("action")) {
        ActionInvocation action;
        if (!decodeActionInvocation(value.at("action"), action, error) ||
            !sources(value, "bindings", candidate.bindings, error)) return false;
        candidate.action = std::move(action);
    } else {
        QuestEmit event;
        if (!parseQuestConfig(value.at("emit"), event, error)) return false;
        candidate.event = std::move(event);
    }
    return publish(true, candidate, output, error, "");
}

bool parseQuestConfig(const Json& value, QuestLine& output, std::string& error) {
    QuestLine candidate;
    if (!shape(value, {"text"}, {"speaker", "voice", "animation", "arguments", "ticks"}) ||
        !text(value.at("text"), candidate.text) || candidate.text.empty() ||
        (value.contains("speaker") && !id(value.at("speaker"), candidate.speaker)) ||
        (value.contains("voice") && !id(value.at("voice"), candidate.voice)) ||
        (value.contains("animation") && !id(value.at("animation"), candidate.animation)) ||
        (value.contains("ticks") && !ticks(value.at("ticks"), candidate.ticks)))
        return fail(error, "Invalid quest line settings");
    return sources(value, "arguments", candidate.arguments, error) && publish(true, candidate, output, error, "");
}

bool parseQuestConfig(const Json& value, QuestChoice& output, std::string& error) {
    QuestChoice candidate;
    static const std::pair<const char*, QuestStrategy> strategies[] = {
        {"player", QuestStrategy::Player}, {"external", QuestStrategy::External}, {"first", QuestStrategy::First},
        {"weighted", QuestStrategy::Weighted}, {"utility", QuestStrategy::Utility}};
    std::string strategy;
    if (!shape(value, {"strategy", "options"}, {"speaker", "text", "arguments", "timeoutTicks", "fallback"}) ||
        !id(value.at("strategy"), strategy) || !value.at("options").isArray() || value.at("options").arr.empty() ||
        value.at("options").size() > QuestConfigLimits::maxOptions ||
        (value.contains("speaker") && !id(value.at("speaker"), candidate.speaker)) ||
        (value.contains("text") && !text(value.at("text"), candidate.text)) ||
        (value.contains("timeoutTicks") && !ticks(value.at("timeoutTicks"), candidate.timeoutTicks)) ||
        (value.contains("fallback") && (!value.contains("timeoutTicks") || !id(value.at("fallback"), candidate.fallback))))
        return fail(error, "Invalid quest choice settings");
    const auto named = std::find_if(std::begin(strategies), std::end(strategies),
                                    [&](const auto& entry) { return strategy == entry.first; });
    if (named != std::end(strategies)) candidate.strategy = named->second;
    else if (strategy.compare(0, 7, "native.") == 0) {
        candidate.strategy = QuestStrategy::Native;
        candidate.native = strategy;
    } else return fail(error, "Unknown quest decision strategy: " + strategy);
    double total = 0;
    for (const auto& item : value.at("options").arr) {
        QuestOption option;
        if (!shape(item, {"id"}, {"text", "condition", "weight", "utility"}) || !id(item.at("id"), option.id) ||
            option.id == "timeout" || option.id == "none" ||
            std::any_of(candidate.options.begin(), candidate.options.end(), [&](const auto& other) { return other.id == option.id; }) ||
            (item.contains("text") && !text(item.at("text"), option.text)) ||
            item.contains("utility") != (candidate.strategy == QuestStrategy::Utility))
            return fail(error, "Invalid, duplicate or incomplete quest option");
        if (const auto* weight = item.find("weight")) {
            if (candidate.strategy != QuestStrategy::Weighted || !weight->isNumber() || !std::isfinite(weight->number) ||
                weight->number < 0 || weight->number > 1e6) return fail(error, "Invalid quest option weight: " + option.id);
            option.weight = weight->number;
        }
        total += option.weight;
        if (item.contains("condition") && !condition(item.at("condition"), option.condition, error)) return false;
        if (item.contains("utility")) {
            QuestValueSource source;
            if (!parseQuestSource(item.at("utility"), source, error)) return false;
            option.utility = std::move(source);
        }
        candidate.options.push_back(std::move(option));
    }
    if (total <= 0) return fail(error, "Quest choice has no positive weight");
    if (!candidate.fallback.empty() &&
        std::none_of(candidate.options.begin(), candidate.options.end(), [&](const auto& option) { return option.id == candidate.fallback; }))
        return fail(error, "Unknown quest choice fallback: " + candidate.fallback);
    return sources(value, "arguments", candidate.arguments, error) && publish(true, candidate, output, error, "");
}

const char* questJournalStateName(QuestJournalState state) noexcept {
    switch (state) {
    case QuestJournalState::Active: return "active";
    case QuestJournalState::Done: return "done";
    case QuestJournalState::Failed: return "failed";
    case QuestJournalState::Hidden: return "hidden";
    }
    return "";
}

bool parseQuestConfig(const Json& value, QuestJournal& output, std::string& error) {
    QuestJournal candidate;
    std::string state;
    if (!shape(value, {"entry", "state"}, {"title", "text", "arguments"}) || !id(value.at("entry"), candidate.entry) ||
        !id(value.at("state"), state) || (value.contains("title") && !text(value.at("title"), candidate.title)) ||
        (value.contains("text") && !text(value.at("text"), candidate.text)))
        return fail(error, "Invalid quest journal settings");
    bool known = false;
    for (auto option : {QuestJournalState::Active, QuestJournalState::Done, QuestJournalState::Failed, QuestJournalState::Hidden})
        if (state == questJournalStateName(option)) { candidate.state = option; known = true; }
    if (!known) return fail(error, "Unknown quest journal state: " + state);
    return sources(value, "arguments", candidate.arguments, error) && publish(true, candidate, output, error, "");
}

bool parseQuestConfig(const Json& value, QuestFork& output, std::string& error) {
    QuestFork candidate;
    bool valid = shape(value, {"branches"}, {}) && value.at("branches").isArray() && value.at("branches").size() >= 2 &&
                 value.at("branches").size() <= QuestConfigLimits::maxBranches;
    if (valid) for (const auto& item : value.at("branches").arr) {
        std::string branch;
        valid = valid && id(item, branch) &&
                std::find(candidate.branches.begin(), candidate.branches.end(), branch) == candidate.branches.end();
        candidate.branches.push_back(std::move(branch));
    }
    return publish(valid, candidate, output, error, "A quest fork needs 2 to 16 distinct branches");
}

bool parseQuestConfig(const Json& value, QuestJoin& output, std::string& error) {
    QuestJoin candidate;
    const bool valid = shape(value, {"fork"}, {"count"}) && id(value.at("fork"), candidate.fork) &&
        (!value.contains("count") || whole(value.at("count"), 1, double(QuestConfigLimits::maxBranches), candidate.count));
    return publish(valid, candidate, output, error, "Invalid quest join settings");
}

bool parseQuestConfig(const Json& value, QuestSubquest& output, std::string& error) {
    QuestSubquest candidate;
    if (!shape(value, {"quest"}, {"bindings", "detached"}) || !id(value.at("quest"), candidate.quest) ||
        (value.contains("detached") && !boolean(value.at("detached"), candidate.detached)))
        return fail(error, "Invalid quest subquest settings");
    return sources(value, "bindings", candidate.bindings, error) && publish(true, candidate, output, error, "");
}

bool parseQuestTrigger(const Json& value, QuestTrigger& output, std::string& error) {
    QuestTrigger candidate;
    if (!shape(value, {"id"}, {"event", "where", "condition", "bindings", "once", "cooldownTicks", "maxActive"}) ||
        !id(value.at("id"), candidate.id) || (!value.contains("event") && !value.contains("condition")) ||
        (value.contains("where") && !value.contains("event")) ||
        (value.contains("once") && !boolean(value.at("once"), candidate.once)) ||
        (value.contains("cooldownTicks") && !ticks(value.at("cooldownTicks"), candidate.cooldownTicks)) ||
        (value.contains("maxActive") && !whole(value.at("maxActive"), 1, 64, candidate.maxActive)))
        return fail(error, "Invalid quest trigger");
    if (value.contains("event")) {
        QuestEventReference event;
        if (!eventReference(value.at("event"), event)) return fail(error, "Invalid quest trigger event");
        candidate.event = std::move(event);
    }
    if (value.contains("condition") && !condition(value.at("condition"), candidate.condition, error)) return false;
    return sources(value, "where", candidate.where, error) && sources(value, "bindings", candidate.bindings, error) &&
           publish(true, candidate, output, error, "");
}

bool parseQuestSeconds(const Json& value, double& output, std::string& error) {
    double candidate = 0;
    return publish(shape(value, {"seconds"}, {}) && seconds(value.at("seconds"), candidate), candidate, output, error,
                   "Invalid quest play time");
}

bool parseQuestJobName(const Json& value, std::string& output, std::string& error) {
    std::string candidate;
    return publish(shape(value, {"name"}, {}) && id(value.at("name"), candidate), candidate, output, error,
                   "Invalid quest job name");
}

} // namespace fuhgame::project
