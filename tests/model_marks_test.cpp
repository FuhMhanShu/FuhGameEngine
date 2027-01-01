// VFX-D: marks on the time line of an animation, body parts as anchors and
// effects at moving things. Without a graphics context.
#include <fuhgame/project/manifest.hpp>
#include <fuhgame/project/mesh_library.hpp>
#include <fuhgame/runtime/game_sounds.hpp>
#include <fuhgame/runtime/model_marks.hpp>

#include <cmath>
#include <iostream>

using namespace fuhgame;
using runtime::FigurePose;
using fuhgl::math::Vec3;
using fuhglgraphics::io::Json;

namespace {
int failures = 0;
std::string error;
#define CHECK(condition) do { if (!(condition)) { ++failures; std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; } } while (false)

Json parse(const std::string& text) { Json value; fuhglgraphics::io::parseJson(text, value, &error); return value; }
bool near(float a, float b) { return std::abs(a - b) < 1e-3f; }
/// Counts what starts and remembers where the effects are.
struct Sink : runtime::EffectEventSink {
    int started = 0, stopped = 0;
    void onEffectLayer(runtime::EffectTransition t, const runtime::EffectLayerView&) noexcept override { ++(t == runtime::EffectTransition::Start ? started : stopped); }
};
std::vector<Vec3> places(const runtime::EffectPool& pool) {
    std::vector<Vec3> out;
    pool.forEachActiveLayer([&](const runtime::EffectLayerView& view) { out.push_back({view.position.x, view.position.y, view.position.z}); });
    return out;
}
} // namespace

