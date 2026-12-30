#include <fuhgame/runtime/condition_native_adapter.hpp>

#include <iostream>
#include <stdexcept>

using namespace fuhgame;
using namespace fuhgame::project;
using namespace fuhgame::runtime;
using fuhglgraphics::io::Json;

namespace {
Json integer(double n) { Json value; value.type = Json::Type::Number; value.number = n; return value; }
Json string(const char* s) { Json value; value.type = Json::Type::String; value.str = s; return value; }
Condition predicate(std::string id, int version, std::map<std::string, ConditionOperand> arguments) {
    Condition node; node.kind = ConditionKind::Predicate;
    node.predicate = ConditionPredicate{std::move(id), version, std::move(arguments)};
    return node;
}
Condition combine(ConditionKind kind, std::vector<Condition> children) {
    Condition node; node.kind = kind; node.children = std::move(children); return node;
}
Condition status(FactAddress address, FactStatus expected) {
    Condition node; node.kind = ConditionKind::Status; node.status = ConditionStatusCheck{std::move(address), expected}; return node;
}
}

int main() {
    std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    using K = QuestValueKind; using T = ConditionTruth;
    const FactAddress reputation{"narrative", "integer", {FactScopeKind::Faction, "north", {}, {}}, "reputation"};
    const FactAddress target{"native.sample", "ready", {FactScopeKind::DynamicEntity, "inc-1", "town", {}, "native.sample"}, "self"};
    const ConditionPredicateDescriptor threshold{"native.sample.threshold", 2, {{"actual", K::Integer}, {"minimum", K::Integer}}};
    const ConditionPredicateDescriptor explode{"native.sample.explode", 1, {}};
    NativeModule module;
    module.id = "native.sample";
    unsigned calls = 0, failures = 0;
    module.conditionPredicates = {
        {threshold, [&](const auto& args) { ++calls; return args.at("actual").number >= args.at("minimum").number; }},
        {explode, [&](const auto&) -> bool { ++failures; throw std::runtime_error("diagnostic"); }}
    };
    NativeModuleCatalog catalog;
    CHECK(catalog.add(module, error) && calls == 0 && failures == 0);
    NativeModule invalid; invalid.id = "native.other"; invalid.conditionPredicates = module.conditionPredicates;
    CHECK(!catalog.add(invalid, error)); // exact module namespace
    invalid.id = "native.sample.nested"; invalid.conditionPredicates = {{{"native.sample.nested.child.deep", 1, {}}, [](const auto&) { return true; }}};
    CHECK(!catalog.add(invalid, error));
    invalid.conditionPredicates = {{{"native.sample.nested.valid", 1, {}}, {}}};
    CHECK(!catalog.add(invalid, error)); // missing callback
    invalid.conditionPredicates.front().callback = [](const auto&) { return true; };
    invalid.conditionPredicates.push_back(invalid.conditionPredicates.front());
    CHECK(!catalog.add(invalid, error)); // duplicate descriptor

    Manifest manifest;
    manifest.modules = {"native.sample"};
    ConditionRegistry registry;
    CHECK(buildConditionRegistry(catalog, manifest, registry, error) && registry.schemas().descriptors().size() == 2);
    const auto* schema = registry.schemas().find(threshold.id);
    CHECK(schema && schema->version == 2 && schema->parameters.at("minimum") == K::Integer);
    manifest.modules = {"native.missing"};
    CHECK(!buildConditionRegistry(catalog, manifest, registry, error) && registry.schemas().find(threshold.id));
    manifest.modules = {"native.sample", "native.sample"};
    CHECK(!buildConditionRegistry(catalog, manifest, registry, error) && registry.schemas().find(threshold.id));
    manifest.modules = {};
    ConditionRegistry empty;
    CHECK(buildConditionRegistry(catalog, manifest, empty, error) && empty.schemas().descriptors().empty());
    CHECK(calls == 0 && failures == 0);
    CHECK(!registry.add(threshold, [](const auto&) { return false; }, error));
    CHECK(!registry.add({"native.sample.invalid", 0, {}}, [](const auto&) { return false; }, error));
    CHECK(!registry.add({"native.sample.invalid", 1, {{"bad", static_cast<K>(99)}}}, [](const auto&) { return true; }, error));

    ConditionDocument document;
    Condition compare; compare.kind = ConditionKind::Compare;
    compare.comparison = ConditionComparison{K::Integer, ComparisonOperator::GreaterEqual, reputation, integer(8)};
    document.root = combine(ConditionKind::All, {
        compare, predicate(threshold.id, 2, {{"actual", reputation}, {"minimum", integer(10)}}),
        combine(ConditionKind::Any, {status(target, FactStatus::Unloaded), predicate(explode.id, 1, {})})});
    std::string encoded;
    CHECK(encodeConditionDocument(document, encoded, error, registry.schemas()));
    CHECK(calls == 0 && failures == 0);
    ConditionDocument decoded;
    CHECK(decodeConditionDocument(encoded, decoded, error, registry.schemas()));
    std::string roundtrip;
    CHECK(encodeConditionDocument(decoded, roundtrip, error, registry.schemas()) && roundtrip == encoded);
    CHECK(decoded.root.children[2].children[0].status->address.scope.owner == "native.sample");
    CHECK(!decodeConditionDocument(encoded, decoded, error)); // unknown predicate, no implicit loading
    CHECK(encodeConditionDocument(decoded, roundtrip, error, registry.schemas()) && roundtrip == encoded);

    ConditionPlan plan;
    CHECK(plan.configure(decoded.root, error, std::nullopt, registry) && plan.dependencies().size() == 2);
    unsigned reads = 0;
    FactStatus memoryStatus = FactStatus::Value;
    double reputationValue = 15;
    FactStatus targetStatus = FactStatus::Unloaded;
    const FactReader reader = [&](const FactAddress& address) {
        ++reads;
        if (address.subject == "reputation") return memoryStatus == FactStatus::Value ?
            FactResult::known(integer(reputationValue)) : FactResult::missing(memoryStatus);
        return FactResult::missing(targetStatus);
    };
    CHECK(plan.evaluate(reader).truth == T::True && calls == 1 && reads == 2 && failures == 0);
    reputationValue = 9;
    CHECK(plan.evaluate(reader).truth == T::False && calls == 2 && reads == 3 && failures == 0);
    memoryStatus = FactStatus::Unavailable;
    CHECK(plan.evaluate(reader).truth == T::Indeterminate && calls == 2); // predicate not called on missing input
    memoryStatus = FactStatus::Value; reputationValue = 15; targetStatus = FactStatus::Destroyed;
    CHECK(plan.evaluate(reader).truth == T::Error && failures == 1);
    CHECK(plan.configure(predicate(threshold.id, 3, {{"actual", reputation}, {"minimum", integer(10)}}), error,
        std::nullopt, registry) == false);
    CHECK(plan.evaluate(reader).truth == T::Error && failures == 2); // retained prior plan

    // Strict document codec, unchanged output on failures and no callbacks.
    for (const auto* malformed : {
        R"({"formatVersion":2,"root":{"kind":"all","children":[]}})",
        R"({"formatVersion":1,"formatVersion":1,"root":{"kind":"all","children":[]}})",
        R"({"formatVersion":1,"root":{"kind":"not","children":[]}})",
        R"({"formatVersion":1,"root":{"kind":"compare","type":"integer","operator":"eq","left":{"literal":true},"right":{"literal":1}}})",
        R"({"formatVersion":1,"root":{"kind":"compare","type":"integer","operator":"eq","left":{"literal":1,"\u006citeral":2},"right":{"literal":1}}})",
        R"({"formatVersion":1,"root":{"kind":"predicate","id":"native.sample.threshold","version":2.5,"arguments":{}}})",
        R"({"formatVersion":1,"root":{"kind":"predicate","id":"native.sample.threshold","version":2,"arguments":{"actual":{"literal":1},"wrong":{"literal":1}}}})",
        R"({"formatVersion":1,"root":{"kind":"predicate","id":"native.sample.explode","version":1,"arguments":{},"script":"x"}})"
    }) {
        CHECK(!decodeConditionDocument(malformed, decoded, error, registry.schemas()));
        CHECK(encodeConditionDocument(decoded, roundtrip, error, registry.schemas()) && roundtrip == encoded);
    }
    CHECK(!decodeConditionDocument(std::string(ConditionDocument::maxDocumentBytes + 1, ' '), decoded, error, registry.schemas()));
    auto broken = document; broken.formatVersion = 2;
    CHECK(!encodeConditionDocument(broken, encoded, error, registry.schemas()) && encoded == roundtrip);
    broken = document; broken.root.children[0].predicate = ConditionPredicate{};
    CHECK(!encodeConditionDocument(broken, encoded, error, registry.schemas()) && encoded == roundtrip);
    ConditionDocument asset;
    asset.root.kind = ConditionKind::Compare;
    asset.root.comparison = ConditionComparison{K::AssetId, ComparisonOperator::Equal, string("letter"), string("letter")};
    const std::set<std::string> assets{"letter"}, absent;
    std::string assetText;
    CHECK(encodeConditionDocument(asset, assetText, error, {}, &assets));
    CHECK(!decodeConditionDocument(assetText, decoded, error, {}, &absent));
    CHECK(decodeConditionDocument(assetText, decoded, error, {}, &assets));
    CHECK(plan.configure(decoded.root, error, assets) && plan.evaluate(FactReader{}).truth == T::True);

    // Every stable scope round-trips, including authored and run-local IDs.
    for (const auto& scope : {FactScope{}, FactScope{FactScopeKind::Level, "town", {}, {}},
         FactScope{FactScopeKind::Region, "north", {}, {}}, FactScope{FactScopeKind::Faction, "north", {}, {}},
         FactScope{FactScopeKind::Quest, "story", {}, {}}, FactScope{FactScopeKind::Instance, "1", {}, {}},
         FactScope{FactScopeKind::Entity, "guard", "town", "gate"},
         FactScope{FactScopeKind::DynamicEntity, "a", "town", {}, "native.sample"},
         FactScope{FactScopeKind::SpawnedNpc, "1-1", "town", {}}}) {
        ConditionDocument single; single.root = status({"sample", "flag", scope, "self"}, FactStatus::Value);
        std::string text, again;
        CHECK(encodeConditionDocument(single, text, error) && decodeConditionDocument(text, decoded, error) &&
              encodeConditionDocument(decoded, again, error) && again == text);
    }
    ConditionRegistry isolated;
    CHECK(isolated.add({"native.sample.clean", 1, {{"value", K::Integer}}},
        [](const auto& args) { return !args.at("value").boolean && args.at("value").number == 4; }, error));
    auto noisy = integer(4); noisy.boolean = true;
    CHECK(plan.configure(predicate("native.sample.clean", 1, {{"value", noisy}}), error, std::nullopt, isolated));
    CHECK(plan.evaluate(FactReader{}).truth == T::True);

    // Registry capacity is checked over the entire manifest selection.
    NativeModule full; full.id = "native.full";
    for (std::size_t n = 0; n < ConditionPredicateSchemas::maxDescriptors; ++n)
        full.conditionPredicates.push_back({{"native.full.p-" + std::to_string(n), 1, {}}, [](const auto&) { return true; }});
    CHECK(catalog.add(full, error));
    manifest.modules = {full.id, module.id};
    CHECK(!buildConditionRegistry(catalog, manifest, registry, error) && registry.schemas().find(threshold.id));
    ConditionPredicateSchemas bounded;
    for (std::size_t n = 0; n < ConditionPredicateSchemas::maxDescriptors; ++n)
        CHECK(bounded.add({"native.sample.p-" + std::to_string(n), 1, {}}, error));
    CHECK(!bounded.add({"native.sample.extra", 1, {}}, error));
    std::cout << "Condition documents: strict round-trip, selected registry, typed callbacks, dependencies and rollback OK\n";
    return 0;
}
