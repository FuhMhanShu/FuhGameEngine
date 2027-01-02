// Cutscenes: the document, the clock with its cues, the picture of a moment and the host (CIN-02 to 05, 11, 12). No graphics.
#include <fuhgame/editor/session.hpp>
#include <fuhgame/project/media.hpp>
#include <fuhgame/project/project_export.hpp>
#include <fuhgame/runtime/cinematic.hpp>
#include <fuhgame/runtime/strategy_view.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace fuhgame;
using namespace fuhgame::project;
using namespace fuhgame::runtime;
using fuhgl::math::Vec3;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) { if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; } }
bool near(float a, float b, float by = 1e-3f) { return std::abs(a - b) <= by; }
bool near(Vec3 a, Vec3 b, float by = 1e-3f) { return length(a - b) <= by; }

CinematicDefinition sample() {
    CinematicDefinition all;
    all.name = "The bell";
    all.duration = 6000;
    all.bars = 0.1;
    all.release = 1000;
    const auto key = [](int at, double x, double fov, CinematicEase ease = CinematicEase::Linear) { CinematicKey k; k.at = at; k.eye.offset = {x, 2, 10}; k.look.place = "gate"; k.fov = fov; k.ease = ease; return k; };
    all.shots = {{"wide", 0, 2000, 500, {key(0, 0, 40), key(2000, 8, 60)}}, {"near", 2000, 4000, 400, {key(0, 20, 30)}}, {"last", 5000, 6000, 0, {key(0, 30, 45)}}};
    all.fades = {{"open", 0, 1000, 1, 0, {0, 0, 0}}, {"flash", 3000, 3500, 0, 1, {1, 1, 1}}};
    all.captions = {{"who", 1000, 3000, CinematicCaptionKind::Subtitle, "Elsbeth", "scene.bell"}, {"title", 4000, 5500, CinematicCaptionKind::Title, "", "Adorf"}};
    const auto stand = [](int at, double x, double z) { CinematicActorKey k; k.at = at; k.point.offset = {x, 0, z}; return k; };
    CinematicActor guard;
    guard.id = "guard", guard.start = 1000, guard.end = 5000, guard.model = "knight";
    guard.keys = {stand(0, 0, 0), stand(1000, 0, 0), stand(3000, 10, 0), stand(3500, 10, 0)};
    guard.keys[0].turn = 180.0, guard.keys[3].turn = 0.0;
    all.actors = {guard};
    all.effects = {{"fire", 500, 3500, "flame", "", {"gate", false, false, {0, 1, 0}}}, {"torch", 2000, 4500, "flame", "guard", {"", false, false, {0, 2, 1}}}};
    all.once = true;
    all.cues = {{"late", 5500, CinematicCueKind::Event, "king", "", 0, true}, {"music", 0, CinematicCueKind::Music, "theme", "", 0, false}, {"first", 0, CinematicCueKind::Event, "begin", "", 0, false},
                {"ring", 2500, CinematicCueKind::Sound, "bell", "gate", 0, false}, {"extra", 2500, CinematicCueKind::Event, "extra", "", 0, false}};
    return all;
}
/// Everything of CIN-04 to 13 in one scene.
CinematicDefinition rich() {
    auto all = sample();
    all.once = false;
    all.replay = true, all.duck = 0.8, all.level = "hill", all.at = "gate";
    all.shots[0].path = CinematicPath::Curve, all.shots[0].avoid = true;
    auto third = all.shots[0].keys[1];
    third.at = 1000, third.eye.offset = {0, 6, 10}, third.blur = 0.5, third.focus = 3.0;
    all.shots[0].keys.insert(all.shots[0].keys.begin() + 1, third);
    all.actors[0].cycle = 400;
    all.actors[0].keys[2].model = "knight-rest", all.actors[0].keys[2].blend = 400;
    all.lights = {{"glow", 0, 4000, 500, "", {"gate", false, false, {0, 3, 0}}, {{1, .5, .2}}, 6, 10}, {"lamp", 1000, 5000, 0, "guard", {"", false, false, {0, 2, 1}}, {{1, 1, 1}}, 2, 5}};
    CinematicSky noon, night;
    noon.light = 1.0, noon.rain = 0.0;
    night.at = 2000, night.light = 0.2, night.rain = 0.5;
    all.sky = {noon, night};
    all.looks = {{0, 1, 1, 0, 0}, {4000, 2, 3, 0.5, 0.2}};
    all.pictures = {{"logo", 1000, 3000, 500, "emblem", CinematicFit::Free, {0.5, 0.5, 0.2}, {0.7, 0.5, 0.4}, CinematicEase::Linear}};
    all.choices = {{"road", 3000, {{"stay?", "stay"}, {"go?", "go"}}}};
    all.cues.push_back({"speech", 500, CinematicCueKind::Voice, "hello", "gate", 0, false});
    return all;
}
template <class T> std::vector<T> take(entity::Registry& registry) {
    std::vector<T> out;
    std::vector<entity::Entity> done;
    registry.each<T>([&](entity::Entity e, T& one) { out.push_back(one), done.push_back(e); });
    for (const auto e : done) registry.destroy(e);
    return out;
}
} // namespace

