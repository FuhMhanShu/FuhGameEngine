#pragma once

#include <fuhgame/audio/world_soundscape.hpp>

#include <cstdint>
#include <vector>

namespace fuhglgraphics::weather { class WeatherSystem; }
namespace fuhglgraphics::render { struct FireSource; }
namespace fuhglgraphics::water { struct Waterfall; struct River; }
namespace fuhglgraphics::procedural { struct GeneratedWorld; struct GeoLakeSurface; }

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

/// Where the terrain meets the standing water of a world (its sea or lake level, `waterLevelWorld`): lapping
/// water along the shore. The shoreline cells are grouped into `clusterMeters` squares, one emitter each, louder
/// where more shoreline falls into it; they stay below the roar of a waterfall. Empty without water. Ids start at `idBase`.
std::vector<WaterEmitter> shoreEmittersFrom(const fuhglgraphics::procedural::GeneratedWorld& world,
                                            std::uint32_t idBase = 0, float clusterMeters = 24.0f,
                                            std::size_t maxEmitters = 2048);

/// Lapping water along the shoreline ring of a geo-import lake, one emitter every `spacingMeters`.
std::vector<WaterEmitter> lakeEmittersFrom(const fuhglgraphics::procedural::GeoLakeSurface& lake,
                                           std::uint32_t idBase = 0, float spacingMeters = 30.0f);

/// Everything that flows or laps in a generated world: the shores of its sea or lakes, its imported lakes and
/// its imported rivers. Ids are unique within one world; the list is meant to be filtered by distance per frame.
std::vector<WaterEmitter> worldWaterEmittersFrom(const fuhglgraphics::procedural::GeneratedWorld& world);

} // namespace fuhgame::audio
