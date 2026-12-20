// Level ambience (weather, time of day, wind) and the weather sounds of a play run (AUD-5).
#include <fuhgame/audio/device.hpp>
#include <fuhgame/project/level.hpp>
#include <fuhgame/project/manifest.hpp>
#include <fuhgame/runtime/play_audio.hpp>
#include <fuhgame/runtime/play_objects.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

using namespace fuhgame;
namespace math = fuhgl::math;

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

static project::Manifest makeManifest() {
    project::Manifest manifest;
    manifest.projectId = "ambience-test";
    manifest.name = "Ambience test";
    manifest.engineVersion = "0.1.0";
    manifest.startLevel = "levels/start.json";
    return manifest;
}

static project::LevelDocument makeLevel() {
    project::LevelDocument level;
    level.id = "start";
    return level;
}

static void testLevelDocument() {
    const auto manifest = makeManifest();
    std::string error, encoded;

    // No ambience: nothing is written, nothing comes back.
    auto level = makeLevel();
    CHECK(project::encodeLevel(level, manifest, encoded, error));
    CHECK(encoded.find("ambience") == std::string::npos);
    project::LevelDocument loaded;
    CHECK(project::decodeLevel(encoded, manifest, loaded, error));
    CHECK(!loaded.ambience);

    // With ambience: a byte-stable round trip.
    level.ambience = project::LevelAmbience{"storm", 22.5, 0.8};
    CHECK(project::encodeLevel(level, manifest, encoded, error));
    CHECK(encoded.find("\"ambience\"") != std::string::npos);
    project::LevelDocument reopened;
    CHECK(project::decodeLevel(encoded, manifest, reopened, error));
    CHECK(reopened.ambience && *reopened.ambience == *level.ambience);
    std::string again;
    CHECK(project::encodeLevel(reopened, manifest, again, error) && again == encoded);

    // Invalid values are refused on save and on load.
    for (const auto& bad : {project::LevelAmbience{"hail", 12, 0.3}, project::LevelAmbience{"rain", 24.5, 0.3},
                            project::LevelAmbience{"rain", -1, 0.3}, project::LevelAmbience{"rain", 12, 1.5},
                            project::LevelAmbience{"rain", 12, -0.1}}) {
        auto invalid = makeLevel();
        invalid.ambience = bad;
        std::string out;
        CHECK(!project::encodeLevel(invalid, manifest, out, error));
    }
    const std::string base = encoded.substr(0, encoded.find("\"ambience\""));
    auto withAmbience = [&](const std::string& value) {
        // Rebuild the document with a hand-written ambience member.
        const auto start = encoded.find("\"ambience\"");
        const auto open = encoded.find('{', start);
        const auto close = encoded.find('}', open);
        auto text = encoded.substr(0, open) + value + encoded.substr(close + 1);
        project::LevelDocument parsed;
        std::string e;
        return project::decodeLevel(text, manifest, parsed, e);
    };
    CHECK(withAmbience(R"({"weather":"rain","timeOfDay":6,"wind":0.5})"));
    CHECK(!withAmbience(R"({"weather":"rain","timeOfDay":6})"));                       // missing member
    CHECK(!withAmbience(R"({"weather":"rain","timeOfDay":6,"wind":0.5,"fog":1})"));    // unknown member
    CHECK(!withAmbience(R"({"weather":"snow","timeOfDay":6,"wind":0.5})"));            // unknown weather
    CHECK(!withAmbience(R"({"weather":"rain","timeOfDay":"noon","wind":0.5})"));       // wrong type
    CHECK(!withAmbience(R"({"weather":"rain","timeOfDay":99,"wind":0.5})"));           // out of range
    (void)base;
}

