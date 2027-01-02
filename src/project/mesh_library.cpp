#include <fuhgame/project/mesh_library.hpp>
#include <fuhgl/render/sculpt.hpp>
#include <fuhglgraphics/procedural/building_materials.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhglgraphics/io/gltf.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include "document_validation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <set>
#include <sstream>

namespace fuhgame::project {
namespace {
namespace fs = std::filesystem;
namespace io = fuhglgraphics::io;
namespace math = fuhgl::math;
using fuhgl::render::MeshData;
using namespace detail;

constexpr int floats = MeshData::kFloatsPerVertex;

math::Vec3 point(const math::Mat4& m, float x, float y, float z) {
    const auto v = m * math::Vec4{x, y, z, 1.f};
    return {v.x, v.y, v.z};
}

float linearToDisplay(float value) { return std::pow(std::clamp(value, 0.f, 1.f), 1.f / 2.2f); }

/// Nearest texel with repeat wrapping, as display colour (glTF base colours are sRGB).
bool texel(const io::GltfImage& image, float u, float v, math::Vec3& color) {
    if (!image.decoded || image.width <= 0 || image.height <= 0 ||
        image.rgba.size() < std::size_t(image.width) * std::size_t(image.height) * 4 ||
        !std::isfinite(u) || !std::isfinite(v)) return false;
    const int x = std::min(image.width - 1, int((u - std::floor(u)) * float(image.width)));
    const int y = std::min(image.height - 1, int((v - std::floor(v)) * float(image.height)));
    const auto* c = &image.rgba[(std::size_t(y) * std::size_t(image.width) + std::size_t(x)) * 4];
    color = {c[0] / 255.f, c[1] / 255.f, c[2] / 255.f};
    return true;
}

std::string settingsKey(const MeshSettings& s) {
    std::ostringstream key;
    key.precision(17);
    key << s.file << '|' << s.percent << '|' << s.scale << '|' << s.yaw << '|' << s.tint[0] << '|' << s.tint[1] << '|' << s.tint[2];
    key << '|' << s.stride << '|' << s.animation << '|' << (s.marks ? fuhglgraphics::io::writeJson(encodeModelMarks(*s.marks), 0) : std::string("-"));
    return key.str();
}

const MeshSettings* settingsOf(const Manifest& manifest, const std::string& id) {
    for (const auto& mesh : manifest.meshes) if (mesh.id == id) return &mesh;
    return nullptr;
}

math::Mat4 worldOf(const fuhglgraphics::scene::Node& node) {
    math::Mat4 world = node.localMatrix();
    for (auto* parent = node.parent(); parent; parent = parent->parent()) world = parent->localMatrix() * world;
    return world;
}
} // namespace

namespace {
/// One corner source of the figure, in the space of its node (or of the skin's bind pose).
struct RigVertex {
    math::Vec3 position, normal, color;
    float u = 0.f, v = 0.f;
    std::array<int, 4> joints{{0, 0, 0, 0}};
    std::array<float, 4> weights{{0.f, 0.f, 0.f, 0.f}};
};
/// A primitive: rigid on its node, or moved by the joints of a skin.
struct RigPart {
    int node = -1, skin = -1;
    bool flat = false; ///< no normals in the file: flat shading, recomputed per pose
    std::size_t firstVertex = 0, vertexCount = 0, firstIndex = 0, indexCount = 0;
};
struct Rig {
    std::vector<RigVertex> vertices;
    std::vector<unsigned> indices;
    std::vector<RigPart> parts;
};

/// Value of a channel at `time`. STEP holds the key; of CUBICSPLINE only the key values are used.
bool sampleChannel(const io::GltfAnimChannel& channel, float time, float* out) {
    const std::size_t width = channel.path == 1 ? 4 : 3, keys = channel.times.size();
    if (keys == 0) return false;
    const bool cubic = channel.values.size() >= keys * width * 3;
    if (!cubic && channel.values.size() < keys * width) return false;
    const auto value = [&](std::size_t key) { return &channel.values[(cubic ? key * 3 + 1 : key) * width]; };
    const auto after = std::upper_bound(channel.times.begin(), channel.times.end(), time);
    const std::size_t next = std::size_t(after - channel.times.begin());
    const std::size_t from = next == 0 ? 0 : next - 1, to = std::min(next, keys - 1);
    const float span = channel.times[to] - channel.times[from];
    float t = to != from && span > 1e-9f ? std::clamp((time - channel.times[from]) / span, 0.f, 1.f) : 0.f;
    if (channel.interpolation != 0 && !cubic) t = 0.f;
    const float *x = value(from), *y = value(to);
    float sign = 1.f;
    if (width == 4 && x[0] * y[0] + x[1] * y[1] + x[2] * y[2] + x[3] * y[3] < 0.f) sign = -1.f;
    float length = 0.f;
    for (std::size_t k = 0; k < width; ++k) { out[k] = x[k] + (sign * y[k] - x[k]) * t; length += out[k] * out[k]; }
    if (!std::isfinite(length)) return false;
    if (width == 4) {
        if (length < 1e-12f) return false;
        for (std::size_t k = 0; k < 4; ++k) out[k] /= std::sqrt(length);
    }
    return true;
}

/// World matrices of all nodes, at rest (clip null) or at a time of a clip.
std::vector<math::Mat4> nodeWorlds(const io::GltfAsset& asset, const std::vector<int>& parents, const io::GltfAnimation* clip, float time) {
    auto nodes = std::vector<math::Mat4>(asset.nodes.size());
    struct Trs { math::Vec3 translation; math::Quat rotation; math::Vec3 scale; };
    std::vector<Trs> local;
    local.reserve(nodes.size());
    for (const auto& node : asset.nodes) local.push_back({node.translation, node.rotation, node.scale});
    if (clip)
        for (const auto& channel : clip->channels) {
            float v[4];
            if (channel.node < 0 || std::size_t(channel.node) >= local.size() || !sampleChannel(channel, time, v)) continue;
            auto& target = local[std::size_t(channel.node)];
            if (channel.path == 0) target.translation = {v[0], v[1], v[2]};
            else if (channel.path == 1) { target.rotation.x = v[0]; target.rotation.y = v[1]; target.rotation.z = v[2]; target.rotation.w = v[3]; }
            else target.scale = {v[0], v[1], v[2]};
        }
    std::vector<char> done(nodes.size(), 0);
    std::vector<std::size_t> chain;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        chain.clear();
        // Up to the first finished ancestor; `parents` is free of cycles.
        for (int n = int(i); n >= 0 && !done[std::size_t(n)]; n = parents[std::size_t(n)]) chain.push_back(std::size_t(n));
        for (auto n = chain.rbegin(); n != chain.rend(); ++n) {
            const auto own = math::translate(local[*n].translation) * math::toMat4(local[*n].rotation) * math::scale(local[*n].scale);
            nodes[*n] = parents[*n] >= 0 ? nodes[std::size_t(parents[*n])] * own : own;
            done[*n] = 1;
        }
    }
    return nodes;
}

/// Parent per node (first one wins); links that would close a cycle are dropped.
std::vector<int> nodeParents(const io::GltfAsset& asset) {
    std::vector<int> parents(asset.nodes.size(), -1);
    for (std::size_t i = 0; i < asset.nodes.size(); ++i)
        for (int child : asset.nodes[i].children) {
            if (child < 0 || std::size_t(child) >= parents.size() || parents[std::size_t(child)] >= 0) continue;
            bool cycle = false;
            for (int n = int(i); n >= 0 && !cycle; n = parents[std::size_t(n)]) cycle = n == child;
            if (!cycle) parents[std::size_t(child)] = int(i);
        }
    return parents;
}

/// The figure in one pose. False when a position is not finite.
bool poseRig(const io::GltfAsset& asset, const Rig& rig, const std::vector<math::Mat4>& worlds, bool turn, MeshData& output) {
    MeshData mesh;
    mesh.indices = rig.indices;
    mesh.vertices.resize(rig.vertices.size() * floats);
    std::vector<math::Mat4> bones;
    for (const auto& part : rig.parts) {
        const math::Mat4 rigid = part.node >= 0 ? worlds[std::size_t(part.node)] : math::Mat4{};
        bones.clear();
        if (part.skin >= 0) {
            const auto& skin = asset.skins[std::size_t(part.skin)];
            for (std::size_t j = 0; j < skin.joints.size(); ++j) {
                const int joint = skin.joints[j];
                auto bone = joint >= 0 && std::size_t(joint) < worlds.size() ? worlds[std::size_t(joint)] : math::Mat4{};
                if (j < skin.inverseBindMatrices.size()) bone = bone * skin.inverseBindMatrices[j];
                bones.push_back(bone);
            }
        }
        for (std::size_t i = part.firstVertex; i < part.firstVertex + part.vertexCount; ++i) {
            const auto& in = rig.vertices[i];
            math::Mat4 m = rigid;
            if (!bones.empty()) {
                for (float& cell : m.m) cell = 0.f;
                for (std::size_t k = 0; k < 4; ++k)
                    if (in.weights[k] > 0.f) for (int c = 0; c < 16; ++c) m.m[c] += bones[std::size_t(in.joints[k])].m[c] * in.weights[k];
            }
            auto p = point(m, in.position.x, in.position.y, in.position.z);
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
            // Normals: rotate with the inverse transpose, here the cofactor matrix.
            const math::Vec3 cx{m(0, 0), m(0, 1), m(0, 2)}, cy{m(1, 0), m(1, 1), m(1, 2)}, cz{m(2, 0), m(2, 1), m(2, 2)};
            const auto nx = math::cross(cy, cz), ny = math::cross(cz, cx), nz = math::cross(cx, cy);
            auto n = nx * in.normal.x + ny * in.normal.y + nz * in.normal.z;
            const float length = math::length(n);
            n = length > 1e-20f && std::isfinite(length) ? n * ((math::dot(cx, nx) < 0.f ? -1.f : 1.f) / length) : math::Vec3{0.f, 1.f, 0.f};
            if (turn) { p.x = -p.x; p.z = -p.z; n.x = -n.x; n.z = -n.z; }
            const float values[floats] = {p.x, p.y, p.z, n.x, n.y, n.z, in.color.x, in.color.y, in.color.z, in.u, in.v};
            std::copy(values, values + floats, mesh.vertices.begin() + std::ptrdiff_t(i * floats));
        }
        if (part.flat) // every triangle owns its corners
            for (std::size_t t = part.firstIndex; t + 2 < part.firstIndex + part.indexCount; t += 3) {
                float* v[3];
                for (std::size_t k = 0; k < 3; ++k) v[k] = &mesh.vertices[std::size_t(mesh.indices[t + k]) * floats];
                const math::Vec3 a{v[0][0], v[0][1], v[0][2]}, b{v[1][0], v[1][1], v[1][2]}, c{v[2][0], v[2][1], v[2][2]};
                auto n = math::cross(b - a, c - a);
                const float length = math::length(n);
                n = length > 1e-20f ? n * (1.f / length) : math::Vec3{0.f, 1.f, 0.f};
                for (float* corner : v) { corner[3] = n.x; corner[4] = n.y; corner[5] = n.z; }
            }
    }
    output = std::move(mesh);
    return true;
}

void meshBounds(const MeshData& mesh, math::Vec3& low, math::Vec3& high) {
    const float inf = std::numeric_limits<float>::infinity();
    low = {inf, inf, inf}; high = {-inf, -inf, -inf};
    for (unsigned index : mesh.indices) {
        const float* v = &mesh.vertices[std::size_t(index) * floats];
        low = {std::min(low.x, v[0]), std::min(low.y, v[1]), std::min(low.z, v[2])};
        high = {std::max(high.x, v[0]), std::max(high.y, v[1]), std::max(high.z, v[2])};
    }
}
void move(MeshData& mesh, const math::Vec3& by) {
    for (std::size_t v = 0; v < mesh.vertices.size(); v += floats) {
        mesh.vertices[v] += by.x; mesh.vertices[v + 1] += by.y; mesh.vertices[v + 2] += by.z;
    }
}
} // namespace

