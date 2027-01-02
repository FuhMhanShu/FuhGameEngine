#include <fuhgame/runtime/play_audio.hpp>

#include <fuhgame/audio/ogg_decoder.hpp>
#include <fuhgame/audio/world_audio_bridge.hpp>
#include <fuhgame/audio/sound_generator.hpp>
#include <fuhgame/audio/synth.hpp>
#include <fuhgame/audio/wav_decoder.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

namespace fuhgame::runtime {
namespace {
using fuhglgraphics::io::Json;
namespace math = fuhgl::math;

bool fail(std::string& error, const std::string& message) { error = message; return false; }

bool endsWith(const std::string& text, const std::string& suffix) {
    if (text.size() < suffix.size()) return false;
    for (std::size_t i = 0; i < suffix.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(text[text.size() - suffix.size() + i])) != suffix[i]) return false;
    return true;
}

double number(const Json& recipe, const char* key, double fallback, double low, double high, bool& ok, std::string& error) {
    if (!recipe.contains(key)) return fallback;
    const auto& value = recipe.at(key);
    if (!value.isNumber() || !(value.number >= low && value.number <= high)) {
        ok = false;
        error = std::string("Sound recipe: ") + key + " must be " + std::to_string(low) + " .. " + std::to_string(high);
        return fallback;
    }
    return value.number;
}

bool generate(const std::string& text, unsigned sampleRate, audio::Sound& output, std::string& error) {
    Json recipe;
    if (!fuhglgraphics::io::parseJson(text, recipe)) return fail(error, "Sound recipe is not a JSON object");
    return generateSound(recipe, sampleRate, output, error);
}
} // namespace

bool generateSound(const Json& recipe, unsigned sampleRate, audio::Sound& output, std::string& error) {
    if (recipe.type != Json::Type::Object) return fail(error, "Sound recipe is not a JSON object");
    if (!recipe.contains("type") || !recipe.at("type").isString()) return fail(error, "Sound recipe needs a type");
    const auto& kind = recipe.at("type").str;
    if (kind == "synth") {
        audio::SynthRecipe read;
        if (!audio::parseSynth(recipe, read, error)) return false;
        output = audio::renderSynth(read, sampleRate);
        return true;
    }
    if (kind == "music") {
        audio::MusicRecipe read;
        if (!audio::parseMusic(recipe, read, error)) return false;
        output = audio::renderMusic(read, sampleRate);
        return true;
    }
    audio::GeneratorParams params;
    if (kind == "impact") params.type = audio::GeneratorType::Impact;
    else if (kind == "tone") params.type = audio::GeneratorType::Tone;
    else if (kind == "noise") params.type = audio::GeneratorType::Noise;
    else if (kind == "melody") params.type = audio::GeneratorType::Melody;
    else if (kind == "ambience") params.type = audio::GeneratorType::Ambience;
    else return fail(error, "Sound recipe type must be synth, music, impact, tone, noise, melody or ambience");
    bool ok = true;
    params.sampleRate = sampleRate;
    params.durationSeconds = float(number(recipe, "seconds", 1.0, 0.1, 30.0, ok, error));
    params.baseFrequency = float(number(recipe, "frequency", 440.0, 20.0, 8000.0, ok, error));
    params.seed = static_cast<std::uint64_t>(number(recipe, "seed", 42.0, 0.0, 4294967295.0, ok, error));
    params.noiseLowpass = float(number(recipe, "lowpassHz", 2000.0, 50.0, 20000.0, ok, error));
    params.decaySeconds = float(number(recipe, "decaySeconds", 0.3, 0.01, 10.0, ok, error));
    if (!ok) return false;
    if (!audio::SoundGenerator::generate(params, output)) return fail(error, "Cannot generate the sound");
    return true;
}

