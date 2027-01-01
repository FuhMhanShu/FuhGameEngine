#include <fuhgame/runtime/effect_pool.hpp>
#include <fuhgame/runtime/effect_render_bridge.hpp>
#include <fuhgame/runtime/effect_particle_renderer.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>

using namespace fuhgame::project;
using namespace fuhgame::runtime;
namespace fs = std::filesystem;

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; \
} } while (0)

struct Event {
    EffectTransition transition;
    EffectHandle handle;
    std::size_t layer;
    double elapsed;
};
struct Recorder final : EffectEventSink {
    std::array<Event, 512> events{};
    std::size_t count = 0;
    std::size_t advances = 0, activeAtAdvance = 0;
    double lastDelta = -1;
    void onEffectAdvance(const EffectPool& pool, double seconds) noexcept override {
        ++advances;
        lastDelta = seconds;
        activeAtAdvance = 0;
        pool.forEachActiveLayer([&](const EffectLayerView&) { ++activeAtAdvance; });
    }
    void onEffectLayer(EffectTransition transition, const EffectLayerView& view) noexcept override {
        if (count < events.size()) events[count] = {transition, view.instance, view.layerIndex, view.elapsed};
        ++count;
    }
    bool matches(std::size_t index, EffectTransition type, EffectHandle handle, std::size_t layer, double elapsed) const {
        if (index >= count || index >= events.size()) return false;
        const auto& event = events[index];
        return event.transition == type && event.handle == handle && event.layer == layer && event.elapsed == elapsed;
    }
};

EffectDefinition recipe(bool loop = false) {
    EffectDefinition definition;
    definition.name = "Spark";
    definition.duration = 1.0;
    definition.loop = loop;
    definition.layers = {
        {"initial", EffectLayerKind::Particles, 0.0, 0.25, {}, 2.0, 1.0, {1, 0.25, 0, 0.5}},
        {"flash", EffectLayerKind::Light, 0.25, 0.5, {}, 4.0, 2.0, {0.5, 1, 0.5, 0.5}},
        {"short", EffectLayerKind::Particles, 0.25, 0.375, {}, 1.0, 1.0, {1, 1, 1, 1}}
    };
    return definition;
}

void concurrentChecks() {
    Recorder sink;
    EffectPool pool(2);
    std::string error;
    CHECK(pool.setSink(&sink));
    CHECK(pool.registerRecipe("spark", recipe(), error));
    EffectHandle first, second, reused;
    CHECK(pool.start("spark", {1, 2, 3}, first, error));
    CHECK(pool.start("spark", {-1, 0, 4}, second, error));
    CHECK(first != second && pool.activeCount() == 2);
    CHECK(sink.matches(0, EffectTransition::Start, first, 0, 0) &&
          sink.matches(1, EffectTransition::Start, second, 0, 0));
    CHECK(!pool.setSink(nullptr));
    EffectHandle unchanged = second;
    CHECK(!pool.start("spark", {}, unchanged, error) && unchanged == second && sink.count == 2);
    CHECK(!pool.advance(-1) && !pool.advance(std::numeric_limits<double>::quiet_NaN()) && sink.count == 2 && sink.advances == 0);
    CHECK(!pool.move(first, {std::numeric_limits<float>::infinity(), 0, 0}));
    // Cross both edges of a short layer; stop precedes start at a shared time.
    CHECK(pool.advance(0.5));
    CHECK(sink.count == 12 && sink.advances == 1 && sink.lastDelta == 0.5 && sink.activeAtAdvance == 0);
    CHECK(sink.matches(2, EffectTransition::Stop, first, 0, 0.25));
    CHECK(sink.matches(3, EffectTransition::Start, first, 1, 0.25));
    CHECK(sink.matches(4, EffectTransition::Start, first, 2, 0.25));
    CHECK(sink.matches(5, EffectTransition::Stop, first, 2, 0.375));
    CHECK(sink.matches(6, EffectTransition::Stop, first, 1, 0.5));
    CHECK(sink.matches(7, EffectTransition::Stop, second, 0, 0.25));
    CHECK(pool.stop(first) && !pool.stop(first));
    CHECK(pool.start("spark", {}, reused, error) && reused.slot == first.slot && reused != first);
    CHECK(!pool.active(first) && !pool.move(first, {}) && pool.active(second));
    CHECK(pool.advance(0.5) && !pool.active(second) && pool.active(reused));
    CHECK(pool.move(reused, {7, 8, 9}));
    double elapsed = -1;
    CHECK(pool.elapsed(reused, elapsed) && elapsed == 0.5);
    CHECK(!pool.elapsed(first, elapsed) && elapsed == 0.5);
    pool.clear();
    CHECK(pool.activeCount() == 0 && !pool.active(reused) && pool.recipeCount() == 1);
    CHECK(pool.setSink(nullptr));
    CHECK(!pool.start("unknown", {}, unchanged, error) && unchanged == second);
    CHECK(!pool.start("spark", {0, 0, std::numeric_limits<float>::quiet_NaN()}, unchanged, error));
    EffectPool empty(0), oversized(1000);
    CHECK(empty.registerRecipe("spark", recipe(), error) && !empty.start("spark", {}, unchanged, error));
    CHECK(oversized.capacity() == EffectPool::maxInstances);
}

