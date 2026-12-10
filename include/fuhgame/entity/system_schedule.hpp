#pragma once

#include <fuhgame/entity/registry.hpp>
#include <functional>
#include <string>
#include <string_view>

namespace fuhgame::entity {

enum class Phase { Fixed, Variable, RenderSync };
enum class AccessMode { Read, Write }; // Write includes read access.

/// Declarative access for future dependency scheduling/debug tools. The
/// current scheduler is deliberately serial; declarations are not runtime locks.
struct ComponentAccess {
    std::type_index type;
    AccessMode mode;
    template<class T> static ComponentAccess read() { return {typeid(T), AccessMode::Read}; }
    template<class T> static ComponentAccess write() { return {typeid(T), AccessMode::Write}; }
};

struct SystemInfo {
    std::string name;
    Phase phase = Phase::Fixed;
    int order = 0;
    std::vector<ComponentAccess> access;
};

struct SystemStep {
    double seconds = 0.0;       ///< fixed tick or variable frame delta
    double interpolation = 0.0; ///< remaining fixed tick fraction at render sync
};

/// Deterministic phase scheduler: lower order runs first, ties retain insertion
/// order. The caller chooses when each phase runs (e.g. Application's fixed tick).
/// Structural registry edits between queries are legal; editing the schedule or
/// entering it recursively during dispatch is rejected.
class SystemSchedule {
public:
    SystemSchedule() = default;
    SystemSchedule(const SystemSchedule&) = delete;
    SystemSchedule& operator=(const SystemSchedule&) = delete;
    using Callback = std::function<void(Registry&, const SystemStep&)>;
    bool add(SystemInfo info, Callback callback);
    bool remove(std::string_view name);
    std::size_t run(Phase phase, Registry& registry, const SystemStep& step);
    /// A snapshot in execution order for documentation, tooling and debug UI.
    std::vector<SystemInfo> describe() const;

private:
    struct Record { SystemInfo info; Callback callback; };
    std::vector<Record> records_;
    bool running_ = false;
};

} // namespace fuhgame::entity