namespace {
/// Decode one sound file and apply the import settings of its asset.
bool loadSoundFile(const std::filesystem::path& file, const project::AssetReference& asset, unsigned sampleRate,
                   audio::Sound& output, std::string& error) {
    audio::Sound sound;
    if (endsWith(asset.path, ".wav")) {
        if (!audio::decodeWavFile(file.string(), sampleRate, sound)) return fail(error, "Cannot decode WAV asset " + asset.id);
    } else if (endsWith(asset.path, ".ogg")) {
        if (!audio::oggDecoderAvailable() || !audio::decodeOggFile(file.string(), sampleRate, sound))
            return fail(error, "Cannot decode OGG asset " + asset.id);
    } else if (endsWith(asset.path, ".sound.json")) {
        std::ifstream stream(file, std::ios::binary);
        std::ostringstream text;
        text << stream.rdbuf();
        if (!generate(text.str(), sampleRate, sound, error)) { error = asset.id + ": " + error; return false; }
    } else {
        return fail(error, "Asset " + asset.id + " is not a sound (.wav, .ogg or .sound.json)");
    }
    if (sound.samples.empty()) return fail(error, "Sound asset " + asset.id + " is empty");
    if (asset.sound) applySoundImport(sound, *asset.sound);
    output = std::move(sound);
    error.clear();
    return true;
}
} // namespace

bool loadSoundPath(const std::filesystem::path& projectRoot, const std::string& path, unsigned sampleRate, audio::Sound& output, std::string& error) {
    std::filesystem::path file;
    if (!project::resolveProjectFile(projectRoot, path, file, error)) return false;
    project::AssetReference asset;
    asset.id = asset.path = path;
    const bool ogg = endsWith(path, ".ogg");
    return loadSoundFile(file, asset, sampleRate || ogg ? sampleRate : 44100, output, error);
}

void applySoundImport(audio::Sound& sound, const project::SoundImport& settings) {
    if (sound.samples.empty() || sound.channels == 0) return;
    if (settings.mono && sound.channels > 1) {
        const std::size_t frames = sound.samples.size() / sound.channels;
        std::vector<float> mixed(frames);
        for (std::size_t f = 0; f < frames; ++f) {
            float sum = 0.f;
            for (unsigned c = 0; c < sound.channels; ++c) sum += sound.samples[f * sound.channels + c];
            mixed[f] = sum / static_cast<float>(sound.channels);
        }
        sound.samples = std::move(mixed);
        sound.channels = 1;
    }
    float scale = 1.f;
    if (settings.normalize) {
        float peak = 0.f;
        for (float v : sound.samples) peak = std::max(peak, std::fabs(v));
        if (peak > 1e-6f) scale = 0.9f / peak;
    }
    scale *= static_cast<float>(std::pow(10.0, std::clamp(settings.gainDb, project::SoundImport::minGainDb, project::SoundImport::maxGainDb) / 20.0));
    if (scale != 1.f)
        for (float& v : sound.samples) v = std::clamp(v * scale, -1.f, 1.f);
}

bool loadSoundAsset(const std::filesystem::path& projectRoot, const project::Manifest& manifest,
                    const std::string& assetId, unsigned sampleRate, audio::Sound& output, std::string& error) {
    const project::AssetReference* asset = nullptr;
    for (const auto& candidate : manifest.assets)
        if (candidate.id == assetId) asset = &candidate;
    if (!asset) return fail(error, "Unknown sound asset: " + assetId);
    std::filesystem::path file;
    if (!project::resolveProjectFile(projectRoot, asset->path, file, error)) return false;
    return loadSoundFile(file, *asset, sampleRate, output, error);
}

namespace {
float smoothStep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

/// Deterministic 0..1 value from a seed and a counter (splitmix-style), so a storm replays identically.
float hash01(std::uint64_t seed, std::uint64_t index) {
    std::uint64_t z = seed * 0x9E3779B97F4A7C15ull + index * 0xBF58476D1CE4E5B9ull + 0x94D049BB133111EBull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return static_cast<float>(z >> 40) / static_cast<float>(1u << 24);
}
} // namespace

audio::WeatherAudioInput weatherAudioFromAmbience(const project::LevelAmbience& ambience) {
    audio::WeatherAudioInput in;
    if (ambience.weather == "rain") in.rain = 0.55f;
    else if (ambience.weather == "storm") { in.rain = 0.9f; in.storm = 0.8f; }
    in.windSpeed = static_cast<float>(std::clamp(ambience.wind, 0.0, 1.0)) * 20.f; // the soundscape scales m/s over 0..20
    const float hour = static_cast<float>(std::clamp(ambience.timeOfDay, 0.0, 24.0));
    in.nightFactor = hour >= 12.f ? smoothStep(18.f, 20.f, hour) : 1.f - smoothStep(5.f, 7.f, hour);
    return in;
}