bool importGltfModel(const fs::path& file, const std::string& animation, ModelMesh& output, std::string& error, MeshImportNotes* notes) {
    io::GltfAsset asset;
    std::string detail;
    if (!io::loadGltf(file.u8string(), asset, &detail))
        return fail(error, "Cannot read the glTF file: " + (detail.empty() ? std::string("unknown format") : detail));
    MeshImportNotes found;
    std::set<int> textures;
    Rig rig;
    bool tooLarge = false;
    // glTF colours are linear and models face +Z; the engine's own exporter writes display colours and -Z.
    const bool ownExport = asset.generator.find("fuhglgraphics") != std::string::npos;
    const auto display = [&](float value) { return ownExport ? value : linearToDisplay(value); };
    const auto parents = nodeParents(asset);
    const auto rest = nodeWorlds(asset, parents, nullptr, 0.f);

    const auto addMesh = [&](const io::GltfMesh& source, int node, int skinIndex) -> bool {
        for (std::size_t p = 0; p < source.primitives.size() && !tooLarge; ++p) {
            const auto& primitive = source.primitives[p];
            const std::size_t count = primitive.vertexCount();
            const std::size_t used = primitive.indices.empty() ? count - count % 3 : primitive.indices.size() - primitive.indices.size() % 3;
            if ((rig.indices.size() + used) / 3 > maxImportTriangles) { tooLarge = true; return false; }
            RigPart part;
            part.node = node;
            // The loader keeps joint numbers in a byte, larger skins would be torn apart.
            if (skinIndex >= 0 && std::size_t(skinIndex) < asset.skins.size() && p < source.primitiveJoints.size() &&
                p < source.primitiveWeights.size() && source.primitiveJoints[p].size() == count * 4 && source.primitiveWeights[p].size() == count * 4) {
                const auto bones = asset.skins[std::size_t(skinIndex)].joints.size();
                if (bones > 256) found.tooManyBones = true;
                else if (bones > 0) part.skin = skinIndex;
            }
            // Without normals in the file the loader sets all of them to +Y; glTF asks for flat shading then.
            part.flat = true;
            for (std::size_t v = 0; v + floats <= primitive.vertices.size() && part.flat; v += floats)
                part.flat = primitive.vertices[v + 3] == 0.f && primitive.vertices[v + 4] == 1.f && primitive.vertices[v + 5] == 0.f;

            const int materialIndex = p < source.primitiveMaterials.size() ? source.primitiveMaterials[p] : -1;
            const io::GltfMaterial* material = materialIndex >= 0 && std::size_t(materialIndex) < asset.materials.size()
                ? &asset.materials[std::size_t(materialIndex)] : nullptr;
            const io::GltfImage* image = nullptr;
            if (material && material->baseColorTexture >= 0 && std::size_t(material->baseColorTexture) < asset.textures.size()) {
                const int index = asset.textures[std::size_t(material->baseColorTexture)].source;
                if (index >= 0 && std::size_t(index) < asset.images.size()) {
                    if (asset.images[std::size_t(index)].decoded) image = &asset.images[std::size_t(index)];
                    if (textures.insert(index).second) ++(image ? found.textures : found.undecodedTextures);
                }
            }
            math::Vec3 factor{1.f, 1.f, 1.f};
            if (material) factor = {display(material->baseColorFactor.x), display(material->baseColorFactor.y),
                                    display(material->baseColorFactor.z)};
            const auto vertex = [&](std::size_t v) {
                const float* in = &primitive.vertices[v * floats];
                RigVertex out;
                out.position = {in[0], in[1], in[2]};
                out.normal = {in[3], in[4], in[5]};
                out.color = {display(in[6]) * factor.x, display(in[7]) * factor.y, display(in[8]) * factor.z};
                math::Vec3 sampled;
                if (image && texel(*image, in[9], in[10], sampled))
                    out.color = {out.color.x * sampled.x, out.color.y * sampled.y, out.color.z * sampled.z};
                out.u = in[9]; out.v = in[10];
                if (part.skin >= 0) {
                    const int bones = int(asset.skins[std::size_t(part.skin)].joints.size());
                    float sum = 0.f;
                    for (std::size_t k = 0; k < 4; ++k) {
                        out.joints[k] = source.primitiveJoints[p][v * 4 + k];
                        const float w = source.primitiveWeights[p][v * 4 + k];
                        out.weights[k] = out.joints[k] < bones && std::isfinite(w) && w > 0.f ? w : 0.f;
                        if (out.joints[k] >= bones) out.joints[k] = 0;
                        sum += out.weights[k];
                    }
                    if (sum > 0.f) for (float& w : out.weights) w /= sum;
                    else out.weights = {{1.f, 0.f, 0.f, 0.f}};
                }
                return out;
            };
            part.firstVertex = rig.vertices.size();
            part.firstIndex = rig.indices.size();
            std::vector<int> placed(part.flat ? 0 : count, -1); // primitives may share a buffer: take only the used vertices
            // A mirrored node turns the triangles inside out; swap two corners back.
            const auto& world = part.node >= 0 ? rest[std::size_t(part.node)] : math::Mat4{};
            const math::Vec3 cx{world(0, 0), world(0, 1), world(0, 2)}, cy{world(1, 0), world(1, 1), world(1, 2)}, cz{world(2, 0), world(2, 1), world(2, 2)};
            const bool mirrored = part.skin < 0 && math::dot(cx, math::cross(cy, cz)) < 0.f;
            for (std::size_t i = 0; i + 2 < used; i += 3) {
                std::size_t t[3];
                for (std::size_t k = 0; k < 3; ++k) t[k] = primitive.indices.empty() ? i + k : primitive.indices[i + k];
                if (t[0] >= count || t[1] >= count || t[2] >= count) return false;
                if (mirrored) std::swap(t[1], t[2]);
                for (const auto index : t) {
                    if (!part.flat && placed[index] >= 0) { rig.indices.push_back(unsigned(placed[index])); continue; }
                    if (!part.flat) placed[index] = int(rig.vertices.size());
                    rig.indices.push_back(unsigned(rig.vertices.size()));
                    rig.vertices.push_back(vertex(index));
                }
            }
            part.vertexCount = rig.vertices.size() - part.firstVertex;
            part.indexCount = rig.indices.size() - part.firstIndex;
            rig.parts.push_back(part);
        }
        return true;
    };
    bool valid = true;
    std::vector<char> visited(asset.nodes.size(), 0);
    std::function<void(int)> visit = [&](int index) {
        if (index < 0 || std::size_t(index) >= asset.nodes.size() || visited[std::size_t(index)]) return;
        visited[std::size_t(index)] = 1;
        const auto& node = asset.nodes[std::size_t(index)];
        if (node.mesh >= 0 && std::size_t(node.mesh) < asset.meshes.size()) valid = addMesh(asset.meshes[std::size_t(node.mesh)], index, node.skin) && valid;
        for (int child : node.children) visit(child);
    };
    const int scene = asset.defaultScene >= 0 ? asset.defaultScene : 0;
    if (std::size_t(scene) < asset.scenes.size()) for (int root : asset.scenes[std::size_t(scene)]) visit(root);
    else for (const auto& source : asset.meshes) valid = addMesh(source, -1, -1) && valid;
    if (tooLarge) return fail(error, "The mesh has more than 2 million triangles");
    if (!valid) return fail(error, "The glTF file contains invalid vertices or indices");
    if (rig.indices.empty()) return fail(error, "The glTF file contains no triangles");

    // Stand centred on the ground and face -Z, like every engine model (glTF: front is +Z). The rest
    // pose decides, so all clips of a figure stand at the same place.
    ModelMesh model;
    MeshData still;
    const bool turn = !ownExport;
    if (!poseRig(asset, rig, rest, turn, still)) return fail(error, "The glTF file contains invalid vertices or indices");
    math::Vec3 low, high;
    meshBounds(still, low, high);
    const math::Vec3 centre{-(low.x + high.x) * 0.5f, -low.y, -(low.z + high.z) * 0.5f};
    const float size = std::max(math::length(high - low), 1e-6f);

    // Every named node of a figure that moves becomes a place for effects and
    // things to wear: joints, and empty nodes such as the head of a hammer.
    std::vector<std::pair<std::size_t, std::size_t>> joints; // node, socket
    std::set<std::string> names;
    if (!asset.animations.empty() || !asset.skins.empty()) for (std::size_t node = 0; node < asset.nodes.size() && model.sockets.size() < 256; ++node) {
        std::string name; // made fit for an ID
        for (const unsigned char letter : asset.nodes[node].name)
            name += letter < 128 && std::isalnum(letter) ? char(std::tolower(letter)) : letter == '.' || letter == '_' ? char(letter) : '-';
        if (name.empty() || name.size() > 128 || !names.insert(name).second) continue;
        ModelSocket socket;
        socket.name = name;
        joints.emplace_back(node, model.sockets.size());
        model.sockets.push_back(std::move(socket));
    }
    const auto place = [&](const std::vector<math::Mat4>& worlds, const math::Vec3& by) {
        for (const auto& [node, index] : joints) {
            const auto& m = worlds[node];
            const float way = turn ? -1.f : 1.f;
            ModelSocket::Place at;
            at.at[0] = way * m(3, 0) + by.x, at.at[1] = m(3, 1) + by.y, at.at[2] = way * m(3, 2) + by.z;
            for (float& value : at.at) if (!std::isfinite(value)) value = 0.f;
            model.sockets[index].frames.push_back(at);
        }
    };

    // Only clips that move something of this figure count.
    const io::GltfAnimation* clip = nullptr;
    for (const auto& candidate : asset.animations) {
        if (candidate.channels.empty()) continue;
        found.animations.push_back(candidate.name);
        if (animation != noAnimation && (!clip || (candidate.name == animation && clip->name != animation))) clip = &candidate;
    }
    float begin = std::numeric_limits<float>::infinity(), end = -begin;
    if (clip)
        for (const auto& channel : clip->channels)
            for (float time : channel.times) if (std::isfinite(time)) { begin = std::min(begin, time); end = std::max(end, time); }
    const std::size_t budget = maxImportFrameVertices / std::max<std::size_t>(1, rig.vertices.size());
    if (clip && end - begin > 1e-3f && end - begin < 3600.f && budget >= 4) {
        const float seconds = end - begin;
        const auto count = std::min(budget, std::size_t(std::clamp(int(std::lround(seconds * 16.f)), 12, 24)));
        MeshData first, last;
        if (!poseRig(asset, rig, nodeWorlds(asset, parents, clip, begin), turn, first) ||
            !poseRig(asset, rig, nodeWorlds(asset, parents, clip, end), turn, last))
            return fail(error, "The animation " + clip->name + " contains invalid values");
        // A cycle ends in its first pose, possibly further on: then the way walked becomes the stride
        // and the figure stays in place, because the game moves it.
        const auto vertices = first.vertices.size() / floats;
        math::Vec3 drift{};
        for (std::size_t v = 0; v < first.vertices.size(); v += floats)
            for (int k = 0; k < 3; k += 2) (k ? drift.z : drift.x) += (last.vertices[v + std::size_t(k)] - first.vertices[v + std::size_t(k)]) / float(vertices);
        float residual = 0.f;
        for (std::size_t v = 0; v < first.vertices.size(); v += floats)
            residual = std::max(residual, math::length(math::Vec3{last.vertices[v] - first.vertices[v] - drift.x,
                last.vertices[v + 1] - first.vertices[v + 1], last.vertices[v + 2] - first.vertices[v + 2] - drift.z}));
        const bool cycle = residual < size * 0.02f;
        const float way = math::length(drift);
        const bool walks = cycle && way > size * 0.05f;
        for (std::size_t i = 0; i < count; ++i) {
            const float t = float(i) / float(cycle ? count : count - 1); // a cycle would show its first pose twice
            MeshData frame;
            const auto worlds = nodeWorlds(asset, parents, clip, begin + seconds * t);
            if (!poseRig(asset, rig, worlds, turn, frame))
                return fail(error, "The animation " + clip->name + " contains invalid values");
            move(frame, walks ? centre - drift * t : centre);
            place(worlds, walks ? centre - drift * t : centre);
            model.frames.push_back(std::move(frame));
        }
        model.stride = walks ? way : 0.f;
        model.seconds = seconds;
        found.animation = clip->name;
    } else {
        if (clip && budget < 4) found.tooLargeToAnimate = true;
        move(still, centre);
        place(rest, centre);
        model.frames.push_back(std::move(still));
    }
    output = std::move(model);
    if (notes) *notes = found;
    error.clear();
    return true;
}

