#pragma once

/// @file action.hpp
/// @brief Run-local Command dispatcher and idempotent execution receipts (QE-05A).
/// The trusted SDK host calls between world ticks. No global mutable registry,
/// graph interpreter, save-file I/O, implicit retries or cross-owner rollback.
#include <fuhgame/project/action_schema.hpp>

#include <deque>
#include <functional>
#include <utility>

namespace fuhgame::runtime {

// Keep the QE-05A public runtime names source-compatible. Result data now
// also belongs to the project contract, shared with NativeModule metadata.
using project::ActionOutcome;
using project::ActionResult;

/// One trusted owner adapter. The caller validates resolved arguments first.
/// Rejected must be side-effect-free; throwing is NOT equivalent to rejection.
using ActionHandler = std::function<ActionResult(const project::ActionArguments&)>;

class ActionRegistry {
public:
    /// Register schema and executable binding together. An empty handler or
    /// invalid schema leaves the registry unchanged. Discovery never calls it.
    bool add(project::ActionDescriptor descriptor, ActionHandler handler, std::string& error);
    const project::ActionSchemas& schemas() const noexcept { return schemas_; }
    const ActionHandler* find(const std::string& id) const noexcept;
private:
    project::ActionSchemas schemas_;
    std::map<std::string, ActionHandler> handlers_;
};

/// Diagnostic data, not proof of durable persistence. No handler is serialized.
struct ActionReceipt {
    std::string key, actionId;
    int version = 1;
    ActionResult result;
};

class ActionDispatcher {
public:
    static constexpr std::size_t maxReceipts = 512, maxDiagnosticBytes = 512;

    /// Own the immutable selected registry and manifest asset IDs for one run.
    /// A fresh run requires a fresh dispatcher; no eviction/reset within a run.
    /// rolling: for callers whose keys never repeat within a run (the quest
    /// runtime): the oldest receipts give way instead of ending all actions.
    explicit ActionDispatcher(ActionRegistry registry, std::set<std::string> assetIds, bool rolling = false)
        : registry_(std::move(registry)), assetIds_(std::move(assetIds)), rolling_(rolling) {}
    ActionDispatcher(const ActionDispatcher&) = delete;
    ActionDispatcher& operator=(const ActionDispatcher&) = delete;

    /// key: stable lowercase ASCII ID (1..128 bytes), unique per logical
    /// operation. Identical replay returns its original receipt, including
    /// rejection or uncertainty, without invoking the handler. Reusing the
    /// key with different inputs is an error. On false no receipt is published
    /// or output modified and no handler executes. True means a receipt
    /// exists, NOT that the action succeeded. Single host thread only.
    bool dispatch(const std::string& key, const project::ActionInvocation& invocation,
                  ActionReceipt& receipt, std::string& error);

    std::size_t receiptCount() const noexcept { return ledger_.size(); }
    const ActionReceipt* findReceipt(const std::string& key) const noexcept;
private:
    struct Entry {
        project::ActionInvocation invocation;
        ActionReceipt receipt;
    };
    ActionRegistry registry_;
    std::set<std::string> assetIds_;
    std::map<std::string, Entry> ledger_;
    std::deque<std::string> order_; ///< rolling only: keys by age
    bool rolling_ = false;
    bool dispatching_ = false;
};

} // namespace fuhgame::runtime