namespace {
/// Weather of a level without ambience: silent (no birds or crickets either), water still laps.
audio::WeatherAudioInput weatherAudioFromAmbience(const std::optional<project::LevelAmbience>& ambience) {
    if (ambience) return runtime::weatherAudioFromAmbience(*ambience);
    audio::WeatherAudioInput none;
    none.biomeLife = 0.f;
    return none;
}
} // namespace

PlayAudio::PlayAudio() = default;
PlayAudio::~PlayAudio() { stop(); }

void PlayAudio::stop() {
    game_.reset();
    mix_.clear();
    soundscape_.reset(); // stops its voices on the engine, so before the engine goes
    if (engine_) engine_->stop();
    engine_.reset();
    silent_.reset();
    sources_.clear();
    ambience_.reset();
    waters_.clear();
    watched_.clear();
    library_.clear();
    notes_.clear();
    reloadTimer_ = 0.f;
    reloadCount_ = 0;
    reloadError_.clear();
    strikeTimer_ = 0.f;
    strikeCount_ = 0;
}

bool PlayAudio::build(const std::filesystem::path& projectRoot, const project::Manifest& manifest,
                      const std::vector<project::PlacedAudioSource>& sources, audio::Device* device, std::string& error,
                      const WorldAudioSetup& world) {
    stop();
    error.clear();
    if (world.ambience && !world.ambience->valid()) return fail(error, "Invalid level ambience");
    std::vector<audio::WaterEmitter> waters;
    if (world.world) waters = audio::worldWaterEmittersFrom(*world.world);
    if (sources.empty() && !world.ambience && waters.empty() && !world.combat && world.sounds.empty() && (!world.game || world.game->empty())) return true;
    if (sources.size() > maxSources) return fail(error, "At most " + std::to_string(maxSources) + " audio sources per level");
    auto engine = std::make_unique<audio::AudioEngine>();
    if (!engine->start(device)) {
        // No usable output (e.g. a machine without sound hardware): stay silent but keep playing.
        if (device) return fail(error, "Cannot start the audio device");
        engine = std::make_unique<audio::AudioEngine>();
        silent_ = std::make_unique<audio::NullDevice>();
        if (!engine->start(silent_.get())) return fail(error, "Cannot start the audio engine");
    }
    const unsigned rate = engine->device().sampleRate() ? engine->device().sampleRate() : 44100;
    std::map<std::string, audio::AudioEngine::SoundId> ids;
    std::vector<Watched> watched;
    std::vector<Source> built;
    for (const auto& placed : sources) {
        auto found = ids.find(placed.source.sound);
        if (found == ids.end()) {
            audio::Sound sound;
            if (!loadSoundAsset(projectRoot, manifest, placed.source.sound, rate, sound, error)) { engine->stop(); return false; }
            found = ids.emplace(placed.source.sound, engine->addSound(std::move(sound))).first;
            Watched watch; // remember the file as loaded, to notice a change later (hot reload)
            for (const auto& candidate : manifest.assets)
                if (candidate.id == placed.source.sound) watch.asset = candidate;
            std::string ignored;
            if (project::resolveProjectFile(projectRoot, watch.asset.path, watch.file, ignored)) {
                std::error_code ec;
                watch.time = std::filesystem::last_write_time(watch.file, ec);
                watch.bytes = std::filesystem::file_size(watch.file, ec);
                watch.sound = found->second;
                watched.push_back(std::move(watch));
            }
        }
        Source source;
        source.placement = placed.placement;
        source.entity = placed.entity;
        source.spec = placed.source;
        source.origin = source.position = placed.origin;
        audio::PlaySettings settings;
        settings.gain = float(placed.source.gain);
        settings.loop = placed.source.loop;
        settings.is3D = true;
        settings.position = {placed.origin.x, placed.origin.y, placed.origin.z};
        settings.minDistance = float(placed.source.minDistance);
        settings.maxDistance = float(placed.source.maxDistance);
        settings.bus = placed.source.bus == "music" ? audio::Bus::Music : placed.source.bus == "voice" ? audio::Bus::Voice
                     : placed.source.bus == "ambient" ? audio::Bus::Ambient : audio::Bus::Effects;
        source.handle = engine->play(found->second, settings);
        if (!source.handle.valid()) { engine->stop(); return fail(error, "Cannot play sound " + placed.source.sound); }
        built.push_back(std::move(source));
    }
    std::unique_ptr<audio::WorldSoundscape> soundscape;
    if (world.ambience || !waters.empty()) {
        audio::WorldSoundscapeConfig config;
        config.seed = world.seed;
        soundscape = std::make_unique<audio::WorldSoundscape>(*engine, config);
        if (!soundscape->build()) { soundscape.reset(); engine->stop(); return fail(error, "Cannot build the world sounds"); }
        soundscape->setWeather(weatherAudioFromAmbience(world.ambience));
    }
    std::unique_ptr<GameSounds> game;
    if (world.game && !world.game->empty()) {
        game = std::make_unique<GameSounds>();
        if (!game->load(projectRoot, *world.game, *engine, error)) { engine->stop(); return false; }
    }
    if (world.dungeon) {
        audio::BusEffects echo;
        echo.hallEnabled = true;
        echo.hallFeedback = 0.45f;
        echo.hallMix = 0.28f;
        engine->setBusEffects(audio::Bus::Effects, echo);
        engine->setBusEffects(audio::Bus::Voice, echo);
    }
    hasCues_ = world.combat && !game;
    if (hasCues_) {
        // Generated, so a game needs no sound files: a short snap and a falling groan.
        cues_[0] = engine->addSound(audio::SoundGenerator::impact(0.12f, 3500.f, 7, rate));
        audio::GeneratorParams groan;
        groan.type = audio::GeneratorType::Tone;
        groan.sampleRate = rate;
        groan.durationSeconds = 0.5f;
        groan.baseFrequency = 170.f;
        groan.frequencySweep = -110.f;
        groan.harmonics = 6;
        groan.harmonicDecay = 0.7f;
        groan.decaySeconds = 0.35f;
        audio::Sound sound;
        if (!audio::SoundGenerator::generate(groan, sound)) { engine->stop(); return fail(error, "Cannot build the combat sounds"); }
        cues_[1] = engine->addSound(std::move(sound));
    }
    engine_ = std::move(engine);
    sources_ = std::move(built);
    soundscape_ = std::move(soundscape);
    game_ = std::move(game);
    document_ = world.game;
    if (world.game) mix_ = world.game->buses;
    ambience_ = world.ambience;
    levelStorm_ = ambience_ && ambience_->weather == "storm";
    waters_ = std::move(waters);
    watched_ = std::move(watched);
    deviceRate_ = rate;
    reloadTimer_ = 0.5f;
    seed_ = world.seed;
    strikeCount_ = 0;
    strikeTimer_ = 4.f + 6.f * hash01(seed_, 0); // first lightning of a storm
    for (const auto& id : world.sounds) {
        std::string problem; // a broken sound file stays silent, the game goes on
        if (!library(projectRoot, manifest, id, problem)) notes_.push_back(problem.rfind(id + ":", 0) == 0 ? problem : id + ": " + problem);
    }
    return true;
}

