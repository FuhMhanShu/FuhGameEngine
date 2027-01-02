#pragma once

/// @file cinematic.hpp
/// @brief Plays a project::CinematicDefinition (CIN-03 to 05, 11, 12): the clock with its cues, the picture of one moment and the
/// small entities with which a game starts a scene and hears of it. GL-free; the Player draws it (HudRenderer::drawCinematic).

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/project/cinematic.hpp>
#include <fuhgl/cam/camera.hpp>

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <optional>
#include <string>
#include <vector>

namespace fuhgame::runtime {

// ---- What a game module uses ------------------------------------------------------------------------------------------

/// Asks the host for a scene by its asset ID. The host destroys the entity. While one plays, further ones wait in line.
struct PlayCinematic {
    std::string cinematic;
};
/// Ends the running scene at once, e.g. because the hero was attacked. The host destroys the entity.
struct StopCinematic {};
/// An "event" cue was reached. The module destroys it. A scene that holds the world hands them over right after its end.
struct CinematicEvent {
    std::string cinematic, event;
    std::uint64_t run = 0;    ///< counts the scenes of a level from 1: with `event` unique
    bool skipped = false;     ///< sent late, because the player skipped before it
};
enum class CinematicOutcome { Finished, Skipped, Stopped, Failed };
/// The scene is over, sent exactly once per PlayCinematic and after its last event. The module destroys it.
struct CinematicEnded {
    std::string cinematic;
    std::uint64_t run = 0;    ///< 0 = it never began (unknown asset)
    CinematicOutcome outcome = CinematicOutcome::Finished;
};

// ---- The clock ---------------------------------------------------------------------------------------------------------

/// Runs through one scene in whole nanoseconds. The same cues in the same order at every frame rate.
class CinematicClock {
public:
    enum class State { Idle, Playing, Paused, Finished, Skipped, Stopped };
    static constexpr std::size_t mostCues = 64; ///< per advance(); what is left follows in the next one, nothing is lost
    using Cues = std::vector<const project::CinematicCue*>;

    void start(const project::CinematicDefinition& cinematic);
    /// Cues reached by this step, in order. The clock waits at the last one if there are more than `mostCues`.
    Cues advance(double seconds);
    void pause(bool on) noexcept;
    /// Jumps to the end and returns the required events that did not happen yet. Nothing, if the scene cannot be skipped.
    Cues skip();
    void stop() noexcept;
    /// Only for previews: shows another moment. Cues in between are not sent, those after it come (again).
    void seek(int milliseconds) noexcept;

