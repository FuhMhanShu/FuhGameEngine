#pragma once

/// @file cinematic.hpp
/// @brief Plays a project::CinematicDefinition (CIN-03 to 05, 11, 12): the clock with its cues, the picture of one moment and the
/// small entities with which a game starts a scene and hears of it. GL-free; the Player draws it (HudRenderer::drawCinematic).

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/project/cinematic.hpp>
#include <fuhgl/cam/camera.hpp>
#include <fuhgl/render/mesh.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <optional>
#include <string>
#include <utility>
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
    /// Waits at this choice; null = none is open. The time stands still, pictures go on.
    const project::CinematicChoice* choice() const noexcept { return asking_ && running() ? &cinematic_.choices[asked_] : nullptr; }
    void choose() noexcept;             ///< the player decided: on it goes
    static constexpr std::size_t mostCues = 64; ///< per advance(); what is left follows in the next one, nothing is lost
    using Cues = std::vector<const project::CinematicCue*>;

    void start(const project::CinematicDefinition& cinematic);
    /// Cues reached by this step, in order. The clock waits at the last one if there are more than `mostCues`.
    Cues advance(double seconds);
    void pause(bool on) noexcept;
    /// Jumps to the end, or to the next choice, and returns the required events that did not happen yet. Nothing, if the scene cannot be skipped.
    Cues skip();
    void stop() noexcept;
    /// Only for previews: shows another moment. Cues in between are not sent, those after it come (again).
    void seek(int milliseconds) noexcept;

    /// Goes on where a save game was made: what lies before it counts as done. `decided`: choices already made.
    void resume(const project::CinematicDefinition& cinematic, std::int64_t nanoseconds, std::size_t next, std::size_t decided);
    std::int64_t nanoseconds() const noexcept { return position_; }
    std::size_t done() const noexcept { return next_; }      ///< cues already sent, in order of time
    std::size_t decided() const noexcept { return asked_; }

    State state() const noexcept { return state_; }
    bool running() const noexcept { return state_ == State::Playing || state_ == State::Paused; }
    double milliseconds() const noexcept { return double(position_) / 1e6; }
    const project::CinematicDefinition& cinematic() const noexcept { return cinematic_; }
private:
    project::CinematicDefinition cinematic_;
    std::vector<std::size_t> order_; ///< cues by time
    std::size_t next_ = 0;
    std::size_t asked_ = 0;          ///< the next choice
    bool asking_ = false;
    std::int64_t position_ = 0, owed_ = 0;
    State state_ = State::Idle;
};

// ---- The picture of a moment -------------------------------------------------------------------------------------------

/// Where things are right now. `place` answers false for an unknown placement; `yaw` in radians.
struct CinematicStage {
    std::function<bool(const std::string& id, fuhgl::math::Vec3& at, float& yaw)> place;
    std::optional<fuhgl::math::Vec3> hero;
    std::function<float(float x, float z)> ground; ///< height of the ground for actors; absent = as the keys say
    /// How much of the way from what a camera looks at to the camera is free, 0..1; absent = all. For shots that avoid walls.
    std::function<float(const fuhgl::math::Vec3& from, const fuhgl::math::Vec3& to)> sight;
    bool calm = false; ///< less movement wanted: every shot stands still at its last key, hard cuts
};
struct CinematicView {
    fuhgl::math::Vec3 eye{}, look{0.f, 0.f, -1.f};
    float fov = 45.f;  ///< degrees
    float blur = 0.f;  ///< 0..1, soft beside the focus
    float focus = 0.f; ///< metres, always set
};
struct CinematicCaptionView {
    std::string speaker, text; ///< as in the recipe, e.g. text keys
    float opacity = 1.f;
};
/// How a figure moves now: one of its models and where in it. The host chooses the frame: `round` if it is set, else by `walked` and the stride.
struct CinematicPose {
    std::string model;
    float walked = 0.f;                ///< metres so far
    std::optional<float> round;        ///< 0..1 of its frames
    bool repeat = true;                ///< after the last frame comes the first
};
struct CinematicActorView : CinematicPose {
    std::string id;
    fuhgl::math::Vec3 at{};
    float yaw = 0.f;                   ///< radians
    CinematicPose before;              ///< while it changes from one movement to the next: the old one
    float share = 1.f;                 ///< of the new one
};
struct CinematicLightView { fuhgl::math::Vec3 at{}, color{1.f, 1.f, 1.f}; float intensity = 1.f, range = 10.f; };
/// A picture: the middle and the height as shares of the screen, for `Contain` and `Cover` the zoom.
struct CinematicPictureView { std::string id, picture; project::CinematicFit fit = project::CinematicFit::Free; float x = .5f, y = .5f, size = 1.f, opacity = 1.f; };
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
    std::vector<CinematicLightView> lights;
    std::vector<CinematicPictureView> pictures; ///< the last one on top
    std::optional<project::CinematicSky> sky;   ///< only what the scene sets
    std::optional<project::CinematicLook> look;
    std::vector<std::string> options;  ///< the player has to choose: text keys or words
    int option = 0;                    ///< the one marked now
    bool hideHero = false;
    std::string missing;               ///< a placement (or "hero") a shot needs and that is not there: its shot is left out
};
/// Which two frames of a model show this pose and how much of the second one.
struct PoseFrames { std::size_t first = 0, second = 0; float share = 0.f; };
PoseFrames poseFrames(const CinematicPose& pose, std::size_t frames, float stride);
/// One mesh between two poses of the same figure. False, if the two are not built alike: then it has to change at once.
bool blendPoses(const fuhgl::render::MeshData& from, const fuhgl::render::MeshData& to, float share, fuhgl::render::MeshData& output);

