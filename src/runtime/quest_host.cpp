#include <fuhgame/runtime/quest_host.hpp>

#include <algorithm>

namespace fuhgame::runtime {

bool QuestHost::configure(const project::QuestCatalog& catalog, const project::Manifest& manifest, std::string& error) {
    std::set<std::string> assetIds;
    for (const auto& asset : manifest.assets) assetIds.insert(asset.id);
    if (!runtime_.configure(catalog, error, std::move(assetIds))) return false;
    enabled_ = !catalog.empty();
    pending_.clear();
    return true;
}

void QuestHost::resetRun() noexcept {
    runtime_.resetRun();
    pending_.clear();
}

bool QuestHost::start(const std::string& graphId, const QuestBindings& bindings, std::uint64_t& id, std::string& error) {
    return runtime_.start(graphId, bindings, id, error);
}

bool QuestHost::cancel(std::uint64_t id, std::string& error) {
    if (!runtime_.cancel(id, error)) return false;
    pending_.erase(std::remove_if(pending_.begin(), pending_.end(),
                                 [id](const auto& signal) { return signal.instance == id; }), pending_.end());
    return true;
}

bool QuestHost::queueObjective(const QuestObjectiveSignal& signal, std::string& error) {
    error.clear();
    if (!runtime_.accepts(signal) ||
        std::any_of(pending_.begin(), pending_.end(), [&](const auto& queued) { return queued.instance == signal.instance; })) {
        error = "Invalid, duplicate or stale quest objective signal";
        return false;
    }
    pending_.push_back(signal);
    return true;
}

bool QuestHost::fixedTick(bool worldContinues, std::string& error) {
    if (!enabled_ || !worldContinues) return true;
    if (!runtime_.step(pending_, error)) return false;
    pending_.clear();
    return true;
}

} // namespace fuhgame::runtime
