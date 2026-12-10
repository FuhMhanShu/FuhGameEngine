#include <fuhgame/entity/system_schedule.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::entity {

bool SystemSchedule::add(SystemInfo info, Callback callback) {
    if (running_ || info.name.empty() || !callback) return false;
    for (const auto& record : records_) if (record.info.name == info.name) return false;
    for (std::size_t i = 0; i < info.access.size(); ++i)
        for (std::size_t j = 0; j < i; ++j)
            if (info.access[i].type == info.access[j].type) return false;
    // upper_bound inserts after equal orders without reordering earlier systems.
    const auto position = std::upper_bound(records_.begin(), records_.end(), info,
        [](const SystemInfo& incoming, const Record& existing) {
            if (incoming.phase != existing.info.phase) return incoming.phase < existing.info.phase;
            return incoming.order < existing.info.order;
        });
    records_.insert(position, {std::move(info), std::move(callback)});
    return true;
}

bool SystemSchedule::remove(std::string_view name) {
    if (running_) return false;
    const auto position = std::find_if(records_.begin(), records_.end(), [&](const Record& record) {
        return record.info.name == name;
    });
    if (position == records_.end()) return false;
    records_.erase(position);
    return true;
}

std::size_t SystemSchedule::run(Phase phase, Registry& registry, const SystemStep& step) {
    if (running_ || !std::isfinite(step.seconds) || step.seconds < 0.0 ||
        !std::isfinite(step.interpolation) || step.interpolation < 0.0 || step.interpolation > 1.0) return 0;
    struct Guard {
        bool& running;
        explicit Guard(bool& flag) : running(flag) { running = true; }
        ~Guard() { running = false; }
    } guard(running_);
    std::size_t count = 0;
    for (const auto& record : records_) {
        if (record.info.phase != phase) continue;
        record.callback(registry, step);
        ++count;
    }
    return count;
}

std::vector<SystemInfo> SystemSchedule::describe() const {
    std::vector<SystemInfo> result;
    result.reserve(records_.size());
    for (const auto& record : records_) result.push_back(record.info);
    return result;
}

} // namespace fuhgame::entity