bool importGltfMesh(const fs::path& file, MeshData& output, std::string& error, MeshImportNotes* notes) {
    ModelMesh model;
    if (!importGltfModel(file, noAnimation, model, error, notes)) return false;
    output = std::move(model.frames[0]);
    return true;
}

void applyMeshSettings(const MeshSettings& settings, ModelMesh& model) {
    if (settings.marks) model.marks = *settings.marks;
    if (settings.percent < 100 && !model.frames.empty()) {
        fuhgl::render::SimplifyOptions options;
        options.targetRatio = float(settings.percent) / 100.f;
        options.preserveDetail = 1.f;
        model.frames = fuhgl::render::simplifyFrames(model.frames, options);
        if (!model.surface.vertices.empty()) model.surface = fuhgl::render::simplifyMesh(model.surface, options);
    }
    if (settings.stride > 0.0) model.stride = float(settings.stride / settings.scale); // metres at the final size
    const float scale = float(settings.scale), angle = math::radians(float(settings.yaw));
    const float c = std::cos(angle), s = std::sin(angle);
    const bool turned = settings.yaw != 0.0, tinted = settings.tint != MeshSettings{}.tint;
    if (scale == 1.f && !turned && !tinted) return;
    const auto change = [&](fuhgl::render::MeshData& frame) {
        for (std::size_t i = 0; i + floats <= frame.vertices.size(); i += floats) {
            float* v = &frame.vertices[i];
            for (int k = 0; k < 3; ++k) v[k] *= scale;
            if (turned)
                for (int k : {0, 3}) {
                    const float x = v[k], z = v[k + 2];
                    v[k] = c * x + s * z; v[k + 2] = c * z - s * x;
                }
            if (tinted) for (std::size_t k = 0; k < 3; ++k) v[6 + k] = std::min(1.f, v[6 + k] * float(settings.tint[k]));
        }
    };
    for (auto& frame : model.frames) change(frame);
    for (auto& frame : model.distant) change(frame);
    change(model.surface);
    // Material selection follows the same colours as the edited vertices.
    if (tinted) for (auto& material : model.materials)
        for (std::size_t k = 0; k < 3; ++k)
            material.color[k] = std::min(1.f, material.color[k] * float(settings.tint[k]));
    for (std::size_t i = 0; i + floats <= model.surface.vertices.size(); i += floats) { // stones keep their size
        model.surface.vertices[i + 9] *= scale;
        model.surface.vertices[i + 10] *= scale;
    }
    model.stride *= scale;
    for (float& size : model.fit) size *= scale; // still made for the same part, only drawn larger
    for (auto& socket : model.sockets) {
        for (float& size : socket.size) size *= scale;
        for (auto& place : socket.frames) {
            for (float& at : place.at) at *= scale;
            if (!turned) continue;
            const float x = place.at[0], z = place.at[2];
            place.at[0] = c * x + s * z; place.at[2] = c * z - s * x;
            const auto q = math::fromAxisAngle(std::atan2(s, c), {0.f, 1.f, 0.f}) * math::Quat{place.turn[0], place.turn[1], place.turn[2], place.turn[3]};
            place.turn[0] = q.x; place.turn[1] = q.y; place.turn[2] = q.z; place.turn[3] = q.w;
        }
    }
}