bool PlayAudio::nextLevel(const std::vector<project::PlacedAudioSource>& sources, const WorldAudioSetup& world) {
    if (!engine_ || !game_ || !sources.empty() || !sources_.empty() || world.game != document_ || world.world || !waters_.empty() ||
        (world.ambience && !world.ambience->valid())) return false;
    if (world.ambience && !soundscape_) {
        audio::WorldSoundscapeConfig config;
        config.seed = world.seed;
        auto soundscape = std::make_unique<audio::WorldSoundscape>(*engine_, config);
        if (!soundscape->build()) return false;
        soundscape_ = std::move(soundscape);
    }
    game_->nextLevel();
    ambience_ = world.ambience;
    if (soundscape_) soundscape_->setWeather(weatherAudioFromAmbience(world.ambience));
    levelStorm_ = ambience_ && ambience_->weather == "storm";
    shownStrikes_ = false;
    audio::BusEffects echo;
    if (world.dungeon) echo.hallEnabled = true, echo.hallFeedback = 0.45f, echo.hallMix = 0.28f;
    engine_->setBusEffects(audio::Bus::Effects, echo);
    engine_->setBusEffects(audio::Bus::Voice, echo);
    seed_ = world.seed;
    strikeCount_ = 0;
    strikeTimer_ = 4.f + 6.f * hash01(seed_, 0);
    return true;
}