CinematicFrame cinematicFrame(const project::CinematicDefinition& cinematic, double milliseconds, const CinematicStage& stage);
/// Every placement a scene needs, and "hero" if it needs him.
std::set<std::string> cinematicPlaces(const project::CinematicDefinition& cinematic);
/// Every model, effect, picture, sound or voice and track it names, by kind: "model", "effect", "picture", "sound", "music".
std::set<std::pair<std::string, std::string>> cinematicAssets(const project::CinematicDefinition& cinematic);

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
        std::vector<Sound> sounds, voices; ///< voices end with the scene
        float duck = 0.f;                 ///< goes with the voices: how much everything else steps back
        std::optional<std::string> music; ///< the last one asked for in this step
        float musicFade = 0.f;            ///< seconds; 0 = as the track says
        std::vector<std::pair<std::string, std::string>> rules; ///< for LogicInput::scenes: "cinematic_event" or "cinematic_end" and its source
        /// The scene is over and the game goes on elsewhere: in a level, at a placement ("" = its start), or on the start screen.
        struct Next { std::string level, at; bool menu = false; };
        std::optional<Next> next;
        bool silence = false;             ///< skipped to a choice: voices still speaking end
        bool ended = false;               ///< a scene ended: give music and camera back
    };
    static constexpr std::size_t mostWaiting = 8;

    /// Reads every scene of the project. A project without any costs nothing.
    bool load(const std::filesystem::path& root, const project::Manifest& manifest, std::string& error);
    void add(const std::string& id, project::CinematicDefinition cinematic) { all_[id] = std::move(cinematic); }
    /// The same as PlayCinematic, for rules.
    void play(const std::string& id) { asked_.push_back({id, false}); }
    /// Once per step of the game, also while the world is held.
    Output step(entity::Registry& registry, double seconds);

    /// A key or click of the player. The first one shows how to skip, the second within `hintSeconds` does it. True: it was meant for the scene.
    bool press();
    static constexpr double hintSeconds = 3.0;
    bool hinting() const noexcept { return hint_ > 0.0; }
    /// Every scene that may be skipped ends in the step it begins, with its required events. For test runs and players made of code.
    void skipAll(bool on) noexcept { skipAll_ = on; }
    void pause(bool on) noexcept { clock_.pause(on); }
    /// The player has to choose: marks another option, decides for one (-1 = the marked one). False: nothing to choose.
    bool choosing() const noexcept { return clock_.choice() != nullptr; }
    bool mark(int option) noexcept;     ///< this one, wraps around
    int marked() const noexcept { return marked_; }
    bool choose(int option = -1);

    /// Shows a scene again, e.g. from the menu: without events, rules, next level or "seen". It always holds the world.
    void playAgain(const std::string& id);
    bool again() const noexcept { return playing() && again_; }
    /// Scenes with CinematicDefinition::replay the player has seen, whose places are all there; by asset ID.
    std::vector<std::string> replays(const CinematicStage& stage) const;
    const project::CinematicDefinition* find(const std::string& id) const { const auto at = all_.find(id); return at == all_.end() ? nullptr : &at->second; }

    /// The running scene for a save game, null when none runs; `restore` goes on there. `waiting` ones go along.
    fuhglgraphics::io::Json snapshot() const;
    bool restore(const fuhglgraphics::io::Json& value, std::string& error);

    /// How far the voices are ahead of the picture, in seconds, as the host measured it: the clock then follows them, at most 5 % faster
    /// or slower, until they are together again. What they are off now: drift().
    void follow(double ahead) noexcept { drift_ = ahead; }
    double drift() const noexcept { return drift_; }

    /// Scenes with CinematicDefinition::once the player saw to the end or skipped. The host of a game keeps them from start to start.
    void setSeen(std::set<std::string> seen) { seen_ = std::move(seen); }
    const std::set<std::string>& seen() const noexcept { return seen_; }

    bool playing() const noexcept { return clock_.running(); }
    bool holdsWorld() const noexcept { return playing() && (again_ || clock_.cinematic().holdWorld); }
    bool skippable() const noexcept { return playing() && !choosing() && clock_.cinematic().skippable; }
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
    struct Wish { std::string id; bool again = false; };
    std::deque<Wish> waiting_;
    std::vector<Wish> asked_;
    std::set<std::string> seen_;
    CinematicClock clock_;
    std::string current_;
    std::uint64_t run_ = 0;
    double hint_ = 0.0, drift_ = 0.0;
    bool skip_ = false, again_ = false, skipAll_ = false;
    int marked_ = 0;
    std::optional<int> chosen_;
    std::optional<std::string> track_; ///< the last music of the scene, for a restored one
    bool resumed_ = false;
};

} // namespace fuhgame::runtime
