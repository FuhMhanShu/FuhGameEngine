#pragma once

/// @file action.hpp
/// @brief Run-local Command dispatcher and idempotent execution receipts (QE-05A).
/// The trusted SDK host calls between world ticks. No global mutable registry,
/// graph interpreter, save-file I/O, implicit retries or cross-owner rollback.
#include <fuhgame/project/action_schema.hpp>

#include <functional>
#include <utility>

namespace fuhgame::runtime {

/// Applied: owner committed all requested changes.
/// Rejected: owner guarantees no changes (including requests/events).
/// Indeterminate: outcome uncertain; automatic retry is forbidden.
enum class ActionOutcome { Applied, Rejected, Indeterminate };
struct ActionResult {
    ActionOutcome outcome = ActionOutcome::Indeterminate;
    std::string diagnostic;
};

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
    explicit ActionDispatcher(ActionRegistry registry, std::set<std::string> assetIds)
        : registry_(std::move(registry)), assetIds_(std::move(assetIds)) {}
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
    bool dispatching_ = false;
};

} // namespace fuhgame::runtime
