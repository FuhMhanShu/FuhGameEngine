#pragma once

#include <fuhgame/project/level_scene.hpp>

#include <memory>
#include <istream>
#include <ostream>

namespace fuhgame::editor {

/// Shared authoring session for GUI, console and MCP. All document edits
/// validate and materialize an isolated scene before replacing the live one.
/// Only explicit project_save persists changes. Call on the editor thread.
class Session {
public:
    Session();
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    /// Open the manifest's start level, using the supplied trusted strategies.
    /// The initial shell supports scene.transform and placement proxies.
    bool open(const std::filesystem::path& root, std::string& error,
              project::LevelGenerators generators = {});
    const project::Manifest& manifest() const { return manifest_; }
    const project::LevelDocument& level() const { return level_; }
    const std::vector<project::LevelPlacement>& placements() const { return placements_; }
    const std::string& selection() const { return selection_; }
    bool dirty() const;
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    /// Borrowed node, invalidated by a successful document edit/open.
    const fuhglgraphics::scene::Node* anchor(const std::string& id) const;
    std::vector<std::string> entityIds(const std::string& id) const;

    /// The single command dispatcher. IDs, not runtime handles or paths,
    /// are accepted. Returns structured data or a diagnostic.
    bool call(const std::string& tool, const fuhglgraphics::io::Json& arguments,
              fuhglgraphics::io::Json& result, std::string& error);
    bool console(const std::string& line, fuhglgraphics::io::Json& result, std::string& error);

private:
    struct Runtime;
    bool prepare(const project::LevelDocument& document, const project::Manifest& manifest,
                 const std::filesystem::path& root, const project::LevelGenerators& generators,
                 std::unique_ptr<Runtime>& runtime, std::vector<project::LevelPlacement>& placements,
                 std::string& error) const;
    bool replace(project::LevelDocument document, std::string& error);
    bool edit(project::LevelDocument document, std::string& error);
    std::filesystem::path root_;
    project::Manifest manifest_;
    project::LevelDocument level_;
    project::LevelGenerators generators_;
    std::unique_ptr<Runtime> runtime_;
    std::vector<project::LevelPlacement> placements_;
    std::vector<project::LevelDocument> undo_, redo_;
    std::string selection_, savedDocument_;
};

/// MCP tool descriptors and newline-delimited JSON-RPC transport. A host runs
/// one session; no arbitrary filesystem, shell or code-execution tools.
fuhglgraphics::io::Json toolCatalog();
std::string handleMcpLine(Session& session, const std::string& line);
void serveMcp(Session& session, std::istream& input, std::ostream& output);

} // namespace fuhgame::editor
