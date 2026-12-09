#pragma once

#include <fuhgl/render/forward_renderer.hpp>
#include <fuhgl/gl/state.hpp>
#include <algorithm>
#include <vector>

namespace hello_world {

/// A surfaceless EGL context has no window framebuffer. The one-frame test
/// renders to an owned target, then checks that terrain wrote depth values.
class TerrainProbe {
public:
    bool create(int width, int height) {
        if (!color_.create() || !depth_.create() || !target_.create()) return false;
        color_.bind();
        color_.storage(fuhgl::gl::GL_RGBA8, width, height);
        depth_.bind();
        depth_.storage(fuhgl::gl::GL_DEPTH_COMPONENT24, width, height);
        target_.bind();
        target_.attachRenderbuffer(fuhgl::Framebuffer::Attachment::Color0, color_);
        target_.attachRenderbuffer(fuhgl::Framebuffer::Attachment::Depth, depth_);
        return target_.isComplete();
    }
    void bind() const { target_.bind(); }

    bool hasVisibleTerrain(int width, int height) const {
        bind();
        std::vector<float> depths(static_cast<std::size_t>(width) * height, 1.f);
        fuhgl::gl::readPixels(0, 0, width, height, fuhgl::gl::GL_DEPTH_COMPONENT,
                              fuhgl::gl::GL_FLOAT, depths.data());
        return std::any_of(depths.begin(), depths.end(), [](float depth) {
            return depth > 0.f && depth < 1.f;
        });
    }
private:
    fuhgl::Renderbuffer color_, depth_;
    fuhgl::Framebuffer target_;
};

} // namespace hello_world