void budgetAndTeardownChecks() {
    Recorder sink;
    std::string error;
    {
        EffectPool pool;
        CHECK(pool.setSink(&sink) && pool.registerRecipe("spark", recipe(true), error));
        std::array<EffectHandle, EffectPool::maxInstances> handles{};
        for (auto& handle : handles) CHECK(pool.start("spark", {}, handle, error));
        EffectHandle rejected;
        CHECK(pool.activeCount() == handles.size() && !pool.start("spark", {}, rejected, error) && !rejected);
        CHECK(pool.stop(handles[0]) && sink.matches(handles.size(), EffectTransition::Stop, handles[0], 0, 0));
        CHECK(pool.start("spark", {}, rejected, error) && rejected != handles[0]);
        pool.clear();
        CHECK(pool.activeCount() == 0 && sink.count == 2 * handles.size() + 2);
        // Destruction stops a still-active layer too.
        CHECK(pool.start("spark", {}, rejected, error));
    }
    CHECK(sink.count == 2 * EffectPool::maxInstances + 4 &&
          sink.events[sink.count - 1].transition == EffectTransition::Stop);
}

void loopAndSnapshotChecks() {
    Recorder sink;
    std::string error;
    EffectPool pool;
    CHECK(pool.setSink(&sink) && pool.registerRecipe("spark", recipe(true), error));
    EffectHandle first, replacement;
    CHECK(pool.start("spark", {}, first, error));
    CHECK(pool.advance(1.0));
    double elapsed = -1;
    CHECK(pool.elapsed(first, elapsed) && elapsed == 0 && sink.count == 7 &&
          sink.matches(6, EffectTransition::Start, first, 0, 0));
    auto newer = recipe(false);
    newer.layers.clear();
    CHECK(pool.registerRecipe("spark", newer, error) && pool.start("spark", {}, replacement, error));
    CHECK(pool.activeCount() == 2 && sink.count == 7);
    EffectAdvanceStats stats;
    CHECK(pool.advance(10000.25, &stats) && stats.coalescedInstances == 1);
    CHECK(pool.elapsed(first, elapsed) && elapsed == 0.25 && !pool.active(replacement));
    CHECK(sink.count == 10 && sink.matches(7, EffectTransition::Stop, first, 0, 0) &&
          sink.matches(8, EffectTransition::Start, first, 1, 0.25) &&
          sink.matches(9, EffectTransition::Start, first, 2, 0.25));
    CHECK(pool.advance(std::numeric_limits<double>::max(), &stats) && stats.coalescedInstances == 1);
    pool.clearRecipes();
    CHECK(pool.activeCount() == 0 && pool.recipeCount() == 0);
    CHECK(!pool.registerRecipe("bad/path", newer, error));
    newer.duration = 0;
    CHECK(!pool.registerRecipe("bad", newer, error));
}

void renderBridgeChecks() {
    EffectPool pool;
    std::string error;
    CHECK(pool.registerRecipe("spark", recipe(), error));
    EffectHandle first, second;
    CHECK(pool.start("spark", {1, 2, 3}, first, error) && pool.start("spark", {-1, 0, 0}, second, error));
    unsigned firstSeed = 0;
    std::size_t emitterCount = 0;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        fuhglgraphics::particles::EmitterConfig config;
        fuhgl::render::Light light;
        CHECK(effectEmitterConfig(view, config));
        CHECK(config.rate == 160.f && config.alpha == 0.5f && config.color.y == 0.25f);
        CHECK(config.position.x == view.position.x && config.seed != 0 && !effectPointLight(view, light));
        if (emitterCount++ == 0) firstSeed = config.seed;
        else CHECK(firstSeed != config.seed);
    });
    CHECK(emitterCount == 2);
    CHECK(pool.advance(0.25));
    std::vector<fuhgl::render::Light> lights(1);
    lights[0].intensity = 99;
    CHECK(appendEffectLights(pool, lights, 2) == 1 && lights.size() == 2);
    CHECK(lights[0].intensity == 99 && lights[1].position.x == 1 &&
          lights[1].intensity == 2 && lights[1].range == 8);
    CHECK(appendEffectLights(pool, lights, 2) == 0);
    EffectBudget dark;
    dark.lights = 0;
    CHECK(appendEffectLights(pool, lights, dark) == 0 && appendEffectLights(pool, lights, EffectBudget{}) == 2);
    lights.resize(fuhgl::render::kMaxLights);
    CHECK(appendEffectLights(pool, lights, 1000) == 0);
    pool.clear();
    lights.clear();
    CHECK(appendEffectLights(pool, lights) == 0);

    // Authored parameters reach the actual renderer descriptor; intensity
    // scales the authored rate but cannot bypass the legacy budget.
    auto enhanced = recipe();
    auto& authored = enhanced.layers[0].emitter.emplace();
    authored.rate = 800; authored.speed = 4; authored.lifetime = 0.6;
    authored.spawnBox = {1, 0, 2}; authored.direction = {0, -1, 0};
    authored.spread = .1; authored.grow = .2; authored.gravity = -9;
    authored.wind = {1, 2, 3}; authored.drag = 2;
    authored.blend = EffectBlend::Alpha; authored.temperature = 2200;
    authored.streak = .02;
    CHECK(pool.registerRecipe("rain", enhanced, error) && pool.start("rain", {}, first, error));
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        fuhglgraphics::particles::EmitterConfig config;
        CHECK(effectEmitterConfig(view, config));
        CHECK(config.rate == 1000 && config.speed == 4 && config.lifetime == .6f);
        CHECK(config.spawnBox.z == 2 && config.direction.y == -1 && config.spread == .1f);
        CHECK(config.grow == .2f && config.gravity == -9 && config.wind.z == 3 && config.drag == 2);
        CHECK(config.blend == fuhglgraphics::particles::BlendMode::Alpha &&
              config.temperature == 2200 && config.streak == .02f && !config.flame);
    });
    pool.clear();
}

