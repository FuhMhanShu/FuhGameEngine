#include <fuhgame/editor/effect_preview.hpp>

#include <cmath>
#include <cstdio>
#include <limits>

using namespace fuhgame;
namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #condition); ++failures; \
} } while (0)

struct Recorder final : runtime::EffectEventSink {
    int starts = 0, stops = 0, advances = 0;
    double green = 0.0;
    runtime::EffectPosition position{};
    void onEffectLayer(runtime::EffectTransition transition, const runtime::EffectLayerView& view) noexcept override {
        if (transition == runtime::EffectTransition::Start) {
            ++starts;
            green = view.layer->color[1];
            position = view.position;
        } else ++stops;
    }
    void onEffectAdvance(const runtime::EffectPool&, double dt) noexcept override {
        ++advances;
        CHECK(dt == editor::EffectPreview::fixedStep);
    }
};
}
int main() {
    Recorder sink;
    editor::EffectPreview preview;
    std::string error;
    project::EffectDefinition recipe;
    recipe.name = "Preview";
    recipe.duration = 1.0;
    recipe.layers = {{"sparks", project::EffectLayerKind::Particles, 0.0, 1.0, {}, 1.0, 1.0, {1,0.2,0,1}}};
    CHECK(preview.setSink(&sink));
    CHECK(!preview.open() && !preview.active() && !preview.step(1) && !preview.setPaused(true));
    CHECK(preview.start(recipe, error) && preview.open() && preview.active() && !preview.paused());
    CHECK(sink.starts == 1 && sink.stops == 0 && sink.position.y == editor::EffectPreview::origin.y);
    CHECK(preview.update(editor::EffectPreview::fixedStep * 0.5) && sink.advances == 0);
    CHECK(preview.update(editor::EffectPreview::fixedStep * 0.5) && sink.advances == 1);
    CHECK(preview.update(100.0) && sink.advances <= 1 + int(editor::EffectPreview::maxFrameTicks));
    CHECK(!preview.update(-1) && !preview.update(std::numeric_limits<double>::quiet_NaN()));
    CHECK(preview.setPaused(true));
    const auto elapsed = preview.elapsed();
    const auto advances = sink.advances;
    CHECK(preview.update(1) && preview.elapsed() == elapsed && sink.advances == advances);
    CHECK(!preview.step(0) && !preview.step(601));
    CHECK(preview.step(1) && sink.advances == advances+1);
    const auto afterStep = preview.elapsed();
    CHECK(preview.refresh(recipe,error) && preview.elapsed() == afterStep && sink.starts == 1);
    auto invalid = recipe; invalid.duration = 0;
    CHECK(!preview.start(invalid,error) && preview.open() && preview.paused() && preview.elapsed() == afterStep);
    auto changed = recipe; changed.layers[0].color[1] = 1;
    CHECK(preview.refresh(changed,error) && preview.paused() && preview.elapsed() == 0);
    CHECK(sink.starts == 2 && sink.stops == 1 && sink.green == 1);
    CHECK(preview.step(120) && preview.open() && !preview.active() && preview.elapsed() == recipe.duration);
    CHECK(sink.stops == 2 && !preview.step(1));
    CHECK(preview.start(recipe,error) && !preview.paused() && preview.active() && preview.elapsed() == 0);
    CHECK(preview.pool().capacity() == 1 && preview.pool().recipeCount() == 1);
    preview.stop();
    CHECK(!preview.active() && !preview.open() && preview.elapsed() == 0 && preview.pool().recipeCount() == 0);
    preview.stop();
    CHECK(sink.starts == 3 && sink.stops == 3 && preview.setSink(nullptr));
    // Two separated phases, including a gap and a trailing idle interval.
    project::EffectDefinition phased;
    phased.name = "Phases"; phased.duration = 4;
    phased.layers = {{"sparks", project::EffectLayerKind::Particles, .25, 1, {}, 1, 1, {1,1,1,1}},
                     {"glow", project::EffectLayerKind::Light, 1.5, 2.5, {}, 1, 1, {1,1,1,1}}};
    const auto activeIds = [&]() {
        std::vector<std::string> ids;
        preview.pool().forEachActiveLayer([&](const runtime::EffectLayerView& view) { ids.push_back(view.layer->id); });
        return ids;
    };
    CHECK(preview.start(phased,error) && preview.setPaused(true) && activeIds().empty());
    CHECK(preview.step(45) && activeIds() == std::vector<std::string>{"sparks"});
    CHECK(preview.step(30) && activeIds().empty());
    CHECK(preview.step(45) && activeIds() == std::vector<std::string>{"glow"});
    CHECK(preview.step(60) && activeIds().empty() && preview.active());
    CHECK(preview.step(120) && !preview.active() && preview.elapsed() == 4);
    phased.loop = true;
    CHECK(preview.start(phased,error) && preview.setPaused(true));
    CHECK(preview.step(285) && preview.active() && activeIds() == std::vector<std::string>{"sparks"} &&
          std::abs(preview.elapsed() - .75) < .001);
    preview.stop();
    if (!failures) std::puts("Effect preview: fixed ticks, pause, edit replay, expiry, bounds, phases/loop and sink cleanup passed");
    return failures ? 1 : 0;
}
