#include <fuhgame/runtime/quest_host.hpp>

#include <algorithm>
#include <exception>
#include <limits>

namespace fuhgame::runtime {

bool QuestHost::configure(const project::QuestCatalog& catalog, const project::Manifest& manifest, std::string& error,
                          const project::QuestNodeRegistry& registry,
                          const std::vector<project::NarrativeFactDefinition>& narrativeDefinitions,
                          const ConditionRegistry& predicates) {
    std::set<std::string> assetIds;
    for (const auto& asset : manifest.assets) assetIds.insert(asset.id);
    NarrativeFacts candidate;
    QuestRuntime runtimeCandidate;
    WorldFactObserver observerCandidate;
    if (!candidate.configure(narrativeDefinitions, assetIds, error) ||
        !runtimeCandidate.configure(catalog, error, std::move(assetIds), registry, predicates) ||
        !observerCandidate.setDependencies(runtimeCandidate.guardDependencies(), error)) return false;
    runtime_ = std::move(runtimeCandidate);
    narrative_ = std::move(candidate);
    enabled_ = !catalog.empty();
    observer_ = std::move(observerCandidate);
    dependencies_.clear();
    if (!runtime_.guardDependencies().empty()) dependencies_.emplace("quest-guards", runtime_.guardDependencies());
    resetFactObservations();
    pending_.clear();
    return true;
}

void QuestHost::resetRun() noexcept {
    runtime_.resetRun();
    narrative_.resetRun();
    pending_.clear();
    resetFactObservations();
}

bool QuestHost::restoreNarrativeFacts(const fuhglgraphics::io::Json& snapshot, std::string& error) {
    if (!narrative_.restore(snapshot, error)) return false;
    resetFactObservations();
    return true;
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

bool QuestHost::setFactDependencies(const std::string& owner, const std::vector<FactAddress>& addresses,
                                    std::string& error) {
    if (owner == "quest-guards" || !validFactAddress({"observer", "owner", {}, owner}) ||
        addresses.size() > WorldFactObserver::maxDependencies) {
        error = "Invalid world fact dependency owner or limit exceeded";
        return false;
    }
    auto candidate = dependencies_;
    if (addresses.empty()) candidate.erase(owner);
    else candidate[owner] = addresses;
    std::set<FactAddress, FactAddressLess> unique;
    if (candidate.size() > WorldFactObserver::maxDependencies) {
        error = "World fact dependency owner limit exceeded";
        return false;
    }
    for (const auto& entry : candidate) {
        unique.insert(entry.second.begin(), entry.second.end());
        if (unique.size() > WorldFactObserver::maxDependencies) {
            error = "World fact dependency limit exceeded";
            return false;
        }
    }
    if (!observer_.setDependencies(std::vector<FactAddress>(unique.begin(), unique.end()), error)) return false;
    dependencies_.swap(candidate);
    return true;
}

void QuestHost::resetFactObservations() noexcept {
    observer_.resetBaselines();
    factChanges_.clear();
    worldTick_ = 0;
}

bool QuestHost::fixedTick(bool worldContinues, std::string& error, const ObjectiveProbe& probe) {
    ObservedObjectiveProbe adapted;
    if (probe) adapted = [&probe](const auto& instance, const auto& node, const auto&, auto& result, auto& reason) {
        return probe(instance, node, result, reason);
    };
    return fixedWorldTick(worldContinues, error, {}, adapted);
}

bool QuestHost::fixedWorldTick(bool worldContinues, std::string& error, const FactReader& reader,
                              const ObservedObjectiveProbe& probe, const ConditionTypeLookup& typeLookup) {
    if (!worldContinues) return true;
    if (worldTick_ == std::numeric_limits<std::uint64_t>::max()) {
        error = "World fact tick limit exceeded";
        return false;
    }
    const auto nextTick = worldTick_ + 1;
    std::optional<WorldFactObserver> observation;
    std::vector<WorldFactChange> changes;
    if (hasFactDependencies()) {
        observation = observer_;
        if (!observation->sample(nextTick, reader, changes, error)) return false;
    }
    if (enabled_ && probe) {
        auto signals = pending_;
        for (const auto& [id, instance] : runtime_.instances()) {
            const auto* node = runtime_.activeNode(id);
            if (!node || !node->extension || !runtime_.accepts({id, node->id, instance.activation, true}) ||
                std::any_of(pending_.begin(), pending_.end(), [id](const auto& signal) { return signal.instance == id; })) continue;
            std::optional<bool> result;
            try {
                if (!probe(instance, *node, changes, result, error)) return false;
            } catch (const std::exception& exception) {
                error = std::string("Quest objective probe failed: ") + exception.what();
                return false;
            } catch (...) {
                error = "Quest objective probe failed";
                return false;
            }
            if (result.has_value()) signals.push_back({id, node->id, instance.activation, *result});
        }
        if (!runtime_.step(signals, error, reader, typeLookup)) return false;
    } else if (enabled_ && !runtime_.step(pending_, error, reader, typeLookup)) return false;
    pending_.clear();
    if (observation) observer_ = std::move(*observation);
    factChanges_.swap(changes);
    worldTick_ = nextTick;
    error.clear();
    return true;
}

} // namespace fuhgame::runtime

