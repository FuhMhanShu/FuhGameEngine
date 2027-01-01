#include <fuhgame/runtime/narrative_facts.hpp>
#include "../project/document_validation.hpp"

namespace fuhgame::runtime {
namespace {
using fuhglgraphics::io::Json;
using project::detail::fail;
using project::detail::stringValue;
using project::detail::numberValue;
using project::detail::objectValue;
using project::detail::arrayValue;

// Copy only the active scalar, never inactive arrays/objects from an SDK Json.
std::optional<Json> canonical(const std::optional<Json>& value) {
    if (!value) return std::nullopt;
    Json scalar;
    scalar.type = value->type;
    switch (scalar.type) {
    case Json::Type::Bool: scalar.boolean = value->boolean; break;
    case Json::Type::Number: scalar.number = value->number; break;
    case Json::Type::String: scalar.str = value->str; break;
    default: break; // caller has validated the scalar
    }
    return scalar;
}

constexpr std::pair<FactScopeKind, const char*> stableScopes[] = {
    {FactScopeKind::Game, "game"}, {FactScopeKind::Level, "level"},
    {FactScopeKind::Region, "region"}, {FactScopeKind::Faction, "faction"},
    {FactScopeKind::Quest, "quest"}, {FactScopeKind::Instance, "instance"},
    {FactScopeKind::Entity, "entity"}
};

const char* scopeName(FactScopeKind kind) noexcept {
    for (const auto& scope : stableScopes) if (scope.first == kind) return scope.second;
    return "";
}

bool decodeAddress(const Json& entry, FactAddress& address) {
    if (!project::detail::exactFields(entry, {"query", "scope", "id", "level", "placement", "subject", "value"}))
        return false;
    for (const auto* key : {"query", "scope", "id", "level", "placement", "subject"})
        if (!entry.at(key).isString()) return false;
    for (const auto& scope : stableScopes) {
        if (entry.at("scope").str != scope.second) continue;
        address = {"narrative", entry.at("query").str,
            {scope.first, entry.at("id").str, entry.at("level").str, entry.at("placement").str},
            entry.at("subject").str};
        return project::narrativeFactKind(address).has_value();
    }
    return false;
}
} // namespace

bool NarrativeFacts::configure(const std::vector<project::NarrativeFactDefinition>& definitions,
                               const std::set<std::string>& assetIds, std::string& error) {
    if (definitions.size() > project::maxNarrativeFacts) return fail(error, "Narrative fact limit exceeded");
    Values candidate;
    for (const auto& definition : definitions) {
        if (!project::validNarrativeFactDefinition(definition, &assetIds))
            return fail(error, "Invalid narrative fact declaration: " + definition.address.subject);
        if (!candidate.emplace(definition.address, canonical(definition.initial)).second)
            return fail(error, "Duplicate narrative fact: " + definition.address.subject);
    }
    // Schema never changes during the run, so descriptor enumeration at a
    // fixed tick need not scan all declared fact addresses.
    std::set<std::pair<std::string, FactScopeKind>> unique;
    std::vector<FactDescriptor> descriptors;
    for (const auto& entry : candidate) {
        const auto& address = entry.first;
        if (unique.emplace(address.query, address.scope.kind).second)
            descriptors.push_back({address.nameSpace, address.query, address.scope.kind, *project::narrativeFactKind(address)});
    }
    auto candidateAssets = definitions.empty() ? std::set<std::string>{} : assetIds;
    defaults_.swap(candidate);
    assets_.swap(candidateAssets);
    descriptors_.swap(descriptors);
    overrides_.clear();
    error.clear();
    return true;
}

const std::optional<Json>& NarrativeFacts::current(const Values::value_type& definition) const {
    const auto changed = overrides_.find(definition.first);
    return changed == overrides_.end() ? definition.second : changed->second;
}

FactResult NarrativeFacts::read(const FactAddress& address) const {
    if (!validFactAddress(address)) return FactResult::missing(FactStatus::InvalidAddress);
    const auto found = defaults_.find(address);
    if (found == defaults_.end()) return FactResult::missing(FactStatus::Unknown);
    const auto& value = current(*found);
    return value ? FactResult::known(*value) : FactResult::missing(FactStatus::Unavailable);
}

bool NarrativeFacts::apply(const std::vector<NarrativeFactWrite>& writes, std::string& error) {
    if (writes.size() > maxWrites) return fail(error, "Narrative write limit exceeded");
    auto candidate = overrides_;
    std::set<FactAddress, project::FactAddressLess> seen;
    for (const auto& write : writes) {
        const auto kind = project::narrativeFactKind(write.address);
        if (!kind || !defaults_.count(write.address) ||
            !seen.insert(write.address).second ||
            (write.value && !project::validQuestValue(*write.value, *kind, &assets_)))
            return fail(error, "Invalid, undeclared or duplicate narrative write: " + write.address.subject);
        candidate[write.address] = canonical(write.value);
    }
    overrides_.swap(candidate);
    error.clear();
    return true;
}

Json NarrativeFacts::snapshot() const {
    auto root = objectValue();
    root.obj["formatVersion"] = numberValue(1);
    auto entries = arrayValue();
    for (const auto& definition : defaults_) {
        const auto& address = definition.first;
        auto entry = objectValue();
        entry.obj["query"] = stringValue(address.query);
        entry.obj["scope"] = stringValue(scopeName(address.scope.kind));
        entry.obj["id"] = stringValue(address.scope.id);
        entry.obj["level"] = stringValue(address.scope.level);
        entry.obj["placement"] = stringValue(address.scope.placement);
        entry.obj["subject"] = stringValue(address.subject);
        const auto& value = current(definition);
        entry.obj["value"] = value ? *value : Json{};
        entries.arr.push_back(std::move(entry));
    }
    root.obj["facts"] = std::move(entries);
    return root;
}

bool NarrativeFacts::restore(const Json& root, std::string& error) {
    if (!project::detail::exactFields(root, {"formatVersion", "facts"}) ||
        !root.at("formatVersion").isNumber() || root.at("formatVersion").number != 1 ||
        !root.at("facts").isArray() || root.at("facts").size() != defaults_.size())
        return fail(error, "Incompatible narrative snapshot version or schema");
    Values candidate;
    for (const auto& entry : root.at("facts").arr) {
        FactAddress address;
        if (!decodeAddress(entry, address) || !defaults_.count(address))
            return fail(error, "Unknown or invalid narrative snapshot address");
        const auto& value = entry.at("value");
        if (!value.isNull() && !project::validQuestValue(value, *project::narrativeFactKind(address), &assets_))
            return fail(error, "Invalid narrative snapshot value: " + address.subject);
        if (!candidate.emplace(address, canonical(value.isNull() ? std::nullopt : std::optional<Json>{value})).second)
            return fail(error, "Duplicate narrative snapshot address: " + address.subject);
    }
    overrides_.swap(candidate);
    error.clear();
    return true;
}

bool NarrativeFacts::fit(const Json& root, std::size_t& gone, std::string& error) {
    if (!project::detail::exactFields(root, {"formatVersion", "facts"}) || !root.at("formatVersion").isNumber() ||
        root.at("formatVersion").number != 1 || !root.at("facts").isArray() || root.at("facts").size() > project::maxNarrativeFacts)
        return fail(error, "Incompatible narrative snapshot version or schema");
    Values candidate;
    std::size_t missing = 0;
    for (const auto& entry : root.at("facts").arr) {
        FactAddress address;
        if (!decodeAddress(entry, address)) return fail(error, "Invalid narrative snapshot address");
        const auto& value = entry.at("value");
        if (!defaults_.count(address) || (!value.isNull() && !project::validQuestValue(value, *project::narrativeFactKind(address), &assets_))) {
            ++missing;
            continue;
        }
        candidate[address] = canonical(value.isNull() ? std::nullopt : std::optional<Json>{value});
    }
    overrides_.swap(candidate);
    gone = missing;
    error.clear();
    return true;
}

bool addNarrativeWorldQueries(WorldQueries& queries, const NarrativeFacts& owner, std::string& error) {
    if (owner.empty()) { error.clear(); return true; }
    auto candidate = queries;
    for (auto descriptor : owner.descriptors()) {
        if (!candidate.add(std::move(descriptor), [&owner](const FactAddress& address) {
            return owner.read(address);
        }, error)) return false;
    }
    queries = std::move(candidate);
    return true;
}

} // namespace fuhgame::runtime
