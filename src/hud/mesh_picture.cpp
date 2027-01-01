#include <fuhgame/hud/mesh_picture.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace fuhgame::hud {
using fuhgl::math::Vec3;

HudPicture meshPicture(const fuhgl::render::MeshData& mesh, std::string name, int size, const HudShot& shot) {
    constexpr int samples = 3; // per side of a pixel
    constexpr Vec3 inkColour{0.11f, 0.08f, 0.09f};
    size = std::clamp(size, 8, 128);
    const int fine = size * samples;
    HudPicture out{std::move(name), size, std::vector<unsigned char>(std::size_t(size * size) * 4, 0), 0};
    const std::size_t count = mesh.vertexCount(), corners = mesh.indices.empty() ? count : mesh.indices.size();
    if (count < 3 || corners < 3 || fuhgl::math::length(shot.from) < 1e-5f) return out;
    for (const unsigned index : mesh.indices) if (index >= count) return out;

    // The camera: forward into the picture, right and down in it.
    const Vec3 back = normalize(shot.from), up0 = std::abs(back.y) > 0.99f ? Vec3{0.f, 0.f, -1.f} : Vec3{0.f, 1.f, 0.f};
    const Vec3 side = normalize(cross(up0, back)), above = cross(back, side);
    const float turn = shot.roll * 0.017453293f, c = std::cos(turn), s = std::sin(turn);
    const Vec3 right = side * c + above * s, up = above * c - side * s;
    struct Corner { float x, y, z; Vec3 normal, colour; };
    std::vector<Corner> all(count);
    float lowX = 1e30f, lowY = 1e30f, highX = -1e30f, highY = -1e30f;
    for (std::size_t i = 0; i < count; ++i) {
        const float* v = &mesh.vertices[i * fuhgl::render::MeshData::kFloatsPerVertex];
        for (int k = 0; k < 9; ++k) if (!std::isfinite(v[k])) return out;
        const Vec3 at{v[0], v[1], v[2]};
        all[i] = {dot(at, right), -dot(at, up), dot(at, back), {v[3], v[4], v[5]}, {v[6] * shot.tint.x, v[7] * shot.tint.y, v[8] * shot.tint.z}};
        lowX = std::min(lowX, all[i].x), highX = std::max(highX, all[i].x), lowY = std::min(lowY, all[i].y), highY = std::max(highY, all[i].y);
    }
    const float wide = std::max({highX - lowX, highY - lowY, 1e-6f}), room = float(fine) * (1.f - 2.f * std::clamp(shot.margin + std::max(0.f, shot.ink), 0.f, 0.45f)), scale = room / wide;
    for (auto& one : all) one.x = (one.x - (lowX + highX) * 0.5f) * scale + float(fine) * 0.5f, one.y = (one.y - (lowY + highY) * 0.5f) * scale + float(fine) * 0.5f, one.z *= scale;

    std::vector<float> depth(std::size_t(fine * fine), -std::numeric_limits<float>::max());
    std::vector<Vec3> colour(std::size_t(fine * fine));
    std::vector<unsigned char> covered(std::size_t(fine * fine), 0);
    const Vec3 light = normalize(up * 0.75f - right * 0.55f + back * 0.65f), half = normalize(light + back);
    for (std::size_t t = 0; t + 2 < corners; t += 3) {
        const auto index = [&](std::size_t k) { return mesh.indices.empty() ? t + k : std::size_t(mesh.indices[t + k]); };
        const Corner &a = all[index(0)], &b = all[index(1)], &d = all[index(2)];
        const float area = (b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x);
        if (std::abs(area) < 1e-6f) continue;
        const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, d.x})))), x1 = std::min(fine - 1, int(std::ceil(std::max({a.x, b.x, d.x}))));
        const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, d.y})))), y1 = std::min(fine - 1, int(std::ceil(std::max({a.y, b.y, d.y}))));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float px = float(x) + 0.5f, py = float(y) + 0.5f;
                const float u = ((px - a.x) * (d.y - a.y) - (py - a.y) * (d.x - a.x)) / area, v = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) / area, w = 1.f - u - v;
                if (u < -1e-4f || v < -1e-4f || w < -1e-4f) continue;
                const float z = a.z * w + b.z * u + d.z * v;
                const std::size_t at = std::size_t(y * fine + x);
                if (z <= depth[at]) continue;
                depth[at] = z;
                covered[at] = 1;
                Vec3 normal = a.normal * w + b.normal * u + d.normal * v;
                const float long_ = length(normal);
                normal = long_ > 1e-5f ? normal * (1.f / long_) : back;
                if (dot(normal, back) < 0.f) normal = normal * -1.f; // thin things show both sides
                const Vec3 base = a.colour * w + b.colour * u + d.colour * v;
                const float lit = 0.46f + 0.72f * std::max(0.f, dot(normal, light)) + 0.10f * std::max(0.f, normal.y);
                const float most = std::max({base.x, base.y, base.z, 1e-3f}), grey = 1.f - (most - std::min({base.x, base.y, base.z})) / most;
                const float shine = shot.shine * grey * grey * most * std::pow(std::max(0.f, dot(normal, half)), 24.f);
                colour[at] = base * lit + Vec3{shine, shine, shine};
            }
    }
    // Ink: around the whole and, finer, where one part stands before another.
    const int reach = int(std::lround(std::max(0.f, shot.ink) * float(fine)));
    std::vector<unsigned char> ink(covered.size(), 0);
    if (reach > 0) {
        for (int y = 0; y < fine; ++y)
            for (int x = 0; x < fine; ++x) {
                const std::size_t at = std::size_t(y * fine + x);
                if (!covered[at]) continue;
                bool edge = false;
                for (const auto& [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= fine || ny >= fine) continue;
                    const std::size_t other = std::size_t(ny * fine + nx);
                    if (!covered[other]) edge = true;
                    else if (depth[other] - depth[at] > float(fine) * 0.045f) ink[at] = 1;
                }
                if (!edge) continue; // only the rim draws its disc of ink
                for (int dy = -reach; dy <= reach; ++dy)
                    for (int dx = -reach; dx <= reach; ++dx) {
                        const int nx = x + dx, ny = y + dy;
                        if (dx * dx + dy * dy > reach * reach || nx < 0 || ny < 0 || nx >= fine || ny >= fine) continue;
                        if (const std::size_t other = std::size_t(ny * fine + nx); !covered[other]) ink[other] = 1;
                    }
            }
    }
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            Vec3 sum{};
            int hit = 0;
            for (int sy = 0; sy < samples; ++sy)
                for (int sx = 0; sx < samples; ++sx) {
                    const std::size_t at = std::size_t((y * samples + sy) * fine + x * samples + sx);
                    if (!covered[at] && !ink[at]) continue;
                    sum = sum + (ink[at] ? inkColour : colour[at]);
                    ++hit;
                }
            unsigned char* to = &out.rgba[std::size_t(y * size + x) * 4];
            const Vec3 mean = hit ? sum * (1.f / float(hit)) : inkColour; // ink where nothing is: filtering leaves no light seam
            to[0] = static_cast<unsigned char>(std::clamp(mean.x, 0.f, 1.f) * 255.f + 0.5f);
            to[1] = static_cast<unsigned char>(std::clamp(mean.y, 0.f, 1.f) * 255.f + 0.5f);
            to[2] = static_cast<unsigned char>(std::clamp(mean.z, 0.f, 1.f) * 255.f + 0.5f);
            to[3] = static_cast<unsigned char>(float(hit) / float(samples * samples) * 255.f + 0.5f);
        }
    return out;
}

} // namespace fuhgame::hud
