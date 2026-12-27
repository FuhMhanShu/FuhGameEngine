#include <fuhgame/runtime/figure_view.hpp>

#include <fuhgl/gl/loader.hpp>
#include <fuhgl/gl/program.hpp>
#include <fuhgl/gl/shader.hpp>
#include <fuhgl/gl/state.hpp>
#include <fuhgl/math.hpp>

#include <cmath>
#include <iostream>

namespace fuhgame::runtime {
namespace gl = fuhgl::gl;
using fuhgl::math::Vec3;

namespace {
const char* const vertexSource = R"glsl(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
uniform mat4 uTurn;
uniform mat4 uView;
out vec3 vNormal;
out vec3 vColor;
out vec3 vPos;
void main() {
    vec4 world = uTurn * vec4(aPos, 1.0);
    vNormal = mat3(uTurn) * aNormal;
    vColor = aColor;
    vPos = world.xyz;
    gl_Position = uView * world;
}
)glsl";
// A key light from the upper left, a cool fill, a warm edge from behind: like a figure on a stage.
const char* const fragmentSource = R"glsl(#version 330 core
in vec3 vNormal;
in vec3 vColor;
in vec3 vPos;
uniform vec3 uShine;
uniform vec3 uEye;
out vec4 frag;
void main() {
    vec3 n = normalize(vNormal), e = normalize(uEye - vPos);
    if (dot(n, e) < 0.0) n = -n;
    vec3 key = normalize(vec3(0.45, 0.75, -0.75));
    float lit = max(dot(n, key), 0.0), fill = max(dot(n, normalize(vec3(-0.8, 0.1, -0.5))), 0.0), edge = pow(1.0 - max(dot(n, e), 0.0), 3.0);
    float gloss = pow(max(dot(n, normalize(key + e)), 0.0), 40.0);
    vec3 light = mix(vec3(0.13, 0.11, 0.15), vec3(0.34, 0.36, 0.42), 0.5 + 0.5 * n.y) + vec3(1.05, 0.98, 0.86) * lit + vec3(0.18, 0.22, 0.32) * fill;
    vec3 c = vColor * light + vec3(0.12) * gloss + vec3(0.30, 0.22, 0.12) * edge * (0.3 + vColor) + uShine * (0.35 + 1.8 * edge);
    c = c / (1.0 + 0.25 * max(c.r, max(c.g, c.b)));
    frag = vec4(pow(c, vec3(1.0 / 1.45)), 1.0);
}
)glsl";
} // namespace

struct FigureView::Impl {
    fuhgl::Program program;
    bool ready = false, tried = false;
    bool create() {
        if (tried) return ready;
        tried = true;
        fuhgl::Shader vertex(fuhgl::Shader::Type::Vertex), fragment(fuhgl::Shader::Type::Fragment);
        if (!vertex.compile(vertexSource) || !fragment.compile(fragmentSource) || !program.create()) {
            std::cerr << "Cannot draw figures in the HUD: " << vertex.infoLog() << fragment.infoLog() << '\n';
            return false;
        }
        program.attach(vertex);
        program.attach(fragment);
        return ready = program.link();
    }
};

FigureView::FigureView() : impl_(std::make_unique<Impl>()) {}
FigureView::~FigureView() = default;

void FigureView::draw(const std::vector<FigurePart>& parts, const hud::HudRect& place, int height, float turn, float tall) {
    if (parts.empty() || place.w < 2.f || place.h < 2.f || !impl_->create()) return;
    const bool blend = gl::isEnabled(gl::Cap::Blend), depth = gl::isEnabled(gl::Cap::DepthTest), cull = gl::isEnabled(gl::Cap::CullFace), cut = gl::isEnabled(gl::Cap::ScissorTest);
    gl::GLint before[4] = {}, box[4] = {};
    gl::functions().glGetIntegerv(gl::GL_VIEWPORT, before);
    gl::functions().glGetIntegerv(gl::GL_SCISSOR_BOX, box);
    const int x = int(place.x), y = height - int(place.y + place.h), w = int(place.w), h = int(place.h);
    gl::viewport(x, y, w, h);
    gl::enable(gl::Cap::ScissorTest);
    gl::scissor(x, y, w, h);
    gl::enable(gl::Cap::DepthTest);
    gl::depthMask(true);
    gl::depthFunc(gl::CompareFunc::Less);
    gl::disable(gl::Cap::Blend);
    gl::disable(gl::Cap::CullFace);
    gl::clear(gl::ClearBit::Depth); // only inside the scissor
    constexpr float away = 7.f;
    const Vec3 middle{0.f, tall * .47f, 0.f}, eye{0.f, tall * .56f, -away}; // the figure looks along -Z, towards the viewer
    const auto view = fuhgl::math::perspective(2.f * std::atan(tall * .5f / away), place.w / place.h, 1.f, 20.f) * fuhgl::math::lookAt(eye, middle, {0.f, 1.f, 0.f});
    const auto& program = impl_->program;
    program.use();
    program.setUniform("uView", view);
    const auto turned = fuhgl::math::toMat4(fuhgl::math::fromAxisAngle(turn, {0.f, 1.f, 0.f}));
    program.setUniform(program.uniformLocation("uEye"), eye);
    for (const auto& part : parts) {
        if (!part.mesh) continue;
        program.setUniform(program.uniformLocation("uShine"), part.shine);
        program.setUniform("uTurn", turned * part.place);
        part.mesh->draw();
    }
    const auto put = [](gl::Cap cap, bool on) { if (on) gl::enable(cap); else gl::disable(cap); };
    put(gl::Cap::Blend, blend);
    put(gl::Cap::DepthTest, depth);
    put(gl::Cap::CullFace, cull);
    put(gl::Cap::ScissorTest, cut);
    gl::viewport(before[0], before[1], before[2], before[3]);
    gl::scissor(box[0], box[1], box[2], box[3]);
}

} // namespace fuhgame::runtime