static void testWeatherMapping() {
    using runtime::weatherAudioFromAmbience;
    const auto clear = weatherAudioFromAmbience({"clear", 12, 0.0});
    CHECK(clear.rain == 0.0f && clear.storm == 0.0f && clear.windSpeed == 0.0f && clear.nightFactor == 0.0f);
    CHECK(clear.lightningFlash == 0.0f); // strikes are scheduled by PlayAudio, not by a flash envelope

    const auto cloudy = weatherAudioFromAmbience({"cloudy", 12, 0.5});
    CHECK(cloudy.rain == 0.0f && std::fabs(cloudy.windSpeed - 10.0f) < 1e-4f);

    const auto rain = weatherAudioFromAmbience({"rain", 12, 0.3});
    const auto storm = weatherAudioFromAmbience({"storm", 12, 0.3});
    CHECK(rain.rain > 0.3f && rain.storm == 0.0f);
    CHECK(storm.rain > rain.rain && storm.storm > 0.3f);

    // Time of day: full night around midnight, none at noon, a smooth dusk and dawn.
    CHECK(weatherAudioFromAmbience({"clear", 0, 0}).nightFactor == 1.0f);
    CHECK(weatherAudioFromAmbience({"clear", 23, 0}).nightFactor == 1.0f);
    CHECK(weatherAudioFromAmbience({"clear", 15, 0}).nightFactor == 0.0f);
    const float dusk = weatherAudioFromAmbience({"clear", 19, 0}).nightFactor;
    const float dawn = weatherAudioFromAmbience({"clear", 6, 0}).nightFactor;
    CHECK(dusk > 0.3f && dusk < 0.7f && dawn > 0.3f && dawn < 0.7f);
    CHECK(weatherAudioFromAmbience({"clear", 4, 0}).nightFactor > weatherAudioFromAmbience({"clear", 6, 0}).nightFactor);
}

/// Runs `seconds` of play ticks of 0.1 s.
static void run(runtime::PlayAudio& audio, runtime::PlayObjects& objects, physics::CollisionWorld& world, float seconds) {
    for (float t = 0; t < seconds; t += 0.1f) audio.update(objects, world, {0, 0, 0}, {0, 0, -1}, 0.1f);
}

static void testPlayAudio() {
    const auto manifest = makeManifest();
    fuhglgraphics::procedural::GeneratedWorld terrain;
    physics::CollisionWorld world(terrain);
    runtime::PlayObjects objects;
    std::string error;

    // No sources and no ambience: idle, no engine, no device.
    {
        audio::NullDevice device;
        runtime::PlayAudio audio;
        CHECK(audio.build({}, manifest, {}, &device, error) && !audio.active() && !audio.soundscape());
        CHECK(device.startCount() == 0);
    }
    // An invalid ambience is refused.
    {
        audio::NullDevice device;
        runtime::PlayAudio audio;
        runtime::WorldAudioSetup bad;
        bad.ambience = project::LevelAmbience{"hail", 12, 0.3};
        CHECK(!audio.build({}, manifest, {}, &device, error, bad) && !audio.active());
    }
    // Clear day: birds, no rain, no thunder.
    {
        audio::NullDevice device;
        runtime::PlayAudio audio;
        runtime::WorldAudioSetup setup;
        setup.ambience = project::LevelAmbience{"clear", 12, 0.2};
        CHECK(audio.build({}, manifest, {}, &device, error, setup) && audio.active() && audio.soundscape());
        run(audio, objects, world, 20.0f);
        const auto levels = audio.soundscape()->levels();
        CHECK(levels.birds > 0.2f && levels.crickets < 0.05f && levels.rain < 0.01f);
        CHECK(audio.soundscape()->strikes() == 0 && audio.engine()->voiceCount() >= 1);
        audio.stop();
        CHECK(!audio.active() && !audio.soundscape());
    }
    // Clear night: crickets instead of birds.
    {
        audio::NullDevice device;
        runtime::PlayAudio audio;
        runtime::WorldAudioSetup setup;
        setup.ambience = project::LevelAmbience{"clear", 23, 0.0};
        CHECK(audio.build({}, manifest, {}, &device, error, setup));
        run(audio, objects, world, 20.0f);
        const auto levels = audio.soundscape()->levels();
        CHECK(levels.crickets > 0.2f && levels.birds < 0.05f);
    }
    // Rain: rain and wind sound, birds fall silent, still no thunder.
    {
        audio::NullDevice device;
        runtime::PlayAudio audio;
        runtime::WorldAudioSetup setup;
        setup.ambience = project::LevelAmbience{"rain", 12, 0.6};
        CHECK(audio.build({}, manifest, {}, &device, error, setup));
        run(audio, objects, world, 20.0f);
        const auto levels = audio.soundscape()->levels();
        CHECK(levels.rain > 0.2f && levels.wind > 0.1f && levels.birds < 0.2f);
        CHECK(audio.soundscape()->strikes() == 0);
    }
    // Storm: lightning every 6..22 s, deterministic per seed, thunder arrives after its delay.
    auto stormStrikes = [&](std::uint32_t seed, float& lastDistance) {
        audio::NullDevice device;
        runtime::PlayAudio audio;
        runtime::WorldAudioSetup setup;
        setup.ambience = project::LevelAmbience{"storm", 12, 0.7};
        setup.seed = seed;
        std::string e;
        if (!audio.build({}, manifest, {}, &device, e, setup)) return std::size_t(9999);
        run(audio, objects, world, 120.0f);
        lastDistance = audio.soundscape()->lastStrikeDistance();
        const auto strikes = audio.soundscape()->strikes();
        CHECK(audio.soundscape()->thunderPlayed() + audio.soundscape()->pendingThunder() <= strikes);
        CHECK(audio.soundscape()->thunderPlayed() >= 1);
        return strikes;
    };
    float distanceA = 0, distanceB = 0, distanceC = 0;
    const auto a = stormStrikes(7, distanceA);
    const auto b = stormStrikes(7, distanceB);
    const auto c = stormStrikes(8, distanceC);
    CHECK(a >= 5 && a <= 20);                   // 120 s at one strike per 6..22 s (plus the first after 4..10 s)
    CHECK(a == b && distanceA == distanceB);     // same seed, same storm
    CHECK(distanceA >= 400.0f && distanceA <= 3500.0f);
    CHECK(c >= 5 && (c != a || distanceC != distanceA)); // another seed, another storm
}

