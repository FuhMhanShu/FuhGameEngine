#pragma once

#include <fuhglgraphics/render/deferred_renderer.hpp>
#include <fuhgl/render/scene.hpp>
#include <fuhgl/gl/framebuffer.hpp>

#include <string>

namespace fuhgame::host {

/// The "high" picture of the player: deferred renderer with cascaded and contact
/// shadows, ambient occlusion, bloom, TAA and a physical atmosphere. No screen
/// space reflections: the level materials carry no roughness, grass would mirror.
/// Needs OpenGL 3.3; create() fails below, the caller then stays on "standard".
class HighQuality {
public:
    /// `comic`: cel colour steps and ink outlines as the last pass.
    bool create(int width, int height, bool comic, std::string& error);
    /// Renders `view` and copies the picture into `target` (null = the window).
    void render(fuhgl::render::SceneView& view, fuhgl::Framebuffer* target);

private:
    fuhglgraphics::render::DeferredRenderer renderer_;
    int width_ = 0, height_ = 0;
};

} // namespace fuhgame::host
