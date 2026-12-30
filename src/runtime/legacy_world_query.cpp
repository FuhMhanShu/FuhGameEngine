#include <fuhgame/runtime/legacy_world_query.hpp>
#include "../project/document_validation.hpp"

#include <algorithm>
#include <memory>

namespace fuhgame::runtime {
namespace {
using project::QuestValueKind;
using fuhglgraphics::io::Json;

FactResult number(double value) {
    return FactResult::known(project::detail::numberValue(value));
}
FactResult boolean(bool value) {
    Json result; result.type = Json::Type::Bool; result.boolean = value;
    return FactResult::known(std::move(result));
}
template<class Entries>
bool contains(const Entries& entries, const std::string& id) {
    return std::any_of(entries.begin(), entries.end(), [&](const auto& entry) { return entry.id == id; });
}

// Shared immutable context holds identity metadata only; GameLogic keeps
// ownership of all actual game/level variables, items and timers.
struct LegacyContext {
    const GameLogic& logic;
    const std::string activeLevel;
    const std::set<std::string> knownLevels;
    FactResult read(const FactAddress& address) const {
        const bool global = address.scope.kind == FactScopeKind::Game;
        if (!global && address.scope.id != activeLevel)
            return FactResult::missing(knownLevels.count(address.scope.id) ? FactStatus::Unloaded : FactStatus::Unknown);
        const auto& definition = global ? logic.game().logic : logic.document();
        const auto& subject = address.subject;
        // A caller must use an explicit scope; a legacy "game." prefix may
        // never turn a Level query into a Game query.
        if (address.query != "item" && project::isGameScoped(subject)) return FactResult::missing();
        const auto qualified = global ? std::string(project::gameScopePrefix) + subject : subject;
        if (address.query == "variable") {
            if (!contains(definition.variables, subject)) return FactResult::missing();
            const auto value = logic.value(qualified);
            return value ? number(*value) : FactResult::missing(FactStatus::Unavailable);
        }
        if (address.query == "item") {
            if (!global || !logic.game().item(subject)) return FactResult::missing();
            // The old itemCount() returns zero for unknown items. Check
            // declaration and real state first so absence isn't sold as zero.
            const auto& items = logic.gameState().items;
            const auto item = items.find(subject);
            return item == items.end() ? FactResult::missing(FactStatus::Unavailable) : number(item->second);
        }
        if (!contains(definition.timers, subject)) return FactResult::missing();
        if (global && !logic.gameState().timers.count(subject))
            return FactResult::missing(FactStatus::Unavailable);
        if (address.query == "timer-running") return boolean(logic.timerRunning(qualified));
        if (address.query == "timer-remaining") return number(logic.timerRemaining(qualified));
        return FactResult::missing(FactStatus::ProviderError);
    }
};
} // namespace

bool addLegacyWorldQueries(WorldQueries& queries, const GameLogic& logic,
                           const std::string& activeLevel, const std::set<std::string>& knownLevels,
                           std::string& error) {
    if (!project::detail::validId(activeLevel) || !knownLevels.count(activeLevel) ||
        std::any_of(knownLevels.begin(), knownLevels.end(), [](const auto& id) { return !project::detail::validId(id); }))
        return project::detail::fail(error, "Invalid active/known level IDs for legacy world queries");
    auto context = std::make_shared<const LegacyContext>(LegacyContext{logic, activeLevel, knownLevels});
    WorldQueries candidate = queries; // all-or-nothing registration
    const auto add = [&](const char* query, FactScopeKind scope, QuestValueKind type) {
        return candidate.add({"legacy", query, scope, type},
                             [context](const FactAddress& address) { return context->read(address); }, error);
    };
    for (const auto scope : {FactScopeKind::Game, FactScopeKind::Level}) {
        if (!add("variable", scope, QuestValueKind::Number) ||
            !add("timer-running", scope, QuestValueKind::Boolean) ||
            !add("timer-remaining", scope, QuestValueKind::Number)) return false;
    }
    if (!add("item", FactScopeKind::Game, QuestValueKind::Integer)) return false;
    queries = std::move(candidate);
    return true;
}

} // namespace fuhgame::runtime