bool PlayAudio::library(const std::filesystem::path& projectRoot, const project::Manifest& manifest, const std::string& assetId, std::string& error) {
    if (!engine_ || library_.count(assetId)) return true;
    audio::Sound sound;
    if (!loadSoundAsset(projectRoot, manifest, assetId, deviceRate_, sound, error)) return false;
    const auto id = engine_->addSound(std::move(sound));
    library_.emplace(assetId, id);
    Watched watch; // hot reload as for the placed sources
    for (const auto& candidate : manifest.assets) if (candidate.id == assetId) watch.asset = candidate;
    std::string ignored;
    if (project::resolveProjectFile(projectRoot, watch.asset.path, watch.file, ignored)) {
        std::error_code ec;
        watch.time = std::filesystem::last_write_time(watch.file, ec);
        watch.bytes = std::filesystem::file_size(watch.file, ec);
        watch.sound = id;
        watched_.push_back(std::move(watch));
    }
    return true;
}

audio::SoundHandle PlayAudio::play(const std::string& assetId, const audio::PlaySettings& settings) {
    const auto found = library_.find(assetId);
    return !engine_ || found == library_.end() ? audio::SoundHandle{} : engine_->play(found->second, settings);
}

bool PlayAudio::playSound(const std::filesystem::path& projectRoot, const project::Manifest& manifest, const std::string& assetId,
                          const std::optional<fuhgl::math::Vec3>& at, std::string& error) {
    if (!engine_) return true; // no output: nothing to hear, nothing wrong
    if (!library(projectRoot, manifest, assetId, error)) return false;
    audio::PlaySettings settings;
    settings.bus = audio::Bus::Effects;
    settings.is3D = at.has_value();
    if (at) settings.position = {float(at->x), float(at->y), float(at->z)};
    play(assetId, settings);
    return true;
}

audio::SoundHandle PlayAudio::voice(const std::filesystem::path& projectRoot, const project::Manifest& manifest, const std::string& name,
                                    const std::optional<fuhgl::math::Vec3>& at, float duck, std::string& error) {
    if (!engine_) return {};
    for (const auto bus : {audio::Bus::Music, audio::Bus::Effects, audio::Bus::Ambient}) engine_->setDucking(bus, duck);
    if (game_) if (const auto handle = game_->voice(name, at); handle.valid()) return handle;
    if (!library(projectRoot, manifest, name, error)) return {};
    audio::PlaySettings settings;
    settings.bus = audio::Bus::Voice;
    settings.is3D = at.has_value();
    if (at) settings.position = {float(at->x), float(at->y), float(at->z)};
    return play(name, settings);
}
void PlayAudio::endVoices() {
    if (engine_) for (const auto bus : {audio::Bus::Music, audio::Bus::Effects, audio::Bus::Ambient}) engine_->setDucking(bus, 0.f);
}

bool PlayAudio::cue(Cue which) {
    if (!engine_ || !hasCues_) return false;
    audio::PlaySettings settings; // not 3D: the strategy view is far above the fight
    settings.gain = which == Cue::Shot ? 0.45f : 0.6f;
    settings.bus = audio::Bus::Effects;
    return engine_->play(cues_[static_cast<int>(which)], settings).valid();
}

void PlayAudio::setVolume(float music, float sounds) {
    if (!engine_) return;
    const auto set = [&](audio::Bus bus, const char* name, float volume) {
        const auto level = mix_.find(name);
        volume = std::clamp(volume, 0.f, 1.f);
        engine_->setBus(bus, (level == mix_.end() ? 1.f : float(level->second)) * volume * volume); // squared: even steps for the ear
    };
    set(audio::Bus::Music, "music", music);
    set(audio::Bus::Effects, "effects", sounds);
    set(audio::Bus::Voice, "voice", sounds);
    set(audio::Bus::Ambient, "ambient", sounds);
}