void lightCurveChecks() {
    EffectPool pool;
    auto curved = recipe(true);
    curved.layers[1].intensityCurve = {{0, 0}, {0.5, 1}, {1, 0}};
    std::string error;
    EffectHandle handle;
    CHECK(pool.registerRecipe("pulse", curved, error) && pool.start("pulse", {}, handle, error));
    const auto checkIntensity = [&](float expected) {
        std::vector<fuhgl::render::Light> lights;
        CHECK(appendEffectLights(pool, lights) == 1 && lights.size() == 1);
        if (lights.size() == 1) CHECK(lights[0].intensity == expected && lights[0].range == 8);
    };
    CHECK(pool.advance(0.25)); checkIntensity(0);
    CHECK(pool.advance(0.0625)); checkIntensity(1);
    CHECK(pool.advance(0.0625)); checkIntensity(2);
    CHECK(pool.advance(0.0625)); checkIntensity(1);
    CHECK(pool.advance(0.0625));
    std::vector<fuhgl::render::Light> lights;
    CHECK(appendEffectLights(pool, lights) == 0);
    CHECK(pool.advance(0.875)); checkIntensity(2); // same phase after wrap
    pool.clear();
    CHECK(pool.start("pulse", {}, handle, error) && pool.advance(0.375));
    checkIntensity(2); // same phase after explicit replay
}

void emissionCurveChecks() {
    EffectPool pool;
    auto curved = recipe(true);
    auto& particle = curved.layers[0];
    particle.start = 0.125; particle.end = 0.625;
    particle.emissionCurve = {{0, 0}, {0.5, 1}, {1, 0}};
    // The factor acts on the already capped birth rate of 1000/s.
    particle.emitter.emplace().rate = 800;
    std::string error;
    EffectHandle handle;
    CHECK(pool.registerRecipe("envelope", curved, error) && pool.start("envelope", {}, handle, error));
    const auto checkRate = [&](float expected) {
        std::size_t count = 0;
        pool.forEachActiveLayer([&](const EffectLayerView& view) {
            if (view.layerIndex != 0) return;
            fuhglgraphics::particles::EmitterConfig config;
            CHECK(effectEmitterConfig(view, config));
            CHECK(config.rate == expected && config.alpha == 0.5f && config.color.y == 0.25f);
            ++count;
        });
        CHECK(count == 1);
    };
    CHECK(pool.advance(0.125)); checkRate(0);
    CHECK(pool.advance(0.125)); checkRate(500);
    CHECK(pool.advance(0.125)); checkRate(1000);
    CHECK(pool.advance(0.125)); checkRate(500);
    CHECK(pool.advance(0.125));
    std::size_t count = 0;
    pool.forEachActiveLayer([&](const EffectLayerView& view) { if (view.layerIndex == 0) ++count; });
    CHECK(count == 0);
    CHECK(pool.advance(0.75)); checkRate(1000);
    pool.clear();
    CHECK(pool.start("envelope", {}, handle, error) && pool.advance(0.375));
    checkRate(1000);
    // The same envelope works with the legacy emitter (no authored emitter).
    pool.clear();
    particle.emitter.reset();
    CHECK(pool.registerRecipe("default", curved, error) && pool.start("default", {}, handle, error));
    CHECK(pool.advance(0.25)); checkRate(80);
    CHECK(pool.advance(0.125)); checkRate(160);
}

