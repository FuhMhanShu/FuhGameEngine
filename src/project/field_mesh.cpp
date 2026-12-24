#include <fuhgame/project/field_mesh.hpp>

#include <fuhglgraphics/procedural/detail_materials.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

namespace fuhgame::project {
using fuhgl::math::Vec3;
using fuhgl::render::MeshData;

namespace {
constexpr std::array<const char*, 7> crops{"wheat", "rye", "plough", "stubble", "cabbage", "flax", "flowers"};

float hash(int a, int b, int seed) {
    std::uint32_t h = std::uint32_t(a) * 374761393u + std::uint32_t(b) * 668265263u + std::uint32_t(seed) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / float(0xffffff);
}

/// Colours of a crop between the rows and on top; height of the plants, distance of the rows in metres and how
/// deep the gaps between them are: corn closes over the ground (0.2), ploughed soil and cabbages do not (1).
struct Look { Vec3 low, top; float height, spacing, gap; };
Look lookOf(const std::string& crop) {
    if (crop == "wheat") return {{.52f, .39f, .17f}, {.79f, .62f, .29f}, .85f, .5f, .22f};
    if (crop == "rye") return {{.27f, .36f, .14f}, {.49f, .57f, .25f}, .7f, .5f, .22f};
    if (crop == "plough") return {{.20f, .135f, .09f}, {.33f, .235f, .16f}, .2f, .9f, 1.f};
    if (crop == "stubble") return {{.55f, .44f, .25f}, {.72f, .61f, .37f}, .14f, .6f, .8f};
    if (crop == "cabbage") return {{.26f, .19f, .12f}, {.33f, .50f, .28f}, .34f, .9f, 1.f};
    if (crop == "flax") return {{.27f, .41f, .18f}, {.42f, .54f, .44f}, .55f, .5f, .25f};
    return {{.24f, .37f, .13f}, {.38f, .52f, .20f}, .3f, 1.1f, .4f}; // flowers
}

float smooth(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }

/// Smooth noise 0..1 over a few metres: patches of thinner corn, wavy edges.
float patches(float x, float z, int seed) {
    const int i = int(std::floor(x)), k = int(std::floor(z));
    const float u = smooth(x - float(i)), v = smooth(z - float(k));
    return (hash(i, k, seed) * (1.f - u) + hash(i + 1, k, seed) * u) * (1.f - v) + (hash(i, k + 1, seed) * (1.f - u) + hash(i + 1, k + 1, seed) * u) * v;
}

class FieldBuilder {
public:
    FieldBuilder(const LevelField& field, const GroundHeight& ground, const GroundColour& colour)
        : ground_(ground), colour_(colour), x_(float(field.x)), z_(float(field.z)), half_(float(field.length) * .5f),
          bend_(std::min(3.f, float(field.length) * .045f) * (hash(field.seed, 9, 5) < .5f ? -1.f : 1.f) * (.5f + .5f * hash(field.seed, 3, 5))),
          s_(std::sin(float(field.turn) * 0.01745329f)), c_(std::cos(float(field.turn) * 0.01745329f)) {}
    /// Field coordinates (across, along) to world X/Z. Long furrows swing in a slight S, as an ox team turned.
    Vec3 place(float across, float along) const {
        const float t = along / half_;
        across += bend_ * 2.6f * t * (1.f - t * t);
        return {x_ + c_ * across + s_ * along, 0.f, z_ + c_ * along - s_ * across};
    }
    Vec3 at(float across, float along, float up) const {
        Vec3 p = place(across, along);
        p.y = ground_(p.x, p.z) + up;
        return p;
    }
    Vec3 turf(Vec3 p, Vec3 otherwise) const { return colour_ ? colour_(p.x, p.z) : otherwise; }
    Vec3 turned(Vec3 v) const { return {c_ * v.x + s_ * v.z, v.y, c_ * v.z - s_ * v.x}; }
    unsigned vertex(Vec3 p, Vec3 n, Vec3 c) {
        mesh.vertices.insert(mesh.vertices.end(), {p.x, p.y, p.z, n.x, n.y, n.z, c.x, c.y, c.z, 0.f, 0.f});
        return unsigned(mesh.vertexCount() - 1);
    }
    /// Three corners with one normal, front side towards it.
    void triangle(Vec3 a, Vec3 b, Vec3 c, Vec3 ca, Vec3 cb, Vec3 cc, Vec3 normal) {
        const Vec3 n = normalize(normal);
        if (dot(cross(b - a, c - a), n) < 0.f) { std::swap(b, c); std::swap(cb, cc); }
        const unsigned first = vertex(a, n, ca);
        vertex(b, n, cb);
        vertex(c, n, cc);
        mesh.indices.insert(mesh.indices.end(), {first, first + 1, first + 2});
    }
    MeshData mesh;

private:
    const GroundHeight& ground_;
    const GroundColour& colour_;
    float x_, z_, half_, bend_, s_, c_;
};

/// What stands out of a crop: sheaves in the stubble, flowers in corn and meadow.
void dressing(FieldBuilder& to, const std::string& crop, float left, float right, float half, float detail, int seed) {
    const Look look = lookOf(crop);
    const float width = right - left;
    if (crop == "stubble") // sheaves set up to dry, in loose rows
        for (float v = -half + 5.f; v < half - 4.f; v += 7.f)
            for (float u = left + 2.5f; u < right - 2.f; u += 6.f) {
                const int a0 = int(u * 7.f), b0 = int(v * 7.f);
                if (hash(a0, b0, seed) < .25f) continue;
                const float x = u + 1.6f * (hash(a0, b0, seed + 1) - .5f), z = v + 2.f * (hash(a0, b0, seed + 2) - .5f), h = 1.15f + .3f * hash(a0, b0, seed + 3);
                const Vec3 top = to.at(x, z, h), foot{.56f, .43f, .20f}, tip{.86f, .72f, .40f};
                for (int k = 0; k < 6; ++k) {
                    const float a = 1.0471976f * float(k), b = a + 1.0471976f;
                    to.triangle(to.at(x + .55f * std::cos(a), z + .55f * std::sin(a), .05f), to.at(x + .55f * std::cos(b), z + .55f * std::sin(b), .05f), top,
                                foot, foot, tip, to.turned({std::cos(a + .52f), .5f, std::sin(a + .52f)}));
                }
            }
    if (crop == "flowers" || crop == "wheat" || crop == "rye") { // a meadow in bloom; poppies and cornflowers in the corn
        const Vec3 petals[]{{.86f, .18f, .12f}, {.93f, .91f, .84f}, {.93f, .77f, .22f}, {.40f, .46f, .82f}};
        const bool meadow = crop == "flowers";
        const int count = int(width * 2.f * half * (meadow ? 1.1f : .12f) * std::max(.25f, detail));
        for (int i = 0; i < count; ++i) {
            const float u = left + 1.2f + (width - 2.4f) * hash(i, 1, seed), v = (half - 3.f) * (2.f * hash(i, 2, seed) - 1.f);
            const float grow = patches(u * .3f, v * .22f, seed + 4);
            if (grow < .42f) continue; // they stand in drifts
            const float size = (.06f + .05f * hash(i, 3, seed)) / std::sqrt(std::max(.25f, detail));
            const float h = look.height + .1f + .12f * hash(i, 4, seed);
            const Vec3 colour = petals[meadow ? int(patches(u * .12f, v * .1f, seed + 6) * 2.6f + 1.4f * hash(i, 5, seed)) % 4 : hash(i, 5, seed) < .7f ? 0 : 3];
            const Vec3 a = to.at(u - size, v - size, h), b = to.at(u + size, v - size, h), c = to.at(u + size, v + size, h + .04f), d = to.at(u - size, v + size, h + .04f);
            to.triangle(a, b, c, colour, colour, colour, {0.f, 1.f, 0.f});
            to.triangle(a, c, d, colour, colour, colour, {0.f, 1.f, 0.f});
        }
    }
}

/// One crop from `left` to `right`: a closed surface that waves with its rows. With less `detail` the rows
/// get wider and flatter, so from afar only the colour and a soft edge remain.
void strip(FieldBuilder& to, const std::string& crop, float left, float right, float half, float detail, int seed) {
    const Look look = lookOf(crop);
    const float width = right - left, spacing = look.spacing / detail;
    const int rows = std::max(2, int(width / spacing)), columns = rows * 2 + 1;
    const int parts = std::max(2, int(std::ceil(2.f * half / (1.6f / std::max(.3f, detail)))));
    const Vec3 middle = look.low * (.35f * look.gap + .1f) + look.top * (.9f - .35f * look.gap);
    // Ends and sides are not cut with a ruler.
    const auto reach = [&](int k) { return half - 2.6f * patches(float(k) * .35f * width / float(columns), 3.5f, seed); };
    const auto edge = [&](int i, bool far) { return 1.1f * patches(float(i) * .4f, far ? 9.5f : 1.5f, seed + 1); };
    const auto point = [&](int i, int k, Vec3& colour) {
        const float along = (2.f * float(i) / float(parts) - 1.f) * reach(k), share = float(k) / float(columns - 1);
        const float u = left + edge(i, false) + (width - edge(i, false) - edge(i, true)) * share;
        // 0 at the rim, 1 inside; the plants rise and the colour comes within about a metre.
        const float rim = std::min({float(i), float(parts - i), 2.f}) / 2.f, flank = std::min(1.f, std::min(share, 1.f - share) * width / 1.1f);
        const float inside = smooth(std::min(rim, flank));
        const float thin = patches(u * .16f, along * .11f, seed + 2), fine = hash(i, k, seed + 3);
        const bool crest = k % 2 == 1;
        const float wave = 1.f - look.gap * (crest ? 0.f : 1.f) * std::sqrt(detail) - look.gap * .4f * (1.f - std::sqrt(detail));
        const float height = look.height * inside * std::max(.12f, wave) * (.78f + .28f * thin + .1f * (fine - .5f));
        const Vec3 p = to.at(u, along, .05f + .04f * inside + height);
        Vec3 paint = (crest ? look.top : look.low) * detail + middle * (1.f - detail);
        paint = paint * (.84f + .22f * thin + .1f * (fine - .5f));
        const float cover = smooth(inside * 1.4f - .15f + .5f * (fine - .5f) * (1.f - inside));
        colour = to.turf(p, look.low) * (1.f - cover) + paint * cover;
        return p;
    };
    std::vector<Vec3> points(std::size_t(columns) * std::size_t(parts + 1)), colours(points.size());
    const auto index = [&](int i, int k) { return std::size_t(i) * std::size_t(columns) + std::size_t(k); };
    for (int i = 0; i <= parts; ++i)
        for (int k = 0; k < columns; ++k) points[index(i, k)] = point(i, k, colours[index(i, k)]);
    const unsigned first = unsigned(to.mesh.vertexCount());
    for (int i = 0; i <= parts; ++i)
        for (int k = 0; k < columns; ++k) {
            const Vec3 a = points[index(std::min(i + 1, parts), k)] - points[index(std::max(i - 1, 0), k)];
            const Vec3 b = points[index(i, std::min(k + 1, columns - 1))] - points[index(i, std::max(k - 1, 0))];
            Vec3 n = cross(a, b);
            if (n.y < 0.f) n = n * -1.f;
            n = normalize(normalize(n) + Vec3{0.f, .9f, 0.f}); // soft: leaves let light through
            to.vertex(points[index(i, k)], n, colours[index(i, k)]);
        }
    for (int i = 0; i < parts; ++i)
        for (int k = 0; k < columns - 1; ++k) {
            const unsigned a = first + unsigned(index(i, k)), b = a + 1, c = a + unsigned(columns), d = c + 1;
            const Vec3 up = cross(points[index(i, k + 1)] - points[index(i, k)], points[index(i + 1, k)] - points[index(i, k)]);
            if (up.y >= 0.f) to.mesh.indices.insert(to.mesh.indices.end(), {a, b, c, b, d, c});
            else to.mesh.indices.insert(to.mesh.indices.end(), {a, c, b, b, c, d});
        }
    dressing(to, crop, left, right, half, detail, seed);
}

/// The same crop for a texture with rows: a flat bed that rises at the rim, few triangles.
void reliefStrip(FieldBuilder& to, const std::string& crop, float left, float right, float half, float detail, int seed) {
    const Look look = lookOf(crop);
    const float width = right - left;
    // Lines across and along: close together at the rim, wide apart inside, near enough to follow the ground.
    const auto lines = [&](float span, float step, float rim) {
        std::vector<float> at{0.f, rim * .45f, rim};
        const int inner = std::max(1, int(std::ceil((span - 2.f * rim) / step)));
        for (int i = 1; i < inner; ++i) at.push_back(rim + (span - 2.f * rim) * float(i) / float(inner));
        at.insert(at.end(), {span - rim, span - rim * .45f, span});
        return at;
    };
    const float step = 3.4f / std::max(.2f, detail);
    const auto across = lines(width, step, std::min(1.2f, width * .2f)), along = lines(2.f * half, step * 1.3f, std::min(1.8f, half * .3f));
    const int columns = int(across.size()), parts = int(along.size());
    const Vec3 paint0 = look.low * (.5f * look.gap) + look.top * (1.f - .5f * look.gap);
    const float height = look.height * (1.f - .35f * look.gap);
    const auto rimOf = [](int i, int n) { return std::min({float(i), float(n - 1 - i), 2.f}) * .5f; };
    std::vector<Vec3> points, colours;
    std::vector<std::array<float, 2>> uvs;
    for (int i = 0; i < parts; ++i)
        for (int k = 0; k < columns; ++k) {
            // Ends and sides are not cut with a ruler.
            const float cut = 1.6f * patches(across[std::size_t(k)] * .33f, i * 2 < parts ? 3.5f : 8.5f, seed), side = .9f * patches(along[std::size_t(i)] * .25f, k * 2 < columns ? 1.5f : 9.5f, seed + 1);
            const float shareI = 1.f - 2.f * along[std::size_t(i)] / (2.f * half), shareK = 1.f - 2.f * across[std::size_t(k)] / width;
            const float v = along[std::size_t(i)] - half + cut * shareI, u = left + across[std::size_t(k)] + side * shareK;
            const float inside = smooth(std::min(rimOf(i, parts), rimOf(k, columns)));
            const float thin = patches(u * .16f, v * .11f, seed + 2);
            const Vec3 p = to.at(u, v, .03f + .05f * inside + height * inside * (.82f + .25f * thin));
            const Vec3 paint = paint0 * (.84f + .26f * thin + .08f * (hash(i, k, seed + 3) - .5f));
            points.push_back(p);
            colours.push_back(to.turf(p, look.low) * (1.f - inside) + paint * inside);
            uvs.push_back({u / (look.spacing * 4.f), v / 2.4f});
        }
    const auto index = [&](int i, int k) { return std::size_t(i) * std::size_t(columns) + std::size_t(k); };
    const unsigned first = unsigned(to.mesh.vertexCount());
    for (int i = 0; i < parts; ++i)
        for (int k = 0; k < columns; ++k) {
            const Vec3 a = points[index(std::min(i + 1, parts - 1), k)] - points[index(std::max(i - 1, 0), k)];
            const Vec3 b = points[index(i, std::min(k + 1, columns - 1))] - points[index(i, std::max(k - 1, 0))];
            Vec3 n = cross(a, b);
            if (n.y < 0.f) n = n * -1.f;
            to.vertex(points[index(i, k)], normalize(normalize(n) + Vec3{0.f, .9f, 0.f}), colours[index(i, k)]);
            to.mesh.vertices[to.mesh.vertices.size() - 2] = uvs[index(i, k)][0];
            to.mesh.vertices[to.mesh.vertices.size() - 1] = uvs[index(i, k)][1];
        }
    for (int i = 0; i + 1 < parts; ++i)
        for (int k = 0; k + 1 < columns; ++k) {
            const unsigned a = first + unsigned(index(i, k)), b = a + 1, c = a + unsigned(columns), d = c + 1;
            const Vec3 up = cross(points[index(i, k + 1)] - points[index(i, k)], points[index(i + 1, k)] - points[index(i, k)]);
            if (up.y >= 0.f) to.mesh.indices.insert(to.mesh.indices.end(), {a, b, c, b, d, c});
            else to.mesh.indices.insert(to.mesh.indices.end(), {a, c, b, b, c, d});
        }
    dressing(to, crop, left, right, half, detail * .5f, seed);
}
} // namespace

bool validCrop(const std::string& crop) {
    return crop == "strips" || std::find(crops.begin(), crops.end(), crop) != crops.end();
}

namespace {
using Strip = void (*)(FieldBuilder&, const std::string&, float, float, float, float, int);
MeshData layOut(const LevelField& field, const GroundHeight& ground, float detail, const GroundColour& colour, Strip strip) {
    FieldBuilder to(field, ground, colour);
    detail = std::clamp(detail, .1f, 1.f);
    const float width = float(field.width), half = float(field.length) * .5f;
    if (field.crop != "strips") {
        strip(to, field.crop, -.5f * width, .5f * width, half, detail, field.seed);
        return std::move(to.mesh);
    }
    int last = -1, number = 0;
    for (float left = -.5f * width; left < .5f * width - 4.f; ++number) { // narrow strips, a grassy balk between them
        const float right = std::min(.5f * width, left + 7.f + 8.f * hash(number, 0, field.seed));
        constexpr int often[]{0, 0, 1, 1, 2, 3, 0, 4, 1, 5, 2, 6}; // mostly corn, seldom flax or flowers
        int kind = often[std::size_t(hash(number, 1, field.seed) * 11.99f)];
        if (kind == last) kind = (kind + 1) % 4;
        last = kind;
        strip(to, crops[std::size_t(kind)], left, right - .5f, half - 5.f * hash(number, 2, field.seed), detail, field.seed * 31 + number);
        left = right;
    }
    return std::move(to.mesh);
}
} // namespace

MeshData buildFieldMesh(const LevelField& field, const GroundHeight& ground, float detail, const GroundColour& colour) {
    return layOut(field, ground, detail, colour, strip);
}
MeshData buildReliefField(const LevelField& field, const GroundHeight& ground, float detail, const GroundColour& colour) {
    return layOut(field, ground, detail, colour, reliefStrip);
}

namespace {
/// Rounded line (Chaikin) with points about `step` apart.
std::vector<Vec3> smoothLine(const LevelPath& path, float step) {
    std::vector<Vec3> line;
    for (const auto& p : path.points) line.push_back({float(p[0]), 0.f, float(p[1])});
    for (int round = 0; round < 3 && line.size() > 2 && line.size() < 2000; ++round) {
        std::vector<Vec3> next{line.front()};
        for (std::size_t i = 0; i + 1 < line.size(); ++i) {
            next.push_back(line[i] * .75f + line[i + 1] * .25f);
            next.push_back(line[i] * .25f + line[i + 1] * .75f);
        }
        next.push_back(line.back());
        line = std::move(next);
    }
    std::vector<Vec3> even{line.front()};
    float left = step;
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const Vec3 way = line[i + 1] - line[i];
        const float metres = length(way);
        float at = left;
        for (; at < metres; at += step) even.push_back(line[i] + way * (at / metres));
        left = at - metres;
    }
    if (length(line.back() - even.back()) > step * .3f) even.push_back(line.back());
    return even;
}
} // namespace

