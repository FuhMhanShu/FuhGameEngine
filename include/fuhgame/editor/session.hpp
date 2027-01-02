#pragma once

#include <fuhgame/editor/geo_fetch.hpp>
#include <fuhgame/editor/cinematic_draft.hpp>
#include <fuhgame/editor/effect_draft.hpp>
#include <fuhgame/editor/quest_draft.hpp>
#include <fuhgame/editor/quest_simulator.hpp>
#include <fuhgame/editor/effect_preview.hpp>
#include <fuhgame/audio/sound.hpp>
#include <fuhgame/project/audio_definition.hpp>
#include <fuhgame/project/project_export.hpp>
#include <fuhgame/project/level_scene.hpp>
#include <fuhgame/project/mesh_library.hpp>
#include <fuhgame/project/period_prop.hpp>
#include <fuhgame/runtime/cinematic.hpp>
#include <fuhgame/runtime/play_session.hpp>
#include <fuhglgraphics/command/command.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <map>
#include <memory>
#include <istream>
#include <ostream>

namespace fuhgame::editor {

/// Shared authoring session for GUI, console and MCP. All document edits
/// validate and materialize an isolated scene before replacing the live one.
/// Only explicit project_save / effect_save / quest_save persist edits (asset creation publishes a template). Call on the editor thread.
class Session {
public:
    Session();
    /// Trusted native modules for document materialization and the PlaySession.
    explicit Session(project::NativeModuleCatalog modules);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    /// Open the manifest's start level, using the supplied trusted strategies.
    /// The initial shell supports scene.transform and placement proxies.
    bool open(const std::filesystem::path& root, std::string& error,
              project::LevelGenerators generators = {});
    /// Download strategy of geo_import (see geo_fetch.hpp); empty disables it.
    void setGeoFetcher(GeoFetcher fetcher) { geoFetcher_ = std::move(fetcher); }
    /// Place-name resolution for geo_import's `place` argument; empty disables it.
    void setGeoResolver(GeoResolver resolver) { geoResolver_ = std::move(resolver); }
    /// Player program and licence folder for project_export; empty paths refuse it.
    void setExportSettings(project::ExportSettings settings) { exportSettings_ = std::move(settings); }
    const project::Manifest& manifest() const { return manifest_; }
    const std::filesystem::path& root() const { return root_; }
    const project::LevelDocument& level() const { return level_; }
    const std::vector<project::LevelPlacement>& placements() const { return placements_; }
    const std::string& selection() const { return selection_; }
    /// Generated geo world of the level (terrain, roads, buildings), or null.
    /// Shared and immutable; it stays valid as long as the caller holds it.
    std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world() const;
    /// Generated dungeon of the level (rooms, meshes, props), or null.
    std::shared_ptr<const project::LevelDungeonContent> dungeon() const;
    bool dirty() const;
    bool canUndo() const { return history_.canUndo(); }
    bool canRedo() const { return history_.canRedo(); }
    /// Undo depth limit and the bounded execute/undo/redo log of this session.
    static constexpr std::size_t historyLimit = 32;
    const fuhglgraphics::command::CommandStack& history() const { return history_; }
    /// Applied edits as {"cmd": tool, "arguments": {...}} records. Calling each
    /// record in order on the freshly opened project reproduces the document.
    std::vector<fuhglgraphics::io::Json> replayLog() const { return history_.replayLog(); }
    /// The isolated play run (game_play .. game_stop). It copies the document at
    /// start; edits, undo and save never reach a running session and the
    /// session never changes the document. The GUI drives it with update().
    runtime::PlaySession& play() { return play_; }
    const runtime::PlaySession& play() const { return play_; }
    /// Preview and gameplay are mutually exclusive through the Session commands.
    /// Host advances the clock and detaches its context-bound sink before teardown.
    EffectPreview& effectPreview() noexcept { return effectPreview_; }
    const EffectPreview& effectPreview() const noexcept { return effectPreview_; }
    /// After the GUI's play().update(): carry out a rule's level switch
    /// (level_load). Another level is opened in the editor from disk (refused
    /// while the current one has unsaved changes) and the game goes on there
    /// with the same game state. Stops the run on failure.
    bool followLevelLoad(std::string& error);
    /// Project-relative path of the open level (the start level or one of manifest.levels).
    const std::string& levelPath() const { return levelPath_; }
    /// Open another level of the project (startLevel or manifest.levels) from
    /// disk; refused while the open one has unsaved changes. Clears undo.
    bool openLevel(const std::string& relativePath, std::string& error);
    /// Borrowed node, invalidated by a successful document edit/open.
    const fuhglgraphics::scene::Node* anchor(const std::string& id) const;
    std::vector<std::string> entityIds(const std::string& id) const;
    /// Baked period props (prop.period components) of the current document.
    const std::vector<project::PlacedPeriodProp>& periodProps() const;
    /// Changes (`meshes`) as stored in the manifest; an entry with only the ID when nothing was changed.
    project::MeshSettings meshSettings(const std::string& id) const;
    /// Meshes of the project: built by its native modules or imported. The first call builds them.
    bool meshes(std::vector<project::MeshLibrary::Entry>& output, std::string& error) const;
    /// The project's audio document from disk; empty when it has none. The audio_* commands change it.
    bool audioDefinition(project::AudioDefinition& output, std::string& error) const;
    /// Bring an .ogg or .wav from anywhere on the computer into the project (copied to assets/audio/, never
    /// overwriting) and add it to the sound `name`, or make it the music track of that name. For the GUI only.
    bool importSoundFile(const std::filesystem::path& source, const std::string& name, bool music, fuhglgraphics::io::Json& response, std::string& error);
    /// Bring a .glb from anywhere on the computer into the project (copied to assets/models/, never
    /// overwriting) and run mesh_import. For the GUI (file field, drop onto the window) only: commands
    /// and MCP accept project files. With `replace` it becomes the file of that existing mesh.
    bool importMeshFile(const std::filesystem::path& file, const std::string& replace,
                        fuhglgraphics::io::Json& result, std::string& error);
    /// Bring a picture, model or sound for effects from anywhere on the computer into the project (copied to
    /// assets/effects/, never overwriting) and run effect_asset_import. For the GUI only, as above.
    bool importEffectFile(const std::filesystem::path& file, fuhglgraphics::io::Json& result, std::string& error);
    /// Bodies and trigger zones (physics.body, trigger.zone) of the current document.
    const std::vector<project::PlacedGameObject>& gameObjects() const;
    /// Models the native modules put on placements when the game starts (`runtime::Prop`), for the build
    /// view. Found by running one tick of their systems on a throwaway copy of the level, at the first
    /// call after each document change; nothing of it reaches the document. Empty while a module fails.
    const std::vector<runtime::ModelVisual>& moduleProps() const;
    /// The mesh a module names, with the project's changes; null when there is none.
    std::shared_ptr<const project::ModelMesh> meshNamed(const std::string& id) const;
    /// NPCs ("npc.agent") of the current document at their rest pose.
    const std::vector<project::PlacedNpc>& npcs() const;

