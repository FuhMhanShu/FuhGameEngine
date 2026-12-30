#include <fuhgame/runtime/quest_instance.hpp>

#include <utility>

namespace fuhgame::runtime {

bool createQuestInstance(const project::QuestGraph& graph, std::uint64_t instanceId,
                         const QuestBindings& bindings, QuestInstance& output,
                         std::string& error, const std::set<std::string>* assetIds) {
    error.clear();
    if (instanceId == 0) { error = "Quest instance ID must not be zero"; return false; }
    if (!project::validateQuestGraph(graph, error, assetIds)) return false;
    if (bindings.size() > graph.parameters.size()) { error = "Unknown quest parameter"; return false; }
    QuestInstance candidate;
    candidate.id = instanceId;
    candidate.graphId = graph.id;
    candidate.graphRevision = graph.revision;
    if (!project::questGraphFingerprint(graph, candidate.graphFingerprint, error)) return false;
    for (const auto& node : graph.nodes)
        if (node.kind == "start") candidate.activeNode = node.id;
    for (const auto& parameter : graph.parameters) {
        const auto bound = bindings.find(parameter.id);
        const auto* value = bound != bindings.end() ? &bound->second :
            (parameter.defaultValue ? &*parameter.defaultValue : nullptr);
        if (!value || !project::validQuestValue(*value, parameter.kind, assetIds)) {
            error = "Missing or invalid quest parameter: " + parameter.id;
            return false;
        }
        candidate.parameters.emplace(parameter.id, *value);
    }
    for (const auto& [id, value] : bindings) {
        (void)value;
        if (!candidate.parameters.count(id)) { error = "Unknown quest parameter: " + id; return false; }
    }
    for (const auto& local : graph.locals)
        candidate.locals.emplace(local.id, *local.defaultValue); // validation requires a default
    output = std::move(candidate);
    return true;
}

} // namespace fuhgame::runtime
