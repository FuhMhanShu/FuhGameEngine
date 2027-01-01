#include <fuhgame/runtime/action.hpp>
#include <fuhgame/project/quest_graph.hpp>

namespace fuhgame::runtime {
namespace {
bool validKey(const std::string& key) noexcept {
    if (key.empty() || key.size() > 128 || key == "." || key == "..") return false;
    for (const auto c : key)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_'))
            return false;
    return true;
}

// Inputs have already passed the scalar schema; compare exact typed values
// rather than hashing JSON or using locale-dependent numeric formatting.
bool sameInvocation(const project::ActionInvocation& a, const project::ActionInvocation& b) {
    if (a.id != b.id || a.version != b.version || a.arguments.size() != b.arguments.size()) return false;
    for (const auto& [name, value] : a.arguments) {
        const auto found = b.arguments.find(name);
        if (found == b.arguments.end()) return false;
        const auto& other = found->second;
        if (value.type != other.type) return false;
        if (value.isBool() && value.boolean != other.boolean) return false;
        if (value.isNumber() && value.number != other.number) return false;
        if (value.isString() && value.str != other.str) return false;
    }
    return true;
}

bool validOutcome(ActionOutcome outcome) noexcept {
    return outcome == ActionOutcome::Applied || outcome == ActionOutcome::Rejected ||
           outcome == ActionOutcome::Indeterminate;
}

bool fail(std::string& error, const char* message) {
    error = message;
    return false;
}

struct DispatchScope {
    bool& active;
    explicit DispatchScope(bool& flag) : active(flag) { active = true; }
    ~DispatchScope() { active = false; }
};
}

bool ActionRegistry::add(project::ActionDescriptor descriptor, ActionHandler handler, std::string& error) {
    if (!handler) return fail(error, "Action handler is empty");
    auto schemas = schemas_;
    const auto id = descriptor.id;
    if (!schemas.add(std::move(descriptor), error)) return false;
    handlers_.emplace(id, std::move(handler));
    schemas_ = std::move(schemas);
    error.clear();
    return true;
}

const ActionHandler* ActionRegistry::find(const std::string& id) const noexcept {
    const auto found = handlers_.find(id);
    return found == handlers_.end() ? nullptr : &found->second;
}

const ActionReceipt* ActionDispatcher::findReceipt(const std::string& key) const noexcept {
    const auto found = ledger_.find(key);
    return found == ledger_.end() ? nullptr : &found->second.receipt;
}

bool ActionDispatcher::dispatch(const std::string& key, const project::ActionInvocation& invocation,
                                ActionReceipt& receipt, std::string& error) {
    if (dispatching_) return fail(error, "Nested action dispatch is forbidden");
    if (!validKey(key)) return fail(error, "Invalid action execution key");
    if (!registry_.schemas().validate(invocation, assetIds_, error)) return false;
    const auto prior = ledger_.find(key);
    if (prior != ledger_.end()) {
        if (!sameInvocation(prior->second.invocation, invocation))
            return fail(error, "Action execution key reused with different invocation");
        receipt = prior->second.receipt;
        error.clear();
        return true;
    }
    const auto* handler = registry_.find(invocation.id);
    if (!handler) return fail(error, "Action handler unavailable");
    if (ledger_.size() >= maxReceipts) {
        if (!rolling_) return fail(error, "Action receipt capacity exhausted");
        ledger_.erase(order_.front());
        order_.pop_front();
    }
    if (rolling_) order_.push_back(key);

    // Reserve identity and a conservative outcome BEFORE entering the owner.
    // A throwing owner may have changed state; never execute that key again.
    auto& entry = ledger_.emplace(key, Entry{invocation,
        {key, invocation.id, invocation.version, {ActionOutcome::Indeterminate, "Action outcome uncertain"}}}).first->second;
    {
        DispatchScope scope(dispatching_);
        try {
            auto result = (*handler)(entry.invocation.arguments);
            if (validOutcome(result.outcome)) {
                if (result.diagnostic.size() > maxDiagnosticBytes ||
                    !project::validQuestValue([&] {
                        fuhglgraphics::io::Json value;
                        value.type = fuhglgraphics::io::Json::Type::String;
                        value.str = result.diagnostic;
                        return value;
                    }(), project::QuestValueKind::String))
                    result.diagnostic.clear();
                entry.receipt.result = std::move(result);
            }
        } catch (...) {
            // Keep the already recorded uncertainty, not a false rejection.
        }
    }
    receipt = entry.receipt;
    error.clear();
    return true;
}

} // namespace fuhgame::runtime