MeshData buildPathMesh(const LevelPath& path, const GroundHeight& ground, const GroundColour& colour) {
    MeshData mesh;
    if (path.points.size() < 2) return mesh;
    const auto line = smoothLine(path, 1.f);
    if (line.size() < 2) return mesh;
    // Across the track: verge, rut, crown of grass, rut, verge.
    constexpr float across[]{-.62f, -.46f, -.32f, -.2f, 0.f, .2f, .32f, .46f, .62f}, cover[]{0.f, .75f, 1.f, .8f, .35f, .8f, 1.f, .75f, 0.f};
    constexpr float up[]{.02f, .07f, .035f, .08f, .11f, .08f, .035f, .07f, .02f};
    constexpr int columns = 9;
    const Vec3 dust{.43f, .36f, .26f}, rut{.31f, .25f, .18f};
    float along = 0.f, total = 0.f;
    for (std::size_t i = 1; i < line.size(); ++i) total += length(line[i] - line[i - 1]);
    for (std::size_t i = 0; i < line.size(); ++i) {
        const Vec3 way = normalize(line[std::min(i + 1, line.size() - 1)] - line[i > 0 ? i - 1 : 0]), side{-way.z, 0.f, way.x};
        if (i > 0) along += length(line[i] - line[i - 1]);
        // Carts never drive dead straight; both ends run out into the grass.
        const float ends = std::min(along, total - along), sway = std::clamp(ends / 8.f, 0.f, 1.f) * .5f * (std::sin(along * .23f + line[0].x) + .6f * std::sin(along * .11f + line[0].z));
        const float fade = std::clamp((ends + .3f) / 2.5f, 0.f, 1.f);
        for (int k = 0; k < columns; ++k) {
            const float wobble = 1.f + .22f * (patches(along * .3f, float(k < 4 ? 0 : k > 4 ? 7 : 3), 11) - .5f);
            Vec3 p = line[i] + side * (across[k] * float(path.width) * wobble + sway);
            p.y = ground(p.x, p.z) + up[k];
            const float fine = hash(int(i), k, 17), patch = patches(along * .15f, float(k) * .4f, 23);
            const float share = std::clamp(fade * cover[k] * (.45f + .8f * patch + .25f * (fine - .5f)), 0.f, 1.f);
            const Vec3 turf = colour ? colour(p.x, p.z) : Vec3{.26f, .36f, .14f};
            const Vec3 earth = (k == 2 || k == 6 ? rut : dust) * (.78f + .34f * fine);
            const Vec3 c = turf * (1.f - share) + earth * share;
            mesh.vertices.insert(mesh.vertices.end(), {p.x, p.y, p.z, 0.f, 1.f, 0.f, c.x, c.y, c.z, 0.f, 0.f});
        }
        if (i == 0) continue;
        const unsigned b = unsigned(i) * columns, a = b - columns;
        for (unsigned k = 0; k + 1 < unsigned(columns); ++k) mesh.indices.insert(mesh.indices.end(), {a + k, a + k + 1, b + k, a + k + 1, b + k + 1, b + k});
    }
    // Front side up.
    const auto at = [&](unsigned v) { const float* p = &mesh.vertices[std::size_t(v) * MeshData::kFloatsPerVertex]; return Vec3{p[0], p[1], p[2]}; };
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3)
        if (cross(at(mesh.indices[t + 1]) - at(mesh.indices[t]), at(mesh.indices[t + 2]) - at(mesh.indices[t])).y < 0.f) std::swap(mesh.indices[t + 1], mesh.indices[t + 2]);
    return mesh;
}

