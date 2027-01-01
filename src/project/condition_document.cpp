#include <fuhgame/project/condition.hpp>
#include "document_validation.hpp"

#include <cmath>
#include <limits>

namespace fuhgame::project {
namespace {
using detail::fail;
using detail::stringValue;
using detail::numberValue;
using detail::objectValue;
using detail::arrayValue;
using detail::exactFields;
using fuhglgraphics::io::Json;

// Stable tokens shared by encoder and decoder, not localized labels.
constexpr std::pair<ConditionKind, const char*> kinds[] = {
    {ConditionKind::All, "all"}, {ConditionKind::Any, "any"}, {ConditionKind::Not, "not"},
    {ConditionKind::Compare, "compare"}, {ConditionKind::Status, "status"}, {ConditionKind::Predicate, "predicate"}
};
constexpr std::pair<QuestValueKind, const char*> types[] = {
    {QuestValueKind::Boolean, "boolean"}, {QuestValueKind::Integer, "integer"},
    {QuestValueKind::Number, "number"}, {QuestValueKind::String, "string"}, {QuestValueKind::AssetId, "asset-id"}
};
constexpr std::pair<ComparisonOperator, const char*> operators[] = {
    {ComparisonOperator::Equal, "eq"}, {ComparisonOperator::NotEqual, "ne"},
    {ComparisonOperator::Less, "lt"}, {ComparisonOperator::LessEqual, "le"},
    {ComparisonOperator::Greater, "gt"}, {ComparisonOperator::GreaterEqual, "ge"}
};
constexpr std::pair<FactStatus, const char*> statuses[] = {
    {FactStatus::Value, "value"}, {FactStatus::Unknown, "unknown"}, {FactStatus::Unloaded, "unloaded"},
    {FactStatus::Destroyed, "destroyed"}, {FactStatus::Unavailable, "unavailable"}
};
constexpr std::pair<FactScopeKind, const char*> scopes[] = {
    {FactScopeKind::Game, "game"}, {FactScopeKind::Level, "level"}, {FactScopeKind::Region, "region"},
    {FactScopeKind::Faction, "faction"}, {FactScopeKind::Quest, "quest"}, {FactScopeKind::Instance, "instance"},
    {FactScopeKind::Entity, "entity"}, {FactScopeKind::DynamicEntity, "dynamic-entity"}, {FactScopeKind::SpawnedNpc, "spawned-npc"}
};

template<class Enum, std::size_t N>
bool token(const Json& value, const std::pair<Enum, const char*> (&table)[N], Enum& output) {
    if (!value.isString()) return false;
    for (const auto& entry : table) if (value.str == entry.second) { output = entry.first; return true; }
    return false;
}
template<class Enum, std::size_t N>
Json token(Enum value, const std::pair<Enum, const char*> (&table)[N]) {
    for (const auto& entry : table) if (value == entry.first) return stringValue(entry.second);
    return {}; // impossible for validated documents
}

bool decodeAddress(const Json& value, FactAddress& out) {
    if (!exactFields(value, {"namespace", "query", "scope", "subject"})) return false;
    const auto& scope = value.at("scope");
    if (!exactFields(scope, {"kind", "id", "level", "placement", "owner"}) ||
        !token(scope.at("kind"), scopes, out.scope.kind)) return false;
    for (const auto* field : {"namespace", "query", "subject"})
        if (!value.at(field).isString()) return false;
    for (const auto* field : {"id", "level", "placement", "owner"})
        if (!scope.at(field).isString()) return false;
    out.nameSpace = value.at("namespace").str;
    out.query = value.at("query").str;
    out.subject = value.at("subject").str;
    out.scope.id = scope.at("id").str;
    out.scope.level = scope.at("level").str;
    out.scope.placement = scope.at("placement").str;
    out.scope.owner = scope.at("owner").str;
    return validFactAddress(out);
}

Json encodeAddress(const FactAddress& address) {
    auto scope = objectValue();
    scope.obj = {{"kind", token(address.scope.kind, scopes)}, {"id", stringValue(address.scope.id)},
        {"level", stringValue(address.scope.level)}, {"placement", stringValue(address.scope.placement)},
        {"owner", stringValue(address.scope.owner)}};
    auto value = objectValue();
    value.obj = {{"namespace", stringValue(address.nameSpace)}, {"query", stringValue(address.query)},
        {"scope", std::move(scope)}, {"subject", stringValue(address.subject)}};
    return value;
}

bool decodeOperand(const Json& input, ConditionOperand& operand) {
    if (exactFields(input, {"literal"})) {
        const auto& value = input.at("literal");
        if (!value.isBool() && !value.isNumber() && !value.isString()) return false;
        operand = value;
        return true;
    }
    FactAddress address;
    if (!exactFields(input, {"fact"}) || !decodeAddress(input.at("fact"), address)) return false;
    operand = std::move(address);
    return true;
}

Json encodeOperand(const ConditionOperand& operand) {
    auto value = objectValue();
    if (const auto* literal = std::get_if<Json>(&operand)) value.obj["literal"] = *literal;
    else value.obj["fact"] = encodeAddress(std::get<FactAddress>(operand));
    return value;
}

bool decodeNode(const Json& value, Condition& node, std::size_t depth, std::size_t& count, std::string& error) {
    if (depth > Condition::maxDepth || ++count > Condition::maxNodes)
        return fail(error, "Condition document tree limit exceeded");
    if (!value.isObject() || !token(value.at("kind"), kinds, node.kind))
        return fail(error, "Unknown condition document node kind");
    switch (node.kind) {
    case ConditionKind::All: case ConditionKind::Any: case ConditionKind::Not: {
        const auto& children = value.at("children");
        if (!exactFields(value, {"kind", "children"}) || !children.isArray() ||
            children.size() > Condition::maxNodes - count)
            return fail(error, "Invalid condition document composite");
        for (const auto& entry : children.arr) {
            Condition child;
            if (!decodeNode(entry, child, depth + 1, count, error)) return false;
            node.children.push_back(std::move(child));
        }
        return true;
    }
    case ConditionKind::Compare: {
        ConditionComparison comparison;
        if (!exactFields(value, {"kind", "type", "operator", "left", "right"}) ||
            !token(value.at("type"), types, comparison.type) || !token(value.at("operator"), operators, comparison.operation) ||
            !decodeOperand(value.at("left"), comparison.left) || !decodeOperand(value.at("right"), comparison.right))
            return fail(error, "Invalid condition document comparison");
        node.comparison = std::move(comparison);
        return true;
    }
    case ConditionKind::Status: {
        ConditionStatusCheck check;
        if (!exactFields(value, {"kind", "fact", "expected"}) ||
            !decodeAddress(value.at("fact"), check.address) || !token(value.at("expected"), statuses, check.expected))
            return fail(error, "Invalid condition document status check");
        node.status = std::move(check);
        return true;
    }
    case ConditionKind::Predicate: {
        const auto& version = value.at("version");
        const auto& arguments = value.at("arguments");
        if (!exactFields(value, {"kind", "id", "version", "arguments"}) || !value.at("id").isString() ||
            !version.isNumber() || !std::isfinite(version.number) || version.number < 1 ||
            version.number > std::numeric_limits<int>::max() || std::trunc(version.number) != version.number ||
            !arguments.isObject() || arguments.size() > ConditionPredicateSchemas::maxParameters)
            return fail(error, "Invalid condition document predicate");
        ConditionPredicate predicate;
        predicate.id = value.at("id").str;
        predicate.version = static_cast<int>(version.number);
        for (const auto& argument : arguments.obj) {
            ConditionOperand operand;
            if (!detail::validId(argument.first) || !decodeOperand(argument.second, operand))
                return fail(error, "Invalid condition document predicate argument");
            predicate.arguments.emplace(argument.first, std::move(operand));
        }
        node.predicate = std::move(predicate);
        return true;
    }
    }
    return fail(error, "Invalid condition document node");
}

Json encodeNode(const Condition& node) {
    auto value = objectValue();
    value.obj["kind"] = token(node.kind, kinds);
    switch (node.kind) {
    case ConditionKind::All: case ConditionKind::Any: case ConditionKind::Not: {
        auto children = arrayValue();
        for (const auto& child : node.children) children.arr.push_back(encodeNode(child));
        value.obj["children"] = std::move(children);
        break;
    }
    case ConditionKind::Compare:
        value.obj["type"] = token(node.comparison->type, types);
        value.obj["operator"] = token(node.comparison->operation, operators);
        value.obj["left"] = encodeOperand(node.comparison->left);
        value.obj["right"] = encodeOperand(node.comparison->right);
        break;
    case ConditionKind::Status:
        value.obj["fact"] = encodeAddress(node.status->address);
        value.obj["expected"] = token(node.status->expected, statuses);
        break;
    case ConditionKind::Predicate: {
        value.obj["id"] = stringValue(node.predicate->id);
        value.obj["version"] = numberValue(node.predicate->version);
        auto arguments = objectValue();
        for (const auto& entry : node.predicate->arguments) arguments.obj[entry.first] = encodeOperand(entry.second);
        value.obj["arguments"] = std::move(arguments);
        break;
    }
    }
    return value;
}
} // namespace

bool decodeConditionDocument(const std::string& text, ConditionDocument& output, std::string& error,
    const ConditionPredicateSchemas& schemas, const std::set<std::string>* assetIds) {
    if (text.size() > ConditionDocument::maxDocumentBytes) return fail(error, "Condition document exceeds byte limit");
    Json root;
    if (!fuhglgraphics::io::parseJson(text, root, &error) || !detail::uniqueObjectKeys(text, error)) return false;
    return decodeConditionValue(root, output, error, schemas, assetIds);
}

namespace {
bool decodeValue(const Json& root, ConditionDocument& output, std::string& error,
    const ConditionPredicateSchemas* schemas, const std::set<std::string>* assetIds) {
    if (!exactFields(root, {"formatVersion", "root"}) || !root.at("formatVersion").isNumber() ||
        root.at("formatVersion").number != 1)
        return fail(error, "Unsupported condition document format or fields");
    ConditionDocument candidate;
    std::size_t count = 0;
    std::vector<FactAddress> dependencies;
    if (!decodeNode(root.at("root"), candidate.root, 1, count, error)) return false;
    if (schemas ? !validateCondition(candidate.root, dependencies, error, assetIds, *schemas) :
                  !validateConditionStructure(candidate.root, dependencies, error, assetIds)) return false;
    // Serialize only the bounded validated tree, not arbitrary supplied JSON.
    auto canonical = objectValue();
    canonical.obj["formatVersion"] = numberValue(1);
    canonical.obj["root"] = encodeNode(candidate.root);
    if (fuhglgraphics::io::writeJson(canonical, 0).size() > ConditionDocument::maxDocumentBytes)
        return fail(error, "Condition document exceeds byte limit");
    output = std::move(candidate);
    return true;
}

} // namespace

bool decodeFactAddress(const Json& value, FactAddress& output) {
    FactAddress candidate;
    if (!decodeAddress(value, candidate)) return false;
    output = std::move(candidate);
    return true;
}

Json encodeFactAddress(const FactAddress& address) { return encodeAddress(address); }

bool decodeConditionValue(const Json& root, ConditionDocument& output, std::string& error,
    const ConditionPredicateSchemas& schemas, const std::set<std::string>* assetIds) {
    return decodeValue(root, output, error, &schemas, assetIds);
}

bool decodeConditionStructure(const Json& root, ConditionDocument& output, std::string& error,
                              const std::set<std::string>* assetIds) {
    return decodeValue(root, output, error, nullptr, assetIds);
}

bool encodeConditionDocument(const ConditionDocument& document, std::string& output, std::string& error,
    const ConditionPredicateSchemas& schemas, const std::set<std::string>* assetIds) {
    if (document.formatVersion != 1) return fail(error, "Unsupported condition document version");
    std::vector<FactAddress> dependencies;
    if (!validateCondition(document.root, dependencies, error, assetIds, schemas)) return false;
    auto root = objectValue();
    root.obj["formatVersion"] = numberValue(1);
    root.obj["root"] = encodeNode(document.root);
    auto text = fuhglgraphics::io::writeJson(root, 0);
    if (text.size() > ConditionDocument::maxDocumentBytes) return fail(error, "Condition document exceeds byte limit");
    output.swap(text);
    return true;
}

} // namespace fuhgame::project
