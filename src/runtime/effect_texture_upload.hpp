#pragma once

#include <fuhgl/gl/loader.hpp>
#include <array>

namespace fuhgame::runtime::detail {
// Core's header intentionally exposes only a subset of the GL enums.
// These standard desktop GL / GLES 3 tokens are supported by the existing
// instanced particle context, without introducing any new GL entry points.
inline constexpr fuhgl::gl::GLenum activeTexture = 0x84E0;
inline constexpr fuhgl::gl::GLenum pixelUnpackBufferBinding = 0x88EF;
inline constexpr fuhgl::gl::GLenum unpackRowLength = 0x0CF2;
inline constexpr fuhgl::gl::GLenum unpackSkipRows = 0x0CF3;
inline constexpr fuhgl::gl::GLenum unpackSkipPixels = 0x0CF4;
// The immutable image is tightly packed RGBA8. Match Graphics' existing upload
// parameters, but do not reopen the database or inherit unrelated pixel-unpack
// state (particularly a bound PBO, which would reinterpret the CPU pointer).
class EffectTextureUploadState {
public:
    EffectTextureUploadState() {
        auto& api = fuhgl::gl::functions();
        using namespace fuhgl::gl;
        api.glGetIntegerv(activeTexture, &unit_);
        api.glGetIntegerv(GL_TEXTURE_BINDING_2D, &binding_);
        api.glGetIntegerv(pixelUnpackBufferBinding, &buffer_);
        for (std::size_t i = 0; i < names_.size(); ++i)
            api.glGetIntegerv(names_[i], &values_[i]);
        api.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        for (std::size_t i = 0; i < names_.size(); ++i)
            api.glPixelStorei(names_[i], i == 0 ? 1 : 0);
    }
    EffectTextureUploadState(const EffectTextureUploadState&) = delete;
    EffectTextureUploadState& operator=(const EffectTextureUploadState&) = delete;
    ~EffectTextureUploadState() {
        auto& api = fuhgl::gl::functions();
        using namespace fuhgl::gl;
        for (std::size_t i = 0; i < names_.size(); ++i)
            api.glPixelStorei(names_[i], values_[i]);
        api.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, buffer_);
        api.glActiveTexture(unit_);
        api.glBindTexture(GL_TEXTURE_2D, binding_);
    }
    fuhgl::gl::GLenum unit() const { return static_cast<fuhgl::gl::GLenum>(unit_); }
private:
    const std::array<fuhgl::gl::GLenum,4> names_{
        fuhgl::gl::GL_UNPACK_ALIGNMENT, unpackRowLength, unpackSkipRows, unpackSkipPixels};
    std::array<fuhgl::gl::GLint,4> values_{};
    fuhgl::gl::GLint unit_ = 0, binding_ = 0, buffer_ = 0;
};
} // namespace
