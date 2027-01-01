#include "quest_validation.hpp"
#include "document_validation.hpp"

#include <fuhgame/project/condition.hpp>
#include <fuhgame/project/quest_config.hpp>

#include <algorithm>

namespace fuhgame::project {
namespace {
using namespace detail;

const QuestValueDeclaration* declared(const std::vector<QuestValueDeclaration>& values, const std::string& id) {
    const auto found = std::find_if(values.begin(), values.end(), [&](const auto& value) { return value.id == id; });
    return found == values.end() ? nullptr : &*found;
}

/// Type of a source if it is known before the run; facts are checked when read.
bool sourceKind(const QuestGraph& graph, const QuestValueSource& source, const QuestEventDescriptor* event,
                std::optional<QuestValueKind>& kind, std::string& error) {
    kind.reset();
    switch (source.origin) {
    case QuestValueOrigin::Literal: case QuestValueOrigin::Fact: return true;
    case QuestValueOrigin::Parameter: case QuestValueOrigin::Local: {
        const auto* value = declared(source.origin == QuestValueOrigin::Local ? graph.locals : graph.parameters, source.name);
        if (!value) return fail(error, "Undeclared quest value: " + source.name);
        kind = value->kind;
        return true;
    }
    case QuestValueOrigin::Event: {
        if (!event) return fail(error, "Event fields are only available to a trigger: " + source.name);
        const auto field = event->fields.find(source.name);
        if (field == event->fields.end()) return fail(error, "Unknown quest event field: " + source.name);
        kind = field->second;
        return true;
    }
    }
    return fail(error, "Invalid quest value origin");
}

bool assignable(QuestValueKind from, QuestValueKind to) {
    return from == to || (from == QuestValueKind::Integer && to == QuestValueKind::Number);
}

bool fits(const QuestGraph& graph, const QuestValueSource& source, QuestValueKind target, const QuestEventDescriptor* event,
          const std::set<std::string>* assetIds, std::string& error) {
    std::optional<QuestValueKind> kind;
    if (!sourceKind(graph, source, event, kind, error)) return false;
    if (source.origin == QuestValueOrigin::Literal ? !validQuestValue(source.literal, target, assetIds) :
                                                    kind && !assignable(*kind, target))
        return fail(error, "Quest value has the wrong type" + (source.name.empty() ? std::string{} : ": " + source.name));
    return true;
}

bool known(const QuestGraph& graph, const QuestValueSources& sources, std::string& error) {
    for (const auto& [name, source] : sources) {
        (void)name;
        std::optional<QuestValueKind> kind;
        if (!sourceKind(graph, source, nullptr, kind, error)) return false;
    }
    return true;
}

const QuestEventDescriptor* findEvent(const QuestGraph& graph, const QuestEventSchemas& schemas, const QuestEventReference& event) {
    const QuestEventDescriptor* result = schemas.find(event.id);
    for (const auto& own : graph.events) if (own.id == event.id) result = &own;
    return result && result->version == event.version ? result : nullptr;
}

bool validateAction(const QuestGraph& graph, ActionInvocation action, const QuestValueSources& bindings,
                    const QuestNodeRegistry& registry, const std::set<std::string>* assetIds, std::string& error) {
    const auto* schema = registry.actionSchemas().find(action.id);
    if (!schema || schema->version != action.version) return fail(error, "Action capability missing or incompatible version");
    for (const auto& [name, source] : bindings) {
        const auto parameter = schema->parameters.find(name);
        if (parameter == schema->parameters.end() || action.arguments.count(name))
            return fail(error, "Unknown or duplicate action binding: " + name);
        if (!fits(graph, source, parameter->second, nullptr, assetIds, error)) return false;
    }
    // The literal part must match exactly; bound names are complete above.
    if (action.arguments.size() + bindings.size() != schema->parameters.size())
        return fail(error, "Action argument count differs from schema");
    for (const auto& [name, value] : action.arguments) {
        const auto parameter = schema->parameters.find(name);
        if (parameter == schema->parameters.end() || !validQuestValue(value, parameter->second, assetIds))
            return fail(error, "Invalid or missing action argument: " + name);
    }
    return true;
}

bool validateEmit(const QuestGraph& graph, const QuestEmit& emit, const QuestNodeRegistry& registry,
                  const std::set<std::string>* assetIds, std::string& error) {
    const auto* event = findEvent(graph, registry.eventSchemas(), emit.event);
    if (!event) return fail(error, "Unknown quest event or version: " + emit.event.id);
    if (emit.event.id.compare(0, 8, "project.") != 0) return fail(error, "A quest may only publish project events");
    if (emit.payload.size() != event->fields.size()) return fail(error, "Quest event payload is incomplete");
    for (const auto& [name, source] : emit.payload) {
        const auto field = event->fields.find(name);
        if (field == event->fields.end()) return fail(error, "Unknown quest event field: " + name);
        if (!fits(graph, source, field->second, nullptr, assetIds, error)) return false;
    }
    return true;
}

bool validateMatch(const QuestGraph& graph, const QuestEventDescriptor* event, const QuestValueSources& where,
                   const std::set<std::string>* assetIds, std::string& error) {
    if (!event) return fail(error, "Unknown quest event or version");
    for (const auto& [name, source] : where) {
        const auto field = event->fields.find(name);
        if (field == event->fields.end()) return fail(error, "Unknown quest event field: " + name);
        if (source.origin == QuestValueOrigin::Fact || source.origin == QuestValueOrigin::Event)
            return fail(error, "An event filter compares with literals, parameters or locals: " + name);
        if (!fits(graph, source, field->second, nullptr, assetIds, error)) return false;
    }
    return true;
}

bool conditionContract(const fuhglgraphics::io::Json& value, const QuestNodeRegistry& registry,
                       const std::set<std::string>* assetIds, std::string& error) {
    ConditionDocument document;
    return decodeConditionValue(value, document, error, registry.conditionSchemas(), assetIds);
}

template<class T> bool parsed(const QuestNode& node, T& output, std::string& error) {
    return parseQuestConfig(*node.config, output, error);
}
} // namespace

std::vector<QuestPortDescriptor> questNodeOutputs(const QuestNode& node) {
    const auto* descriptor = questNodeDescriptor(node.kind);
    if (!descriptor) return {};
    auto outputs = descriptor->outputs;
    std::string error;
    const auto use = [&](const std::string& port, bool used) {
        for (auto entry = outputs.begin(); entry != outputs.end(); ++entry) if (entry->id == port) {
            if (used) entry->required = true; else outputs.erase(entry);
            return;
        }
    };
    if (!node.config) return outputs;
    if (node.kind == "wait-event") {
        QuestWaitEvent wait;
        use("timeout", parsed(node, wait, error) && wait.timeoutTicks > 0);
    } else if (node.kind == "choice") {
        QuestChoice choice;
        if (!parsed(node, choice, error)) return outputs;
        use("timeout", choice.timeoutTicks > 0 && choice.fallback.empty());
        // Only if every option can be locked may there be nothing to choose.
        use("none", std::all_of(choice.options.begin(), choice.options.end(), [](const auto& option) { return option.condition.has_value(); }));
        for (const auto& option : choice.options) outputs.push_back({option.id});
    } else if (node.kind == "fork") {
        QuestFork fork;
        if (parsed(node, fork, error)) for (const auto& branch : fork.branches) outputs.push_back({branch});
    } else if (node.kind == "subquest") {
        QuestSubquest subquest;
        if (parsed(node, subquest, error) && subquest.detached) outputs = {{"success"}, {"error"}};
    }
    return outputs;
}

bool questNodeSuspends(const QuestNode& node) {
    if (node.kind == "subquest") {
        QuestSubquest subquest;
        std::string error;
        return !node.config || !parseQuestConfig(*node.config, subquest, error) || !subquest.detached;
    }
    for (const auto* kind : {"wait-ticks", "objective", "guard", "wait-time", "wait-event", "line", "choice"})
        if (node.kind == kind) return true;
    return false;
}

bool quest::validateConfig(const QuestGraph& graph, const QuestNode& node, std::string& error) {
    if (node.bindings) {
        QuestValueSources sources;
        if (node.kind != "action") return fail(error, "Unexpected quest bindings field");
        if (!parseQuestSources(*node.bindings, sources, error) || !known(graph, sources, error)) return false;
    }
    const auto* descriptor = questNodeDescriptor(node.kind);
    const bool configured = std::any_of(descriptor->fields.begin(), descriptor->fields.end(),
        [](const auto& field) { return field.kind == QuestNodeFieldKind::Config; });
    if (configured != node.config.has_value())
        return fail(error, configured ? "Quest node needs a config" : "Unexpected quest config field");
    if (!configured) return true;
    if (node.kind == "assign") {
        QuestAssign assign;
        if (!parsed(node, assign, error)) return false;
        const auto* local = declared(graph.locals, assign.local);
        if (!local) return fail(error, "Undeclared quest local: " + assign.local);
        if (assign.add && local->kind != QuestValueKind::Integer && local->kind != QuestValueKind::Number)
            return fail(error, "Only a number can be added to: " + assign.local);
        return fits(graph, assign.value, local->kind, nullptr, nullptr, error);
    }
    if (node.kind == "wait-time") { double seconds = 0; return parseQuestSeconds(*node.config, seconds, error); }
    if (node.kind == "unschedule") { std::string name; return parseQuestJobName(*node.config, name, error); }
    if (node.kind == "wait-event") {
        QuestWaitEvent wait;
        if (!parsed(node, wait, error) || !known(graph, wait.where, error)) return false;
        for (const auto& entry : wait.store)
            if (!declared(graph.locals, entry.first)) return fail(error, "Undeclared quest local: " + entry.first);
        return true;
    }
    if (node.kind == "emit-event") { QuestEmit emit; return parsed(node, emit, error) && known(graph, emit.payload, error); }
    if (node.kind == "schedule") {
        QuestSchedule schedule;
        return parsed(node, schedule, error) && known(graph, schedule.bindings, error) &&
               (!schedule.event || known(graph, schedule.event->payload, error));
    }
    if (node.kind == "line") { QuestLine line; return parsed(node, line, error) && known(graph, line.arguments, error); }
    if (node.kind == "choice") {
        QuestChoice choice;
        if (!parsed(node, choice, error) || !known(graph, choice.arguments, error)) return false;
        for (const auto& option : choice.options)
            if (option.utility && !fits(graph, *option.utility, QuestValueKind::Number, nullptr, nullptr, error)) return false;
        return true;
    }
    if (node.kind == "journal") { QuestJournal journal; return parsed(node, journal, error) && known(graph, journal.arguments, error); }
    if (node.kind == "fork") { QuestFork fork; return parsed(node, fork, error); }
    if (node.kind == "join") { QuestJoin join; return parsed(node, join, error); }
    QuestSubquest subquest;
    return parsed(node, subquest, error) && known(graph, subquest.bindings, error);
}

bool quest::validateContracts(const QuestGraph& graph, const QuestNode& node, const QuestNodeRegistry& registry,
                              const std::set<std::string>* assetIds, std::string& error) {
    QuestValueSources sources;
    if (node.bindings && !parseQuestSources(*node.bindings, sources, error)) return false;
    if (node.action) return validateAction(graph, *node.action, sources, registry, assetIds, error);
    if (!node.config) return true;
    if (node.kind == "assign") {
        QuestAssign assign;
        return parsed(node, assign, error) &&
               fits(graph, assign.value, declared(graph.locals, assign.local)->kind, nullptr, assetIds, error);
    }
    if (node.kind == "wait-event") {
        QuestWaitEvent wait;
        if (!parsed(node, wait, error)) return false;
        const auto* event = findEvent(graph, registry.eventSchemas(), wait.event);
        if (!validateMatch(graph, event, wait.where, assetIds, error)) return false;
        for (const auto& [local, name] : wait.store) {
            const auto field = event->fields.find(name);
            if (field == event->fields.end() || !assignable(field->second, declared(graph.locals, local)->kind))
                return fail(error, "Quest event field does not fit local: " + local);
        }
        return true;
    }
    if (node.kind == "emit-event") { QuestEmit emit; return parsed(node, emit, error) && validateEmit(graph, emit, registry, assetIds, error); }
    if (node.kind == "schedule") {
        QuestSchedule schedule;
        return parsed(node, schedule, error) &&
            (!schedule.condition || conditionContract(*schedule.condition, registry, assetIds, error)) &&
            (schedule.action ? validateAction(graph, *schedule.action, schedule.bindings, registry, assetIds, error) :
                               validateEmit(graph, *schedule.event, registry, assetIds, error));
    }
    if (node.kind == "line") {
        QuestLine line;
        if (!parsed(node, line, error)) return false;
        return line.voice.empty() || !assetIds || assetIds->count(line.voice) || fail(error, "Unknown voice asset: " + line.voice);
    }
    if (node.kind == "choice") {
        QuestChoice choice;
        if (!parsed(node, choice, error)) return false;
        if (!choice.native.empty() && !registry.strategies().count(choice.native))
            return fail(error, "Unknown native quest strategy: " + choice.native);
        for (const auto& option : choice.options)
            if (option.condition && !conditionContract(*option.condition, registry, assetIds, error)) return false;
    }
    return true;
}

bool quest::validateForks(const QuestGraph& graph, std::string& error) {
    std::map<std::string, std::string> joins; // fork -> join
    std::map<std::string, std::vector<std::string>> next;
    for (const auto& edge : graph.edges) next[edge.from.node].push_back(edge.to.node);
    for (const auto& node : graph.nodes) if (node.kind == "join") {
        QuestJoin join;
        if (!parsed(node, join, error)) return false;
        const auto fork = std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const auto& other) { return other.id == join.fork; });
        if (fork == graph.nodes.end() || fork->kind != "fork" || !joins.emplace(join.fork, node.id).second)
            return fail(error, "A join needs its own fork: " + node.id);
        QuestFork branches;
        if (!parsed(*fork, branches, error)) return false;
        if (join.count > branches.branches.size()) return fail(error, "A join waits for more branches than exist: " + node.id);
    }
    for (const auto& node : graph.nodes) if (node.kind == "fork") {
        const auto join = joins.find(node.id);
        if (join == joins.end()) return fail(error, "A fork needs a join: " + node.id);
        std::set<std::string> region;
        auto pending = next[node.id];
        while (!pending.empty()) {
            const auto id = pending.back();
            pending.pop_back();
            if (id == join->second || !region.insert(id).second) continue;
            pending.insert(pending.end(), next[id].begin(), next[id].end());
        }
        if (region.count(node.id)) return fail(error, "A branch leads back to its fork: " + node.id);
        for (const auto& [fork, other] : joins)
            if (region.count(other) && !region.count(fork)) return fail(error, "A branch ends in the join of another fork: " + other);
        for (const auto& edge : graph.edges) {
            const bool inside = region.count(edge.from.node) || edge.from.node == node.id;
            if (!inside && (region.count(edge.to.node) || edge.to.node == join->second))
                return fail(error, "A connection enters a parallel branch from outside: " + edge.id);
        }
    }
    return true;
}

