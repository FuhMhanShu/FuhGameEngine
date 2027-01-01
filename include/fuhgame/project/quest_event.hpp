#pragma once

/// @file quest_event.hpp
/// @brief Typed gameplay event contracts for quest graphs (QE-06).
/// Data only: no bus, callbacks, world state or renderer dependency.

#include <fuhgame/project/condition_schema.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Versioned payload contract. ID prefixes state who may publish an event:
/// engine.<name> the engine, native.<module>.<name> a selected module,
/// project.<name> a graph of the project (declared in that graph).
struct QuestEventDescriptor {
    std::string id;
    int version = 1;
    std::map<std::string, QuestValueKind> fields;
};

using QuestEventPayload = std::map<std::string, fuhglgraphics::io::Json>;

class QuestEventSchemas {
public:
    static constexpr std::size_t maxDescriptors = 256, maxFields = 16, maxPayloadBytes = 8192;
    /// Failures leave the catalog unchanged; an ID has exactly one version.
    bool add(QuestEventDescriptor descriptor, std::string& error);
    const QuestEventDescriptor* find(const std::string& id) const noexcept;
    const std::map<std::string, QuestEventDescriptor>& descriptors() const noexcept { return descriptors_; }
    /// Exact ID, version, field names and scalar types. A null asset set
    /// defers the existence check of asset references to project loading.
    bool validate(const std::string& id, int version, const QuestEventPayload& payload,
                  const std::set<std::string>* assetIds, std::string& error) const;
private:
    std::map<std::string, QuestEventDescriptor> descriptors_;
};

bool validQuestEventDescriptor(const QuestEventDescriptor& descriptor) noexcept;

/// What the shared host adapter reports from rules, zones, inventory, level
/// changes and quests. Same list for discovery, validation and delivery.
const std::vector<QuestEventDescriptor>& engineQuestEvents();

} // namespace fuhgame::project
