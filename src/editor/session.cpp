#include <fuhgame/editor/session.hpp>
#include "quest_fact_catalog.hpp"
#include <fuhgame/editor/quest_overview.hpp>
#include <fuhgame/project/effect_assets.hpp>
#include <fuhgame/editor/physics_debug.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include "../project/document_validation.hpp"
#include "../project/document_files.hpp"

#include <algorithm>
#include <charconv>
#include <map>
#include <cmath>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>

namespace fuhgame::editor {
using namespace project;
using namespace project::detail;
namespace io = fuhglgraphics::io;
namespace scene = fuhglgraphics::scene;
namespace math = fuhgl::math;

namespace {
constexpr std::size_t requestLimit = 65536;
constexpr std::size_t logLimit = 256;
constexpr std::size_t batchLimit = 64;
constexpr std::size_t labelLimit = 128;

Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json object(std::initializer_list<std::pair<const std::string, Json>> members) {
    auto result = objectValue(); result.obj = members; return result;
}
Json vector(const std::array<double, 3>& values) {
    auto result = arrayValue();
    for (double value : values) result.arr.push_back(numberValue(value));
    return result;
}
Json placementJson(const LevelPlacement& placement) {
    return object({{"id", stringValue(placement.id)}, {"prefabAsset", stringValue(placement.prefabAssetId)},
        {"variantAsset", stringValue(placement.variantAssetId)},
        {"translation", vector(placement.transform.translation)},
        {"rotation-degrees", vector(placement.transform.rotationDegrees)}, {"scale", vector(placement.transform.scale)}});
}
/// "Mein Baum 2" -> "mein-baum-2".
std::string meshIdFrom(const std::string& name) {
    std::string id;
    for (const unsigned char c : name) {
        const char lower = char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9') || lower == '_') id += lower;
        else if (!id.empty() && id.back() != '-') id += '-';
    }
    if (id.size() > 56) id.resize(56);
    while (!id.empty() && id.back() == '-') id.pop_back();
    return id.empty() ? "mesh" : id;
}
bool knownAnimation(const MeshImportNotes& notes, const std::string& name) {
    return name == noAnimation || std::find(notes.animations.begin(), notes.animations.end(), name) != notes.animations.end();
}
/// The clip whose name fits the mesh ID ("zombie-attack" -> "Attack_01"); else the first one.
std::string matchingAnimation(const std::string& id, bool walks, const std::vector<std::string>& clips) {
    static const std::vector<std::vector<const char*>> groups{{"death", "die", "dead", "dying", "sterb", "tod"},
        {"attack", "hit", "punch", "slash", "strike", "shoot", "angriff", "schlag"}, {"walk", "run", "lauf", "geh"}, {"idle", "stand", "steh"}};
    const auto lower = [](std::string text) {
        for (char& c : text) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        return text;
    };
    const auto pick = [&](const std::vector<const char*>& words) -> std::string {
        for (const char* word : words) for (const auto& clip : clips) if (lower(clip).find(word) != std::string::npos) return clip;
        return {};
    };
    for (const auto& words : groups)
        for (const char* word : words)
            if (id.find(word) != std::string::npos) { const auto clip = pick(words); if (!clip.empty()) return clip; }
    const auto clip = walks ? pick(groups[2]) : std::string{};
    return clip.empty() ? clips.front() : clip;
}
bool sameFile(const std::filesystem::path& a, const std::filesystem::path& b) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(b, ec) || std::filesystem::file_size(a, ec) != std::filesystem::file_size(b, ec) || ec) return false;
    std::ifstream first(a, std::ios::binary), second(b, std::ios::binary);
    return first && second && std::equal(std::istreambuf_iterator<char>(first), {}, std::istreambuf_iterator<char>(second));
}
void frameBounds(const fuhgl::render::MeshData& mesh, math::Vec3& low, math::Vec3& high) {
    constexpr int step = fuhgl::render::MeshData::kFloatsPerVertex;
    for (std::size_t i = 0; i + step <= mesh.vertices.size(); i += step) {
        const math::Vec3 p{mesh.vertices[i], mesh.vertices[i + 1], mesh.vertices[i + 2]};
        if (i == 0) low = high = p;
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
}
/// Polygon numbers of a placement with period props: kept share, drawn and full triangles.
void addMeshDetail(const std::string& id, const std::vector<PlacedPeriodProp>& props, Json& response) {
    std::size_t drawn = 0, full = 0;
    int percent = 0;
    for (const auto& prop : props)
        if (prop.placement == id && prop.detailPercent > 0) {
            drawn += fuhgl::render::triangleCount(prop.mesh); full += prop.fullTriangles; percent = prop.detailPercent;
        }
    if (percent == 0) return;
    response.obj["percent"] = numberValue(percent);
    response.obj["triangles"] = numberValue(double(drawn));
    response.obj["fullTriangles"] = numberValue(double(full));
}
bool readVector(const Json& value, std::array<double, 3>& target) {
    if (!value.isArray() || value.size() != 3) return false;
    for (std::size_t i = 0; i < 3; ++i) {
        if (!value[i].isNumber() || !std::isfinite(value[i].number)) return false;
        target[i] = value[i].number;
    }
    return true;
}
Json dungeonJson(const LevelWorld& world) {
    const auto& d = world.dungeon;
    auto result = object({{"kind", stringValue("dungeon")}, {"seed", numberValue(world.seed)}, {"era", stringValue(d.era)},
        {"gridWidth", numberValue(d.gridWidth)}, {"gridDepth", numberValue(d.gridDepth)},
        {"roomCount", numberValue(d.roomCount)}, {"loops", numberValue(d.loops)},
        {"largeRoomChance", numberValue(d.largeRoomChance)}, {"cellSize", numberValue(d.cellSize)},
        {"doorChance", numberValue(d.doorChance)}, {"furnish", boolean(d.furnish)}, {"ornate", boolean(d.ornate)}});
    result.obj["grandRooms"] = numberValue(d.grandRooms);
    for (const auto& share : fuhgame::project::dungeonShares) result.obj[share.name] = numberValue(d.*share.value);
    return result;
}
/// Parameters plus room overrides: the dungeon cache key and the API view.
Json dungeonDocumentJson(const LevelWorld& world) {
    auto result = dungeonJson(world);
    auto rooms = arrayValue();
    for (const auto& o : world.dungeon.roomOverrides)
        rooms.arr.push_back(object({{"room", numberValue(o.room)}, {"tag", o.tag.empty() ? Json{} : stringValue(o.tag)},
                                    {"clearProps", boolean(o.clearProps)}, {"type", o.type.empty() ? Json{} : stringValue(o.type)}}));
    result.obj["roomOverrides"] = object({{"topologyHash", world.dungeon.overridesTopology.empty() ? Json{} :
        stringValue(world.dungeon.overridesTopology)}, {"rooms", rooms}});
    auto rules = arrayValue();
    for (const auto& rule : world.dungeon.spawnRules)
        rules.arr.push_back(object({{"tag", rule.tag.empty() ? Json{} : stringValue(rule.tag)},
            {"roomType", rule.roomType.empty() ? Json{} : stringValue(rule.roomType)},
            {"prefabAsset", stringValue(rule.prefabAssetId)}, {"count", numberValue(rule.count)}}));
    result.obj["spawnRules"] = std::move(rules);
    return result;
}

bool mutating(const std::string& tool) {
    return tool == "prop_set_detail" || tool == "native_set_field" || tool == "material_set_preset" || tool == "body_set_material" || tool == "body_set_collider" || tool == "body_set_properties" || tool == "level_set_transform" || tool == "level_delete" || tool == "level_duplicate" ||
        tool == "level_snap_to_ground" || tool == "level_place" || tool == "world_set_dungeon" || tool == "world_clear" ||
        tool == "level_set_camera" || tool == "level_set_ambience" || tool == "joint_create" || tool == "joint_set_geometry" || tool == "joint_delete" || tool == "joint_set_motor" || tool == "joint_set_slider_motor" || tool == "joint_set_servo" || tool == "joint_set_spring" || tool == "joint_set_break" ||
        tool == "dungeon_room_override" || tool == "dungeon_spawn_rules" ||
        tool == "logic_set_variable" || tool == "logic_set_timer" || tool == "logic_set_rule" || tool == "logic_delete";
}
const char* actionName(fuhglgraphics::command::LogEntry::Action action) {
    using Action = fuhglgraphics::command::LogEntry::Action;
    return action == Action::Undo ? "undo" : action == Action::Redo ? "redo" : "execute";
}
Json assetJson(const AssetReference& asset, const std::string& missing) {
    auto tags = arrayValue();
    for (const auto& tag : asset.tags) tags.arr.push_back(stringValue(tag));
    auto result = object({{"id", stringValue(asset.id)}, {"path", stringValue(asset.path)}, {"category", stringValue(assetCategory(asset))},
        {"categoryExplicit", boolean(!asset.category.empty())}, {"tags", std::move(tags)}, {"present", boolean(missing.empty())}});
    if (!missing.empty()) result.obj["problem"] = stringValue(missing);
    if (asset.sound)
        result.obj["sound"] = object({{"gainDb", numberValue(asset.sound->gainDb)}, {"normalize", boolean(asset.sound->normalize)},
                                      {"mono", boolean(asset.sound->mono)}});
    return result;
}
const LevelPlacement* findPlacement(const std::vector<LevelPlacement>& placements, const std::string& id) {
    const auto found = std::find_if(placements.begin(), placements.end(), [&](const auto& item) { return item.id == id; });
    return found == placements.end() ? nullptr : &*found;
}
} // namespace

struct Session::Runtime {
    std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world;
    std::shared_ptr<const LevelDungeonContent> dungeon;
    entity::Registry registry;
    scene::Node graph{"editor-root"};
    entity::SceneBindings bindings{registry};
    LevelInstance instance;
    std::vector<PlacedPeriodProp> props;
    std::vector<PlacedGameObject> games;
    std::vector<PlacedNpc> npcs;
    std::optional<std::vector<fuhgame::runtime::ModelVisual>> moduleProps; ///< filled by moduleProps()
};
/// One undoable project edit: complete before/after snapshots of the level
/// document and manifest (no runtime handles), plus the selection at both
/// points. Undo and redo rematerialize through Session::replace, so a failure
/// leaves the live document untouched; the session reports it via historyFault_.
class Session::DocumentEdit final : public fuhglgraphics::command::Command {
public:
    DocumentEdit(Session& session, std::string tool, Json arguments, State after, std::string selectAfter)
        : session_(session), tool_(std::move(tool)), arguments_(std::move(arguments)),
          before_{session.level_, session.manifest_}, after_(std::move(after)),
          selectionBefore_(session.selection_), selectionAfter_(std::move(selectAfter)) {}
    std::string name() const override { return tool_; }
    bool execute(std::string* err) override {
        std::string error;
        if (!session_.replace(after_, error)) { if (err) *err = error; return false; }
        if (findPlacement(session_.placements_, selectionAfter_)) session_.selection_ = selectionAfter_;
        selectionAfter_ = session_.selection_;
        return true;
    }
    void undo() override { restore(before_, selectionBefore_); }
    bool redo() override { return restore(after_, selectionAfter_); }
    bool toJson(Json& out) const override {
        out = object({{"cmd", stringValue(tool_)}, {"arguments", arguments_}});
        return true;
    }
private:
    bool restore(const State& state, const std::string& selection) {
        std::string error;
        if (!session_.replace(state, error)) { session_.historyFault_ = error; return false; }
        if (findPlacement(session_.placements_, selection)) session_.selection_ = selection;
        return true;
    }
    Session& session_;
    std::string tool_;
    Json arguments_;
    State before_, after_;
    std::string selectionBefore_, selectionAfter_;
};

Session::Session() : Session(project::NativeModuleCatalog{}) {}
Session::Session(project::NativeModuleCatalog modules) : modules_(std::move(modules)), play_(modules_), meshLibrary_(modules_) {
    history_.setLimit(historyLimit);
    history_.setLogLimit(logLimit);
}
Session::~Session() = default;