bool quest::validateTriggers(const QuestGraph& graph, std::string& error) {
    if (graph.triggers.size() > QuestConfigLimits::maxTriggers) return fail(error, "Too many quest triggers");
    std::set<std::string> ids;
    for (const auto& value : graph.triggers) {
        QuestTrigger trigger;
        if (!parseQuestTrigger(value, trigger, error)) return false;
        if (!ids.insert(trigger.id).second) return fail(error, "Duplicate quest trigger: " + trigger.id);
        for (const auto& entry : trigger.where)
            if (entry.second.origin != QuestValueOrigin::Literal) return fail(error, "A trigger compares event fields with literals");
        for (const auto& [name, source] : trigger.bindings) {
            if (!declared(graph.parameters, name)) return fail(error, "Undeclared quest parameter: " + name);
            if (source.origin == QuestValueOrigin::Parameter || source.origin == QuestValueOrigin::Local ||
                (source.origin == QuestValueOrigin::Event && !trigger.event))
                return fail(error, "A trigger binds literals, facts or fields of its event: " + name);
        }
        for (const auto& parameter : graph.parameters)
            if (!parameter.defaultValue && !trigger.bindings.count(parameter.id))
                return fail(error, "Quest trigger does not bind parameter: " + parameter.id);
    }
    return true;
}