int main(int argc, char** argv) {
    std::string error, text, again;
    const auto all = sample();
    { // The document
        check(validateCinematic(all, error), "valid: " + error);
        CinematicDefinition read;
        check(encodeCinematic(all, text, error) && parseCinematic(text, read, error) && encodeCinematic(read, again, error) && text == again, "round trip: " + error);
        check(read.shots == all.shots && read.fades == all.fades && read.captions == all.captions && read.cues == all.cues && read.actors == all.actors && read.effects == all.effects && read.once == all.once && read.bars == all.bars && read.release == all.release, "nothing is lost");
        check(isCinematicPath("scenes/a.Cinematic.JSON") && !isCinematicPath(".cinematic.json") && !isCinematicPath("a.json"), "file type");
        const auto refused = [&](const std::string& what, const auto& change) { auto bad = sample(); change(bad); check(!validateCinematic(bad, error) && !error.empty(), "refused: " + what); };
        refused("no name", [](auto& c) { c.name.clear(); });
        refused("format", [](auto& c) { c.formatVersion = 2; });
        refused("duration", [](auto& c) { c.duration = 0; });
        refused("same ID twice", [](auto& c) { c.fades[0].id = "wide"; });
        refused("overlapping shots", [](auto& c) { c.shots[1].start = 1500; });
        refused("window beyond the end", [](auto& c) { c.captions[0].end = 9000; });
        refused("keys out of order", [](auto& c) { c.shots[0].keys[1].at = 0; });
        refused("no key", [](auto& c) { c.shots[0].keys.clear(); });
        refused("fov", [](auto& c) { c.shots[0].keys[0].fov = NAN; });
        refused("looks at itself", [](auto& c) { c.shots[0].keys[0].eye = c.shots[0].keys[0].look; });
        refused("hero and placement", [](auto& c) { c.shots[0].keys[0].look.hero = true; });
        refused("required sound", [](auto& c) { c.cues[3].required = true; });
        refused("place of an event", [](auto& c) { c.cues[4].place = "gate"; });
        refused("too many cues", [](auto& c) { c.cues.resize(CinematicDefinition::maxCues + 1); });
        refused("fade of an event", [](auto& c) { c.cues[0].fade = 100; });
        refused("effect of an unknown actor", [](auto& c) { c.effects[1].actor = "nobody"; });
        refused("actor without keys", [](auto& c) { c.actors[0].keys.clear(); });
        refused("actor keys out of order", [](auto& c) { c.actors[0].keys[1].at = 0; });
        refused("model", [](auto& c) { c.actors[0].model = "../x"; });
        for (const char* bad : {"{}", R"({"formatVersion":9,"name":"a","duration":10})", R"({"formatVersion":1,"name":"a","duration":10,"run":"rm"})", R"({"formatVersion":1,"name":"a","duration":"10"})",
                                R"({"formatVersion":1,"name":"a","duration":10.5})", R"({"formatVersion":1,"name":"a","duration":10,"duration":20})", R"({"formatVersion":1,"name":"a","duration":10,"cues":[{"id":"x","at":1,"kind":"script","name":"y"}]})"}) {
            CinematicDefinition kept = all;
            check(!parseCinematic(bad, kept, error) && kept.name == all.name, std::string("refused and nothing changed: ") + bad);
        }
    }
    { // The newer tracks in the document
        const auto full = rich();
        CinematicDefinition read;
        check(validateCinematic(full, error), "valid: " + error);
        check(encodeCinematic(full, text, error) && parseCinematic(text, read, error) && encodeCinematic(read, again, error) && text == again, "round trip of all tracks: " + error);
        check(read.shots == full.shots && read.actors == full.actors && read.lights == full.lights && read.sky == full.sky && read.looks == full.looks && read.pictures == full.pictures && read.choices == full.choices && read.cues == full.cues &&
              read.duck == full.duck && read.replay && read.level == "hill" && read.at == "gate" && !read.menu, "no new track is lost");
        const auto refused = [&](const std::string& what, const auto& change) { auto bad = rich(); change(bad); check(!validateCinematic(bad, error) && !error.empty(), "refused: " + what); };
        refused("blur", [](auto& c) { c.shots[0].keys[0].blur = 2; });
        refused("light at an actor and a place", [](auto& c) { c.lights[1].point.place = "gate"; });
        refused("light colour", [](auto& c) { c.lights[0].color[0] = NAN; });
        refused("sky value in one key only", [](auto& c) { c.sky[1].fog = 0.5; });
        refused("sky out of order", [](auto& c) { c.sky[1].at = 0; });
        refused("hour", [](auto& c) { c.sky[0].hour = c.sky[1].hour = 25; });
        refused("look", [](auto& c) { c.looks[0].exposure = 0; });
        refused("picture name", [](auto& c) { c.pictures[0].picture = "../a.png"; });
        refused("one option", [](auto& c) { c.choices[0].options.pop_back(); });
        refused("the same event twice", [](auto& c) { c.choices[0].options[1].event = "stay"; });
        refused("choice at the end", [](auto& c) { c.choices[0].at = 6000; });
        refused("once with a choice", [](auto& c) { c.once = true; });
        refused("level and menu", [](auto& c) { c.menu = true; });
        refused("cycle without a model", [](auto& c) { c.actors[0].keys[1].cycle = 5; });
        refused("duck", [](auto& c) { c.duck = -1; });
    }
    { // The same cues at every frame rate
        const auto played = [&](double step) {
            CinematicClock clock;
            clock.start(all);
            std::string ids;
            for (int i = 0; i < 100000 && clock.running(); ++i) for (const auto* cue : clock.advance(step)) ids += cue->id + " ";
            check(clock.state() == CinematicClock::State::Finished && clock.milliseconds() == 6000.0, "ends exactly");
            return ids;
        };
        const std::string wanted = "music first ring extra late ";
        for (const double step : {1.0 / 30.0, 1.0 / 60.0, 1.0 / 144.0, 0.9, 100.0}) check(played(step) == wanted, "order at step " + std::to_string(step));
        CinematicClock clock;
        clock.start(all);
        clock.advance(1.0);
        clock.pause(true);
        check(clock.advance(5.0).empty() && clock.milliseconds() == 1000.0, "pause");
        clock.pause(false);
        check(clock.advance(NAN).empty() && clock.advance(-1.0).empty(), "broken time");
        const auto late = clock.skip();
        check(late.size() == 1 && late[0]->id == "late" && clock.state() == CinematicClock::State::Skipped && clock.skip().empty(), "skip: only what is required, once");
        clock.start(all);
        clock.advance(5.6);
        check(clock.skip().empty(), "what already happened does not happen again");
        auto firm = all;
        firm.skippable = false;
        clock.start(firm);
        check(clock.skip().empty() && clock.running(), "not skippable");
        clock.seek(2500);
        const auto after = clock.advance(0.0);
        check(after.size() == 2 && after[0]->id == "ring", "seek");
        auto many = all;
        many.cues.clear();
        for (int i = 0; i < 200; ++i) many.cues.push_back({"c" + std::to_string(i), 100 + i / 100, CinematicCueKind::Event, "e", "", 0, false});
        clock.start(many);
        std::size_t sum = 0, steps = 0;
        bool bounded = true;
        for (auto cues = clock.advance(60.0); steps < 20; cues = clock.advance(0.0)) { sum += cues.size(), ++steps; bounded = bounded && cues.size() <= CinematicClock::mostCues; if (!clock.running()) break; }
        check(sum == 200 && bounded && steps == 4 && clock.state() == CinematicClock::State::Finished, "a long jump stays bounded and loses nothing");
    }
    CinematicStage stage;
    stage.place = [](const std::string& id, Vec3& at, float& yaw) { at = {1, 0, 0}, yaw = 1.5707963f; return id == "gate"; };
    { // The picture of a moment
        auto at = [&](double ms) { return cinematicFrame(all, ms, stage); };
        check(near(at(0).game, 1.f) && near(at(500).game, 0.f) && near(at(1000).view->eye, {4, 2, 10}) && near(at(1000).view->fov, 50.f) && near(at(1000).view->look, {1, 0, 0}), "glides in, keys between");
        check(near(at(2000).view->eye, {8, 2, 10}) && near(at(2200).view->eye, {14, 2, 10}) && near(at(2500).view->eye, {20, 2, 10}) && at(2200).game == 0.f, "blends from the shot before");
        check(!at(4500).view && at(4500).missing.empty(), "a gap shows the game");
        check(near(at(5000).game, 0.f) && near(at(5500).game, 0.5f) && at(5999).game > 0.99f, "glides back");
        check(near(at(0).cover[3], 1.f) && near(at(500).cover[3], 0.5f) && at(2000).cover[3] == 0.f && near(at(3250).cover[3], 0.5f) && at(3250).cover[0] == 1.f, "fades");
        check(at(0).bars == 0.f && near(at(3000).bars, 0.1f), "bars");
        check(at(2000).subtitle && at(2000).subtitle->speaker == "Elsbeth" && at(2000).subtitle->opacity == 1.f && near(at(1100).subtitle->opacity, 0.5f) && !at(3500).subtitle && at(4700).title, "captions");
        check(!at(6000).view && !at(-1).view && !at(NAN).view, "outside");
        auto calm = stage;
        calm.calm = true;
        check(near(cinematicFrame(all, 10, calm).view->eye, {8, 2, 10}) && cinematicFrame(all, 10, calm).game == 0.f && cinematicFrame(all, 5900, calm).game == 0.f, "calm: still pictures, hard cuts");
        auto other = all;
        other.shots[0].keys[0].look = {"", true, false, {0, 1, 0}};
        check(!cinematicFrame(other, 100, stage).view && cinematicFrame(other, 100, stage).missing == "hero", "missing hero: the game shows");
        auto there = stage;
        there.hero = Vec3{5, 0, 5};
        check(near(cinematicFrame(other, 0, there).view->look, {5, 1, 5}), "looks at the hero");
        other.shots[0].keys[0].look = {"gate", false, true, {0, 0, 2}};
        check(near(cinematicFrame(other, 0, stage).view->look, {3, 0, 0}), "turned with the placement");

        // Actors and effects
        const auto who = [&](double ms) { return at(ms).actors.at(0); };
        check(at(500).actors.empty() && at(5000).actors.empty() && near(std::abs(who(1500).yaw), 3.14159f) && who(1500).walked == 0.f, "stands and looks where it should");
        check(near(who(3000).at, {5, 0, 0}) && near(who(3000).walked, 5.f) && near(who(3000).yaw, -1.5708f), "walks and looks ahead");
        check(near(who(4700).at, {10, 0, 0}) && near(who(4700).walked, 10.f) && near(who(4900).yaw, 0.f), "arrives and turns");
        check(at(400).effects.empty() && at(600).effects.size() == 1 && near(at(600).effects[0].at, {1, 1, 0}) && at(3600).effects.size() == 1, "effects in their window");
        check(near(at(3000).effects.at(1).at, {4, 2, 0}), "an effect goes along, turned with the actor");
        auto hills = stage;
        hills.ground = [](float x, float) { return 0.1f * x; };
        check(near(cinematicFrame(all, 3000, hills).actors[0].at.y, 0.5f), "follows the ground");
        auto blows = all;
        blows.actors[0].cycle = 400;
        check(near(*cinematicFrame(blows, 1500, stage).actors[0].round, 0.25f), "repeats its frames");
        blows.actors[0].repeat = false;
        check(*cinematicFrame(blows, 1500, stage).actors[0].round > 0.99f, "stays at the last frame");

        StrategyCamera game;
        game.start({0, 0, 0}, 40.f);
        game.setAngles(55.f, 0.f, 45.f);
        const CinematicCamera same(game, {}), own(game, at(1000)), down(game, [&] { CinematicFrame f; f.view = CinematicView{{0, 9, 0}, {0, 0, 0}, 40.f}; return f; }());
        for (int i = 0; i < 16; ++i) check(near(same.view().m[i], game.view().m[i], 2e-3f) && near(same.projection(1.5f).m[i], game.projection(1.5f).m[i], 2e-3f), "without a shot the camera of the game");
        check(near(own.eye(), {4, 2, 10}), "own place");
        const auto seen = own.view() * fuhgl::math::Vec4{1, 0, 0, 1};
        check(near(seen.x, 0.f) && near(seen.y, 0.f) && seen.z < 0.f, "what it looks at stands in the middle");
        bool finite = true;
        for (int i = 0; i < 16; ++i) finite = finite && std::isfinite(down.view().m[i]);
        check(finite, "straight down");
    }
    { // The picture of the newer tracks
        const auto full = rich();
        auto now = stage;
        const auto at = [&](double ms) { return cinematicFrame(full, ms, now); };
        check(near(at(1000).view->eye, {0, 6, 10}) && near(at(2000).view->eye, {8, 2, 10}, 0.05f) && at(500).view->eye.y > 4.f && at(500).view->eye.x < -0.3f, "a curve goes through every key and swings out between");
        const Vec3 a = at(990).view->eye, b = at(1000).view->eye, c = at(1010).view->eye;
        check(length((b - a) - (c - b)) < 0.02f, "no corner at a key");
        check(near(at(500).view->blur, 0.25f) && near(at(1000).view->focus, 3.f) && near(at(600).view->focus, at(600).view->focus), "focus between keys");
        now.sight = [](const Vec3&, const Vec3&) { return 0.5f; };
        const float far = length(at(2500).view->eye - at(2500).view->look); // this shot does not avoid
        const auto held = at(1900);
        now.sight = nullptr;
        check(near(length(held.view->eye - held.view->look), length(at(1900).view->eye - at(1900).view->look) * 0.5f - 0.3f, 0.01f) && far > 10.f, "stops in front of a wall");
        check(at(0).lights.size() == 1 && near(at(0).lights[0].intensity, 0.f) && near(at(1000).lights[0].intensity, 6.f) && near(at(3000).lights.at(1).at, {4, 2, 0}), "lights come softly and go along");
        check(near(float(*at(1000).sky->light), 0.6f) && near(float(*at(5000).sky->rain), 0.5f) && !at(1000).sky->fog, "sky between keys");
        check(near(float(at(2000).look->exposure), 1.5f) && near(float(at(5999).look->glow), 3.f), "look between keys");
        check(at(999).pictures.empty() && near(at(2000).pictures.at(0).x, 0.6f) && near(at(2000).pictures[0].size, 0.3f) && near(at(1250).pictures[0].opacity, 0.5f), "a picture glides and comes softly");
        const auto moving = at(4100).actors.at(0), rested = at(4500).actors.at(0); // 100 ms after the change at 4000
        check(moving.model == "knight-rest" && moving.before.model == "knight" && moving.share > 0.f && moving.share < 0.5f && moving.before.round && !moving.round && rested.share == 1.f && rested.before.model.empty(), "from one movement into the next");
        check(cinematicPlaces(full) == std::set<std::string>{"gate"} && cinematicAssets(full).count({"model", "knight-rest"}) && cinematicAssets(full).count({"picture", "emblem"}) && cinematicAssets(full).count({"sound", "hello"}), "what it needs");

        CinematicPose pose;
        pose.round = 0.95f;
        const auto round = poseFrames(pose, 10, 0.f);
        pose.repeat = false;
        const auto last = poseFrames(pose, 10, 0.f);
        check(round.first == 9 && round.second == 0 && near(round.share, 0.5f) && last.second == 9 && poseFrames(pose, 1, 1.f).second == 0, "frames of a pose");
        fuhgl::render::MeshData from, to, out;
        from.vertices = {0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 0}, to.vertices = {2, 0, 0, 1, 0, 0, 0, 0, 0, 1, 1};
        check(blendPoses(from, to, 0.5f, out) && out.vertices[0] == 1.f && near(out.vertices[3], 0.70711f) && out.vertices[6] == 1.f, "between two poses");
        to.vertices.resize(22);
        check(!blendPoses(from, to, 0.5f, out), "only figures that are built alike");
    }
    { // A choice, a restored scene, a repetition, the way to another level
        entity::Registry registry;
        CinematicHost host;
        host.add("road", rich());
        host.play("road");
        auto first = host.step(registry, 0.1);
        std::vector<CinematicHost::Sound> voices;
        float duck = 0.f;
        for (int i = 0; i < 40; ++i) { const auto out = host.step(registry, 0.1); voices.insert(voices.end(), out.voices.begin(), out.voices.end()); duck = std::max(duck, out.duck); }
        check(voices.size() == 1 && voices[0].place == "gate" && near(duck, 0.8f), "a voice and how much the rest steps back");
        check(host.choosing() && host.clock().milliseconds() == 3000.0 && !host.skippable() && host.frame(stage).options == std::vector<std::string>{"stay?", "go?"}, "waits at the choice");
        host.press(), host.press(), host.step(registry, 0.1);
        check(host.choosing(), "skipping decides nothing");
        check(!host.choose(2) && host.mark(-1) && host.marked() == 1, "marks wrap around");
        take<CinematicEvent>(registry);
        const auto saved = host.snapshot();
        {
            entity::Registry fresh;
            CinematicHost loaded;
            loaded.add("road", rich());
            check(loaded.restore(saved, error) && loaded.playing() && loaded.clock().milliseconds() == 3000.0, "restored: " + error);
            const auto next = loaded.step(fresh, 0.1);
            check(next.music == std::optional<std::string>("theme") && loaded.choosing() && take<CinematicEvent>(fresh).empty(), "its music comes back, nothing happens twice");
            auto broken = saved;
            broken.obj["done"].number = -1;
            CinematicHost other;
            check(!other.restore(broken, error) && !other.playing(), "a broken save is refused");
            broken = saved, broken.obj["cinematic"].str = "gone";
            check(other.restore(broken, error) && !other.playing(), "a scene that is gone is left out");
        }
        check(host.choose(), "decides");
        const auto went = host.step(registry, 0.1);
        const auto events = take<CinematicEvent>(registry);
        check(!host.choosing() && events.size() == 1 && events[0].event == "go" && went.rules.size() == 1, "one event");
        host.press(), host.press();
        const auto last = host.step(registry, 0.1);
        check(last.ended && last.next && last.next->level == "hill" && last.next->at == "gate" && !last.next->menu, "goes on in another level");
        take<CinematicEvent>(registry), take<CinematicEnded>(registry);
        check(host.replays(stage) == std::vector<std::string>{"road"} && host.replays({}).empty(), "offered again only where its places are");
        host.playAgain("road");
        host.step(registry, 0.1);
        check(host.again() && host.holdsWorld() && host.snapshot().isNull(), "shown again");
        for (int i = 0; i < 100 && host.playing(); ++i) { if (host.choosing()) host.choose(0); const auto out = host.step(registry, 0.1); check(out.rules.empty() && !out.next, "without consequences"); }
        check(!host.playing() && take<CinematicEvent>(registry).empty() && take<CinematicEnded>(registry).empty(), "nobody hears of it");
        // The clock follows the voice, gently
        host.play("road");
        host.step(registry, 0.1);
        host.follow(0.5);
        host.step(registry, 1.0);
        check(near(float(host.clock().milliseconds()), 1050.f, 0.5f), "five percent faster");
        host.follow(-0.5);
        host.step(registry, 1.0);
        check(near(float(host.clock().milliseconds()), 2000.f, 0.5f), "and slower");
    }
    { // Pictures and films
        const auto root = std::filesystem::temp_directory_path() / "fuhgame_media_test";
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root / "film");
        FilmDefinition film;
        check(parseFilm(R"({"formatVersion":1,"pictures":"f/##.jpg","first":9,"count":3,"rate":10})", film, error) && filmPicture(film, "a/b.film.json", 1) == "a/f/10.jpg", "film: " + error);
        for (const char* bad : {R"({"formatVersion":1,"pictures":"f/x.jpg","first":1,"count":3,"rate":10})", R"({"formatVersion":1,"pictures":"../##.jpg","first":1,"count":3,"rate":10})", R"({"formatVersion":1,"pictures":"##.mp4","first":1,"count":3,"rate":10})",
                                R"({"formatVersion":1,"pictures":"##.jpg","first":1,"count":0,"rate":10})", R"({"formatVersion":1,"pictures":"##.jpg","first":1,"count":3,"rate":10,"x":1})", "[]"})
            check(!parseFilm(bad, film, error), std::string("refused: ") + bad);
        struct Counter final : MediaReader { // a picture every 100 ms, its number is its colour
            int index = 0, broken = -1;
            bool next(MediaPicture& out, std::string& why) override {
                if (index == broken) { why = "broken"; return false; }
                if (index >= 50) return false;
                out.at = index * 100.0, out.width = out.height = 1, out.rgba = {static_cast<unsigned char>(index++), 0, 0, 255};
                return true;
            }
            bool seek(double ms) override { index = int(ms / 100.0); return true; }
        };
        MediaPicture shown;
        {
            MediaPlayer player(std::make_unique<Counter>());
            check(player.take(0, shown, true) && shown.rgba[0] == 0 && !player.take(50, shown, true) && player.take(250, shown, true) && shown.rgba[0] == 2 && player.leftOut() == 1, "the picture of the moment, late ones are left out");
            check(player.take(4020, shown, true) && shown.rgba[0] == 40, "jumps ahead");
            check(player.take(300, shown, true) && shown.rgba[0] == 3, "and back");
            check(player.take(4990, shown, true) && shown.rgba[0] == 49 && !player.take(9000, shown, true) && player.error().empty(), "stays at the last one");
        }
        auto broken = std::make_unique<Counter>();
        broken->broken = 2;
        MediaPlayer bad(std::move(broken));
        check(bad.take(900, shown, true) && shown.rgba[0] == 1 && !bad.take(950, shown, true) && bad.error() == "broken", "a broken film stops with a reason");
        MediaFormats formats;
        check(formats.knows("a.PNG") && formats.knows("x.film.json") && !formats.knows("x.mpg") && !formats.open(root, "x.mpg", error), "known formats");
        formats.add(".mpg", [](const auto&, const auto&, auto&) { return std::make_unique<Counter>(); });
        check(formats.open(root, "x.mpg", error) != nullptr, "a format of the game");
        auto none = formats.open(root, "missing.png", error);
        check(none && !none->next(shown, error) && !error.empty(), "a missing file says so");
        std::ofstream(root / "film/a.png") << "nonsense";
        auto junk = formats.open(root, "film/a.png", error);
        check(junk && !junk->next(shown, error) && !error.empty(), "a damaged file says so");
        std::filesystem::remove_all(root);
    }
    { // The host
        entity::Registry registry;
        CinematicHost host;
        auto again = all;
        again.once = false;
        host.add("bell", again);
        check(!host.playing() && !host.press() && host.step(registry, 0.1).sounds.empty(), "nothing plays");
        registry.emplace<PlayCinematic>(registry.create(), PlayCinematic{"bell"});
        registry.emplace<PlayCinematic>(registry.create(), PlayCinematic{"gone"});
        const auto first = host.step(registry, 0.1);
        check(host.playing() && host.holdsWorld() && first.music == std::optional<std::string>("theme") && take<PlayCinematic>(registry).empty(), "begins with its first moment");
        check(take<CinematicEvent>(registry).size() == 1 && host.clock().milliseconds() == 0.0, "first event");
        check(!host.hinting() && host.press() && host.hinting() && host.playing(), "the first press only shows how to skip");
        for (int i = 0; i < 40; ++i) host.step(registry, 0.1);
        check(!host.hinting() && host.playing(), "the hint goes away");
        take<CinematicEvent>(registry);
        host.press(), host.press();
        const auto last = host.step(registry, 0.1);
        const auto events = take<CinematicEvent>(registry);
        const auto ends = take<CinematicEnded>(registry);
        check(last.ended && last.sounds.empty() && !last.music && events.size() == 1 && events[0].event == "king" && events[0].skipped && events[0].run == 1, "skipped: the required event comes");
        check(ends.size() == 1 && ends[0].outcome == CinematicOutcome::Skipped && !host.playing() && !host.frame(stage).view, "ended once, camera free");
        host.step(registry, 0.1);
        const auto unknown = take<CinematicEnded>(registry);
        check(unknown.size() == 1 && unknown[0].cinematic == "gone" && unknown[0].outcome == CinematicOutcome::Failed, "an unknown scene fails and blocks nothing");
        host.play("bell");
        host.step(registry, 0.1);
        registry.emplace<StopCinematic>(registry.create());
        check(host.step(registry, 0.1).ended, "stop");
        const auto stopped = take<CinematicEnded>(registry);
        check(stopped.size() == 1 && stopped[0].run == 2 && stopped[0].outcome == CinematicOutcome::Stopped && take<StopCinematic>(registry).empty(), "stopped");
        host.play("bell");
        int sounds = 0;
        for (int i = 0; i < 1000 && (i == 0 || host.playing()); ++i) for (const auto& sound : host.step(registry, 1.0 / 60.0).sounds) sounds += sound.name == "bell" && sound.place == "gate";
        const auto finished = take<CinematicEnded>(registry);
        check(sounds == 1 && finished.size() == 1 && finished[0].outcome == CinematicOutcome::Finished, "plays to the end");
        { // test runs skip every scene at once, without losing what the game needs
            entity::Registry fresh;
            CinematicHost hasty;
            hasty.skipAll(true);
            hasty.add("bell", again);
            auto fixed = again;
            fixed.skippable = false;
            hasty.add("fixed", fixed);
            hasty.play("bell");
            const auto only = hasty.step(fresh, 0.1);
            const auto heard = take<CinematicEvent>(fresh);
            const auto over = take<CinematicEnded>(fresh);
            check(only.ended && only.sounds.empty() && !only.music && !hasty.playing() && heard.size() == 1 && heard[0].event == "king" && heard[0].skipped && over.size() == 1 && over[0].outcome == CinematicOutcome::Skipped, "skipped in its first step");
            hasty.play("fixed");
            hasty.step(fresh, 0.1);
            check(hasty.playing(), "a scene that must be seen stays");
        }
        for (int i = 0; i < 12; ++i) host.play("bell");
        host.step(registry, 0.1);
        check(take<CinematicEnded>(registry).size() == 12 - CinematicHost::mostWaiting, "the line is bounded");
        // Seen before
        entity::Registry fresh;
        CinematicHost known;
        known.add("bell", all);
        known.play("bell");
        check(known.step(fresh, 0.1).rules.size() == 1 && known.playing(), "the first time it plays");
        for (int i = 0; i < 100; ++i) known.step(fresh, 0.1);
        check(known.seen().count("bell") == 1, "remembered");
        take<CinematicEvent>(fresh), take<CinematicEnded>(fresh);
        known.play("bell");
        const auto short_ = known.step(fresh, 0.1);
        const auto needed = take<CinematicEvent>(fresh);
        check(!known.playing() && short_.ended && needed.size() == 1 && needed[0].event == "king" && take<CinematicEnded>(fresh).size() == 1, "the second time only what is required");
        check(short_.rules == std::vector<std::pair<std::string, std::string>>{{"cinematic_event", "king"}, {"cinematic_end", "bell"}}, "the rules hear of it");
    }
    { // From a project
        const auto root = std::filesystem::temp_directory_path() / "fuhgame_cinematic_test";
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root / "scenes");
        Manifest manifest;
        manifest.projectId = "scenes", manifest.name = "Scenes", manifest.engineVersion = "0.1.0";
        manifest.assets.push_back({"bell", "scenes/bell.cinematic.json", "", {}, {}});
        CinematicDefinition read;
        check(!loadCinematic(root, manifest, "bell", read, error) && !validateCinematicAssets(root, manifest, error), "missing file");
        std::ofstream(root / "scenes/bell.cinematic.json", std::ios::binary) << "{}";
        check(!validateCinematicAssets(root, manifest, error) && error.find("bell.cinematic.json") != std::string::npos, "broken file is named");
        check(saveCinematic(root, manifest, "bell", all, error) && loadCinematic(root, manifest, "bell", read, error) && read.shots == all.shots, "save and load: " + error);
        CinematicHost host;
        check(host.load(root, manifest, error) && !host.empty(), "host loads");
        std::filesystem::remove_all(root);
    }
    if (argc > 1) { // The editor's commands on a copy of the example
        const auto root = std::filesystem::temp_directory_path() / "fuhgame_cinematic_editor_test";
        std::filesystem::remove_all(root);
        std::filesystem::copy(argv[1], root, std::filesystem::copy_options::recursive);
        editor::Session session;
        fuhglgraphics::io::Json reply;
        const auto call = [&](const std::string& command) { return session.console(command, reply, error); };
        check(session.open(root, error), "open: " + error);
        check(call("cinematic_list {}") && reply.arr.size() == 4, "list");
        check(call(R"(cinematic_at {"asset":"opening","milliseconds":6000})") && reply.at("shot").str == "fire-low" && reply.at("camera").isObject() && reply.at("actors").arr.size() == 1 && reply.at("effects").arr.size() == 1 && reply.at("subtitle").at("text").str == "scene.fire" && !reply.contains("missing"), "moment: " + error);
        check(!call(R"(cinematic_at {"asset":"opening","milliseconds":99999})") && !call(R"(cinematic_get {"asset":"marker"})"), "wrong moment, wrong asset");
        check(call(R"(cinematic_get {"asset":"chest"})"), "get: " + error);
        auto changed = reply;
        changed.obj["duration"].number = 6000;
        check(call("cinematic_set " + fuhglgraphics::io::writeJson([&] { fuhglgraphics::io::Json args; args.type = fuhglgraphics::io::Json::Type::Object; args.obj["asset"] = reply.at("name"); args.obj["asset"].str = "chest"; args.obj["definition"] = changed; return args; }(), 0)) && reply.at("milliseconds").number == 6000, "set: " + error);
        check(!call(R"(cinematic_set {"asset":"chest","definition":{"formatVersion":1}})") && call(R"(cinematic_get {"asset":"chest"})") && reply.at("duration").number == 6000, "a broken document changes nothing");
        check(call(R"(cinematic_create {"id":"credits","name":"Abspann"})") && !call(R"(cinematic_create {"id":"credits","name":"Abspann"})") && call("project_save") && call("cinematic_list {}") && reply.arr.size() == 5, "create: " + error);
        { // The draft: operations, forms, undo, checks, saving
            using fuhglgraphics::io::Json;
            check(!call("cinematic_edit {\"operations\":[]}") && call(R"(cinematic_open {"asset":"story"})") && !reply.at("dirty").boolean, "open: " + error);
            const auto file = [&] { std::ifstream in(root / "scenes/story.cinematic.json", std::ios::binary); return std::string{std::istreambuf_iterator<char>(in), {}}; };
            const auto before = file();
            const auto edit = [&](const std::string& operations) { return call("cinematic_edit {\"operations\":[" + operations + "]}"); };
            check(edit(R"({"op":"set","path":"shots/around/keys/1/fov","value":50},{"op":"set","path":"shots/around/keys/0/eye/place","value":"hero"},{"op":"set","path":"shots/around/keys/0/eye/offset/1","value":3})") && reply.at("dirty").boolean && file() == before, "set: " + error);
            const auto& key = session.cinematic()->shots[0].keys[0];
            check(key.eye.hero && key.eye.place.empty() && key.eye.offset[1] == 3.0 && session.cinematic()->shots[0].keys[1].fov == 50.0, "a place is one choice");
            check(!edit(R"({"op":"set","path":"bars","value":0.2},{"op":"set","path":"shots/around/keys/1/fov","value":999})") && session.cinematic()->bars == 0.1, "all or nothing");
            for (const char* bad : {R"({"op":"set","path":"shots/nobody/fov","value":1})", R"({"op":"add","path":"shots","at":100})", R"({"op":"remove","path":"duration"})", R"({"op":"jump"})", R"({"op":"move","path":"captions/s1","by":-99999})", R"({"op":"add","path":"actors/smith/keys","at":7800})", "5"})
                check(!edit(bad) && !error.empty(), std::string("refused: ") + bad);
            check(edit(R"({"op":"add","path":"captions","at":500},{"op":"add","path":"lights","at":0,"value":{"intensity":9}},{"op":"add","path":"sky","at":3000},{"op":"add","path":"looks","at":3000},{"op":"add","path":"cues","at":900},{"op":"add","path":"fades","at":17000},{"op":"add","path":"effects","at":100},{"op":"add","path":"pictures","at":100},{"op":"add","path":"actors","at":100},{"op":"add","path":"actors/smith/keys","at":3000},{"op":"add","path":"choices/road/options"})") &&
                  reply.at("made").arr.size() == 11 && reply.at("made").arr[2].str == "sky/1" && session.cinematic()->sky[1].fog && session.cinematic()->lights.back().intensity == 9.0 && session.cinematic()->actors[0].keys[1].at == 3000, "every track takes a new entry: " + error);
            check(edit(R"({"op":"duplicate","path":"captions/line"},{"op":"move","path":"captions/line-2","by":250},{"op":"move","path":"looks/0","by":5000})") && session.cinematic()->captions.back().start == 3750 && session.cinematic()->looks[1].at == 5000, "duplicate and move keep the order of time: " + error);
            check(edit(R"({"op":"remove","path":"actors/smith"})") && session.cinematic()->actors.size() == 1 && session.cinematic()->lights.size() == 2, "what went along with him is gone as well");
            check(call("cinematic_undo") && session.cinematic()->actors.size() == 2 && call("cinematic_undo") && call("cinematic_undo") && call("cinematic_undo") && !reply.at("dirty").boolean && !call("cinematic_undo"), "undo to the beginning");
            check(call("cinematic_redo") && reply.at("dirty").boolean && session.cinematic()->shots[0].keys[1].fov == 50.0, "redo");
            std::size_t forms = 0;
            for (const char* path : {"", "shots/around", "shots/around/keys/0", "fades/open", "captions/s1", "actors/smith", "actors/smith/keys/0", "effects/embers", "lights/glow", "sky/0", "looks/0", "pictures/emblem", "choices/road", "choices/road/options/1", "cues/hum-1", "cues/told"}) {
                if (!call(std::string("cinematic_form {\"path\":\"") + path + "\"}")) { check(false, std::string("form ") + path + ": " + error); continue; }
                ++forms;
                const auto fields = reply.at("fields").arr;
                for (const auto& field : fields) { // writing back what it shows is always allowed and changes nothing
                    if (field.contains("standard")) continue;
                    Json op;
                    op.type = Json::Type::Object, op.obj["op"].type = op.obj["path"].type = Json::Type::String;
                    op.obj["op"].str = "set", op.obj["path"] = field.at("path"), op.obj["value"] = field.at("value");
                    check(edit(fuhglgraphics::io::writeJson(op, 0)) && reply.at("canRedo").boolean, "form and document agree at " + field.at("path").str + ": " + error);
                }
            }
            check(forms == 16, "a form for everything");
            check(call("cinematic_check") && reply.at("warnings").arr.empty(), "the example is fine");
            check(edit(R"({"op":"set","path":"lights/glow/point/place","value":"moon"},{"op":"set","path":"captions/s1/text","value":"Viel zu viele Worte fuer so wenig Zeit, niemand kann das lesen."},{"op":"set","path":"captions/s1/end","value":4700},{"op":"set","path":"shots/face/start","value":9000})") && call("cinematic_check") && reply.at("warnings").arr.size() == 3, "three things are wrong");
            check(!call("cinematic_close {\"discard\":false}") && !call(R"(cinematic_open {"asset":"chest"})") && !call("project_save") && call(R"(cinematic_at {"asset":"story","milliseconds":4300})") && reply.at("missing").str == "moon", "the draft is guarded and seen");
            check(call("cinematic_undo") && call("cinematic_save") && !reply.at("dirty").boolean && file() != before, "save: " + error);
            std::ofstream(root / "scenes/story.cinematic.json", std::ios::app) << " ";
            check(edit(R"({"op":"set","path":"bars","value":0})") && !call("cinematic_save") && call("cinematic_close {\"discard\":true}") && session.cinematic() == nullptr, "a file changed by somebody else is kept");
            check(call(R"(cinematic_open {"asset":"credits"})") && edit(R"({"op":"set","path":"duration","value":16000})"), "a new one: " + error);
            while (!session.cinematic()->shots.empty()) edit("{\"op\":\"remove\",\"path\":\"shots/" + session.cinematic()->shots[0].id + "\"}");
            check(edit(R"({"op":"template","kind":"ride","at":0,"place":"gate"},{"op":"template","kind":"talk","at":5000,"place":"fire"},{"op":"template","kind":"title","at":10000})") && session.cinematic()->shots.size() == 2 && session.cinematic()->shots[0].end == 5000, "templates: " + error);
            check(!edit(R"({"op":"template","kind":"ride","at":2000})") && call("cinematic_save") && call("cinematic_close {\"discard\":false}"), "no room: " + error);
        }
        // An export takes every picture of a film along, and says when one is missing.
        std::vector<std::string> files;
        Manifest manifest;
        check(loadManifest(root, manifest, error) && collectExportFiles(root, manifest, files, error) && std::count(files.begin(), files.end(), "pictures/dawn/040.jpg") == 1 && std::count(files.begin(), files.end(), "pictures/dawn.film.json") == 1, "export: " + error);
        std::filesystem::remove(root / "pictures/dawn/017.jpg");
        check(!collectExportFiles(root, manifest, files, error) && error.find("017.jpg") != std::string::npos, "a missing picture is named");
        std::filesystem::remove_all(root);
    }
    std::cout << (failures ? "Cinematic: failed\n" : "Cinematic: all good\n");
    return failures ? 1 : 0;
}