/// A 640 m world with a square lake (shore at about +-120 m) and a river running through it.
static std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> lakeWorld() {
    auto world = std::make_shared<fuhglgraphics::procedural::GeneratedWorld>();
    world->gridW = world->gridH = 65;
    world->sizeX = world->sizeZ = 640.0f;
    world->heightScale = 10.0f;
    world->waterLevelWorld = 3.0f;
    world->heightmap.assign(65 * 65, 0.5f);
    for (int z = 20; z <= 44; ++z)
        for (int x = 20; x <= 44; ++x) world->heightmap[static_cast<std::size_t>(x + 65 * z)] = 0.1f;
    return world;
}

static void testWater() {
    const auto manifest = makeManifest();
    const auto world = lakeWorld();
    runtime::PlayObjects objects;
    physics::CollisionWorld collision(*world);
    std::string error;
    runtime::WorldAudioSetup setup;
    setup.world = world; // water but no ambience: the lake laps, nothing else sounds

    audio::NullDevice device;
    runtime::PlayAudio audio;
    CHECK(audio.build({}, manifest, {}, &device, error, setup) && audio.active() && audio.soundscape());
    CHECK(!audio.waters().empty());

    auto voices = [&](math::Vec3 feet) {
        for (int i = 0; i < 20; ++i) audio.update(objects, collision, feet, {0, 0, -1}, 0.1f);
        return audio.soundscape()->activeWaters();
    };
    // Far from the lake (a corner of the map): silence.
    CHECK(voices({-300, 5, -300}) == 0 && audio.engine()->voiceCount() == 0);
    // At the lake shore: waves around the player, at most the voice budget.
    const auto atShore = voices({-125, 5, 0});
    CHECK(atShore >= 1 && atShore <= 6 && audio.engine()->voiceCount() == atShore);
    const auto levels = audio.soundscape()->levels();
    CHECK(levels.birds == 0.0f && levels.crickets == 0.0f && levels.rain == 0.0f); // no ambience: no weather sounds
    // Walking away again: the waves fade out of range and their voices go.
    CHECK(voices({-300, 5, 300}) == 0 && audio.engine()->voiceCount() == 0);
    audio.stop();
    CHECK(!audio.active() && audio.waters().empty());

    // Water plus ambience together; and a dry world (no water level) stays idle.
    runtime::WorldAudioSetup both = setup;
    both.ambience = project::LevelAmbience{"rain", 12, 0.3};
    CHECK(audio.build({}, manifest, {}, &device, error, both) && audio.soundscape());
    CHECK(voices({-125, 5, 0}) >= 1);
    CHECK(audio.soundscape()->levels().rain > 0.2f);
    audio.stop();
    auto dryWorld = std::make_shared<fuhglgraphics::procedural::GeneratedWorld>(*world);
    dryWorld->waterLevelWorld = 0.0f;
    runtime::WorldAudioSetup dry;
    dry.world = dryWorld;
    audio::NullDevice quiet;
    CHECK(audio.build({}, manifest, {}, &quiet, error, dry) && !audio.active() && quiet.startCount() == 0);
}

int main() {
    testLevelDocument();
    testWeatherMapping();
    testPlayAudio();
    testWater();
    if (failures == 0) std::printf("All world ambience tests passed.\n");
    return failures == 0 ? 0 : 1;
}
