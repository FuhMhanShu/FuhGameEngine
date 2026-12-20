#include <fuhgame/audio/world_audio_bridge.hpp>

#include <fuhglgraphics/render/fire.hpp>
#include <fuhglgraphics/water/river.hpp>
#include <fuhglgraphics/weather/weather.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::audio {

namespace {
float clamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }
} // namespace

WeatherAudioInput weatherAudioFrom(const fuhglgraphics::weather::WeatherSystem& weather, float biomeLife) {
    const auto& p = weather.params();
    WeatherAudioInput in;
    in.rain = clamp01(p.rainIntensity);
    in.windSpeed = std::max(0.0f, p.windSpeed);
    in.storm = clamp01(p.stormIntensity);
    in.lightningFlash = weather.lightningFlash();
    in.nightFactor = clamp01(weather.nightFactor());
    in.biomeLife = clamp01(biomeLife);
    return in;
}

FireEmitter fireEmitterFrom(std::uint32_t id, const fuhglgraphics::render::FireSource& fire) {
    FireEmitter e;
    e.id = id;
    e.position = {fire.position.x, fire.position.y, fire.position.z};
    if (!fire.visible) {
        e.loudness = 0.0f;
        return e;
    }
    const float volume = std::max(0.0f, fire.radius) * std::max(0.0f, fire.height); // m^2: embers ~0.1, bonfire ~1.2
    e.loudness = clamp01(std::sqrt(volume / 1.2f)) * clamp01(0.5f + 0.5f * fire.intensity);
    return e;
}

std::vector<FireEmitter> fireEmittersFrom(const std::vector<fuhglgraphics::render::FireSource>& fires) {
    std::vector<FireEmitter> out;
    out.reserve(fires.size());
    for (const auto& f : fires) {
        const auto gx = static_cast<std::int32_t>(std::floor(f.position.x / 4.0f));
        const auto gz = static_cast<std::int32_t>(std::floor(f.position.z / 4.0f));
        const std::uint32_t id = static_cast<std::uint32_t>(gx) * 73856093u ^ static_cast<std::uint32_t>(gz) * 19349663u;
        out.push_back(fireEmitterFrom(id, f));
    }
    return out;
}

WaterEmitter waterfallEmitterFrom(std::uint32_t id, const fuhglgraphics::water::Waterfall& fall, float dischargeM3s) {
    WaterEmitter e;
    e.id = id;
    e.position = {fall.base.x, fall.base.y, fall.base.z};
    const float power = 9810.0f * std::max(0.0f, dischargeM3s) * std::max(0.0f, fall.height); // rho g Q h in W
    // 1 kW (a trickle) -> 0, 1 MW (a big fall) -> 1
    e.loudness = clamp01(std::log10(std::max(power, 1.0f) / 1000.0f) / 3.0f);
    e.minDistance = std::max(3.0f, 0.4f * fall.height); // the pool and its spray
    e.maxDistance = 30.0f + 150.0f * e.loudness;
    return e;
}

std::vector<WaterEmitter> riverEmittersFrom(const fuhglgraphics::water::River& river, std::uint32_t idBase,
                                            float spacingMeters) {
    std::vector<WaterEmitter> out;
    std::uint32_t id = idBase;
    for (const auto& fall : river.falls) {
        const float q = fall.pathIndex >= 0 && static_cast<std::size_t>(fall.pathIndex) < river.path.size()
                            ? river.path[static_cast<std::size_t>(fall.pathIndex)].discharge
                            : 0.0f;
        out.push_back(waterfallEmitterFrom(id++, fall, q));
    }

    float sinceLast = spacingMeters; // the first sample gets an emitter
    float prevDistance = 0.0f;
    for (const auto& pt : river.path) {
        sinceLast += std::max(0.0f, pt.distance - prevDistance);
        prevDistance = pt.distance;
        if (sinceLast < spacingMeters || pt.lip) continue;
        sinceLast = 0.0f;
        WaterEmitter e;
        e.id = id++;
        e.position = {pt.pos.x, pt.pos.y, pt.pos.z};
        e.loudness = clamp01(0.12f + 0.35f * pt.foam + 0.04f * pt.speed); // murmur .. rapids
        e.minDistance = std::max(2.0f, 0.5f * pt.width);
        e.maxDistance = 25.0f + 40.0f * e.loudness;
        out.push_back(e);
    }
    return out;
}

} // namespace fuhgame::audio
