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
CinematicView mixed(const CinematicView& a, const CinematicView& b, float t) { const auto between = [t](float from, float to) { return from + (to - from) * t; };
    return {mixed(a.eye, b.eye, t), mixed(a.look, b.look, t), between(a.fov, b.fov), between(a.blur, b.blur), between(a.focus, b.focus)};
}
/// A round way through points that are passed at these times (cubic Hermite, slopes from the neighbours as Catmull and Rom did 1974).
Vec3 rounded(const Vec3* before, Vec3 a, Vec3 b, const Vec3* after, double timeBefore, double timeA, double timeB, double timeAfter, float t) {
    const float span = float(timeB - timeA);
    const Vec3 out = (b - (before ? *before : a)) * (span / float(timeB - (before ? timeBefore : timeA)));
    const Vec3 in = ((after ? *after : b) - a) * (span / float((after ? timeAfter : timeB) - timeA));
    const float t2 = t * t, t3 = t2 * t;
    return a * (2.f * t3 - 3.f * t2 + 1.f) + out * (t3 - 2.f * t2 + t) + b * (3.f * t2 - 2.f * t3) + in * (t3 - t2);
}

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
    if (!resolve(key.eye, stage, out.eye, missing) || !resolve(key.look, stage, out.look, missing)) return false;
    out.blur = float(key.blur);
    out.focus = key.focus > 0.0 ? float(key.focus) : length(out.look - out.eye);
    return true;
}
bool pathOf(const CinematicShot& shot, double ms, const CinematicStage& stage, CinematicView& out, std::string& missing) {
    const double at = ms - shot.start;
    if (stage.calm || at >= shot.keys.back().at) return viewOf(shot.keys.back(), stage, out, missing);
    std::size_t next = 0;
    while (next < shot.keys.size() && shot.keys[next].at <= at) ++next;
    if (next == 0) return viewOf(shot.keys.front(), stage, out, missing);
    const auto &from = shot.keys[next - 1], &to = shot.keys[next];
    CinematicView a, b;
    if (!viewOf(from, stage, a, missing) || !viewOf(to, stage, b, missing)) return false;
    const float share = eased(from.ease, float((at - from.at) / double(to.at - from.at)));
    out = mixed(a, b, share);
    if (shot.path == CinematicPath::Curve) {
        CinematicView before, after;
        const bool first = next == 1, last = next + 1 == shot.keys.size();
        if ((!first && !viewOf(shot.keys[next - 2], stage, before, missing)) || (!last && !viewOf(shot.keys[next + 1], stage, after, missing))) return false;
        const double t0 = first ? 0.0 : shot.keys[next - 2].at, t3 = last ? 0.0 : shot.keys[next + 1].at;
        out.eye = rounded(first ? nullptr : &before.eye, a.eye, b.eye, last ? nullptr : &after.eye, t0, from.at, to.at, t3, share);
        out.look = rounded(first ? nullptr : &before.look, a.look, b.look, last ? nullptr : &after.look, t0, from.at, to.at, t3, share);
    }
    return true;
}
bool viewOf(const CinematicShot& shot, double ms, const CinematicStage& stage, CinematicView& out, std::string& missing) {
    if (!pathOf(shot, ms, stage, out, missing)) return false;
    if (shot.avoid && stage.sight) { // in front of the wall, but never into the face
        const Vec3 way = out.eye - out.look;
        const float far = length(way);
        constexpr float skin = 0.3f, nearest = 0.6f;
        if (const float open = std::clamp(stage.sight(out.look, out.eye), 0.f, 1.f); open < 1.f && far > nearest) {
            const float now = std::clamp(open * far - skin, nearest, far);
            out.focus = std::max(0.1f, out.focus - (far - now));
            out.eye = out.look + way * (now / far);
        }
    }
    return true;
}
/// The two keys around a moment and the share of the second; before the first and after the last one it stands still.
template <class Key> std::pair<const Key*, const Key*> around(const std::vector<Key>& keys, double ms, double& share) {
    std::size_t next = 0;
    while (next < keys.size() && keys[next].at <= ms) ++next;
    share = 0.0;
    if (next == 0) return {&keys.front(), &keys.front()};
    if (next == keys.size()) return {&keys.back(), &keys.back()};
    share = (ms - keys[next - 1].at) / double(keys[next].at - keys[next - 1].at);
    return {&keys[next - 1], &keys[next]};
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
    const auto pose = [&](const std::string& model, int cycle, double since) {
        CinematicPose one{model, out.walked, {}, actor.repeat || cycle <= 0};
        if (cycle > 0) {
            const double rounds = since / double(cycle);
            one.round = actor.repeat ? float(rounds - std::floor(rounds)) : float(std::min(rounds, 0.999999));
        }
        return one;
    };
    std::string model = actor.model;
    int cycle = actor.cycle;
    double began = 0.0;
    for (const auto& key : actor.keys) { // the last change of movement up to now
        if (at < key.at) break;
        if (key.model.empty()) continue;
        out.share = key.blend > 0 ? smooth(float((at - key.at) / key.blend)) : 1.f;
        if (out.share < 1.f) out.before = pose(model, cycle, at - began); // the old one goes on while it fades
        model = key.model, cycle = key.cycle.value_or(0), began = key.at;
    }
    static_cast<CinematicPose&>(out) = pose(model, cycle, at - began);
    return true;
}
} // namespace