void sizeOverLifeChecks() {
    EffectPool pool;
    auto curved = recipe(true);
    auto& particle = curved.layers[0];
    particle.start = 0.125; particle.end = 0.625;
    particle.sizeOverLife = {{0, 1}, {0.5, 0.25}, {1, 0}};
    particle.alphaOverLife = {{0, 0}, {0.5, 1}, {1, 0}};
    particle.colorOverLife = {{0,{1,1,1}},{.5,{0,.5,.25}},{1,{0,1,0}}};
    particle.emissionCurve = {{0, 0}, {0.5, 1}, {1, 0}};
    std::string error;
    EffectHandle handle;
    CHECK(pool.registerRecipe("size-curve", curved, error) && pool.start("size-curve", {}, handle, error));
    const auto checkCurve = [&](float expectedRate) {
        std::size_t count = 0;
        pool.forEachActiveLayer([&](const EffectLayerView& view) {
            if (view.layerIndex != 0) return;
            fuhglgraphics::particles::EmitterConfig config;
            CHECK(effectEmitterConfig(view, config));
            CHECK(config.sizeOverLife.size() == 3 && config.sizeOverLife.sample(0.f) == 1.f &&
                  config.sizeOverLife.sample(.25f) == .625f && config.sizeOverLife.sample(.5f) == .25f &&
                  config.sizeOverLife.sample(1.f) == 0.f);
            CHECK(config.alphaOverLife.size() == 3 && config.alphaOverLife.sample(0.f) == 0.f &&
                  config.alphaOverLife.sample(.25f) == .5f && config.alphaOverLife.sample(.5f) == 1.f &&
                  config.alphaOverLife.sample(1.f) == 0.f);
            CHECK(config.rate == expectedRate && config.alpha == 0.5f && config.color.y == 0.25f);
            const auto rgb=config.colorOverLife.sample(.25f);
            CHECK(config.colorOverLife.size()==3 && rgb.x==.5f && rgb.y==.75f && rgb.z==.625f);
            // Deleting the size envelope must preserve all existing emitter controls.
            auto uncurvedLayer = *view.layer;
            uncurvedLayer.sizeOverLife.clear();
            auto uncurvedView = view;
            uncurvedView.layer = &uncurvedLayer;
            fuhglgraphics::particles::EmitterConfig uncurved;
            CHECK(effectEmitterConfig(uncurvedView, uncurved) && uncurved.sizeOverLife.size() == 0 &&
                  uncurved.sizeOverLife.sample(.25f) == 1.f && uncurved.rate == config.rate &&
                  uncurved.size == config.size && uncurved.grow == config.grow && uncurved.seed == config.seed &&
                  uncurved.alphaOverLife.size() == 3 && uncurved.alphaOverLife.sample(.25f) == .5f);
            uncurvedLayer = *view.layer;
            uncurvedLayer.alphaOverLife.clear();
            CHECK(effectEmitterConfig(uncurvedView, uncurved) && uncurved.alphaOverLife.size() == 0 &&
                  uncurved.alphaOverLife.sample(.25f) == 1.f && uncurved.sizeOverLife.sample(.5f) == .25f &&
                  uncurved.alpha == config.alpha && uncurved.rate == config.rate && uncurved.seed == config.seed);
            uncurvedLayer.alphaOverLife = {{0,0},{.5,1},{.5000000000000001,0},{1,0}};
            CHECK(!effectEmitterConfig(uncurvedView, config) && config.alphaOverLife.size() == 3 &&
                  config.alphaOverLife.sample(.5f) == 1.f && config.sizeOverLife.sample(.5f) == .25f &&
                  config.rate == expectedRate);
            uncurvedLayer = *view.layer;
            uncurvedLayer.colorOverLife.clear();
            CHECK(effectEmitterConfig(uncurvedView,uncurved) && uncurved.colorOverLife.size()==0 &&
                  uncurved.colorOverLife.sample(.25f).x==1.f && uncurved.colorOverLife.sample(.25f).y==1.f &&
                  uncurved.colorOverLife.sample(.25f).z==1.f && uncurved.rate==expectedRate &&
                  uncurved.sizeOverLife.sample(.5f)==.25f && uncurved.alphaOverLife.sample(.5f)==1.f &&
                  uncurved.seed==config.seed && uncurved.alpha==config.alpha);
            uncurvedLayer.colorOverLife={{0,{1,1,1}},{1,{0,2,1}}};
            CHECK(!effectEmitterConfig(uncurvedView,config) && config.colorOverLife.size()==3 &&
                  config.colorOverLife.sample(.25f).y==.75f && config.rate==expectedRate);
            uncurvedLayer = *view.layer;
            // Invalid direct descriptors cannot silently clear the output.
            uncurvedLayer.sizeOverLife = {{0,1},{0.5,1},{0.5000000000000001,0},{1,0}};
            CHECK(!effectEmitterConfig(uncurvedView, config) && config.sizeOverLife.size() == 3 &&
                  config.sizeOverLife.sample(.5f) == .25f && config.rate == expectedRate);
            ++count;
        });
        CHECK(count == 1);
    };
    CHECK(pool.advance(0.125)); checkCurve(0);
    CHECK(pool.advance(0.125)); checkCurve(80);
    CHECK(pool.advance(0.125)); checkCurve(160);
    CHECK(pool.advance(0.125)); checkCurve(80);
    CHECK(pool.advance(0.875)); checkCurve(160);
    pool.clear();
    CHECK(pool.start("size-curve", {}, handle, error) && pool.advance(0.375)); checkCurve(160);
}

void spawnBurstChecks() {
    // Collect during the real presentation callback, not after it has consumed
    // the interval. Non-particle layers and zero ticks must never emit.
    struct BurstRecorder final : EffectEventSink {
        int count=0;
        void onEffectLayer(EffectTransition, const EffectLayerView&) noexcept override {}
        void onEffectAdvance(const EffectPool& pool, double) noexcept override {
            count=0;
            pool.forEachActiveLayer([&](const EffectLayerView& view) {
                count+=effectBurstCount(view);
            });
        }
    } sink;
    EffectPool pool;
    auto definition=recipe(true);
    definition.layers.resize(2);
    auto& particle=definition.layers[0];
    particle.start=.125; particle.end=.875;
    particle.emissionCurve={{0,0},{1,0}};
    particle.bursts={{0,16},{.0625,32},{.125,64},{.1875,4096},{.21875,4096},{.5,128}};
    std::string error;
    EffectHandle handle;
    CHECK(pool.setSink(&sink) && pool.registerRecipe("burst",definition,error) &&
          pool.start("burst",{},handle,error));
    const auto tick=[&](double dt,int expected) {
        CHECK(pool.advance(dt) && sink.count==expected);
        // No stale interval after delivery, including a zero tick.
        pool.forEachActiveLayer([&](const EffectLayerView& view) {
            CHECK(effectBurstCount(view)==0);
            if (view.layerIndex==0) {
                fuhglgraphics::particles::EmitterConfig emitter;
                CHECK(effectEmitterConfig(view,emitter) && emitter.rate==0);
            }
        });
    };
    tick(.125,0); // exact start, no positive active duration
    tick(0,0);
    tick(.03125,16);
    tick(.03125,32); // exact nonzero key
    tick(0,0);
    tick(.0625,64);
    tick(.09375,4096); // two simultaneous-in-tick requests saturate
    tick(.03125,0);
    tick(.25,128); // within final .1 seconds
    tick(.375,0); // wrap exactly, no previous cycle replay
    tick(.1875,48); // first positive active tick in new cycle
    tick(0,0);
    pool.clear();
    CHECK(pool.start("burst",{},handle,error));
    tick(.5,0); // all early requests beyond catch-up, no backlog
    tick(.125,128);
    tick(.25,0); // exclusive end
    pool.clear();
    CHECK(pool.start("burst",{},handle,error));
    EffectAdvanceStats stats;
    CHECK(pool.advance(9.1875,&stats) && stats.coalescedInstances==1 && sink.count==48);
    tick(.03125,0);
    CHECK(pool.stop(handle));
    tick(.125,0);

    // A fully skipped short layer still receives the logical transitions but
    // no drawable burst. A later generation starts with its own interval.
    definition.layers[0].end=.1875;
    definition.layers[0].bursts={{0,128}};
    CHECK(pool.registerRecipe("short-burst",definition,error) &&
          pool.start("short-burst",{},handle,error));
    tick(.25,0);
    pool.clear();
    CHECK(pool.start("short-burst",{},handle,error));
    tick(.15625,128);
}

