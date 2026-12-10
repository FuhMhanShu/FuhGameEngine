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
int main() { locomotionFromResolvedMovement(); generatedSkinning(); return errors ? 1 : 0; }
