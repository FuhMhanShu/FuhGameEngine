#include <fuhgame/gameplay/human_figures.hpp>
#include <fuhgame/gameplay/procedural_avatar.hpp>

#include <cmath>
#include <iostream>
#include <limits>

using namespace fuhgame::gameplay;
using fuhgl::render::MeshData;
namespace {
int errors = 0;
#define CHECK(expression) do { if (!(expression)) { std::cerr << __LINE__ << ": " #expression "\n"; ++errors; } } while (false)

void locomotionFromResolvedMovement() {
    LocomotionPose pose, replay;
    for (int tick = 0; tick < 60; ++tick) {
        CHECK(pose.advance({0.04f, 0.f, 0.f}, true, 1.f / 60.f));
        CHECK(replay.advance({0.04f, 0.f, 0.f}, true, 1.f / 60.f));
    }
    CHECK(pose.phase == replay.phase && pose.walkWeight == replay.walkWeight && pose.yaw == replay.yaw);
    CHECK(pose.walkWeight == 1.f && std::abs(pose.yaw - 1.5707963f) < 0.0001f);
    const float phase = pose.phase;
    for (int tick = 0; tick < 12; ++tick) CHECK(pose.advance({}, true, 1.f / 60.f));
    CHECK(pose.phase == phase && pose.walkWeight == 0.f);
    CHECK(pose.advance({0, 0.1f, 0.05f}, false, 1.f / 60.f));
    CHECK(pose.phase == phase && pose.walkWeight == 0.f);
    CHECK(!pose.advance({std::numeric_limits<float>::quiet_NaN(), 0, 0}, true, 1.f / 60.f));
    CHECK(pose.phase == phase);
}

void generatedSkinning() {
    ProceduralAvatar avatar;
    MeshData idle, walking, repeated;
    CHECK(!avatar.pose({}, idle));
    CHECK(avatar.generate(42, 32));
    CHECK(avatar.stature() > 1.f && avatar.stature() < 2.f);
    CHECK(avatar.pose({}, idle) && idle.vertexCount() > 100);
    LocomotionPose pose;
    for (int tick = 0; tick < 13; ++tick) CHECK(pose.advance({0, 0, 0.04f}, true, 1.f / 60.f));
    CHECK(avatar.pose(pose, walking) && avatar.pose(pose, repeated));
    CHECK(idle.indices == walking.indices && idle.vertexCount() == walking.vertexCount());
    CHECK(walking.vertices == repeated.vertices && walking.vertices != idle.vertices);
    float maxDisplacement = 0.f;
    for (std::size_t offset = 0; offset < idle.vertices.size(); offset += MeshData::kFloatsPerVertex) {
        for (std::size_t component = 0; component < 11; ++component)
            CHECK(std::isfinite(walking.vertices[offset + component]));
        for (std::size_t component = 0; component < 3; ++component)
            maxDisplacement = std::max(maxDisplacement, std::abs(walking.vertices[offset + component] - idle.vertices[offset + component]));
        // Skinning must preserve the generator's clothing colors and UVs.
        for (std::size_t component = 6; component < 11; ++component)
            CHECK(walking.vertices[offset + component] == idle.vertices[offset + component]);
    }
    CHECK(maxDisplacement > 0.01f);
    std::cout << "CPU skinning: " << walking.vertexCount() << " vertices, max motion " << maxDisplacement << '\n';
    CHECK(!avatar.generate(42, 0) && avatar.pose(pose, repeated) && repeated.vertices == walking.vertices);
}
}
void expect(bool ok, const char* what) { if (!ok) { std::cerr << "FAIL: " << what << '\n'; ++errors; } }

// NPC figures: one avatar per name, walk cycle from the distance moved.
void humanFigures() {
    using fuhgame::gameplay::HumanFigures;
    HumanFigures figures;
    expect(HumanFigures::seedOf("watch-1") == HumanFigures::seedOf("watch-1") &&
           HumanFigures::seedOf("watch-1") != HumanFigures::seedOf("watch-2"), "stable, distinct seeds");
    expect(!figures.add("bad", 0.1f) && !figures.add("bad", std::numeric_limits<float>::quiet_NaN()) && figures.count() == 0,
           "bad heights refused");
    expect(figures.add("watch-1", 1.8f) && figures.add("tall", 2.4f) && figures.count() == 2, "two figures");
    expect(figures.scale(1) > figures.scale(0), "taller figure scales up");
    fuhgl::render::MeshData rest, walking;
    expect(figures.pose(0, rest) && rest.vertexCount() > 0, "rest pose");
    for (int tick = 0; tick < 30; ++tick) expect(figures.advance(0, {0.f, 0.f, -2.f / 60.f}, 1.f / 60.f), "advance");
    expect(figures.locomotion(0).walkWeight > 0.5f && figures.locomotion(0).phase > 0.f, "walking from motion");
    expect(figures.locomotion(1).walkWeight == 0.f, "the other figure stands");
    expect(figures.pose(0, walking) && walking.vertexCount() == rest.vertexCount() && walking.vertices != rest.vertices,
           "walking pose differs");
    figures.settle(0);
    expect(figures.locomotion(0).walkWeight == 0.f, "settle stands");
    expect(!figures.advance(5, {}, 1.f / 60.f) && !figures.pose(5, walking), "unknown index");
}

int main() { locomotionFromResolvedMovement(); generatedSkinning(); humanFigures(); return errors ? 1 : 0; }
