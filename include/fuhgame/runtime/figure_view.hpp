#pragma once

/// @file figure_view.hpp
/// @brief A lit 3D figure inside the HUD, e.g. the hero with all he wears in an inventory. Needs a current GL context
/// and a framebuffer with depth.

#include <fuhgame/hud/game_hud.hpp>

#include <fuhgl/render/mesh.hpp>

#include <memory>
#include <vector>

namespace fuhgame::runtime {

struct FigurePart {
    const fuhgl::render::Mesh* mesh = nullptr; ///< standard layout, looking along -Z, feet at the origin
    fuhgl::math::Vec3 shine{};                 ///< light of its own, added at the edges
    fuhgl::math::Mat4 place{};                 ///< in the figure, for what it wears
};

class FigureView {
public:
    FigureView();
    ~FigureView();
    FigureView(const FigureView&) = delete;
    FigureView& operator=(const FigureView&) = delete;
    /// Draws into `place` (pixels, top left) of a window `height` pixels high. `turn`: radians away from the viewer, `tall`: metres shown.
    void draw(const std::vector<FigurePart>& parts, const hud::HudRect& place, int height, float turn, float tall = 2.3f);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fuhgame::runtime
