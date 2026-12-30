#pragma once

/// @file quest_instance.hpp
/// @brief Per-instance state and validated initialization for the quest runtime.

#include <fuhgame/project/quest_graph.hpp>

#include <cstdint>
#include <map>
#include <string>

namespace fuhgame::runtime {

enum class QuestStatus { Running, Waiting, Completed, Failed, Cancelled };
using QuestBindings = std::map<std::string, fuhglgraphics::io::Json>;

/// State of one execution, distinct from the immutable definition.
/// IDs are supplied by the session owner and must be nonzero and unique in
/// that run. The later snapshot codec encodes 64-bit IDs as decimal strings.
struct QuestInstance {
    std::uint64_t id = 0;
    std::string graphId;
    int graphRevision = 0;
    std::string activeNode;
    QuestStatus status = QuestStatus::Running;
    QuestBindings parameters, locals;
    std::string graphFingerprint;
    std::uint64_t waitUntil = 0; ///< nonzero only during a tick wait
    std::uint64_t activation = 0; ///< monotonic objective activation within this instance
    std::optional<bool> objectiveResult; ///< accepted signal awaiting budgeted processing
};

/// Materialize an independent instance at the start node. Bind all required
/// parameters by ID, fill optional defaults, reject unknown/ill-typed inputs.
/// No execution or effects occur. If supplied, assetIds validates references.
/// Failure leaves both the definition and output unchanged.
bool createQuestInstance(const project::QuestGraph& graph, std::uint64_t instanceId,
                         const QuestBindings& bindings, QuestInstance& output,
                         std::string& error, const std::set<std::string>* assetIds = nullptr);

} // namespace fuhgame::runtime
