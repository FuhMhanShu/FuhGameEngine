#include <fuhgame/project/action_schema.hpp>
#include <fuhgame/project/quest_graph.hpp>
#include "document_validation.hpp"

#include <cmath>

namespace fuhgame::project {
namespace {
bool actionId(const std::string& id) {
    if (!detail::validId(id) || id.find("..") != std::string::npos || id.back() == '.') return false;
    if (id.compare(0, 7, "engine.") == 0) return id.size() > 7;
    if (id.compare(0, 7, "native.") != 0) return false;
    const auto separator = id.find('.', 7);
    return separator != std::string::npos && separator > 7 && separator + 1 < id.size();
}

bool scalarKind(QuestValueKind kind) noexcept {
    switch (kind) {
    case QuestValueKind::Boolean: case QuestValueKind::Integer: case QuestValueKind::Number:
    case QuestValueKind::String: case QuestValueKind::AssetId: return true;
    }
    return false;
}
}

bool ActionSchemas::add(ActionDescriptor descriptor, std::string& error) {
    if (!actionId(descriptor.id) || descriptor.version < 1 || descriptor.parameters.size() > maxParameters ||
        descriptors_.size() >= maxDescriptors || descriptors_.count(descriptor.id))
        return detail::fail(error, "Invalid, duplicate or excessive action descriptor");
    for (const auto& [name, kind] : descriptor.parameters)
        if (!detail::validId(name) || !scalarKind(kind))
            return detail::fail(error, "Invalid action parameter schema");
    auto id = descriptor.id;
    descriptors_.emplace(std::move(id), std::move(descriptor));
    error.clear();
    return true;
}

const ActionDescriptor* ActionSchemas::find(const std::string& id) const noexcept {
    const auto found = descriptors_.find(id);
    return found == descriptors_.end() ? nullptr : &found->second;
}

bool validateActionStructure(const ActionInvocation& invocation, std::string& error) {
    if (!actionId(invocation.id) || invocation.version < 1 ||
        invocation.arguments.size() > ActionSchemas::maxParameters)
        return detail::fail(error, "Invalid action invocation identity or argument count");
    std::size_t stringBytes = 0;
    for (const auto& [name, value] : invocation.arguments) {
        const auto kind = value.isBool() ? QuestValueKind::Boolean :
            value.isNumber() ? QuestValueKind::Number : QuestValueKind::String;
        if (!detail::validId(name) || !value.arr.empty() || !value.obj.empty() ||
            (!value.isString() && !value.str.empty()) || !validQuestValue(value, kind))
            return detail::fail(error, "Invalid scalar action argument: " + name);
        stringBytes += value.str.size();
        if (stringBytes > ActionSchemas::maxArgumentBytes)
            return detail::fail(error, "Action string arguments exceed budget");
    }
    error.clear();
    return true;
}

bool decodeActionInvocation(const fuhglgraphics::io::Json& value, ActionInvocation& output, std::string& error) {
    const auto& version = value.at("version");
    if (!detail::exactFields(value, {"id", "version", "arguments"}) || !value.at("id").isString() ||
        !version.isNumber() || !std::isfinite(version.number) || version.number < 1 ||
        version.number > 2147483647.0 || std::trunc(version.number) != version.number || !value.at("arguments").isObject())
        return detail::fail(error, "Invalid action invocation fields");
    ActionInvocation candidate{value.at("id").str, static_cast<int>(version.number), value.at("arguments").obj};
    if (!validateActionStructure(candidate, error)) return false;
    output = std::move(candidate);
    return true;
}

bool ActionSchemas::validate(const ActionInvocation& invocation, const std::set<std::string>& assetIds,
                             std::string& error) const {
    return validateDefinition(invocation, &assetIds, error);
}

bool ActionSchemas::validateDefinition(const ActionInvocation& invocation, const std::set<std::string>* assetIds,
                                       std::string& error) const {
    if (!validateActionStructure(invocation, error)) return false;
    const auto* descriptor = find(invocation.id);
    if (!descriptor || descriptor->version != invocation.version)
        return detail::fail(error, "Action capability missing or incompatible version");
    if (invocation.arguments.size() != descriptor->parameters.size())
        return detail::fail(error, "Action argument count differs from schema");
    for (const auto& [name, kind] : descriptor->parameters) {
        const auto found = invocation.arguments.find(name);
        if (found == invocation.arguments.end() || !validQuestValue(found->second, kind, assetIds))
            return detail::fail(error, "Invalid or missing action argument: " + name);
    }
    error.clear();
    return true;
}

const std::vector<NarrativeActionDescriptor>& narrativeActionDescriptors() {
    static const auto descriptors = [] {
        std::vector<NarrativeActionDescriptor> result;
        const std::pair<const char*, QuestValueKind> lanes[] = {
            {"boolean", QuestValueKind::Boolean}, {"integer", QuestValueKind::Integer},
            {"number", QuestValueKind::Number}, {"string", QuestValueKind::String},
            {"asset", QuestValueKind::AssetId}
        };
        for (const auto& [query, kind] : lanes) {
            const std::map<std::string, QuestValueKind> address = {
                {"scope", QuestValueKind::String}, {"id", QuestValueKind::String},
                {"level", QuestValueKind::String}, {"placement", QuestValueKind::String},
                {"subject", QuestValueKind::String}
            };
            auto parameters = address;
            parameters.emplace("value", kind);
            result.push_back({{std::string("engine.narrative.set.") + query, 1, std::move(parameters)}, query, true});
            result.push_back({{std::string("engine.narrative.unset.") + query, 1, address}, query, false});
        }
        return result;
    }();
    return descriptors;
}

const std::vector<LegacyStateActionDescriptor>& legacyStateActionDescriptors() {
    using K = QuestValueKind;
    static const std::vector<LegacyStateActionDescriptor> descriptors = {
        {{"engine.legacy.variable.set", 1, {{"scope", K::String}, {"level", K::String}, {"id", K::String}, {"value", K::Number}}}, "set"},
        {{"engine.legacy.variable.add", 1, {{"scope", K::String}, {"level", K::String}, {"id", K::String}, {"value", K::Number}}}, "add"},
        {{"engine.legacy.item.give", 1, {{"id", K::String}, {"value", K::Integer}}}, "item_give"},
        {{"engine.legacy.item.take", 1, {{"id", K::String}, {"value", K::Integer}}}, "item_take"},
        {{"engine.legacy.timer.start", 1, {{"scope", K::String}, {"level", K::String}, {"id", K::String}}}, "timer_start"},
        {{"engine.legacy.timer.stop", 1, {{"scope", K::String}, {"level", K::String}, {"id", K::String}}}, "timer_stop"}
    };
    return descriptors;
}

const std::vector<HostRequestActionDescriptor>& hostRequestActionDescriptors() {
    using K = QuestValueKind;
    using H = HostRequestKind;
    static const std::vector<HostRequestActionDescriptor> descriptors = {
        {{"engine.host.level.load", 1, {{"level", K::String}, {"destination", K::String}, {"at", K::String}}}, H::LevelLoad},
        {{"engine.host.teleport", 1, {{"level", K::String}, {"anchor", K::String}}}, H::Teleport},
        {{"engine.host.effect.start", 1, {{"level", K::String}, {"asset", K::AssetId}, {"anchor", K::String}}}, H::EffectStart},
        {{"engine.host.effect.stop", 1, {{"level", K::String}, {"asset", K::AssetId}}}, H::EffectStop},
        {{"engine.host.sound.play", 1, {{"level", K::String}, {"asset", K::AssetId}, {"anchor", K::String}}}, H::SoundPlay},
        {{"engine.host.servo.set", 1, {{"level", K::String}, {"joint", K::String}, {"value", K::Number}}}, H::ServoSet},
        {{"engine.host.cinematic.play", 1, {{"level", K::String}, {"asset", K::AssetId}}}, H::CinematicPlay}
    };
    return descriptors;
}

} // namespace fuhgame::project