void unavailableRendererChecks() {
    // No context is created in the unit executable. Presentation failure
    // must not change logical lifetime, handles, or the renderer slot cap.
    EffectParticleRenderer renderer;
    EffectPool pool;
    std::string error;
    CHECK(pool.setSink(&renderer) && pool.registerRecipe("spark", recipe(), error));
    std::array<EffectHandle, EffectParticleRenderer::maxSystems + 1> handles{};
    for (auto& handle : handles) CHECK(pool.start("spark", {}, handle, error));
    CHECK(pool.advance(0.01));
    CHECK(pool.activeCount() == handles.size() && renderer.readyCount() == 0 &&
          renderer.failedCount() == EffectParticleRenderer::maxSystems &&
          renderer.pendingCount() == 1 && renderer.allocatedCount() == 0);
    CHECK(pool.advance(0.01) && renderer.createdCount() == 0 && renderer.reusedCount() == 0);
    CHECK(pool.stop(handles.front()) && pool.advance(0.01));
    CHECK(pool.activeCount() == EffectParticleRenderer::maxSystems &&
          renderer.failedCount() == EffectParticleRenderer::maxSystems && renderer.pendingCount() == 0);
    pool.clear();
    CHECK(renderer.failedCount() == 0 && renderer.idleCount() == 0 &&
          pool.activeCount() == 0 && pool.setSink(nullptr));
    renderer.clear();
}

void ribbonChecks() {
    EffectPool pool;
    EffectDefinition definition;
    definition.name = "Ribbon";
    definition.duration = 2;
    definition.loop = true;
    EffectLayer layer;
    layer.id = "beam"; layer.kind = EffectLayerKind::Trail;
    layer.start = .5; layer.end = 1.5;
    layer.intensity = .5; layer.size = 2; layer.color = {0,1,1,.5};
    layer.ribbon = EffectRibbon{{{0,0,0},{1,1,0}}, .25, EffectBlend::Alpha};
    definition.layers = {layer};
    std::string error;
    EffectHandle first;
    CHECK(pool.registerRecipe("beam", definition, error) && pool.start("beam", {2,3,4}, first,error));
    CHECK(gatherEffectRibbons(pool).empty());
    CHECK(pool.advance(.5));
    const auto paths = gatherEffectRibbons(pool);
    CHECK(paths.size()==1);
    if (paths.size()==1) {
        const auto description=paths[0].draw();
        CHECK(description.count==2 && description.points==paths[0].points.data());
        CHECK(description.points[1].position.x==3 && description.points[1].position.y==4 &&
              description.points[1].position.z==4 && description.points[0].width==.5f &&
              description.points[0].color.w==.25f);
        CHECK(pool.move(first, {5,6,7}));
        const auto moved=gatherEffectRibbons(pool);
        CHECK(moved.size()==1 && moved[0].points[0].position.x==5 && paths[0].points[0].position.x==2);
    }
    CHECK(pool.advance(1) && gatherEffectRibbons(pool).empty());
    CHECK(pool.advance(1) && gatherEffectRibbons(pool).size()==1);
    CHECK(pool.stop(first) && gatherEffectRibbons(pool).empty());
    for (std::size_t n=0; n<65; ++n) {
        EffectHandle handle;
        CHECK(pool.start("beam", {}, handle, error));
    }
    CHECK(pool.advance(.5) && gatherEffectRibbons(pool).size()==64);
    pool.clear();
    CHECK(gatherEffectRibbons(pool).empty());
}