bool Session::prepare(const State& state, const std::filesystem::path& root,
    std::unique_ptr<Runtime>& runtime, std::vector<LevelPlacement>& placements, std::string& error) const {
    ComponentSchemas schemas;
    std::unique_ptr<entity::SystemSchedule> previewSchedule; // validation only; never tick the authored scene
    SceneComponentFactories factories;
    // The preview has no asset import side effects and registers only the
    // supported native transform adapter. Unsupported components fail cleanly.
    fuhglgraphics::assets::AssetDatabase database;
    auto candidate = std::make_unique<Runtime>();
    std::vector<std::string> meshWarnings; // such placements keep the proxy box; mesh_list names the problem
    if (!registerSceneTransform(schemas, factories, error) || !registerPeriodProp(schemas, error) ||
        !registerGameComponents(schemas, error) ||
        !modules_.activate(state.manifest, schemas, previewSchedule, error) ||
        !resolveLevel(state.level, state.manifest, generators_, placements, error) ||
        !instantiateLevel(state.level, state.manifest, generators_, schemas, root, database, factories,
                          candidate->bindings, candidate->graph, candidate->instance, error) ||
        !bakeLevelPeriodProps(candidate->registry, candidate->instance, candidate->props, error) ||
        !bakeLevelMeshes(meshLibrary_, root, state.manifest, candidate->registry, candidate->instance, candidate->props, meshWarnings, error) ||
        !collectGameObjects(candidate->registry, candidate->instance, candidate->games, error) ||
        !collectNpcs(candidate->registry, candidate->instance, candidate->npcs, error) ||
        !fuhgame::runtime::PlayObjects::validateJoints(candidate->games, state.level.joints, error)) return false;
    if (state.level.world && state.level.world->kind == LevelWorldKind::Dungeon) {
        auto encoded = io::writeJson(dungeonDocumentJson(*state.level.world), 0);
        if (encoded != dungeonKey_ || !dungeonCache_) {
            auto generated = std::make_shared<LevelDungeonContent>();
            if (!generateLevelDungeon(*state.level.world, *generated, error)) return false;
            dungeonCache_ = std::move(generated); dungeonKey_ = std::move(encoded);
        }
        candidate->dungeon = dungeonCache_;
    } else if (state.level.world) {
        // Asset IDs, their paths and all parameters determine the generated
        // world; downloaded files are never overwritten by geo_import.
        Json key = object({{"root", stringValue(root.string())}});
        const auto& world = *state.level.world;
        for (const auto& asset : state.manifest.assets)
            if (asset.id == world.heightmapAssetId || asset.id == world.featuresAssetId)
                key.obj[asset.id] = stringValue(asset.path);
        key.obj["spec"] = object({{"h", stringValue(world.heightmapAssetId)}, {"f", stringValue(world.featuresAssetId)},
            {"seed", numberValue(world.seed)}, {"grid", numberValue(world.grid)}, {"size", numberValue(world.worldSize)}});
        if (world.landscape) key.obj["landscape"] = levelLandscapeJson(*world.landscape);
        auto encoded = io::writeJson(key, 0);
        if (encoded != worldKey_ || !worldCache_) {
            auto generated = std::make_shared<fuhglgraphics::procedural::GeneratedWorld>();
            if (!generateLevelWorld(root, state.manifest, world, *generated, error)) return false;
            worldCache_ = std::move(generated); worldKey_ = std::move(encoded);
        }
        candidate->world = worldCache_;
    }
    runtime = std::move(candidate);
    return true;
}
std::string Session::encodeState(const State& state) const {
    std::string level, manifest, error;
    if (!encodeLevel(state.level, state.manifest, level, error) || !encodeManifest(state.manifest, manifest, error)) return {};
    return manifest + level;
}
bool Session::open(const std::filesystem::path& root, std::string& error, LevelGenerators generators) {
    if (effectDraft_.dirty()) return fail(error, "Save or discard the open effect before switching projects");
    if (questDraft_.dirty()) return fail(error, "Save or discard the open quest before switching projects");
    if (cinematicDraft_.dirty()) return fail(error, "Save or discard the open cinematic before switching projects");
    State state;
    std::vector<LevelPlacement> placements;
    std::unique_ptr<Runtime> runtime;
    std::error_code fileError;
    auto canonicalRoot = std::filesystem::canonical(root, fileError);
    if (fileError) return fail(error, "Cannot resolve project root");
    auto previous = std::move(generators_);
    generators_ = std::move(generators);
    if (!loadManifest(canonicalRoot, state.manifest, error) ||
        !loadStartLevel(canonicalRoot, state.manifest, state.level, error) ||
        !prepare(state, canonicalRoot, runtime, placements, error)) {
        generators_ = std::move(previous);
        return false;
    }
    effectPreview_.stop();
    play_.stop();
    effectDraft_.reset();
    questDraft_.reset();
    cinematicDraft_.reset();
    pendingAssetManifestBase_.clear(); pendingAssetLevel_.clear();
    levelPath_ = state.manifest.startLevel;
    root_ = std::move(canonicalRoot); manifest_ = std::move(state.manifest); level_ = std::move(state.level);
    runtime_ = std::move(runtime); placements_ = std::move(placements);
    savedState_ = encodeState({level_, manifest_}); history_.clear(); history_.clearLog();
    selection_ = placements_.empty() ? "" : placements_.front().id;
    return true;
}
bool Session::openLevel(const std::string& relativePath, std::string& error) {
    if (!runtime_) return fail(error, "No project open");
    const auto levels = playableLevels(manifest_);
    if (std::find(levels.begin(), levels.end(), relativePath) == levels.end())
        return fail(error, "Not a level of this project (startLevel or levels): " + relativePath);
    if (dirty()) return fail(error, "The open level has unsaved changes: project_save first");
    State state{{}, manifest_};
    std::vector<LevelPlacement> placements;
    std::unique_ptr<Runtime> runtime;
    if (!loadLevel(root_, relativePath, manifest_, state.level, error) || !prepare(state, root_, runtime, placements, error))
        return false;
    effectPreview_.stop();
    level_ = std::move(state.level); runtime_ = std::move(runtime); placements_ = std::move(placements);
    levelPath_ = relativePath;
    savedState_ = encodeState({level_, manifest_}); history_.clear(); history_.clearLog();
    selection_ = placements_.empty() ? "" : placements_.front().id;
    return true;
}
bool Session::loadPlayGame(std::string& error) {
    playLevels_.clear();
    std::shared_ptr<const GameDefinition> game;
    if (!manifest_.game.empty() || !manifest_.levels.empty()) {
        GameProject project;
        QuestNodeRegistry questNodes;
        if (!modules_.questNodes(manifest_, questNodes, error) ||
            !loadGameProject(root_, manifest_, project, error, questNodes)) return fail(error, "The game cannot start: " + error);
        playLevels_ = std::move(project.levelPaths);
        game = std::make_shared<GameDefinition>(std::move(project.game));
    }
    play_.setGame(std::move(game));
    std::set<std::string> queryLevels;
    for (const auto& entry : playLevels_) queryLevels.insert(entry.first);
    play_.setKnownQueryLevels(std::move(queryLevels));
    return true;
}
bool Session::startPlay(std::string& error) {
    // Quest runtime reads saved assets, not a half-authored document.
    if (questDraft_.dirty()) return fail(error, "Save or discard the quest before playing");
    if (cinematicDraft_.dirty()) return fail(error, "Save or discard the cinematic before playing");
    if (!pendingAssetManifestBase_.empty() && std::any_of(manifest_.assets.begin(), manifest_.assets.end(), [](const auto& asset) {
            return project::isQuestPath(asset.path);
        })) return fail(error, "Save the staged asset registration before playing (project_save)");
    effectPreview_.stop();
    play_.stop();
    return loadPlayGame(error) && play_.start(root_, manifest_, level_, generators_, world(), dungeon(), error);
}
bool Session::followLevelLoad(std::string& error) {
    if (!play_.running() || !play_.levelLoad()) return true;
    const auto request = *play_.levelLoad();
    if (request.level != level_.id) {
        const auto found = playLevels_.find(request.level);
        if (found == playLevels_.end()) { play_.stop(); return fail(error, "Unknown level " + request.level); }
        if (!openLevel(found->second, error)) {
            play_.stop();
            return fail(error, "Level switch to " + request.level + ": " + error);
        }
    }
    play_.setStartPlacement(request.at);
    return play_.start(root_, manifest_, level_, generators_, world(), dungeon(), error);
}
bool Session::dirty() const {
    if (!runtime_) return false;
    const auto encoded = encodeState({level_, manifest_});
    return effectDraft_.dirty() || questDraft_.dirty() || cinematicDraft_.dirty() || encoded.empty() || encoded != savedState_;
}
std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> Session::world() const {
    return runtime_ ? runtime_->world : nullptr;
}
bool Session::dungeonTopology(const LevelWorld& world, std::uint64_t& topology, std::string& error, unsigned* rooms, unsigned* exit) const {
    // The live dungeon answers when its parameters match; otherwise generate
    // the layout once without overrides (props are irrelevant for the graph).
    auto plain = world;
    plain.dungeon.roomOverrides.clear(); plain.dungeon.overridesTopology.clear();
    const auto live = dungeon();
    if (live && level_.world && io::writeJson(dungeonJson(*level_.world), 0) == io::writeJson(dungeonJson(plain), 0)) {
        topology = live->level.topologyHash;
        if (rooms) *rooms = static_cast<unsigned>(live->level.rooms.size());
        if (exit) *exit = live->level.exit;
        return true;
    }
    plain.dungeon.furnish = false;
    LevelDungeonContent content;
    if (!generateLevelDungeon(plain, content, error)) return false;
    topology = content.level.topologyHash;
    if (rooms) *rooms = static_cast<unsigned>(content.level.rooms.size());
    if (exit) *exit = content.level.exit;
    return true;
}
std::shared_ptr<const LevelDungeonContent> Session::dungeon() const {
    return runtime_ ? runtime_->dungeon : nullptr;
}
const scene::Node* Session::anchor(const std::string& id) const {
    if (!runtime_) return nullptr;
    auto found = runtime_->instance.placements.find(id);
    if (found == runtime_->instance.placements.end()) return nullptr;
    auto* binding = runtime_->registry.get<entity::SceneBinding>(found->second.anchor);
    return binding ? binding->node() : nullptr;
}
const std::vector<PlacedPeriodProp>& Session::periodProps() const {
    static const std::vector<PlacedPeriodProp> none;
    return runtime_ ? runtime_->props : none;
}
std::shared_ptr<const ModelMesh> Session::meshNamed(const std::string& id) const {
    std::string problem;
    return runtime_ && !id.empty() ? meshLibrary_.find(root_, manifest_, id, problem) : nullptr;
}
const std::vector<fuhgame::runtime::ModelVisual>& Session::moduleProps() const {
    static const std::vector<fuhgame::runtime::ModelVisual> none;
    if (!runtime_ || !hasNativeModules(manifest_)) return none;
    if (runtime_->moduleProps) return *runtime_->moduleProps;
    auto& found = runtime_->moduleProps.emplace();
    // A copy of its own: the systems may change and create anything in their registry.
    ComponentSchemas schemas;
    SceneComponentFactories factories;
    fuhglgraphics::assets::AssetDatabase database;
    NativeModuleRun modules;
    entity::Registry registry;
    scene::Node graph{"module-preview"};
    entity::SceneBindings bindings{registry};
    LevelInstance instance;
    std::string problem;
    if (registerSceneTransform(schemas, factories, problem) && registerPeriodProp(schemas, problem) &&
        registerGameComponents(schemas, problem) && modules_.activate(manifest_, schemas, modules, problem) &&
        instantiateLevel(level_, manifest_, generators_, schemas, root_, database, factories, bindings, graph, instance, problem) &&
        modules.step(registry, fuhgame::runtime::PlaySession::fixedStep, problem))
        fuhgame::runtime::collectProps(registry, fuhgame::runtime::moduleAnchors(placements_), found);
    return found;
}
const std::vector<PlacedGameObject>& Session::gameObjects() const {
    static const std::vector<PlacedGameObject> none;
    return runtime_ ? runtime_->games : none;
}
const std::vector<PlacedNpc>& Session::npcs() const {
    static const std::vector<PlacedNpc> none;
    return runtime_ ? runtime_->npcs : none;
}
std::vector<std::string> Session::entityIds(const std::string& id) const {
    std::vector<std::string> ids;
    if (runtime_) {
        auto found = runtime_->instance.placements.find(id);
        if (found != runtime_->instance.placements.end())
            for (const auto& item : found->second.entities) ids.push_back(item.first);
    }
    return ids;
}
bool Session::replace(State state, std::string& error) {
    // Undo of an effect registration may remove the currently open recipe.
    // Never discard dirty recipe edits and never keep a stale asset mapping.
    const auto& openedEffect = effectDraft_.assetId();
    const bool removedEffect = !openedEffect.empty() &&
        std::none_of(state.manifest.assets.begin(), state.manifest.assets.end(), [&](const auto& asset) {
            return asset.id == openedEffect && asset.path == effectDraft_.relativePath();
        });
    if (removedEffect && effectDraft_.dirty())
        return fail(error, "Save or discard the effect before undoing its asset registration");
    const bool removedQuest = !questDraft_.assetId().empty() &&
        std::none_of(state.manifest.assets.begin(), state.manifest.assets.end(), [&](const auto& asset) {
            return asset.id == questDraft_.assetId() && asset.path == questDraft_.relativePath();
        });
    if (removedQuest && questDraft_.dirty())
        return fail(error, "Save or discard the quest before undoing its asset registration");
    const bool removedScene = !cinematicDraft_.assetId().empty() &&
        std::none_of(state.manifest.assets.begin(), state.manifest.assets.end(), [&](const auto& asset) {
            return asset.id == cinematicDraft_.assetId() && asset.path == cinematicDraft_.relativePath();
        });
    if (removedScene && cinematicDraft_.dirty())
        return fail(error, "Save or discard the cinematic before undoing its asset registration");
    std::unique_ptr<Runtime> runtime;
    std::vector<LevelPlacement> placements;
    if (!prepare(state, root_, runtime, placements, error)) return false;
    runtime_ = std::move(runtime); placements_ = std::move(placements);
    level_ = std::move(state.level); manifest_ = std::move(state.manifest);
    if (removedEffect) { effectPreview_.stop(); effectDraft_.reset(); }
    if (removedQuest) questDraft_.reset();
    if (removedScene) cinematicDraft_.reset();
    if (!findPlacement(placements_, selection_)) selection_.clear();
    return true;
}
bool Session::commit(const std::string& tool, const Json& arguments, State state, std::string selectAfter, std::string& error) {
    const auto previous = encodeState({level_, manifest_});
    const auto next = encodeState(state);
    if (next.empty()) {
        std::string ignored;
        if (!encodeManifest(state.manifest, ignored, error) || !encodeLevel(state.level, state.manifest, ignored, error)) return false;
        return fail(error, "Invalid project state");
    }
    if (previous == next) return true; // A no-op edit adds no history entry.
    return history_.execute(std::make_unique<DocumentEdit>(*this, tool, arguments, std::move(state), std::move(selectAfter)), &error);
}
bool Session::step(bool undo, std::string& error) {
    historyFault_.clear();
    if (!(undo ? history_.undo(&error) : history_.redo(&error))) {
        if (!historyFault_.empty()) error = "Redo failed, document unchanged: " + historyFault_;
        return false;
    }
    if (historyFault_.empty()) return true;
    // CommandStack::undo cannot report failure. The live document is still the
    // edited state, so move the stack back to it; drop history only if even
    // that fails (the live document is kept, nothing is lost silently).
    const auto fault = historyFault_;
    if (!history_.redo()) history_.clear();
    return fail(error, "Undo failed, document unchanged: " + fault);
}
bool Session::mutate(const std::string& tool, const Json& args, const std::vector<LevelPlacement>& placements,
                     LevelDocument& document, Json& response, std::string& selectAfter, std::string& error) const {
    const bool hasId = args.isObject() && args.at("id").isString();
    const auto* existing = hasId ? findPlacement(placements, args.at("id").str) : nullptr;
    auto authored = std::find_if(document.authored.begin(), document.authored.end(),
        [&](const auto& item) { return existing && item.id == existing->id; });
    // Generated content is immutable; changes persist as explicit hybrid overrides.
    auto overrideGenerated = [&](std::optional<LevelPlacement> replacement) {
        document.mode = LevelMode::Hybrid;
        auto change = std::find_if(document.overrides.begin(), document.overrides.end(),
            [&](const auto& item) { return item.targetId == existing->id; });
        if (change == document.overrides.end()) document.overrides.push_back({existing->id, std::move(replacement)});
        else change->replacement = std::move(replacement);
    };
    if (tool == "joint_create") {
        // Use the same strict field parser as saved levels; only the two
        // optional hinge settings receive defaults in the interactive API.
        if (!args.isObject()) return fail(error, "joint_create expects an object");
        Json normalized = args;
        if (!normalized.contains("axis")) normalized.obj["axis"] = stringValue("z");
        if (!normalized.contains("limitDegrees")) normalized.obj["limitDegrees"] = Json{};
        LevelJoint joint;
        if (!parseLevelJoint(normalized, joint, error)) return false;
        document.joints.push_back(joint);
        response = levelJointJson(joint);
        selectAfter = joint.a;
        return true;
    }
    if (tool == "joint_set_geometry" && hasId) {
        // A geometry patch preserves endpoints, identity, joint kind and all
        // drive/spring/break settings. Validate the complete candidate using
        // the level parser, including compatibility with existing servos.
        if (args.size() < 2) return fail(error, "At least one geometry field is required");
        auto joint=std::find_if(document.joints.begin(),document.joints.end(),
            [&](const auto& item){return item.id==args.at("id").str;});
        if (joint==document.joints.end()) return fail(error,"Unknown joint");
        auto candidate=levelJointJson(*joint);
        for (const auto& entry:args.obj) {
            const auto& key=entry.first;
            if (key=="id") continue;
            if (key=="axis") {
                if (joint->kind=="fixed" || joint->kind=="ball")
                    return fail(error,"Fixed and ball joints have no axis");
            } else if (key=="limitDegrees") {
                if (joint->kind!="hinge") return fail(error,"Only hinges accept angular limits");
            } else if (key=="travelMeters") {
                if (joint->kind!="slider" && joint->kind!="spring") return fail(error,"Only sliders/springs accept travel limits");
            } else if (key!="pivotOffset") return fail(error,"Unknown joint geometry field: "+key);
            // Null restores the midpoint or removes a travel limit. The
            // serialized angular limit always exists, even when unlimited.
            if (entry.second.isNull() && (key=="pivotOffset" || key=="travelMeters")) candidate.obj.erase(key);
            else candidate.obj[key]=entry.second;
        }
        LevelJoint replacement;
        if (!parseLevelJoint(candidate,replacement,error)) return false;
        *joint=std::move(replacement);
        response=levelJointJson(*joint);
        selectAfter=selection_;
        return true;
    }
    if (tool == "joint_set_break" && hasId && exactFields(args, {"id","breakLimits"})) {
        auto joint=std::find_if(document.joints.begin(),document.joints.end(),
            [&](const auto& item){return item.id==args.at("id").str;});
        if (joint==document.joints.end()) return fail(error,"Unknown joint");
        if (!parseLevelBreakLimits(args.at("breakLimits"),joint->breakLimits,error)) return false;
        response=levelJointJson(*joint);
        selectAfter=selection_;
        return true;
    }
    if (tool == "joint_set_spring" && hasId && exactFields(args, {"id","spring"})) {
        auto joint = std::find_if(document.joints.begin(),document.joints.end(),
            [&](const auto& item){ return item.id == args.at("id").str; });
        if (joint == document.joints.end() || joint->kind != "spring") return fail(error,"Unknown spring joint");
        LevelSpring spring;
        if (!parseLevelSpring(args.at("spring"),spring,error)) return false;
        joint->spring = spring;
        // The normal document transaction validates travel and rolls back
        // invalid settings before they can modify history.
        response = levelJointJson(*joint);
        selectAfter = selection_;
        return true;
    }
    if (tool == "joint_set_motor" && hasId && exactFields(args, {"id","motor"})) {
        auto joint = std::find_if(document.joints.begin(), document.joints.end(),
            [&](const auto& item) { return item.id == args.at("id").str; });
        if (joint == document.joints.end()) return fail(error, "Unknown joint");
        if (joint->kind != "hinge") return fail(error, "Only hinges accept motors");
        if (!parseLevelMotor(args.at("motor"), joint->motor, error)) return false;
        joint->servo.reset();
        response = levelJointJson(*joint);
        selectAfter = selection_;
        return true;
    }
    if (tool == "joint_set_slider_motor" && hasId && exactFields(args, {"id","sliderMotor"})) {
        auto joint = std::find_if(document.joints.begin(), document.joints.end(),
            [&](const auto& item) { return item.id == args.at("id").str; });
        if (joint == document.joints.end()) return fail(error, "Unknown joint");
        if (joint->kind != "slider") return fail(error, "Only sliders accept linear motors");
        if (!parseLevelSliderMotor(args.at("sliderMotor"), joint->sliderMotor, error)) return false;
        joint->servo.reset();
        response = levelJointJson(*joint);
        selectAfter = selection_;
        return true;
    }
    if (tool == "joint_set_servo" && hasId && exactFields(args, {"id","servo"})) {
        auto joint=std::find_if(document.joints.begin(),document.joints.end(),[&](const auto& candidate){return candidate.id==args.at("id").str;});
        if (joint==document.joints.end()) return fail(error,"Unknown joint");
        if (joint->kind!="hinge" && joint->kind!="slider") return fail(error,"Joint cannot use a servo");
        if (!parseLevelServo(args.at("servo"),joint->servo,error)) return false;
        if (joint->servo) {
            if (!validateServo(*joint,*joint->servo,error)) return false;
            joint->motor.reset(); joint->sliderMotor.reset();
        }
        response=levelJointJson(*joint);
        selectAfter=selection_;
        return true;
    }
    if (tool == "joint_delete" && hasId && exactFields(args, {"id"})) {
        auto joint = std::find_if(document.joints.begin(), document.joints.end(),
            [&](const auto& item) { return item.id == args.at("id").str; });
        if (joint == document.joints.end()) return fail(error, "Unknown joint");
        response = levelJointJson(*joint);
        forgetLogicJoint(document.logic, joint->id);
        document.joints.erase(joint);
        selectAfter = selection_;
        return true;
    }
    if (tool == "material_set_preset" && hasId && exactFields(args, {"id","material"})) {
        const auto& id = args.at("id").str;
        if (!validId(id) || builtinContactMaterials().count(id)) return fail(error, "Invalid or reserved material preset ID");
        if (args.at("material").isNull()) {
            if (!document.materialPresets.erase(id)) return fail(error, "Unknown custom preset");
        } else {
            LevelContactMaterial material;
            if (!parseLevelContactMaterial(args.at("material"), material, error)) return false;
            document.materialPresets[id] = material;
        }
        response = args;
        selectAfter = selection_;
        return true;
    }
    if (tool == "prop_set_detail" && hasId && exactFields(args, {"id", "percent"})) {
        if (!existing) return fail(error, "Unknown placement");
        const auto& value = args.at("percent");
        if (!value.isNumber() || !std::isfinite(value.number) || std::trunc(value.number) != value.number ||
            value.number < LevelPlacement::minMeshDetail || value.number > 100)
            return fail(error, "prop_set_detail: percent must be an integer 5..100 (100 = full mesh)");
        auto placement = *existing;
        placement.meshDetail = int(value.number);
        // Materialization verifies that the placement owns a period prop.
        if (authored != document.authored.end()) *authored = placement;
        else overrideGenerated(placement);
        response = args;
        selectAfter = placement.id;
        return true;
    }
    if (tool == "native_set_field" && exactFields(args, {"id", "entity", "component", "field", "value"})) {
        if (!existing || !args.at("entity").isString() || !validId(args.at("entity").str) ||
            !args.at("component").isString() || !validId(args.at("component").str) ||
            !args.at("field").isString() || !validId(args.at("field").str))
            return fail(error, "native_set_field: expected stable placement, entity, component and field IDs");
        auto placement = *existing;
        const auto& entityId = args.at("entity").str;
        const auto& componentType = args.at("component").str;
        const auto& fieldId = args.at("field").str;
        auto& fields = placement.nativeFields;
        const auto found = std::find_if(fields.begin(), fields.end(), [&](const auto& change) {
            return change.entityId == entityId && change.componentType == componentType && change.fieldId == fieldId;
        });
        if (args.at("value").isNull()) {
            if (found == fields.end()) return fail(error, "No native field override to reset");
            fields.erase(found);
        } else if (found != fields.end()) {
            found->value = args.at("value");
        } else {
            fields.push_back({entityId, componentType, fieldId, args.at("value")});
        }
        // The entire candidate is materialized against the registered
        // schemas before commit. This also supports a preceding level_place
        // in a batch, and rejects stale IDs, bad values and built-in fields.
        if (authored != document.authored.end()) *authored = placement;
        else overrideGenerated(placement);
        response = args;
        selectAfter = placement.id;
        return true;
    }
    if (tool == "body_set_material" && hasId && exactFields(args, {"id","entity","material"})) {
        if (!existing || !args.at("entity").isString() || !validId(args.at("entity").str))
            return fail(error, "body_set_material: expected placement and entity IDs");
        auto placement = *existing;
        const auto& entityId = args.at("entity").str;
        const auto& value = args.at("material");
        if (value.isNull()) {
            if (!placement.bodyMaterials.erase(entityId)) return fail(error, "No contact material to reset");
        } else {
            LevelContactMaterial material;
            if (value.isString()) {
                const auto custom = document.materialPresets.find(value.str);
                const auto builtin = builtinContactMaterials().find(value.str);
                if (custom != document.materialPresets.end()) material = custom->second;
                else if (builtin != builtinContactMaterials().end()) material = builtin->second;
                else return fail(error, "Unknown material preset");
            } else if (!parseLevelContactMaterial(value, material, error)) return false;
            placement.bodyMaterials[entityId] = material;
        }
        if (authored != document.authored.end()) *authored = placement;
        else overrideGenerated(placement);
        response = args;
        selectAfter = placement.id;
        return true;
    }
    if (tool == "body_set_collider" && hasId && exactFields(args, {"id", "entity", "collider"})) {
        if (!existing || !args.at("entity").isString() || !validId(args.at("entity").str))
            return fail(error, "body_set_collider: expected placement and entity IDs");
        auto placement = *existing;
        const auto& entityId = args.at("entity").str;
        if (args.at("collider").isNull()) {
            if (!placement.colliders.erase(entityId)) return fail(error, "No collider override to reset");
        } else {
            LevelCollider collider;
            if (!parseLevelCollider(args.at("collider"), collider, error)) return false;
            placement.colliders[entityId] = collider;
        }
        if (authored != document.authored.end()) *authored = placement;
        else overrideGenerated(placement);
        response = object({{"id",args.at("id")},{"entity",args.at("entity")},{"collider",args.at("collider")}});
        selectAfter = placement.id;
        return true;
    }
    if (tool == "body_set_properties" && hasId && exactFields(args, {"id", "entity", "properties"})) {
        if (!existing || !args.at("entity").isString() || !validId(args.at("entity").str))
            return fail(error, "body_set_properties: expected placement and entity IDs");
        auto placement = *existing;
        const auto& entityId = args.at("entity").str;
        if (args.at("properties").isNull()) {
            const auto removedMaterial = placement.bodyMaterials.erase(entityId);
            if (!placement.bodyProperties.erase(entityId) && !removedMaterial)
                return fail(error, "No body override to reset");
        } else {
            LevelBodyProperties properties;
            if (!parseLevelBodyProperties(args.at("properties"), properties, error)) return false;
            // Materialization verifies this entity is actually a dynamic
            // body, including placements introduced earlier in a batch.
            placement.bodyProperties[entityId] = properties;
            placement.bodyMaterials.erase(entityId); // complete settings replace contact coefficients too
        }
        if (authored != document.authored.end()) *authored = placement;
        else overrideGenerated(placement);
        response = object({{"id", args.at("id")}, {"entity", args.at("entity")}, {"properties", args.at("properties")}});
        selectAfter = placement.id;
        return true;
    }
    if (tool == "level_set_transform" && hasId && exactFields(args, {"id", "translation", "rotation-degrees", "scale"})) {
        if (!existing) return fail(error, "Unknown placement");
        auto placement = *existing;
        if (!readVector(args.at("translation"), placement.transform.translation) ||
            !readVector(args.at("rotation-degrees"), placement.transform.rotationDegrees) ||
            !readVector(args.at("scale"), placement.transform.scale)) return fail(error, "Expected three finite numbers per TRS field");
        if (authored != document.authored.end()) *authored = placement;
        else overrideGenerated(placement);
        response = placementJson(placement);
        return true;
    }
    if (tool == "level_snap_to_ground" && hasId && exactFields(args, {"id"})) {
        if (!existing) return fail(error, "Unknown placement");
        const auto generated = world();
        if (!generated && !dungeon()) return fail(error, "The level has no world to snap to");
        auto placement = *existing;
        auto& t = placement.transform.translation;
        t[1] = generated ? generated->heightAt(float(t[0]), float(t[2])) : 0.0; // dungeon floors are at y = 0
        if (authored != document.authored.end()) *authored = placement;
        else overrideGenerated(placement);
        response = placementJson(placement);
        return true;
    }
    if (tool == "level_delete" && hasId && exactFields(args, {"id"})) {
        if (!existing) return fail(error, "Unknown placement");
        if (authored != document.authored.end()) {
            document.authored.erase(authored);
            for (const auto& joint : document.joints)
                if (joint.a == existing->id || joint.b == existing->id) forgetLogicJoint(document.logic, joint.id);
            // The complete before/after document restores connections on undo.
            document.joints.erase(std::remove_if(document.joints.begin(), document.joints.end(),
                [&](const auto& joint) { return joint.a == existing->id || joint.b == existing->id; }), document.joints.end());
            // Deleting a trigger removes its rule references atomically;
            // undo restores the entire authored configuration.
            for (auto& joint : document.joints) if (joint.servo) {
                auto& rules=joint.servo->actions;
                rules.erase(std::remove_if(rules.begin(),rules.end(),[&](const auto& rule){return rule.trigger==existing->id;}),rules.end());
            }
            forgetLogicPlacement(document.logic, existing->id);
        } else overrideGenerated(std::nullopt); // Removal override; the ID stays reserved.
        response = object({{"deleted", stringValue(existing->id)}});
        return true;
    }
    // Generated IDs stay reserved even when removed, so check every source.
    auto takenIds = [&] {
        std::set<std::string> taken;
        for (const auto& item : placements) taken.insert(item.id);
        for (const auto& item : document.authored) taken.insert(item.id);
        for (const auto& item : document.overrides) taken.insert(item.targetId);
        return taken;
    };
    if (tool == "level_place" && args.isObject() && args.at("prefabAsset").isString()) {
        for (const auto& member : args.obj)
            if (member.first != "prefabAsset" && member.first != "variantAsset" && member.first != "id" &&
                member.first != "translation" && member.first != "rotation-degrees" && member.first != "scale")
                return fail(error, "level_place: unknown argument " + member.first);
        LevelPlacement placement;
        placement.prefabAssetId = args.at("prefabAsset").str;
        const bool known = std::any_of(manifest_.assets.begin(), manifest_.assets.end(),
            [&](const auto& asset) { return asset.id == placement.prefabAssetId; });
        if (!known) return fail(error, "level_place: unknown asset " + placement.prefabAssetId);
        if (document.world && (placement.prefabAssetId == document.world->heightmapAssetId ||
                               placement.prefabAssetId == document.world->featuresAssetId))
            return fail(error, "level_place: " + placement.prefabAssetId + " is world data, not a prefab");
        if (args.contains("variantAsset")) {
            if (!args.at("variantAsset").isString()) return fail(error, "level_place: variantAsset must be a string");
            placement.variantAssetId = args.at("variantAsset").str;
        }
        if ((args.contains("translation") && !readVector(args.at("translation"), placement.transform.translation)) ||
            (args.contains("rotation-degrees") && !readVector(args.at("rotation-degrees"), placement.transform.rotationDegrees)) ||
            (args.contains("scale") && !readVector(args.at("scale"), placement.transform.scale)))
            return fail(error, "level_place: expected three finite numbers per TRS field");
        const auto taken = takenIds();
        if (args.contains("id")) {
            if (!args.at("id").isString() || !validId(args.at("id").str)) return fail(error, "level_place: invalid id");
            placement.id = args.at("id").str;
            if (taken.count(placement.id)) return fail(error, "Placement ID already in use: " + placement.id);
        } else {
            for (int n = 1; n <= 1024; ++n) {
                placement.id = placement.prefabAssetId + "-" + std::to_string(n);
                if (!taken.count(placement.id)) break;
            }
            if (taken.count(placement.id) || !validId(placement.id)) return fail(error, "level_place: no free ID; pass id");
        }
        document.authored.push_back(placement);
        if (document.mode == LevelMode::Procedural) document.mode = LevelMode::Hybrid;
        selectAfter = placement.id;
        response = placementJson(placement);
        return true;
    }
    if (tool == "level_set_camera" && exactFields(args, {"camera"})) {
        if (!args.at("camera").isString() || !parseLevelCamera(args.at("camera").str, document.camera))
            return fail(error, "level_set_camera: camera must be behind, above or eyes");
        response = object({{"camera", stringValue(levelCameraName(document.camera))}});
        return true;
    }
    if (tool == "level_set_ambience" && args.isObject() && args.contains("weather") && args.size() >= 1 && args.size() <= 3) {
        // Merge into the current ambience (or the defaults); weather "none" removes the block.
        for (const auto& member : args.obj)
            if (member.first != "weather" && member.first != "timeOfDay" && member.first != "wind")
                return fail(error, "level_set_ambience: unknown field " + member.first);
        if (!args.at("weather").isString()) return fail(error, "level_set_ambience: weather must be a string");
        if (args.at("weather").str == "none") {
            if (args.size() != 1) return fail(error, "level_set_ambience: weather none takes no other field");
            document.ambience.reset();
            response = object({{"ambience", Json{}}});
            return true;
        }
        LevelAmbience next = document.ambience ? *document.ambience : LevelAmbience{};
        next.weather = args.at("weather").str;
        if (args.contains("timeOfDay")) {
            if (!args.at("timeOfDay").isNumber()) return fail(error, "level_set_ambience: timeOfDay must be a number");
            next.timeOfDay = args.at("timeOfDay").number;
        }
        if (args.contains("wind")) {
            if (!args.at("wind").isNumber()) return fail(error, "level_set_ambience: wind must be a number");
            next.wind = args.at("wind").number;
        }
        if (!next.valid()) return fail(error, "level_set_ambience: weather clear, cloudy, rain or storm (or none); timeOfDay 0..24; wind 0..1");
        document.ambience = next;
        response = object({{"ambience", levelAmbienceJson(next)}});
        return true;
    }
    // Game rules (M5): replace an item with the same ID or append it; validated with the whole level.
    if (tool == "logic_set_variable" && exactFields(args, {"variable"})) {
        LogicVariable item;
        if (!parseLogicVariable(args.at("variable"), item, error)) return false;
        auto& list = document.logic.variables;
        auto found = std::find_if(list.begin(), list.end(), [&](const auto& v) { return v.id == item.id; });
        if (found != list.end()) *found = item; else list.push_back(item);
        response = object({{"variable", logicVariableJson(item)}});
        return true;
    }
    if (tool == "logic_set_timer" && exactFields(args, {"timer"})) {
        LogicTimer item;
        if (!parseLogicTimer(args.at("timer"), item, error)) return false;
        auto& list = document.logic.timers;
        auto found = std::find_if(list.begin(), list.end(), [&](const auto& v) { return v.id == item.id; });
        if (found != list.end()) *found = item; else list.push_back(item);
        response = object({{"timer", logicTimerJson(item)}});
        return true;
    }
    if (tool == "logic_set_rule" && exactFields(args, {"rule"})) {
        LogicRule item;
        if (!parseLogicRule(args.at("rule"), item, error)) return false;
        auto& list = document.logic.rules;
        auto found = std::find_if(list.begin(), list.end(), [&](const auto& v) { return v.id == item.id; });
        if (found != list.end()) *found = item; else list.push_back(item);
        response = object({{"rule", logicRuleJson(item)}, {"text", stringValue(describeLogicRule(item))}});
        return true;
    }
    if (tool == "logic_delete" && exactFields(args, {"kind", "id"}) && args.at("kind").isString() && args.at("id").isString()) {
        const auto& kind = args.at("kind").str;
        const auto& id = args.at("id").str;
        auto erase = [&](auto& list) {
            const auto before = list.size();
            list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& v) { return v.id == id; }), list.end());
            return list.size() != before;
        };
        bool removed = false;
        if (kind == "variable") removed = erase(document.logic.variables);
        else if (kind == "timer") removed = erase(document.logic.timers);
        else if (kind == "rule") removed = erase(document.logic.rules);
        else return fail(error, "logic_delete: kind must be variable, timer or rule");
        if (!removed) return fail(error, "logic_delete: no " + kind + " " + id);
        response = object({{"deleted", object({{"kind", stringValue(kind)}, {"id", stringValue(id)}})}});
        return true;
    }
    if (tool == "world_clear" && args.isObject() && args.size() == 0) {
        if (!document.world) return fail(error, "The level has no world");
        document.world.reset();
        response = object({{"world", Json{}}});
        return true;
    }
    if (tool == "world_set_dungeon" && args.isObject()) {
        LevelWorld world;
        world.kind = LevelWorldKind::Dungeon;
        world.seed = 42;
        if (document.world && document.world->kind == LevelWorldKind::Dungeon) world = *document.world;
        auto& d = world.dungeon;
        auto integerArg = [&](const Json& v, int& out) {
            if (!v.isNumber() || std::trunc(v.number) != v.number || std::abs(v.number) > 1e9) return false;
            out = static_cast<int>(v.number); return true;
        };
        for (const auto& member : args.obj) {
            const auto& key = member.first; const auto& v = member.second;
            int number = 0;
            bool ok = true;
            if (key == "seed") {
                ok = v.isNumber() && std::trunc(v.number) == v.number && v.number >= 0 && v.number <= 4294967295.0;
                if (ok) world.seed = static_cast<std::uint32_t>(v.number);
            } else if (key == "era") { ok = v.isString(); if (ok) d.era = v.str; }
            else if (key == "gridWidth") { ok = integerArg(v, number); d.gridWidth = number; }
            else if (key == "gridDepth") { ok = integerArg(v, number); d.gridDepth = number; }
            else if (key == "roomCount") { ok = integerArg(v, number); d.roomCount = number; }
            else if (key == "loops") { ok = integerArg(v, number); d.loops = number; }
            else if (key == "largeRoomChance") { ok = v.isNumber(); d.largeRoomChance = v.number; }
            else if (key == "cellSize") { ok = v.isNumber(); d.cellSize = v.number; }
            else if (key == "doorChance") { ok = v.isNumber(); d.doorChance = v.number; }
            else if (key == "grandRooms") { ok = integerArg(v, number); d.grandRooms = number; }
            else if (const auto* share = std::find_if(std::begin(fuhgame::project::dungeonShares), std::end(fuhgame::project::dungeonShares),
                         [&](const auto& s) { return key == s.name; }); share != std::end(fuhgame::project::dungeonShares)) { ok = v.isNumber(); d.*share->value = v.number; }
            else if (key == "furnish") { ok = v.isBool(); d.furnish = v.boolean; }
            else if (key == "ornate") { ok = v.isBool(); d.ornate = v.boolean; }
            else return fail(error, "world_set_dungeon: unknown argument " + key);
            if (!ok) return fail(error, "world_set_dungeon: invalid " + key);
        }
        // Overrides belong to one layout: keep them only if the graph is unchanged.
        std::size_t dropped = 0;
        if (!world.dungeon.roomOverrides.empty()) {
            std::uint64_t topology = 0;
            if (!dungeonTopology(world, topology, error)) return false;
            if (std::to_string(topology) != world.dungeon.overridesTopology) {
                dropped = world.dungeon.roomOverrides.size();
                world.dungeon.roomOverrides.clear(); world.dungeon.overridesTopology.clear();
            }
        }
        document.world = world;
        response = dungeonDocumentJson(world);
        response.obj["overridesDropped"] = numberValue(static_cast<double>(dropped));
        return true;
    }
    if (tool == "dungeon_room_override" && args.isObject()) {
        if (!document.world || document.world->kind != LevelWorldKind::Dungeon) return fail(error, "The level has no dungeon");
        for (const auto& member : args.obj)
            if (member.first != "room" && member.first != "tag" && member.first != "clearProps" && member.first != "type")
                return fail(error, "dungeon_room_override: unknown argument " + member.first);
        if (!args.contains("room") || !args.at("room").isNumber() || std::trunc(args.at("room").number) != args.at("room").number ||
            args.at("room").number < 0 || args.at("room").number >= document.world->dungeon.roomCount)
            return fail(error, "dungeon_room_override: room must be a room id of the dungeon");
        auto& d = document.world->dungeon;
        std::uint64_t topology = 0;
        unsigned roomTotal = 0, exitRoom = 0;
        if (!dungeonTopology(*document.world, topology, error, &roomTotal, &exitRoom)) return false;
        const auto room = static_cast<unsigned>(args.at("room").number);
        if (room >= roomTotal) return fail(error, "dungeon_room_override: no room " + std::to_string(room));
        DungeonRoomOverride change{room, {}, false, {}};
        auto found = std::find_if(d.roomOverrides.begin(), d.roomOverrides.end(), [&](const auto& o) { return o.room == room; });
        if (found != d.roomOverrides.end()) change = *found;
        if (args.contains("tag")) {
            const auto& tag = args.at("tag");
            if (tag.isNull()) change.tag.clear();
            else if (tag.isString() && (tag.str.empty() || validId(tag.str))) change.tag = tag.str;
            else return fail(error, "dungeon_room_override: tag must be an ID (letters, digits, '-', '_', '.') or null");
        }
        if (args.contains("clearProps")) {
            if (!args.at("clearProps").isBool()) return fail(error, "dungeon_room_override: clearProps must be a boolean");
            change.clearProps = args.at("clearProps").boolean;
        }
        if (args.contains("type")) {
            const auto& type = args.at("type");
            if (!type.isNull() && !type.isString())
                return fail(error, "dungeon_room_override: type must be hall, chamber, storage, vault, workshop, chapel, prison, kitchen, refectory, armory, library, crypt or null");
            change.type = type.isString() ? type.str : std::string{};
            if (!change.type.empty() && (room == 0 || room == exitRoom))
                return fail(error, "dungeon_room_override: the entrance and the exit keep their type");
        }
        if (found != d.roomOverrides.end()) d.roomOverrides.erase(found);
        if (!change.tag.empty() || change.clearProps || !change.type.empty())
            d.roomOverrides.insert(std::lower_bound(d.roomOverrides.begin(), d.roomOverrides.end(), change,
                [](const auto& a, const auto& b) { return a.room < b.room; }), change);
        d.overridesTopology = d.roomOverrides.empty() ? std::string{} : std::to_string(topology);
        response = dungeonDocumentJson(*document.world);
        return true;
    }
    if (tool == "dungeon_spawn_rules" && exactFields(args, {"rules"})) {
        if (!document.world || document.world->kind != LevelWorldKind::Dungeon) return fail(error, "The level has no dungeon");
        const auto& list = args.at("rules");
        if (!list.isArray() || list.arr.size() > 32) return fail(error, "dungeon_spawn_rules: rules must be an array of at most 32 rules");
        std::vector<DungeonSpawnRule> rules;
        for (const auto& item : list.arr) {
            if (!item.isObject()) return fail(error, "dungeon_spawn_rules: each rule must be an object");
            DungeonSpawnRule rule;
            for (const auto& member : item.obj) {
                const auto& v = member.second;
                if (member.first == "tag" || member.first == "roomType") {
                    if (!v.isNull() && !v.isString()) return fail(error, "dungeon_spawn_rules: " + member.first + " must be a string or null");
                    (member.first == "tag" ? rule.tag : rule.roomType) = v.isString() ? v.str : std::string{};
                } else if (member.first == "prefabAsset") {
                    if (!v.isString()) return fail(error, "dungeon_spawn_rules: prefabAsset must be an asset ID");
                    rule.prefabAssetId = v.str;
                } else if (member.first == "count") {
                    if (!v.isNumber() || std::trunc(v.number) != v.number) return fail(error, "dungeon_spawn_rules: count must be an integer");
                    rule.count = static_cast<int>(v.number);
                } else return fail(error, "dungeon_spawn_rules: unknown argument " + member.first);
            }
            if (rule.prefabAssetId.empty()) return fail(error, "dungeon_spawn_rules: each rule needs prefabAsset");
            rules.push_back(std::move(rule));
        }
        document.world->dungeon.spawnRules = std::move(rules); // range and asset checks: level validation
        response = dungeonDocumentJson(*document.world);
        return true;
    }
    const bool named = args.isObject() && args.contains("newId");
    if (tool == "level_duplicate" && hasId && (named ? exactFields(args, {"id", "newId"}) : exactFields(args, {"id"}))) {
        if (!existing) return fail(error, "Unknown placement");
        const auto taken = takenIds();
        auto copy = *existing;
        if (named) {
            if (!args.at("newId").isString() || !validId(args.at("newId").str)) return fail(error, "Invalid newId");
            copy.id = args.at("newId").str;
            if (taken.count(copy.id)) return fail(error, "Placement ID already in use: " + copy.id);
        } else {
            for (int n = 1; n <= 1024; ++n) {
                copy.id = existing->id + "-copy" + (n == 1 ? "" : "-" + std::to_string(n));
                if (!taken.count(copy.id)) break;
            }
            if (taken.count(copy.id) || !validId(copy.id)) return fail(error, "No free ID for the duplicate; pass newId");
        }
        // A copy is always authored, even from generated content.
        document.authored.push_back(copy);
        if (document.mode == LevelMode::Procedural) document.mode = LevelMode::Hybrid;
        selectAfter = copy.id;
        response = placementJson(copy);
        return true;
    }
    return fail(error, "Unknown tool or invalid arguments: " + tool);
}
bool Session::batch(const Json& args, Json& response, std::string& error) {
    const auto& commands = args.at("commands");
    const bool labelled = args.contains("label");
    if (args.size() != (labelled ? 2u : 1u) || !commands.isArray() || commands.size() == 0 ||
        (labelled && (!args.at("label").isString() || args.at("label").str.size() > labelLimit)))
        return fail(error, "command_batch expects commands (1-64 entries) and an optional label (max 128 chars)");
    if (commands.size() > batchLimit) return fail(error, "command_batch accepts at most 64 commands");
    // All steps edit one working copy; nothing is materialized until every
    // step validated, then the result replaces the live scene as one edit.
    auto document = level_;
    auto placements = placements_;
    auto results = arrayValue();
    std::string selectAfter;
    for (std::size_t i = 0; i < commands.size(); ++i) {
        const auto& entry = commands[i];
        const auto prefix = "command_batch[" + std::to_string(i) + "]: ";
        const bool hasArguments = entry.isObject() && entry.contains("arguments");
        if (!entry.isObject() || entry.size() != (hasArguments ? 2u : 1u) || !entry.at("tool").isString())
            return fail(error, prefix + "expected {\"tool\": name, \"arguments\": {...}}");
        const auto& tool = entry.at("tool").str;
        if (!mutating(tool)) return fail(error, prefix + "tool not allowed in a batch: " + tool);
        const auto arguments = hasArguments ? entry.at("arguments") : objectValue();
        if (!arguments.isObject()) return fail(error, prefix + "arguments must be an object");
        Json result;
        if ((i > 0 && !resolveLevel(document, manifest_, generators_, placements, error)) ||
            !mutate(tool, arguments, placements, document, result, selectAfter, error)) return fail(error, prefix + error);
        results.arr.push_back(std::move(result));
    }
    if (!commit("command_batch", args, {std::move(document), manifest_}, std::move(selectAfter), error)) return false;
    response = object({{"results", results}, {"dirty", boolean(dirty())}});
    return true;
}
bool Session::geoImport(const Json& args, Json& response, std::string& error) {
    namespace fs = std::filesystem;
    if (!args.isObject()) return fail(error, "Arguments must be an object");
    for (const auto& member : args.obj)
        if (member.first != "id" && member.first != "bbox" && member.first != "zoom" &&
            member.first != "features" && member.first != "grid" && member.first != "place" &&
            member.first != "center" && member.first != "radiusMeters")
            return fail(error, "geo_import: unknown argument " + member.first);
    const auto& idValue = args.at("id");
    if (!idValue.isString() || !validId(idValue.str) || idValue.str.size() > 48)
        return fail(error, "geo_import: id must be a stable ID (max 48 chars)");
    GeoRequest request;
    std::string displayName;
    const bool hasBbox = args.contains("bbox");
    const bool hasPlace = args.contains("place");
    const bool hasCenter = args.contains("center");
    if (int(hasBbox) + int(hasPlace) + int(hasCenter) != 1)
        return fail(error, "geo_import: exactly one of bbox, place or center is required");
    if (hasBbox) {
        const auto& bboxValue = args.at("bbox");
        if (!bboxValue.isArray() || bboxValue.size() != 4) return fail(error, "geo_import: bbox must be [lonMin, latMin, lonMax, latMax]");
        for (std::size_t i = 0; i < 4; ++i) {
            if (!bboxValue[i].isNumber() || !std::isfinite(bboxValue[i].number)) return fail(error, "geo_import: bbox needs four finite numbers");
            request.bbox[i] = bboxValue[i].number;
        }
    } else if (hasPlace) {
        const auto& placeValue = args.at("place");
        if (!placeValue.isString() || placeValue.str.empty() || placeValue.str.size() > 200)
            return fail(error, "geo_import: place must be a non-empty string (max 200 chars)");
        if (!geoResolver_) return fail(error, "geo_import: geocoding is not set up (FUHGAME_PYTHON, FUHGAME_GEO_PREP_DIR)");
        if (!geoResolver_(placeValue.str, request.bbox, displayName, error))
            return fail(error, "geo_import: cannot resolve place: " + error);
    } else {
        const auto& centerValue = args.at("center");
        const auto& radiusValue = args.at("radiusMeters");
        if (!centerValue.isArray() || centerValue.size() != 2 ||
            !centerValue[0].isNumber() || !centerValue[1].isNumber())
            return fail(error, "geo_import: center must be [lon, lat]");
        if (!radiusValue.isNumber() || !std::isfinite(radiusValue.number))
            return fail(error, "geo_import: center needs radiusMeters (a finite number of meters)");
        if (!bboxFromCenterRadius(centerValue[0].number, centerValue[1].number, radiusValue.number, request.bbox))
            return fail(error, "geo_import: center/radiusMeters out of range (lat ±85, radius 1..100000 m)");
    }
    const auto& b = request.bbox;
    if (b[0] < -180 || b[2] > 180 || b[1] < -85 || b[3] > 85 || b[0] >= b[2] || b[1] >= b[3] ||
        b[2] - b[0] > 0.25 || b[3] - b[1] > 0.25)
        return fail(error, "geo_import: bbox must be ordered, in WGS84 range and at most 0.25 degrees per side");
    const auto integerIn = [](const Json& value, int low, int high) {
        return value.isNumber() && std::trunc(value.number) == value.number && value.number >= low && value.number <= high;
    };
    if (!integerIn(args.at("zoom"), 8, 15)) return fail(error, "geo_import: zoom must be an integer 8..15");
    request.zoom = static_cast<int>(args.at("zoom").number);
    if (args.contains("features")) {
        if (args.at("features").type != Json::Type::Bool) return fail(error, "geo_import: features must be a boolean");
        request.features = args.at("features").boolean;
    }
    LevelWorld world;
    if (args.contains("grid")) {
        if (!integerIn(args.at("grid"), LevelWorld::minGrid, LevelWorld::maxGrid)) return fail(error, "geo_import: grid must be 33..1025");
        world.grid = static_cast<int>(args.at("grid").number);
    }
    if (level_.world) world.seed = level_.world->seed;
    if (!geoFetcher_) return fail(error, "geo_import: downloads are not set up (FUHGAME_PYTHON, FUHGAME_GEO_PREP_DIR)");

    const auto& id = idValue.str;
    world.heightmapAssetId = id + "-heightmap";
    if (request.features) world.featuresAssetId = id + "-osm";
    for (const auto& asset : manifest_.assets)
        if (asset.id == world.heightmapAssetId || asset.id == world.featuresAssetId)
            return fail(error, "geo_import: asset ID already in the manifest: " + asset.id);
    const std::string folder = "assets/geo/";
    const std::vector<std::string> files = request.features
        ? std::vector<std::string>{id + ".png", id + ".json", id + "_osm.json"}
        : std::vector<std::string>{id + ".png", id + ".json"};
    std::error_code ec;
    const auto directory = root_ / "assets" / "geo";
    fs::create_directories(directory, ec);
    const auto real = fs::canonical(directory, ec);
    if (ec || real != directory) return fail(error, "geo_import: assets/geo must be a plain folder inside the project");
    for (const auto& file : files)
        if (fs::exists(directory / file, ec)) return fail(error, "geo_import: file exists, choose another id: " + folder + file);
    // Download into a private staging folder; publish only complete results.
    const auto staging = directory / (".import-" + id);
    fs::remove_all(staging, ec);
    if (!fs::create_directory(staging, ec) || ec) return fail(error, "geo_import: cannot create staging folder");
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); } } cleanup{staging};
    if (!geoFetcher_(request, staging / id, error)) return fail(error, "geo_import: " + error);
    for (const auto& file : files)
        if (!fs::is_regular_file(staging / file, ec)) return fail(error, "geo_import: download did not produce " + file);
    std::vector<fs::path> published;
    const auto unpublish = [&] { std::error_code ignored; for (const auto& path : published) fs::remove(path, ignored); };
    for (const auto& file : files) {
        fs::rename(staging / file, directory / file, ec);
        if (ec) { unpublish(); return fail(error, "geo_import: cannot move " + file + ": " + ec.message()); }
        published.push_back(directory / file);
    }
    State next{level_, manifest_};
    next.manifest.assets.push_back({world.heightmapAssetId, folder + id + ".png"});
    if (request.features) next.manifest.assets.push_back({world.featuresAssetId, folder + id + "_osm.json"});
    next.level.world = world;
    if (!commit("geo_import", args, std::move(next), "", error)) { unpublish(); return false; }
    const auto generated = runtime_->world;
    auto bboxJson = arrayValue();
    for (double value : request.bbox) bboxJson.arr.push_back(numberValue(value));
    response = object({{"heightmapAsset", stringValue(world.heightmapAssetId)},
        {"featuresAsset", world.featuresAssetId.empty() ? Json{} : stringValue(world.featuresAssetId)},
        {"bbox", std::move(bboxJson)},
        {"place", displayName.empty() ? Json{} : stringValue(displayName)},
        {"sizeX", numberValue(generated ? generated->sizeX : 0)}, {"sizeZ", numberValue(generated ? generated->sizeZ : 0)},
        {"dirty", boolean(dirty())}});
    return true;
}
bool Session::propCreate(const Json& args, Json& response, std::string& error) {
    namespace fs = std::filesystem;
    if (!args.isObject()) return fail(error, "prop_create: arguments must be an object");
    for (const auto& member : args.obj)
        if (member.first != "era" && member.first != "kind" && member.first != "seed" && member.first != "variation" &&
            member.first != "wear" && member.first != "id" && member.first != "translation")
            return fail(error, "prop_create: unknown argument " + member.first);
    if (!args.at("era").isString() || !args.at("kind").isString()) return fail(error, "prop_create: era and kind are required");
    PeriodProp prop;
    prop.era = args.at("era").str; prop.kind = args.at("kind").str;
    if (args.contains("seed")) {
        const auto& seed = args.at("seed");
        if (!seed.isNumber() || std::trunc(seed.number) != seed.number || seed.number < 0 || seed.number > 4294967295.0)
            return fail(error, "prop_create: seed must be an integer 0..4294967295");
        prop.seed = std::uint32_t(seed.number);
    }
    for (const char* field : {"variation", "wear"})
        if (args.contains(field)) {
            const auto& value = args.at(field);
            if (!value.isNumber() || !std::isfinite(value.number)) return fail(error, std::string("prop_create: ") + field + " must be a number");
            (std::string(field) == "variation" ? prop.variation : prop.wear) = std::round(value.number * 100.0) / 100.0;
        }
    if (!validatePeriodProp(prop, error)) return fail(error, "prop_create: " + error.substr(error.find(':') + 2));
    std::string id = prop.era + "-" + prop.kind + "-" + std::to_string(prop.seed);
    std::replace(id.begin(), id.end(), '_', '-');
    if (args.contains("id")) {
        if (!args.at("id").isString() || !validId(args.at("id").str) || args.at("id").str.size() > 64)
            return fail(error, "prop_create: id must be a stable ID (max 64 chars)");
        id = args.at("id").str;
    }
    std::optional<std::array<double, 3>> translation;
    if (args.contains("translation")) {
        const auto& value = args.at("translation");
        if (!value.isArray() || value.size() != 3) return fail(error, "prop_create: translation must be three numbers");
        std::array<double, 3> t{};
        for (std::size_t i = 0; i < 3; ++i) {
            if (!value[i].isNumber() || !std::isfinite(value[i].number)) return fail(error, "prop_create: translation must be three numbers");
            t[i] = value[i].number;
        }
        translation = t;
    }
    // The prefab document: one entity with a transform and the period prop.
    const std::string path = "prefabs/props/" + id + ".json";
    auto fields = object({{"era", stringValue(prop.era)}, {"kind", stringValue(prop.kind)},
        {"seed", numberValue(prop.seed)}, {"variation", numberValue(prop.variation)}, {"wear", numberValue(prop.wear)}});
    auto components = arrayValue();
    components.arr.push_back(object({{"type", stringValue("scene.transform")}, {"version", numberValue(1)}, {"fields", objectValue()}}));
    components.arr.push_back(object({{"type", stringValue("prop.period")}, {"version", numberValue(1)}, {"fields", fields}}));
    auto entities = arrayValue();
    entities.arr.push_back(object({{"id", stringValue("base")}, {"parent", Json{}}, {"components", components}}));
    const auto text = io::writeJson(object({{"formatVersion", numberValue(1)}, {"id", stringValue(id)}, {"entities", entities}})) + "\n";

    // Searchable in the asset browser: category by family, tags era and kind.
    const auto family = periodPropFamily(prop.era, prop.kind);
    std::string kindTag = prop.kind;
    std::replace(kindTag.begin(), kindTag.end(), '_', '-');
    AssetReference asset{id, path, family == "furniture" ? "moebel" : family == "door" ? "tueren" :
        family == "tool" ? "werkzeug" : family == "container" ? "kisten" : family == "lighting" ? "lampen" : "props",
        {prop.era, kindTag}, {}};
    if (!placePrefab("prop_create", args, "props", text, std::move(asset), translation, response, error)) return false;
    response.obj["family"] = stringValue(family);
    return true;
}
bool Session::placePrefab(const std::string& tool, const Json& args, const std::string& folder, const std::string& text,
                          AssetReference reference, const std::optional<std::array<double, 3>>& translation,
                          Json& response, std::string& error) {
    namespace fs = std::filesystem;
    const auto id = reference.id, path = reference.path;
    State next{level_, manifest_};
    bool registered = false;
    for (const auto& asset : manifest_.assets)
        if (asset.id == id) {
            if (asset.path != path) return fail(error, tool + ": asset ID already used: " + id);
            registered = true;
        }
    // Never overwrite: an existing file must hold exactly this prefab.
    std::error_code ec;
    const auto directory = root_ / "prefabs" / folder;
    const auto file = root_ / path;
    bool created = false;
    if (fs::exists(file, ec)) {
        std::string existing;
        if (!readProjectDocument(root_, path, 1u << 20, existing, error)) return fail(error, tool + ": " + error);
        if (existing != text) return fail(error, tool + ": " + path + " exists with other content, choose another id");
    } else {
        if (registered) return fail(error, tool + ": " + path + " is missing");
        fs::create_directories(directory, ec);
        if (ec || fs::canonical(directory, ec) != fs::weakly_canonical(directory))
            return fail(error, tool + ": prefabs/" + folder + " must be a plain folder inside the project");
        if (!writeProjectDocument(root_, path, text, error)) return fail(error, tool + ": " + error);
        created = true;
    }
    if (!registered) next.manifest.assets.push_back(std::move(reference));
    std::string placementId, selectAfter;
    if (translation) {
        std::set<std::string> taken;
        for (const auto& item : placements_) taken.insert(item.id);
        for (const auto& item : level_.overrides) taken.insert(item.targetId);
        for (int n = 1; n <= 1024 && placementId.empty(); ++n)
            if (!taken.count(id + "-" + std::to_string(n))) placementId = id + "-" + std::to_string(n);
        if (placementId.empty() || !validId(placementId)) return fail(error, tool + ": no free placement ID");
        LevelPlacement placement;
        placement.id = placementId; placement.prefabAssetId = id;
        placement.transform.translation = *translation;
        next.level.authored.push_back(placement);
        selectAfter = placementId;
    }
    const bool changed = !registered || translation;
    if (changed && !commit(tool, args, std::move(next), selectAfter, error)) {
        if (created) fs::remove(file, ec);
        return false;
    }
    response = object({{"asset", stringValue(id)}, {"path", stringValue(path)}, {"created", boolean(created)},
        {"placement", placementId.empty() ? Json{} : stringValue(placementId)}, {"dirty", boolean(dirty())}});
    return true;
}
MeshSettings Session::meshSettings(const std::string& id) const {
    for (const auto& mesh : manifest_.meshes) if (mesh.id == id) return mesh;
    MeshSettings settings;
    settings.id = id;
    return settings;
}
void Session::markSaved() { savedState_ = encodeState({level_, manifest_}); }

