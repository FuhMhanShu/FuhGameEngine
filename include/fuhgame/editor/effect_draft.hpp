#pragma once

#include <fuhgame/project/effect_definition.hpp>
#include <fuhglgraphics/io/json.hpp>

namespace fuhgame::editor {

/// A single registered effect's isolated authoring document. No GL, no
/// runtime effects or level changes. Snapshot history is bounded and scoped
/// to the open recipe; only effect_save writes the recipe to disk.
class EffectDraft {
public:
    static constexpr std::size_t historyLimit = 32;

    bool dirty() const noexcept { return !assetId_.empty() && !(definition_ == saved_); }
    const std::string& assetId() const noexcept { return assetId_; }
    const std::string& relativePath() const noexcept { return relativePath_; }
    /// Borrow the validated in-memory recipe only until the next draft mutation.
    const project::EffectDefinition* definition() const noexcept { return assetId_.empty() ? nullptr : &definition_; }
    void reset();
    /// Shared entry point for Session's console, MCP and future GUI controls.
    bool call(const std::filesystem::path& root, const project::Manifest& manifest,
              const std::string& tool, const fuhglgraphics::io::Json& arguments,
              fuhglgraphics::io::Json& result, std::string& error);

private:
    bool snapshot(fuhglgraphics::io::Json& result, std::string& error) const;
    bool edit(const std::filesystem::path& root, const project::Manifest& manifest,
              const fuhglgraphics::io::Json& document, std::string& error);
    bool save(const std::filesystem::path& root, const project::Manifest& manifest, std::string& error);
    static void remember(std::vector<project::EffectDefinition>& history,
                         const project::EffectDefinition& definition);

    std::string assetId_, relativePath_, diskBytes_;
    project::EffectDefinition definition_, saved_;
    std::vector<project::EffectDefinition> undo_, redo_;
};

} // namespace fuhgame::editor