void decalBoxChecks() {
    EffectPool pool;
    EffectDefinition definition;
    definition.name = "Decal";
    definition.duration = 2;
    definition.loop = true;
    EffectLayer layer;
    layer.id = "mark"; layer.kind = EffectLayerKind::Decal;
    layer.start = .5; layer.end = 1.5; layer.assetId = "mark-image";
    layer.size = 2; layer.intensity = .5; layer.color = {.25,.5,1,.5};
    definition.layers = {layer};
    std::string error;
    auto assets = std::make_shared<ImportedEffectAssets>();
    auto& asset = (*assets)["mark-image"];
    asset.texture = ImportedEffectTexture{1,1};
    asset.bytes = {7}; // lease identity only; the GPU adapter must validate the pack.
    std::weak_ptr<const ImportedEffectAssets> weak = assets;
    CHECK(pool.registerRecipe("mark", definition, error, assets));
    CHECK(pool.registerRecipe("missing", definition, error));
    EffectHandle first, missing;
    CHECK(pool.start("mark", {2,3,4}, first,error));
    CHECK(pool.start("missing",{},missing,error));
    CHECK(gatherEffectDecals(pool).empty());
    CHECK(pool.advance(.5));
    auto boxes = gatherEffectDecals(pool);
    CHECK(boxes.size()==1);
    if (boxes.size()==1) {
        const auto& box = boxes[0];
        CHECK(box.instance==first && box.layerIndex==0 && box.textureAsset &&
              box.textureAsset.get()==&asset && box.decal.albedoTexture==nullptr &&
              box.decal.normalMap==nullptr && box.decal.materialIdMask==0xffffffffu);
        CHECK(box.decal.halfExtents.x==1 && box.decal.halfExtents.y==1 && box.decal.halfExtents.z==1 &&
              box.decal.albedo.x==.25f && box.decal.albedo.y==.5f && box.decal.albedo.z==1 &&
              box.decal.opacity==.25f);
        fuhgl::math::Vec2 uv;
        CHECK(fuhglgraphics::render::decalProject(box.decal.world.inverse(), box.decal.halfExtents,
                                                  {2,3,4}, {0,1,0}, uv) && uv.x==.5f && uv.y==.5f);
        CHECK(!fuhglgraphics::render::decalProject(box.decal.world.inverse(), box.decal.halfExtents,
                                                   {4,3,4}, {0,1,0}, uv));
        CHECK(pool.move(first,{5,6,7}));
        auto moved=gatherEffectDecals(pool);
        CHECK(moved.size()==1 && fuhglgraphics::render::decalProject(
            moved[0].decal.world.inverse(), moved[0].decal.halfExtents, {5,6,7},{0,1,0},uv));
        CHECK(fuhglgraphics::render::decalProject(box.decal.world.inverse(),box.decal.halfExtents,
                                                  {2,3,4},{0,1,0},uv));
    }
    CHECK(pool.move(first,{1000001,0,0}) && gatherEffectDecals(pool).empty());
    CHECK(pool.move(first,{}));
    CHECK(pool.advance(1) && gatherEffectDecals(pool).empty());
    CHECK(pool.advance(1) && gatherEffectDecals(pool).size()==1);
    CHECK(pool.stop(first) && gatherEffectDecals(pool).empty());
    // An invisible layer must not consume the cap; high intensity clamps to one.
    auto invisible=definition; invisible.layers[0].color[3]=0;
    auto bright=definition; bright.layers[0].intensity=100;
    CHECK(pool.registerRecipe("invisible",invisible,error,assets));
    CHECK(pool.registerRecipe("bright",bright,error,assets));
    EffectHandle zero;
    CHECK(pool.start("invisible",{},zero,error));
    std::array<EffectHandle,17> handles;
    for (auto& handle: handles) CHECK(pool.start("bright",{},handle,error));
    CHECK(pool.advance(.5));
    auto capped=gatherEffectDecals(pool);
    CHECK(capped.size()==16);
    if(capped.size()==16) {
        for (std::size_t i=0;i<capped.size();++i)
            CHECK(capped[i].instance==handles[i] && capped[i].decal.opacity==1);
    }
    capped.clear();
    assets.reset();
    pool.clearRecipes();
    CHECK(gatherEffectDecals(pool).empty() && !weak.expired());
    boxes.clear();
    CHECK(weak.expired());
}

void meshLeaseChecks() {
    EffectPool pool;
    std::string error;
    EffectDefinition definition;
    definition.name = "Mesh";
    definition.duration = 2;
    EffectLayer layer;
    layer.id = "mesh"; layer.kind = EffectLayerKind::Mesh;
    layer.assetId = "geometry"; layer.end = 2;
    definition.layers = {layer};
    auto assets = std::make_shared<ImportedEffectAssets>();
    auto& asset = (*assets)["geometry"];
    asset.mesh.emplace();
    asset.bytes = {7};
    std::weak_ptr<const ImportedEffectAssets> weak = assets;
    CHECK(pool.registerRecipe("mesh", definition, error, assets));
    EffectHandle first, second;
    CHECK(pool.start("mesh", {}, first, error));
    std::shared_ptr<const ImportedEffectAsset> lease;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        lease = view.meshAssetLease;
        CHECK(lease && lease.get() == view.importedAsset);
    });
    assets.reset();
    auto replacement = std::make_shared<ImportedEffectAssets>();
    auto& next = (*replacement)["geometry"];
    next.mesh.emplace();
    next.bytes = {9};
    CHECK(pool.registerRecipe("mesh", definition, error, replacement));
    CHECK(pool.start("mesh", {}, second, error));
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        CHECK(view.meshAssetLease && view.meshAssetLease->bytes.front() ==
              (view.instance == first ? 7 : 9));
    });
    pool.clear();
    pool.clearRecipes();
    CHECK(!weak.expired() && lease && lease->bytes.front()==7);
    lease.reset();
    CHECK(weak.expired());
}