bool quest::validateTriggerContracts(const QuestGraph& graph, const QuestNodeRegistry& registry,
                                     const std::set<std::string>* assetIds, std::string& error) {
    for (const auto& value : graph.triggers) {
        QuestTrigger trigger;
        if (!parseQuestTrigger(value, trigger, error)) return false;
        const auto reject = [&] { return fail(error, "Quest trigger " + trigger.id + ": " + error); };
        const auto* event = trigger.event ? findEvent(graph, registry.eventSchemas(), *trigger.event) : nullptr;
        if (trigger.event && !validateMatch(graph, event, trigger.where, assetIds, error)) return reject();
        if (trigger.condition && !conditionContract(*trigger.condition, registry, assetIds, error)) return reject();
        for (const auto& [name, source] : trigger.bindings)
            if (!fits(graph, source, declared(graph.parameters, name)->kind, event, assetIds, error)) return reject();
    }
    return true;
}

bool quest::validateEvents(const QuestGraph& graph, std::string& error) {
    if (graph.events.size() > QuestGraph::maxDeclarations) return fail(error, "Too many quest events");
    std::set<std::string> ids;
    for (const auto& event : graph.events)
        if (!validQuestEventDescriptor(event) || event.id.compare(0, 8, "project.") != 0 || !ids.insert(event.id).second)
            return fail(error, "Invalid or duplicate project event: " + event.id);
    return true;
}

