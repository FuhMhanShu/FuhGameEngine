#include <fuhgame/runtime/model_marks.hpp>

#include <fuhgame/runtime/game_sounds.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
using fuhgl::math::Vec3;
namespace {
Vec3 turned(const Vec3& v, float yaw) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {c * v.x + s * v.z, v.y, c * v.z - s * v.x};
}
std::size_t frameOf(const project::ModelMark& mark, std::size_t frames) {
    return std::min(frames - 1, std::size_t(mark.at * double(frames) + 1e-6));
}
} // namespace

FigurePose poseOf(const fuhgl::math::Mat4& m, std::size_t frame) {
    const auto size = [&](int column) { return std::sqrt(m(column, 0) * m(column, 0) + m(column, 1) * m(column, 1) + m(column, 2) * m(column, 2)); };
    return {{m(3, 0), m(3, 1), m(3, 2)}, std::atan2(m(2, 0), m(2, 2)), {size(0), size(1), size(2)}, frame};
}

Vec3 socketPoint(const std::vector<project::ModelSocket>& sockets, const std::string& socket, const FigurePose& pose, const Vec3& offset) {
    Vec3 local = offset;
    if (!socket.empty()) for (const auto& place : sockets) if (place.name == socket && !place.frames.empty()) {
        const auto& at = place.frames[std::min(pose.frame, place.frames.size() - 1)].at;
        local = Vec3{at[0], at[1], at[2]} + offset;
        break;
    }
    return pose.position + turned({local.x * pose.scale.x, local.y * pose.scale.y, local.z * pose.scale.z}, pose.yaw);
}

void ModelMarks::show(const std::string& name, const Model& look, const FigurePose& pose) {
    if (!look.marks || look.marks->empty() || look.frames == 0) return;
    const auto [found, fresh] = figures_.try_emplace(name);
    auto& figure = found->second;
    // Where the clip stood before: a new clip begins before its first frame,
    // a figure that just appeared may be anywhere in its walk.
    const bool begins = figure.clip != look.marks;
    const long now = long(std::min(pose.frame, look.frames - 1));
    const long last = begins ? (fresh && now * 4 >= long(look.frames) ? now : -1) : long(figure.frame);
    figure.clip = look.marks, figure.frame = std::size_t(now), figure.shown = true, figure.look = look, figure.pose = pose;
    for (const auto& mark : *look.marks) {
        const long at = long(frameOf(mark, look.frames));
        if (now >= last ? at > last && at <= now : at > last || at <= now)
            fired_.push_back({&mark, name, {}});
    }
    for (auto& fired : fired_) if (fired.figure == name)
        fired.at = socketPoint(look.sockets ? *look.sockets : std::vector<project::ModelSocket>{}, fired.mark->socket, pose,
                               {float(fired.mark->offset[0]), float(fired.mark->offset[1]), float(fired.mark->offset[2])});
}

void ModelMarks::finish(entity::Registry& registry, EffectPool* pool, std::size_t room) {
    if (pool) {
        for (auto one = following_.begin(); one != following_.end();) {
            const auto figure = figures_.find(one->figure);
            const bool there = figure != figures_.end() && figure->second.shown;
            if (there) {
                one->alone = 0;
                const auto& now = figure->second;
                const auto at = socketPoint(now.look.sockets ? *now.look.sockets : std::vector<project::ModelSocket>{}, one->socket, now.pose, one->offset);
                if (pool->move(one->handle, {at.x, at.y, at.z})) { ++one; continue; }
            } else if (++one->alone <= runOut && pool->active(one->handle)) { ++one; continue; }
            else pool->stop(one->handle);
            one = following_.erase(one);
        }
    } else following_.clear();
    std::string ignored; // a missing effect never stops the game
    for (const auto& fired : fired_) {
        const auto& mark = *fired.mark;
        if (pool && !mark.effect.empty() && pool->activeCount() < room) {
            EffectHandle handle;
            if (pool->start(mark.effect, {fired.at.x, fired.at.y, fired.at.z}, handle, ignored)) {
                ++played_;
                if (mark.follow) following_.push_back({handle, fired.figure, mark.socket, {float(mark.offset[0]), float(mark.offset[1]), float(mark.offset[2])}});
            }
        }
        if (!mark.sound.empty()) registry.emplace<PlaySound>(registry.create(), PlaySound{mark.sound, {}, fired.at});
    }
    fired_.clear();
    for (auto figure = figures_.begin(); figure != figures_.end();)
        if (std::exchange(figure->second.shown, false)) { figure->second.look = {}; ++figure; }
        else figure = figures_.erase(figure);
}

void AnchoredEffects::update(EffectPool& pool, const Locate& locate) {
    effects_.erase(std::remove_if(effects_.begin(), effects_.end(), [&](const auto& effect) {
        Vec3 at;
        return !pool.active(effect.first) || !locate(effect.second, at) || !pool.move(effect.first, {at.x, at.y, at.z});
    }), effects_.end());
}

} // namespace fuhgame::runtime
