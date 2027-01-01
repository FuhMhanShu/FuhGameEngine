#pragma once

/// @file quest_instance.hpp
/// @brief Per-instance state and validated initialization for the quest runtime.

#include <fuhgame/project/quest_graph.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace fuhgame::runtime {

enum class QuestStatus { Running, Waiting, Completed, Failed, Cancelled };
using QuestBindings = std::map<std::string, fuhglgraphics::io::Json>;

/// One control position. An instance has its main token and, between a fork
/// and its join, one token per running branch. All share parameters/locals.
struct QuestToken {
    std::uint32_t token = 0, parent = 0; ///< 0 is the main token
    std::string activeNode;
    QuestStatus status = QuestStatus::Running; ///< main token: status of the whole instance
    std::uint64_t waitUntil = 0;  ///< nonzero only during a tick wait or a re-check
    std::uint64_t waitTime = 0;   ///< play time in microseconds, nonzero only in wait-time
    std::uint64_t deadline = 0;   ///< tick of a timeout port or fallback, 0: none
    std::uint64_t activation = 0; ///< monotonic within the instance, addresses one visit
    std::optional<bool> objectiveResult{};    ///< accepted signal awaiting budgeted processing
    std::optional<std::string> decision{};    ///< accepted option (empty: line read) awaiting processing
    std::optional<project::QuestEventPayload> event{}; ///< matched event awaiting processing
    std::optional<QuestStatus> childResult{}; ///< end of an attached subquest awaiting processing
    std::uint64_t child = 0;      ///< running attached subquest
    std::uint32_t arrived = 0;    ///< fork: branches that reached the join
    bool forked = false;          ///< waits for its branches
};

/// State of one execution, distinct from the immutable definition.
/// IDs are supplied by the session owner and must be nonzero and unique in
/// that run. The later snapshot codec encodes 64-bit IDs as decimal strings.
struct QuestInstance : QuestToken {
    std::uint64_t id = 0;
    std::string graphId;
    int graphRevision = 0;
    QuestBindings parameters, locals;
    std::string graphFingerprint;
    std::map<std::uint32_t, QuestToken> branches{}; ///< running branches by token
    std::uint32_t nextToken = 1, tokenCursor = 0;
    std::uint64_t parentInstance = 0; ///< attached subquest: the waiting quest
};

/// Materialize an independent instance at the start node. Bind all required
/// parameters by ID, fill optional defaults, reject unknown/ill-typed inputs.
/// No execution or effects occur. If supplied, assetIds validates references.
/// Failure leaves both the definition and output unchanged.
bool createQuestInstance(const project::QuestGraph& graph, std::uint64_t instanceId,
                         const QuestBindings& bindings, QuestInstance& output,
                         std::string& error, const std::set<std::string>* assetIds = nullptr);

} // namespace fuhgame::runtime
