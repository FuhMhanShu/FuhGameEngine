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

bool predicateId(const std::string& id) {
    const auto separator = id.find('.', 7);
    return detail::validId(id) && id.compare(0, 7, "native.") == 0 &&
        separator != std::string::npos && separator != 7 && separator + 1 != id.size() &&
        id.find("..") == std::string::npos && id.back() != '.';
}

struct Validator {
    const std::set<std::string>* assetIds;
    std::string& error;
    const ConditionPredicateSchemas* schemas; // null only for structural validation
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
            if (condition.comparison || condition.status || condition.predicate || condition.children.empty() ||
                (condition.kind == ConditionKind::Not && condition.children.size() != 1))
                return fail(error, "Invalid condition composite arity or payload");
            for (const auto& child : condition.children)
                if (!node(child, depth + 1)) return false;
            return true;
        case ConditionKind::Compare:
            if (!condition.comparison || condition.status || condition.predicate || !condition.children.empty())
                return fail(error, "Invalid comparison leaf");
            if (!conditionOperatorAllowed(condition.comparison->type, condition.comparison->operation))
                return fail(error, "Invalid condition comparison operator/type");
            return operand(condition.comparison->left, condition.comparison->type) &&
                   operand(condition.comparison->right, condition.comparison->type);
        case ConditionKind::Status:
            if (!condition.status || condition.comparison || condition.predicate || !condition.children.empty() ||
                !checkableStatus(condition.status->expected))
                return fail(error, "Invalid condition status leaf");
            return address(condition.status->address);
        case ConditionKind::Predicate: {
            if (!condition.predicate || condition.comparison || condition.status || !condition.children.empty())
                return fail(error, "Invalid predicate leaf");
            const auto& predicate = *condition.predicate;
            if (!schemas) {
                if (!predicateId(predicate.id) || predicate.version < 1 ||
                    predicate.arguments.size() > ConditionPredicateSchemas::maxParameters)
                    return fail(error, "Invalid unresolved predicate reference");
                for (const auto& [name, argument] : predicate.arguments) {
                    if (!detail::validId(name)) return fail(error, "Invalid predicate argument name");
                    if (const auto* fact = std::get_if<FactAddress>(&argument)) {
                        if (!address(*fact)) return false;
                    } else {
                        const auto& literal = std::get<Json>(argument);
                        const auto type = literal.isBool() ? QuestValueKind::Boolean :
                            literal.isNumber() ? QuestValueKind::Number : QuestValueKind::String;
                        if (!operand(argument, type)) return false;
                    }
                }
                return true;
            }
            const auto* descriptor = schemas->find(predicate.id);
            if (!descriptor || descriptor->version != predicate.version ||
                predicate.arguments.size() != descriptor->parameters.size())
                return fail(error, "Unknown predicate, version or argument count: " + predicate.id);
            for (const auto& parameter : descriptor->parameters) {
                const auto found = predicate.arguments.find(parameter.first);
                if (found == predicate.arguments.end())
                    return fail(error, "Missing predicate argument: " + parameter.first);
                if (!operand(found->second, parameter.second)) return false;
            }
            return true;
        }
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

bool ConditionPredicateSchemas::add(ConditionPredicateDescriptor descriptor, std::string& error) {
    if (!predicateId(descriptor.id) || descriptor.version < 1 || descriptor.parameters.size() > maxParameters ||
        descriptors_.size() >= maxDescriptors || descriptors_.count(descriptor.id))
        return fail(error, "Invalid or duplicate condition predicate descriptor: " + descriptor.id);
    for (const auto& parameter : descriptor.parameters)
        if (!detail::validId(parameter.first) || !conditionOperatorAllowed(parameter.second, ComparisonOperator::Equal))
            return fail(error, "Invalid condition predicate parameter");
    const auto id = descriptor.id;
    descriptors_.emplace(id, std::move(descriptor));
    error.clear();
    return true;
}

const ConditionPredicateDescriptor* ConditionPredicateSchemas::find(const std::string& id) const noexcept {
    const auto found = descriptors_.find(id);
    return found == descriptors_.end() ? nullptr : &found->second;
}

bool validateCondition(const Condition& condition, std::vector<FactAddress>& dependencies,
                       std::string& error, const std::set<std::string>* assetIds, const ConditionPredicateSchemas& schemas) {
    Validator validator{assetIds, error, &schemas, 0, {}, {}};
    if (!validator.node(condition, 1)) return false;
    std::vector<FactAddress> candidate(validator.dependencies.begin(), validator.dependencies.end());
    dependencies.swap(candidate);
    error.clear();
    return true;
}

bool validateConditionStructure(const Condition& condition, std::vector<FactAddress>& dependencies,
                                std::string& error, const std::set<std::string>* assetIds) {
    Validator validator{assetIds, error, nullptr, 0, {}, {}};
    if (!validator.node(condition, 1)) return false;
    std::vector<FactAddress> candidate(validator.dependencies.begin(), validator.dependencies.end());
    dependencies.swap(candidate);
    error.clear();
    return true;
}

} // namespace fuhgame::project
