#include <fuhgame/runtime/condition.hpp>

namespace fuhgame::runtime {
namespace {
using namespace project;
using fuhglgraphics::io::Json;

ConditionResult truth(bool value) { return {value ? ConditionTruth::True : ConditionTruth::False}; }
ConditionResult diagnostic(const FactAddress& address, FactStatus status, const char* message) {
    return {ConditionTruth::Error, address, status, message};
}
bool normalStatus(FactStatus status) noexcept {
    switch (status) {
    case FactStatus::Value: case FactStatus::Unknown: case FactStatus::Unloaded:
    case FactStatus::Destroyed: case FactStatus::Unavailable: return true;
    default: return false;
    }
}

struct Evaluator {
    const FactReader& reader;
    const ConditionTypeLookup& typeLookup;
    const std::set<std::string>* assets;
    std::map<FactAddress, FactResult, FactAddressLess> cache;
    const ConditionRegistry& predicates;

    const FactResult& read(const FactAddress& address) {
        const auto previous = cache.find(address);
        if (previous != cache.end()) return previous->second;
        FactResult result = FactResult::missing(FactStatus::ProviderError);
        try {
            if (reader) {
                auto source = reader(address);
                // Keep only the active scalar, never inactive SDK JSON data.
                if (source.status == FactStatus::Value) {
                    Json scalar;
                    scalar.type = source.value.type;
                    switch (scalar.type) {
                    case Json::Type::Bool: scalar.boolean = source.value.boolean; break;
                    case Json::Type::Number: scalar.number = source.value.number; break;
                    case Json::Type::String: scalar.str = std::move(source.value.str); break;
                    default: scalar.type = Json::Type::Null; break;
                    }
                    if (scalar.isBool() || validQuestValue(scalar, QuestValueKind::Number) ||
                        validQuestValue(scalar, QuestValueKind::String))
                        result = FactResult::known(std::move(scalar));
                } else if (source.value.isNull() && normalStatus(source.status)) {
                    result = FactResult::missing(source.status);
                } else if (source.value.isNull() && source.status == FactStatus::InvalidAddress) {
                    result = FactResult::missing(FactStatus::InvalidAddress);
                }
            }
        } catch (...) {
            // Callback exceptions remain diagnostics, never gameplay false.
        }
        return cache.emplace(address, std::move(result)).first->second;
    }

    ConditionResult operand(const ConditionOperand& operand, QuestValueKind type, const Json*& value) {
        if (const auto* literal = std::get_if<Json>(&operand)) {
            value = literal;
            return truth(true);
        }
        const auto& address = std::get<FactAddress>(operand);
        if (typeLookup) {
            try {
                const auto actual = typeLookup(address);
                if (actual && *actual != type)
                    return diagnostic(address, FactStatus::ProviderError, "Condition provider type mismatch");
            } catch (...) {
                return diagnostic(address, FactStatus::ProviderError, "Condition type lookup failed");
            }
        }
        const auto& result = read(address);
        if (!normalStatus(result.status))
            return diagnostic(address, result.status, "Condition fact read failed");
        if (result.status != FactStatus::Value)
            return {ConditionTruth::Indeterminate, address, result.status, "Condition fact has no value"};
        if (!validQuestValue(result.value, type, assets))
            return diagnostic(address, FactStatus::ProviderError, "Condition fact value type mismatch");
        value = &result.value;
        return truth(true);
    }

    ConditionResult compare(const ConditionComparison& comparison) {
        const Json *left = nullptr, *right = nullptr;
        const auto lhs = operand(comparison.left, comparison.type, left);
        if (lhs.truth != ConditionTruth::True) return lhs;
        const auto rhs = operand(comparison.right, comparison.type, right);
        if (rhs.truth != ConditionTruth::True) return rhs;
        const auto order = [&] {
            switch (comparison.type) {
            case QuestValueKind::Boolean: return int(left->boolean) - int(right->boolean);
            case QuestValueKind::Integer: case QuestValueKind::Number:
                return left->number < right->number ? -1 : left->number > right->number ? 1 : 0;
            case QuestValueKind::String: case QuestValueKind::AssetId:
                return left->str.compare(right->str);
            }
            return 0; // impossible after validation
        }();
        switch (comparison.operation) {
        case ComparisonOperator::Equal: return truth(order == 0);
        case ComparisonOperator::NotEqual: return truth(order != 0);
        case ComparisonOperator::Less: return truth(order < 0);
        case ComparisonOperator::LessEqual: return truth(order <= 0);
        case ComparisonOperator::Greater: return truth(order > 0);
        case ComparisonOperator::GreaterEqual: return truth(order >= 0);
        }
        return {ConditionTruth::Error, {}, {}, "Invalid comparison operator"};
    }

