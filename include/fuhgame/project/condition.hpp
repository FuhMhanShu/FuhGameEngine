#pragma once

/// @file condition.hpp
/// @brief Data-only typed condition tree (QE-04A), shared by runtime and
/// future document/inspector code. No callbacks or game-specific rules.

#include <fuhgame/project/world_fact.hpp>
#include <optional>
#include <variant>

namespace fuhgame::project {

enum class ConditionKind { All, Any, Not, Compare, Status, Predicate };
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

/// Immutable metadata for trusted registered predicates, selected by exact
/// ID and version. All named scalar parameters are required; no implicit
/// defaults or arbitrary provider reads are permitted.
struct ConditionPredicateDescriptor {
    std::string id;
    int version = 1;
    std::map<std::string, QuestValueKind> parameters;
};
class ConditionPredicateSchemas {
public:
    static constexpr std::size_t maxDescriptors = 128, maxParameters = 16;
    bool add(ConditionPredicateDescriptor descriptor, std::string& error);
    const ConditionPredicateDescriptor* find(const std::string& id) const noexcept;
    const std::map<std::string, ConditionPredicateDescriptor>& descriptors() const noexcept { return descriptors_; }
private:
    std::map<std::string, ConditionPredicateDescriptor> descriptors_;
};
struct ConditionPredicate {
    std::string id;
    int version = 1;
    std::map<std::string, ConditionOperand> arguments;
};

/// Composite: All/Any require at least one child, Not exactly one.
/// Leaves require their corresponding payload and no children.
struct Condition {
    ConditionKind kind = ConditionKind::All;
    std::vector<Condition> children;
    std::optional<ConditionComparison> comparison{};
    std::optional<ConditionStatusCheck> status{};
    std::optional<ConditionPredicate> predicate{};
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
                       std::string& error, const std::set<std::string>* assetIds = nullptr,
                       const ConditionPredicateSchemas& schemas = {});

/// Versioned standalone definition, also usable by later embedded guards.
/// The codec validates shape, scalar types, exact schema and byte/depth limits.
/// All outputs remain unchanged on failure; no I/O or callbacks.
struct ConditionDocument {
    int formatVersion = 1;
    Condition root;
    static constexpr std::size_t maxDocumentBytes = 256 * 1024;
};
bool decodeConditionDocument(const std::string& text, ConditionDocument& output, std::string& error,
    const ConditionPredicateSchemas& schemas = {}, const std::set<std::string>* assetIds = nullptr);
/// Decode an already parsed embedded document with the same structural limits.
bool decodeConditionValue(const fuhglgraphics::io::Json& value, ConditionDocument& output, std::string& error,
    const ConditionPredicateSchemas& schemas = {}, const std::set<std::string>* assetIds = nullptr);
bool encodeConditionDocument(const ConditionDocument& document, std::string& output, std::string& error,
    const ConditionPredicateSchemas& schemas = {}, const std::set<std::string>* assetIds = nullptr);

} // namespace fuhgame::project
