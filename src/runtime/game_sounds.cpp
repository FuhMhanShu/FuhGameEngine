#include <fuhgame/runtime/game_sounds.hpp>

#include <fuhgame/runtime/module_bodies.hpp>
#include <fuhgame/runtime/play_audio.hpp>
#include <fuhgame/runtime/spawn.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

namespace fuhgame::runtime {
namespace {
using fuhgl::math::Vec3;

constexpr float kStep = 1.3f;       // metres a hero walks between two steps
constexpr float kBlowPause = 1.1f;  // seconds between two blows of an NPC against an obstacle
constexpr float kGreetNear = 4.f, kGreetPause = 25.f; // metres from the hero, seconds until the same one greets again
constexpr std::size_t kClosest = 4; // so many of the nearest take turns

audio::Bus busOf(const std::string& name) {
    return name == "music" ? audio::Bus::Music : name == "voice" ? audio::Bus::Voice
         : name == "ambient" ? audio::Bus::Ambient : audio::Bus::Effects;
}

float distance(Vec3 a, Vec3 b) {
    const Vec3 d = a - b;
    return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
}

std::uint64_t key(entity::Entity entity) { return (std::uint64_t(entity.generation) << 32) | entity.index; }

std::string named(const char* event, const std::string& model) { return model.empty() ? event : std::string(event) + '.' + model; }
} // namespace

std::uint64_t GameSounds::random() { // splitmix64, the same in every run
    std::uint64_t z = ++count_ * 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return (z ^ (z >> 31)) | 1u;
}

bool GameSounds::load(const std::filesystem::path& root, const project::AudioDefinition& audio, audio::AudioEngine& engine, std::string& error) {
    *this = {};
    std::map<std::string, audio::AudioEngine::SoundId> files;
    for (const auto& [name, cue] : audio.cues) {
        audio::AudioEvent event;
        event.name = name;
        event.cooldownSeconds = float(cue.cooldown);
        event.bus = busOf(cue.bus);
        event.minDistance = float(cue.nearest);
        event.maxDistance = float(cue.farthest);
        for (const auto& file : cue.files) {
            auto known = files.find(file);
            if (known == files.end()) {
                audio::Sound sound;
                if (!loadSoundPath(root, file, 0, sound, error)) return false;
                known = files.emplace(file, engine.addSound(std::move(sound))).first;
            }
            audio::EventVariant variant;
            variant.soundId = known->second;
            variant.gainMax = float(cue.gain);
            variant.gainMin = float(cue.gain * (1.0 - cue.gainSpread));
            variant.pitchMin = float(cue.pitch * (1.0 - cue.pitchSpread));
            variant.pitchMax = float(cue.pitch * (1.0 + cue.pitchSpread));
            event.variants.push_back(variant);
        }
        if (event.variants.empty()) continue; // an explicit silence
        if (name.rfind("roll", 0) == 0) loops_[name] = event.variants[0].soundId;
        if (name.rfind("voice", 0) == 0 && cue.every > 0.0) voices_[name] = float(cue.every) * 0.5f;
        bank_.add(std::move(event));
    }
    for (const auto& [name, track] : audio.music) {
        std::unique_ptr<audio::MusicStream> stream;
        if (track.file.size() > 4 && track.file.compare(track.file.size() - 4, 4, ".ogg") == 0) {
            std::filesystem::path path;
            if (!project::resolveProjectFile(root, track.file, path, error)) return false;
            std::ifstream file(path, std::ios::binary);
            stream = audio::openOggMusic({(std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>()});
        } else {
            audio::Sound sound;
            if (!loadSoundPath(root, track.file, 44100, sound, error)) return false;
            stream = audio::loopMusic(std::move(sound.samples), sound.channels, sound.sampleRate);
        }
        const auto id = engine.addMusic(std::move(stream));
        if (id == 0) { error = "Cannot decode the music " + track.file; return false; }
        tracks_[name] = id;
    }
    for (const auto& [bus, level] : audio.buses) engine.setBus(busOf(bus), float(level));
    audio_ = audio;
    engine_ = &engine;
    error.clear();
    return true;
}

void GameSounds::nextLevel() {
    if (engine_) for (auto& entry : rolling_) if (entry.second.handle.valid()) engine_->stop(entry.second.handle);
    models_.clear();
    watched_.clear();
    fighters_.clear();
    rolling_.clear();
    flying_.clear();
    greeted_.clear();
    played_.clear();
    missing_.clear();
    wanted_.clear();
    scene_.reset();
    walked_ = heroCooldown_ = 0.f;
    count_ = 0;
    started_ = menu_ = over_ = false;
}

bool GameSounds::talks(const std::string& model) const {
    return audio_.cues.count(named("voice", model)) || audio_.cues.count(named("greet", model));
}

bool GameSounds::play(const std::string& name, const std::optional<Vec3>& at) {
    if (!engine_) return false;
    std::string found;
    const auto* cue = project::findCue(audio_, name, &found);
    if (!cue || cue->files.empty()) return false;
    if (at && distance(*at, ear_) >= float(cue->farthest)) return false;
    const auto handle = at ? bank_.playAt(*engine_, found, {at->x, at->y, at->z}, random()) : bank_.play(*engine_, found, random());
    if (!handle.valid()) return false;
    ++played_[found];
    return true;
}

audio::SoundHandle GameSounds::voice(const std::string& name, const std::optional<Vec3>& at) {
    std::string found;
    const auto* cue = engine_ ? project::findCue(audio_, name, &found) : nullptr;
    const auto* event = cue && !cue->files.empty() ? bank_.event(found) : nullptr;
    if (!event) return {};
    const auto& variant = event->variants[std::size_t(random() % event->variants.size())];
    audio::PlaySettings play;
    play.gain = (variant.gainMin + variant.gainMax) * 0.5f; // the pitch stays as recorded, so that words and picture fit
    play.bus = audio::Bus::Voice;
    play.is3D = at.has_value();
    if (at) play.position = {at->x, at->y, at->z};
    play.minDistance = event->minDistance, play.maxDistance = event->maxDistance;
    const auto handle = engine_->play(variant.soundId, play);
    if (handle.valid()) ++played_[found];
    return handle;
}

void GameSounds::music(const std::string& track, float fade) {
    if (!engine_ || track == track_) return;
    track_ = track;
    const auto found = tracks_.find(track);
    if (found == tracks_.end()) {
        if (!track.empty()) missing_.insert("music " + track);
        if (fade > 0.f) engine_->playMusic(0, 1.f, fade); else engine_->playMusic(0);
        return;
    }
    const auto& settings = audio_.music.at(track);
    engine_->playMusic(found->second, float(settings.gain), fade > 0.f ? fade : float(settings.fade));
}

void GameSounds::menu(bool open) {
    menu_ = open && !audio_.menuMusic.empty();
    music(menu_ ? audio_.menuMusic : scene_.value_or(wanted_));
}

void GameSounds::scene(std::optional<std::string> track, float fadeSeconds) {
    scene_ = std::move(track);
    if (!menu_) music(scene_.value_or(wanted_), fadeSeconds);
}

void GameSounds::outcome(bool won) {
    if (over_) return;
    over_ = true;
    play(won ? "game.won" : "game.lost");
    const auto& track = won ? audio_.wonMusic : audio_.lostMusic;
    if (track.empty()) return;
    wanted_ = track;
    if (!menu_) music(track);
}

int GameSounds::watch(const std::string& id, float health, Watched*& entry) {
    const auto [found, fresh] = watched_.try_emplace(id);
    entry = &found->second;
    const float before = entry->health;
    entry->health = health;
    entry->seen = true;
    if (fresh || health > before - 1e-4f) { if (health > 0.f) entry->down = false; return 0; }
    if (health > 0.f) return 1;
    if (entry->down) return 0;
    entry->down = true;
    return 2;
}

void GameSounds::step(entity::Registry& registry, const Tick& tick, float seconds) {
    std::vector<std::pair<entity::Entity, PlaySound>> asked;
    registry.each<PlaySound>([&](entity::Entity entity, PlaySound& sound) { asked.emplace_back(entity, sound); });
    for (const auto& entry : asked) registry.destroy(entry.first);
    if (!engine_) return;
    ear_ = tick.ear;
    bank_.update(seconds);
    const bool first = !started_;
    started_ = true;
    const auto place = [&](const std::string& id) -> std::optional<Vec3> {
        Vec3 at;
        if (!id.empty() && tick.locate && tick.locate(id, at)) return at;
        return {};
    };

    for (const auto& [entity, sound] : asked) {
        if (!project::findCue(audio_, sound.name)) missing_.insert(sound.name);
        play(sound.name, sound.point ? sound.point : place(sound.at));
    }

    // Towers and other attackers: built or changed, and shots without a projectile of their own.
    std::map<std::string, std::string> fighters, looks;
    std::set<std::string> direct;
    registry.each<Attacker>([&](entity::Entity, Attacker& attacker) {
        fighters[attacker.at] = attacker.model;
        if (attacker.speed <= 0.f) direct.insert(attacker.at);
    });
    if (!first)
        for (const auto& [at, model] : fighters) {
            const auto before = fighters_.find(at);
            if (before == fighters_.end() || before->second != model) play(named("built", model), place(at));
        }
    fighters_ = fighters;
    if (tick.shots)
        for (const auto& shot : *tick.shots)
            if (direct.count(shot.at)) play(named("shot", fighters_[shot.at]), shot.from);
    std::set<std::uint64_t> flying;
    registry.each<Projectile>([&](entity::Entity entity, Projectile& projectile) {
        if (flying.insert(key(entity)).second && !first && !flying_.count(key(entity))) play(named("shot", projectile.by.projectile), projectile.from);
    });
    flying_ = std::move(flying);
    if (tick.impacts)
        for (const auto& impact : *tick.impacts) play(named("hit", impact.model), impact.at);

    // Rolling bodies carry a loop along; swinging beams start once.
    for (auto& entry : rolling_) entry.second.seen = false;
    const auto roll = [&](std::uint64_t id, const std::string& model, Vec3 at, bool going) {
        auto& loop = rolling_[id];
        loop.seen = going;
        if (!going) return;
        std::string cue;
        const auto* settings = project::findCue(audio_, named("roll", model), &cue);
        if (!settings || !loops_.count(cue)) return;
        if (!loop.handle.valid()) {
            audio::PlaySettings play;
            play.gain = float(settings->gain);
            play.pitch = float(settings->pitch);
            play.loop = play.is3D = true;
            play.position = {at.x, at.y, at.z};
            play.minDistance = float(settings->nearest);
            play.maxDistance = float(settings->farthest);
            play.bus = busOf(settings->bus);
            loop.handle = engine_->play(loops_[cue], play);
            ++played_[cue];
        } else engine_->setPosition(loop.handle, {at.x, at.y, at.z});
    };
    registry.each<Body>([&](entity::Entity entity, Body& body) { roll(key(entity), body.model, body.position, body.started && !body.done); });
    registry.each<Swing>([&](entity::Entity entity, Swing& swing) { roll(key(entity), swing.model, swing.position, swing.started && !swing.done); });
    for (auto entry = rolling_.begin(); entry != rolling_.end();) {
        if (entry->second.seen) { ++entry; continue; }
        if (entry->second.handle.valid()) engine_->stop(entry->second.handle);
        entry = rolling_.erase(entry);
    }

    // Health tells who was hurt, whatever did it.
    for (auto& entry : watched_) entry.second.seen = false;
    Watched* state = nullptr;
    std::vector<std::size_t> living;
    static const std::string plain;
    const auto modelOf = [&](const std::string& npc) -> const std::string& {
        const auto found = models_.find(npc);
        return found == models_.end() ? plain : found->second;
    };
    if (tick.npcs)
        for (std::size_t i = 0; i < tick.npcs->count(); ++i) {
            const auto& agent = tick.npcs->agent(i);
            if (agent.removed) continue;
            const auto& model = modelOf(agent.placement);
            const int change = watch("npc " + agent.placement, agent.health, state);
            if (change) play(named(change == 2 ? "death" : "hurt", model), agent.feet);
            if (agent.defeated || state->down) continue;
            living.push_back(i);
            state->wait -= seconds;
            if (agent.striking && state->wait <= 0.f) {
                play(named("strike", model), agent.feet);
                state->wait = kBlowPause * (0.8f + 0.4f * float(random() % 100) / 100.f);
            }
        }
    registry.each<Prop>([&](entity::Entity, Prop& prop) { if (!prop.model.empty()) looks[prop.at] = prop.model; });
    registry.each<Obstacle>([&](entity::Entity, Obstacle& obstacle) {
        const int change = watch("at " + obstacle.at, obstacle.health, state);
        if (!change) return;
        const auto fighter = fighters_.find(obstacle.at);
        const auto look = looks.find(obstacle.at);
        const auto& model = fighter != fighters_.end() ? fighter->second : look != looks.end() ? look->second : plain;
        play(named(change == 2 ? "broken" : "struck", model), place(obstacle.at));
    });
    registry.each<Hero>([&](entity::Entity, Hero& hero) {
        if (!hero.placed) { walked_ = hero.walked; heroCooldown_ = 0.f; return; }
        const int change = watch("hero", hero.health, state);
        if (change) play(change == 2 ? "hero.death" : "hero.hurt", hero.feet);
        if (hero.cooldown > heroCooldown_ + 0.05f) play("hero.strike", hero.feet);
        heroCooldown_ = hero.cooldown;
        if (hero.walked < walked_) walked_ = hero.walked;
        if (hero.walked - walked_ >= kStep) { walked_ = hero.walked; play("hero.step", hero.feet); }
    });
    for (auto entry = watched_.begin(); entry != watched_.end();) entry = entry->second.seen ? std::next(entry) : watched_.erase(entry);

    // Now and then one of the crowd is heard.
    for (auto& [cue, wait] : voices_) {
        wait -= seconds;
        if (wait > 0.f) continue;
        const float every = float(audio_.cues.at(cue).every);
        wait = every * (0.6f + 0.8f * float(random() % 1000) / 1000.f);
        std::vector<std::pair<float, Vec3>> near; // who can be heard, the nearest first
        const auto add = [&](const Vec3& at) {
            if (const float away = distance(at, ear_); away < float(audio_.cues.at(cue).farthest)) near.emplace_back(away, at);
        };
        for (const auto i : living) {
            std::string found;
            const auto& agent = tick.npcs->agent(i);
            if (project::findCue(audio_, named("voice", modelOf(agent.placement)), &found) && found == cue) add(agent.feet);
        }
        if (tick.speakers)
            for (const auto& speaker : *tick.speakers)
                if (named("voice", speaker.model) == cue) add(speaker.at);
        if (near.empty()) continue;
        const std::size_t few = std::min(kClosest, near.size());
        std::partial_sort(near.begin(), near.begin() + std::ptrdiff_t(few), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        play(cue, near[random() % few].second);
        wait /= std::min(4.f, std::sqrt(float(near.size()))); // a crowd is never quiet
    }

    // Who strolls about says hello to the hero.
    if (tick.speakers) {
        greeted_.resize(tick.speakers->size(), 0.f);
        for (auto& wait : greeted_) wait -= seconds;
        registry.each<Hero>([&](entity::Entity, Hero& hero) {
            if (!hero.placed || hero.health <= 0.f) return;
            for (std::size_t i = 0; i < greeted_.size(); ++i) {
                const auto& speaker = (*tick.speakers)[i];
                if (greeted_[i] > 0.f || distance(speaker.at, hero.feet) > kGreetNear || !audio_.cues.count(named("greet", speaker.model))) continue;
                play(named("greet", speaker.model), speaker.at);
                greeted_[i] = kGreetPause;
            }
        });
    }

    if (!over_) registry.each<Music>([&](entity::Entity, Music& chosen) { wanted_ = chosen.track; });
    if (!menu_) music(scene_.value_or(wanted_));
}

} // namespace fuhgame::runtime
