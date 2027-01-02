#pragma once

#include <fuhgame/entity/system_schedule.hpp>
#include <fuhgame/project/component_schema.hpp>
#include <fuhgame/project/manifest.hpp>
#include <fuhgame/project/quest_graph.hpp>
#include <fuhgame/project/world_fact.hpp>
#include <fuhgame/project/condition.hpp>
#include <fuhgame/project/action_schema.hpp>
#include <fuhgame/project/model_mesh.hpp>
#include <fuhgame/project/media.hpp>
#include <fuhgame/hud/game_hud.hpp>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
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
/// ECS components, not shared captures or global variables. For the build view the
/// editor runs one tick on a throwaway copy of the level to find the `runtime::Prop`s.
struct NativeSystem {
    entity::SystemInfo info;
    entity::SystemSchedule::Callback callback;
};

/// Optional, read-only authored gameplay HUD values. Invoked at start and
/// after fixed simulation ticks, never by the render thread or during authoring.
/// Return at most eight short, single-line UTF-8 strings across all modules.
using NativeReadout = std::function<std::vector<std::string>(const entity::Registry&)>;

/// Optional: a drawn HUD in place of the text lines (runtime/game_hud.hpp). Same rules as the
/// readout; it stays the plain text for logs, tests and the editor. The first module that has one wins.
using NativeHud = std::function<hud::GameHud(const entity::Registry&)>;
/// Pictures the HUD names, painted once at the start.
using NativeHudPictures = std::function<std::vector<hud::HudPicture>()>;
/// The font of the HUD, the menus and the damage numbers; without one the engine's pixel font.
using NativeHudFont = std::function<hud::HudFont()>;

/// Optional: the loading screen of a level. Called before that level exists, so it knows only what stands here.
struct LoadingLevel {
    std::string id;       ///< of the level that loads
    bool restored = false; ///< from a save game
};
using NativeLoading = std::function<hud::HudLoading(const LoadingLevel&)>;

/// Optional: which starts of a GameMode the player has earned, by level ID, and what to read while there is none.
/// Asked whenever the start screen opens; without it all are open.
struct OpenStarts { std::set<std::string> levels; std::string hint; };
using NativeOpenStarts = std::function<OpenStarts(const std::string& mode)>;

/// Optional: builds the module's named meshes. The Player shows them wherever a
/// component names one; the editor lists them so they can be viewed, changed or
/// replaced. Called on demand and cached; it must return the same meshes every
/// time and needs no graphics context.
using NativeModels = std::function<std::vector<ModelMesh>()>;

/// Optional: what of a module lasts across level switches and save games (GE-01).
/// `save` fills one JSON object; `leaving` is true for a level switch, which cannot be
/// refused. Otherwise it may return false: with a `reason` for the player ("only by day"),
/// or without one to be asked again on the next tick (e.g. a payment is under way).
/// `load` runs in the fresh registry of the next level, before the first tick, and gets
/// that object back; `runtime::CurrentLevel` tells it where it is.
struct NativeState {
    std::function<bool(const entity::Registry&, bool leaving, fuhglgraphics::io::Json& state, std::string& reason)> save;
    std::function<void(entity::Registry&, const fuhglgraphics::io::Json& state)> load;
};
using NativeStates = std::map<std::string, fuhglgraphics::io::Json>; ///< by module ID

/// Read-only input to a trusted native objective evaluator. All references
/// and accessors are transient; do not retain them or mutate world state.
/// Return nullopt to keep waiting, true/false to resolve the activation.
/// Callbacks must be deterministic and side-effect-free, just like readouts.
struct NativeQuestObjectiveContext {
    const entity::Registry& registry;
    const QuestNode& node;
    std::uint64_t instance, activation;
    const std::map<std::string, fuhglgraphics::io::Json>& parameters;
    const std::map<std::string, fuhglgraphics::io::Json>& locals;
    std::function<std::optional<double>(const std::string&)> ruleValue;
    std::function<double(const std::string&)> itemCount;
    /// Typed fact access for the current tick; legacy callers get Unavailable.
    std::function<FactResult(const FactAddress&)> fact = [](const FactAddress&) { return FactResult::missing(FactStatus::Unavailable); };
    /// Current ordered batch, borrowed for this callback only; null for legacy callers.
    const std::vector<WorldFactChange>* factChanges = nullptr;
};
using NativeQuestObjectiveReader = std::function<std::optional<bool>(const NativeQuestObjectiveContext&)>;

/// Trusted read-only query on the activated module's current ECS. Entity
/// scope is resolved by the host; other scopes have no resolved handle.
struct NativeFactContext {
    const entity::Registry& registry;
    const FactAddress& address;
    std::optional<entity::Entity> entityHandle;
};
using NativeFactReader = std::function<FactResult(const NativeFactContext&)>;
struct NativeWorldQuery {
    FactDescriptor descriptor;
    NativeFactReader reader;
};
/// The owner resolves only its own stable, non-reused incarnation IDs, not
/// prefab IDs or reusable spawn names. Keep the identity/retirement record in
/// existing module state and restore it via NativeState; never serialize a handle.
/// Only the current registry is readable. Value requires a live handle; missing
/// statuses must not carry one. The host checks generations before calling readers.
struct NativeDynamicEntityResolution {
    FactStatus status = FactStatus::Unknown;
    std::optional<entity::Entity> handle;
};
using NativeDynamicEntityResolver = std::function<NativeDynamicEntityResolution(
    const entity::Registry&, const FactScope&)>;

