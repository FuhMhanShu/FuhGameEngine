#include <fuhgame/project/condition.hpp>
#include "document_validation.hpp"

namespace fuhgame::project {
namespace {
using detail::fail;
using fuhglgraphics::io::Json;

bool checkableStatus(FactStatus status) noexcept {
    switch (status) {
    case FactStatus::Value: case FactStatus::Unknown: case FactStatus::Unloaded:
    case FactStatus::Destroyed: case FactStatus::Unavailable: return true;
    default: return false;
    }
}

struct Validator {
    const std::set<std::string>* assetIds;
    std::string& error;
    std::size_t nodes = 0;
    std::set<FactAddress, FactAddressLess> dependencies;
    std::map<FactAddress, QuestValueKind, FactAddressLess> types;

    bool address(const FactAddress& fact) {
        if (!validFactAddress(fact)) return fail(error, "Invalid condition fact address");
        dependencies.insert(fact);
        return dependencies.size() <= maxWorldFactDependencies ||
            fail(error, "Condition dependency limit exceeded");
    }

    bool operand(const ConditionOperand& value, QuestValueKind type) {
        if (const auto* fact = std::get_if<FactAddress>(&value)) {
            if (!address(*fact)) return false;
            const auto prior = types.emplace(*fact, type);
            return prior.second || prior.first->second == type ||
                fail(error, "Conflicting condition types for the same fact");
        }
        const auto* literal = std::get_if<Json>(&value);
        // Hand-built SDK JSON may have inactive heap-backed fields. Reject
        // these before copying the validated tree into a plan.
        if (!literal || !literal->arr.empty() || !literal->obj.empty() ||
            (!literal->isString() && !literal->str.empty()) ||
            !validQuestValue(*literal, type, assetIds))
            return fail(error, "Invalid condition literal type or value");
        return true;
    }

    bool node(const Condition& condition, std::size_t depth) {
        if (depth > Condition::maxDepth || ++nodes > Condition::maxNodes ||
            condition.children.size() > Condition::maxNodes - nodes)
            return fail(error, "Condition tree limit exceeded");
        switch (condition.kind) {
        case ConditionKind::All: case ConditionKind::Any: case ConditionKind::Not:
            if (condition.comparison || condition.status || condition.children.empty() ||
                (condition.kind == ConditionKind::Not && condition.children.size() != 1))
                return fail(error, "Invalid condition composite arity or payload");
            for (const auto& child : condition.children)
                if (!node(child, depth + 1)) return false;
            return true;
        case ConditionKind::Compare:
            if (!condition.comparison || condition.status || !condition.children.empty())
                return fail(error, "Invalid comparison leaf");
            if (!conditionOperatorAllowed(condition.comparison->type, condition.comparison->operation))
                return fail(error, "Invalid condition comparison operator/type");
            return operand(condition.comparison->left, condition.comparison->type) &&
                   operand(condition.comparison->right, condition.comparison->type);
        case ConditionKind::Status:
            if (!condition.status || condition.comparison || !condition.children.empty() ||
                !checkableStatus(condition.status->expected))
                return fail(error, "Invalid condition status leaf");
            return address(condition.status->address);
        }
        return fail(error, "Unknown condition kind");
    }
};
} // namespace

bool conditionOperatorAllowed(QuestValueKind type, ComparisonOperator operation) noexcept {
    const bool numeric = type == QuestValueKind::Integer || type == QuestValueKind::Number;
    if (!numeric && type != QuestValueKind::Boolean && type != QuestValueKind::String &&
        type != QuestValueKind::AssetId) return false;
    switch (operation) {
    case ComparisonOperator::Equal: case ComparisonOperator::NotEqual: return true;
    case ComparisonOperator::Less: case ComparisonOperator::LessEqual:
    case ComparisonOperator::Greater: case ComparisonOperator::GreaterEqual: return numeric;
    }
    return false;
}

bool validateCondition(const Condition& condition, std::vector<FactAddress>& dependencies,
                       std::string& error, const std::set<std::string>* assetIds) {
    Validator validator{assetIds, error, 0, {}, {}};
    if (!validator.node(condition, 1)) return false;
    std::vector<FactAddress> candidate(validator.dependencies.begin(), validator.dependencies.end());
    dependencies.swap(candidate);
    error.clear();
    return true;
}

} // namespace fuhgame::project
