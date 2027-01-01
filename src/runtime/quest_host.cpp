#include <fuhgame/runtime/quest_host.hpp>

#include <algorithm>
#include <exception>
#include <limits>

namespace fuhgame::runtime {

bool QuestHost::configure(const project::QuestCatalog& catalog, const project::Manifest& manifest, std::string& error,
                          const project::QuestNodeRegistry& registry,
                          const std::vector<project::NarrativeFactDefinition>& narrativeDefinitions,
                          const ConditionRegistry& predicates, const QuestActionBinder& actions,
                          const QuestStrategies& strategies) {
    std::set<std::string> assetIds;
    for (const auto& asset : manifest.assets) assetIds.insert(asset.id);
    auto candidate = std::make_unique<NarrativeFacts>();
    ActionRegistry bound;
    QuestRuntime runtimeCandidate;
    WorldFactObserver observerCandidate;
    if (!candidate->configure(narrativeDefinitions, assetIds, error) || (actions && !actions(*candidate, bound, error)) ||
        !runtimeCandidate.configure(catalog, error, std::move(assetIds), registry, predicates, actions ? &bound : nullptr, strategies) ||
        !observerCandidate.setDependencies(runtimeCandidate.guardDependencies(), error)) return false;
    runtime_ = std::move(runtimeCandidate);
    narrative_ = std::move(candidate);
    enabled_ = !catalog.empty();
    observer_ = std::move(observerCandidate);
    dependencies_.clear();
    if (!runtime_.guardDependencies().empty()) dependencies_.emplace("quest-guards", runtime_.guardDependencies());
    resetFactObservations();
    pending_.clear();
    level_.clear();
    return true;
}

void QuestHost::resetRun() noexcept {
    runtime_.resetRun();
    narrative_->resetRun();
    pending_.clear();
    level_.clear();
    resetFactObservations();
}

bool QuestHost::restoreNarrativeFacts(const fuhglgraphics::io::Json& snapshot, std::string& error) {
    if (!narrative_->restore(snapshot, error)) return false;
    resetFactObservations();
    return true;
}

fuhglgraphics::io::Json QuestHost::snapshot() const {
    fuhglgraphics::io::Json result;
    if (!enabled_ && narrative_->empty()) return result;
    result.type = fuhglgraphics::io::Json::Type::Object;
    if (enabled_) {
        result.obj["quests"] = runtime_.snapshot();
        result.obj["level"].type = fuhglgraphics::io::Json::Type::String; // no second "entered" after loading
        result.obj["level"].str = level_;
    }
    if (!narrative_->empty()) result.obj["facts"] = narrative_->snapshot();
    return result;
}

bool QuestHost::restore(const fuhglgraphics::io::Json& saved, std::string& error, std::vector<std::string>& report) {
    error.clear();
    report.clear();
    const auto* quests = saved.find("quests");
    const auto* facts = saved.find("facts");
    const auto* level = saved.find("level");
    if (!saved.isNull() && (!saved.isObject() || (quests != nullptr) != (level != nullptr) || (level && !level->isString()) ||
                            saved.size() != (quests ? 2u : 0u) + (facts ? 1u : 0u))) {
        error = "Invalid narrative part of the save game";
        return false;
    }
    const auto before = narrative_->snapshot();
    std::size_t gone = 0;
    if (facts) { if (!narrative_->fit(*facts, gone, error)) return false; }
    else narrative_->resetRun();
    if (quests && enabled_) {
        if (!runtime_.restore(*quests, error, &report)) { // all or nothing
            std::string ignored;
            narrative_->restore(before, ignored);
            return false;
        }
    } else runtime_.resetRun();
    if (gone) report.push_back(std::to_string(gone) + " story facts no longer exist");
    level_ = level ? level->str : std::string{};
    pending_.clear();
    resetFactObservations();
    return true;
}

bool QuestHost::enterLevel(const std::string& level, std::string& error) {
    if (!enabled_ || level == level_) return true;
    const auto text = [](const std::string& value) {
        fuhglgraphics::io::Json result;
        result.type = fuhglgraphics::io::Json::Type::String;
        result.str = value;
        return result;
    };
    if (!post({"engine.level.entered", 1, {{"level", text(level)}, {"from", text(level_)}}}, error)) return false;
    level_ = level;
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
        std::any_of(pending_.begin(), pending_.end(), [&](const auto& queued) { return queued.instance == signal.instance && queued.activation == signal.activation; })) {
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
                              const ObservedObjectiveProbe& probe, const ConditionTypeLookup& typeLookup, double seconds) {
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
        // Only facts of the quests themselves can be read without a world.
        const bool own = std::all_of(dependencies_.begin(), dependencies_.end(), [](const auto& owner) {
            return std::all_of(owner.second.begin(), owner.second.end(), [](const auto& address) { return address.nameSpace == "quest"; });
        });
        if (!observation->sample(nextTick, reader || own ? runtime_.questFacts(reader) : reader, changes, error)) return false;
    }
    if (enabled_ && probe) {
        auto signals = pending_;
        // Parallel branches may wait for several objectives of one quest.
        std::vector<std::pair<QuestInstance, const project::QuestNode*>> waiting;
        for (const auto& [id, instance] : runtime_.instances()) {
            const auto add = [&, number = id, &quest = instance](const QuestToken& token) {
                const auto* node = runtime_.activeNode(number, token.token);
                if (!node || !node->extension || !runtime_.accepts(QuestObjectiveSignal{number, node->id, token.activation, true}) ||
                    std::any_of(pending_.begin(), pending_.end(), [&](const auto& signal) {
                        return signal.instance == number && signal.activation == token.activation; })) return;
                waiting.emplace_back(quest, node);
                static_cast<QuestToken&>(waiting.back().first) = token;
            };
            add(instance);
            for (const auto& branch : instance.branches) add(branch.second);
        }
        for (const auto& [instance, node] : waiting) {
            const auto id = instance.id;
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
        if (!runtime_.step(signals, error, reader, typeLookup, seconds)) return false;
    } else if (enabled_ && !runtime_.step(pending_, error, reader, typeLookup, seconds)) return false;
    pending_.clear();
    if (observation) observer_ = std::move(*observation);
    factChanges_.swap(changes);
    worldTick_ = nextTick;
    error.clear();
    return true;
}

} // namespace fuhgame::runtime