bool Session::meshes(std::vector<MeshLibrary::Entry>& output, std::string& error) const {
    if (!runtime_) return fail(error, "No project open");
    return meshLibrary_.list(root_, manifest_, output, error);
}
bool Session::bringIn(const std::filesystem::path& source, const std::string& folderName, const std::vector<std::string>& extensions,
                      const std::function<bool(const std::filesystem::path&, std::string&)>& check, std::string& relative, std::string& error) {
    namespace fs = std::filesystem;
    if (!runtime_) return fail(error, "No project open");
    std::error_code ec;
    const auto file = fs::canonical(source, ec);
    if (ec || !fs::is_regular_file(file, ec)) return fail(error, "File not found: " + source.u8string());
    const auto inside = file.lexically_relative(root_);
    if (!inside.empty() && *inside.begin() != "..") { relative = inside.generic_u8string(); return true; } // already in the project
    auto extension = file.extension().u8string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (std::find(extensions.begin(), extensions.end(), extension) == extensions.end()) {
        std::string known;
        for (const auto& each : extensions) known += (known.empty() ? "" : ", ") + each;
        return fail(error, "Only these files can be brought in: " + known);
    }
    if (!check(file, error)) return false; // before anything is written
    const auto id = meshIdFrom(file.stem().u8string());
    const auto folder = root_ / fs::u8path(folderName);
    fs::create_directories(folder, ec);
    if (ec || fs::canonical(folder, ec) != fs::weakly_canonical(folder))
        return fail(error, folderName + " must be a plain folder inside the project");
    for (int n = 1; n <= 999; ++n) {
        const auto name = id + (n > 1 ? "-" + std::to_string(n) : "") + extension;
        relative = folderName + "/" + name;
        if (sameFile(file, folder / name)) return true; // imported before
        if (fs::exists(folder / name, ec)) continue;
        if (!fs::copy_file(file, folder / name, ec) || ec) return fail(error, "Cannot copy the file into the project: " + ec.message());
        return true;
    }
    return fail(error, "Too many files named " + id + extension);
}
bool Session::importMeshFile(const std::filesystem::path& source, const std::string& replace, Json& response, std::string& error) {
    std::string relative;
    if (!bringIn(source, "assets/models", {".glb"}, [](const auto& file, std::string& problem) {
            fuhgl::render::MeshData check;
            return importGltfMesh(file, check, problem);
        }, relative, error)) return false;
    auto args = object({{"path", stringValue(relative)}});
    if (!replace.empty()) args.obj["id"] = stringValue(replace);
    return call("mesh_import", args, response, error);
}
namespace {
/// The kind of layer a file of the project can serve.
std::optional<EffectLayerKind> effectFileKind(const std::string& path) {
    for (const auto kind : {EffectLayerKind::Particles, EffectLayerKind::Mesh, EffectLayerKind::Sound})
        if (isImportedEffectReferenceCompatible(kind, AssetReference{"file", path, "", {}, {}})) return kind;
    return std::nullopt;
}
bool checkEffectFile(const std::filesystem::path& folder, const std::string& path, std::string& error) {
    const AssetReference reference{"file", path, "", {}, {}};
    const auto kind = effectFileKind(path);
    if (!kind) return fail(error, "An effect can use pictures (.png, .jpg), models (.glb, .gltf) and sounds (.ogg, .wav, .sound.json)");
    if (*kind != EffectLayerKind::Sound) return checkSourceEffectAsset(folder, reference, *kind, error);
    audio::Sound sound;
    return runtime::loadSoundPath(folder, path, 0, sound, error);
}
} // namespace
bool Session::importEffectFile(const std::filesystem::path& source, Json& response, std::string& error) {
    std::string relative;
    if (!bringIn(source, "assets/effects", {".png", ".jpg", ".jpeg", ".glb", ".ogg", ".wav"}, [](const auto& file, std::string& problem) {
            return checkEffectFile(file.parent_path(), file.filename().u8string(), problem);
        }, relative, error)) return false;
    return call("effect_asset_import", object({{"path", stringValue(relative)}}), response, error);
}
bool Session::effectAssetImport(const Json& args, Json& response, std::string& error) {
    if (!(exactFields(args, {"path"}) || exactFields(args, {"path", "id"})) || !args.at("path").isString() ||
        (args.contains("id") && !args.at("id").isString())) return fail(error, "effect_asset_import takes path and optionally id");
    if (play_.running()) return fail(error, "Stop play before importing");
    if (!pendingAssetManifestBase_.empty()) return fail(error, "Save the new asset registration first (project_save)");
    const auto& path = args.at("path").str;
    const auto finish = [&](const AssetReference& asset, bool added) {
        response = object({{"asset", stringValue(asset.id)}, {"path", stringValue(asset.path)}, {"added", boolean(added)}, {"dirty", boolean(dirty())}});
        return true;
    };
    if (!checkEffectFile(root_, path, error)) return fail(error, "effect_asset_import: " + error);
    for (const auto& asset : manifest_.assets) if (asset.path == path) return finish(asset, false);
    const auto taken = [&](const std::string& id) {
        return std::any_of(manifest_.assets.begin(), manifest_.assets.end(), [&](const auto& asset) { return asset.id == id; });
    };
    auto id = args.contains("id") ? args.at("id").str : meshIdFrom(std::filesystem::u8path(path).stem().u8string());
    if (args.contains("id") && taken(id)) return fail(error, "effect_asset_import: there is an asset " + id + " already");
    for (int n = 2; taken(id); ++n) id = meshIdFrom(std::filesystem::u8path(path).stem().u8string()) + "-" + std::to_string(n);
    AssetReference asset{id, path, "", {}, {}};
    Manifest disk;
    State next{level_, manifest_};
    next.manifest.assets.push_back(asset);
    if (!loadManifest(root_, disk, error)) return false;
    disk.assets.push_back(asset); // only this; other unsaved changes stay unsaved
    std::string encoded;
    if (!encodeManifest(disk, encoded, error)) return false;
    const bool clean = encodeState({level_, manifest_}) == savedState_;
    if (!commit("effect_asset_import", object({{"path", stringValue(path)}, {"id", stringValue(id)}}), std::move(next), selection_, error) ||
        !saveManifest(root_, disk, error)) return false;
    if (clean) markSaved();
    return finish(asset, true);
}
bool Session::meshCommand(const std::string& tool, const Json& args, Json& response, std::string& error) {
    std::vector<MeshLibrary::Entry> entries;
    if (!meshLibrary_.list(root_, manifest_, entries, error)) return false;
    const auto entryJson = [&](const MeshLibrary::Entry& entry) {
        const auto& s = entry.settings;
        auto tint = arrayValue();
        for (double part : s.tint) tint.arr.push_back(numberValue(part));
        auto result = object({{"id", stringValue(s.id)},
            {"origin", stringValue(!entry.fromModule ? "import" : s.file.empty() ? "module" : "replaced")},
            {"file", s.file.empty() ? Json{} : stringValue(s.file)}, {"percent", numberValue(s.percent)}, {"scale", numberValue(s.scale)},
            {"yaw", numberValue(s.yaw)}, {"tint", std::move(tint)}, {"changed", boolean(!s.unchanged() || (entry.fromModule && !s.file.empty()))}});
        std::string problem = entry.problem;
        const auto shown = problem.empty() ? meshLibrary_.find(root_, manifest_, s.id, problem) : nullptr;
        if (!shown) { result.obj["problem"] = stringValue(problem); return result; }
        math::Vec3 low, high;
        const auto whole = wholeFrame(*shown);
        frameBounds(whole, low, high);
        result.obj["frames"] = numberValue(double(shown->frames.size()));
        if (shown->frames.size() > 1) result.obj["stride"] = numberValue(shown->stride);
        if (!shown->marks.empty()) result.obj["marks"] = encodeModelMarks(shown->marks);
        if (!shown->sockets.empty()) {
            auto names = arrayValue();
            for (const auto& socket : shown->sockets) names.arr.push_back(stringValue(socket.name));
            result.obj["sockets"] = std::move(names);
        }
        if (!entry.notes.animations.empty()) {
            auto names = arrayValue();
            for (const auto& name : entry.notes.animations) names.arr.push_back(stringValue(name));
            result.obj["animations"] = std::move(names);
            result.obj["animation"] = stringValue(entry.notes.animation.empty() ? noAnimation : entry.notes.animation);
            result.obj["seconds"] = numberValue(shown->seconds);
        }
        result.obj["triangles"] = numberValue(double(fuhgl::render::triangleCount(whole)));
        result.obj["fullTriangles"] = numberValue(double(fuhgl::render::triangleCount(wholeFrame(*entry.source))));
        result.obj["size"] = vector({high.x - low.x, high.y - low.y, high.z - low.z});
        return result;
    };
    const auto finish = [&](const std::string& id) {
        if (!meshLibrary_.list(root_, manifest_, entries, error)) return false;
        for (const auto& entry : entries) if (entry.settings.id == id) response = entryJson(entry);
        response.obj["dirty"] = boolean(dirty());
        return true;
    };
    if (tool == "mesh_list") {
        if (args.size() != 0) return fail(error, "mesh_list takes no arguments");
        auto list = arrayValue();
        for (const auto& entry : entries) list.arr.push_back(entryJson(entry));
        response = object({{"meshes", std::move(list)}});
        return true;
    }
    State next{level_, manifest_};
    auto& meshes = next.manifest.meshes;
    if (tool == "mesh_import") {
        for (const auto& member : args.obj) if (member.first != "path" && member.first != "id" && member.first != "animation") return fail(error, "mesh_import: unknown argument " + member.first);
        if (!args.at("path").isString() || !isMeshPath(args.at("path").str) || (args.contains("id") && !args.at("id").isString()) ||
            (args.contains("animation") && !args.at("animation").isString()))
            return fail(error, "mesh_import: path must be a .glb or .gltf file of the project, for example assets/models/tree.glb");
        const auto& path = args.at("path").str;
        std::filesystem::path file;
        MeshImportNotes notes;
        fuhgl::render::MeshData check;
        if (!resolveProjectFile(root_, path, file, error) || !importGltfMesh(file, check, error, &notes)) return fail(error, "mesh_import: " + error);
        const auto id = args.contains("id") ? args.at("id").str : meshIdFrom(std::filesystem::u8path(path).stem().u8string());
        if (!validId(id) || id.size() > 64) return fail(error, "mesh_import: id must be a stable ID (max 64 chars)");
        const auto known = std::find_if(entries.begin(), entries.end(), [&](const auto& e) { return e.settings.id == id; });
        if (known != entries.end() && !args.contains("id") && known->settings.file != path)
            return fail(error, "mesh_import: a mesh " + id + " exists already; pass id to replace it or to choose another name");
        auto entry = std::find_if(meshes.begin(), meshes.end(), [&](const auto& m) { return m.id == id; });
        if (entry == meshes.end()) { meshes.emplace_back(); entry = meshes.end() - 1; entry->id = id; }
        entry->file = path;
        entry->animation.clear();
        if (args.contains("animation")) {
            entry->animation = args.at("animation").str;
            if (!knownAnimation(notes, entry->animation)) return fail(error, "mesh_import: the file has no animation " + entry->animation);
        } else if (notes.animations.size() > 1) {
            const bool walks = known != entries.end() && known->fromModule && known->source && known->source->stride > 0.f;
            entry->animation = matchingAnimation(id, walks, notes.animations);
        }
        if (!commit(tool, args, std::move(next), selection_, error) || !finish(id)) return false;
        response.obj["notes"] = object({{"tooManyBones", boolean(notes.tooManyBones)}, {"tooLargeToAnimate", boolean(!notes.animations.empty() && response.at("frames").number < 2 && response.at("animation").str == noAnimation && args.at("animation").str != noAnimation)},
            {"texturesBaked", numberValue(double(notes.textures))}, {"texturesUnreadable", numberValue(double(notes.undecodedTextures))}});
        return true;
    }
    if (!args.at("id").isString()) return fail(error, tool + ": id is required (see mesh_list)");
    const auto& id = args.at("id").str;
    const auto known = std::find_if(entries.begin(), entries.end(), [&](const auto& e) { return e.settings.id == id; });
    if (known == entries.end()) return fail(error, tool + ": unknown mesh " + id);
    const auto stored = [&] { return std::find_if(meshes.begin(), meshes.end(), [&](const auto& m) { return m.id == id; }); };
    if (tool == "mesh_set") {
        auto settings = known->settings;
        for (const auto& member : args.obj) {
            const auto& v = member.second;
            if (member.first == "id") continue;
            if (member.first == "percent" && v.isNumber() && std::trunc(v.number) == v.number && v.number >= MeshSettings::minPercent && v.number <= 100) settings.percent = int(v.number);
            else if (member.first == "scale" && v.isNumber()) settings.scale = v.number;
            else if (member.first == "yaw" && v.isNumber()) settings.yaw = v.number;
            else if (member.first == "stride" && v.isNumber()) settings.stride = v.number;
            else if (member.first == "animation" && v.isString() && knownAnimation(known->notes, v.str)) settings.animation = v.str;
            else if (member.first == "tint" && readVector(v, settings.tint)) continue;
            else if (member.first == "marks" && v.isNull()) settings.marks.reset(); // those of the module again
            else if (member.first == "marks") {
                std::vector<ModelMark> marks;
                if (!decodeModelMarks(v, marks, error)) return fail(error, "mesh_set: " + error);
                for (const auto& mark : marks)
                    if (!mark.effect.empty() && std::none_of(manifest_.assets.begin(), manifest_.assets.end(), [&](const auto& asset) { return asset.id == mark.effect && assetCategory(asset) == "effekte"; }))
                        return fail(error, "mesh_set: unknown effect asset " + mark.effect);
                settings.marks = std::move(marks);
            }
            else return fail(error, "mesh_set takes percent (whole number 1..100), scale, yaw (degrees), stride (metres, 0 = automatic), "
                                        "tint (three numbers), animation (a name from mesh_list or none) and marks (a list, null = those of the module)");
        }
        if (args.size() < 2) return fail(error, "mesh_set: nothing to change");
        if (!settings.valid()) return fail(error, "mesh_set: percent 1..100, scale 0.001..1000, yaw -360..360, stride 0..100, tint 0..4");
        const auto entry = stored();
        if (settings.file.empty() && settings.unchanged()) { if (entry != meshes.end()) meshes.erase(entry); }
        else if (entry != meshes.end()) *entry = settings;
        else meshes.push_back(settings);
        return commit(tool, args, std::move(next), selection_, error) && finish(id);
    }
    if (tool == "mesh_reset" && exactFields(args, {"id"})) {
        const auto entry = stored();
        if (entry != meshes.end()) {
            if (known->fromModule) meshes.erase(entry); // back to the module's own mesh
            else { MeshSettings plain; plain.id = id; plain.file = entry->file; plain.animation = entry->animation; *entry = plain; }
        }
        return commit(tool, args, std::move(next), selection_, error) && finish(id);
    }
    if (tool == "mesh_remove" && exactFields(args, {"id"})) {
        if (known->fromModule) return fail(error, "mesh_remove: " + id + " belongs to the game module; use mesh_reset");
        for (const auto& placement : placements_)
            if (placement.prefabAssetId == "mesh-" + id) return fail(error, "mesh_remove: still placed as " + placement.id);
        const auto entry = stored();
        if (entry != meshes.end()) meshes.erase(entry);
        if (!commit(tool, args, std::move(next), selection_, error)) return false;
        response = object({{"id", stringValue(id)}, {"dirty", boolean(dirty())}}); // the file stays on disk
        return true;
    }
    if (tool == "mesh_place" && (exactFields(args, {"id"}) || exactFields(args, {"id", "translation"}))) {
        if (!known->problem.empty()) return fail(error, "mesh_place: " + known->problem);
        std::array<double, 3> translation{};
        if (args.contains("translation") && !readVector(args.at("translation"), translation))
            return fail(error, "mesh_place: translation must be three numbers");
        const auto asset = "mesh-" + id;
        auto components = arrayValue();
        components.arr.push_back(object({{"type", stringValue("scene.transform")}, {"version", numberValue(1)}, {"fields", objectValue()}}));
        components.arr.push_back(object({{"type", stringValue("mesh.model")}, {"version", numberValue(1)}, {"fields", object({{"mesh", stringValue(id)}})}}));
        auto prefabEntities = arrayValue();
        prefabEntities.arr.push_back(object({{"id", stringValue("base")}, {"parent", Json{}}, {"components", components}}));
        const auto text = io::writeJson(object({{"formatVersion", numberValue(1)}, {"id", stringValue(asset)}, {"entities", prefabEntities}})) + "\n";
        return placePrefab(tool, args, "meshes", text, {asset, "prefabs/meshes/" + id + ".json", "props", {"mesh"}, {}}, translation, response, error);
    }
    return fail(error, "Invalid arguments for " + tool);
}
bool Session::effectCreate(const Json& args, Json& response, std::string& error) {
    if (!exactFields(args, {"id","name","template"}) || !args.at("id").isString() ||
        !args.at("name").isString() || !args.at("template").isString())
        return fail(error, "effect_create requires id, name and template (fire or sparks)");
    if (play_.running() || dirty() || !pendingAssetManifestBase_.empty())
        return fail(error, "Stop play and save the current project/effect before creating a recipe");
    Manifest disk;
    std::string diskJson, currentJson, levelJson;
    if (!loadManifest(root_, disk, error) || !encodeManifest(disk, diskJson, error) ||
        !encodeManifest(manifest_, currentJson, error) || !encodeLevel(level_, manifest_, levelJson, error)) return false;
    if (diskJson != currentJson)
        return fail(error, "Project manifest changed on disk; reopen the project before creating a recipe");
    const auto& id = args.at("id").str;
    const auto& preset = args.at("template").str;
    State next{level_, manifest_};
    if (!createEffectTemplateAsset(root_, manifest_, id, args.at("name").str, preset, next.manifest, error)) return false;
    const std::string path = next.manifest.assets.back().path;
    // The existing history owns registration; like other asset creation tools
    // it does not delete the authored file when the registration is undone.
    if (!commit("effect_create", args, std::move(next), selection_, error)) {
        // Do not delete a potentially independently changed file. This is a
        // valid, unregistered recipe, and failure clearly identifies its path.
        return fail(error, "Effect file created but registration failed (" + path + "): " + error);
    }
    effectPreview_.stop();
    effectDraft_.reset(); // creation required a clean prior draft
    pendingAssetManifestBase_ = std::move(diskJson);
    pendingAssetLevel_ = std::move(levelJson);
    response = object({{"asset", stringValue(id)}, {"path", stringValue(path)}, {"dirty", boolean(true)}});
    return true;
}
void Session::fillQuestPalette(const QuestNodeRegistry& registry) {
    auto& palette = questPalette_;
    palette = {};
    palette.registry = &registry;
    for (const auto& asset : manifest_.assets) palette.assets.emplace_back(asset.id, asset.path);
    palette.texts = quests::textKeys(root_);
    GameProject project; // what can be chosen; a broken level only shortens the lists
    std::string ignored;
    if (!loadGameProject(root_, manifest_, project, ignored, registry)) return;
    for (const auto& item : project.game.items) palette.items.push_back(item.id);
    for (const auto& level : project.levelPaths) palette.levels.push_back(level.first);
    for (const auto& [id, graph] : project.quests) {
        auto& names = palette.questParameters[id];
        for (const auto& parameter : graph.parameters) names.push_back(parameter.id);
    }
}
bool Session::questDefinitions(const QuestNodeRegistry& registry, std::map<std::string, Json>& output, std::string& error) const {
    QuestCatalog catalog;
    if (!loadQuestCatalog(root_, manifest_, catalog, error, registry)) return false;
    std::map<std::string, Json> found;
    for (const auto& [id, graph] : catalog) {
        std::string text;
        if (!encodeQuestGraph(graph, text, error) || !io::parseJson(text, found[id], &error)) return false;
    }
    if (!questDraft_.assetId().empty()) found[questDraft_.assetId()] = questDraft_.definition();
    output = std::move(found);
    return true;
}
bool Session::questCommand(const std::string& tool, const Json& args, Json& response, std::string& error) {
    const bool readOnly = tool == "quest_list" || tool == "quest_node_catalog" ||
                          tool == "quest_inspect" || tool == "quest_validate" || tool == "quest_form" || tool == "quest_layout" || tool == "quest_templates" || tool == "quest_overview";
    if (!readOnly && play_.running()) return fail(error, "Stop play before editing quests");
    QuestNodeRegistry registry;
    if (!modules_.questNodes(manifest_, registry, error)) return false;
    if (tool == "quest_create") {
        if (!args.at("id").isString()) return fail(error, "quest_create requires a stable asset ID");
        for (const auto& [name, value] : args.obj)
            if (!(name == "once" ? value.isBool() : value.isString()) || (name != "id" && name != "template" && name != "event" && name != "action" && name != "once"))
                return fail(error, "quest_create takes id and either template or event with optional action and once");
        if (args.contains("template") ? args.size() != 2 : !args.contains("event") && args.size() != 1)
            return fail(error, "quest_create takes id and either template or event with optional action and once");
        if (dirty() || !pendingAssetManifestBase_.empty())
            return fail(error, "Save the current project and asset drafts before creating a quest");
        Manifest disk;
        std::string diskJson, currentJson, levelJson;
        if (!loadManifest(root_, disk, error) || !encodeManifest(disk, diskJson, error) ||
            !encodeManifest(manifest_, currentJson, error) || !encodeLevel(level_, manifest_, levelJson, error)) return false;
        if (diskJson != currentJson)
            return fail(error, "Project manifest changed on disk; reopen the project before creating a quest");
        if (manifest_.game.empty()) return fail(error, "Quest assets require a game document");
        GameDefinition game;
        if (!loadGameDefinition(root_, manifest_, game, error)) return false;
        const auto id = args.at("id").str;
        State next{level_, manifest_};
        Json definition;
        if (args.size() > 1) {
            quests::Definitions known;
            fillQuestPalette(registry);
            const bool made = questDefinitions(registry, known, error) && (args.contains("template")
                ? quests::fromTemplate(args.at("template").str, id, questPalette_, known, definition, error)
                : quests::fromRule(id, args.at("event").str, args.at("action").str, !args.contains("once") || args.at("once").boolean, questPalette_, definition, error));
            questPalette_ = {}; // the new quest belongs to the next one
            if (!made) return false;
        }
        if (!QuestDraft::createTemplate(root_, manifest_, registry, id, next.manifest, error, definition)) return false;
        const auto path = next.manifest.assets.back().path;
        // Match effect_create: project history owns registration; undo never
        // deletes a source file that another process might already have edited.
        if (!commit(tool, args, std::move(next), selection_, error))
            return fail(error, "Quest file created but registration failed (" + path + "): " + error);
        questDraft_.reset();
        pendingAssetManifestBase_ = std::move(diskJson);
        pendingAssetLevel_ = std::move(levelJson);
        response = object({{"asset", stringValue(id)}, {"path", stringValue(path)}, {"dirty", boolean(true)}});
        return true;
    }
    if (!pendingAssetManifestBase_.empty() && tool == "quest_open")
        return fail(error, "Save the new asset registration first (project_save)");
    if (tool == "quest_node_catalog") {
        Json candidate, facts;
        if (!questDraft_.call(root_, manifest_, registry, tool, args, candidate, error) ||
            !quest_authoring::factChoices(modules_, manifest_, facts, error)) return false;
        for (auto& node : candidate.arr)
            if (node.at("kind").str == "guard") node.obj["facts"] = std::move(facts);
        response = std::move(candidate);
        return true;
    }
    if (tool == "quest_templates" && args.size() == 0) {
        auto list = arrayValue();
        for (const auto& item : quests::templates())
            list.arr.push_back(object({{"id", stringValue(item.id)}, {"name", stringValue(item.name)}, {"description", stringValue(item.description)}}));
        for (const auto& asset : manifest_.assets) if (isQuestPath(asset.path))
            list.arr.push_back(object({{"id", stringValue("quest:" + asset.id)}, {"name", stringValue("Kopie von " + asset.id)}, {"description", stringValue("Ohne die automatischen Starts.")}}));
        auto events = arrayValue(), actions = arrayValue();
        for (const auto& [id, event] : registry.eventSchemas().descriptors()) { (void)event; events.arr.push_back(stringValue(id)); }
        for (const auto& [id, action] : registry.actionSchemas().descriptors()) { (void)action; actions.arr.push_back(stringValue(id)); }
        response = object({{"templates", std::move(list)}, {"events", std::move(events)}, {"actions", std::move(actions)}});
        return true;
    }
    if (tool == "quest_overview" && args.size() == 0) {
        quests::Definitions known;
        if (!questDefinitions(registry, known, error)) return false;
        auto starts = arrayValue(), ties = arrayValue(), alone = arrayValue(), places = objectValue();
        for (const auto& rule : quests::rules(known)) starts.arr.push_back(object({{"quest", stringValue(rule.quest)}, {"id", stringValue(rule.id)}, {"text", stringValue(rule.text)}}));
        for (const auto& link : quests::links(known))
            ties.arr.push_back(object({{"from", stringValue(link.from)}, {"to", stringValue(link.to)}, {"kind", stringValue(quests::linkName(link.kind))}, {"via", stringValue(link.via)}}));
        for (const auto& id : quests::unstarted(known)) alone.arr.push_back(stringValue(id));
        auto picture = quests::picture(known);
        for (const auto& [id, at] : quests::pictureLayout(picture)) { auto place = arrayValue(); place.arr = {numberValue(at.x), numberValue(at.y)}; places.obj[id] = std::move(place); }
        response = object({{"rules", std::move(starts)}, {"links", std::move(ties)}, {"unstarted", std::move(alone)}, {"picture", std::move(picture)}, {"places", std::move(places)}});
        return true;
    }
    auto& palette = questPalette_;
    palette.registry = &registry;
    if (tool == "quest_open" || ((tool == "quest_form" || tool == "quest_batch") && palette.assets.size() != manifest_.assets.size())) {
        fillQuestPalette(registry);
    }
    const bool done = questDraft_.call(root_, manifest_, registry, tool, args, response, error, palette);
    palette.registry = nullptr; // borrowed for this call
    return done;
}
bool Session::gameCreate(const std::string& tool, const Json& args, Json& response, std::string& error) {
    namespace fs = std::filesystem;
    const bool isBody = tool == "body_create";
    const bool isNpc = tool == "npc_create";
    if (!args.isObject()) return fail(error, tool + ": arguments must be an object");
    const std::set<std::string> allowed = isBody
        ? std::set<std::string>{"shape", "size", "mass", "bounce", "friction", "ccd", "stationary", "id", "translation"}
        : isNpc ? std::set<std::string>{"behavior", "speed", "sight", "patrol", "radius", "height", "id", "translation"}
        : std::set<std::string>{"size", "once", "message", "who", "id", "translation"};
    for (const auto& member : args.obj)
        if (!allowed.count(member.first)) return fail(error, tool + ": unknown argument " + member.first);
    auto three = [&](const char* name, std::array<double, 3>& out) {
        const auto& value = args.at(name);
        if (!value.isArray() || value.size() != 3) return fail(error, tool + ": " + name + " must be three numbers");
        for (std::size_t i = 0; i < 3; ++i) {
            if (!value[i].isNumber() || !std::isfinite(value[i].number)) return fail(error, tool + ": " + name + " must be three numbers");
            out[i] = std::round(value[i].number * 100.0) / 100.0;
        }
        return true;
    };
    auto number = [&](const char* name, double& out) {
        if (!args.contains(name)) return true;
        const auto& value = args.at(name);
        if (!value.isNumber() || !std::isfinite(value.number)) return fail(error, tool + ": " + name + " must be a number");
        out = std::round(value.number * 100.0) / 100.0;
        return true;
    };
    std::array<double, 3> size{isBody ? 1.0 : 2.0, isBody ? 1.0 : 2.0, isBody ? 1.0 : 2.0};
    if (args.contains("size") && !three("size", size)) return false;
    const auto vec = [](const std::array<double, 3>& v) { return vector({v[0], v[1], v[2]}); };
    std::string base;
    Json fields;
    if (isNpc) {
        GameNpc npc;
        if (args.contains("behavior")) {
            if (!args.at("behavior").isString()) return fail(error, "npc_create: behavior must be patrol, chase or guard");
            npc.behavior = args.at("behavior").str;
        }
        if (!number("speed", npc.speed) || !number("sight", npc.sight) || !number("radius", npc.radius) ||
            !number("height", npc.height)) return false;
        std::array<double, 3> patrol{4.0, 0.0, 0.0};
        if (args.contains("patrol") && !three("patrol", patrol)) return false;
        npc.patrol = {float(patrol[0]), float(patrol[1]), float(patrol[2])};
        if (!validateGameNpc(npc, error)) return fail(error, "npc_create: " + error.substr(error.find(':') + 2));
        base = npc.behavior;
        fields = object({{"behavior", stringValue(npc.behavior)}, {"speed", numberValue(npc.speed)},
                         {"sight", numberValue(npc.sight)}, {"patrol", vec(patrol)}, {"radius", numberValue(npc.radius)},
                         {"height", numberValue(npc.height)}});
    } else if (isBody) {
        GameBody body;
        if (!args.contains("shape") || !args.at("shape").isString()) return fail(error, "body_create: shape (box, ball, capsule or cylinder) is required");
        body.shape = args.at("shape").str;
        body.size = {float(size[0]), float(size[1]), float(size[2])};
        if (body.shape == "ball") { size[1] = size[2] = size[0]; body.size = {float(size[0]), float(size[0]), float(size[0])}; }
        if (!number("mass", body.mass) || !number("bounce", body.bounce) || !number("friction", body.friction)) return false;
        if (args.contains("ccd")) {
            if (args.at("ccd").type != Json::Type::Bool) return fail(error, "body_create: ccd must be a boolean");
            body.continuousCollision = args.at("ccd").boolean;
        }
        if (args.contains("stationary")) {
            if (args.at("stationary").type != Json::Type::Bool) return fail(error, "body_create: stationary must be a boolean");
            body.stationary = args.at("stationary").boolean;
        }
        if (!validateGameBody(body, error)) return fail(error, "body_create: " + error.substr(error.find(':') + 2));
        base = body.stationary ? "anchor" : body.shape;
        fields = object({{"shape", stringValue(body.shape)}, {"size", vec(size)}, {"mass", numberValue(body.mass)},
                         {"bounce", numberValue(body.bounce)}, {"friction", numberValue(body.friction)}});
        // Omit the true default to keep byte-identical legacy prefabs reusable.
        if (!body.continuousCollision) fields.obj["ccd"] = boolean(false);
        if (body.stationary) fields.obj["stationary"] = boolean(true);
    } else {
        GameTrigger trigger;
        trigger.size = {float(size[0]), float(size[1]), float(size[2])};
        if (args.contains("once")) {
            if (args.at("once").type != Json::Type::Bool) return fail(error, "trigger_create: once must be a boolean");
            trigger.once = args.at("once").boolean;
        }
        for (const char* name : {"message", "who"})
            if (args.contains(name)) {
                if (!args.at(name).isString()) return fail(error, std::string("trigger_create: ") + name + " must be a string");
                (std::string(name) == "message" ? trigger.message : trigger.who) = args.at(name).str;
            }
        if (!validateGameTrigger(trigger, error)) return fail(error, "trigger_create: " + error.substr(error.find(':') + 2));
        base = "trigger";
        fields = object({{"size", vec(size)}, {"once", boolean(trigger.once)}, {"message", stringValue(trigger.message)},
                         {"who", stringValue(trigger.who)}});
    }
    std::optional<std::array<double, 3>> translation;
    if (args.contains("translation")) {
        std::array<double, 3> t{};
        if (!three("translation", t)) return false;
        translation = t;
    }
    auto components = arrayValue();
    components.arr.push_back(object({{"type", stringValue("scene.transform")}, {"version", numberValue(1)}, {"fields", objectValue()}}));
    components.arr.push_back(object({{"type", stringValue(isBody ? "physics.body" : isNpc ? "npc.agent" : "trigger.zone")},
                                     {"version", numberValue(1)},
                                     {"fields", fields}}));
    auto entities = arrayValue();
    entities.arr.push_back(object({{"id", stringValue("base")}, {"parent", Json{}}, {"components", components}}));
    auto textFor = [&](const std::string& id) {
        return io::writeJson(object({{"formatVersion", numberValue(1)}, {"id", stringValue(id)}, {"entities", entities}})) + "\n";
    };
    // Reuse an identical prefab (box-1, box-2, ...) or take the first free ID; never overwrite.
    std::error_code ec;
    std::string id, text;
    bool registered = false, exists = false;
    auto check = [&](const std::string& candidate, bool explicitId) {
        const std::string path = "prefabs/game/" + candidate + ".json";
        const auto candidateText = textFor(candidate);
        bool inManifest = false;
        for (const auto& asset : manifest_.assets)
            if (asset.id == candidate) {
                if (asset.path != path) {
                    if (explicitId) fail(error, tool + ": asset ID already used: " + candidate);
                    return false;
                }
                inManifest = true;
            }
        const bool onDisk = fs::exists(root_ / "prefabs" / "game" / (candidate + ".json"), ec);
        if (onDisk) {
            std::string existing;
            if (!readProjectDocument(root_, path, 1u << 20, existing, error) || existing != candidateText) {
                if (explicitId) fail(error, tool + ": " + path + " exists with other content, choose another id");
                return false;
            }
        } else if (inManifest) {
            if (explicitId) fail(error, tool + ": " + path + " is missing");
            return false;
        }
        id = candidate; text = candidateText; registered = inManifest; exists = onDisk;
        return true;
    };
    if (args.contains("id")) {
        if (!args.at("id").isString() || !validId(args.at("id").str) || args.at("id").str.size() > 64)
            return fail(error, tool + ": id must be a stable ID (max 64 chars)");
        if (!check(args.at("id").str, true)) return false;
    } else {
        // Prefer an identical existing prefab, then the first free number.
        for (int n = 1; n <= 999 && id.empty(); ++n) {
            const auto candidate = base + "-" + std::to_string(n);
            const bool used = fs::exists(root_ / "prefabs" / "game" / (candidate + ".json"), ec) ||
                std::any_of(manifest_.assets.begin(), manifest_.assets.end(), [&](const auto& a) { return a.id == candidate; });
            if (used && check(candidate, false)) break;
        }
        for (int n = 1; n <= 999 && id.empty(); ++n) {
            const auto candidate = base + "-" + std::to_string(n);
            const bool used = fs::exists(root_ / "prefabs" / "game" / (candidate + ".json"), ec) ||
                std::any_of(manifest_.assets.begin(), manifest_.assets.end(), [&](const auto& a) { return a.id == candidate; });
            if (!used) check(candidate, false);
        }
        error.clear();
        if (id.empty()) return fail(error, tool + ": no free prefab ID");
    }
    const std::string path = "prefabs/game/" + id + ".json";
    bool created = false;
    if (!exists) {
        fs::create_directories(root_ / "prefabs" / "game", ec);
        if (ec || fs::canonical(root_ / "prefabs" / "game", ec) != fs::weakly_canonical(root_ / "prefabs" / "game"))
            return fail(error, tool + ": prefabs/game must be a plain folder inside the project");
        if (!writeProjectDocument(root_, path, text, error)) return fail(error, tool + ": " + error);
        created = true;
    }
    State next{level_, manifest_};
    if (!registered) next.manifest.assets.push_back({id, path});
    std::string placementId;
    if (translation) {
        std::set<std::string> taken;
        for (const auto& item : placements_) taken.insert(item.id);
        for (const auto& item : level_.overrides) taken.insert(item.targetId);
        for (int n = 1; n <= 1024 && placementId.empty(); ++n)
            if (!taken.count(id + "-" + std::to_string(n))) placementId = id + "-" + std::to_string(n);
        if (placementId.empty() || !validId(placementId)) return fail(error, tool + ": no free placement ID");
        LevelPlacement placement;
        placement.id = placementId; placement.prefabAssetId = id;
        placement.transform.translation = *translation;
        next.level.authored.push_back(placement);
    }
    if ((!registered || translation) && !commit(tool, args, std::move(next), placementId, error)) {
        if (created) fs::remove(root_ / "prefabs" / "game" / (id + ".json"), ec);
        return false;
    }
    response = object({{"asset", stringValue(id)}, {"path", stringValue(path)}, {"created", boolean(created)},
        {"placement", placementId.empty() ? Json{} : stringValue(placementId)}, {"dirty", boolean(dirty())}});
    return true;
}
bool Session::game(const std::string& tool, const Json& args, Json& response, std::string& error) {
    auto state = [&] {
        const auto feet = play_.playerFeet();
        auto result = object({{"running", boolean(play_.running())}, {"paused", boolean(play_.paused())},
            {"ticks", numberValue(static_cast<double>(play_.ticks()))},
            {"player", play_.running() ? vector({feet.x, feet.y, feet.z}) : Json{}},
            {"grounded", boolean(play_.grounded())}, {"collisionChunks", numberValue(static_cast<double>(play_.activeChunks()))},
            {"entities", numberValue(static_cast<double>(play_.entityCount()))},
            {"doors", play_.doors() ? object({{"total", numberValue(static_cast<double>(play_.doors()->count()))},
                                               {"open", numberValue(static_cast<double>(play_.doors()->openCount()))},
                                               {"inReach", boolean(play_.doors()->nearest(feet) >= 0)}}) : Json{}}});
        result.obj["effectsActive"] = numberValue(play_.effects() ? double(play_.effects()->activeCount()) : 0.0);
        auto nativeReadout = arrayValue();
        for (const auto& line : play_.nativeHudLines()) nativeReadout.arr.push_back(stringValue(line));
        result.obj["nativeReadout"] = std::move(nativeReadout);
        if (const auto* audio = play_.audio()) {
            auto sounds = arrayValue();
            for (const auto& source : audio->sources())
                sounds.arr.push_back(object({{"placement", stringValue(source.placement)}, {"sound", stringValue(source.spec.sound)},
                    {"bus", stringValue(source.spec.bus)},
                    {"position", vector({std::round(source.position.x * 100.0) / 100.0, std::round(source.position.y * 100.0) / 100.0,
                                         std::round(source.position.z * 100.0) / 100.0})},
                    {"distance", numberValue(std::round(source.distance * 100.0) / 100.0)},
                    {"occlusion", numberValue(std::round(source.occlusion * 100.0) / 100.0)}}));
            result.obj["audio"] = object({{"sources", sounds}});
            if (const auto* game = audio->game()) { // which sounds the run started so far, and the music
                auto played = objectValue(), missing = arrayValue();
                for (const auto& [name, count] : game->played()) played.obj[name] = numberValue(double(count));
                for (const auto& name : game->missing()) missing.arr.push_back(stringValue(name));
                result.obj["audio"].obj["played"] = std::move(played);
                result.obj["audio"].obj["music"] = stringValue(game->track());
                result.obj["audio"].obj["missing"] = std::move(missing);
            }
        }
        if (const auto* objects = play_.objects()) {
            const auto& support = objects->playerSupportPlacement();
            result.obj["supportPlacement"] = support.empty() ? Json{} : stringValue(support);
            const auto& bodies = objects->bodies();
            auto list = arrayValue();
            for (std::size_t i = 0; i < bodies.count() && i < 64; ++i) {
                const auto c = bodies.state(i).center;
                const auto q = bodies.state(i).orientation;
                auto orientation = arrayValue();
                orientation.arr = {numberValue(q.x), numberValue(q.y), numberValue(q.z), numberValue(q.w)};
                list.arr.push_back(object({{"placement", stringValue(objects->objects()[objects->bodyObject(i)].placement)},
                    {"center", vector({std::round(c.x * 100.0) / 100.0, std::round(c.y * 100.0) / 100.0, std::round(c.z * 100.0) / 100.0})},
                    {"orientation", orientation},
                    {"entity", stringValue(objects->objects()[objects->bodyObject(i)].entity)},
                    {"shape", stringValue(physics::bodyShapeName(bodies.settings(i).shape))},
                    {"size", vector({2*bodies.settings(i).halfExtents.x,2*bodies.settings(i).halfExtents.y,2*bodies.settings(i).halfExtents.z})},
                    {"mass", numberValue(bodies.settings(i).mass)}, {"bounce", numberValue(bodies.settings(i).bounce)},
                    {"friction", numberValue(bodies.settings(i).friction)},
                    {"ccd", boolean(bodies.settings(i).continuousCollision)},
                    {"ccdActive", boolean(bodies.usingBullet() && bodies.settings(i).continuousCollision && !bodies.state(i).lost)},
                    {"grounded", boolean(bodies.state(i).grounded)}}));
            }
            result.obj["bodies"] = object({{"backend", stringValue(bodies.usingBullet() ? "bullet" : "lightweight")}, {"total", numberValue(double(bodies.count()))},
                {"moving", numberValue(double(bodies.movingCount()))}, {"impacts", numberValue(double(objects->impacts()))},
                {"list", list}});
            auto anchors = arrayValue();
            for (const auto index : objects->stationaryObjects()) {
                const auto& anchor = objects->objects()[index];
                const auto center = fuhgame::runtime::PlayObjects::bodyCenter(anchor);
                anchors.arr.push_back(object({{"placement", stringValue(anchor.placement)},
                    {"center", vector({center.x,center.y,center.z})},
                    {"material",levelContactMaterialJson(anchor.body->materialOverride.value_or(LevelContactMaterial{.5,1.}))}}));
            }
            result.obj["anchors"] = std::move(anchors);
            auto joints = arrayValue();
            for (const auto& connection : objects->connections()) {
                auto entry = levelJointJson(connection.spec);
                const auto nativeState = bodies.jointState(connection.handle);
                entry.obj["active"] = boolean(bool(nativeState));
                entry.obj["broken"] = boolean(bool(connection.broken));
                const auto load=connection.broken ? std::optional<physics::JointLoad>(connection.broken->load)
                    : nativeState ? nativeState->load : std::nullopt;
                entry.obj["load"] = load ? object({{"forceNewtons",numberValue(load->forceNewtons)},
                    {"torqueNewtonMeters",numberValue(load->torqueNewtonMeters)}}) : Json{};
                if (connection.spec.kind == "ball") {
                    entry.obj["pivotA"] = entry.obj["pivotB"] = entry.obj["pivotErrorMeters"] = Json{};
                    if (nativeState && nativeState->ballPivots) {
                        const auto a = nativeState->ballPivots->a, b = nativeState->ballPivots->b;
                        entry.obj["pivotA"] = vector({a.x,a.y,a.z});
                        entry.obj["pivotB"] = vector({b.x,b.y,b.z});
                        entry.obj["pivotErrorMeters"] = numberValue(fuhgl::math::length(a-b));
                    }
                }
                entry.obj["angleDegrees"] = nativeState && connection.spec.kind == "hinge"
                    ? numberValue(nativeState->angleRadians * 180.0 / fuhgl::math::kPi) : Json{};
                entry.obj["angularSpeedDegreesPerSecond"] = nativeState && connection.spec.kind == "hinge"
                    ? numberValue(nativeState->radiansPerSecond * 180.0 / fuhgl::math::kPi) : Json{};
                std::optional<LevelMotor> runtimeMotor;
                if (nativeState && nativeState->motor) runtimeMotor = LevelMotor{
                    nativeState->motor->radiansPerSecond * 180.0 / fuhgl::math::kPi, nativeState->motor->maxTorque};
                entry.obj["runtimeMotor"] = levelMotorJson(runtimeMotor);
                // Linear and angular measurements deliberately have distinct
                // names/units. Never return an angle as a slider distance.
                entry.obj["displacementMeters"] = nativeState && (connection.spec.kind == "slider" || connection.spec.kind == "spring")
                    ? numberValue(nativeState->displacementMeters) : Json{};
                entry.obj["linearSpeedMetersPerSecond"] = nativeState && (connection.spec.kind == "slider" || connection.spec.kind == "spring")
                    ? numberValue(nativeState->metersPerSecond) : Json{};
                std::optional<LevelSliderMotor> runtimeSliderMotor;
                if (nativeState && nativeState->sliderMotor) runtimeSliderMotor = LevelSliderMotor{
                    nativeState->sliderMotor->metersPerSecond, nativeState->sliderMotor->maxForce};
                entry.obj["runtimeSliderMotor"] = levelSliderMotorJson(runtimeSliderMotor);
                entry.obj["runtimeServo"] = levelServoJson(nativeState ? connection.servo : std::nullopt);
                joints.arr.push_back(std::move(entry));
            }
            result.obj["joints"] = std::move(joints);
            auto breaks=arrayValue();
            for (const auto& record:objects->jointBreakEvents()) {
                const auto& event=record.event;
                breaks.arr.push_back(object({{"id",stringValue(record.id)},{"a",stringValue(record.a)},{"b",stringValue(record.b)},
                    {"tick",numberValue(double(record.tick))},{"forceNewtons",numberValue(event.load.forceNewtons)},
                    {"torqueNewtonMeters",numberValue(event.load.torqueNewtonMeters)},
                    {"forceExceeded",boolean(event.forceExceeded)},{"torqueExceeded",boolean(event.torqueExceeded)}}));
            }
            result.obj["jointBreakEvents"]=std::move(breaks);
            result.obj["characterCollider"] = stringValue(bodies.usingBullet() ? "capsule" : "envelope");
            auto phases = arrayValue();
            for (const auto& event : objects->triggerEvents()) {
                const char* phase = event.phase == physics::TriggerPhase::Enter ? "enter" :
                                    event.phase == physics::TriggerPhase::Stay ? "stay" : "exit";
                phases.arr.push_back(object({{"placement", stringValue(objects->objects()[objects->triggerObject(event.zone)].placement)},
                                             {"phase", stringValue(phase)}}));
            }
            result.obj["triggerEvents"] = std::move(phases);
            auto zones = arrayValue();
            for (std::size_t i = 0; i < objects->triggers().count(); ++i)
                zones.arr.push_back(object({{"placement", stringValue(objects->objects()[objects->triggerObject(i)].placement)},
                    {"fired", numberValue(objects->triggers().fired(i))}, {"inside", boolean(objects->triggers().occupied(i))}}));
            result.obj["triggers"] = std::move(zones);
            auto messages = arrayValue();
            const auto& all = objects->messages();
            for (std::size_t i = all.size() > 10 ? all.size() - 10 : 0; i < all.size(); ++i)
                messages.arr.push_back(object({{"tick", numberValue(double(all[i].tick))},
                    {"placement", stringValue(all[i].placement)}, {"text", stringValue(all[i].text)}}));
            result.obj["messages"] = std::move(messages);
        }
        if (const auto* scene = play_.moduleScene(); scene && hasNativeModules(manifest_)) {
            auto problems = arrayValue();
            for (const auto& text : scene->problems()) problems.arr.push_back(stringValue(text));
            result.obj["moduleModels"] = object({{"shown", numberValue(double(scene->visuals().size()))},
                {"spawned", numberValue(double(scene->spawned()))}, {"removed", numberValue(double(scene->removed()))},
                {"problems", std::move(problems)}});
        }
        if (const auto* npcs = play_.npcs(); npcs && npcs->present()) {
            auto list = arrayValue();
            const auto round2 = [](float v) { return numberValue(std::round(double(v) * 100.0) / 100.0); };
            for (std::size_t i = 0; i < npcs->count(); ++i) {
                const auto& a = npcs->agent(i);
                if (a.removed) continue;
                auto feet = arrayValue();
                feet.arr = {round2(a.feet.x), round2(a.feet.y), round2(a.feet.z)};
                list.arr.push_back(object({{"placement", stringValue(a.placement)}, {"behavior", stringValue(a.npc.behavior)},
                    {"mode", stringValue(runtime::npcModeName(a.mode))}, {"feet", feet},
                    {"yawDegrees", numberValue(std::round(double(a.yaw) * 1800.0 / 3.14159265358979) / 10.0)},
                    {"sees", boolean(a.sees)}, {"touching", boolean(a.touching)},
                    {"pathPoints", numberValue(double(a.path.size() > a.next ? a.path.size() - a.next : 0))}}));
            }
            result.obj["npcs"] = std::move(list);
            result.obj["navigation"] = object({{"cellMeters", numberValue(runtime::NavGrid::cell)},
                {"width", numberValue(npcs->grid().width())}, {"depth", numberValue(npcs->grid().depth())},
                {"walkable", numberValue(double(npcs->grid().walkableCount()))}});
        }
        if (const auto* logic = play_.logic(); logic && !logic->empty()) {
            auto values = objectValue(), timers = objectValue(), hud = arrayValue(), notices = arrayValue(), hidden = arrayValue();
            for (const auto& v : logic->document().variables) values.obj[v.id] = numberValue(logic->value(v.id).value_or(0));
            for (const auto& t : logic->document().timers)
                timers.obj[t.id] = object({{"running", boolean(logic->timerRunning(t.id))},
                    {"remaining", numberValue(std::round(logic->timerRemaining(t.id) * 1000.0) / 1000.0)}});
            for (const auto& line : logic->hudLines()) hud.arr.push_back(stringValue(line));
            const auto& all = logic->notices();
            for (std::size_t i = all.size() > 10 ? all.size() - 10 : 0; i < all.size(); ++i)
                notices.arr.push_back(object({{"tick", numberValue(double(all[i].tick))}, {"text", stringValue(all[i].text)},
                                              {"rule", stringValue(all[i].rule)}}));
            for (const auto& id : logic->hiddenPlacements()) hidden.arr.push_back(stringValue(id));
            result.obj["logic"] = object({{"outcome", stringValue(runtime::gameOutcomeName(logic->outcome()))},
                {"outcomeText", logic->outcomeText().empty() ? Json{} : stringValue(logic->outcomeText())},
                {"values", values}, {"timers", timers}, {"hud", hud}, {"notices", notices}, {"hidden", hidden},
                {"overflowed", boolean(logic->overflowed())}});
        }
        if (play_.running()) result.obj["level"] = stringValue(play_.levelId());
        if (const auto* game = play_.running() ? play_.game() : nullptr) {
            const auto& g = play_.gameState();
            auto values = objectValue(), items = objectValue(), timers = objectValue(), usable = arrayValue();
            for (const auto& v : g.values) values.obj[v.first] = numberValue(v.second);
            for (const auto& item : game->items) items.obj[item.id] = numberValue(g.items.count(item.id) ? g.items.at(item.id) : 0);
            for (const auto& t : g.timers)
                timers.obj[t.first] = object({{"running", boolean(t.second.running)},
                    {"remaining", numberValue(std::round(t.second.remaining * 1000.0) / 1000.0)}});
            if (const auto* logic = play_.logic())
                for (const auto& id : logic->usableItems()) usable.arr.push_back(stringValue(id));
            result.obj["game"] = object({{"values", values}, {"timers", timers}, {"items", items}, {"useKeys", usable},
                {"elapsed", numberValue(std::round(g.elapsed * 1000.0) / 1000.0)},
                {"outcome", stringValue(runtime::gameOutcomeName(g.outcome))}});
        }
        return result;
    };
    if (tool == "game_state" && args.size() == 0) {
    } else if (tool == "game_play" && args.size() == 0) {
        if (play_.running()) return fail(error, "Already playing; game_stop first");
        if (!startPlay(error)) return false;
    } else if (tool == "game_effect_start" && exactFields(args, {"asset", "position"}) && args.at("asset").isString()) {
        std::array<double,3> position{};
        if (!readVector(args.at("position"), position) || std::any_of(position.begin(), position.end(),
                [](double value) { return std::abs(value) > 1000000.0; }))
            return fail(error, "Effect position must be finite world XYZ in -1000000..1000000");
        runtime::EffectHandle handle;
        if (!play_.startEffect(args.at("asset").str, {float(position[0]), float(position[1]), float(position[2])}, handle, error)) return false;
        response = state();
        // Keep the 64-bit generation exact across JSON number implementations.
        response.obj["effectHandle"] = object({{"slot", numberValue(double(handle.slot))}, {"generation", stringValue(std::to_string(handle.generation))}});
        return true;
    } else if ((tool == "game_effect_stop" && exactFields(args, {"slot", "generation"})) ||
               (tool == "game_effect_move" && exactFields(args, {"slot", "generation", "position"}))) {
        const auto& slot = args.at("slot");
        const auto& generation = args.at("generation");
        runtime::EffectHandle handle;
        if (!slot.isNumber() || slot.number < 0 || slot.number >= double(runtime::EffectPool::maxInstances) ||
            std::trunc(slot.number) != slot.number || !generation.isString())
            return fail(error, "Invalid effect handle");
        const auto parsed = std::from_chars(generation.str.data(), generation.str.data() + generation.str.size(), handle.generation);
        if (parsed.ec != std::errc{} || parsed.ptr != generation.str.data() + generation.str.size() || !handle)
            return fail(error, "Invalid effect generation");
        handle.slot = std::size_t(slot.number);
        if (tool == "game_effect_stop") {
            if (!play_.stopEffect(handle)) return fail(error, "Effect handle is no longer active");
        } else {
            std::array<double,3> position{};
            if (!readVector(args.at("position"), position) || std::any_of(position.begin(), position.end(),
                    [](double value) { return std::abs(value) > 1000000.0; }))
                return fail(error, "Effect position must be finite world XYZ in -1000000..1000000");
            if (!play_.moveEffect(handle, {float(position[0]), float(position[1]), float(position[2])}))
                return fail(error, "Effect handle is no longer active");
        }
    } else if (tool == "game_restart" && args.size() == 0) {
        if (!play_.running()) return fail(error, "Not playing");
        if (!startPlay(error)) return false; // a fresh game in the open level
    } else if (tool == "game_item_set" && exactFields(args, {"item", "count"}) && args.at("item").isString() &&
               args.at("count").isNumber()) {
        if (!play_.setItemCount(args.at("item").str, args.at("count").number, error)) return false;
    } else if (tool == "game_logic_set" && exactFields(args, {"variable", "value"}) && args.at("variable").isString() &&
               args.at("value").isNumber()) {
        if (!play_.setLogicValue(args.at("variable").str, args.at("value").number, error)) return false;
    } else if ((tool == "game_save" || tool == "game_load") && exactFields(args, {"slot"}) && args.at("slot").isString()) {
        const auto folder = runtime::saveGameDirectory(manifest_.projectId);
        if (tool == "game_save") {
            runtime::SaveGame save;
            if (!play_.save(save, error) || !runtime::writeSaveGame(folder, args.at("slot").str, save, error)) return false;
        } else {
            runtime::SaveGame save;
            if (!runtime::readSaveGame(folder, args.at("slot").str, save, error)) return false;
            // A save always loads into a fresh run of its level (opened in the editor if it is another one).
            play_.stop();
            if (!loadPlayGame(error)) return false;
            if (save.levelId != level_.id) {
                const auto found = playLevels_.find(save.levelId);
                if (found == playLevels_.end()) return fail(error, "The save game belongs to another level: " + save.levelId);
                if (!openLevel(found->second, error)) return false;
            }
            if (!play_.start(root_, manifest_, level_, generators_, world(), dungeon(), error)) return false;
            if (!play_.load(save, error)) { play_.stop(); return false; }
        }
    } else if (tool == "game_saves" && args.size() == 0) {
        auto slots = arrayValue();
        for (const auto& slot : runtime::listSaveGames(runtime::saveGameDirectory(manifest_.projectId)))
            slots.arr.push_back(stringValue(slot));
        response = object({{"saves", slots}});
        return true;
    } else if (tool == "game_stop" && args.size() == 0) {
        if (!play_.running()) return fail(error, "Not playing");
        play_.stop();
    } else if (tool == "game_pause" && exactFields(args, {"paused"}) && args.at("paused").type == Json::Type::Bool) {
        if (!play_.running()) return fail(error, "Not playing");
        play_.setPaused(args.at("paused").boolean);
    } else if (tool == "game_joint_motor" && exactFields(args, {"id","motor"}) && args.at("id").isString()) {
        std::optional<LevelMotor> motor;
        if (!parseLevelMotor(args.at("motor"), motor, error) || !play_.setJointMotor(args.at("id").str, motor, error)) return false;
    } else if (tool == "game_body_push" && exactFields(args, {"placement","velocity"}) && args.at("placement").isString()) {
        std::array<double,3> velocity{};
        if (!readVector(args.at("velocity"), velocity))
            return fail(error, "game_body_push: velocity is an XYZ vector in m/s");
        if (!play_.pushBody(args.at("placement").str, {float(velocity[0]),float(velocity[1]),float(velocity[2])}, error)) return false;
    } else if (tool == "game_joint_slider_motor" && exactFields(args, {"id","sliderMotor"}) && args.at("id").isString()) {
        std::optional<LevelSliderMotor> motor;
        if (!parseLevelSliderMotor(args.at("sliderMotor"), motor, error) ||
            !play_.setJointSliderMotor(args.at("id").str, motor, error)) return false;
    } else if (tool == "game_joint_servo" && exactFields(args,{"id","servo"}) && args.at("id").isString()) {
        std::optional<LevelServo> servo;
        if (!parseLevelServo(args.at("servo"),servo,error) || !play_.setJointServo(args.at("id").str,servo,error)) return false;
    } else if (tool == "game_step") {
        for (const auto& member : args.obj)
            if (member.first != "ticks" && member.first != "move" && member.first != "jump" && member.first != "interact" &&
                member.first != "item" && member.first != "key" && member.first != "pick")
                return fail(error, "game_step: unknown argument " + member.first);
        const auto& ticks = args.at("ticks");
        if (!ticks.isNumber() || std::trunc(ticks.number) != ticks.number || ticks.number < 1 || ticks.number > 600)
            return fail(error, "game_step: ticks must be an integer 1..600");
        runtime::PlayInput input;
        if (args.contains("move")) {
            const auto& move = args.at("move");
            if (!move.isArray() || move.size() != 2 || !move[0].isNumber() || !move[1].isNumber() ||
                std::abs(move[0].number) > 1 || std::abs(move[1].number) > 1)
                return fail(error, "game_step: move must be [x, z] in -1..1");
            input.move = {float(move[0].number), float(move[1].number)};
        }
        if (args.contains("jump")) {
            if (args.at("jump").type != Json::Type::Bool) return fail(error, "game_step: jump must be a boolean");
            input.jump = args.at("jump").boolean;
        }
        if (args.contains("interact")) {
            if (args.at("interact").type != Json::Type::Bool) return fail(error, "game_step: interact must be a boolean");
            input.interact = args.at("interact").boolean;
        }
        if (args.contains("item")) {
            const auto& item = args.at("item");
            if (!item.isNumber() || std::trunc(item.number) != item.number || item.number < 1 || item.number > 9)
                return fail(error, "game_step: item must be a use key 1..9");
            input.itemKey = int(item.number);
        }
        if (args.contains("key")) {
            const auto& key = args.at("key");
            if (!key.isString() || key.str.size() != 1 || key.str[0] < 'a' || key.str[0] > 'z')
                return fail(error, "game_step: key must be one letter a..z");
            if (!play_.moduleCommand("key." + key.str, error)) return false;
        }
        if (args.contains("pick")) {
            if (!args.at("pick").isString()) return fail(error, "game_step: pick must be a placement ID");
            if (!play_.pickTarget(args.at("pick").str, error)) return false;
        }
        // Single-stepping is how a paused game is advanced; it works either way.
        for (int i = 0; i < int(ticks.number); ++i) {
            if (!play_.running()) return fail(error, "Not playing");
            if (!play_.step(runtime::PlaySession::fixedStep, input, error) || !followLevelLoad(error)) return false;
            input.jump = false; input.interact = false; input.itemKey = 0;
        }
    } else return fail(error, "Unknown tool or invalid arguments: " + tool);
    response = state();
    return true;
}
bool Session::previewEffect(const std::string& tool, const Json& args, Json& result, std::string& error) {
    static_assert(EffectPreview::fixedStep == runtime::PlaySession::fixedStep, "Same preview/Player tick");
    if (tool == "effect_preview_start" && args.size() == 0) {
        if (play_.running()) return fail(error, "Stop the game before effect preview");
        const auto* definition = effectDraft_.definition();
        if (!definition) return fail(error, "Open a registered effect first");
        if (!validateEffectDefinitionReferences(root_, manifest_, *definition, error) ||
            !(play_.useImportedEffectCache() ? effectPreview_.startImported(*definition, root_, manifest_, error)
              : play_.effectAssets() ? effectPreview_.startSource(*definition, root_, manifest_, error)
                                     : effectPreview_.start(*definition, error))) return false;
    } else if (tool == "effect_preview_stop" && args.size() == 0) {
        effectPreview_.stop();
    } else if (tool == "effect_preview_pause" && exactFields(args, {"paused"}) && args.at("paused").isBool()) {
        if (!effectPreview_.setPaused(args.at("paused").boolean))
            return fail(error, "Start or restart the effect preview first");
    } else if (tool == "effect_preview_step" && exactFields(args, {"ticks"})) {
        const auto& ticks = args.at("ticks");
        if (!ticks.isNumber() || !std::isfinite(ticks.number) || std::floor(ticks.number) != ticks.number ||
            ticks.number < 1 || ticks.number > EffectPreview::maxManualTicks ||
            !effectPreview_.step(unsigned(ticks.number)))
            return fail(error, "Preview step requires a paused active effect and integer ticks 1..600");
    } else if (tool == "effect_preview_seek" && exactFields(args, {"seconds"})) {
        const auto& seconds = args.at("seconds");
        if (!seconds.isNumber()) return fail(error, "Preview seek requires numeric seconds");
        if (!effectPreview_.seek(seconds.number, error)) return false;
    } else if (tool != "effect_preview_state" || args.size() != 0) {
        return fail(error, "Invalid effect preview command or arguments");
    }
    auto layers = arrayValue();
    effectPreview_.pool().forEachActiveLayer([&](const runtime::EffectLayerView& view) {
        layers.arr.push_back(object({{"id", stringValue(view.layer->id)},
            {"kind", stringValue(effectLayerKindName(view.layer->kind))}}));
    });
    auto notes = arrayValue();
    for (const auto& note : effectPreview_.notes()) notes.arr.push_back(stringValue(note));
    result = object({{"open", boolean(effectPreview_.open())}, {"notes", std::move(notes)}, {"sounds", numberValue(double(effectPreview_.sounds().playing()))}, {"active", boolean(effectPreview_.active())},
        {"paused", boolean(effectPreview_.paused())}, {"elapsed", numberValue(effectPreview_.elapsed())},
        {"seeking", boolean(effectPreview_.seeking())}, {"seekTarget", numberValue(effectPreview_.seekTarget())},
        {"seekRemainingTicks", numberValue(effectPreview_.seekRemaining())}, {"layers", std::move(layers)}});
    return true;
}