MeshData buildReliefPath(const LevelPath& path, const GroundHeight& ground, const GroundColour& colour) {
    MeshData mesh;
    if (path.points.size() < 2) return mesh;
    const auto line = smoothLine(path, 1.8f);
    if (line.size() < 2) return mesh;
    constexpr int columns = 7;
    constexpr float across[columns] = {-.5f, -.44f, -.2f, 0.f, .2f, .44f, .5f};
    const float gain = fuhglgraphics::procedural::kTrackGain, start = hash(int(line[0].x), int(line[0].z), 5);
    float along = 0.f, total = 0.f;
    for (std::size_t i = 1; i < line.size(); ++i) total += length(line[i] - line[i - 1]);
    for (std::size_t i = 0; i < line.size(); ++i) {
        const Vec3 way = normalize(line[std::min(i + 1, line.size() - 1)] - line[i > 0 ? i - 1 : 0]), side{-way.z, 0.f, way.x};
        if (i > 0) along += length(line[i] - line[i - 1]);
        // Both ends run out into the grass: narrower and into the ground.
        const float ends = std::min(along, total - along), full = smooth(ends / 3.f);
        const float sway = std::clamp(ends / 8.f, 0.f, 1.f) * .5f * (std::sin(along * .23f + line[0].x) + .6f * std::sin(along * .11f + line[0].z));
        const float width = float(path.width) * 1.3f * (.45f + .55f * full) * (.94f + .16f * patches(along * .2f, 3.f, 11));
        for (int k = 0; k < columns; ++k) {
            const float share = across[k];
            Vec3 p = line[i] + side * (share * width + sway);
            p.y = ground(p.x, p.z) + (k == 0 || k == columns - 1 ? .015f : .06f) - .05f * (1.f - full);
            // The texture turns green ground into earth; on grey or brown ground the same factors give pink. There the
            // middle starts from grass of the same brightness, and only the edges take the colour around.
            const Vec3 grass{.26f, .36f, .14f};
            Vec3 c = colour ? colour(p.x, p.z) : grass;
            if (k > 0 && k < columns - 1) {
                const auto light = [](const Vec3& v) { return .3f * v.x + .6f * v.y + .1f * v.z; };
                const float bare = smooth((c.x / std::max(c.y, .001f) - .78f) / .17f);
                c = c + (grass * (.85f * light(c) / light(grass)) - c) * bare * (k == columns / 2 ? .5f : 1.f); // some green in the crown
            }
            c = c * gain;
            mesh.vertices.insert(mesh.vertices.end(), {p.x, p.y, p.z, 0.f, 1.f, 0.f, c.x, c.y, c.z, share + .5f, along / 4.f + start});
        }
        if (i == 0) continue;
        const unsigned b = unsigned(i) * columns, a = b - columns;
        for (unsigned k = 0; k + 1 < unsigned(columns); ++k) mesh.indices.insert(mesh.indices.end(), {a + k, a + k + 1, b + k, a + k + 1, b + k + 1, b + k});
    }
    const auto at = [&](unsigned v) { const float* p = &mesh.vertices[std::size_t(v) * MeshData::kFloatsPerVertex]; return Vec3{p[0], p[1], p[2]}; };
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) // front side up
        if (cross(at(mesh.indices[t + 1]) - at(mesh.indices[t]), at(mesh.indices[t + 2]) - at(mesh.indices[t])).y < 0.f) std::swap(mesh.indices[t + 1], mesh.indices[t + 2]);
    return mesh;
}

