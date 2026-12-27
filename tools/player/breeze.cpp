#include "breeze.hpp"

#include <fuhgl/render/forward_look.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::host {
using fuhgl::math::Vec3;
using fuhgl::render::MeshData;

namespace {
constexpr std::size_t kFloats = MeshData::kFloatsPerVertex;
constexpr std::size_t mostWhirls = 2, mostPressed = 8;
} // namespace

void markSwayingPlants(fuhglgraphics::procedural::GeneratedWorld& world) {
    auto& meshes = world.vegetationPrototypes;
    std::vector<float> scale(meshes.size(), 0.f);
    std::vector<int> count(meshes.size(), 0);
    std::vector<bool> bush(meshes.size(), false);
    const auto collect = [&](const auto& plants, bool low) {
        for (const auto& plant : plants) {
            if (plant.prototype < 0 || std::size_t(plant.prototype) >= meshes.size()) continue;
            scale[std::size_t(plant.prototype)] += plant.scale;
            ++count[std::size_t(plant.prototype)];
            if (low) bush[std::size_t(plant.prototype)] = true;
        }
    };
    collect(world.trees, false);
    collect(world.bushes, true);
    for (std::size_t i = 0; i < meshes.size(); ++i) {
        if (!count[i]) continue;
        fuhgl::render::tagSway(meshes[i], bush[i] ? 0.5f : 0.10f);
        const float size = scale[i] / float(count[i]); // the mark holds metres, the shared mesh is smaller
        for (std::size_t v = 0; v < meshes[i].vertexCount(); ++v) {
            float& mark = meshes[i].vertices[v * kFloats + 9];
            mark = 4096.f + (mark - 4096.f) * size;
        }
    }
}

Breeze::Breeze(const fuhglgraphics::procedural::GeneratedWorld& world, float base, float direction, bool leaves)
    : world_(world), base_(base), direction_(direction), speed_(base), leaves_(leaves) {}

float Breeze::speedFor(float base, const Sky& sky) {
    return base * (0.85f + 0.35f * std::clamp(sky.clouds, 0.f, 1.f) + 0.8f * std::clamp(sky.rain, 0.f, 1.f)) + 7.f * std::clamp(sky.storm, 0.f, 1.f);
}

void Breeze::update(float seconds, const Sky& sky, Vec3 focus) {
    clock_ += seconds;
    // Swells and fades within half a minute, so that calm and windy moments take turns.
    const float swell = 1.f + 0.28f * std::sin(clock_ * 0.23f) + 0.17f * std::sin(clock_ * 0.091f + 1.3f);
    const float wanted = speedFor(base_, sky) * swell;
    speed_ += (wanted - speed_) * std::min(1.f, seconds * 0.6f);
    for (auto& whirl : whirls_) {
        whirl.age += seconds;
        const float way = speed_ * 0.35f * seconds;
        whirl.at.x += std::sin(direction_) * way + std::cos(clock_ * 1.1f) * 0.4f * seconds;
        whirl.at.z += std::cos(direction_) * way + std::sin(clock_ * 0.9f) * 0.4f * seconds;
        whirl.at.y = world_.heightAt(whirl.at.x, whirl.at.z);
    }
    whirls_.erase(std::remove_if(whirls_.begin(), whirls_.end(), [](const Whirl& w) { return w.age > w.life; }), whirls_.end());
    if (!leaves_ || speed_ < 1.f) return;
    wait_ -= seconds * std::clamp(speed_ / 5.f, 0.4f, 2.5f); // more often in strong wind
    if (wait_ > 0.f) return;
    wait_ = std::uniform_real_distribution<float>(9.f, 24.f)(dice_);
    if (sky.rain < 0.35f && whirls_.size() < mostWhirls) start(focus); // wet leaves stick to the ground
}