int main() {
    // The document: strict, sorted, and the same after a round trip.
    std::vector<project::ModelMark> marks;
    CHECK(project::decodeModelMarks(parse(R"([{"at":0.5,"effect":"spark","socket":"hand.r","follow":true,"offset":[0,0,-0.5]},{"at":0.1,"sound":"swing"}])"), marks, error));
    CHECK(marks.size() == 2 && marks[0].sound == "swing" && marks[1].follow);
    std::vector<project::ModelMark> again;
    CHECK(project::decodeModelMarks(project::encodeModelMarks(marks), again, error) && again == marks);
    for (const char* wrong : {R"([{"at":1,"effect":"spark"}])", R"([{"at":-0.1,"effect":"spark"}])", R"([{"at":0.5}])", R"([{"effect":"spark"}])", R"([{"at":0.5,"effect":"spark","bone":"x"}])",
                              R"([{"at":0.5,"effect":"spark","offset":[0,1]}])", R"({"at":0.5})"}) {
        CHECK(!project::decodeModelMarks(parse(wrong), again, error) && again == marks);
    }
    std::string many = "[";
    for (int i = 0; i < 17; ++i) many += std::string(i ? "," : "") + R"({"at":0,"sound":"x"})";
    CHECK(!project::decodeModelMarks(parse(many + "]"), again, error));

    // project.json keeps them; without marks nothing is written.
    project::Manifest manifest;
    manifest.projectId = "marks", manifest.name = "Marks", manifest.engineVersion = "0.1.0";
    project::MeshSettings settings;
    settings.id = "fighter-attack", settings.marks = marks;
    CHECK(!settings.unchanged());
    manifest.meshes.push_back(settings);
    std::string text;
    project::Manifest loaded;
    CHECK(project::encodeManifest(manifest, text, error) && project::decodeManifest(text, loaded, error));
    CHECK(loaded.meshes.size() == 1 && loaded.meshes[0].marks && *loaded.meshes[0].marks == marks);
    manifest.meshes[0].marks.reset(), manifest.meshes[0].percent = 50;
    CHECK(project::encodeManifest(manifest, text, error) && text.find("marks\":") == std::string::npos);

    // A body part in the world: turned, scaled and with an offset.
    std::vector<project::ModelSocket> sockets(1);
    sockets[0].name = "hand.r";
    for (int i = 0; i < 10; ++i) { project::ModelSocket::Place place; place.at[0] = 1.f, place.at[1] = float(i), place.at[2] = 0.f; sockets[0].frames.push_back(place); }
    const float quarter = 1.5707963f;
    auto at = runtime::socketPoint(sockets, "hand.r", {{10.f, 0.f, 0.f}, quarter, {2.f, 2.f, 2.f}, 3}, {0.f, 0.f, 0.f});
    CHECK(near(at.x, 10.f) && near(at.y, 6.f) && near(at.z, -2.f));
    at = runtime::socketPoint(sockets, "missing", {{10.f, 1.f, 0.f}, 0.f, {1.f, 1.f, 1.f}, 3});
    CHECK(near(at.x, 10.f) && near(at.y, 1.f));

    project::EffectDefinition effect;
    CHECK(project::decodeEffectDefinition(R"({"formatVersion":1,"name":"Funke","duration":0.5,"loop":false,"layers":[{"id":"glow","kind":"light","start":0,"end":0.5,"color":[1,1,1,1],"intensity":1,"size":1}]})", effect, error));
    Sink sink;
    runtime::EffectPool pool;
    CHECK(pool.registerRecipe("spark", effect, error) && pool.setSink(&sink));
    entity::Registry registry;
    runtime::ModelMarks player;
    const runtime::ModelMarks::Model strike{&marks, &sockets, 10};
    const auto sounds = [&] { int count = 0; std::vector<entity::Entity> heard; registry.each<runtime::PlaySound>([&](entity::Entity e, const runtime::PlaySound&) { ++count; heard.push_back(e); }); for (const auto e : heard) registry.destroy(e); return count; };
    const auto show = [&](std::size_t frame, float x = 0.f, runtime::EffectPool* to = nullptr) {
        player.show("hero", strike, {{x, 0.f, 0.f}, 0.f, {1.f, 1.f, 1.f}, frame});
        player.finish(registry, to ? to : &pool, 8);
    };
    // One blow: the sound at frame 1, the spark at frame 5, each once, also when frames are skipped or held.
    show(0);
    CHECK(sink.started == 0 && sounds() == 0);
    show(3);
    CHECK(sounds() == 1 && sink.started == 0);
    show(6), show(6), show(6);
    CHECK(sink.started == 1 && player.played() == 1 && sounds() == 0);
    // It stays at the hand.
    show(7, 5.f);
    CHECK(places(pool).size() == 1 && near(places(pool)[0].x, 6.f) && near(places(pool)[0].y, 7.f) && near(places(pool)[0].z, -.5f));
    // The next round of the same clip.
    show(0), show(5);
    CHECK(sink.started == 2 && sounds() == 1);
    // The figure is gone: what followed it runs out where it is, its clip starts anew later.
    player.finish(registry, &pool, 8);
    CHECK(pool.activeCount() == 2 && near(places(pool)[0].x, 1.f));
    for (int i = 0; i < runtime::ModelMarks::runOut; ++i) player.finish(registry, &pool, 8);
    CHECK(pool.activeCount() == 0 && sink.stopped == 2);
    // Somebody who appears in the middle of his walk does not do everything at once.
    show(9);
    CHECK(sink.started == 2 && sounds() == 0);
    // A full renderer: the game goes on, only the spark is missing. Effects off: the sound stays.
    player.clear();
    player.show("hero", strike, {{}, 0.f, {1.f, 1.f, 1.f}, 0}), player.finish(registry, &pool, 0);
    player.show("hero", strike, {{}, 0.f, {1.f, 1.f, 1.f}, 6}), player.finish(registry, &pool, 0);
    CHECK(sink.started == 2 && sounds() == 1);
    player.clear();
    player.show("hero", strike, {{}, 0.f, {1.f, 1.f, 1.f}, 6}), player.finish(registry, nullptr, 8);
    CHECK(sink.started == 2);
    player.clear();

    // Effects of rules stay at a thing that rolls away and end by themselves.
    runtime::AnchoredEffects anchored;
    runtime::EffectHandle handle;
    CHECK(pool.start("spark", {1.f, 0.f, 0.f}, handle, error));
    anchored.add(handle, "barrel");
    anchored.update(pool, [](const std::string& id, Vec3& place) { place = {4.f, 1.f, 0.f}; return id == "barrel"; });
    CHECK(places(pool).size() == 1 && near(places(pool)[0].x, 4.f) && anchored.count() == 1);
    pool.advance(1.0);
    anchored.update(pool, [](const std::string&, Vec3&) { return true; });
    CHECK(anchored.count() == 0);

    if (!failures) std::cout << "model marks: document, sockets, timing, following effects and budget passed\n";
    return failures;
}