std::vector<Vec3> fieldPoints(const LevelField& field, float spacing) {
    std::vector<Vec3> points;
    const GroundHeight flat = [](float, float) { return 0.f; };
    const GroundColour none;
    const FieldBuilder to(field, flat, none);
    const int across = std::max(1, int(std::ceil(field.width / spacing))), along = std::max(1, int(std::ceil(field.length / spacing)));
    for (int i = 0; i <= across; ++i)
        for (int k = 0; k <= along; ++k)
            points.push_back(to.at(float(field.width) * (float(i) / float(across) - .5f), float(field.length) * (float(k) / float(along) - .5f), 0.f));
    return points;
}

std::vector<Vec3> farmedPlaces(const LevelLandscape& landscape) {
    std::vector<Vec3> places;
    for (const auto& field : landscape.fields) {
        const auto points = fieldPoints(field, 6.f);
        places.insert(places.end(), points.begin(), points.end());
    }
    for (const auto& path : landscape.paths) {
        const auto points = smoothLine(path, 4.f);
        places.insert(places.end(), points.begin(), points.end());
    }
    for (const auto& item : landscape.scenery) // room for a house, not only for its middle
        for (const auto& [x, z] : {std::pair{0.f, 0.f}, {4.5f, 4.5f}, {-4.5f, 4.5f}, {4.5f, -4.5f}, {-4.5f, -4.5f}}) places.push_back({float(item.x) + x, 0.f, float(item.z) + z});
    return places;
}

} // namespace fuhgame::project