fuhgl::render::MeshData wholeFrame(const ModelMesh& model, std::size_t frame) {
    auto whole = model.frames.at(frame);
    if (model.surface.vertices.empty()) return whole;
    namespace procedural = fuhglgraphics::procedural;
    math::Vec3 color{1.f, 1.f, 1.f};
    int index = 0;
    for (const char* name : {"brick", "plaster", "stone", "wood", "adobe", "concrete"}) { // order of FacadeMaterial
        if (model.surfaceMaterial == name) color = procedural::facadeAverageColor(static_cast<procedural::FacadeMaterial>(index));
        ++index;
    }
    index = 0;
    for (const char* name : {"clay-tiles", "slate", "shingles", "roof-thatch", "metal", "membrane"}) { // order of RoofMaterial
        if (model.surfaceMaterial == name) color = procedural::roofAverageColor(static_cast<procedural::RoofMaterial>(index));
        ++index;
    }
    const auto first = whole.vertices.size();
    fuhgl::render::sculpt::append(whole, model.surface);
    for (std::size_t i = first; i + floats <= whole.vertices.size(); i += floats) {
        whole.vertices[i + 6] *= color.x; whole.vertices[i + 7] *= color.y; whole.vertices[i + 8] *= color.z;
    }
    return whole;
}