/// Reserve seven legacy, two ECS presence, four host NPC and 35 narrative contracts.
inline constexpr std::size_t maxNativeWorldQueries = maxWorldFactProviders - 13 - maxNarrativeWorldQueries;

/// Pure predicate specialization. A callback receives only the declared
/// resolved scalar arguments; no ECS or world access is passed to it.
struct NativeConditionPredicate {
    ConditionPredicateDescriptor descriptor;
    std::function<bool(const std::map<std::string, fuhglgraphics::io::Json>&)> callback;
};

/// Trusted owner adapter, invoked only for a materialized active registry.
/// Like NativeSystem, mutate only the module's own components/entities.
/// Validate all preconditions before publishing changes; Rejected guarantees
/// no mutation. Do not retain registry references or handles across levels,
/// reenter the host or keep shared mutable captures.
struct NativeAction {
    ActionDescriptor descriptor;
    std::function<ActionResult(entity::Registry&, const ActionArguments&)> callback;
};

/// What a native decision strategy may look at. Borrowed for one call.
struct NativeQuestDecisionContext {
    std::uint64_t instance = 0, tick = 0;
    const std::map<std::string, fuhglgraphics::io::Json>& parameters;
    const std::map<std::string, fuhglgraphics::io::Json>& locals;
    const std::vector<std::string>& options; ///< IDs available now, in authored order
    const std::function<FactResult(const FactAddress&)>& fact;
};
/// An option ID, or nothing to decide later. Deterministic and read-only.
using NativeQuestStrategy = std::function<std::optional<std::string>(const NativeQuestDecisionContext&)>;

struct NativeModule {
    std::string id; ///< Stable manifest ID, beginning with "native.".
    std::vector<NativeComponent> components;
    std::vector<NativeSystem> systems;
    NativeReadout readout;
    NativeHud hud;
    NativeHudPictures hudPictures;
    NativeHudFont hudFont;
    NativeOpenStarts openStarts;
    NativeLoading loading; ///< without one: the name of the project and the bar
    NativeModels models;
    NativeState state;
    bool openDoors = false; ///< dungeon doors stand open from the start: a `runtime::Hero` opens none
    std::vector<QuestExtensionDescriptor> questNodes{}; ///< opt-in native flow specializations
    /// Optional readers for this module's registered objective descriptors.
    std::map<std::string, NativeQuestObjectiveReader> questObjectiveReaders{};
    /// Namespace must equal this module ID; readers are copied per activation.
    std::vector<NativeWorldQuery> worldQueries{};
    /// Optional read-only resolver for this module's own dynamic entities.
    NativeDynamicEntityResolver dynamicEntityResolver{};
    /// Exact read-only dependencies, including facts owned by other providers.
    std::vector<FactAddress> worldFactDependencies{};
    /// Static narrative schema, selected by manifest. No callback or mutation.
    std::vector<NarrativeFactDefinition> narrativeFacts{};
    std::vector<NativeConditionPredicate> conditionPredicates{};
    std::vector<NativeAction> actions{}; ///< selected versioned owner capabilities
    /// Events this module reports with runtime::QuestEventRequest.
    std::vector<QuestEventDescriptor> questEvents{};
    /// Decision strategies by ID (native.<module>.<strategy>).
    std::map<std::string, NativeQuestStrategy> questStrategies{};
    /// Further formats of pictures and films for cutscenes, e.g. ".mpg": ending and reader, see project/media.hpp.
    std::vector<std::pair<std::string, MediaOpener>> media{};
};

/// Native modules are an explicit opt-in. Non-native manifest module IDs remain
/// metadata for compatibility with existing v1/v2 projects.
bool hasNativeModules(const Manifest& manifest) noexcept;

