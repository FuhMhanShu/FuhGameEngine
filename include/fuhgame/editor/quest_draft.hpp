#pragma once

/// @file quest_draft.hpp
/// @brief Isolated, GL-free quest authoring document shared by editor and MCP.

#include <fuhgame/editor/quest_authoring.hpp>
#include <fuhgame/project/quest_graph.hpp>

namespace fuhgame::editor {

/// Like EffectDraft, the quest draft owns a bounded asset-local snapshot
/// history, independent of scene commands and the running game. Every edit
/// publishes a complete valid graph; batches permit temporarily disconnected
/// nodes only inside the candidate. No ordinary edit writes a file.
class QuestDraft {
public:
    static constexpr std::size_t historyLimit = 32, maxOperations = 128;
    bool dirty() const noexcept { return !assetId_.empty() && definition_ != saved_; }
    const std::string& assetId() const noexcept { return assetId_; }
    const std::string& relativePath() const noexcept { return relativePath_; }
    void reset();
    /// Create a quest without overwriting a file: `definition`, or Start -> Complete if it is null.
    /// Output manifest contains the staged registration, but is not saved.
    static bool createTemplate(const std::filesystem::path& root, const project::Manifest& manifest,
                               const project::QuestNodeRegistry& registry, const std::string& id,
                               project::Manifest& output, std::string& error, const fuhglgraphics::io::Json& definition = {});
    bool call(const std::filesystem::path& root, const project::Manifest& manifest,
              const project::QuestNodeRegistry& registry, const std::string& tool,
              const fuhglgraphics::io::Json& arguments, fuhglgraphics::io::Json& result,
              std::string& error, const quests::Palette& palette = {});
    /// Copy the open graph as JSON, e.g. to fill a palette. Empty without one.
    fuhglgraphics::io::Json definition() const;
private:
    bool snapshot(fuhglgraphics::io::Json& result, std::string& error) const;
    bool edit(const project::Manifest& manifest, const project::QuestNodeRegistry& registry,
              const fuhglgraphics::io::Json& candidate, std::string& error);
    bool save(const std::filesystem::path& root, const project::Manifest& manifest,
              const project::QuestNodeRegistry& registry, std::string& error);
    static void remember(std::vector<std::string>& history, const std::string& definition);
    std::string assetId_, relativePath_, diskBytes_, definition_, saved_;
    std::vector<std::string> undo_, redo_;
};

} // namespace fuhgame::editor
