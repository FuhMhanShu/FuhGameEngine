#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/hud/comfort.hpp>
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <set>
#include <utility>

namespace fuhgame::project {
namespace {

bool nativeId(const std::string& id) noexcept {
    return id.compare(0, 7, "native.") == 0;
}

// Both registration and activation use the original schema/schedule
// validators. Activation additionally checks collisions with other modules
// and built-in components, without altering the caller's live registrations.
bool appendModule(const NativeModule& module, ComponentSchemas& schemas,
                  entity::SystemSchedule& schedule, std::string& error) {
    for (const auto& component : module.components) {
        if (!component.factory)
            return detail::fail(error, "Native module " + module.id + " has no factory for " + component.schema.id);
        if (!schemas.add(component.schema, component.factory, error, true)) {
            error = "Native module " + module.id + ": " + error;
            return false;
        }
    }
    for (const auto& system : module.systems) {
        if (!detail::validId(system.info.name) || system.info.phase != entity::Phase::Fixed ||
            !schedule.add(system.info, system.callback)) {
            return detail::fail(error, "Invalid or duplicate fixed system in native module " +
                                       module.id + ": " + system.info.name);
        }
    }
    return true;
}

bool appendQuestNodes(const NativeModule& module, QuestNodeRegistry& registry, std::string& error) {
    const auto namespacePrefix = module.id + ".";
    for (const auto& descriptor : module.questNodes) {
        if (descriptor.id.compare(0, namespacePrefix.size(), namespacePrefix) != 0 ||
            descriptor.id.size() == namespacePrefix.size())
            return detail::fail(error, "Quest descriptor must belong to native module " + module.id + ": " + descriptor.id);
        if (!registry.add(descriptor, error)) return false;
    }
    for (const auto& event : module.questEvents) {
        if (event.id.compare(0, namespacePrefix.size(), namespacePrefix) != 0)
            return detail::fail(error, "Quest event must belong to native module " + module.id + ": " + event.id);
        if (!registry.addEvent(event, error)) return false;
    }
    for (const auto& [id, strategy] : module.questStrategies) {
        if (!strategy || id.compare(0, namespacePrefix.size(), namespacePrefix) != 0)
            return detail::fail(error, "Quest strategy must belong to native module " + module.id + ": " + id);
        if (!registry.addStrategy(id, error)) return false;
    }
    for (const auto& [id, reader] : module.questObjectiveReaders) {
        const auto descriptor = std::find_if(module.questNodes.begin(), module.questNodes.end(),
            [&](const auto& candidate) { return candidate.id == id; });
        if (!reader || descriptor == module.questNodes.end() || descriptor->kind != "objective")
            return detail::fail(error, "Quest objective reader requires an owned objective descriptor: " + id);
    }
    return true;
}

// Namespace ownership is exact (not a prefix), so nested module IDs cannot
// claim another module's query. Scope is part of the descriptor identity.
bool appendWorldQueries(const NativeModule& module, std::vector<NativeWorldQuery>& output, std::string& error) {
    for (const auto& query : module.worldQueries) {
        const auto& d = query.descriptor;
        if (d.nameSpace != module.id || !validFactDescriptor(d) || !query.reader)
            return detail::fail(error, "Invalid or foreign world query in native module " + module.id);
        if (d.scope == FactScopeKind::SpawnedNpc)
            return detail::fail(error, "Spawned NPC scope is reserved for host queries: " + module.id);
        if (d.scope == FactScopeKind::DynamicEntity && !module.dynamicEntityResolver)
            return detail::fail(error, "Dynamic entity query requires an owned resolver: " + module.id);
        if (output.size() >= maxNativeWorldQueries)
            return detail::fail(error, "Native world query limit exceeded");
        if (std::any_of(output.begin(), output.end(), [&](const auto& old) {
            return old.descriptor.nameSpace == d.nameSpace && old.descriptor.query == d.query && old.descriptor.scope == d.scope;
        })) return detail::fail(error, "Duplicate native world query: " + d.nameSpace + "." + d.query);
        output.push_back(query);
    }
    return true;
}

bool appendFactDependencies(const NativeModule& module, std::set<FactAddress, FactAddressLess>& output,
                            std::string& error) {
    if (module.worldFactDependencies.size() > maxWorldFactDependencies)
        return detail::fail(error, "Native world fact dependency limit exceeded: " + module.id);
    for (const auto& address : module.worldFactDependencies) {
        if (!validFactAddress(address))
            return detail::fail(error, "Invalid native world fact dependency: " + module.id);
        output.insert(address);
        if (output.size() > maxWorldFactDependencies)
            return detail::fail(error, "Selected world fact dependency limit exceeded");
    }
    return true;
}
bool appendNarrativeFacts(const NativeModule& module,
    std::map<FactAddress, NarrativeFactDefinition, FactAddressLess>& output,
    const std::set<std::string>* assetIds, std::string& error) {
    if (module.narrativeFacts.size() > maxNarrativeFacts)
        return detail::fail(error, "Native narrative fact limit exceeded: " + module.id);
    for (const auto& definition : module.narrativeFacts) {
        if (!validNarrativeFactDefinition(definition, assetIds))
            return detail::fail(error, "Invalid native narrative fact: " + module.id);
        if (!output.emplace(definition.address, definition).second)
            return detail::fail(error, "Duplicate narrative fact: " + definition.address.subject);
        if (output.size() > maxNarrativeFacts)
            return detail::fail(error, "Selected narrative fact limit exceeded");
    }
    return true;
}
bool appendConditionPredicates(const NativeModule& module, ConditionPredicateSchemas& schemas,
                               std::vector<NativeConditionPredicate>& output, std::string& error) {
    for (const auto& predicate : module.conditionPredicates) {
        const auto& id = predicate.descriptor.id;
        // The last segment belongs to the exact module, not a nested module.
        const auto prefix = module.id + ".";
        if (!predicate.callback || id.compare(0, prefix.size(), prefix) != 0 ||
            id.size() <= prefix.size() || id.find('.', prefix.size()) != std::string::npos)
            return detail::fail(error, "Invalid or foreign condition predicate: " + id);
        if (!schemas.add(predicate.descriptor, error)) return false;
        output.push_back(predicate);
    }
    return true;
}
bool appendBuiltinActionSchemas(ActionSchemas& schemas, std::string& error) {
    for (const auto& descriptor : narrativeActionDescriptors())
        if (!schemas.add(descriptor.action, error)) return false;
    for (const auto& descriptor : legacyStateActionDescriptors())
        if (!schemas.add(descriptor.action, error)) return false;
    for (const auto& descriptor : hostRequestActionDescriptors())
        if (!schemas.add(descriptor.action, error)) return false;
    return true;
}

bool appendActions(const NativeModule& module, ActionSchemas& schemas,
                   std::vector<NativeAction>* bindings, std::string& error) {
    const auto prefix = module.id + ".";
    for (const auto& action : module.actions) {
        const auto& id = action.descriptor.id;
        // Exact ownership: native.foo may not register native.foo.bar.action.
        if (!action.callback || id.compare(0, prefix.size(), prefix) != 0 ||
            id.size() <= prefix.size() || id.find('.', prefix.size()) != std::string::npos)
            return detail::fail(error, "Invalid or foreign native action: " + id);
        if (!schemas.add(action.descriptor, error)) return false;
        if (bindings) bindings->push_back(action);
    }
    return true;
}
} // namespace

bool hasNativeModules(const Manifest& manifest) noexcept {
    return std::any_of(manifest.modules.begin(), manifest.modules.end(), nativeId);
}

bool NativeModuleCatalog::add(NativeModule module, std::string& error) {
    error.clear();
    if (!nativeId(module.id) || module.id.size() <= 7 || !detail::validId(module.id))
        return detail::fail(error, "Invalid native module ID: " + module.id);
    if (modules_.count(module.id))
        return detail::fail(error, "Duplicate native module: " + module.id);
    ComponentSchemas validationSchemas;
    entity::SystemSchedule validationSchedule;
    QuestNodeRegistry validationQuestNodes;
    std::vector<NativeWorldQuery> validationWorldQueries;
    std::set<FactAddress, FactAddressLess> validationDependencies;
    std::map<FactAddress, NarrativeFactDefinition, FactAddressLess> validationNarrativeFacts;
    ConditionPredicateSchemas validationConditionSchemas;
    std::vector<NativeConditionPredicate> validationPredicates;
    ActionSchemas validationActionSchemas;
    if (!appendModule(module, validationSchemas, validationSchedule, error) ||
        !appendQuestNodes(module, validationQuestNodes, error) ||
        !appendWorldQueries(module, validationWorldQueries, error) ||
        !appendFactDependencies(module, validationDependencies, error) ||
        !appendNarrativeFacts(module, validationNarrativeFacts, nullptr, error) ||
        !appendConditionPredicates(module, validationConditionSchemas, validationPredicates, error) ||
        !appendBuiltinActionSchemas(validationActionSchemas, error) ||
        !appendActions(module, validationActionSchemas, nullptr, error)) return false;
    const auto id = module.id;
    modules_.emplace(id, std::move(module));
    return true;
}

bool NativeModuleCatalog::activate(const Manifest& manifest, ComponentSchemas& schemas,
                                   std::unique_ptr<entity::SystemSchedule>& schedule,
                                   std::string& error) const {
    NativeModuleRun candidate;
    if (!activate(manifest, schemas, candidate, error)) return false;
    schedule = std::move(candidate.schedule_);
    return true;
}

bool NativeModuleCatalog::activate(const Manifest& manifest, ComponentSchemas& schemas,
                                   NativeModuleRun& run, std::string& error) const {
    error.clear();
    QuestNodeRegistry selectedQuestNodes;
    std::vector<FactAddress> selectedDependencies;
    std::vector<NarrativeFactDefinition> selectedNarrativeFacts;
    std::vector<NativeConditionPredicate> selectedPredicates;
    ActionSchemas selectedActionSchemas;
    if (!questNodes(manifest, selectedQuestNodes, error) ||
        !worldFactDependencies(manifest, selectedDependencies, error) ||
        !narrativeFacts(manifest, selectedNarrativeFacts, error) ||
        !conditionPredicates(manifest, selectedPredicates, error) ||
        !actionSchemas(manifest, selectedActionSchemas, error)) return false;
    auto candidateSchemas = schemas;
    NativeModuleRun candidate;
    candidate.questNodes_ = std::move(selectedQuestNodes);
    candidate.schedule_ = std::make_unique<entity::SystemSchedule>();
    std::set<std::string> selected;
    for (const auto& id : manifest.modules) {
        if (!nativeId(id)) continue;
        if (!selected.insert(id).second)
            return detail::fail(error, "Duplicate native module selection: " + id);
        const auto module = modules_.find(id);
        if (module == modules_.end())
            return detail::fail(error, "Native module is not registered by this host: " + id);
        if (!appendModule(module->second, candidateSchemas, *candidate.schedule_, error) ||
            !appendWorldQueries(module->second, candidate.worldQueries_, error)) return false;
        candidate.ids_.push_back(id);
        if (module->second.dynamicEntityResolver) candidate.dynamicEntityResolvers_[id] = module->second.dynamicEntityResolver;
        candidate.questObjectiveReaders_.insert(module->second.questObjectiveReaders.begin(), module->second.questObjectiveReaders.end());
        if (module->second.state.save && module->second.state.load) candidate.states_[id] = module->second.state;
        candidate.openDoors_ = candidate.openDoors_ || module->second.openDoors;
        if (module->second.hud && !candidate.readHud_) { candidate.readHud_ = module->second.hud; candidate.hudPictures_ = module->second.hudPictures; candidate.hudFont_ = module->second.hudFont; }
        if (module->second.readout) candidate.readouts_.emplace_back(id, module->second.readout);
    }
    schemas = std::move(candidateSchemas);
    run = std::move(candidate);
    return true;
}

bool NativeModuleCatalog::questNodes(const Manifest& manifest, QuestNodeRegistry& output, std::string& error) const {
    error.clear();
    QuestNodeRegistry candidate;
    std::set<std::string> selected;
    for (const auto& id : manifest.modules) {
        if (!nativeId(id)) continue;
        if (!selected.insert(id).second)
            return detail::fail(error, "Duplicate native module selection: " + id);
        const auto module = modules_.find(id);
        if (module == modules_.end())
            return detail::fail(error, "Native module is not registered by this host: " + id);
        if (!appendQuestNodes(module->second, candidate, error)) return false;
        // Modules were validated on registration; publish selected data-only
        // predicate schemas through the same loader/editor registry.
        for (const auto& predicate : module->second.conditionPredicates)
            if (!candidate.addPredicate(predicate.descriptor, error)) return false;
        for (const auto& action : module->second.actions)
            if (!candidate.addAction(action.descriptor, error)) return false;
    }
    output = std::move(candidate);
    return true;
}

bool NativeModuleCatalog::questStrategies(const Manifest& manifest, std::map<std::string, NativeQuestStrategy>& output,
                                          std::string& error) const {
    QuestNodeRegistry selected;
    if (!questNodes(manifest, selected, error)) return false; // selection, ownership and duplicates
    std::map<std::string, NativeQuestStrategy> candidate;
    for (const auto& id : manifest.modules)
        if (const auto module = modules_.find(id); module != modules_.end())
            candidate.insert(module->second.questStrategies.begin(), module->second.questStrategies.end());
    output = std::move(candidate);
    return true;
}

bool NativeModuleCatalog::worldQueryDescriptors(const Manifest& manifest, std::vector<FactDescriptor>& output,
                                                std::string& error) const {
    std::vector<NativeWorldQuery> candidate;
    std::set<std::string> selected;
    for (const auto& id : manifest.modules) {
        if (!nativeId(id)) continue;
        if (!selected.insert(id).second) return detail::fail(error, "Duplicate native module selection: " + id);
        const auto found = modules_.find(id);
        if (found == modules_.end()) return detail::fail(error, "Native module is not registered by this host: " + id);
        if (!appendWorldQueries(found->second, candidate, error)) return false;
    }
    std::vector<FactDescriptor> descriptors;
    for (const auto& query : candidate) descriptors.push_back(query.descriptor);
    output = std::move(descriptors);
    error.clear();
    return true;
}

bool NativeModuleCatalog::worldFactDependencies(const Manifest& manifest, std::vector<FactAddress>& output,
                                               std::string& error) const {
    std::set<FactAddress, FactAddressLess> candidate;
    std::set<std::string> selected;
    for (const auto& id : manifest.modules) {
        if (!nativeId(id)) continue;
        if (!selected.insert(id).second) return detail::fail(error, "Duplicate native module selection: " + id);
        const auto found = modules_.find(id);
        if (found == modules_.end()) return detail::fail(error, "Native module is not registered by this host: " + id);
        if (!appendFactDependencies(found->second, candidate, error)) return false;
    }
    output.assign(candidate.begin(), candidate.end());
    error.clear();
    return true;
}

bool NativeModuleCatalog::narrativeFacts(const Manifest& manifest, std::vector<NarrativeFactDefinition>& output,
                                         std::string& error) const {
    std::set<std::string> assetIds, selected;
    for (const auto& asset : manifest.assets) assetIds.insert(asset.id);
    std::map<FactAddress, NarrativeFactDefinition, FactAddressLess> candidate;
    for (const auto& id : manifest.modules) {
        if (!nativeId(id)) continue;
        if (!selected.insert(id).second) return detail::fail(error, "Duplicate native module selection: " + id);
        const auto found = modules_.find(id);
        if (found == modules_.end()) return detail::fail(error, "Native module is not registered by this host: " + id);
        if (!appendNarrativeFacts(found->second, candidate, &assetIds, error)) return false;
    }
    std::vector<NarrativeFactDefinition> definitions;
    definitions.reserve(candidate.size());
    for (auto& entry : candidate) definitions.push_back(std::move(entry.second));
    output.swap(definitions);
    error.clear();
    return true;
}

bool NativeModuleCatalog::conditionPredicates(const Manifest& manifest, std::vector<NativeConditionPredicate>& output,
                                               std::string& error) const {
    ConditionPredicateSchemas schemas;
    std::vector<NativeConditionPredicate> candidate;
    std::set<std::string> selected;
    for (const auto& id : manifest.modules) {
        if (!nativeId(id)) continue;
        if (!selected.insert(id).second) return detail::fail(error, "Duplicate native module selection: " + id);
        const auto found = modules_.find(id);
        if (found == modules_.end()) return detail::fail(error, "Native module is not registered by this host: " + id);
        if (!appendConditionPredicates(found->second, schemas, candidate, error)) return false;
    }
    output.swap(candidate);
    error.clear();
    return true;
}

bool NativeModuleCatalog::collectActions(const Manifest& manifest, ActionSchemas& output,
                                         std::vector<NativeAction>* bindings, std::string& error) const {
    ActionSchemas candidate;
    std::vector<NativeAction> selectedBindings;
    std::set<std::string> selected;
    if (!appendBuiltinActionSchemas(candidate, error)) return false;
    for (const auto& id : manifest.modules) {
        if (!nativeId(id)) continue;
        if (!selected.insert(id).second) return detail::fail(error, "Duplicate native module selection: " + id);
        const auto found = modules_.find(id);
        if (found == modules_.end()) return detail::fail(error, "Native module is not registered by this host: " + id);
        if (!appendActions(found->second, candidate, bindings ? &selectedBindings : nullptr, error)) return false;
    }
    output = std::move(candidate);
    if (bindings) bindings->swap(selectedBindings);
    error.clear();
    return true;
}

bool NativeModuleCatalog::actionSchemas(const Manifest& manifest, ActionSchemas& output, std::string& error) const {
    return collectActions(manifest, output, nullptr, error);
}

bool NativeModuleCatalog::actions(const Manifest& manifest, std::vector<NativeAction>& output, std::string& error) const {
    ActionSchemas schemas;
    return collectActions(manifest, schemas, &output, error);
}

MediaFormats NativeModuleCatalog::media(const Manifest& manifest) const {
    MediaFormats out;
    for (const auto& id : manifest.modules)
        if (const auto module = modules_.find(id); module != modules_.end())
            for (const auto& [ending, opener] : module->second.media) out.add(ending, opener);
    return out;
}

std::optional<OpenStarts> NativeModuleCatalog::openStarts(const Manifest& manifest, const std::string& mode) const {
    for (const auto& id : manifest.modules)
        if (const auto module = modules_.find(id); module != modules_.end() && module->second.openStarts) return module->second.openStarts(mode);
    return std::nullopt;
}

std::pair<hud::HudLoading, hud::HudFont> NativeModuleCatalog::loading(const Manifest& manifest, const LoadingLevel& level) const {
    for (const auto& id : manifest.modules) {
        const auto module = modules_.find(id);
        if (module == modules_.end() || !module->second.loading) continue;
        try {
            return {module->second.loading(level), module->second.hudFont ? module->second.hudFont() : hud::HudFont{}};
        } catch (...) { break; } // a missing picture must not stop the game
    }
    hud::HudLoading plain;
    plain.title = manifest.name;
    return {plain, {}};
}

bool NativeModuleCatalog::models(const Manifest& manifest, std::vector<ModelMesh>& output, std::string& error) const {
    std::vector<ModelMesh> found;
    std::set<std::string> names;
    for (const auto& id : manifest.modules) {
        const auto module = modules_.find(id);
        if (module == modules_.end() || !module->second.models) continue;
        try {
            for (auto& model : module->second.models()) {
                if (!detail::validId(model.name) || model.frames.empty())
                    return detail::fail(error, "Native module " + id + ": invalid or empty mesh " + model.name);
                if (!model.distant.empty() && model.distant.size() != model.frames.size())
                    return detail::fail(error, "Native module " + id + ": " + model.name + " needs a distant mesh for every frame or none");
                if (!names.insert(model.name).second)
                    return detail::fail(error, "Native module " + id + ": duplicate mesh " + model.name);
                found.push_back(std::move(model));
            }
        } catch (const std::exception& exception) {
            return detail::fail(error, "Native module " + id + " cannot build its meshes: " + exception.what());
        } catch (...) {
            return detail::fail(error, "Native module " + id + " cannot build its meshes");
        }
    }
    output = std::move(found);
    error.clear();
    return true;
}

bool NativeModuleRun::refresh(const entity::Registry& registry, std::string& error) {
    error.clear();
    std::vector<std::string> candidate;
    for (const auto& readout : readouts_) {
        try {
            auto values = readout.second(registry);
            if (values.size() > 8 - candidate.size())
                return detail::fail(error, "Native readout exceeds eight HUD lines: " + readout.first);
            for (auto& value : values) {
                if (!detail::validText(value, 120))
                    return detail::fail(error, "Invalid native HUD line: " + readout.first);
                candidate.push_back(std::move(value));
            }
        } catch (const std::exception& exception) {
            return detail::fail(error, "Native readout failed: " + readout.first + ": " + exception.what());
        } catch (...) {
            return detail::fail(error, "Native readout failed: " + readout.first);
        }
    }
    std::optional<hud::GameHud> drawn;
    if (readHud_) {
        try {
            drawn = readHud_(registry);
        } catch (const std::exception& exception) {
            return detail::fail(error, std::string("Native HUD failed: ") + exception.what());
        } catch (...) {
            return detail::fail(error, "Native HUD failed");
        }
    }
    if (drawn) drawn->style = hud::comfortable(std::move(drawn->style));
    hud_ = std::move(drawn);
    lines_ = std::move(candidate);
    return true;
}

bool NativeModuleRun::save(const entity::Registry& registry, bool leaving, NativeStates& output, std::string& reason) const {
    reason.clear();
    NativeStates candidate = output;
    for (const auto& [id, state] : states_) {
        fuhglgraphics::io::Json value;
        value.type = fuhglgraphics::io::Json::Type::Object;
        try {
            if (!state.save(registry, leaving, value, reason)) return false;
        } catch (const std::exception& exception) {
            return detail::fail(reason, "Native module " + id + " cannot save: " + exception.what());
        }
        if (!value.isObject()) return detail::fail(reason, "Native module " + id + ": its state must be an object");
        candidate[id] = std::move(value);
    }
    output = std::move(candidate);
    return true;
}

bool NativeModuleRun::load(entity::Registry& registry, const NativeStates& states, std::string& error) const {
    error.clear();
    for (const auto& [id, state] : states_) {
        const auto found = states.find(id);
        if (found == states.end()) continue;
        try {
            state.load(registry, found->second);
        } catch (const std::exception& exception) {
            return detail::fail(error, "Native module " + id + " cannot load its state: " + exception.what());
        }
    }
    return true;
}

NativeDynamicEntityResolution NativeModuleRun::resolveDynamicEntity(const entity::Registry& registry,
    const FactScope& scope) const {
    if (scope.kind != FactScopeKind::DynamicEntity || !validFactAddress({"ecs", "exists", scope, "self"}))
        return {FactStatus::InvalidAddress, std::nullopt};
    const auto owner = dynamicEntityResolvers_.find(scope.owner);
    if (owner == dynamicEntityResolvers_.end()) return {};
    try {
        const auto result = owner->second(registry, scope);
        if (result.status == FactStatus::Value) {
            if (!result.handle || result.handle->index == entity::Entity::invalidIndex || result.handle->generation == 0)
                return {FactStatus::ProviderError, std::nullopt};
            if (!registry.alive(*result.handle)) return {FactStatus::Destroyed, std::nullopt};
            return result;
        }
        if (!result.handle && (result.status == FactStatus::Unknown || result.status == FactStatus::Unloaded ||
            result.status == FactStatus::Destroyed || result.status == FactStatus::Unavailable ||
            result.status == FactStatus::ProviderError)) return result;
    } catch (...) {
        // A trusted owner can fail; do not interpret a failure as absence.
    }
    return {FactStatus::ProviderError, std::nullopt};
}

bool NativeModuleRun::questObjective(const NativeQuestObjectiveContext& context, std::optional<bool>& result, std::string& error) const {
    error.clear();
    std::optional<bool> candidate;
    if (context.node.kind == "objective" && context.node.extension) {
        const auto* descriptor = questNodes_.find(context.node.extension->id);
        if (!descriptor || descriptor->version != context.node.extension->version || descriptor->kind != context.node.kind)
            return detail::fail(error, "Missing or incompatible native quest objective: " + context.node.extension->id);
        const auto found = questObjectiveReaders_.find(context.node.extension->id);
        if (found != questObjectiveReaders_.end()) {
            try {
                candidate = found->second(context);
            } catch (const std::exception& exception) {
                return detail::fail(error, "Native quest objective " + found->first + ": " + exception.what());
            } catch (...) {
                return detail::fail(error, "Native quest objective failed: " + found->first);
            }
        }
    }
    result = candidate;
    return true;
}

bool NativeModuleRun::step(entity::Registry& registry, double seconds, std::string& error) {
    error.clear();
    if (!active()) return true;
    if (!schedule_ || !std::isfinite(seconds) || seconds <= 0.0)
        return detail::fail(error, "Invalid native fixed tick");
    try {
        schedule_->run(entity::Phase::Fixed, registry, {seconds, 0.0});
    } catch (const std::exception& exception) {
        return detail::fail(error, std::string("Native gameplay system failed: ") + exception.what());
    } catch (...) {
        return detail::fail(error, "Native gameplay system failed");
    }
    return refresh(registry, error);
}

} // namespace fuhgame::project
