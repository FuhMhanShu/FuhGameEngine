#include <fuhgame/entity/system_schedule.hpp>
#include <iostream>

using namespace fuhgame::entity;

int main() {
    Registry registry;
    SystemSchedule schedule;
    struct Counter { int value; };
    const auto entity = registry.create();
    registry.emplace<Counter>(entity, Counter{0});
    std::string sequence;
    bool rejectedReentry = false;
    if (!schedule.add({"physics", Phase::Fixed, 10, {ComponentAccess::write<Counter>()}},
        [&](Registry& state, const SystemStep& step) {
            sequence += 'P';
            state.get<Counter>(entity)->value *= 2;
            rejectedReentry = !schedule.remove("physics") && schedule.run(Phase::Fixed, state, step) == 0;
        })) return 1;
    if (!schedule.add({"input", Phase::Fixed, 0, {ComponentAccess::write<Counter>()}},
        [&](Registry& state, const SystemStep&) { sequence += 'I'; state.get<Counter>(entity)->value = 3; })) return 1;
    if (!schedule.add({"later", Phase::Fixed, 10, {ComponentAccess::read<Counter>()}},
        [&](Registry&, const SystemStep&) { sequence += 'L'; })) return 1;
    if (!schedule.add({"render", Phase::RenderSync, 0, {}},
        [&](Registry&, const SystemStep& step) { sequence += step.interpolation == 0.5 ? 'R' : '?'; })) return 1;
    if (schedule.add({"input", Phase::Variable, 0, {}}, [](Registry&, const SystemStep&) {}) ||
        schedule.add({"invalid", Phase::Fixed, 0, {ComponentAccess::read<Counter>(), ComponentAccess::write<Counter>()}},
                     [](Registry&, const SystemStep&) {})) return 1;
    const auto description = schedule.describe();
    if (description.size() != 4 || description.front().name != "input" || description[1].name != "physics" ||
        description[2].name != "later" || description.back().phase != Phase::RenderSync) return 1;
    if (schedule.run(Phase::Fixed, registry, {-1, 0}) != 0 ||
        schedule.run(Phase::Fixed, registry, {1.0 / 60, 0}) != 3 || !rejectedReentry ||
        schedule.run(Phase::Variable, registry, {}) != 0 ||
        schedule.run(Phase::RenderSync, registry, {0, 0.5}) != 1 || sequence != "IPLR" ||
        registry.get<Counter>(entity)->value != 6) {
        std::cerr << "Unexpected execution order/state: " << sequence << '\n';
        return 1;
    }
    if (!schedule.remove("later") || schedule.remove("later") || schedule.describe().size() != 3) return 1;
}
