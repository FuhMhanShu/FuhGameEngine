#include "mood_pass.hpp"

#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhglgraphics/render/deferred_renderer.hpp>

#include <algorithm>
#include <iostream>
#include <vector>

namespace fuhgame::host {
namespace {
constexpr const char* vertexSource = R"(#version 330 core
out vec2 vUV;
void main() {
    vec2 pos = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0 - 1.0;
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
})";

constexpr const char* fragmentSource = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uSrc;   // unit 0: picture after tone mapping
uniform sampler2D uDepth; // unit 1
uniform mat4 uInverse;
uniform vec3 uEye;
uniform vec2 uTexel;
uniform vec3 uTones;      // night, golden hour, mist
uniform float uGround;
uniform vec3 uMistColor;
uniform sampler2D uLand;  // unit 2: height of the ground
uniform vec2 uLandSize;
uniform vec2 uFog;        // strength, seconds
uniform vec3 uFogColor;
out vec4 FragColor;
float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
// Fog creeps over the land in banks: thick to the knee, gone above the head, torn open here and there.
float fogBank(vec2 p) {
    float t = uFog.y;
    float wide = noise(p * 0.065 + vec2(t * 0.035, t * 0.012));
    float curl = noise(p * 0.16 + vec2(-t * 0.05, t * 0.07) + wide * 2.5);
    return 0.08 + 2.0 * smoothstep(0.38, 0.70, wide * 0.62 + curl * 0.38);
}
float groundFog(vec3 end, vec3 dir, float far) {
    const int steps = 7;
    const float top = 3.4;
    float reach = min(min(top * 1.6 / max(-dir.y, 0.05), 45.0), far * 0.9), part = reach / float(steps), sum = 0.0;
    float at = part * hash(gl_FragCoord.xy); // no bands
    for (int i = 0; i < steps; ++i, at += part) {
        vec3 p = end - dir * at;
        vec2 uv = p.xz / uLandSize + 0.5;
        if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) continue;
        float above = p.y - texture(uLand, uv).r;
        sum += exp(-max(above, 0.0) * 0.95) * (1.0 - smoothstep(top * 0.7, top, above)) * fogBank(p.xz + above * 0.8) * part;
    }
    return 1.0 - exp(-sum * 1.0 * uFog.x);
}
void main() {
    vec3 c = texture(uSrc, vUV).rgb;
    float depth = texture(uDepth, vUV).r;
    vec4 h = uInverse * vec4(vec3(vUV, depth) * 2.0 - 1.0, 1.0);
    vec3 world = h.xyz / h.w, ray = world - uEye;
    float far = length(ray);
    bool sky = depth >= 0.99999;
    // Sharpening, limited to what the neighbours span: no bright seams. Leaves far away stay soft.
    vec3 a = texture(uSrc, vUV + vec2(uTexel.x, 0.0)).rgb, b = texture(uSrc, vUV - vec2(uTexel.x, 0.0)).rgb;
    vec3 d = texture(uSrc, vUV + vec2(0.0, uTexel.y)).rgb, e = texture(uSrc, vUV - vec2(0.0, uTexel.y)).rgb;
    vec3 low = min(c, min(min(a, b), min(d, e))), high = max(c, max(max(a, b), max(d, e)));
    float crisp = sky ? 0.0 : 0.45 * (1.0 - smoothstep(35.0, 110.0, far));
    c = clamp(c + (c * 4.0 - a - b - d - e) * 0.25 * crisp, low, high);
    // Mist: thin near the camera, denser far away and in hollows, in drifting banks.
    if (uTones.z > 0.001 && !sky) {
        float above = world.y - uGround;
        float bank = 0.55 + 0.9 * noise(world.xz * 0.021) * noise(world.xz * 0.009 + 7.0);
        float lies = exp(-max(above, 0.0) * 0.11) * bank;
        float mist = uTones.z * lies * (1.0 - exp(-max(far - 25.0, 0.0) * 0.011));
        // What shines by itself stays visible through it.
        float glow = smoothstep(0.55, 0.95, max(c.r, c.g));
        c = mix(c, uMistColor, clamp(mist, 0.0, 0.75) * (1.0 - 0.6 * glow));
    }
    if (uFog.x > 0.001 && !sky && far < 420.0) {
        float fog = groundFog(world, ray / far, far) * 0.92;
        float glow = smoothstep(0.55, 0.95, max(c.r, c.g));
        c = mix(c, uFogColor + c * 0.45, fog * (1.0 - 0.7 * glow)); // lamps light the fog around them
    }
    float lum = dot(c, vec3(0.299, 0.587, 0.114));
    // Split tones: shadows and lights drift apart, as painters do it. Warm pixels (lamps, windows) are spared at night.
    float warm = clamp((c.r - c.b) * 3.0, 0.0, 1.0);
    vec3 shade = mix(vec3(0.985, 1.0, 1.03), vec3(0.93, 0.98, 1.10), max(uTones.x * (1.0 - warm), uTones.y * 0.7));
    vec3 light = mix(vec3(1.015, 1.005, 0.985), vec3(1.07, 1.01, 0.90), max(uTones.y, uTones.x * warm * 0.7));
    c *= mix(shade, light, smoothstep(0.12, 0.65, lum));
    // A gentle S-curve and darker corners lead the eye to the middle.
    c = mix(c, c * c * (3.0 - 2.0 * c), 0.08);
    vec2 q = vUV - 0.5;
    c *= 1.0 - 0.16 * smoothstep(0.25, 0.75, dot(q, q) * 1.5);
    c += (hash(gl_FragCoord.xy) - 0.5) / 255.0; // no bands in the evening sky
    FragColor = vec4(max(c, vec3(0.0)), 1.0);
})";
} // namespace

