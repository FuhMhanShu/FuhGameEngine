#pragma once

// Internal validation of quest node settings, forks, triggers and events. Not part of the SDK.
#include <fuhgame/project/quest_graph.hpp>

namespace fuhgame::project::quest {

const char* valueKindName(QuestValueKind kind);
bool parseValueKind(const std::string& name, QuestValueKind& output);

/// Context-free: shape, declarations and value names of one node.
bool validateConfig(const QuestGraph& graph, const QuestNode& node, std::string& error);
/// Against the selected host: schemas, versions, types and assets.
bool validateContracts(const QuestGraph& graph, const QuestNode& node, const QuestNodeRegistry& registry,
                       const std::set<std::string>* assetIds, std::string& error);
/// Every branch of a fork stays inside its region and ends in its own join.
bool validateForks(const QuestGraph& graph, std::string& error);
bool validateTriggers(const QuestGraph& graph, std::string& error);
bool validateTriggerContracts(const QuestGraph& graph, const QuestNodeRegistry& registry,
                              const std::set<std::string>* assetIds, std::string& error);
bool validateEvents(const QuestGraph& graph, std::string& error);
bool parseEvents(const fuhglgraphics::io::Json& value, std::vector<QuestEventDescriptor>& output, std::string& error);
fuhglgraphics::io::Json eventsJson(const std::vector<QuestEventDescriptor>& events);

} // namespace fuhgame::project::quest
