#pragma once

/// @file model_marks.hpp
/// @brief Plays the marks of animated models (project::ModelMark) and keeps
/// effects at moving things (VFX-D). GL-free, shared by Player and PlaySession.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/project/model_mesh.hpp>
#include <fuhgame/runtime/effect_pool.hpp>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// How a figure stands in this tick.
struct FigurePose {
    fuhgl::math::Vec3 position{};
    float yaw = 0.f; ///< radians; 0 looks along -Z
    fuhgl::math::Vec3 scale{1.f, 1.f, 1.f};
    std::size_t frame = 0; ///< shown frame of its model
};
/// The pose of something that stands upright at a transform.
FigurePose poseOf(const fuhgl::math::Mat4& transform, std::size_t frame);
/// A body part of the figure in the world, plus `offset` turned with the figure.
/// Without a socket, or with one the model does not have: its feet.
fuhgl::math::Vec3 socketPoint(const std::vector<project::ModelSocket>& sockets, const std::string& socket, const FigurePose& pose,
                              const fuhgl::math::Vec3& offset = {});

/// Every tick: show() each figure whose model has marks, then finish(). A mark
/// fires once when its frame is reached or passed, also when the clip starts
/// over; a held frame (hit stop) fires nothing twice. Effects that follow run
/// out where they are, at most `runOut` steps, when their figure is gone or
/// changes to a clip without marks. Never changes rules, health or movement.
class ModelMarks {
public:
    static constexpr int runOut = 30; ///< half a second
    struct Model { ///< borrowed until finish(); `marks` also tells two clips apart
        const std::vector<project::ModelMark>* marks = nullptr;
        const std::vector<project::ModelSocket>* sockets = nullptr;
        std::size_t frames = 0;
    };
    void show(const std::string& figure, const Model& look, const FigurePose& pose);
    /// Start effects while the pool runs fewer than `room` instances, move the
    /// following ones and forget figures that were not shown. Sounds become
    /// PlaySound entities. Without a pool (effects off) only sounds play.
    void finish(entity::Registry& registry, EffectPool* pool, std::size_t room);
    /// The pool was cleared (level change, effects switched off).
    void clear() { figures_.clear(); following_.clear(); fired_.clear(); }
    std::size_t played() const noexcept { return played_; } ///< effects started so far

private:
    struct Figure { const void* clip = nullptr; std::size_t frame = 0; bool shown = false; Model look; FigurePose pose; };
    struct Fired { const project::ModelMark* mark; std::string figure; fuhgl::math::Vec3 at; };
    struct Following { EffectHandle handle; std::string figure, socket; fuhgl::math::Vec3 offset; int alone = 0; };
    std::map<std::string, Figure> figures_;
    std::vector<Fired> fired_;
    std::vector<Following> following_;
    std::size_t played_ = 0;
};

/// Effects of rules and quests stay at their placement while it moves (a barrel
/// that rolls away, a lift).
class AnchoredEffects {
public:
    using Locate = std::function<bool(const std::string& placement, fuhgl::math::Vec3& at)>;
    void add(EffectHandle handle, std::string placement) { if (handle && !placement.empty()) effects_.push_back({handle, std::move(placement)}); }
    void update(EffectPool& pool, const Locate& locate);
    void clear() { effects_.clear(); }
    std::size_t count() const noexcept { return effects_.size(); }
private:
    std::vector<std::pair<EffectHandle, std::string>> effects_;
};

} // namespace fuhgame::runtime
