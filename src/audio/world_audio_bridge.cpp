#include <fuhgame/audio/world_audio_bridge.hpp>

#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhglgraphics/render/fire.hpp>
#include <fuhglgraphics/water/river.hpp>
#include <fuhglgraphics/weather/weather.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <utility>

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

std::vector<WaterEmitter> shoreEmittersFrom(const fuhglgraphics::procedural::GeneratedWorld& world,
                                            std::uint32_t idBase, float clusterMeters, std::size_t maxEmitters) {
    std::vector<WaterEmitter> out;
    const int w = world.gridW, h = world.gridH;
    if (world.waterLevelWorld <= 0.0f || w < 2 || h < 2 || world.sizeX <= 0.0f || world.sizeZ <= 0.0f ||
        world.heightmap.size() < static_cast<std::size_t>(w) * static_cast<std::size_t>(h) || maxEmitters == 0)
        return out;
    const float level = world.waterLevelWorld;
    const float cellX = world.sizeX / static_cast<float>(w - 1), cellZ = world.sizeZ / static_cast<float>(h - 1);
    const float cluster = std::max(clusterMeters, 2.0f * std::max(cellX, cellZ)); // at least a few samples per group
    auto height = [&](int x, int z) {
        return world.heightmap[static_cast<std::size_t>(x) + static_cast<std::size_t>(w) * static_cast<std::size_t>(z)] *
               world.heightScale;
    };

    struct Group { double x = 0, z = 0; int count = 0; };
    std::map<std::pair<int, int>, Group> groups; // ordered: the emitter order (and so the ids) is deterministic
    for (int z = 0; z < h; ++z)
        for (int x = 0; x < w; ++x) {
            if (height(x, z) >= level) continue; // land
            const bool shore = (x > 0 && height(x - 1, z) >= level) || (x + 1 < w && height(x + 1, z) >= level) ||
                               (z > 0 && height(x, z - 1) >= level) || (z + 1 < h && height(x, z + 1) >= level);
            if (!shore) continue; // open water: no waves to hear from here
            const float wx = (static_cast<float>(x) / static_cast<float>(w - 1) - 0.5f) * world.sizeX;
            const float wz = (static_cast<float>(z) / static_cast<float>(h - 1) - 0.5f) * world.sizeZ;
            auto& g = groups[{static_cast<int>(std::floor(wx / cluster)), static_cast<int>(std::floor(wz / cluster))}];
            g.x += wx; g.z += wz; ++g.count;
        }
    out.reserve(std::min(groups.size(), maxEmitters));
    std::uint32_t id = idBase;
    for (const auto& entry : groups) {
        if (out.size() >= maxEmitters) break;
        const Group& g = entry.second;
        WaterEmitter e;
        e.id = id++;
        e.position = {static_cast<float>(g.x / g.count), level, static_cast<float>(g.z / g.count)};
        // Lapping, never a roar: 0.2 for a lone shore sample up to 0.5 along a long beach.
        const float shoreMeters = static_cast<float>(g.count) * std::max(cellX, cellZ);
        e.loudness = std::min(0.5f, 0.2f + 0.3f * clamp01(shoreMeters / (2.0f * cluster)));
        e.minDistance = 4.0f;
        e.maxDistance = 35.0f + 40.0f * e.loudness;
        out.push_back(e);
    }
    return out;
}

std::vector<WaterEmitter> lakeEmittersFrom(const fuhglgraphics::procedural::GeoLakeSurface& lake,
                                           std::uint32_t idBase, float spacingMeters) {
    std::vector<WaterEmitter> out;
    if (lake.ring.size() < 2) return out;
    const float spacing = std::max(spacingMeters, 1.0f);
    std::uint32_t id = idBase;
    float next = 0.0f; // distance along the ring of the next emitter: the first ring point gets one
    float walked = 0.0f;
    for (std::size_t i = 0; i < lake.ring.size(); ++i) {
        const auto& a = lake.ring[i];
        const auto& b = lake.ring[(i + 1) % lake.ring.size()];
        const float length = std::hypot(b.x - a.x, b.y - a.y);
        while (next < walked + length && out.size() < 4096) {
            const float t = length > 0.0f ? (next - walked) / length : 0.0f;
            WaterEmitter e;
            e.id = id++;
            e.position = {a.x + (b.x - a.x) * t, lake.level, a.y + (b.y - a.y) * t}; // Vec2 is world XZ
            e.loudness = 0.25f;
            e.minDistance = 4.0f;
            e.maxDistance = 45.0f;
            out.push_back(e);
            next += spacing;
        }
        walked += length;
    }
    return out;
}

std::vector<WaterEmitter> worldWaterEmittersFrom(const fuhglgraphics::procedural::GeneratedWorld& world) {
    // Id ranges per kind keep them unique: shores 0.., lakes 2^24 + 2^12 * lake, rivers 2^28 + 2^16 * river.
    std::vector<WaterEmitter> out = shoreEmittersFrom(world, 0);
    for (std::size_t i = 0; i < world.geoLakes.size(); ++i) {
        auto lake = lakeEmittersFrom(world.geoLakes[i], (1u << 24) + (static_cast<std::uint32_t>(i) << 12));
        out.insert(out.end(), lake.begin(), lake.end());
    }
    for (std::size_t i = 0; i < world.geoRivers.size(); ++i) {
        auto river = riverEmittersFrom(world.geoRivers[i], (1u << 28) + (static_cast<std::uint32_t>(i) << 16));
        out.insert(out.end(), river.begin(), river.end());
    }
    return out;
}

} // namespace fuhgame::audio
