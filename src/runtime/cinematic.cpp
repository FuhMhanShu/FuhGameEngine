#include <fuhgame/runtime/cinematic.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace fuhgame::runtime {
using fuhgl::math::Mat4;
using fuhgl::math::Vec3;
using namespace project;

namespace {
constexpr double barSlide = 400.0, captionFade = 200.0; // ms

float smooth(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }
float eased(CinematicEase ease, float t) {
    t = std::clamp(t, 0.f, 1.f);
    switch (ease) {
    case CinematicEase::Linear: return t;
    case CinematicEase::In: return t * t;
    case CinematicEase::Out: return 1.f - (1.f - t) * (1.f - t);
    case CinematicEase::Smooth: break;
    }
    return smooth(t);
}
Vec3 mixed(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
CinematicView mixed(const CinematicView& a, const CinematicView& b, float t) { return {mixed(a.eye, b.eye, t), mixed(a.look, b.look, t), a.fov + (b.fov - a.fov) * t}; }

bool resolve(const CinematicPoint& point, const CinematicStage& stage, Vec3& out, std::string& missing) {
    const Vec3 offset{float(point.offset[0]), float(point.offset[1]), float(point.offset[2])};
    Vec3 at{};
    float yaw = 0.f;
    if (point.hero) {
        if (!stage.hero) { missing = "hero"; return false; }
        at = *stage.hero;
    } else if (!point.place.empty() && (!stage.place || !stage.place(point.place, at, yaw))) { missing = point.place; return false; }
    if (point.turned) {
        const float c = std::cos(yaw), s = std::sin(yaw);
        out = at + Vec3{c * offset.x + s * offset.z, offset.y, c * offset.z - s * offset.x};
    } else out = at + offset;
    return true;
}
bool viewOf(const CinematicKey& key, const CinematicStage& stage, CinematicView& out, std::string& missing) {
    out.fov = float(key.fov);
    return resolve(key.eye, stage, out.eye, missing) && resolve(key.look, stage, out.look, missing);
}
bool viewOf(const CinematicShot& shot, double ms, const CinematicStage& stage, CinematicView& out, std::string& missing) {
    const double at = ms - shot.start;
    if (stage.calm || at >= shot.keys.back().at) return viewOf(shot.keys.back(), stage, out, missing);
    std::size_t next = 0;
    while (next < shot.keys.size() && shot.keys[next].at <= at) ++next;
    if (next == 0) return viewOf(shot.keys.front(), stage, out, missing);
    const auto &from = shot.keys[next - 1], &to = shot.keys[next];
    CinematicView a, b;
    if (!viewOf(from, stage, a, missing) || !viewOf(to, stage, b, missing)) return false;
    out = mixed(a, b, eased(from.ease, float((at - from.at) / double(to.at - from.at))));
    return true;
}
/// 0..1: comes and goes within `soft` ms at both ends of the window.
float presence(double ms, double start, double end, double soft) {
    soft = std::min(soft, (end - start) * 0.5);
    return soft <= 0.0 ? 1.f : float(std::clamp(std::min(ms - start, end - ms) / soft, 0.0, 1.0));
}

float turnBetween(float from, float to, float share) { return from + std::remainder(to - from, 6.2831853f) * share; }
/// Walks along the keys up to this moment.
bool actorAt(const CinematicActor& actor, double ms, const CinematicStage& stage, CinematicActorView& out, std::string& missing) {
    constexpr double turning = 300.0; // ms to turn into a new direction
    const double at = ms - actor.start;
    out.id = actor.id, out.model = actor.model;
    const auto placeOf = [&](const CinematicActorKey& key, Vec3& to) {
        if (!resolve(key.point, stage, to, missing)) return false;
        if (actor.ground && stage.ground) to.y = stage.ground(to.x, to.z) + float(key.point.offset[1]);
        return true;
    };
    Vec3 from{};
    if (!placeOf(actor.keys.front(), from)) return false;
    out.at = from;
    float yaw = actor.keys.front().turn ? float(*actor.keys.front().turn) * 0.017453293f : 0.f;
    bool known = actor.keys.front().turn.has_value();
    for (std::size_t i = 0; i < actor.keys.size(); ++i) {
        const auto& key = actor.keys[i];
        if (i > 0 && at < key.at) break;
        float wanted = key.turn ? float(*key.turn) * 0.017453293f : yaw;
        Vec3 to = from;
        float share = 0.f, metres = 0.f;
        if (i + 1 < actor.keys.size()) {
            if (!placeOf(actor.keys[i + 1], to)) return false;
            const Vec3 way = to - from;
            metres = std::hypot(way.x, way.z);
            if (metres > 0.05f) wanted = std::atan2(-way.x, -way.z);
            share = eased(key.ease, float((at - key.at) / double(actor.keys[i + 1].at - key.at)));
        }
        yaw = known ? turnBetween(yaw, wanted, std::clamp(float((at - key.at) / turning), 0.f, 1.f)) : wanted;
        known = true;
        out.at = mixed(from, to, share);
        out.walked += metres * share;
        from = to;
    }
    if (actor.ground && stage.ground) { // the ground between two keys is not straight
        float height = 0.f;
        for (std::size_t i = 0; i < actor.keys.size() && at >= actor.keys[i].at; ++i) height = float(actor.keys[i].point.offset[1]);
        out.at.y = stage.ground(out.at.x, out.at.z) + height;
    }
    out.yaw = std::remainder(yaw, 6.2831853f);
    if (actor.cycle > 0) {
        const double rounds = at / double(actor.cycle);
        out.round = actor.repeat ? float(rounds - std::floor(rounds)) : float(std::min(rounds, 0.999999));
    }
    return true;
}
} // namespace

// ---- The clock ---------------------------------------------------------------------------------------------------------

void CinematicClock::start(const CinematicDefinition& cinematic) {
    cinematic_ = cinematic;
    order_.resize(cinematic_.cues.size());
    std::iota(order_.begin(), order_.end(), std::size_t(0));
    std::stable_sort(order_.begin(), order_.end(), [&](std::size_t a, std::size_t b) { return cinematic_.cues[a].at < cinematic_.cues[b].at; });
    next_ = 0;
    position_ = owed_ = 0;
    state_ = State::Playing;
}

CinematicClock::Cues CinematicClock::advance(double seconds) {
    Cues out;
    if (state_ != State::Playing || !std::isfinite(seconds) || seconds < 0.0) return out;
    const std::int64_t end = std::int64_t(cinematic_.duration) * 1'000'000;
    const std::int64_t step = std::int64_t(std::llround(std::min(seconds, 3600.0) * 1e9)) + owed_;
    std::int64_t target = std::min(end, position_ + step);
    owed_ = 0;
    while (next_ < order_.size()) {
        const auto& cue = cinematic_.cues[order_[next_]];
        const std::int64_t at = std::int64_t(cue.at) * 1'000'000;
        if (at > target) break;
        if (out.size() == mostCues) { // the rest in the next step, the clock waits here
            owed_ = target - std::max(position_, at);
            target = std::max(position_, at);
            position_ = target;
            return out;
        }
        out.push_back(&cue);
        ++next_;
    }
    position_ = target;
    if (position_ >= end) state_ = State::Finished;
    return out;
}

void CinematicClock::pause(bool on) noexcept {
    if (running()) state_ = on ? State::Paused : State::Playing;
}

CinematicClock::Cues CinematicClock::skip() {
    Cues out;
    if (!running() || !cinematic_.skippable) return out;
    for (; next_ < order_.size(); ++next_)
        if (const auto& cue = cinematic_.cues[order_[next_]]; cue.required) out.push_back(&cue);
    position_ = std::int64_t(cinematic_.duration) * 1'000'000;
    owed_ = 0;
    state_ = State::Skipped;
    return out;
}

void CinematicClock::stop() noexcept { if (running()) state_ = State::Stopped; }

void CinematicClock::seek(int milliseconds) noexcept {
    if (state_ == State::Idle) return;
    position_ = std::int64_t(std::clamp(milliseconds, 0, cinematic_.duration)) * 1'000'000;
    owed_ = 0;
    next_ = 0;
    while (next_ < order_.size() && std::int64_t(cinematic_.cues[order_[next_]].at) * 1'000'000 < position_) ++next_;
    if (!running()) state_ = State::Paused;
}

// ---- The picture of a moment -------------------------------------------------------------------------------------------

CinematicFrame cinematicFrame(const CinematicDefinition& all, double ms, const CinematicStage& stage) {
    CinematicFrame out;
    if (!(ms >= 0.0) || ms >= double(all.duration)) return out;
    for (std::size_t i = 0; i < all.shots.size(); ++i) {
        const auto& shot = all.shots[i];
        if (ms < shot.start || ms >= shot.end) continue;
        CinematicView now;
        if (!viewOf(shot, ms, stage, now, out.missing)) break;
        if (!stage.calm && shot.blend > 0 && ms - shot.start < shot.blend) {
            const float share = smooth(float((ms - shot.start) / double(shot.blend)));
            CinematicView before;
            std::string ignored;
            if (i > 0 && all.shots[i - 1].end == shot.start && viewOf(all.shots[i - 1], shot.start, stage, before, ignored)) now = mixed(before, now, share);
            else out.game = 1.f - share;
        }
        if (const double left = double(all.duration) - ms; !stage.calm && all.release > 0 && left < all.release) out.game = std::max(out.game, smooth(float(1.0 - left / double(all.release))));
        out.view = now;
        break;
    }
    out.hideHero = all.hideHero;
    for (const auto& actor : all.actors) {
        if (ms < actor.start || ms >= actor.end) continue;
        CinematicActorView one;
        if (actorAt(actor, ms, stage, one, out.missing)) out.actors.push_back(std::move(one));
    }
    for (const auto& effect : all.effects) {
        if (ms < effect.start || ms >= effect.end) continue;
        CinematicEffectView one{effect.id, effect.effect, {}};
        if (effect.actor.empty()) { if (!resolve(effect.point, stage, one.at, out.missing)) continue; }
        else {
            const auto who = std::find_if(out.actors.begin(), out.actors.end(), [&](const auto& actor) { return actor.id == effect.actor; });
            if (who == out.actors.end()) continue;
            const float c = std::cos(who->yaw), s = std::sin(who->yaw), x = float(effect.point.offset[0]), z = float(effect.point.offset[2]);
            one.at = who->at + Vec3{c * x + s * z, float(effect.point.offset[1]), c * z - s * x};
        }
        out.effects.push_back(std::move(one));
    }
    for (const auto& fade : all.fades) { // one over the other
        if (ms < fade.start || ms >= fade.end) continue;
        const float alpha = float(fade.from + (fade.to - fade.from) * (ms - fade.start) / double(fade.end - fade.start)), rest = (1.f - alpha) * out.cover[3], sum = alpha + rest;
        if (sum <= 0.f) continue;
        for (std::size_t k = 0; k < 3; ++k) out.cover[k] = (float(fade.color[k]) * alpha + out.cover[k] * rest) / sum;
        out.cover[3] = sum;
    }
    out.bars = float(all.bars) * smooth(stage.calm ? 1.f : presence(ms, 0.0, double(all.duration), barSlide));
    for (const auto& caption : all.captions) {
        if (ms < caption.start || ms >= caption.end) continue;
        const bool title = caption.kind == CinematicCaptionKind::Title;
        (title ? out.title : out.subtitle) = CinematicCaptionView{caption.speaker, caption.text, presence(ms, caption.start, caption.end, title ? 3.0 * captionFade : captionFade)};
    }
    return out;
}

CinematicCamera::CinematicCamera(const fuhgl::Camera& game, const CinematicFrame& frame) : eye_(game.eye()), near_(game.zNear()), far_(game.zFar()) {
    const Mat4 seen = game.view(), lens = game.projection(1.f);
    const Vec3 gameForward = normalize(Vec3{-seen(0, 2), -seen(1, 2), -seen(2, 2)});
    const float gameFov = 2.f * std::atan(1.f / std::max(0.01f, lens(1, 1)));
    if (!frame.view) { forward_ = gameForward; fov_ = gameFov; return; }
    const float share = std::clamp(frame.game, 0.f, 1.f);
    const Vec3 way = frame.view->look - frame.view->eye;
    const Vec3 wanted = length(way) > 1e-4f ? normalize(way) : gameForward;
    eye_ = mixed(frame.view->eye, game.eye(), share);
    const Vec3 between = mixed(wanted, gameForward, share);
    forward_ = length(between) > 1e-3f ? normalize(between) : wanted; // exactly opposite: no turn is better than a broken one
    fov_ = frame.view->fov * 0.017453293f * (1.f - share) + gameFov * share;
    near_ = std::min(near_, 0.4f); // close to a face
}
Mat4 CinematicCamera::view() const {
    const Vec3 up = std::abs(forward_.y) > 0.999f ? Vec3{0.f, 0.f, -1.f} : Vec3{0.f, 1.f, 0.f};
    return fuhgl::math::lookAt(eye_, eye_ + forward_, up);
}
Mat4 CinematicCamera::projection(float aspect) const { return fuhgl::math::perspective(fov_, aspect, near_, far_); }

// ---- The host ----------------------------------------------------------------------------------------------------------

bool CinematicHost::load(const std::filesystem::path& root, const Manifest& manifest, std::string& error) {
    std::map<std::string, CinematicDefinition> all;
    for (const auto& asset : manifest.assets)
        if (isCinematicPath(asset.path) && !loadCinematic(root, manifest, asset.id, all[asset.id], error)) return false;
    all_ = std::move(all);
    return true;
}

void CinematicHost::begin(entity::Registry& registry, Output& out) {
    while (!clock_.running() && !waiting_.empty()) {
        current_ = waiting_.front();
        waiting_.pop_front();
        const auto found = all_.find(current_);
        if (found == all_.end()) { registry.emplace<CinematicEnded>(registry.create(), CinematicEnded{current_, 0, CinematicOutcome::Failed}); continue; }
        clock_.start(found->second);
        ++run_;
        hint_ = 0.0;
        skip_ = false;
        if (found->second.once && seen_.count(current_)) { // known already: only what the game needs
            for (const auto& cue : found->second.cues)
                if (cue.required) registry.emplace<CinematicEvent>(registry.create(), CinematicEvent{current_, cue.name, run_, true}), out.rules.emplace_back("cinematic_event", cue.name);
            clock_.stop();
            end(registry, CinematicOutcome::Skipped, out);
        }
    }
}

void CinematicHost::carryOut(entity::Registry& registry, const CinematicClock::Cues& cues, bool skipped, Output& out) {
    for (const auto* cue : cues) switch (cue->kind) {
    case CinematicCueKind::Event: registry.emplace<CinematicEvent>(registry.create(), CinematicEvent{current_, cue->name, run_, skipped}), out.rules.emplace_back("cinematic_event", cue->name); break;
    case CinematicCueKind::Sound: out.sounds.push_back({cue->name, cue->place}); break;
    case CinematicCueKind::Music: out.music = cue->name, out.musicFade = float(cue->fade) / 1000.f; break;
    }
}

void CinematicHost::end(entity::Registry& registry, CinematicOutcome outcome, Output& out) {
    registry.emplace<CinematicEnded>(registry.create(), CinematicEnded{current_, run_, outcome});
    out.ended = true;
    out.rules.emplace_back("cinematic_end", current_);
    if (outcome == CinematicOutcome::Finished || outcome == CinematicOutcome::Skipped) seen_.insert(current_);
    out.music.reset();
    hint_ = 0.0;
    skip_ = false;
}

CinematicHost::Output CinematicHost::step(entity::Registry& registry, double seconds) {
    Output out;
    std::vector<entity::Entity> done;
    registry.each<PlayCinematic>([&](entity::Entity entity, PlayCinematic& wish) { asked_.push_back(wish.cinematic), done.push_back(entity); });
    bool stop = false;
    registry.each<StopCinematic>([&](entity::Entity entity, StopCinematic&) { stop = true, done.push_back(entity); });
    for (const auto entity : done) registry.destroy(entity);
    for (auto& id : asked_) {
        if (waiting_.size() < mostWaiting) waiting_.push_back(std::move(id));
        else registry.emplace<CinematicEnded>(registry.create(), CinematicEnded{std::move(id), 0, CinematicOutcome::Failed});
    }
    asked_.clear();
    if (stop && clock_.running()) {
        clock_.stop();
        end(registry, CinematicOutcome::Stopped, out);
        return out;
    }
    if (!clock_.running()) { // the first picture of a scene shows its first moment
        begin(registry, out);
        if (!clock_.running()) return out;
        if (!skipAll_ || !skippable()) { carryOut(registry, clock_.advance(0.0), false, out); return out; }
        skip_ = true;
    }
    if (skip_) {
        carryOut(registry, clock_.skip(), true, out);
        out.sounds.clear();
        end(registry, CinematicOutcome::Skipped, out);
        return out;
    }
    hint_ = std::max(0.0, hint_ - seconds);
    carryOut(registry, clock_.advance(seconds), false, out);
    if (clock_.state() == CinematicClock::State::Finished) end(registry, CinematicOutcome::Finished, out);
    return out;
}

bool CinematicHost::press() {
    if (!playing()) return false;
    if (!skippable()) return true;
    if (hint_ > 0.0) skip_ = true;
    hint_ = hintSeconds;
    return true;
}

CinematicFrame CinematicHost::frame(const CinematicStage& stage, double ahead) const {
    if (!playing()) return {};
    const double last = double(clock_.cinematic().duration) - 0.001; // never beyond the end before the step that ends it
    return cinematicFrame(clock_.cinematic(), std::min(last, clock_.milliseconds() + (clock_.state() == CinematicClock::State::Playing ? std::max(0.0, ahead) * 1000.0 : 0.0)), stage);
}

} // namespace fuhgame::runtime