bool MeshLibrary::loadModules(const Manifest& manifest, std::string& error) {
    if (modulesLoaded_ && loadedFor_ == manifest.modules) return true;
    std::vector<ModelMesh> models;
    if (!modules_.models(manifest, models, error)) return false;
    moduleMeshes_.clear();
    for (auto& model : models) moduleMeshes_.push_back(std::make_shared<const ModelMesh>(std::move(model)));
    changed_.clear();
    loadedFor_ = manifest.modules;
    modulesLoaded_ = true;
    return true;
}

std::shared_ptr<const ModelMesh> MeshLibrary::import(const fs::path& root, const MeshSettings& settings, std::string& error,
                                                     MeshImportNotes* notes) {
    fs::path file;
    if (!resolveProjectFile(root, settings.file, file, error)) return nullptr;
    std::error_code ec;
    const auto time = fs::last_write_time(file, ec);
    const auto size = ec ? 0 : fs::file_size(file, ec);
    if (ec) { fail(error, "Cannot read " + settings.file); return nullptr; }
    auto& cached = imported_[file.u8string() + '\n' + settings.animation];
    if (cached.mesh && cached.time == time && cached.size == size) { if (notes) *notes = cached.notes; return cached.mesh; }
    ModelMesh model;
    MeshImportNotes found;
    if (!importGltfModel(file, settings.animation, model, error, &found)) { error = settings.file + ": " + error; return nullptr; }
    model.name = settings.id;
    if (notes) *notes = found;
    cached = {time, size, std::move(found), std::make_shared<const ModelMesh>(std::move(model))};
    changed_.clear();
    return cached.mesh;
}

