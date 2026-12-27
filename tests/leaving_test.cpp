// How bodies vanish: every way starts where the body lies, without a jump, and ends out of sight.
#include <fuhgame/runtime/leaving.hpp>

#include <cmath>
#include <iostream>

int main() {
    using namespace fuhgame::runtime;
    int failures = 0;
    const auto check = [&](bool ok, const char* what, int way) { if (!ok) { std::cerr << "FAILED: " << what << " (" << way << ")\n"; ++failures; } };
    for (const auto way : {Leave::Way::Sink, Leave::Way::Shrink, Leave::Way::Balloon, Leave::Way::Rocket, Leave::Way::Pancake}) {
        const auto first = leavePose(way, 0.f), last = leavePose(way, 1.f);
        check(std::abs(first.move.y) < 0.1f && std::abs(first.scale.y - 1.f) < 1e-3f && std::abs(first.turn) < 1e-3f && std::abs(first.tilt) < 1e-3f, "starts as it lies", int(way));
        const bool gone = last.scale.y < 0.01f || last.move.y < -1.f || last.move.y > 3.f;
        check(gone, "ends small, below or above the ground", int(way));
        auto before = first;
        bool smooth = true;
        for (int i = 1; i <= 200; ++i) {
            const auto now = leavePose(way, float(i) / 200.f);
            smooth = smooth && std::abs(now.move.y - before.move.y) < 0.3f && std::abs(now.scale.y - before.scale.y) < 0.1f && now.scale.y >= 0.f;
            before = now;
        }
        check(smooth, "moves smoothly", int(way));
    }
    check(leavePose(Leave::Way::Vanish, 0.5f).scale.x == 1.f, "nothing happens by default", 0);
    if (failures == 0) std::cout << "leaving: ok\n";
    return failures == 0 ? 0 : 1;
}
