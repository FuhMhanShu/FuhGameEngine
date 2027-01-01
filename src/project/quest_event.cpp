#include <fuhgame/project/quest_event.hpp>
#include <fuhgame/project/quest_graph.hpp>
#include "document_validation.hpp"

namespace fuhgame::project {
namespace {
bool eventId(const std::string& id) noexcept {
    if (!detail::validId(id) || id.find("..") != std::string::npos || id.back() == '.') return false;
    for (const std::string prefix : {"engine.", "project."})
        if (id.compare(0, prefix.size(), prefix) == 0) return id.size() > prefix.size();
    if (id.compare(0, 7, "native.") != 0) return false;
    const auto separator = id.find('.', 7);
    return separator != std::string::npos && separator > 7 && separator + 1 < id.size();
}
}

bool validQuestEventDescriptor(const QuestEventDescriptor& descriptor) noexcept {
    if (!eventId(descriptor.id) || descriptor.version < 1 ||
        descriptor.fields.size() > QuestEventSchemas::maxFields) return false;
    for (const auto& [name, kind] : descriptor.fields) {
        (void)kind;
        if (!detail::validId(name)) return false;
    }
    return true;
}

bool QuestEventSchemas::add(QuestEventDescriptor descriptor, std::string& error) {
    if (!validQuestEventDescriptor(descriptor) || descriptors_.size() >= maxDescriptors || descriptors_.count(descriptor.id))
        return detail::fail(error, "Invalid, duplicate or excessive quest event: " + descriptor.id);
    auto id = descriptor.id;
    descriptors_.emplace(std::move(id), std::move(descriptor));
    error.clear();
    return true;
}

const QuestEventDescriptor* QuestEventSchemas::find(const std::string& id) const noexcept {
    const auto found = descriptors_.find(id);
    return found == descriptors_.end() ? nullptr : &found->second;
}

bool QuestEventSchemas::validate(const std::string& id, int version, const QuestEventPayload& payload,
                                 const std::set<std::string>* assetIds, std::string& error) const {
    const auto* descriptor = find(id);
    if (!descriptor || descriptor->version != version)
        return detail::fail(error, "Unknown quest event or version: " + id);
    if (payload.size() != descriptor->fields.size())
        return detail::fail(error, "Quest event payload differs from its schema: " + id);
    std::size_t bytes = 0;
    for (const auto& [name, kind] : descriptor->fields) {
        const auto value = payload.find(name);
        if (value == payload.end() || !validQuestValue(value->second, kind, assetIds))
            return detail::fail(error, "Missing or invalid quest event field: " + id + "." + name);
        bytes += value->second.str.size();
    }
    if (bytes > maxPayloadBytes) return detail::fail(error, "Quest event payload exceeds budget: " + id);
    error.clear();
    return true;
}

const std::vector<QuestEventDescriptor>& engineQuestEvents() {
    using K = QuestValueKind;
    static const std::vector<QuestEventDescriptor> events = {
        {"engine.item.used", 1, {{"level", K::String}, {"item", K::String}}},
        {"engine.level.entered", 1, {{"level", K::String}, {"from", K::String}}},
        {"engine.npc.touched", 1, {{"level", K::String}, {"placement", K::String}}},
        {"engine.quest.finished", 1, {{"quest", K::String}, {"outcome", K::String}, {"instance", K::String}}},
        {"engine.zone.entered", 1, {{"level", K::String}, {"placement", K::String}}},
        {"engine.zone.left", 1, {{"level", K::String}, {"placement", K::String}}},
        {"engine.zone.used", 1, {{"level", K::String}, {"placement", K::String}}},
    };
    return events;
}

} // namespace fuhgame::project