bool MeshLibrary::list(const fs::path& root, const Manifest& manifest, std::vector<Entry>& output, std::string& error) {
    if (!loadModules(manifest, error)) return false;
    std::vector<Entry> entries;
    for (const auto& mesh : moduleMeshes_) {
        Entry entry;
        entry.settings.id = mesh->name;
        entry.fromModule = true;
        entry.source = mesh;
        entries.push_back(std::move(entry));
    }
    for (const auto& settings : manifest.meshes) {
        auto found = std::find_if(entries.begin(), entries.end(), [&](const auto& e) { return e.settings.id == settings.id; });
        if (found == entries.end()) { entries.emplace_back(); found = entries.end() - 1; }
        found->settings = settings;
        if (!settings.file.empty()) found->source = import(root, settings, found->problem, &found->notes);
        else if (!found->fromModule) found->problem = "No linked game module builds this mesh";
    }
    output = std::move(entries);
    error.clear();
    return true;
}

std::shared_ptr<const ModelMesh> MeshLibrary::find(const fs::path& root, const Manifest& manifest, const std::string& id,
                                                   std::string& error) {
    const std::lock_guard<std::recursive_mutex> lock(guard_.mutex);
    const auto* settings = settingsOf(manifest, id);
    std::shared_ptr<const ModelMesh> source;
    float stride = 0.f;
    if (settings && !settings->file.empty()) {
        source = import(root, *settings, error);
        if (!source) return nullptr;
        if (source->stride <= 0.f && source->frames.size() > 1) { // walks like the module mesh it replaces
            if (!loadModules(manifest, error)) return nullptr;
            for (const auto& mesh : moduleMeshes_) if (mesh->name == id) stride = mesh->stride;
        }
    } else {
        if (!loadModules(manifest, error)) return nullptr;
        for (const auto& mesh : moduleMeshes_) if (mesh->name == id) source = mesh;
        if (!source) { fail(error, "Unknown mesh: " + id); return nullptr; }
    }
    if (!settings || (settings->unchanged() && stride <= 0.f)) return source;
    auto& cached = changed_[id];
    const auto key = settingsKey(*settings);
    if (!cached.second || cached.first != key) {
        auto model = *source;
        if (stride > 0.f) model.stride = stride;
        applyMeshSettings(*settings, model);
        cached = {key, std::make_shared<const ModelMesh>(std::move(model))};
    }
    return cached.second;
}

