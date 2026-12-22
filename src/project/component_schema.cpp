#include <fuhgame/project/component_schema.hpp>
#include "document_validation.hpp"

#include <cmath>
#include <utility>

namespace fuhgame::project {
namespace {
using namespace detail;

bool numericKind(FieldKind kind) {
    return kind == FieldKind::Integer || kind == FieldKind::Number || kind == FieldKind::Vec3;
}

bool inRange(double number, const FieldSchema& field) {
    return std::isfinite(number) &&
        (!field.minimum || number >= *field.minimum) &&
        (!field.maximum || number <= *field.maximum);
}

// A 53-bit integer is exact in the shared JSON double representation.
bool validValue(const Json& value, const FieldSchema& field,
                const std::set<std::string>* assetIds) {
    switch (field.kind) {
    case FieldKind::Boolean: return value.isBool();
    case FieldKind::Integer:
        return value.isNumber() && inRange(value.number, field) &&
            std::abs(value.number) <= 9007199254740991.0 && std::trunc(value.number) == value.number;
    case FieldKind::Number: return value.isNumber() && inRange(value.number, field);
    case FieldKind::String:
        // Empty strings are useful default inspector values.
        return value.isString() && (value.str.empty() || validText(value.str, 4096));
    case FieldKind::Vec3:
        if (!value.isArray() || value.arr.size() != 3) return false;
        for (const auto& coordinate : value.arr)
            if (!coordinate.isNumber() || !inRange(coordinate.number, field)) return false;
        return true;
    case FieldKind::AssetId:
        return value.isString() && validId(value.str) &&
            (!assetIds || assetIds->count(value.str) != 0);
    }
    return false;
}

bool validKind(FieldKind kind) {
    switch (kind) {
    case FieldKind::Boolean: case FieldKind::Integer: case FieldKind::Number:
    case FieldKind::String: case FieldKind::Vec3: case FieldKind::AssetId: return true;
    }
    return false;
}
} // namespace

bool ComponentSchemas::add(ComponentSchema schema, ComponentFactory factory, std::string& error, bool nativeModule) {
    error.clear();
    if (!validId(schema.id) || schema.version < 1 || schema.fields.size() > 256)
        return fail(error, "Invalid component schema");
    if (entries_.count(schema.id)) return fail(error, "Duplicate component schema: " + schema.id);
    std::set<std::string> ids;
    for (const auto& field : schema.fields) {
        if (!validId(field.id) || !ids.insert(field.id).second || !validKind(field.kind))
            return fail(error, "Invalid or duplicate field: " + field.id);
        if ((field.minimum || field.maximum) && !numericKind(field.kind))
            return fail(error, "Bounds require numeric field: " + field.id);
        if ((field.minimum && !std::isfinite(*field.minimum)) ||
            (field.maximum && !std::isfinite(*field.maximum)) ||
            (field.minimum && field.maximum && *field.minimum > *field.maximum))
            return fail(error, "Invalid field bounds: " + field.id);
        if (field.defaultValue && !validValue(*field.defaultValue, field, nullptr))
            return fail(error, "Invalid field default: " + field.id);
    }
    const auto id = schema.id;
    entries_.emplace(id, Entry{std::move(schema), std::move(factory), nativeModule});
    return true;
}

const ComponentSchema* ComponentSchemas::find(const std::string& id) const noexcept {
    const auto found = entries_.find(id);
    return found == entries_.end() ? nullptr : &found->second.schema;
}

bool ComponentSchemas::isNativeModule(const std::string& id) const noexcept {
    const auto found = entries_.find(id);
    return found != entries_.end() && found->second.nativeModule;
}

const ComponentFactory* ComponentSchemas::factory(const std::string& id) const noexcept {
    const auto found = entries_.find(id);
    return found == entries_.end() || !found->second.factory ? nullptr : &found->second.factory;
}

bool ComponentSchemas::normalize(const std::string& id, int version, const Json& fields,
                                 const std::set<std::string>& assetIds, Json& output,
                                 std::string& error) const {
    error.clear();
    const auto* schema = find(id);
    if (!schema) return fail(error, "Unknown component: " + id);
    if (version != schema->version) return fail(error, "Unsupported component version: " + id);
    if (!fields.isObject()) return fail(error, "Component fields must be an object: " + id);
    if (fields.size() > schema->fields.size()) return fail(error, "Unknown component field: " + id);
    Json candidate = objectValue();
    for (const auto& field : schema->fields) {
        const auto* supplied = fields.find(field.id);
        if (!supplied && field.defaultValue) supplied = &*field.defaultValue;
        if (!supplied) return fail(error, "Missing field: " + id + "." + field.id);
        if (!validValue(*supplied, field, &assetIds))
            return fail(error, "Invalid field or asset reference: " + id + "." + field.id);
        candidate.obj.emplace(field.id, *supplied);
    }
    for (const auto& member : fields.obj)
        if (!candidate.contains(member.first))
            return fail(error, "Unknown field: " + id + "." + member.first);
    output = std::move(candidate);
    return true;
}

} // namespace fuhgame::project
