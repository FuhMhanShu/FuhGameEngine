#pragma once

#include <fuhgame/audio/world_soundscape.hpp>

#include <cstdint>
#include <vector>

namespace fuhglgraphics::weather { class WeatherSystem; }
namespace fuhglgraphics::render { struct FireSource; }
namespace fuhglgraphics::water { struct Waterfall; struct River; }

namespace fuhgame::audio {

/// Adapters from the FuhGlGraphics world to the soundscape inputs (AUD-5). The soundscape itself
/// knows nothing about the graphics library, so these are the only place that does.

/// Rain, wind, storm, the flash envelope and the night factor of the weather state.
WeatherAudioInput weatherAudioFrom(const fuhglgraphics::weather::WeatherSystem& weather, float biomeLife = 1.0f);

/// A fire's loudness grows with its flame volume (radius x height) and intensity; an invisible heat
/// source (`visible == false`) makes no noise.
FireEmitter fireEmitterFrom(std::uint32_t id, const fuhglgraphics::render::FireSource& fire);

/// Burning cells of the world simulation (`WorldSimulation::fireSources()`). The id of a fire comes from its
/// position on a 4 m grid, so a fire keeps its voice while the list reorders itself every step.
std::vector<FireEmitter> fireEmittersFrom(const std::vector<fuhglgraphics::render::FireSource>& fires);

/// A waterfall roars at its pool; loudness and reach follow its power rho g Q h (`dischargeM3s` is Q at
/// the lip, `River::path[fall.pathIndex].discharge`). Computed here, so it works with every FuhGlGraphics revision.
WaterEmitter waterfallEmitterFrom(std::uint32_t id, const fuhglgraphics::water::Waterfall& fall, float dischargeM3s);

/// All waterfalls of a river plus a murmur emitter every `spacingMeters` along its course (louder in
/// rapids and fast water). Ids are `idBase + index`; only the nearest few get a voice.
std::vector<WaterEmitter> riverEmittersFrom(const fuhglgraphics::water::River& river, std::uint32_t idBase = 0,
                                            float spacingMeters = 25.0f);

} // namespace fuhgame::audio
