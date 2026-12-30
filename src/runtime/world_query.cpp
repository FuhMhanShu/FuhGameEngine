#include <fuhgame/runtime/world_query.hpp>
#include "../project/document_validation.hpp"

namespace fuhgame::runtime {
namespace {
bool providerMissing(FactStatus status) noexcept {
    switch (status) {
    case FactStatus::Unknown: case FactStatus::Unloaded: case FactStatus::Destroyed:
    case FactStatus::Unavailable: case FactStatus::ProviderError: return true;
    default: return false;
    }
}
} // namespace

bool WorldQueries::add(FactDescriptor descriptor, FactReader reader, std::string& error) {
    if (!project::validFactDescriptor(descriptor) || !reader)
        return project::detail::fail(error, "Invalid world query descriptor or reader");
    const Key key{descriptor.nameSpace, descriptor.query, descriptor.scope};
    if (entries_.count(key)) return project::detail::fail(error, "Duplicate world query descriptor");
    if (entries_.size() >= maxProviders) return project::detail::fail(error, "World query provider limit");
    entries_.emplace(key, Entry{std::move(descriptor), std::move(reader)});
    error.clear();
    return true;
}

const FactDescriptor* WorldQueries::describe(const FactAddress& address) const {
    if (!validFactAddress(address)) return nullptr;
    const auto found = entries_.find({address.nameSpace, address.query, address.scope.kind});
    return found == entries_.end() ? nullptr : &found->second.descriptor;
}

std::vector<FactDescriptor> WorldQueries::descriptors() const {
    std::vector<FactDescriptor> result;
    result.reserve(entries_.size());
    for (const auto& entry : entries_) result.push_back(entry.second.descriptor);
    return result;
}

FactResult WorldQueries::read(const FactAddress& address) const {
    if (!validFactAddress(address)) return FactResult::missing(FactStatus::InvalidAddress);
    const auto found = entries_.find({address.nameSpace, address.query, address.scope.kind});
    if (found == entries_.end()) return FactResult::missing();
    try {
        auto result = found->second.reader(address);
        if (result.status == FactStatus::Value) {
            const auto type = found->second.descriptor.type;
            if ((type == project::QuestValueKind::AssetId && !assets_) ||
                !project::validQuestValue(result.value, type, assets_ ? &*assets_ : nullptr))
                return FactResult::missing(FactStatus::ProviderError);
            return result;
        }
        // Providers may report non-value states but cannot attach stale data or
        // masquerade as an address-validation failure of the facade.
        if (providerMissing(result.status) && result.value.isNull()) return result;
    } catch (...) {
        // Trusted native callbacks may fail; conditions must never misread that
        // as a valid fact or propagate an exception into the fixed tick.
    }
    return FactResult::missing(FactStatus::ProviderError);
}

} // namespace fuhgame::runtime
