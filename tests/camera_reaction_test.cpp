#include <fuhgame/runtime/camera_reaction.hpp>
#include <fuhgame/runtime/effect_fires.hpp>
#include <fuhgame/runtime/effect_shake.hpp>

#include <cmath>
#include <iostream>
#include <limits>

using namespace fuhgame;
using namespace fuhgl::math;

// A GL-free source camera: projection changes must never alter this controller.
struct TestCamera final : fuhgl::Camera {
    Mat4 view() const override { return translate({2.f, 3.f, 4.f}); }
    Mat4 projection(float) const override { return {}; }
    Vec3 eye() const override { return {5.f, 6.f, 7.f}; }
    float zNear() const override { return .5f; }
    float zFar() const override { return 100.f; }
    void update(float) override { ++updates; }
    int updates = 0;
};

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* message) {
        if (!ok) { std::cerr << "FAIL " << message << '\n'; ++failures; }
    };
    const auto zero = [](Vec2 v) { return v.x == 0.f && v.y == 0.f; };
    const auto same = [](Mat4 a, Mat4 b) {
        for (int i = 0; i < 16; ++i) if (a.m[i] != b.m[i]) return false;
        return true;
    };
    runtime::CameraReaction effect, single;
    check(zero(effect.offset(1.f)), "neutral initial state");
    effect.request(.4f); effect.request(.9f); effect.request(.5f);
    single.request(.9f);
    effect.step(0.f, true); single.step(0.f, true);
    check(zero(effect.offset(1.f)), "zero at start");
    effect.step(.025f, true); single.step(.025f, true);
    const auto offset = effect.offset(1.f);
    check(!zero(offset) && offset.x == single.offset(1.f).x && offset.y == single.offset(1.f).y, "strongest, no stacking");
    check(std::abs(offset.x) <= runtime::CameraReaction::maximumOffset &&
          std::abs(offset.y) <= runtime::CameraReaction::maximumOffset &&
          std::abs(effect.offset(2.f).x * 2.f - offset.x) < 1e-6f, "bounded aspect-correct motion");

    TestCamera original;
    runtime::ReactionCamera active(original, effect, true), disabled(original, effect, false);
    check(same(active.view(), original.view()) && active.eye().x == original.eye().x &&
          active.zNear() == original.zNear() && active.zFar() == original.zFar(), "view and eye unchanged");
    check(!same(active.projection(1.f), original.projection(1.f)) &&
          same(disabled.projection(1.f), original.projection(1.f)), "only enabled projection changes");
    const auto projected = active.projection(1.f) * Vec4{0.f, 0.f, 0.f, 1.f};
    check(projected.x == offset.x && projected.y == offset.y && projected.z == 0.f && projected.w == 1.f, "clip translation only");
    active.update(1.f);
    check(original.updates == 0, "source controller not advanced");

    effect.request(1.f); effect.step(.1f, true);
    effect.request(1.f); effect.step(.1f, true);
    check(zero(effect.offset(1.f)), "no retrigger during cooldown, no queued residue");
    effect.request(1.f); effect.step(.2f, true); effect.step(.02f, true);
    check(!zero(effect.offset(1.f)), "new kick after refractory period");
    effect.request(1.f); effect.step(0.f, false);
    effect.step(.1f, true);
    check(zero(effect.offset(1.f)), "off clears active and pending even on immediate re-enable");
    effect.request(-1.f); effect.request(std::numeric_limits<float>::infinity());
    effect.step(.02f, true);
    check(zero(effect.offset(1.f)), "invalid strength ignored");
    effect.request(100.f); effect.step(0.f, true); effect.step(.03f, true);
    check(std::abs(effect.offset(1.f).x) <= runtime::CameraReaction::maximumOffset &&
          zero(effect.offset(0.f)), "oversized impulse clamped");
    effect.step(1.f, true);
    check(zero(effect.offset(1.f)), "long frame returns to rest");
    { // A shake layer nudges once when it begins, weaker with the distance, and hands every event on.
        struct Counter final : runtime::EffectEventSink {
            int events = 0, ticks = 0;
            void onEffectLayer(runtime::EffectTransition, const runtime::EffectLayerView&) noexcept override { ++events; }
            void onEffectAdvance(const runtime::EffectPool&, double) noexcept override { ++ticks; }
        } next;
        check(runtime::EffectShake::reach(5., 10.) == 1.f && runtime::EffectShake::reach(15., 10.) == .5f &&
              runtime::EffectShake::reach(20., 10.) == 0.f && runtime::EffectShake::reach(1., 0.) == 0.f, "reach of a shake");
        runtime::CameraReaction camera;
        runtime::EffectShake shake;
        runtime::EffectPool pool;
        shake.setNext(&next); shake.setReaction(&camera);
        Vec3 viewer{5.f, 0.f, 0.f};
        shake.setViewer([&] { return viewer; });
        project::EffectDefinition recipe;
        std::string error;
        check(project::decodeEffectDefinition(R"({"formatVersion":1,"name":"Boom","duration":1,"layers":[
            {"id":"boom","kind":"shake","start":0.1,"end":0.5,"intensity":0.5,"size":10},
            {"id":"light","kind":"light","start":0,"end":1}]})", recipe, error), "shake recipe");
        check(pool.setSink(&shake) && pool.registerRecipe("boom", recipe, error), "shake sink");
        const auto nudge = [&] { // strongest sideways move of the next second
            runtime::EffectHandle handle;
            check(pool.start("boom", {0, 0, 0}, handle, error), "shake start");
            float most = 0.f;
            for (int i = 0; i < 60; ++i) {
                pool.advance(1. / 60.); camera.step(1.f / 60.f, true);
                most = std::max(most, std::abs(camera.offset(1.f).x));
                if (i == 2) check(most == 0.f, "shake waits for its window");
            }
            pool.stop(handle);
            return most;
        };
        const float near = nudge();
        viewer.x = 15.f; const float middle = nudge();
        viewer.x = 30.f; const float far = nudge();
        check(near > 0.f && near <= .5f * runtime::CameraReaction::maximumOffset && std::abs(middle - .5f * near) < 1e-6f && far == 0.f, "shake fades with the distance");
        check(next.events >= 12 && next.ticks == 180, "events go on to the next sink");
        pool.setSink(nullptr);
    }
    { // Fire and haze layers as sources of the deferred renderer, the nearest first.
        runtime::EffectPool pool;
        project::EffectDefinition recipe;
        std::string error;
        check(project::decodeEffectDefinition(R"({"formatVersion":1,"name":"Fire","duration":2,"layers":[
            {"id":"flames","kind":"fire","start":0,"end":2,"intensity":1,"size":2},
            {"id":"air","kind":"haze","start":1,"end":2,"intensity":0.5,"size":3}]})", recipe, error) &&
              pool.registerRecipe("fire", recipe, error), "fire recipe");
        runtime::EffectHandle handle;
        check(pool.start("fire", {1.f, 2.f, 3.f}, handle, error), "fire start");
        check(runtime::gatherEffectFires(pool, {}, 0.).empty(), "a fire starts from nothing");
        pool.advance(.15);
        const auto young = runtime::gatherEffectFires(pool, {}, .15);
        pool.advance(.35);
        const auto grown = runtime::gatherEffectFires(pool, {}, .5);
        check(young.size() == 1 && grown.size() == 1 && young[0].visible && young[0].height < grown[0].height && young[0].intensity < grown[0].intensity, "a fire grows");
        check(grown[0].height == 2.f && grown[0].position.x == 1.f && grown[0].position.y == 2.f && grown[0].hazeStrength > 0.f, "height and place of a fire");
        pool.advance(1.);
        const auto both = runtime::gatherEffectFires(pool, {}, 1e6);
        check(both.size() == 2 && both[0].visible && !both[1].visible && both[1].hazeStrength > 0.f && both[0].time < 600.f, "haze has no flame, time stays small");
        for (int i = 0; i < 4; ++i) check(pool.start("fire", {float(10 + i), 0.f, 0.f}, handle, error), "more fires");
        pool.advance(.4);
        const auto nearest = runtime::gatherEffectFires(pool, {13.f, 0.f, 0.f}, 1.);
        check(nearest.size() == runtime::maxEffectFires && nearest[0].position.x == 13.f && nearest[3].position.x == 10.f, "only the nearest fires");
        const auto standIn = runtime::effectFireStandIn(recipe.layers[0]);
        auto other = recipe;
        other.layers[0] = standIn;
        check(standIn.kind == project::EffectLayerKind::Particles && standIn.emitter && project::validateEffectDefinition(other, error), "the particle flame is a valid layer");
        other.layers[0] = recipe.layers[0]; other.layers[0].size = 30.; other.layers[0].intensity = 10.;
        other.layers[0] = runtime::effectFireStandIn(other.layers[0]);
        check(project::validateEffectDefinition(other, error), "also for the largest fire");
    }
    std::cout << "camera reaction: " << (failures ? "failed" : "passed") << '\n';
    return failures != 0;
}