bool quest::parseEvents(const Json& value, std::vector<QuestEventDescriptor>& output, std::string& error) {
    if (!value.isArray() || value.size() > QuestGraph::maxDeclarations) return fail(error, "Quest events must be a bounded array");
    for (const auto& item : value.arr) {
        QuestEventDescriptor event;
        if (!exactFields(item, {"id", "version", "fields"}) || !item.at("id").isString() || !item.at("version").isNumber() ||
            !(item.at("version").number >= 1 && item.at("version").number <= 2147483647.0) || !item.at("fields").isObject())
            return fail(error, "Invalid quest event fields");
        event.id = item.at("id").str;
        event.version = static_cast<int>(item.at("version").number);
        if (double(event.version) != item.at("version").number) return fail(error, "Invalid quest event version: " + event.id);
        for (const auto& [name, kind] : item.at("fields").obj)
            if (!kind.isString() || !parseValueKind(kind.str, event.fields[name]))
                return fail(error, "Unknown quest event field type: " + event.id + "." + name);
        output.push_back(std::move(event));
    }
    return true;
}

Json quest::eventsJson(const std::vector<QuestEventDescriptor>& events) {
    auto list = arrayValue();
    for (const auto& event : events) {
        auto item = objectValue(), fields = objectValue();
        for (const auto& [name, kind] : event.fields) fields.obj[name] = stringValue(valueKindName(kind));
        item.obj = {{"id", stringValue(event.id)}, {"version", numberValue(event.version)}, {"fields", std::move(fields)}};
        list.arr.push_back(std::move(item));
    }
    return list;
}

