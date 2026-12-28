#include "play_weather.hpp"

#include <fuhgame/hud/comfort.hpp>

#include <fuhglgraphics/procedural/terrain_palette.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::host {
using fuhgl::math::Vec3;
using fuhglgraphics::weather::WeatherParams;

namespace {
float smooth(float low, float high, float value) {
    const float t = std::clamp((value - low) / (high - low), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}
float hash(int x, int z) {
    unsigned h = unsigned(x) * 374761393u + unsigned(z) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffu) / 65535.f;
}
float noise(float x, float z) {
    const int ix = int(std::floor(x)), iz = int(std::floor(z));
    const float fx = smooth(0.f, 1.f, x - float(ix)), fz = smooth(0.f, 1.f, z - float(iz));
    const float a = hash(ix, iz) + (hash(ix + 1, iz) - hash(ix, iz)) * fx;
    const float b = hash(ix, iz + 1) + (hash(ix + 1, iz + 1) - hash(ix, iz + 1)) * fx;
    return a + (b - a) * fz;
}
float hills(float x, float z) { return 0.62f * noise(x, z) + 0.27f * noise(x * 2.1f + 7.f, z * 2.1f) + 0.11f * noise(x * 4.7f, z * 4.7f + 3.f); }
} // namespace

PlayWeather::PlayWeather(fuhglgraphics::scene::Node& parent) : node_(parent.createChild("lightning")) {
    system_.setDayLengthSeconds(1e9f); // the module owns the clock
    system_.setLatitudeDeg(50.f);
    system_.setMoonPhase(0.53f); // just past full: rises soon after dusk
    system_.setDayOfYear(285); // autumn: the sun stays low enough to be seen
}

float PlayWeather::hour(const runtime::Daylight& light) {
    if (light.hour >= 0.f) return std::fmod(light.hour, 24.f);
    return light.level >= 0.45f ? 17.f - 3.f * (light.level - 0.45f) / 0.55f : 17.f + 4.f * (0.45f - light.level) / 0.45f;
}

WeatherParams PlayWeather::params(const runtime::Daylight& light) {
    WeatherParams p;
    const float clouds = std::clamp(std::max(light.clouds, light.rain), 0.f, 1.f), storm = std::clamp(light.storm, 0.f, 1.f);
    p.cloudCoverage = 0.78f * clouds; // above that the layer is one even grey without any shape
    p.cloudDensity = 0.35f + 0.45f * clouds + 0.2f * storm;
    // Far less fog than the presets of the library: they would hide the map from a strategy camera.
    p.fogDensity = 0.0002f + 0.0006f * light.rain + 0.0005f * storm;
    p.rainIntensity = light.rain;
    p.stormIntensity = 0.35f * storm; // one lightning in about 8 s; more would only flicker
    p.windSpeed = 3.f + 5.f * light.rain + 5.f * storm;
    p.windDirection = 1.05f;
    p.sunVisibility = 1.f - 0.85f * smooth(0.45f, 1.f, clouds);
    return p;
}

bool PlayWeather::update(float seconds, const runtime::Daylight& light, Vec3 viewer, Vec3 look, float ground) {
    seconds_ += seconds;
    auto p = params(light);
    p.wetness = system_.params().wetness; // dries slowly, update() moves it
    const bool dark = !hud::comfort().flashes; // then nothing strikes for the eyes, only for the ears
    if (dark) p.stormIntensity = 0.f;
    system_.setParams(p);
    system_.setTimeOfDay(hour(light));
    system_.update(seconds);
    if (dark) {
        if (entry_) entry_->mesh = nullptr;
        flashing_ = false;
        if (light.storm <= 0.f || seconds_ < rumble_) return false;
        ++strikes_;
        distance_ = 700.f + 700.f * hash(int(strikes_), 9);
        rumble_ = seconds_ + 7.f + 6.f * hash(int(strikes_), 3);
        return true;
    }
    const bool now = flash() > 0.05f, strike = now && !flashing_;
    flashing_ = now;
    if (strike) {
        ++strikes_;
        const float turn = (hash(int(strikes_), 5) - 0.5f) * 1.1f;
        const Vec3 ahead = normalize(Vec3{look.x * std::cos(turn) - look.z * std::sin(turn), 0.f, look.x * std::sin(turn) + look.z * std::cos(turn)});
        distance_ = 700.f + 700.f * hash(int(strikes_), 9);
        const float height = 650.f;
        bolt_.setMeshData(fuhglgraphics::weather::makeLightningBolt(strikes_, {0.f, -1.f, 0.f}, height));
        node_.translation = {viewer.x + ahead.x * distance_, ground + height, viewer.z + ahead.z * distance_};
        if (!entry_) {
            entry_ = &node_.attach<fuhglgraphics::scene::MeshComponent>().addMesh(&bolt_);
            entry_->castShadow = false;
            entry_->subsurface = 0.03f; // no ink around it
        }
    }
    if (entry_) {
        entry_->mesh = now ? &bolt_ : nullptr;
        entry_->emissive = Vec3{9.f, 10.f, 13.f} * std::min(1.f, 0.3f + flash());
    }
    return strike;
}

