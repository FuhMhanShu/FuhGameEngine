// Things worn at the sockets of figures: found by name, scaled to the body part, moved with the bone.
#include <fuhgame/project/model_sockets.hpp>
#include <fuhgame/runtime/hero.hpp>
#include <fuhgame/runtime/module_scene.hpp>
#include <fuhgame/runtime/wear.hpp>

#include <cmath>
#include <iostream>

using namespace fuhgame;
using fuhgl::math::Vec3;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAIL " << what << '\n'; ++failures; } };
    const auto near = [](const Vec3& a, const Vec3& b) { return length(a - b) < 1e-4f; };
    const auto move = [](const fuhgl::math::Mat4& m, const Vec3& p) { const auto q = m * fuhgl::math::Vec4{p.x, p.y, p.z, 1.f}; return Vec3{q.x, q.y, q.z}; };
    // A body with an arm that turns: the socket sits where sculpt::pose() moves the same point.
    namespace sc = fuhgl::render::sculpt;
    const std::vector<sc::Bone> bones{{-1, {0.f, 1.f, 0.f}}, {0, {.3f, 1.4f, 0.f}}};
    std::vector<sc::JointPose> poses(2);
    poses[0].rotation = fuhgl::math::fromAxisAngle(.4f, {0.f, 1.f, 0.f});
    poses[0].offset = {0.f, .1f, 0.f};
    poses[1].rotation = fuhgl::math::fromAxisAngle(-1.1f, {1.f, 0.f, 0.f});
    const project::SocketPlace hand{"hand.l", 1, {.35f, .8f, .02f}, {.1f, .1f, .1f}};
    sc::Model body;
    body.mesh.vertices = {.45f, .9f, .22f, 0.f, 1.f, 0.f, 1.f, 1.f, 1.f, 0.f, 0.f}; // a point beside the hand
    body.joints = {1, 0, 0, 0};
    body.weights = {1.f, 0.f, 0.f, 0.f};
    const auto posed = sc::pose(body, bones, poses);
    const auto sockets = project::modelSockets({hand}, bones, {std::vector<sc::JointPose>(2), poses});
    const auto piece = project::socketPiece("ring.hand.l", body.mesh, hand);
    check(sockets.size() == 1 && sockets[0].frames.size() == 2, "a place per frame");
    const float* local = piece.frames[0].vertices.data();
    const float* there = posed.vertices.data();
    check(near(move(runtime::wornPlace(sockets[0], 1, piece.fit), {local[0], local[1], local[2]}), {-there[0], there[1], -there[2]}), "follows the bone like the skin, turned to -Z");
    check(near(move(runtime::wornPlace(sockets[0], 9, piece.fit), {}), move(runtime::wornPlace(sockets[0], 1, piece.fit), {})), "the last frame stays");
    // Another figure with a hand twice as large: the same piece grows with it.
    auto giant = sockets[0];
    for (float& size : giant.size) size *= 2.f;
    const auto middle = move(runtime::wornPlace(giant, 1, piece.fit), {});
    check(std::fabs(length(move(runtime::wornPlace(giant, 1, piece.fit), {local[0], local[1], local[2]}) - middle) - 2.f * length(Vec3{local[0], local[1], local[2]})) < 1e-4f, "scaled to the body part");
    const float own[3] = {0.f, 0.f, 0.f};
    check(std::fabs(length(move(runtime::wornPlace(giant, 0, own), {.1f, 0.f, 0.f}) - move(runtime::wornPlace(giant, 0, own), {})) - .1f) < 1e-4f, "without a size it keeps its own");
    // Pieces by name.
    const std::vector<project::ModelSocket> figure{{"head", {}, {{}}}, {"arm.l", {}, {{}}}, {"arm.r", {}, {{}}}, {"tail", {}, {{}}}};
    const auto known = [](const std::string& name) { return name == "mail.arm.l" || name == "mail.arm.r" || name == "hat"; };
    const auto pieces = runtime::wornPieces({{"mail"}, {"hat", "head", {.1f, 0.f, 0.f}}, {"hat", "horn"}, {"hat"}, {""}}, figure, known);
    check(pieces.size() == 3 && pieces[0].model == "mail.arm.l" && pieces[1].socket == 2 && pieces[2].model == "hat" && pieces[2].socket == 0 && pieces[2].shine.x == .1f, "pieces where the figure has sockets");
    // The hero shows them in every clip.
    runtime::Hero hero{"home", "man"};
    hero.placed = true;
    hero.wears = {{"mail"}};
    runtime::ModelVisual visual;
    check(runtime::heroVisual(hero, visual) && visual.wears.size() == 1, "the hero wears them");
    std::cout << "wear: " << (failures ? "failed" : "passed") << '\n';
    return failures;
}