void spriteLeaseChecks() {
    EffectPool pool;
    std::string error;
    auto definition = recipe();
    definition.layers.resize(1);
    definition.layers[0].assetId = "sprite";
    auto assets = std::make_shared<ImportedEffectAssets>();
    auto& asset = (*assets)["sprite"];
    asset.texture = ImportedEffectTexture{1,1};
    asset.bytes = {7}; // lease identity only; GPU adapter validates the pack
    std::weak_ptr<const ImportedEffectAssets> weak = assets;
    auto beam = definition;
    beam.layers[0].kind = EffectLayerKind::Trail;
    beam.layers[0].emitter.reset();
    beam.layers[0].ribbon = EffectRibbon{{{-1,0,0},{1,0,0}}, .2, EffectBlend::Alpha};
    CHECK(pool.registerRecipe("beam",beam,error,assets));
    EffectHandle beamHandle;
    CHECK(pool.start("beam",{},beamHandle,error));
    auto paths = gatherEffectRibbons(pool);
    CHECK(paths.size()==1 && paths[0].instance==beamHandle && paths[0].layerIndex==0 &&
          paths[0].textureAsset && paths[0].textureAsset->bytes.front()==7);
    CHECK(pool.stop(beamHandle));
    paths.clear();
    CHECK(pool.registerRecipe("sprite",definition,error,assets));
    EffectHandle first, second;
    CHECK(pool.start("sprite",{},first,error));
    std::shared_ptr<const ImportedEffectAsset> lease;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        lease = view.spriteAssetLease;
        CHECK(lease && lease.get()==view.importedAsset && !view.meshAssetLease);
    });
    assets.reset();
    auto replacement = std::make_shared<ImportedEffectAssets>();
    (*replacement)["sprite"].texture = ImportedEffectTexture{1,1};
    (*replacement)["sprite"].bytes = {9};
    CHECK(pool.registerRecipe("sprite",definition,error,replacement));
    CHECK(pool.start("sprite",{},second,error));
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        CHECK(view.spriteAssetLease && view.spriteAssetLease->bytes.front()==
              (view.instance==first ? 7 : 9));
    });
    pool.clearRecipes();
    CHECK(!weak.expired() && lease && lease->bytes.front()==7);
    lease.reset();
    CHECK(weak.expired());
}

void catalogChecks() {
    const auto root = fs::temp_directory_path() / ("fuhgame-effect-pool-" + std::to_string(std::random_device{}()));
    std::error_code ec;
    if (!fs::create_directory(root, ec)) { CHECK(false); return; }
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); } } cleanup{root};
    Manifest manifest;
    manifest.projectId = "pool-test"; manifest.name = "Pool test"; manifest.engineVersion = "1";
    manifest.assets = {{"spark", "spark.vfx.json", {}, {}, {}}};
    std::string error;
    EffectPool pool;
    CHECK(pool.registerRecipe("old", recipe(), error));
    CHECK(saveEffectDefinition(root, manifest, "spark", recipe(), error));
    CHECK(pool.loadCatalog(root, manifest, error) && pool.recipeCount() == 1);
    EffectHandle handle;
    CHECK(!pool.start("old", {}, handle, error) && pool.start("spark", {}, handle, error));
    CHECK(!pool.loadCatalog(root, manifest, error) && pool.active(handle));
    pool.clear();
    manifest.assets.push_back({"missing", "missing.vfx.json", {}, {}, {}});
    CHECK(!pool.loadCatalog(root, manifest, error) && pool.recipeCount() == 1);
    CHECK(pool.start("spark", {}, handle, error));
}
} // namespace

