#pragma once

#include <fuhgame/entity/system_schedule.hpp>
#include <fuhgame/project/component_schema.hpp>
#include <fuhgame/project/manifest.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Native components reuse the same versioned schema and factory as all
/// existing engine prefabs. Modules may not replace an existing component.
struct NativeComponent {
    ComponentSchema schema;
    ComponentFactory factory;
};

/// The first native module stage supports fixed-tick systems only. A callback
/// may mutate its own module components and manage its own ECS-only entities
/// between queries. It must not modify/destroy engine-managed entities or
/// components, reenter the host, or retain transient registry references.
/// Stateful callbacks are copied for each activation: keep per-run state in
/// ECS components, not shared captures or global variables.
struct NativeSystem {
    entity::SystemInfo info;
    entity::SystemSchedule::Callback callback;
};

struct NativeModule {
    std::string id; ///< Stable manifest ID, beginning with "native.".
    std::vector<NativeComponent> components;
    std::vector<NativeSystem> systems;
};

/// Native modules are an explicit opt-in. Non-native manifest module IDs remain
/// metadata for compatibility with existing v1/v2 projects.
bool hasNativeModules(const Manifest& manifest) noexcept;

/// Trusted host-side registry. A game explicitly links and registers C++ code;
/// a project document can only select registered IDs, never load a library,
/// execute text, or supply an executable path. No global mutable registry.
class NativeModuleCatalog {
public:
    /// Validate a module in isolation and store a copy. Duplicate IDs fail.
    bool add(NativeModule module, std::string& error);

    /// Compose the existing engine schemas with the requested native modules
    /// in manifest order. System order is the existing scheduler's order
    /// (ties retain registration order). Unknown native modules and conflicting
    /// component/system registrations fail before publishing either output.
    /// Each successful activation owns a fresh schedule, even with no modules.
    bool activate(const Manifest& manifest, ComponentSchemas& schemas,
                  std::unique_ptr<entity::SystemSchedule>& schedule,
                  std::string& error) const;

private:
    std::map<std::string, NativeModule> modules_;
};

} // namespace fuhgame::project
