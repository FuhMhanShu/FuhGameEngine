#pragma once

/// @file npc_spawn_identity.hpp
/// @brief Bounded, run-local NPC incarnation IDs independent of names and slots.
///
/// One clock is owned by a game run, not by a level. Each materialization
/// borrows a new epoch; successful spawns consume consecutive serials. The
/// issued range is sufficient to recognize removed NPCs without tombstone
/// storage. A different epoch never resolves to a new incarnation.

#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>

namespace fuhgame::runtime {

class NpcSpawnEpochs {
public:
    /// Zero means exhaustion; never wrap or recycle an epoch.
    std::uint64_t next() noexcept {
        if (last_ == std::numeric_limits<std::uint64_t>::max()) return 0;
        return ++last_;
    }
private:
    std::uint64_t last_ = 0;
};

class NpcSpawnIdentity {
public:
    bool begin(NpcSpawnEpochs& epochs) noexcept {
        epoch_ = epochs.next();
        last_ = 0;
        return epoch_ != 0;
    }
    void clear() noexcept { epoch_ = last_ = 0; }
    bool canIssue() const noexcept {
        return epoch_ != 0 && last_ != std::numeric_limits<std::uint64_t>::max();
    }
    /// Call only after all gameplay validation succeeds.
    std::uint64_t issue() noexcept { return canIssue() ? ++last_ : 0; }
    std::string id(std::uint64_t serial) const {
        if (!epoch_ || !serial || serial > last_) return {};
        return std::to_string(epoch_) + "-" + std::to_string(serial);
    }
    /// Return zero for malformed, unissued or foreign-epoch IDs. Decimal
    /// strings preserve exact 64-bit values across JSON/JavaScript.
    std::uint64_t serial(std::string_view identity) const noexcept {
        const auto split = identity.find('-');
        if (split == std::string_view::npos) return 0;
        const auto epoch = parse(identity.substr(0, split));
        const auto number = parse(identity.substr(split + 1));
        return epoch && epoch == epoch_ && number && number <= last_ ? number : 0;
    }
private:
    static std::uint64_t parse(std::string_view digits) noexcept {
        if (digits.empty() || digits.front() == '0') return 0;
        std::uint64_t value = 0;
        const auto result = std::from_chars(digits.data(), digits.data() + digits.size(), value);
        return result.ec == std::errc{} && result.ptr == digits.data() + digits.size() ? value : 0;
    }
    std::uint64_t epoch_ = 0, last_ = 0;
};

} // namespace fuhgame::runtime