namespace {
/// Ground around the map at a point: height, wood (0..1), distance to the map and the nearest point on it.
struct Around { float y, forest, away, cx, cz; };
class Hills {
public:
    explicit Hills(const fuhglgraphics::procedural::GeneratedWorld& world) : world_(world) {
        for (const float h : world.heightmap) mean_ += h;
        mean_ = mean_ / float(world.heightmap.size()) * world.heightScale;
    }
    Around at(float x, float z) const {
        const float halfX = world_.sizeX * 0.5f, halfZ = world_.sizeZ * 0.5f;
        Around a{};
        a.cx = std::clamp(x, -halfX, halfX);
        a.cz = std::clamp(z, -halfZ, halfZ);
        a.away = std::hypot(x - a.cx, z - a.cz);
        const float edge = world_.heightAt(a.cx, a.cz);
        const float hill = mean_ - 25.f + (60.f + 190.f * smooth(200.f, 2600.f, a.away)) * hills(x / 620.f, z / 620.f);
        // On the map: below the real ground, which covers it wherever it is loaded.
        a.y = edge - 1.5f + (hill - edge) * smooth(0.f, 700.f, a.away);
        a.forest = smooth(0.46f, 0.54f, noise(x / 210.f + 31.f, z / 210.f));
        return a;
    }

private:
    const fuhglgraphics::procedural::GeneratedWorld& world_;
    float mean_ = 0.f;
};
} // namespace

std::vector<HorizonTree> horizonTrees(const fuhglgraphics::procedural::GeneratedWorld& world, int count) {
    std::vector<HorizonTree> result;
    if (world.gridW < 2 || world.gridH < 2) return result;
    const Hills around(world);
    constexpr float reach = 1300.f;
    for (int i = 0; i < count * 8 && int(result.size()) < count; ++i) {
        const float x = (hash(i, 11) - 0.5f) * (world.sizeX + 2.f * reach), z = (hash(i, 12) - 0.5f) * (world.sizeZ + 2.f * reach);
        const auto a = around.at(x, z);
        // Denser near the map, where single trees can be told apart.
        if (a.away < 4.f || a.away > reach || a.forest < 0.6f || hash(i, 13) > 1.2f - a.away / reach) continue;
        result.push_back({{x, a.y - 0.3f, z}, hash(i, 14)});
    }
    return result;
}

fuhgl::render::MeshData surroundings(const fuhglgraphics::procedural::GeneratedWorld& world) {
    fuhgl::render::MeshData mesh;
    if (world.gridW < 2 || world.gridH < 2) return mesh;
    const float halfX = world.sizeX * 0.5f, halfZ = world.sizeZ * 0.5f;
    const Hills around(world);
    const auto colorAt = [&](float x, float z) {
        const int i = std::clamp(int((x / world.sizeX + 0.5f) * float(world.gridW - 1)), 0, world.gridW - 1);
        const int j = std::clamp(int((z / world.sizeZ + 0.5f) * float(world.gridH - 1)), 0, world.gridH - 1);
        return fuhglgraphics::procedural::terrainAlbedoAt(world, i, j);
    };
    // One grid over everything: even steps on the map, growing steps outside.
    constexpr int inside = 80, outside = 22;
    constexpr float reach = 3200.f;
    const auto axis = [&](int i, float half) {
        if (i < outside) return -half - reach * std::pow(float(outside - i) / float(outside), 2.2f);
        if (i > outside + inside) return half + reach * std::pow(float(i - outside - inside) / float(outside), 2.2f);
        return -half + 2.f * half * float(i - outside) / float(inside);
    };
    constexpr int side = inside + 2 * outside + 1;
    std::vector<Vec3> points(std::size_t(side * side)), colors(points.size());
    for (int j = 0; j < side; ++j)
        for (int i = 0; i < side; ++i) {
            const float x = axis(i, halfX), z = axis(j, halfZ);
            const auto a = around.at(x, z);
            const Vec3 land = Vec3{0.20f, 0.30f, 0.10f} + (Vec3{0.05f, 0.11f, 0.045f} - Vec3{0.20f, 0.30f, 0.10f}) * a.forest;
            const auto n = std::size_t(j * side + i);
            points[n] = {x, a.y + 9.f * a.forest * smooth(900.f, 1500.f, a.away), z}; // tree tops, where no trees stand
            if (a.away <= 0.f) { // narrow valleys lie deeper than this coarse copy: below the lowest ground of the squares around it
                const float reachX = world.sizeX / float(inside), reachZ = world.sizeZ / float(inside);
                for (int k = 0; k < 81; ++k)
                    points[n].y = std::min(points[n].y, world.heightAt(x + reachX * (float(k % 9) / 4.f - 1.f), z + reachZ * (float(k / 9) / 4.f - 1.f)) - 1.5f);
            }
            colors[n] = colorAt(a.cx, a.cz) + (land - colorAt(a.cx, a.cz)) * smooth(0.f, 160.f, a.away);
        }
    for (int j = 0; j < side; ++j)
        for (int i = 0; i < side; ++i) {
            const auto at = [&](int a, int b) { return points[std::size_t(std::clamp(b, 0, side - 1) * side + std::clamp(a, 0, side - 1))]; };
            const Vec3 normal = normalize(cross(at(i, j + 1) - at(i, j - 1), at(i + 1, j) - at(i - 1, j)));
            const Vec3 p = at(i, j), c = colors[std::size_t(j * side + i)];
            for (const float v : {p.x, p.y, p.z, normal.x, normal.y, normal.z, c.x, c.y, c.z, 0.f, 0.f}) mesh.vertices.push_back(v);
        }
    for (unsigned j = 0; j + 1 < unsigned(side); ++j)
        for (unsigned i = 0; i + 1 < unsigned(side); ++i) {
            const unsigned a = j * unsigned(side) + i, b = a + 1, c = a + unsigned(side), d = c + 1;
            for (const unsigned v : {a, c, b, b, c, d}) mesh.indices.push_back(v);
        }
    return mesh;
}

} // namespace fuhgame::host