bool MeshLibrary::apply(const fs::path& root, const Manifest& manifest, ModelMesh& model, std::string& error) {
    const std::lock_guard<std::recursive_mutex> lock(guard_.mutex);
    error.clear();
    const auto* settings = settingsOf(manifest, model.name);
    if (!settings) return true;
    if (!settings->file.empty()) {
        const auto source = import(root, *settings, error);
        if (!source) return false;
        model.frames = source->frames;
        model.seconds = source->seconds;
        if (source->stride > 0.f) model.stride = source->stride;
        model.surface = {};
        model.surfaceMaterial.clear();
    }
    applyMeshSettings(*settings, model);
    return true;
}

bool registerMeshModel(ComponentSchemas& schemas, std::string& error) {
    return schemas.add({"mesh.model", 1, {{"mesh", FieldKind::String, std::nullopt, std::nullopt, std::nullopt}}},
        [](entity::Registry& registry, entity::Entity entity, const fuhglgraphics::io::Json& fields, std::string& error) {
            MeshModel model{fields.at("mesh").str};
            if (!validId(model.mesh)) return fail(error, "mesh.model: mesh must be a stable ID");
            if (!registry.emplace<MeshModel>(entity, std::move(model))) return fail(error, "mesh.model: cannot add component");
            return true;
        }, error);
}