// ---- The clock ---------------------------------------------------------------------------------------------------------

void CinematicClock::start(const CinematicDefinition& cinematic) {
    cinematic_ = cinematic;
    order_.resize(cinematic_.cues.size());
    std::iota(order_.begin(), order_.end(), std::size_t(0));
    std::stable_sort(order_.begin(), order_.end(), [&](std::size_t a, std::size_t b) { return cinematic_.cues[a].at < cinematic_.cues[b].at; });
    next_ = asked_ = 0;
    asking_ = false;
    position_ = owed_ = 0;
    state_ = State::Playing;
}
void CinematicClock::resume(const CinematicDefinition& cinematic, std::int64_t nanoseconds, std::size_t next, std::size_t decided) {
    start(cinematic);
    position_ = std::clamp<std::int64_t>(nanoseconds, 0, std::int64_t(cinematic_.duration) * 1'000'000);
    next_ = std::min(next, order_.size());
    asked_ = std::min(decided, cinematic_.choices.size());
}
void CinematicClock::choose() noexcept {
    if (!choice()) return;
    asking_ = false;
    ++asked_;
}

CinematicClock::Cues CinematicClock::advance(double seconds) {
    Cues out;
    if (state_ != State::Playing || asking_ || !std::isfinite(seconds) || seconds < 0.0) return out;
    const std::int64_t end = std::int64_t(cinematic_.duration) * 1'000'000;
    const std::int64_t step = std::int64_t(std::llround(std::min(seconds, 3600.0) * 1e9)) + owed_;
    std::int64_t target = std::min(end, position_ + step);
    const std::int64_t stop = asked_ < cinematic_.choices.size() ? std::int64_t(cinematic_.choices[asked_].at) * 1'000'000 : end + 1;
    target = std::min(target, stop); // what lies beyond a choice waits until it is made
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
    if (position_ >= stop) asking_ = true;
    else if (position_ >= end) state_ = State::Finished;
    return out;
}

void CinematicClock::pause(bool on) noexcept {
    if (running()) state_ = on ? State::Paused : State::Playing;
}

