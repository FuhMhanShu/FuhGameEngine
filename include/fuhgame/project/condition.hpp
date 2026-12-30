#pragma once

/// @file condition.hpp
/// @brief Data-only typed condition tree (QE-04A), shared by runtime and
/// future document/inspector code. No callbacks or game-specific rules.

#include <fuhgame/project/world_fact.hpp>
#include <optional>
#include <variant>

namespace fuhgame::project {

enum class ConditionKind { All, Any, Not, Compare, Status };
enum class ComparisonOperator { Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };

/// A comparison can compare constants, two exact world facts or one of each.
/// Both operands must have the explicitly declared scalar type.
using ConditionOperand = std::variant<fuhglgraphics::io::Json, FactAddress>;
struct ConditionComparison {
    QuestValueKind type = QuestValueKind::Boolean;
    ComparisonOperator operation = ComparisonOperator::Equal;
    ConditionOperand left, right;
};

/// Explicit check for a normal read status. InvalidAddress and ProviderError
/// are diagnostics, not gameplay predicates, and cannot be tested as values.
struct ConditionStatusCheck {
    FactAddress address;
    FactStatus expected = FactStatus::Value;
};

/// Composite: All/Any require at least one child, Not exactly one.
/// Leaves require their corresponding payload and no children.
struct Condition {
    ConditionKind kind = ConditionKind::All;
    std::vector<Condition> children;
    std::optional<ConditionComparison> comparison{};
    std::optional<ConditionStatusCheck> status{};
    static constexpr std::size_t maxNodes = 256, maxDepth = 32;
};

/// Equality supports all scalar types; ordering only integer and number.
/// Unknown enum values are rejected rather than silently interpreted.
bool conditionOperatorAllowed(QuestValueKind type, ComparisonOperator operation) noexcept;

/// Validate the whole tree before any reads. Output is a sorted, deduplicated
/// list of ALL exact addresses, including branches skipped at runtime.
/// Output remains unchanged on failure. Optional manifest asset IDs validate
/// asset literals; without them only the existing ID syntax is checked.
bool validateCondition(const Condition& condition, std::vector<FactAddress>& dependencies,
                       std::string& error, const std::set<std::string>* assetIds = nullptr);

} // namespace fuhgame::project