std::size_t PlayAudio::reloadChanged() {
    if (!engine_) return 0;
    std::size_t replaced = 0;
    for (auto& watch : watched_) {
        std::error_code ec;
        const auto time = std::filesystem::last_write_time(watch.file, ec);
        if (ec) continue; // gone for now (an editor saving in two steps): try again next time
        const auto bytes = std::filesystem::file_size(watch.file, ec);
        if (ec || (time == watch.time && bytes == watch.bytes)) continue;
        watch.time = time; // a failed file is reported once, then waits for its next change
        watch.bytes = bytes;
        audio::Sound sound;
        std::string error;
        if (!loadSoundFile(watch.file, watch.asset, deviceRate_, sound, error)) {
            reloadError_ = error;
            continue;
        }
        if (!engine_->replaceSound(watch.sound, std::move(sound))) {
            reloadError_ = "Cannot replace sound " + watch.asset.id;
            continue;
        }
        reloadError_.clear();
        ++reloadCount_;
        ++replaced;
    }
    return replaced;
}

void PlayAudio::setSky(float day, float rain, float storm) {
    if (!ambience_) return;
    ambience_->timeOfDay = 19.0 - 5.0 * std::clamp(double(day), 0.0, 1.0) + (day < 0.3f ? 4.0 : 0.0); // birds by day, crickets at night
    if (!levelStorm_) ambience_->weather = storm > 0.4f ? "storm" : rain > 0.3f ? "rain" : "clear";
}

void PlayAudio::strike(float metres) {
    shownStrikes_ = true;
    if (soundscape_) soundscape_->strike(metres);
}

void PlayAudio::update(const PlayObjects& objects, const physics::CollisionWorld& world, math::Vec3 playerFeet,
                       math::Vec3 forward, float seconds) {
    if (!engine_) return;
    const math::Vec3 ear{playerFeet.x, playerFeet.y + earHeight, playerFeet.z};
    audio::Listener listener;
    listener.position = {ear.x, ear.y, ear.z};
    listener.forward = {forward.x, forward.y, forward.z};
    engine_->setListener(listener);
    constexpr physics::LayerMask blockers = physics::terrainLayer | physics::staticLayer | physics::dynamicLayer;
    for (auto& source : sources_) {
        const auto offset = objects.placementOffset(source.placement);
        source.position = {source.origin.x + offset.x, source.origin.y + offset.y, source.origin.z + offset.z};
        engine_->setPosition(source.handle, {source.position.x, source.position.y, source.position.z});
        const math::Vec3 delta{source.position.x - ear.x, source.position.y - ear.y, source.position.z - ear.z};
        const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
        source.distance = length;
        float target = 0.f;
        if (source.spec.occlusion && length > selfMargin && length <= source.spec.maxDistance) {
            const auto hit = objects.raycast(world, ear, source.position, blockers);
            if (hit && hit->fraction * length < length - selfMargin) target = blockedOcclusion;
        }
        const float step = occlusionRate * std::max(0.f, seconds);
        source.occlusion += std::clamp(target - source.occlusion, -step, step);
        engine_->setOcclusion(source.handle, source.occlusion);
    }
    if (soundscape_) {
        soundscape_->setWeather(weatherAudioFromAmbience(ambience_));
        // Water: only the sources in hearing range go to the soundscape (it keeps the nearest few).
        std::vector<audio::WaterEmitter> near;
        for (const auto& water : waters_) {
            const float dx = water.position.x - ear.x, dy = water.position.y - ear.y, dz = water.position.z - ear.z;
            if (dx * dx + dy * dy + dz * dz < water.maxDistance * water.maxDistance) near.push_back(water);
        }
        soundscape_->setWaters(near);
        if (ambience_ && ambience_->weather == "storm" && !shownStrikes_) {
            strikeTimer_ -= std::max(0.f, seconds);
            if (strikeTimer_ <= 0.f) {
                ++strikeCount_;
                soundscape_->strike(400.f + 3100.f * hash01(seed_, 2 * strikeCount_));        // 0.4..3.5 km
                strikeTimer_ = 6.f + 16.f * hash01(seed_, 2 * strikeCount_ + 1);               // next one in 6..22 s
            }
        }
        soundscape_->update(seconds);
    }
    reloadTimer_ -= std::max(0.f, seconds);
    if (reloadTimer_ <= 0.f) {
        reloadTimer_ = 0.5f;
        reloadChanged();
    }
    engine_->update(seconds);
}

} // namespace fuhgame::runtime
