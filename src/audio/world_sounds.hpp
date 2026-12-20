#pragma once

#include <fuhgame/audio/sound_generator.hpp>

#include <vector>

namespace fuhgame::audio::detail {

/// Synthesises the world sounds of AUD-5 (Rain, Wind, Fire, Water, Thunder, Birds, Crickets).
/// `out` receives `frames * params.channels` interleaved samples (unnormalised; the caller applies
/// `GeneratorParams::normalizePeak`). Returns false for any other generator type. Deterministic
/// per `params.seed`; the loop types are periodic so the last sample flows into the first one.
bool synthesizeWorldSound(const GeneratorParams& params, std::vector<float>& out);

} // namespace fuhgame::audio::detail
