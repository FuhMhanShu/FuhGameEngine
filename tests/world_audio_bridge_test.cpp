// AUD-5: adapters from the FuhGlGraphics world (weather, fire, rivers) to the soundscape inputs.
#include <fuhgame/audio/world_audio_bridge.hpp>

#include <fuhglgraphics/render/fire.hpp>
#include <fuhglgraphics/water/river.hpp>
#include <fuhglgraphics/weather/weather.hpp>

#include <cmath>
#include <cstdio>

using namespace fuhgame::audio;
namespace fgw = fuhglgraphics::weather;
namespace fgr = fuhglgraphics::render;
namespace fgwater = fuhglgraphics::water;

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++failures; \
    } \
} while (0)

static void testWeather() {
    fgw::WeatherSystem clear(7);
    clear.setTarget(fgw::WeatherType::Clear, 0.0f);
    clear.setTimeOfDay(12.0f);
    clear.update(0.1f);
    const WeatherAudioInput dry = weatherAudioFrom(clear);
    CHECK(dry.rain < 0.01f);
    CHECK(dry.nightFactor < 0.1f);
    CHECK(dry.biomeLife == 1.0f);

    fgw::WeatherSystem storm(7);
    storm.setTarget(fgw::WeatherType::Thunderstorm, 0.0f);
    storm.setTimeOfDay(1.0f);
    storm.update(0.1f);
    const WeatherAudioInput wet = weatherAudioFrom(storm, 0.4f);
    CHECK(wet.rain > 0.5f);
    CHECK(wet.storm > 0.5f);
    CHECK(wet.windSpeed > dry.windSpeed);
    CHECK(wet.nightFactor > 0.9f);
    CHECK(std::fabs(wet.biomeLife - 0.4f) < 1e-6f);
    CHECK(weatherAudioFrom(storm, 7.0f).biomeLife == 1.0f); // clamped
}

static void testFire() {
    fgr::FireSource camp; // default: radius 0.35, height 1.1
    camp.position = {3.0f, 1.0f, -2.0f};
    const FireEmitter e = fireEmitterFrom(5, camp);
    CHECK(e.id == 5);
    CHECK(e.position.x == 3.0f && e.position.y == 1.0f && e.position.z == -2.0f);
    CHECK(e.loudness > 0.3f && e.loudness < 0.8f);

    fgr::FireSource bonfire = camp;
    bonfire.radius = 1.2f;
    bonfire.height = 3.0f;
    CHECK(fireEmitterFrom(1, bonfire).loudness > e.loudness);
    fgr::FireSource embers = camp;
    embers.radius = 0.2f;
    embers.height = 0.3f;
    CHECK(fireEmitterFrom(1, embers).loudness < e.loudness);
    fgr::FireSource haze = camp;
    haze.visible = false; // heat source only: no noise
    CHECK(fireEmitterFrom(1, haze).loudness == 0.0f);

    // Burning cells: an id per 4 m grid square, stable while the list reorders itself.
    fgr::FireSource a = camp, b = camp;
    a.position = {10.5f, 0, 10.5f};
    b.position = {40.5f, 0, 10.5f};
    const auto first = fireEmittersFrom({a, b});
    const auto swapped = fireEmittersFrom({b, a});
    CHECK(first.size() == 2 && first[0].id != first[1].id);
    CHECK(first[0].id == swapped[1].id && first[1].id == swapped[0].id);
}

static void testRiver() {
    fgwater::River river;
    for (int i = 0; i < 40; ++i) {
        fgwater::RiverPoint pt;
        pt.discharge = 5.1f; // m^3/s
        pt.pos = {static_cast<float>(i) * 1.5f, 0.0f, 0.0f};
        pt.distance = static_cast<float>(i) * 1.5f;
        pt.speed = 1.0f;
        pt.foam = i > 20 ? 1.0f : 0.0f;
        pt.width = 4.0f;
        river.path.push_back(pt);
    }
    fgwater::Waterfall fall;
    fall.base = {30.0f, -5.0f, 0.0f};
    fall.height = 10.0f;    // 9810 * 5.1 m^3/s * 10 m = about 500 kW
    fall.pathIndex = 20;
    river.falls.push_back(fall);

    const auto emitters = riverEmittersFrom(river, 100, 25.0f);
    CHECK(emitters.size() == 1 + 3); // the fall + samples at 0, 25 and 50 m
    CHECK(emitters[0].id == 100);
    CHECK(emitters[0].loudness > 0.8f);                    // 500 kW is a big fall
    CHECK(emitters[0].maxDistance > emitters[1].maxDistance);
    CHECK(emitters[0].position.y == -5.0f);
    CHECK(emitters[1].loudness < 0.3f);                    // calm reach
    CHECK(emitters[3].loudness > emitters[1].loudness);    // rapids are louder
    for (const auto& e : emitters) CHECK(e.minDistance < e.maxDistance);

    fgwater::Waterfall trickle;
    trickle.height = 2.0f;
    CHECK(waterfallEmitterFrom(0, trickle, 0.01f).loudness == 0.0f);        // 200 W: a trickle
    CHECK(waterfallEmitterFrom(0, trickle, 30.0f).loudness > 0.5f);        // a flood over a small step
    CHECK(waterfallEmitterFrom(0, trickle, -1.0f).loudness == 0.0f);       // bad input stays silent
}

int main() {
    testWeather();
    testFire();
    testRiver();
    if (failures == 0) std::printf("All world audio bridge tests passed.\n");
    return failures == 0 ? 0 : 1;
}