    State state() const noexcept { return state_; }
    bool running() const noexcept { return state_ == State::Playing || state_ == State::Paused; }
    double milliseconds() const noexcept { return double(position_) / 1e6; }
    const project::CinematicDefinition& cinematic() const noexcept { return cinematic_; }
private:
    project::CinematicDefinition cinematic_;
    std::vector<std::size_t> order_; ///< cues by time
    std::size_t next_ = 0;
    std::int64_t position_ = 0, owed_ = 0;
    State state_ = State::Idle;
};

// ---- The picture of a moment -------------------------------------------------------------------------------------------

/// Where things are right now. `place` answers false for an unknown placement; `yaw` in radians.
struct CinematicStage {
    std::function<bool(const std::string& id, fuhgl::math::Vec3& at, float& yaw)> place;
    std::optional<fuhgl::math::Vec3> hero;
    std::function<float(float x, float z)> ground; ///< height of the ground for actors; absent = as the keys say
    bool calm = false; ///< less movement wanted: every shot stands still at its last key, hard cuts
};
struct CinematicView {
    fuhgl::math::Vec3 eye{}, look{0.f, 0.f, -1.f};
    float fov = 45.f;  ///< degrees
};
struct CinematicCaptionView {
    std::string speaker, text; ///< as in the recipe, e.g. text keys
    float opacity = 1.f;
};
/// A figure of the scene at this moment. The host chooses the frame: `round` if it is set, else by `walked` and the stride of the model.
struct CinematicActorView {
    std::string id, model;
    fuhgl::math::Vec3 at{};
    float yaw = 0.f;                   ///< radians
    float walked = 0.f;                ///< metres so far
    std::optional<float> round;        ///< 0..1 of its frames
};
/// An effect that burns now, and where. The host starts what is new and stops what is gone.
struct CinematicEffectView { std::string id, effect; fuhgl::math::Vec3 at{}; };
struct CinematicFrame {
    std::optional<CinematicView> view; ///< absent: the camera of the game
    float game = 0.f;                  ///< share of the game's camera in `view`, 0..1
    std::array<float, 4> cover{{0.f, 0.f, 0.f, 0.f}}; ///< colour and opacity over the picture
    float bars = 0.f;                  ///< height of each black bar, share of the picture
    std::optional<CinematicCaptionView> subtitle, title;
    std::vector<CinematicActorView> actors;
    std::vector<CinematicEffectView> effects;
    bool hideHero = false;
    std::string missing;               ///< a placement (or "hero") a shot needs and that is not there: its shot is left out
};
CinematicFrame cinematicFrame(const project::CinematicDefinition& cinematic, double milliseconds, const CinematicStage& stage);

/// Looks as the scene wants it, mixed with the camera of the game.
class CinematicCamera final : public fuhgl::Camera {
public:
    CinematicCamera(const fuhgl::Camera& game, const CinematicFrame& frame);
    fuhgl::math::Mat4 view() const override;
    fuhgl::math::Mat4 projection(float aspect) const override;
    fuhgl::math::Vec3 eye() const override { return eye_; }
    float zNear() const override { return near_; }
    float zFar() const override { return far_; }
    void update(float) override {}
private:
    fuhgl::math::Vec3 eye_{}, forward_{0.f, 0.f, -1.f};
    float fov_ = 0.785398f, near_ = 0.1f, far_ = 1000.f;
};

// ---- The host ----------------------------------------------------------------------------------------------------------

/// Takes the requests out of the registry, runs one scene after the other and reports. One per level.
class CinematicHost {
public:
    struct Sound { std::string name, place; };
    struct Output {
        std::vector<Sound> sounds;
        std::optional<std::string> music; ///< the last one asked for in this step
        float musicFade = 0.f;            ///< seconds; 0 = as the track says
        std::vector<std::pair<std::string, std::string>> rules; ///< for LogicInput::scenes: "cinematic_event" or "cinematic_end" and its source
        bool ended = false;               ///< a scene ended: give music and camera back
    };
    static constexpr std::size_t mostWaiting = 8;

    /// Reads every scene of the project. A project without any costs nothing.
    bool load(const std::filesystem::path& root, const project::Manifest& manifest, std::string& error);
    void add(const std::string& id, project::CinematicDefinition cinematic) { all_[id] = std::move(cinematic); }
    /// The same as PlayCinematic, for rules.
    void play(const std::string& id) { asked_.push_back(id); }
    /// Once per step of the game, also while the world is held.
    Output step(entity::Registry& registry, double seconds);

    /// A key or click of the player. The first one shows how to skip, the second within `hintSeconds` does it. True: it was meant for the scene.
    bool press();
    static constexpr double hintSeconds = 3.0;
    bool hinting() const noexcept { return hint_ > 0.0; }
    /// Every scene that may be skipped ends in the step it begins, with its required events. For test runs and players made of code.
    void skipAll(bool on) noexcept { skipAll_ = on; }
    void pause(bool on) noexcept { clock_.pause(on); }

    /// Scenes with CinematicDefinition::once the player saw to the end or skipped. The host of a game keeps them from start to start.
    void setSeen(std::set<std::string> seen) { seen_ = std::move(seen); }
    const std::set<std::string>& seen() const noexcept { return seen_; }

    bool playing() const noexcept { return clock_.running(); }
    bool holdsWorld() const noexcept { return playing() && clock_.cinematic().holdWorld; }
    bool skippable() const noexcept { return playing() && clock_.cinematic().skippable; }
    const std::string& current() const noexcept { return current_; }
    const CinematicClock& clock() const noexcept { return clock_; }
    /// `ahead`: seconds since the last step, for pictures between two steps.
    CinematicFrame frame(const CinematicStage& stage, double ahead = 0.0) const;
    bool empty() const noexcept { return all_.empty(); }
private:
    void begin(entity::Registry& registry, Output& out);
    void end(entity::Registry& registry, CinematicOutcome outcome, Output& out);
    void carryOut(entity::Registry& registry, const CinematicClock::Cues& cues, bool skipped, Output& out);
    std::map<std::string, project::CinematicDefinition> all_;
    std::deque<std::string> waiting_;
    std::vector<std::string> asked_;
    std::set<std::string> seen_;
    CinematicClock clock_;
    std::string current_;
    std::uint64_t run_ = 0;
    double hint_ = 0.0;
    bool skip_ = false, skipAll_ = false;
};

} // namespace fuhgame::runtime
