#pragma once

#include <fuhgame/project/cinematic.hpp>
#include <fuhgame/project/manifest.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace fuhgame::editor {

/// What the forms offer, collected by the session.
struct CinematicPalette {
    std::vector<std::string> places, models, effects, sounds, music, pictures, levels;
};

/// The open cutscene while somebody works on it (CIN-02, CIN-14): a document of its own with a bounded history. Only save() writes the file.
/// Window and MCP use the same operations; the validator of the format has the last word on every one of them.
///
/// A path names a thing by its lists, IDs and fields: "duration", "shots/wide", "shots/wide/keys/1/fov", "sky/0/light". Entries without an ID go by number.
class CinematicDraft {
public:
    static constexpr std::size_t historyLimit = 64, mostOperations = 128;

    bool dirty() const noexcept { return !assetId_.empty() && !(text_ == saved_); }
    const std::string& assetId() const noexcept { return assetId_; }
    const std::string& relativePath() const noexcept { return relativePath_; }
    const project::CinematicDefinition& definition() const noexcept { return definition_; }
    void reset();
    /// cinematic_open, inspect, edit, form, check, undo, redo, save and close.
    bool call(const std::filesystem::path& root, const project::Manifest& manifest, const CinematicPalette& palette,
              const std::string& tool, const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result, std::string& error);

private:
    bool open(const std::filesystem::path& root, const project::Manifest& manifest, const std::string& id, std::string& error);
    bool take(const fuhglgraphics::io::Json& document, std::string& error);
    bool save(const std::filesystem::path& root, const project::Manifest& manifest, std::string& error);
    bool travel(std::vector<std::string>& from, std::vector<std::string>& to, const char* nothing, std::string& error);
    fuhglgraphics::io::Json snapshot() const;

    std::string assetId_, relativePath_, diskBytes_;
    project::CinematicDefinition definition_;
    std::string text_, saved_;               ///< encoded: equal text = equal document
    std::vector<std::string> undo_, redo_;
};

} // namespace fuhgame::editor