/// One isolated native module runtime shared by the desktop Player and the
/// editor PlaySession. Owns copies of the schedule and readout callbacks;
/// the last successful readout is immutable until the next successful tick.
class NativeModuleRun {
public:
    bool active() const noexcept { return !ids_.empty(); }
    const std::vector<std::string>& hudLines() const noexcept { return lines_; }
    const std::optional<hud::GameHud>& hud() const noexcept { return hud_; }
    std::vector<hud::HudPicture> hudPictures() const { return hudPictures_ ? hudPictures_() : std::vector<hud::HudPicture>{}; }
    hud::HudFont hudFont() const { return hudFont_ ? hudFont_() : hud::HudFont{}; }
    /// Read initial component state after materialization, without ticking.
    bool refresh(const entity::Registry& registry, std::string& error);
    /// Every module has a NativeState, so the game can be saved.
    bool savable() const noexcept { return active() && states_.size() == ids_.size(); }
    bool openDoors() const noexcept { return openDoors_; }
    /// False with an empty `reason`: try again on the next tick. `output` changes only on success.
    bool save(const entity::Registry& registry, bool leaving, NativeStates& output, std::string& reason) const;
    /// Before the first tick; modules without an entry start fresh.
    bool load(entity::Registry& registry, const NativeStates& states, std::string& error) const;
    /// Run fixed systems in deterministic order, then refresh presentation.
    /// On callback failure the host must stop the run; ticks are not rollbackable.
    bool step(entity::Registry& registry, double seconds, std::string& error);
    const std::vector<NativeWorldQuery>& worldQueries() const noexcept { return worldQueries_; }
    /// Called only for a materialized active level by the host. Unknown owners,
    /// malformed results, exceptions and stale handles never reach a fact reader.
    NativeDynamicEntityResolution resolveDynamicEntity(const entity::Registry& registry, const FactScope& scope) const;
    bool hasQuestObjectiveReaders() const noexcept { return !questObjectiveReaders_.empty(); }
    /// No reader: return nullopt, retaining the explicit host-signal path.
    bool questObjective(const NativeQuestObjectiveContext& context, std::optional<bool>& result, std::string& error) const;

private:
    friend class NativeModuleCatalog;
    std::unique_ptr<entity::SystemSchedule> schedule_;
    std::vector<std::string> ids_;
    std::vector<std::pair<std::string, NativeReadout>> readouts_;
    std::vector<std::string> lines_;
    NativeHud readHud_;
    NativeHudPictures hudPictures_;
    NativeHudFont hudFont_;
    std::optional<hud::GameHud> hud_;
    std::map<std::string, NativeState> states_;
    QuestNodeRegistry questNodes_;
    std::map<std::string, NativeQuestObjectiveReader> questObjectiveReaders_;
    std::vector<NativeWorldQuery> worldQueries_;
    std::map<std::string, NativeDynamicEntityResolver> dynamicEntityResolvers_;
    bool openDoors_ = false;
};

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
    /// Full host activation, including the read-only module HUD snapshot.
    bool activate(const Manifest& manifest, ComponentSchemas& schemas,
                  NativeModuleRun& run, std::string& error) const;
    /// Compose descriptors of selected native modules, transactionally.
    /// No module callbacks run. Unknown modules and collisions fail.
    /// Compose selected quest flow descriptors and data-only predicate schemas.
    bool questNodes(const Manifest& manifest, QuestNodeRegistry& output, std::string& error) const;
    /// Selected metadata only; does not execute readers. Output transactional.
    bool worldQueryDescriptors(const Manifest& manifest, std::vector<FactDescriptor>& output, std::string& error) const;
    /// Selected exact dependencies, deduplicated and bounded; no callbacks.
    bool worldFactDependencies(const Manifest& manifest, std::vector<FactAddress>& output, std::string& error) const;
    /// Compose selected narrative declarations, validating exact addresses,
    /// defaults, manifest assets and collisions before replacing output.
    bool narrativeFacts(const Manifest& manifest, std::vector<NarrativeFactDefinition>& output, std::string& error) const;
    /// Select manifest-owned predicates without calling any of them. Output
    /// unchanged on invalid selection, collision or capacity failure.
    bool conditionPredicates(const Manifest& manifest, std::vector<NativeConditionPredicate>& output, std::string& error) const;
    /// Data-only catalog (built-ins and manifest-selected native schemas).
    /// Does not copy or execute callbacks; failure preserves output.
    bool actionSchemas(const Manifest& manifest, ActionSchemas& output, std::string& error) const;
    /// Selected native bindings only; no callback execution. Built-in
    /// adapters reserve capacity in both discovery and binding.
    bool actions(const Manifest& manifest, std::vector<NativeAction>& output, std::string& error) const;
    /// Strategies of the selected modules; no callback execution.
    bool questStrategies(const Manifest& manifest, std::map<std::string, NativeQuestStrategy>& output, std::string& error) const;
    /// Meshes of the modules the manifest selects, in manifest order. Names must be
    /// stable IDs, unique across modules; every mesh needs at least one frame.
    bool models(const Manifest& manifest, std::vector<ModelMesh>& output, std::string& error) const;
    /// From the first selected module that limits them; nothing: all starts are open.
    std::optional<OpenStarts> openStarts(const Manifest& manifest, const std::string& mode) const;
    /// Everything cutscenes can show: what the engine reads, then the formats of the selected modules.
    MediaFormats media(const Manifest& manifest) const;
    /// Loading screen and font of the first selected module that has one.
    std::pair<hud::HudLoading, hud::HudFont> loading(const Manifest& manifest, const LoadingLevel& level) const;

private:
    bool collectActions(const Manifest& manifest, ActionSchemas& output,
                        std::vector<NativeAction>* bindings, std::string& error) const;
    std::map<std::string, NativeModule> modules_;
};

} // namespace fuhgame::project