bool bakeLevelMeshes(MeshLibrary& library, const fs::path& root, const Manifest& manifest, const entity::Registry& registry,
                     const LevelInstance& level, std::vector<PlacedPeriodProp>& output, std::vector<std::string>& warnings,
                     std::string& error) {
    std::vector<PlacedPeriodProp> baked;
    for (const auto& placement : level.placements)
        for (const auto& member : placement.second.entities) {
            const auto* model = registry.get<MeshModel>(member.second);
            if (!model) continue;
            const auto* binding = registry.get<entity::SceneBinding>(member.second);
            const auto* node = binding ? binding->node() : nullptr;
            if (!node) return fail(error, "mesh.model: entity " + member.first + " has no scene node");
            std::string problem;
            const auto mesh = library.find(root, manifest, model->mesh, problem);
            if (!mesh || mesh->frames.empty()) { warnings.push_back(placement.first + ": " + problem); continue; }
            PlacedPeriodProp item;
            item.placement = placement.first;
            item.detailPercent = 0; // percent is a property of the mesh, not of the placement
            item.mesh = wholeFrame(*mesh);
            if (mesh->frames.size() > 1 && mesh->seconds > 0.f) item.animated = mesh;
            // A wholeFrame with a separate textured surface has incompatible UVs.
            // Keep the existing fallback for mixed surfaces and imported animations.
            else if (mesh->surface.vertices.empty()) item.materials = mesh->materials;
            item.model = worldOf(*node);
            const float inf = std::numeric_limits<float>::infinity();
            item.bounds.minimum = {inf, inf, inf}; item.bounds.maximum = {-inf, -inf, -inf};
            for (std::size_t i = 0; i + floats <= item.mesh.vertices.size(); i += floats) {
                const auto p = point(item.model, item.mesh.vertices[i], item.mesh.vertices[i + 1], item.mesh.vertices[i + 2]);
                item.bounds.minimum = {std::min(item.bounds.minimum.x, p.x), std::min(item.bounds.minimum.y, p.y), std::min(item.bounds.minimum.z, p.z)};
                item.bounds.maximum = {std::max(item.bounds.maximum.x, p.x), std::max(item.bounds.maximum.y, p.y), std::max(item.bounds.maximum.z, p.z)};
            }
            baked.push_back(std::move(item));
        }
    for (auto& item : baked) output.push_back(std::move(item));
    error.clear();
    return true;
}

} // namespace fuhgame::project