CinematicClock::Cues CinematicClock::skip() {
    Cues out;
    if (!running() || asking_ || !cinematic_.skippable) return out;
    const bool choice = asked_ < cinematic_.choices.size();
    for (; next_ < order_.size(); ++next_) {
        const auto& cue = cinematic_.cues[order_[next_]];
        if (choice && cue.at > cinematic_.choices[asked_].at) break;
        if (cue.required) out.push_back(&cue);
    }
    if (choice) { // nobody decides for the player
        position_ = std::int64_t(cinematic_.choices[asked_].at) * 1'000'000;
        owed_ = 0;
        asking_ = true;
        return out;
    }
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
    next_ = asked_ = 0;
    asking_ = false;
    while (asked_ < cinematic_.choices.size() && std::int64_t(cinematic_.choices[asked_].at) * 1'000'000 < position_) ++asked_;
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
    const auto beside = [&](const std::string& actor, const CinematicPoint& point, Vec3& at) { // turned with him
        const auto who = std::find_if(out.actors.begin(), out.actors.end(), [&](const auto& one) { return one.id == actor; });
        if (who == out.actors.end()) return false;
        const float c = std::cos(who->yaw), s = std::sin(who->yaw), x = float(point.offset[0]), z = float(point.offset[2]);
        at = who->at + Vec3{c * x + s * z, float(point.offset[1]), c * z - s * x};
        return true;
    };
    for (const auto& effect : all.effects) {
        if (ms < effect.start || ms >= effect.end) continue;
        CinematicEffectView one{effect.id, effect.effect, {}};
        if (effect.actor.empty()) { if (!resolve(effect.point, stage, one.at, out.missing)) continue; }
        else {
            if (!beside(effect.actor, effect.point, one.at)) continue;
        }
        out.effects.push_back(std::move(one));
    }
    for (const auto& light : all.lights) {
        if (ms < light.start || ms >= light.end) continue;
        CinematicLightView one;
        if (light.actor.empty()) { if (!resolve(light.point, stage, one.at, out.missing)) continue; }
        else if (!beside(light.actor, light.point, one.at)) continue;
        one.color = {float(light.color[0]), float(light.color[1]), float(light.color[2])};
        one.intensity = float(light.intensity) * smooth(presence(ms, light.start, light.end, light.soft));
        one.range = float(light.range);
        out.lights.push_back(one);
    }
    if (!all.sky.empty()) {
        double share = 0.0;
        const auto [from, to] = around(all.sky, ms, share);
        CinematicSky now = *from;
        for (auto value : {&CinematicSky::light, &CinematicSky::hour, &CinematicSky::rain, &CinematicSky::clouds, &CinematicSky::storm, &CinematicSky::fog})
            if (now.*value && to->*value) now.*value = *(from->*value) + (*(to->*value) - *(from->*value)) * share;
        out.sky = now;
    }
    if (!all.looks.empty()) {
        double share = 0.0;
        const auto [from, to] = around(all.looks, ms, share);
        CinematicLook now = *from;
        for (auto value : {&CinematicLook::exposure, &CinematicLook::glow, &CinematicLook::vignette, &CinematicLook::grain}) now.*value = from->*value + (to->*value - from->*value) * share;
        out.look = now;
    }
    for (const auto& picture : all.pictures) {
        if (ms < picture.start || ms >= picture.end) continue;
        const double t = stage.calm ? 1.0 : double(eased(picture.ease, float((ms - picture.start) / double(picture.end - picture.start))));
        const auto between = [t](double a, double b) { return float(a + (b - a) * t); };
        out.pictures.push_back({picture.id, picture.picture, picture.fit, between(picture.from.x, picture.to.x), between(picture.from.y, picture.to.y), between(picture.from.size, picture.to.size), smooth(presence(ms, picture.start, picture.end, picture.soft))});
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

PoseFrames poseFrames(const CinematicPose& pose, std::size_t frames, float stride) {
    if (frames < 2) return {};
    const float round = pose.round ? *pose.round : stride > 0.f ? pose.walked / stride - std::floor(pose.walked / stride) : 0.f;
    const float at = std::clamp(round, 0.f, 1.f) * float(frames);
    PoseFrames out;
    out.first = std::min(frames - 1, std::size_t(at));
    out.second = out.first + 1 < frames ? out.first + 1 : pose.repeat ? 0 : out.first;
    out.share = std::clamp(at - float(out.first), 0.f, 1.f);
    return out;
}
bool blendPoses(const fuhgl::render::MeshData& from, const fuhgl::render::MeshData& to, float share, fuhgl::render::MeshData& output) {
    constexpr std::size_t n = fuhgl::render::MeshData::kFloatsPerVertex;
    if (from.vertices.size() != to.vertices.size() || from.indices.size() != to.indices.size() || from.vertices.empty()) return false;
    output.indices = from.indices;
    output.vertices = from.vertices; // colours and texture stay
    for (std::size_t v = 0; v + n <= from.vertices.size(); v += n) {
        float* out = output.vertices.data() + v;
        for (std::size_t k = 0; k < 6; ++k) out[k] += (to.vertices[v + k] - out[k]) * share;
        const float length = std::sqrt(out[3] * out[3] + out[4] * out[4] + out[5] * out[5]);
        if (length > 1e-4f) for (std::size_t k = 3; k < 6; ++k) out[k] /= length;
    }
    return true;
}

std::set<std::string> cinematicPlaces(const CinematicDefinition& all) {
    std::set<std::string> out;
    const auto add = [&](const CinematicPoint& point) { if (point.hero) out.insert("hero"); else if (!point.place.empty()) out.insert(point.place); };
    for (const auto& shot : all.shots) for (const auto& key : shot.keys) add(key.eye), add(key.look);
    for (const auto& actor : all.actors) for (const auto& key : actor.keys) add(key.point);
    for (const auto& effect : all.effects) if (effect.actor.empty()) add(effect.point);
    for (const auto& light : all.lights) if (light.actor.empty()) add(light.point);
    return out;
}
std::set<std::pair<std::string, std::string>> cinematicAssets(const CinematicDefinition& all) {
    std::set<std::pair<std::string, std::string>> out;
    for (const auto& actor : all.actors) {
        out.emplace("model", actor.model);
        for (const auto& key : actor.keys) if (!key.model.empty()) out.emplace("model", key.model);
    }
    for (const auto& effect : all.effects) out.emplace("effect", effect.effect);
    for (const auto& picture : all.pictures) out.emplace("picture", picture.picture);
    for (const auto& cue : all.cues)
        if (cue.kind != CinematicCueKind::Event && !cue.name.empty()) out.emplace(cue.kind == CinematicCueKind::Music ? "music" : "sound", cue.name);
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
        current_ = waiting_.front().id;
        again_ = waiting_.front().again;
        waiting_.pop_front();
        const auto found = all_.find(current_);
        if (found == all_.end()) {
            if (!again_) registry.emplace<CinematicEnded>(registry.create(), CinematicEnded{current_, 0, CinematicOutcome::Failed});
            continue;
        }
        clock_.start(found->second);
        if (!again_) ++run_;
        hint_ = drift_ = 0.0;
        skip_ = false;
        marked_ = 0;
        chosen_.reset(), track_.reset();
        if (!again_ && found->second.once && seen_.count(current_)) { // known already: only what the game needs
            for (const auto& cue : found->second.cues)
                if (cue.required) registry.emplace<CinematicEvent>(registry.create(), CinematicEvent{current_, cue.name, run_, true}), out.rules.emplace_back("cinematic_event", cue.name);
            clock_.stop();
            end(registry, CinematicOutcome::Skipped, out);
        }
    }
}

void CinematicHost::carryOut(entity::Registry& registry, const CinematicClock::Cues& cues, bool skipped, Output& out) {
    for (const auto* cue : cues) switch (cue->kind) {
    case CinematicCueKind::Event:
        if (!again_) registry.emplace<CinematicEvent>(registry.create(), CinematicEvent{current_, cue->name, run_, skipped}), out.rules.emplace_back("cinematic_event", cue->name);
        break;
    case CinematicCueKind::Sound: out.sounds.push_back({cue->name, cue->place}); break;
    case CinematicCueKind::Voice: out.voices.push_back({cue->name, cue->place}), out.duck = float(clock_.cinematic().duck); break;
    case CinematicCueKind::Music: track_ = out.music = cue->name, out.musicFade = float(cue->fade) / 1000.f; break;
    }
}

void CinematicHost::end(entity::Registry& registry, CinematicOutcome outcome, Output& out) {
    out.ended = true;
    if (!again_) {
        registry.emplace<CinematicEnded>(registry.create(), CinematicEnded{current_, run_, outcome});
        out.rules.emplace_back("cinematic_end", current_);
        if (outcome == CinematicOutcome::Finished || outcome == CinematicOutcome::Skipped) {
            seen_.insert(current_);
            if (const auto& all = clock_.cinematic(); all.menu || !all.level.empty()) out.next = Output::Next{all.level, all.at, all.menu};
        }
    }
    out.music.reset();
    out.voices.clear();
    hint_ = drift_ = 0.0;
    skip_ = again_ = false;
    chosen_.reset(), track_.reset();
}

CinematicHost::Output CinematicHost::step(entity::Registry& registry, double seconds) {
    Output out;
    std::vector<entity::Entity> done;
    registry.each<PlayCinematic>([&](entity::Entity entity, PlayCinematic& wish) { asked_.push_back({wish.cinematic, false}), done.push_back(entity); });
    bool stop = false;
    registry.each<StopCinematic>([&](entity::Entity entity, StopCinematic&) { stop = true, done.push_back(entity); });
    for (const auto entity : done) registry.destroy(entity);
    for (auto& wish : asked_) {
        if (waiting_.size() < mostWaiting) waiting_.push_back(std::move(wish));
        else if (!wish.again) registry.emplace<CinematicEnded>(registry.create(), CinematicEnded{std::move(wish.id), 0, CinematicOutcome::Failed});
    }
    asked_.clear();
    if (std::exchange(resumed_, false)) out.music = track_; // the music of a restored scene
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
    if (chosen_) {
        if (const auto* choice = clock_.choice(); choice && !again_) {
            const auto& event = choice->options[std::size_t(*chosen_)].event;
            registry.emplace<CinematicEvent>(registry.create(), CinematicEvent{current_, event, run_, false});
            out.rules.emplace_back("cinematic_event", event);
        }
        clock_.choose();
        chosen_.reset();
        marked_ = 0;
    }
    if (std::exchange(skip_, false)) {
        carryOut(registry, clock_.skip(), true, out);
        out.sounds.clear(), out.voices.clear();
        hint_ = 0.0;
        if (!clock_.running()) end(registry, CinematicOutcome::Skipped, out);
        else out.silence = true; // stopped at a choice
        return out;
    }
    hint_ = std::max(0.0, hint_ - seconds);
    if (std::abs(drift_) > 0.04) seconds = std::max(0.0, seconds + std::clamp(drift_, -0.05 * seconds, 0.05 * seconds)); // 40 ms: below that nobody notices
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

bool CinematicHost::mark(int option) noexcept {
    const auto* choice = clock_.choice();
    if (!choice) return false;
    const int count = int(choice->options.size());
    marked_ = ((option % count) + count) % count;
    return true;
}
bool CinematicHost::choose(int option) {
    const auto* choice = clock_.choice();
    if (!choice || option >= int(choice->options.size())) return false;
    chosen_ = option < 0 ? marked_ : option;
    return true;
}

void CinematicHost::playAgain(const std::string& id) { asked_.push_back({id, true}); }
std::vector<std::string> CinematicHost::replays(const CinematicStage& stage) const {
    std::vector<std::string> out;
    for (const auto& [id, one] : all_) {
        if (!one.replay || !seen_.count(id)) continue;
        const auto places = cinematicPlaces(one);
        const bool there = std::all_of(places.begin(), places.end(), [&](const std::string& place) {
            Vec3 at{};
            float yaw = 0.f;
            return place == "hero" ? stage.hero.has_value() : stage.place && stage.place(place, at, yaw);
        });
        if (there) out.push_back(id);
    }
    return out;
}

fuhglgraphics::io::Json CinematicHost::snapshot() const {
    using fuhglgraphics::io::Json;
    Json out;
    if (!playing() || again_) return out;
    const auto number = [](double value) { Json to; to.type = Json::Type::Number; to.number = value; return to; };
    const auto words = [](const std::string& value) { Json to; to.type = Json::Type::String; to.str = value; return to; };
    out.type = Json::Type::Object;
    out.obj["cinematic"] = words(current_);
    out.obj["nanoseconds"] = number(double(clock_.nanoseconds())); // at most an hour: exact
    out.obj["done"] = number(double(clock_.done()));
    out.obj["decided"] = number(double(clock_.decided()));
    out.obj["run"] = number(double(run_));
    if (track_) out.obj["music"] = words(*track_);
    Json waiting;
    waiting.type = Json::Type::Array;
    for (const auto& wish : waiting_) if (!wish.again) waiting.arr.push_back(words(wish.id));
    out.obj["waiting"] = std::move(waiting);
    return out;
}
bool CinematicHost::restore(const fuhglgraphics::io::Json& value, std::string& error) {
    if (value.isNull()) return true;
    const auto whole = [&](const char* name, double most) -> std::optional<double> {
        if (!value.contains(name) || !value.at(name).isNumber()) return std::nullopt;
        const double number = value.at(name).number;
        return std::isfinite(number) && number >= 0.0 && number <= most && number == std::floor(number) ? std::optional<double>(number) : std::nullopt;
    };
    if (!value.isObject() || !value.contains("cinematic") || !value.at("cinematic").isString()) { error = "Save game: broken scene"; return false; }
    const auto at = whole("nanoseconds", 4e12), next = whole("done", 4096), decided = whole("decided", 4096), run = whole("run", 9e15);
    if (!at || !next || !decided || !run) { error = "Save game: broken scene"; return false; }
    const auto found = all_.find(value.at("cinematic").str);
    if (found == all_.end()) return true; // the scene is gone: the game goes on without it
    current_ = found->first;
    run_ = std::uint64_t(*run);
    clock_.resume(found->second, std::int64_t(*at), std::size_t(*next), std::size_t(*decided));
    waiting_.clear();
    if (value.contains("waiting") && value.at("waiting").isArray())
        for (const auto& one : value.at("waiting").arr) if (one.isString() && waiting_.size() < mostWaiting) waiting_.push_back({one.str, false});
    track_.reset();
    if (value.contains("music") && value.at("music").isString()) track_ = value.at("music").str;
    resumed_ = true;
    again_ = skip_ = false;
    hint_ = drift_ = 0.0;
    marked_ = 0;
    chosen_.reset();
    return true;
}

CinematicFrame CinematicHost::frame(const CinematicStage& stage, double ahead) const {
    if (!playing()) return {};
    const double last = double(clock_.cinematic().duration) - 0.001; // never beyond the end before the step that ends it
    const bool runs = clock_.state() == CinematicClock::State::Playing && !choosing();
    auto out = cinematicFrame(clock_.cinematic(), std::min(last, clock_.milliseconds() + (runs ? std::max(0.0, ahead) * 1000.0 : 0.0)), stage);
    if (const auto* choice = clock_.choice()) {
        for (const auto& option : choice->options) out.options.push_back(option.text);
        out.option = marked_;
    }
    return out;
}

} // namespace fuhgame::runtime