bool MoodPass::add(fuhglgraphics::render::DeferredRenderer& renderer) {
    fuhgl::Shader vertex(fuhgl::Shader::Type::Vertex), fragment(fuhgl::Shader::Type::Fragment);
    if (!material_.create() || !vertex.compile(vertexSource) || !fragment.compile(fragmentSource)) {
        std::cerr << "Mood pass disabled: " << fragment.infoLog() << '\n';
        return false;
    }
    material_.program().attach(vertex);
    material_.program().attach(fragment);
    if (!material_.program().link()) return false;
    fuhglgraphics::render::DeferredRenderer::PostPass pass;
    pass.name = "mood";
    pass.inputs = {"@chain", "gDepth"};
    pass.output = "moodOut";
    pass.fn = [this, &renderer](fuhgl::render::RenderGraph::PassContext&) {
        renderer.drawFs(material_, [&](fuhgl::Program& p) {
            p.setUniform(p.uniformLocation("uSrc"), 0);
            p.setUniform(p.uniformLocation("uDepth"), 1);
            p.setUniform("uInverse", inverse_);
            p.setUniform("uEye", eye_);
            p.setUniform("uTexel", fuhgl::math::Vec2(1.f / float(width_), 1.f / float(height_)));
            p.setUniform("uTones", fuhgl::math::Vec3(mood.night, mood.golden, mood.mist));
            p.setUniform("uGround", mood.ground);
            p.setUniform("uMistColor", mood.mistColor);
            p.setUniform(p.uniformLocation("uLand"), 2);
            p.setUniform("uFog", fuhgl::math::Vec2(hasLand_ ? mood.fog : 0.f, mood.seconds));
            p.setUniform("uFogColor", mood.fogColor);
            p.setUniform("uLandSize", landSize_);
            if (hasLand_) land_.bind(fuhgl::gl::GL_TEXTURE0 + 2);
        });
    };
    return renderer.addPostPass(pass);
}

void MoodPass::setLand(const fuhglgraphics::procedural::GeneratedWorld& world) {
    constexpr int size = 256;
    std::vector<float> heights(std::size_t(size) * size);
    for (int z = 0; z < size; ++z)
        for (int x = 0; x < size; ++x)
            heights[std::size_t(z) * size + std::size_t(x)] = world.heightAt(((float(x) + 0.5f) / size - 0.5f) * world.sizeX, ((float(z) + 0.5f) / size - 0.5f) * world.sizeZ);
    using namespace fuhgl::gl;
    land_ = fuhgl::Texture(fuhgl::Texture::Target::Tex2D);
    land_.bind(fuhgl::gl::GL_TEXTURE0 + 2);
    land_.setImage2D(0, GL_R32F, size, size, GL_RED, GL_FLOAT, heights.data());
    land_.setParameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    land_.setParameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    land_.setParameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    land_.setParameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    landSize_ = {world.sizeX, world.sizeZ};
    hasLand_ = true;
}

void MoodPass::setView(const fuhgl::math::Mat4& viewProj, fuhgl::math::Vec3 eye, int width, int height) {
    inverse_ = viewProj.inverse();
    eye_ = eye;
    width_ = std::max(1, width);
    height_ = std::max(1, height);
}

} // namespace fuhgame::host