    ConditionResult callPredicate(const ConditionPredicate& predicate) {
        const auto* descriptor = predicates.schemas().find(predicate.id);
        const auto* callback = predicates.find(predicate.id);
        if (!descriptor || !callback || descriptor->version != predicate.version)
            return {ConditionTruth::Error, {}, {}, "Condition predicate binding missing"};
        std::map<std::string, Json> arguments;
        // Parameter map order is stable. Missing values prevent invocation.
        for (const auto& parameter : descriptor->parameters) {
            const Json* value = nullptr;
            const auto result = operand(predicate.arguments.at(parameter.first), parameter.second, value);
            if (result.truth != ConditionTruth::True) return result;
            // The callback sees only the active typed scalar, not inactive
            // fields of hand-constructed SDK literals.
            Json scalar;
            scalar.type = value->type;
            if (value->isBool()) scalar.boolean = value->boolean;
            else if (value->isNumber()) scalar.number = value->number;
            else if (value->isString()) scalar.str = value->str;
            arguments.emplace(parameter.first, std::move(scalar));
        }
        try {
            return truth((*callback)(arguments));
        } catch (...) {
            return {ConditionTruth::Error, {}, {}, "Condition predicate callback failed: " + predicate.id};
        }
    }

    ConditionResult node(const Condition& condition) {
        if (condition.kind == ConditionKind::Predicate) return callPredicate(*condition.predicate);
        if (condition.kind == ConditionKind::Compare) return compare(*condition.comparison);
        if (condition.kind == ConditionKind::Status) {
            const auto& check = *condition.status;
            const auto& result = read(check.address);
            if (!normalStatus(result.status)) return diagnostic(check.address, result.status, "Condition fact read failed");
            return truth(result.status == check.expected);
        }
        if (condition.kind == ConditionKind::Not) {
            const auto child = node(condition.children.front());
            if (child.truth == ConditionTruth::True) return truth(false);
            if (child.truth == ConditionTruth::False) return truth(true);
            return child;
        }
        const bool all = condition.kind == ConditionKind::All;
        std::optional<ConditionResult> missing;
        for (const auto& child : condition.children) {
            auto result = node(child);
            if (result.truth == ConditionTruth::Error) return result;
            if ((all && result.truth == ConditionTruth::False) ||
                (!all && result.truth == ConditionTruth::True)) return result;
            if (result.truth == ConditionTruth::Indeterminate && !missing) missing = std::move(result);
        }
        return missing ? *missing : truth(all);
    }
};
} // namespace

bool ConditionRegistry::add(project::ConditionPredicateDescriptor descriptor, ConditionPredicateCallback callback, std::string& error) {
    if (!callback) { error = "Missing condition predicate callback"; return false; }
    auto candidate = schemas_;
    if (!candidate.add(descriptor, error)) return false;
    callbacks_.emplace(descriptor.id, std::move(callback));
    schemas_ = std::move(candidate);
    return true;
}

const ConditionPredicateCallback* ConditionRegistry::find(const std::string& id) const noexcept {
    const auto found = callbacks_.find(id);
    return found == callbacks_.end() ? nullptr : &found->second;
}

bool ConditionPlan::configure(const project::Condition& condition, std::string& error,
                              std::optional<std::set<std::string>> assetIds, const ConditionRegistry& predicates) {
    std::vector<FactAddress> dependencies;
    if (!project::validateCondition(condition, dependencies, error, assetIds ? &*assetIds : nullptr, predicates.schemas())) return false;
    auto candidate = condition;
    auto candidatePredicates = predicates;
    condition_ = std::move(candidate);
    assets_ = std::move(assetIds);
    dependencies_.swap(dependencies);
    predicates_ = std::move(candidatePredicates);
    return true;
}

ConditionResult ConditionPlan::evaluate(const FactReader& reader, const ConditionTypeLookup& typeLookup) const {
    if (!condition_) return {ConditionTruth::Error, {}, {}, "Condition plan is not configured"};
    Evaluator evaluator{reader, typeLookup, assets_ ? &*assets_ : nullptr, {}, predicates_};
    return evaluator.node(*condition_);
}

ConditionResult ConditionPlan::evaluate(const WorldQueries& queries) const {
    return evaluate([&queries](const FactAddress& address) { return queries.read(address); },
        [&queries](const FactAddress& address) -> std::optional<project::QuestValueKind> {
            const auto* descriptor = queries.describe(address);
            return descriptor ? std::optional<project::QuestValueKind>{descriptor->type} : std::nullopt;
        });
}

} // namespace fuhgame::runtime