    /// The single command dispatcher. IDs, not runtime handles or paths,
    /// are accepted. Every document mutation, including a command_batch
    /// transaction, becomes exactly one undoable history entry. Returns
    /// structured data or a diagnostic.
    bool call(const std::string& tool, const fuhglgraphics::io::Json& arguments,
              fuhglgraphics::io::Json& result, std::string& error);
    bool console(const std::string& line, fuhglgraphics::io::Json& result, std::string& error);

    /// The open cutscene, null when none is; valid until the next command. For the preview of a window.
    const project::CinematicDefinition* cinematic() const noexcept { return cinematicDraft_.assetId().empty() ? nullptr : &cinematicDraft_.definition(); }
    /// The level as it is written, for the picture of a cutscene: nobody has moved yet.
    runtime::CinematicStage cinematicStage() const;
    project::MediaFormats mediaFormats() const { return modules_.media(manifest_); }

private:
    struct Runtime;
    class DocumentEdit;
    /// Level and manifest together form the undoable project state.
    struct State {
        project::LevelDocument level;
        project::Manifest manifest;
    };
    bool mutate(const std::string& tool, const fuhglgraphics::io::Json& arguments,
                const std::vector<project::LevelPlacement>& placements, project::LevelDocument& document,
                fuhglgraphics::io::Json& result, std::string& selectAfter, std::string& error) const;
    bool batch(const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result, std::string& error);
    bool geoImport(const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result, std::string& error);
    bool propCreate(const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result, std::string& error);
    /// Register `text` as prefab `folder`/<id>.json (never overwriting) and optionally place it, as one edit.
    bool placePrefab(const std::string& tool, const fuhglgraphics::io::Json& arguments, const std::string& folder,
                     const std::string& text, project::AssetReference asset,
                     const std::optional<std::array<double, 3>>& translation, fuhglgraphics::io::Json& result, std::string& error);
    bool meshCommand(const std::string& tool, const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result, std::string& error);
    bool cinematicCommand(const std::string& tool, const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result, std::string& error);
    CinematicPalette cinematicPalette() const;
    bool audioCommand(const std::string& tool, const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result, std::string& error);
    bool saveAudio(const project::AudioDefinition& audio, std::string& error);
    bool audition(const audio::Sound& sound, bool loop, std::string& backend, std::string& error);
    void stopAudition();
    void markSaved();
    bool previewEffect(const std::string& tool, const fuhglgraphics::io::Json& arguments,
                       fuhglgraphics::io::Json& result, std::string& error);
    /// Copy a file into `folder` of the project unless it lies inside already or an equal copy does.
    bool bringIn(const std::filesystem::path& source, const std::string& folder, const std::vector<std::string>& extensions,
                 const std::function<bool(const std::filesystem::path&, std::string&)>& check, std::string& relative, std::string& error);
    bool effectAssetImport(const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result, std::string& error);
    bool effectCreate(const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result, std::string& error);
    bool questCommand(const std::string& tool, const fuhglgraphics::io::Json& arguments,
                      fuhglgraphics::io::Json& result, std::string& error);
    bool gameCreate(const std::string& tool, const fuhglgraphics::io::Json& arguments,
                    fuhglgraphics::io::Json& result, std::string& error);
    bool step(bool undo, std::string& error);
    bool game(const std::string& tool, const fuhglgraphics::io::Json& arguments,
              fuhglgraphics::io::Json& result, std::string& error);
    bool prepare(const State& state, const std::filesystem::path& root, std::unique_ptr<Runtime>& runtime,
                 std::vector<project::LevelPlacement>& placements, std::string& error) const;
    bool replace(State state, std::string& error);
    bool commit(const std::string& tool, const fuhglgraphics::io::Json& arguments, State state,
                std::string selectAfter, std::string& error);
    std::string encodeState(const State& state) const;
    /// game.json and the level list from disk for a play run (none: no game).
    bool loadPlayGame(std::string& error);
    bool startPlay(std::string& error);
    std::filesystem::path root_;
    std::string levelPath_;
    std::map<std::string, std::string> playLevels_; ///< level ID -> path of the running game
    project::Manifest manifest_;
    project::LevelDocument level_;
    project::LevelGenerators generators_;
    std::unique_ptr<Runtime> runtime_;
    std::vector<project::LevelPlacement> placements_;
    fuhglgraphics::command::CommandStack history_;
    GeoFetcher geoFetcher_;
    GeoResolver geoResolver_;
    project::ExportSettings exportSettings_;
    project::NativeModuleCatalog modules_;
    runtime::PlaySession play_;
    std::unique_ptr<audio::AudioEngine> listening_; ///< output of audio_play, started when first used
    audio::AudioEngine::SoundId heard_ = 0;
    audio::SoundHandle heardVoice_;
    std::size_t heardCount_ = 0;
    EffectPreview effectPreview_; ///< One transient stage, not document history.
    EffectDraft effectDraft_; ///< Separate asset-document history, not level history.
    CinematicDraft cinematicDraft_; ///< the same for a cutscene
    QuestDraft questDraft_; ///< Separate quest asset history, never touches the running interpreter.
    quests::Palette questPalette_; ///< choices for quest forms, read when a quest is opened
    void fillQuestPalette(const project::QuestNodeRegistry& registry);
    /// All quests of the saved project, the open draft as it is now.
    bool questDefinitions(const project::QuestNodeRegistry& registry, std::map<std::string, fuhglgraphics::io::Json>& output, std::string& error) const;
    std::unique_ptr<QuestSimulator> questSimulator_;
    bool questDebug(const std::string& tool, const fuhglgraphics::io::Json& args, fuhglgraphics::io::Json& response, std::string& error);
    std::string pendingAssetManifestBase_, pendingAssetLevel_; ///< External-change guard for staged asset registration.
    // The last generated world, keyed by its spec and files, so undo/redo and
    // placement edits do not regenerate a town on every command.
    mutable std::string worldKey_;
    mutable std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> worldCache_;
    bool dungeonTopology(const project::LevelWorld& world, std::uint64_t& topology, std::string& error,
                         unsigned* rooms = nullptr, unsigned* exit = nullptr) const;
    mutable std::string dungeonKey_;
    mutable std::shared_ptr<const project::LevelDungeonContent> dungeonCache_;
    mutable project::MeshLibrary meshLibrary_; ///< caches only
    std::string selection_, savedState_, historyFault_;
};

/// MCP tool descriptors and newline-delimited JSON-RPC transport. A host runs
/// one session; no arbitrary filesystem, shell or code-execution tools.
fuhglgraphics::io::Json toolCatalog();
std::string handleMcpLine(Session& session, const std::string& line);
void serveMcp(Session& session, std::istream& input, std::ostream& output);

} // namespace fuhgame::editor