bool Session::call(const std::string& tool, const Json& args, Json& result, std::string& error) {
    error.clear();
    if (!runtime_) return fail(error, "No project open");
    if (!args.isObject()) return fail(error, "Arguments must be an object");
    const auto noArgs = [&] { return args.size() == 0; };
    Json response;
    if (tool == "quest_sim" || tool == "game_quests") return questDebug(tool, args, result, error);
    if (tool.rfind("quest_", 0) == 0)
        return questCommand(tool, args, result, error);
    if (tool.rfind("cinematic_", 0) == 0) return cinematicCommand(tool, args, result, error);
    if (tool == "effect_create")
        return effectCreate(args, result, error);
    if (tool == "effect_asset_import") return effectAssetImport(args, result, error);
    if (tool.rfind("effect_preview_", 0) == 0)
        return previewEffect(tool, args, result, error);
    if (tool.rfind("effect_", 0) == 0) {
        if (!pendingAssetManifestBase_.empty() && tool == "effect_open")
            return fail(error, "Save the new asset registration first (project_save)");
        if (!effectDraft_.call(root_, manifest_, tool, args, result, error)) return false;
        if (tool == "effect_open" || tool == "effect_close") effectPreview_.stop();
        else if (tool != "effect_inspect" && tool != "effect_save" && effectPreview_.open()) {
            // The edit is already valid and undoable; presentation failure
            // must not pretend the document mutation failed.
            std::string previewError;
            if (const auto* definition = effectDraft_.definition();
                !definition || !(play_.useImportedEffectCache()
                    ? effectPreview_.refreshImported(*definition, root_, manifest_, previewError)
                    : play_.effectAssets() ? effectPreview_.refreshSource(*definition, root_, manifest_, previewError)
                    : effectPreview_.refresh(*definition, previewError))) {
                effectPreview_.stop();
                result.obj["previewError"] = stringValue(previewError);
            }
        }
        return true;
    }
    if (tool == "project_info" && noArgs()) {
        auto assets = arrayValue();
        for (const auto& asset : manifest_.assets) {
            std::filesystem::path path; std::string diagnostic;
            assets.arr.push_back(assetJson(asset, resolveProjectFile(root_, asset.path, path, diagnostic) ? std::string() : diagnostic));
        }
        Json world;
        if (const auto content = dungeon()) {
            world = dungeonDocumentJson(*level_.world);
            const auto& generated = content->level;
            auto rooms = arrayValue();
            for (const auto& room : generated.rooms)
                rooms.arr.push_back(object({{"id", numberValue(room.id)},
                    {"type", stringValue(fuhglgraphics::procedural::dungeonRoomTypeName(room.type))},
                    {"generatedType", stringValue(fuhglgraphics::procedural::dungeonRoomTypeName(room.generatedType))},
                    {"center", vector({room.center.x, room.center.y, room.center.z})},
                    {"halfSize", vector({room.halfInterior.x, room.halfInterior.y, room.halfInterior.z})},
                    {"depth", numberValue(room.depth)},
                    {"tag", room.id < content->roomTags.size() && !content->roomTags[room.id].empty() ?
                            stringValue(content->roomTags[room.id]) : Json{}}}));
            world.obj["rooms"] = std::move(rooms);
            auto portals = arrayValue();
            for (const auto& portal : generated.portals)
                portals.arr.push_back(object({{"id", numberValue(portal.id)},
                    {"rooms", vector({double(portal.roomA), double(portal.roomB), 0}) },
                    {"position", vector({portal.position.x, portal.position.y, portal.position.z})},
                    {"door", boolean(portal.door >= 0)}}));
            for (auto& portal : portals.arr) portal.obj["rooms"].arr.pop_back();
            world.obj["portals"] = std::move(portals);
            world.obj["props"] = numberValue(static_cast<double>(content->props.size()));
            auto spawns = arrayValue();
            for (std::size_t i = 0; i < content->spawns.size(); ++i) {
                const auto& spawn = content->spawns[i];
                const auto& t = spawn.transform.translation;
                spawns.arr.push_back(object({{"id", stringValue(spawn.id)}, {"room", numberValue(content->spawnRooms[i])},
                    {"prefabAsset", stringValue(spawn.prefabAssetId)}, {"position", vector({t[0], t[1], t[2]})},
                    {"yawDegrees", numberValue(spawn.transform.rotationDegrees[1])}}));
            }
            world.obj["spawns"] = std::move(spawns);
            world.obj["entrance"] = numberValue(generated.entrance);
            world.obj["exit"] = numberValue(generated.exit);
            world.obj["topologyHash"] = stringValue(std::to_string(generated.topologyHash));
            const auto& b = generated.bounds;
            world.obj["bounds"] = object({{"min", vector({b.minimum.x, b.minimum.y, b.minimum.z})},
                                          {"max", vector({b.maximum.x, b.maximum.y, b.maximum.z})}});
        } else if (level_.world) {
            const auto generated = this->world();
            world = object({{"kind", stringValue("geo")}, {"heightmapAsset", stringValue(level_.world->heightmapAssetId)},
                {"featuresAsset", level_.world->featuresAssetId.empty() ? Json{} : stringValue(level_.world->featuresAssetId)},
                {"seed", numberValue(level_.world->seed)}, {"grid", numberValue(level_.world->grid)},
                {"sizeX", numberValue(generated ? generated->sizeX : 0)}, {"sizeZ", numberValue(generated ? generated->sizeZ : 0)}});
        }
        response = object({{"name", stringValue(manifest_.name)}, {"projectId", stringValue(manifest_.projectId)},
            {"level", stringValue(level_.id)}, {"dirty", boolean(dirty())}, {"assets", assets}, {"world", world},
            {"camera", stringValue(levelCameraName(level_.camera))},
            {"ambience", level_.ambience ? levelAmbienceJson(*level_.ambience) : Json{}}});
    } else if (tool == "logic_get" && noArgs()) {
        response = levelLogicJson(level_.logic);
        auto texts = arrayValue();
        for (const auto& rule : level_.logic.rules) texts.arr.push_back(stringValue(describeLogicRule(rule)));
        response.obj["ruleTexts"] = std::move(texts);
    } else if (tool == "joint_list" && noArgs()) {
        auto list = arrayValue();
        for (const auto& joint : level_.joints) list.arr.push_back(levelJointJson(joint));
        response = object({{"joints", list}});
    } else if (tool == "level_list" && noArgs()) {
        auto list = arrayValue();
        for (const auto& item : placements_) list.arr.push_back(placementJson(item));
        response = object({{"placements", list}, {"selection", stringValue(selection_)}});
    } else if ((tool == "level_select" || tool == "level_inspect") && exactFields(args, {"id"}) && args.at("id").isString()) {
        const auto* item = findPlacement(placements_, args.at("id").str);
        if (!item) return fail(error, "Unknown placement");
        response = placementJson(*item);
        auto ids = arrayValue();
        for (const auto& id : entityIds(item->id)) ids.arr.push_back(stringValue(id));
        response.obj["entities"] = std::move(ids);
        addMeshDetail(item->id, periodProps(), response);
        if (tool == "level_select") selection_ = item->id;
    } else if (tool == "material_list" && noArgs()) {
        auto builtins = objectValue(), custom = objectValue();
        for (const auto& entry : builtinContactMaterials()) builtins.obj[entry.first] = levelContactMaterialJson(entry.second);
        for (const auto& entry : level_.materialPresets) custom.obj[entry.first] = levelContactMaterialJson(entry.second);
        response = object({{"builtins",std::move(builtins)},{"custom",std::move(custom)}});
    } else if (tool == "physics_debug" && noArgs()) {
        // Both GUI and MCP consume one typed, read-only snapshot. Diagnostics
        // never enter the document edit/undo path or advance the play clock.
        const auto snapshot=capturePhysicsDebug(*this);
        const auto vec=[](fuhgl::math::Vec3 v){return vector({v.x,v.y,v.z});};
        auto colliders=arrayValue(), contacts=arrayValue();
        for(const auto& item:snapshot.colliders) {
            auto rotation=arrayValue();
            for(float q:{item.orientation.x,item.orientation.y,item.orientation.z,item.orientation.w}) rotation.arr.push_back(numberValue(q));
            colliders.arr.push_back(object({{"placement",item.placement.empty()?Json{}:stringValue(item.placement)},
                {"entity",item.entity.empty()?Json{}:stringValue(item.entity)},{"character",boolean(item.character)},
                {"shape",stringValue(physics::bodyShapeName(item.shape))},{"center",vec(item.center)},
                {"halfExtents",vec(item.halfExtents)},{"orientation",rotation},{"stationary",boolean(item.stationary)},
                {"approximate",boolean(item.approximate)},{"gravityNewtons",numberValue(item.gravityNewtons)}}));
        }
        for(const auto& contact:snapshot.contacts) contacts.arr.push_back(object({
            {"bodyA",contact.bodyA.empty()?Json{}:stringValue(contact.bodyA)},{"bodyB",contact.bodyB.empty()?Json{}:stringValue(contact.bodyB)},
            {"position",vec(contact.position)},{"normalOnB",vec(contact.normalOnB)},
            {"normalImpulseNs",numberValue(contact.normalImpulse)},{"meanNormalForceNewtons",numberValue(contact.meanNormalForce)}}));
        response=object({{"backend",stringValue(snapshot.backend)},{"running",boolean(snapshot.running)},
            {"tick",numberValue(double(snapshot.tick))},{"contactsAvailable",boolean(snapshot.contactsAvailable)},
            {"contactSeconds",snapshot.contactsAvailable?numberValue(snapshot.contactSeconds):Json{}},
            {"colliderCount",numberValue(double(snapshot.colliderCount))},{"colliderTruncated",boolean(snapshot.colliderCount>snapshot.colliders.size())},
            {"contactCount",numberValue(double(snapshot.contactCount))},{"contactTruncated",boolean(snapshot.contactCount>snapshot.contacts.size())},
            {"colliders",std::move(colliders)},{"contacts",std::move(contacts)}});
    } else if (tool == "physics_check" && args.size() == 0) {
        auto issues = arrayValue();
        const auto found = runtime::PlayObjects::check(gameObjects(), level_.joints);
        for (const auto& issue : found) {
            auto placements = arrayValue();
            for (const auto& placement : issue.placements) placements.arr.push_back(stringValue(placement));
            issues.arr.push_back(object({{"code",stringValue(issue.code)},{"placements",std::move(placements)},
                {"joint",issue.joint.empty() ? Json{} : stringValue(issue.joint)},{"message",stringValue(issue.message)}}));
        }
        response = object({{"ok",boolean(found.empty())},{"issues",std::move(issues)}});
    } else if (tool == "asset_list" && args.isObject() && args.size() <= 3) {
        // The same filtered asset list the editor's browser shows (category, tag, text search).
        for (const auto& field : args.obj)
            if ((field.first != "category" && field.first != "tag" && field.first != "query") || !field.second.isString())
                return fail(error, "asset_list: optional strings category, tag and query");
        const auto lowered = [](std::string text) {
            for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return text;
        };
        const auto text = args.contains("query") ? lowered(args.at("query").str) : std::string();
        auto list = arrayValue();
        std::map<std::string, int> categories;
        for (const auto& asset : manifest_.assets) {
            ++categories[assetCategory(asset)];
            if (args.contains("category") && assetCategory(asset) != args.at("category").str) continue;
            if (args.contains("tag") && std::find(asset.tags.begin(), asset.tags.end(), args.at("tag").str) == asset.tags.end()) continue;
            if (!text.empty()) {
                std::string haystack = lowered(asset.id + " " + asset.path + " " + assetCategory(asset));
                for (const auto& tag : asset.tags) haystack += " " + lowered(tag);
                if (haystack.find(text) == std::string::npos) continue;
            }
            std::filesystem::path file; std::string diagnostic;
            list.arr.push_back(assetJson(asset, resolveProjectFile(root_, asset.path, file, diagnostic) ? std::string() : diagnostic));
        }
        auto counts = arrayValue();
        for (const auto& category : categories)
            counts.arr.push_back(object({{"category", stringValue(category.first)}, {"count", numberValue(category.second)}}));
        response = object({{"assets", std::move(list)}, {"categories", std::move(counts)}});
    } else if (tool == "asset_info" && exactFields(args, {"id"}) && args.at("id").isString()) {
        const auto asset = std::find_if(manifest_.assets.begin(), manifest_.assets.end(), [&](const auto& a) { return a.id == args.at("id").str; });
        if (asset == manifest_.assets.end()) return fail(error, "asset_info: unknown asset " + args.at("id").str);
        std::filesystem::path file; std::string diagnostic;
        const bool present = resolveProjectFile(root_, asset->path, file, diagnostic);
        response = assetJson(*asset, present ? std::string() : diagnostic);
        std::error_code ec;
        if (present) response.obj["bytes"] = numberValue(static_cast<double>(std::filesystem::file_size(file, ec)));
        auto users = arrayValue();
        for (const auto& placement : placements_)
            if (placement.prefabAssetId == asset->id) users.arr.push_back(stringValue(placement.id));
        response.obj["usedBy"] = std::move(users);
    } else if (tool == "asset_set_info" && args.isObject() && args.contains("id") && args.at("id").isString() && args.size() >= 2 &&
               args.size() <= 3) {
        for (const auto& field : args.obj)
            if (field.first != "id" && field.first != "category" && field.first != "tags")
                return fail(error, "asset_set_info: id with category and/or tags");
        State next{level_, manifest_};
        const auto asset = std::find_if(next.manifest.assets.begin(), next.manifest.assets.end(), [&](const auto& a) { return a.id == args.at("id").str; });
        if (asset == next.manifest.assets.end()) return fail(error, "asset_set_info: unknown asset " + args.at("id").str);
        if (args.contains("category")) {
            if (!args.at("category").isString()) return fail(error, "asset_set_info: category must be a string (empty = automatic)");
            asset->category = args.at("category").str;
        }
        if (args.contains("tags")) {
            if (!args.at("tags").isArray()) return fail(error, "asset_set_info: tags must be an array of strings");
            asset->tags.clear();
            for (const auto& tag : args.at("tags").arr) {
                if (!tag.isString()) return fail(error, "asset_set_info: tags must be an array of strings");
                asset->tags.push_back(tag.str);
            }
        }
        if (std::string invalid; !validateManifest(next.manifest, invalid)) return fail(error, "asset_set_info: " + invalid);
        const auto id = asset->id;
        if (!commit(tool, args, std::move(next), "", error)) return false;
        const auto changed = std::find_if(manifest_.assets.begin(), manifest_.assets.end(), [&](const auto& a) { return a.id == id; });
        response = assetJson(*changed, "");
    } else if (tool == "asset_set_sound" && args.isObject() && args.contains("id") && args.at("id").isString() && args.size() >= 2 &&
               args.size() <= 4) {
        // Import settings of a sound asset: merged into the current ones; all defaults = none stored.
        for (const auto& field : args.obj)
            if (field.first != "id" && field.first != "gainDb" && field.first != "normalize" && field.first != "mono")
                return fail(error, "asset_set_sound: id with gainDb, normalize and/or mono");
        State next{level_, manifest_};
        const auto asset = std::find_if(next.manifest.assets.begin(), next.manifest.assets.end(), [&](const auto& a) { return a.id == args.at("id").str; });
        if (asset == next.manifest.assets.end()) return fail(error, "asset_set_sound: unknown asset " + args.at("id").str);
        if (!isSoundPath(asset->path)) return fail(error, "asset_set_sound: " + asset->id + " is not a sound (.wav, .ogg, .sound.json)");
        SoundImport settings = asset->sound ? *asset->sound : SoundImport{};
        if (args.contains("gainDb")) {
            if (!args.at("gainDb").isNumber()) return fail(error, "asset_set_sound: gainDb must be a number (-24 .. 12)");
            settings.gainDb = args.at("gainDb").number;
        }
        if (args.contains("normalize")) {
            if (!args.at("normalize").isBool()) return fail(error, "asset_set_sound: normalize must be true or false");
            settings.normalize = args.at("normalize").asBool(false);
        }
        if (args.contains("mono")) {
            if (!args.at("mono").isBool()) return fail(error, "asset_set_sound: mono must be true or false");
            settings.mono = args.at("mono").asBool(false);
        }
        if (!settings.valid()) return fail(error, "asset_set_sound: gainDb must be -24 .. 12");
        if (settings.isDefault()) asset->sound.reset(); else asset->sound = settings;
        if (std::string invalid; !validateManifest(next.manifest, invalid)) return fail(error, "asset_set_sound: " + invalid);
        const auto id = asset->id;
        if (!commit(tool, args, std::move(next), "", error)) return false;
        const auto changed = std::find_if(manifest_.assets.begin(), manifest_.assets.end(), [&](const auto& a) { return a.id == id; });
        response = assetJson(*changed, "");
    } else if (tool == "physics_fix" && exactFields(args, {"code", "placement"}) && args.at("code").isString() &&
               args.at("placement").isString()) {
        // One-click fix of a physics_check hint, applied as one ordinary undoable command.
        using runtime::PlayObjects;
        const auto& code = args.at("code").str;
        const auto& hinted = args.at("placement").str;
        const auto found = PlayObjects::check(gameObjects(), level_.joints);
        const runtime::PhysicsIssue* issue = nullptr;
        for (const auto& item : found)
            if (item.code == code && std::find(item.placements.begin(), item.placements.end(), hinted) != item.placements.end()) {
                issue = &item;
                break;
            }
        if (!issue) return fail(error, "physics_fix: no " + code + " hint for " + hinted + " (run physics_check)");
        const auto bodyOf = [&](const std::string& id) -> const PlacedGameObject* {
            for (const auto& object : gameObjects()) if (object.placement == id && object.body) return &object;
            return nullptr;
        };
        // The complete body settings of an object, optionally with new mass / ccd.
        const auto setBody = [&](const PlacedGameObject& target, std::optional<double> mass, bool ccd, Json& inner) {
            if (target.body->materialOverride)
                return fail(error, "physics_fix: " + target.placement + " has its own material; change it with body_set_properties");
            LevelBodyProperties properties{mass ? *mass : target.body->mass, target.body->bounce, target.body->friction, ccd};
            return call("body_set_properties", object({{"id", stringValue(target.placement)}, {"entity", stringValue(target.entity)},
                {"properties", levelBodyPropertiesJson(properties)}}), inner, error);
        };
        Json inner;
        std::string moved, detail;
        if (code == "tunneling_risk") {
            const auto* body = bodyOf(hinted);
            if (!body || body->body->stationary) return fail(error, "physics_fix: " + hinted + " has no dynamic body");
            if (!setBody(*body, std::nullopt, true, inner)) return false;
            moved = hinted;
            detail = "continuous collision switched on";
        } else if (code == "mass_ratio" && issue->placements.size() == 2) {
            const auto* a = bodyOf(issue->placements[0]);
            const auto* b = bodyOf(issue->placements[1]);
            if (!a || !b) return fail(error, "physics_fix: a joint end has no body");
            const auto& light = a->body->mass <= b->body->mass ? *a : *b;
            const auto& heavy = &light == a ? *b : *a;
            const double target = std::clamp(light.body->mass * 50.0, 0.05, 1000.0);
            // A command rebuilds the level objects: copy what is needed afterwards first.
            moved = heavy.placement;
            if (!setBody(heavy, target, heavy.body->continuousCollision, inner)) return false;
            detail = "mass of the heavier body set to 50x the lighter one";
        } else if (code == "start_overlap" && issue->placements.size() == 2) {
            const auto* a = bodyOf(issue->placements[0]);
            const auto* b = bodyOf(issue->placements[1]);
            if (!a || !b) return fail(error, "physics_fix: an overlapping body is gone");
            // Move the dynamic one (the second if both are), out along the axis of least overlap.
            const bool moveB = !b->body->stationary;
            const auto& mover = moveB ? *b : *a;
            const auto& other = moveB ? *a : *b;
            const auto hull = [](const PlacedGameObject& object) {
                const auto settings = PlayObjects::bodySettings(object);
                const auto center = PlayObjects::bodyCenter(object);
                return settings.shape == physics::BodyShape::Ball
                    ? physics::Aabb{center - settings.halfExtents, center + settings.halfExtents}
                    : physics::OrientedBox{center, settings.halfExtents, PlayObjects::bodyOrientation(object)}.enclosing();
            };
            const auto boxMover = hull(mover), boxOther = hull(other);
            int axis = 0;
            float depth = 1e30f;
            for (int i = 0; i < 3; ++i) {
                const float overlap = std::min(boxMover.maximum[i], boxOther.maximum[i]) - std::max(boxMover.minimum[i], boxOther.minimum[i]);
                if (overlap < depth) { depth = overlap; axis = i; }
            }
            const float sign = boxMover.minimum[axis] + boxMover.maximum[axis] >= boxOther.minimum[axis] + boxOther.maximum[axis] ? 1.f : -1.f;
            moved = mover.placement; // copy before the command rebuilds the level objects
            const auto placement = std::find_if(placements_.begin(), placements_.end(), [&](const auto& item) { return item.id == moved; });
            if (placement == placements_.end()) return fail(error, "physics_fix: unknown placement " + moved);
            auto transform = placement->transform;
            transform.translation[std::size_t(axis)] += double(sign) * (double(depth) + 0.05);
            if (!call("level_set_transform", object({{"id", stringValue(moved)},
                    {"translation", vector({transform.translation[0], transform.translation[1], transform.translation[2]})},
                    {"rotation-degrees", vector({transform.rotationDegrees[0], transform.rotationDegrees[1], transform.rotationDegrees[2]})},
                    {"scale", vector({transform.scale[0], transform.scale[1], transform.scale[2]})}}), inner, error)) return false;
            detail = std::string("moved apart along ") + "xyz"[axis];
        } else return fail(error, "physics_fix: code must be start_overlap, mass_ratio or tunneling_risk");
        response = object({{"fixed", stringValue(code)}, {"placement", stringValue(moved)}, {"detail", stringValue(detail)}});
    } else if (tool == "physics_raycast" && (exactFields(args,{"start","end"}) || exactFields(args,{"start","end","mask"}))) {
        std::array<double,3> start{},end{};
        const auto& maskValue=args.at("mask");
        const auto bounded=[](const auto& points){return std::all_of(points.begin(),points.end(),[](double p){return std::abs(p)<=1e6;});};
        if(!readVector(args.at("start"),start)||!readVector(args.at("end"),end)||!bounded(start)||!bounded(end)||
            (args.contains("mask")&&(!maskValue.isNumber()||!(maskValue.number>=1&&maskValue.number<=15)||std::floor(maskValue.number)!=maskValue.number)))
            return fail(error,"physics_raycast: start/end are finite XYZ metre vectors within +/-1000000; mask is an integer 1..15");
        PhysicsDebugRay ray;
        const auto point=[](const auto& p){return fuhgl::math::Vec3{float(p[0]),float(p[1]),float(p[2])};};
        const auto vec=[](fuhgl::math::Vec3 v){return vector({v.x,v.y,v.z});};
        if(!tracePhysicsDebugRay(*this,point(start),point(end),args.contains("mask")?physics::LayerMask(maskValue.number):15,ray,error)) return false;
        Json hit;
        if(ray.hit) hit=object({{"fraction",numberValue(ray.hit->fraction)},{"position",vec(ray.hit->position)},
            {"normal",vec(ray.hit->normal)},{"layer",numberValue(ray.hit->layer)},
            {"placement",ray.placement.empty()?Json{}:stringValue(ray.placement)},
            {"entity",ray.entity.empty()?Json{}:stringValue(ray.entity)}});
        response=object({{"start",vec(ray.start)},{"end",vec(ray.end)},{"mask",numberValue(ray.mask)},
            {"backend",stringValue(ray.backend)},{"tick",numberValue(double(ray.tick))},{"hit",std::move(hit)}});
    } else if (tool == "native_inspect" && exactFields(args, {"id"}) && args.at("id").isString()) {
        const auto found = runtime_->instance.placements.find(args.at("id").str);
        if (found == runtime_->instance.placements.end()) return fail(error, "Unknown placement");
        auto fields = arrayValue();
        for (const auto& field : found->second.nativeFields) {
            const char* kind = "string";
            switch (field.schema.kind) {
            case FieldKind::Boolean: kind = "boolean"; break;
            case FieldKind::Integer: kind = "integer"; break;
            case FieldKind::Number: kind = "number"; break;
            case FieldKind::Vec3: kind = "vec3"; break;
            case FieldKind::AssetId: kind = "asset"; break;
            case FieldKind::String: break;
            }
            fields.arr.push_back(object({{"entity", stringValue(field.entityId)},
                {"component", stringValue(field.componentType)}, {"field", stringValue(field.schema.id)},
                {"kind", stringValue(kind)}, {"value", field.value}, {"overridden", boolean(field.overridden)},
                {"minimum", field.schema.minimum ? numberValue(*field.schema.minimum) : Json{}},
                {"maximum", field.schema.maximum ? numberValue(*field.schema.maximum) : Json{}}}));
        }
        response = object({{"id", args.at("id")}, {"fields", std::move(fields)}});
    } else if (tool == "body_inspect" && exactFields(args, {"id"}) && args.at("id").isString()) {
        const auto* placement = findPlacement(placements_, args.at("id").str);
        if (!placement) return fail(error, "Unknown placement");
        auto bodies = arrayValue();
        for (const auto& item : gameObjects()) if (item.placement == placement->id && item.body) {
            const auto& body = *item.body;
            const LevelBodyProperties properties{body.mass, body.bounce, body.friction, body.continuousCollision};
            LevelCollider collider{body.shape,{body.size.x,body.size.y,body.size.z},
                {body.colliderOffset.x,body.colliderOffset.y,body.colliderOffset.z}};
            if (body.shape=="ball") collider.size[1]=collider.size[2]=collider.size[0]; // legacy diameter semantics
            const auto saved=placement->colliders.find(item.entity);
            if (saved!=placement->colliders.end()) collider=saved->second; // preserve authored double precision
            const LevelContactMaterial material = body.materialOverride.value_or(
                body.stationary ? LevelContactMaterial{.5,1.} : LevelContactMaterial{body.friction,body.bounce});
            bodies.arr.push_back(object({{"material",levelContactMaterialJson(material)},
                {"materialOverridden",boolean(body.materialOverride.has_value())},{"entity", stringValue(item.entity)}, {"shape", stringValue(body.shape)},
                {"size", vector({body.size.x, body.size.y, body.size.z})}, {"stationary", boolean(body.stationary)},
                {"properties", levelBodyPropertiesJson(properties)}, {"overridden", boolean(placement->bodyProperties.count(item.entity) != 0)},
                {"collider",levelColliderJson(collider)}, {"colliderOverridden",boolean(saved!=placement->colliders.end())}}));
        }
        response = object({{"id", args.at("id")}, {"bodies", std::move(bodies)}});
    } else if (mutating(tool)) {
        auto document = level_;
        std::string selectAfter;
        if (!mutate(tool, args, placements_, document, response, selectAfter, error) ||
            !commit(tool, args, {std::move(document), manifest_}, std::move(selectAfter), error)) return false;
        if (tool == "prop_set_detail") addMeshDetail(args.at("id").str, periodProps(), response);
    } else if (tool.rfind("game_", 0) == 0 && tool != "game_get" && tool != "game_set" && tool != "game_delete" &&
               tool != "game_options") {
        if (!game(tool, args, response, error)) return false;
    } else if (tool == "geo_import") {
        if (!geoImport(args, response, error)) return false;
    } else if (tool.rfind("mesh_", 0) == 0 && args.isObject()) {
        if (!meshCommand(tool, args, response, error)) return false;
    } else if (tool.rfind("audio_", 0) == 0 && args.isObject()) {
        if (!audioCommand(tool, args, response, error)) return false;
    } else if (tool == "prop_create") {
        if (!propCreate(args, response, error)) return false;
    } else if (tool == "body_create" || tool == "trigger_create" || tool == "npc_create") {
        if (!gameCreate(tool, args, response, error)) return false;
    } else if (tool == "prop_catalog" && exactFields(args, {"era"}) && args.at("era").isString()) {
        const auto kinds = periodPropKinds(args.at("era").str);
        if (kinds.empty()) return fail(error, "prop_catalog: era must be medieval, antique or modern");
        auto list = arrayValue();
        for (const auto& kind : kinds)
            list.arr.push_back(object({{"kind", stringValue(kind)},
                {"family", stringValue(periodPropFamily(args.at("era").str, kind))}}));
        response = object({{"era", args.at("era")}, {"kinds", list}});
    } else if (tool == "command_batch") {
        if (!batch(args, response, error)) return false;
    } else if ((tool == "command_undo" || tool == "command_redo") && noArgs()) {
        if (!step(tool == "command_undo", error)) return false;
        response = object({{"dirty", boolean(dirty())}, {"selection", stringValue(selection_)},
            {"canUndo", boolean(canUndo())}, {"canRedo", boolean(canRedo())}});
    } else if (tool == "command_history" && noArgs()) {
        auto log = arrayValue();
        for (const auto& entry : history_.log())
            log.arr.push_back(object({{"sequence", numberValue(static_cast<double>(entry.sequence))},
                {"command", stringValue(entry.command)}, {"action", stringValue(actionName(entry.action))},
                {"ok", boolean(entry.ok)}, {"error", stringValue(entry.err)}}));
        auto replay = arrayValue();
        for (auto& record : replayLog()) replay.arr.push_back(std::move(record));
        response = object({{"depth", numberValue(static_cast<double>(history_.depth()))},
            {"limit", numberValue(static_cast<double>(historyLimit))},
            {"canUndo", boolean(canUndo())}, {"canRedo", boolean(canRedo())}, {"log", log}, {"replay", replay}});
    } else if (tool == "game_get" && noArgs()) {
        // The game document (game.json) and every playable level of the project.
        GameDefinition game;
        if (!loadGameDefinition(root_, manifest_, game, error)) return false;
        response = gameDefinitionJson(game);
        auto texts = arrayValue(), levels = arrayValue();
        for (const auto& rule : game.logic.rules) texts.arr.push_back(stringValue(describeLogicRule(rule)));
        for (const auto& path : playableLevels(manifest_)) {
            LevelDocument level;
            std::string ignored;
            const bool open = path == levelPath_;
            const bool read = open || loadLevel(root_, path, manifest_, level, ignored);
            levels.arr.push_back(object({{"path", stringValue(path)}, {"id", read ? stringValue(open ? level_.id : level.id) : Json{}},
                {"start", boolean(path == manifest_.startLevel)}, {"open", boolean(open)}}));
        }
        response.obj["ruleTexts"] = std::move(texts);
        response.obj["levels"] = std::move(levels);
        response.obj["file"] = manifest_.game.empty() ? Json{} : stringValue(manifest_.game);
    } else if ((tool == "game_set" && exactFields(args, {"kind", "value"}) && args.at("kind").isString()) ||
               (tool == "game_delete" && exactFields(args, {"kind", "id"}) && args.at("kind").isString() && args.at("id").isString()) ||
               (tool == "game_options" && exactFields(args, {"keepLevels"}) && args.at("keepLevels").type == Json::Type::Bool)) {
        // game.json is its own document: every change is checked and saved at once (no undo).
        GameDefinition game;
        if (!loadGameDefinition(root_, manifest_, game, error)) return false;
        const std::string kind = tool == "game_options" ? "" : args.at("kind").str;
        Json changed;
        const auto put = [](auto& list, auto item) {
            auto found = std::find_if(list.begin(), list.end(), [&](const auto& v) { return v.id == item.id; });
            if (found != list.end()) *found = item; else list.push_back(item);
        };
        if (tool == "game_options") {
            game.keepLevels = args.at("keepLevels").boolean;
        } else if (tool == "game_set") {
            const auto& value = args.at("value");
            if (kind == "variable") { LogicVariable v; if (!parseLogicVariable(value, v, error)) return false; put(game.logic.variables, v); }
            else if (kind == "timer") { LogicTimer v; if (!parseLogicTimer(value, v, error)) return false; put(game.logic.timers, v); }
            else if (kind == "rule") {
                LogicRule v; if (!parseLogicRule(value, v, error)) return false;
                put(game.logic.rules, v);
                changed = stringValue(describeLogicRule(v));
            }
            else if (kind == "item") { GameItem v; if (!parseGameItem(value, v, error)) return false; put(game.items, v); }
            else return fail(error, "game_set: kind must be variable, timer, item or rule");
        } else {
            const auto& id = args.at("id").str;
            const auto erase = [&](auto& list) {
                const auto before = list.size();
                list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& v) { return v.id == id; }), list.end());
                return list.size() != before;
            };
            bool removed = false;
            if (kind == "variable") removed = erase(game.logic.variables);
            else if (kind == "timer") removed = erase(game.logic.timers);
            else if (kind == "rule") removed = erase(game.logic.rules);
            else if (kind == "item") removed = erase(game.items);
            else return fail(error, "game_delete: kind must be variable, timer, item or rule");
            if (!removed) return fail(error, "game_delete: no " + kind + " " + id);
        }
        std::set<std::string> levelIds;
        for (const auto& path : playableLevels(manifest_)) {
            LevelDocument level;
            std::string ignored;
            if (path == levelPath_) levelIds.insert(level_.id);
            else if (loadLevel(root_, path, manifest_, level, ignored)) levelIds.insert(level.id);
        }
        if (!validateGameDefinition(game, &levelIds, error)) return false;
        if (manifest_.game.empty()) {
            // The first game change creates game.json and names it in the saved manifest.
            Manifest onDisk;
            if (!loadManifest(root_, onDisk, error)) return false;
            onDisk.game = "game.json";
            const bool wasDirty = dirty();
            if (!saveManifest(root_, onDisk, error)) return false;
            manifest_.game = onDisk.game;
            if (!wasDirty) savedState_ = encodeState({level_, manifest_});
            if (!saveGameDefinition(root_, manifest_, game, error)) return false;
        } else if (!saveGameDefinition(root_, manifest_, game, error)) return false;
        response = gameDefinitionJson(game);
        if (changed.isString()) response.obj["text"] = changed;
        response.obj["saved"] = stringValue(manifest_.game);
    } else if (tool == "level_create" && exactFields(args, {"id"}) && args.at("id").isString()) {
        // A new, empty level beside the others (levels/<id>.json); file and manifest are saved at once.
        const auto& id = args.at("id").str;
        if (!validId(id) || id.size() > 64) return fail(error, "level_create: the ID must be a-z, 0-9, - _ . (at most 64)");
        if (dirty()) return fail(error, "Save the project first (project_save): level_create saves the manifest");
        const std::string path = "levels/" + id + ".json";
        std::error_code ignored;
        if (std::filesystem::exists(root_ / path, ignored)) return fail(error, "level_create: " + path + " already exists");
        for (const auto& other : playableLevels(manifest_)) {
            LevelDocument level;
            std::string skip;
            if ((other == levelPath_ ? level_.id : (loadLevel(root_, other, manifest_, level, skip) ? level.id : "")) == id)
                return fail(error, "level_create: a level with ID " + id + " exists");
        }
        Manifest next = manifest_;
        next.levels.push_back(path);
        LevelDocument level;
        level.id = id;
        std::filesystem::create_directories((root_ / path).parent_path(), ignored);
        if (!saveLevel(root_, path, level, next, error)) return false;
        if (!saveManifest(root_, next, error)) { std::filesystem::remove(root_ / path, ignored); return false; }
        manifest_ = std::move(next);
        savedState_ = encodeState({level_, manifest_});
        response = object({{"id", stringValue(id)}, {"path", stringValue(path)}});
    } else if (tool == "level_open" && exactFields(args, {"id"}) && args.at("id").isString()) {
        // By level ID or project-relative path; the play run stops.
        const auto& wanted = args.at("id").str;
        std::string path;
        for (const auto& other : playableLevels(manifest_)) {
            LevelDocument level;
            std::string skip;
            if (other == wanted || (other == levelPath_ ? level_.id == wanted :
                                    loadLevel(root_, other, manifest_, level, skip) && level.id == wanted)) { path = other; break; }
        }
        if (path.empty()) return fail(error, "level_open: no level " + wanted + " (startLevel or levels)");
        effectPreview_.stop();
        play_.stop();
        if (path != levelPath_ && !openLevel(path, error)) return false;
        response = object({{"id", stringValue(level_.id)}, {"path", stringValue(levelPath_)}});
    } else if (tool == "project_save" && noArgs()) {
        if (effectDraft_.dirty()) return fail(error, "Save the unsaved effect first (effect_save)");
        if (questDraft_.dirty()) return fail(error, "Save the unsaved quest first (quest_save)");
        if (cinematicDraft_.dirty()) return fail(error, "Save the unsaved cinematic first (cinematic_save)");
        if (std::any_of(manifest_.assets.begin(), manifest_.assets.end(), [](const auto& asset) {
                return project::isQuestPath(asset.path);
            })) {
            QuestNodeRegistry nodes;
            QuestCatalog quests;
            if (!modules_.questNodes(manifest_, nodes, error) ||
                !loadQuestCatalog(root_, manifest_, quests, error, nodes)) return false;
        }
        // Manifest first: a saved level may reference newly imported assets.
        Manifest onDisk;
        std::string current, stored, ignored;
        if (!encodeManifest(manifest_, current, error)) return false;
        const bool readDisk = loadManifest(root_, onDisk, ignored) && encodeManifest(onDisk, stored, ignored);
        const bool unchanged = readDisk && stored == current;
        // A newly staged asset must not overwrite independently changed
        // manifest metadata. Also preserve exact untouched level bytes.
        const bool assetRegistration = !pendingAssetManifestBase_.empty();
        if (assetRegistration && (!readDisk || stored != pendingAssetManifestBase_))
            return fail(error, "Project manifest changed on disk; save of asset registration refused");
        std::string currentLevel;
        if (assetRegistration && !encodeLevel(level_, manifest_, currentLevel, error)) return false;
        const bool untouchedLevel = assetRegistration && currentLevel == pendingAssetLevel_;
        if (!unchanged && !saveManifest(root_, manifest_, error)) return false;
        if (assetRegistration) pendingAssetManifestBase_ = current; // allow retry if subsequent level save fails
        if (!untouchedLevel && !saveLevel(root_, levelPath_, level_, manifest_, error)) return false;
        pendingAssetManifestBase_.clear(); pendingAssetLevel_.clear();
        savedState_ = encodeState({level_, manifest_});
        response = object({{"dirty", boolean(false)}});
    } else if (tool == "project_export" && exactFields(args, {"folder"}) && args.at("folder").isString()) {
        if (dirty()) return fail(error, "Save the project first (project_save): the export copies the saved files");
        if (exportSettings_.player.empty() || exportSettings_.licenses.empty())
            return fail(error, "Export is not available: the player program and licence folder are unknown");
        project::ExportReport report;
        if (!project::exportProject(root_, manifest_, std::filesystem::path(args.at("folder").str), exportSettings_,
                                    report, error)) return false;
        auto files = arrayValue();
        for (const auto& file : report.gameFiles) files.arr.push_back(stringValue(file));
        response = object({{"folder", stringValue(report.folder.string())}, {"gameFiles", files},
            {"bytes", numberValue(static_cast<double>(report.bytes))}});
    } else return fail(error, "Unknown tool or invalid arguments: " + tool);
    result = std::move(response);
    return true;
}
bool Session::console(const std::string& line, Json& result, std::string& error) {
    if (line.size() > requestLimit) return fail(error, "Request too large");
    const auto space = line.find(' ');
    const auto name = line.substr(0, space);
    Json args = objectValue();
    if (space != std::string::npos) {
        auto json = line.substr(space + 1);
        if (!io::parseJson(json, args, &error) || !uniqueObjectKeys(json, error)) return false;
    }
    return call(name, args, result, error);
}
} // namespace fuhgame::editor
