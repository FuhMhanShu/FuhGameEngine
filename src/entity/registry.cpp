#include <fuhgame/entity/registry.hpp>

namespace fuhgame::entity {

Entity Registry::create() {
    if (!canEditStructure()) return {};
    std::uint32_t index = firstFree_;
    if (index == Entity::invalidIndex) {
        if (slots_.size() >= Entity::invalidIndex) return {};
        index = static_cast<std::uint32_t>(slots_.size());
        slots_.emplace_back();
    } else {
        firstFree_ = slots_[index].nextFree;
    }
    auto& slot = slots_[index];
    slot.alive = true;
    slot.nextFree = Entity::invalidIndex;
    ++liveCount_;
    return {index, slot.generation};
}

bool Registry::alive(Entity entity) const noexcept {
    return entity.index < slots_.size() && slots_[entity.index].alive &&
           slots_[entity.index].generation == entity.generation;
}

bool Registry::destroy(Entity entity) noexcept {
    if (!canEditStructure() || !alive(entity)) return false;
    const IterationGuard guard(*this);
    for (auto& entry : pools_) entry.second->erase(entity);
    auto& slot = slots_[entity.index];
    slot.alive = false;
    --liveCount_;
    // Retire at generation exhaustion rather than allow an old handle to alias.
    if (slot.generation != std::numeric_limits<std::uint32_t>::max()) {
        ++slot.generation;
        slot.nextFree = firstFree_;
        firstFree_ = entity.index;
    }
    return true;
}

} // namespace fuhgame::entity