bool validateQuestCatalog(const std::map<std::string, QuestGraph>& catalog, std::string& error) {
    std::map<std::string, const QuestEventDescriptor*> events;
    std::map<std::string, std::set<std::string>> children; // attached subquests only
    for (const auto& [id, graph] : catalog) {
        for (const auto& event : graph.events) {
            const auto [found, fresh] = events.emplace(event.id, &event);
            if (!fresh && (found->second->version != event.version || found->second->fields != event.fields))
                return fail(error, "Project event has two different contracts: " + event.id);
        }
        for (const auto& node : graph.nodes) if (node.kind == "subquest" && node.config) {
            QuestSubquest subquest;
            if (!parsed(node, subquest, error)) return false;
            const auto child = catalog.find(subquest.quest);
            if (child == catalog.end()) return fail(error, "Unknown subquest " + subquest.quest + " in " + id);
            for (const auto& [name, source] : subquest.bindings) {
                const auto* parameter = declared(child->second.parameters, name);
                if (!parameter) return fail(error, "Unknown subquest parameter: " + subquest.quest + "." + name);
                if (!fits(graph, source, parameter->kind, nullptr, nullptr, error))
                    return fail(error, id + "." + node.id + ": " + error);
            }
            for (const auto& parameter : child->second.parameters)
                if (!parameter.defaultValue && !subquest.bindings.count(parameter.id))
                    return fail(error, "Missing subquest parameter: " + subquest.quest + "." + parameter.id);
            if (!subquest.detached) children[id].insert(subquest.quest);
        }
    }
    // Repeatedly drop quests whose attached children are all finished checking.
    while (!children.empty()) {
        bool changed = false;
        for (auto entry = children.begin(); entry != children.end();) {
            auto& open = entry->second;
            for (auto child = open.begin(); child != open.end();) child = children.count(*child) ? std::next(child) : open.erase(child);
            if (open.empty()) { entry = children.erase(entry); changed = true; } else ++entry;
        }
        if (!changed) return fail(error, "Subquests contain themselves: " + children.begin()->first);
    }
    return true;
}

} // namespace fuhgame::project
