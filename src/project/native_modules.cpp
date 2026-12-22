#include <fuhgame/project/native_modules.hpp>
#include "document_validation.hpp"

#include <algorithm>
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
        if (!schemas.add(component.schema, component.factory, error)) {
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
    if (!appendModule(module, validationSchemas, validationSchedule, error)) return false;
    const auto id = module.id;
    modules_.emplace(id, std::move(module));
    return true;
}

bool NativeModuleCatalog::activate(const Manifest& manifest, ComponentSchemas& schemas,
                                   std::unique_ptr<entity::SystemSchedule>& schedule,
                                   std::string& error) const {
    error.clear();
    auto candidateSchemas = schemas;
    auto candidateSchedule = std::make_unique<entity::SystemSchedule>();
    std::set<std::string> selected;
    for (const auto& id : manifest.modules) {
        if (!nativeId(id)) continue;
        if (!selected.insert(id).second)
            return detail::fail(error, "Duplicate native module selection: " + id);
        const auto module = modules_.find(id);
        if (module == modules_.end())
            return detail::fail(error, "Native module is not registered by this host: " + id);
        if (!appendModule(module->second, candidateSchemas, *candidateSchedule, error)) return false;
    }
    schemas = std::move(candidateSchemas);
    schedule = std::move(candidateSchedule);
    return true;
}

} // namespace fuhgame::project
