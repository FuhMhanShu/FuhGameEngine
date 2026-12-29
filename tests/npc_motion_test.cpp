// CPU-only tests and timing of pre-baked clip selection, not GPU rendering.
#include <fuhgame/runtime/npc_motion.hpp>

#include <array>
#include <chrono>
#include <iostream>
#include <limits>
#include <vector>

using namespace fuhgame::runtime;

namespace {
bool named(const NpcMotionSample& sample, const char* name) {
    return sample.variant && *sample.variant == name;
}

NpcMotionProfile profile() {
    return {2.f, .2f, {"a0", "a1", "a2", "a3"}, {"r0", "r1", "r2"},
            {"dw0", "dw1", "dw2", "dw3"}, {"da0", "da1", "da2"}};
}

// Same scripted inputs, same single-frame lookup. The baseline uses the
// existing walk/attack phase; candidate also selects the optional clip.
double timed(bool transitions, const NpcMotionProfile& settings, std::size_t& checksum) {
    constexpr std::size_t crowd = 200, ticks = 6000;
    std::array<NpcMotionState, crowd> states{};
    std::array<float, crowd> walked{};
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t tick = 0; tick < ticks; ++tick) {
        for (std::size_t i = 0; i < crowd; ++i) {
            const auto time = (tick + i * 7) % 120;
            const bool attack = time >= 80;
            const float attackPhase = attack ? float(time - 80) / 40.f : 0.f;
            if (!attack) walked[i] += .025f;
            float phase = attack ? attackPhase : walked[i] / settings.walkStride;
            phase -= std::floor(phase);
            if (transitions) {
                const auto sample = states[i].advance(settings, attack, attackPhase, walked[i], 1.f / 60.f);
                if (sample.restartWalk) walked[i] = 0.f;
                phase = sample.phase;
                checksum += sample.variant != nullptr;
                if (time == 70 && (tick + i) % 13 == 0) {
                    checksum += states[i].deathVariant(settings) != nullptr;
                    states[i].reset();
                }
            }
            checksum += std::min<std::size_t>(15, std::size_t(phase * 16));
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    return std::chrono::duration<double, std::micro>(elapsed).count() / ticks;
}
}

int main() {
#define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << '\n'; return 1; } } while (false)
    const auto settings = profile();
    NpcMotionState state;
    CHECK(settings.valid());
    CHECK(state.advance(settings, false, 0, 1.02f, .01f).clip == NpcMotionClip::Walk);
    CHECK(*state.deathVariant(settings) == "dw2");
    auto sample = state.advance(settings, true, 0, 1.02f, .01f);
    CHECK(named(sample, "a2") && sample.phase == 0.f && state.attacking());
    sample = state.advance(settings, true, .68f / .95f, 1.02f, .01f);
    CHECK(named(sample, "a2") && sample.phase == .68f / .95f);
    CHECK(*state.deathVariant(settings) == "da1");
    // A looping attack returns to its standard clip on the second round.
    CHECK(!state.advance(settings, true, .1f, 1.02f, .01f).variant);
    CHECK(!state.advance(settings, true, .99f, 1.02f, .01f).variant);
    sample = state.advance(settings, false, 0, 1.05f, .01f);
    CHECK(sample.clip == NpcMotionClip::Recovery && named(sample, "r2") && sample.phase == 0.f);
    CHECK(state.deathVariant(settings) == nullptr); // no unrelated death pose
    sample = state.advance(settings, false, 0, 1.1f, .1f);
    CHECK(named(sample, "r2") && std::abs(sample.phase - .5f) < .001f);
    CHECK(state.advance(settings, false, 0, 1.1f, 0).phase == sample.phase);
    sample = state.advance(settings, false, 0, 1.2f, .1f);
    CHECK(sample.clip == NpcMotionClip::Walk && sample.restartWalk && sample.phase == 0.f);
    CHECK(*state.deathVariant(settings) == "dw0");
    // Walk phase wraps at the seam.
    state.advance(settings, false, 0, 1.98f, .01f);
    CHECK(*state.deathVariant(settings) == "dw0");
    CHECK(named(state.advance(settings, true, 0, 1.98f, .01f), "a0"));
    state.advance(settings, true, .5f, 1.98f, .01f);
    CHECK(named(state.advance(settings, false, 0, 2.f, .01f), "r1"));
    // A new hit cancels recovery immediately; never delay gameplay.
    sample = state.advance(settings, true, .03f, 2.f, .01f);
    CHECK(sample.clip == NpcMotionClip::Attack && !sample.variant && sample.phase == .03f);
    state.reset();
    CHECK(!state.attacking() && *state.deathVariant(settings) == "dw0");
    NpcMotionProfile empty;
    CHECK(!empty.valid());
    sample = state.advance(empty, false, 0, std::numeric_limits<float>::infinity(), -.1f);
    CHECK(!sample.variant && sample.phase == 0.f && !state.deathVariant(empty));
    sample = state.advance(empty, true, std::numeric_limits<float>::quiet_NaN(), 0, 0);
    CHECK(!sample.variant && sample.phase == 0.f);
    CHECK(state.advance(empty, false, 0, 0, 0).clip == NpcMotionClip::Walk);
    auto incomplete = settings;
    incomplete.attacksFromWalk[0].clear();
    incomplete.recoverySeconds = 0;
    state.reset();
    CHECK(!state.advance(incomplete, true, 0, 0, 0).variant);
    CHECK(state.advance(incomplete, false, 0, 0, .1f).clip == NpcMotionClip::Walk);
    std::cout << "NPC motion: transition, fallback, timing, interruption and slot reset OK\n";

    std::size_t checksum = 0;
    std::vector<double> baseline, candidate;
    for (int repeat = 0; repeat < 7; ++repeat) {
        baseline.push_back(timed(false, settings, checksum));
        candidate.push_back(timed(true, settings, checksum));
    }
    std::sort(baseline.begin(), baseline.end());
    std::sort(candidate.begin(), candidate.end());
    std::cout << "200 NPCs, CPU clip selection median of 7 x 6000 ticks: baseline "
              << baseline[3] << " us/tick, transitions " << candidate[3] << " us/tick; checksum " << checksum << '\n';
    return 0;
}