void Breeze::start(Vec3 focus) {
    // Below a tree in sight: that is where leaves lie.
    std::vector<const fuhglgraphics::procedural::PlacedMesh*> near;
    for (const auto& tree : world_.trees) {
        const float away = std::hypot(tree.position.x - focus.x, tree.position.z - focus.z);
        if (away < 38.f && tree.prototype >= 0 && std::size_t(tree.prototype) < world_.vegetationPrototypes.size()) near.push_back(&tree);
    }
    if (near.empty()) return;
    const auto& tree = *near[std::uniform_int_distribution<std::size_t>(0, near.size() - 1)(dice_)];
    const auto& mesh = world_.vegetationPrototypes[std::size_t(tree.prototype)];
    if (mesh.vertexCount() < 3) return;
    std::uniform_real_distribution<float> unit(0.f, 1.f);
    Whirl whirl;
    const float side = unit(dice_) * 6.2832f, off = 1.5f + 3.f * unit(dice_);
    whirl.at = {tree.position.x + std::cos(side) * off, 0.f, tree.position.z + std::sin(side) * off};
    whirl.at.y = world_.heightAt(whirl.at.x, whirl.at.z);
    whirl.life = 5.f + 3.f * unit(dice_);
    whirl.strength = std::clamp(0.7f + speed_ * 0.06f, 0.7f, 1.6f);
    const Vec3 autumn[] = {{0.80f, 0.46f, 0.12f}, {0.86f, 0.66f, 0.20f}, {0.62f, 0.27f, 0.11f}};
    const int count = 34 + int(22.f * whirl.strength);
    for (int i = 0; i < count; ++i) {
        const std::size_t vertex = std::uniform_int_distribution<std::size_t>(0, mesh.vertexCount() - 1)(dice_);
        const float* c = &mesh.vertices[vertex * kFloats + 6];
        const float dry = 0.35f + 0.6f * unit(dice_);
        const Vec3 own = c[1] >= c[0] ? Vec3{c[0], c[1], c[2]} : autumn[1]; // bark gives no leaves
        whirl.leaves.push_back({unit(dice_) * 6.2832f, 0.35f + 1.5f * unit(dice_), 0.5f + 2.6f * unit(dice_), unit(dice_) * 0.9f,
                                0.12f + 0.09f * unit(dice_), 3.f + 6.f * unit(dice_), own * (1.f - dry) + autumn[i % 3] * dry});
    }
    whirls_.push_back(std::move(whirl));
    ++started_;
}

void Breeze::walk(float seconds, const std::vector<Figure>& figures, Vec3 focus) {
    for (auto& trace : traces_) trace.here = false;
    std::vector<std::pair<float, const Figure*>> near;
    for (const auto& figure : figures) {
        const float away = std::hypot(figure.feet.x - focus.x, figure.feet.z - focus.z);
        if (away < 60.f) near.push_back({away, &figure});
    }
    const std::size_t shown = std::min(near.size(), mostPressed);
    std::partial_sort(near.begin(), near.begin() + std::ptrdiff_t(shown), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (std::size_t i = 0; i < shown; ++i) {
        const Figure& figure = *near[i].second;
        auto at = std::find_if(traces_.begin(), traces_.end(), [&](const Trace& t) { return t.id == figure.id; });
        if (at == traces_.end()) { traces_.push_back({figure.id, figure.feet, figure.radius, 0.f, true}); continue; }
        const float follow = std::min(1.f, seconds * 9.f); // stalks lag behind
        at->feet = at->feet + (figure.feet - at->feet) * follow;
        at->radius = figure.radius;
        at->here = true;
    }
    for (auto& trace : traces_) trace.weight = std::clamp(trace.weight + (trace.here ? 5.f : -2.2f) * seconds, 0.f, 1.f);
    traces_.erase(std::remove_if(traces_.begin(), traces_.end(), [](const Trace& t) { return !t.here && t.weight <= 0.f; }), traces_.end());
    std::stable_sort(traces_.begin(), traces_.end(), [](const Trace& a, const Trace& b) { return a.weight > b.weight; });
    pressed_.clear();
    for (std::size_t i = 0; i < std::min(traces_.size(), mostPressed); ++i)
        pressed_.push_back({traces_[i].feet.x, traces_[i].feet.y, traces_[i].feet.z, traces_[i].radius * traces_[i].weight});
}

void Breeze::addLeaves(MeshData& mesh) const {
    for (const auto& whirl : whirls_)
        for (const auto& leaf : whirl.leaves) {
            const float age = whirl.age - leaf.late, span = whirl.life - leaf.late;
            if (age <= 0.f || age >= span) continue;
            const float share = age / span, rise = std::sin(share * 3.1416f), fade = std::min({1.f, share * 8.f, (1.f - share) * 6.f});
            const float turn = leaf.turn + age * (2.6f + 1.4f * whirl.strength), radius = leaf.radius * (0.5f + 0.8f * share);
            const Vec3 at = whirl.at + Vec3{std::cos(turn) * radius, 0.06f + leaf.lift * whirl.strength * rise * (0.75f + 0.25f * std::sin(age * 2.3f + leaf.turn)), std::sin(turn) * radius};
            const float roll = age * leaf.spin, size = leaf.size * fade;
            const Vec3 a = Vec3{std::cos(turn + roll * 0.4f), std::sin(roll) * 0.7f, std::sin(turn + roll * 0.4f)} * size;
            const Vec3 b = Vec3{-std::sin(turn) * 0.6f, std::cos(roll * 0.8f) * 0.6f, std::cos(turn) * 0.6f} * size;
            const Vec3 up{0.f, 1.f, 0.f};
            const auto base = std::uint32_t(mesh.vertexCount());
            for (const Vec3& p : {at - a, at - b, at + a, at + b}) // seen from both sides
                mesh.vertices.insert(mesh.vertices.end(), {p.x, p.y, p.z, up.x, up.y, up.z, leaf.colour.x, leaf.colour.y, leaf.colour.z, 0.f, 0.f});
            mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3, base, base + 2, base + 1, base, base + 3, base + 2});
        }
}

} // namespace fuhgame::host
