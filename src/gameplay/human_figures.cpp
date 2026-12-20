#include <fuhgame/gameplay/human_figures.hpp>

#include <cmath>

namespace fuhgame::gameplay {

unsigned HumanFigures::seedOf(const std::string& name) noexcept {
    std::uint32_t hash = 2166136261u;
    for (unsigned char c : name) { hash ^= c; hash *= 16777619u; }
    return hash;
}

bool HumanFigures::add(const std::string& name, float height, int resolution) {
    if (figures_.size() >= maxFigures || !std::isfinite(height) || height < 0.5f || height > 4.f) return false;
    auto avatar = std::make_shared<ProceduralAvatar>();
    if (!avatar->generate(seedOf(name), resolution) || !(avatar->stature() > 0.f)) return false;
    Figure figure;
    figure.scale = height / avatar->stature();
    figure.avatar = std::move(avatar);
    figures_.push_back(std::move(figure));
    return true;
}

bool HumanFigures::advance(std::size_t index, fuhgl::math::Vec3 displacement, float seconds) {
    if (index >= figures_.size()) return false;
    // Advance in the avatar's own scale so a small figure takes more steps.
    const float inverse = 1.f / figures_[index].scale;
    return figures_[index].locomotion.advance(displacement * inverse, true, seconds);
}

void HumanFigures::settle(std::size_t index) {
    if (index < figures_.size()) figures_[index].locomotion = {};
}

bool HumanFigures::pose(std::size_t index, fuhgl::render::MeshData& mesh) const {
    return index < figures_.size() && figures_[index].avatar->pose(figures_[index].locomotion, mesh);
}

} // namespace fuhgame::gameplay
