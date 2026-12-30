#include <fuhgame/runtime/world_fact_observer.hpp>
#include "../project/document_validation.hpp"

namespace fuhgame::runtime {
namespace {
using fuhglgraphics::io::Json;

// A FactReader normally delegates to WorldQueries::read. Normalize the small
// scalar snapshot defensively even for SDK adapters: a broken callback must
// not introduce unbounded inactive JSON fields, a NaN, or a stale value.
FactResult readSample(const FactReader& reader, const FactAddress& address) {
    try {
        const auto result = reader(address);
        if (result.status == FactStatus::Value) {
            Json scalar;
            scalar.type = result.value.type;
            switch (scalar.type) {
            case Json::Type::Bool:
                scalar.boolean = result.value.boolean;
                break;
            case Json::Type::Number:
                if (!project::validQuestValue(result.value, project::QuestValueKind::Number))
                    return FactResult::missing(FactStatus::ProviderError);
                scalar.number = result.value.number;
                break;
            case Json::Type::String:
                if (!project::validQuestValue(result.value, project::QuestValueKind::String))
                    return FactResult::missing(FactStatus::ProviderError);
                scalar.str = result.value.str;
                break;
            default:
                return FactResult::missing(FactStatus::ProviderError);
            }
            return FactResult::known(std::move(scalar));
        }
        if (result.value.isNull()) {
            switch (result.status) {
            case FactStatus::Unknown: case FactStatus::Unloaded: case FactStatus::Destroyed:
            case FactStatus::Unavailable: case FactStatus::ProviderError:
                return FactResult::missing(result.status);
            default: break; // an exact dependency has already been validated
            }
        }
    } catch (...) {
        // A provider failure is a diagnostic state, never false or zero.
    }
    return FactResult::missing(FactStatus::ProviderError);
}

bool sameSample(const FactResult& left, const FactResult& right) noexcept {
    if (left.status != right.status) return false;
    if (left.status != FactStatus::Value) return true;
    if (left.value.type != right.value.type) return false;
    switch (left.value.type) {
    case Json::Type::Bool: return left.value.boolean == right.value.boolean;
    case Json::Type::Number: return left.value.number == right.value.number;
    case Json::Type::String: return left.value.str == right.value.str;
    default: return false;
    }
}
} // namespace

bool FactAddressLess::operator()(const FactAddress& left, const FactAddress& right) const noexcept {
    return std::tie(left.nameSpace, left.query, left.scope.kind, left.scope.id,
                    left.scope.level, left.scope.placement, left.scope.owner, left.subject) <
           std::tie(right.nameSpace, right.query, right.scope.kind, right.scope.id,
                    right.scope.level, right.scope.placement, right.scope.owner, right.subject);
}

bool WorldFactObserver::setDependencies(const std::vector<FactAddress>& addresses, std::string& error) {
    if (addresses.size() > maxDependencies)
        return project::detail::fail(error, "World fact dependency limit exceeded");
    Baselines candidate;
    for (const auto& address : addresses) {
        if (!validFactAddress(address))
            return project::detail::fail(error, "Invalid world fact dependency address");
        const auto found = baselines_.find(address);
        if (found == baselines_.end()) candidate.emplace(address, std::nullopt);
        else candidate.emplace(address, found->second);
    }
    baselines_.swap(candidate);
    error.clear();
    return true;
}

bool WorldFactObserver::sample(std::uint64_t tick, const FactReader& reader,
                               std::vector<WorldFactChange>& output, std::string& error) {
    if (!tick || tick <= lastTick_)
        return project::detail::fail(error, "World fact sample tick must increase");
    if (!reader && !baselines_.empty())
        return project::detail::fail(error, "World fact sample requires a reader");
    // Stage both new baselines and changes before publishing. No callbacks
    // are invoked while committing a batch, and no references survive it.
    auto candidate = baselines_;
    std::vector<WorldFactChange> changes;
    changes.reserve(candidate.size());
    for (auto& [address, previous] : candidate) {
        auto current = readSample(reader, address);
        if (previous && !sameSample(*previous, current))
            changes.push_back({tick, address, *previous, current});
        previous = std::move(current);
    }
    baselines_.swap(candidate);
    output.swap(changes);
    lastTick_ = tick;
    error.clear();
    return true;
}

} // namespace fuhgame::runtime