void movingTrails() {
    EffectDefinition definition;
    definition.name = "Comet"; definition.duration = 1; definition.loop = true;
    EffectLayer layer;
    layer.id = "tail"; layer.kind = EffectLayerKind::Trail; layer.start = 0; layer.end = 1;
    layer.ribbon = EffectRibbon{{}, .5, EffectBlend::Additive, .5};
    definition.layers = {layer};
    EffectPool pool;
    EffectTrails trails;
    std::string error;
    EffectHandle comet;
    CHECK(pool.registerRecipe("comet", definition, error) && pool.start("comet", {0, 1, 0}, comet, error));
    for (int i = 0; i < 90; ++i) { // across the end of a cycle: the band does not tear
        CHECK(pool.move(comet, {float(i) * 0.1f, 1, 0}) && pool.advance(1.0 / 60));
        trails.advance(pool, 1.0 / 60);
    }
    CHECK(gatherEffectRibbons(pool).empty()); // without the history there is nothing to draw
    auto paths = gatherEffectRibbons(pool, &trails);
    CHECK(paths.size() == 1 && paths[0].count > 20 && paths[0].count <= paths[0].points.size());
    if (paths.size() == 1) {
        const auto& first = paths[0].points[0];
        const auto& last = paths[0].points[paths[0].count - 1];
        CHECK(std::abs(first.position.x - 8.9f) < 1e-4f && first.width == .5f && first.color.w == 1.f);
        CHECK(first.position.x - last.position.x > 2.5f && first.position.x - last.position.x < 3.1f); // half a second at 6 m/s
        CHECK(last.width < .05f && last.color.w < .1f);
        for (std::size_t i = 1; i < paths[0].count; ++i) CHECK(paths[0].points[i].position.x < paths[0].points[i - 1].position.x);
    }
    for (int i = 0; i < 31; ++i) { // a quick quarter turn: round, not with corners
        const float angle = float(i) * 0.25f;
        CHECK(pool.move(comet, {8.9f + std::sin(angle), 1, 1 - std::cos(angle)}) && pool.advance(1.0 / 60));
        trails.advance(pool, 1.0 / 60);
    }
    paths = gatherEffectRibbons(pool, &trails);
    CHECK(paths.size() == 1);
    for (std::size_t i = 0; paths.size() == 1 && i + 1 < paths[0].count; ++i) {
        const auto& at = paths[0].points[i].position;
        CHECK(std::abs(std::sqrt((at.x - 8.9f) * (at.x - 8.9f) + (at.z - 1.f) * (at.z - 1.f)) - 1.f) < 0.01f);
    }
    for (int i = 0; i < 30; ++i) { // held for three steps each, as by a model with few pictures: no knots
        CHECK(pool.move(comet, {float(i / 3) * 0.2f, 3, 0}) && pool.advance(1.0 / 60));
        trails.advance(pool, 1.0 / 60);
    }
    paths = gatherEffectRibbons(pool, &trails);
    CHECK(paths.size() == 1);
    for (std::size_t i = 1; paths.size() == 1 && i < paths[0].count && paths[0].points[i].position.y > 2.99f && paths[0].points[i].position.x < 1.7f; ++i)
        CHECK(paths[0].points[i].position.x <= paths[0].points[i - 1].position.x);
    CHECK(pool.move(comet, {100, 1, 0}) && pool.advance(1.0 / 60)); // put elsewhere: no band across the map
    trails.advance(pool, 1.0 / 60);
    CHECK(gatherEffectRibbons(pool, &trails).empty());
    for (int i = 0; i < 60; ++i) { CHECK(pool.advance(1.0 / 60)); trails.advance(pool, 1.0 / 60); }
    CHECK(gatherEffectRibbons(pool, &trails).empty() && trails.count() == 1); // stands still
    CHECK(pool.stop(comet) && pool.advance(1.0 / 60));
    trails.advance(pool, 1.0 / 60);
    CHECK(trails.count() == 0);
}

void budgets() {
    EffectBudget plain;
    CHECK(plain.at({1000, 0, 0}) == 1.f && plain.births(7, 1.f) == 7 && plain.births(0, 1.f) == 0);
    plain.eye = fuhgl::math::Vec3{0, 0, 0};
    CHECK(plain.at({10, 0, 0}) == 1.f && std::abs(plain.at({0, 0, 500}) - EffectBudget::farShare) < 1e-5f);
    CHECK(plain.at({60, 0, 0}) < 1.f && plain.at({60, 0, 0}) > plain.at({80, 0, 0}));
    CHECK(plain.births(3, 0.1f) == 1); // a blow with three sparks never loses all of them
    plain.amount = std::numeric_limits<float>::quiet_NaN();
    CHECK(plain.at({0, 0, 0}) == 1.f);
    const auto best = effectBudget({});
    CHECK(best.amount == 1.f && best.systems == 64 && !best.steadyLight);
    const auto old = effectBudget({false, false, 3, 30, true, false});
    CHECK(old.amount == EffectBudget::fewest && old.systems == 16 && old.lights == 4 && old.steadyLight);
    CHECK(effectBudget({true, true, 0, 100, false}).systems == 0 && best.lights == 32);
    float before = 2.f;
    for (int saving = 0; saving <= 4; ++saving) { const float now = effectBudget({true, true, saving}).amount; CHECK(now < before && now > 0.f); before = now; }
}

void steadyLights() {
    EffectLayer layer;
    layer.kind = EffectLayerKind::Light;
    layer.start = 0.0; layer.end = 0.2; layer.intensity = 4.0;
    EffectLayerView view;
    view.layer = &layer; view.elapsed = 0.1; view.duration = 2.0;
    fuhgl::render::Light light;
    CHECK(effectPointLight(view, light) && !effectPointLight(view, light, true)); // a flash
    layer.end = 2.0;
    layer.intensityCurve = {{0.0, 0.0}, {0.5, 1.0}, {1.0, 0.0}};
    view.looping = true;
    float least = 1e9f, most = 0.f, leastPlain = 1e9f, mostPlain = 0.f;
    for (int i = 0; i < 40; ++i) {
        view.elapsed = 0.025 + i * 0.05;
        CHECK(effectPointLight(view, light, true));
        least = std::min(least, light.intensity), most = std::max(most, light.intensity);
        CHECK(effectPointLight(view, light));
        leastPlain = std::min(leastPlain, light.intensity), mostPlain = std::max(mostPlain, light.intensity);
    }
    CHECK(most - least < 1e-4f && std::abs(most - 2.f) < 0.05f && mostPlain - leastPlain > 3.f);
    view.looping = false; view.elapsed = 0.05;
    CHECK(effectPointLight(view, light, true) && light.intensity < 0.5f); // comes softly
}

int main() {
    movingTrails();
    budgets();
    steadyLights();
    concurrentChecks();
    budgetAndTeardownChecks();
    loopAndSnapshotChecks();
    renderBridgeChecks();
    lightCurveChecks();
    emissionCurveChecks();
    sizeOverLifeChecks();
    spawnBurstChecks();
    catalogChecks();
    meshLeaseChecks();
    spriteLeaseChecks();
    ribbonChecks();
    decalBoxChecks();
    unavailableRendererChecks();
    if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
    else std::puts("effect pool: instances, events, reuse, loop budget, catalog and graphics descriptors passed");
    return failures ? 1 : 0;
}
