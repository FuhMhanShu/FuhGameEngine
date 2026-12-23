// Mesh library: glTF import, meshes of a native module, editor commands with
// undo, save, export and play. No graphics context.
#include <fuhgame/editor/session.hpp>
#include <fuhgame/project/mesh_library.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhgl/render/solid.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
namespace fs = std::filesystem;
namespace fg = fuhgame;
using fuhgl::render::MeshData;
using fuhglgraphics::io::Json;

bool ok = true;
void check(bool good, const std::string& what, const std::string& error = {}) {
    if (!good) { std::cerr << "FAILED " << what << ": " << error << '\n'; ok = false; }
}
bool near(double a, double b, double eps = 1e-3) { return std::abs(a - b) < eps; }

std::string base64(const std::string& data) {
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (std::size_t i = 0; i < data.size(); i += 3) {
        unsigned v = 0;
        for (std::size_t k = 0; k < 3; ++k) v = (v << 8) | (i + k < data.size() ? (unsigned char)data[i + k] : 0u);
        for (std::size_t k = 0; k < 4; ++k) out += i + k > data.size() ? '=' : table[(v >> (18 - 6 * k)) & 63u];
    }
    return out;
}

/// One triangle (0,0,0) (1,0,0) (0,1,0) facing +Z; node moved to x = 5 and scaled, linear base colour 0.5 red.
std::string gltf(const std::string& scale, int thirdIndex = 2) {
    const float points[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    const std::uint16_t indices[3] = {0, 1, std::uint16_t(thirdIndex)};
    std::string buffer(sizeof points + sizeof indices, '\0');
    std::memcpy(&buffer[0], points, sizeof points);
    std::memcpy(&buffer[sizeof points], indices, sizeof indices);
    return R"({"asset":{"version":"2.0","generator":"test"},"scene":0,"scenes":[{"nodes":[0]}],
"nodes":[{"mesh":0,"translation":[5,3,0],"scale":)" + scale + R"(}],
"materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0.5,0,0,1]}}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],
"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
{"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],
"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],
"buffers":[{"byteLength":42,"uri":"data:application/octet-stream;base64,)" + base64(buffer) + R"("}]})";
}
/// The same as a binary .glb container (still with the embedded buffer).
std::string glb(std::string json) {
    while (json.size() % 4) json += ' ';
    const auto word = [](std::uint32_t v) { std::string s(4, '\0'); for (int i = 0; i < 4; ++i) s[std::size_t(i)] = char((v >> (8 * i)) & 255u); return s; };
    return "glTF" + word(2) + word(std::uint32_t(20 + json.size())) + word(std::uint32_t(json.size())) + "JSON" + json;
}
void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

float cornerNormalZ(const MeshData& m) {
    const auto at = [&](std::size_t i, int c) { return m.vertices[m.indices[i] * std::size_t(MeshData::kFloatsPerVertex) + std::size_t(c)]; };
    return (at(1, 0) - at(0, 0)) * (at(2, 1) - at(0, 1)) - (at(1, 1) - at(0, 1)) * (at(2, 0) - at(0, 0));
}
} // namespace

int main(int argc, char** argv) {
    const fs::path source = argc > 1 ? argv[1] : "examples/editor_demo";
    const fs::path root = fs::temp_directory_path() / ("fuhgame-mesh-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{root};
    const auto project = root / "project";
    fs::copy(source, project, fs::copy_options::recursive);
    std::string error;

    // Textured part of a model: changes apply to it too, viewers without textures get it in one mesh.
    {
        fg::project::ModelMesh model;
        model.name = "wall";
        MeshData triangle;
        triangle.vertices = {0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0,  1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0,  0, 1, 0, 0, 0, 1, 1, 1, 1, 0, 1};
        triangle.indices = {0, 1, 2};
        model.frames = {triangle};
        model.surface = triangle;
        model.surfaceMaterial = "stone";
        fg::project::MeshSettings settings;
        settings.scale = 2;
        fg::project::applyMeshSettings(settings, model);
        const auto whole = fg::project::wholeFrame(model);
        check(near(model.surface.vertices[11], 2) && near(model.surface.vertices[11 + 9], 2), "textured part scales, stones keep their size");
        check(whole.indices.size() == 6 && whole.vertices[33 + 6] < 0.95f && near(whole.vertices[6], 1), "average colour of the material");
    }

    // Import: node transform, linear colour, centred on the ground, front turned to -Z, mirrored nodes stay solid.
    for (const std::string scale : {"[2,2,2]", "[-2,2,2]"}) {
        write(root / "t.gltf", gltf(scale));
        MeshData mesh;
        check(fg::project::importGltfMesh(root / "t.gltf", mesh, error) && mesh.indices.size() == 3, "import " + scale, error);
        if (mesh.indices.size() != 3) return 1;
        float low = 9, high = -9, side = 0;
        for (std::size_t i = 0; i < mesh.vertices.size(); i += MeshData::kFloatsPerVertex) {
            low = std::min(low, mesh.vertices[i + 1]); high = std::max(high, mesh.vertices[i + 1]);
            side = std::max(side, std::abs(mesh.vertices[i]));
        }
        check(near(low, 0) && near(high, 2) && near(side, 1), "size, ground and centre " + scale);
        check(near(mesh.vertices[6], std::pow(0.5, 1 / 2.2)) && near(mesh.vertices[7], 0), "base colour " + scale);
        check(cornerNormalZ(mesh) < 0 && mesh.vertices[5] < -0.9f, "front faces -Z " + scale);
    }
    // Broken files fail cleanly: bad index, every truncation, noise.
    MeshData untouched;
    write(root / "bad.gltf", gltf("[1,1,1]", 77));
    check(!fg::project::importGltfMesh(root / "bad.gltf", untouched, error) || !untouched.indices.empty(), "bad index");
    const auto whole = glb(gltf("[1,1,1]"));
    for (std::size_t size = 0; size < whole.size(); size += 13) {
        write(root / "cut.glb", whole.substr(0, size));
        check(!fg::project::importGltfMesh(root / "cut.glb", untouched, error) && !error.empty(), "truncated file is refused");
    }

    // A game module with a still and an animated mesh.
    fg::project::NativeModuleCatalog catalog;
    fg::project::NativeModule module;
    module.id = "native.mesh-test";
    int builds = 0;
    module.models = [&builds] {
        ++builds;
        const auto ball = fuhgl::render::makeSphere(0.5f)->buildMeshData(16, {0.5f, 0.5f, 0.5f});
        auto moved = ball;
        for (std::size_t i = 1; i < moved.vertices.size(); i += MeshData::kFloatsPerVertex) moved.vertices[i] += 1.f;
        return std::vector<fg::project::ModelMesh>{{"ball", {ball}, 0.f}, {"hopper", {ball, moved}, 2.f}};
    };
    check(catalog.add(module, error), "module", error);
    fg::project::Manifest manifest;
    check(fg::project::loadManifest(project, manifest, error), "manifest", error);
    manifest.modules.push_back(module.id);
    check(fg::project::saveManifest(project, manifest, error), "save manifest", error);
    std::string plainManifest;
    check(fg::project::encodeManifest(manifest, plainManifest, error) && plainManifest.find("meshes") == std::string::npos, "no field without changes");

    fg::editor::Session session(catalog);
    check(session.open(project, error), "open", error);
    check(builds == 0, "meshes are built on demand only");
    Json out;
    const auto run = [&](const std::string& line) { error.clear(); return session.console(line, out, error); };
    check(run("mesh_list {}") && out.at("meshes").size() == 2 && out.at("meshes")[1].at("frames").number == 2 &&
          out.at("meshes")[0].at("origin").str == "module" && !out.at("meshes")[0].at("changed").asBool(true), "list", error);
    const double full = out.at("meshes")[1].at("triangles").number;

    // Change an animated module mesh; all frames keep one topology.
    check(run(R"(mesh_set {"id":"hopper","percent":25,"scale":2,"yaw":90,"tint":[1,0.5,1]})") && out.at("triangles").number <= full * 0.26 &&
          out.at("fullTriangles").number == full && near(out.at("size")[1].number, 2, 0.1), "change", error);
    fg::project::MeshLibrary library(catalog);
    const auto hopper = library.find(project, session.manifest(), "hopper", error);
    check(hopper && hopper->frames.size() == 2 && hopper->frames[0].indices == hopper->frames[1].indices && near(hopper->stride, 4), "frames", error);
    if (hopper) check(near(hopper->frames[1].vertices[1] - hopper->frames[0].vertices[1], 2) && near(hopper->frames[0].vertices[7], 0.25), "motion and colour");
    for (const char* bad : {R"(mesh_set {"id":"hopper","percent":0})", R"(mesh_set {"id":"hopper","scale":0})", R"(mesh_set {"id":"hopper"})",
                            R"(mesh_set {"id":"nobody","percent":50})", R"(mesh_set {"id":"hopper","color":1})", R"(mesh_remove {"id":"hopper"})",
                            R"(mesh_import {"path":"../t.gltf"})", R"(mesh_import {"path":"project.json"})", R"(mesh_list {"x":1})"})
        check(!run(bad) && !error.empty(), std::string("refuse ") + bad);
    check(run("command_undo") && session.manifest().meshes.empty() && run("command_redo") && session.manifest().meshes.size() == 1, "undo and redo", error);
    check(run(R"(mesh_reset {"id":"hopper"})") && session.manifest().meshes.empty(), "reset", error);

    // Bring in a file from outside: copied, never overwriting, the same file only once.
    write(root / "Mein Baum.glb", glb(gltf("[1,1,1]")));
    check(session.importMeshFile(root / "Mein Baum.glb", "", out, error) && out.at("id").str == "mein-baum" &&
          fs::exists(project / "assets/models/mein-baum.glb"), "import from outside", error);
    check(session.importMeshFile(root / "Mein Baum.glb", "", out, error) && !fs::exists(project / "assets/models/mein-baum-2.glb"), "same file again", error);
    write(root / "Mein Baum.glb", glb(gltf("[3,3,3]")));
    check(session.importMeshFile(root / "Mein Baum.glb", "ball", out, error) && out.at("origin").str == "replaced" &&
          fs::exists(project / "assets/models/mein-baum-2.glb") && near(out.at("size")[1].number, 3), "replace a module mesh", error);
    check(!session.importMeshFile(root / "t.gltf", "", out, error) && error.find(".glb") != std::string::npos, "only .glb from outside");
    check(!session.importMeshFile(root / "nothing.glb", "", out, error), "missing file");

    // Place, play, save, reopen, export.
    check(run(R"(mesh_place {"id":"mein-baum","translation":[0,0,-3]})") && out.at("placement").str == "mesh-mein-baum-1" &&
          session.periodProps().size() == 1 && near(session.periodProps()[0].bounds.maximum.y, 1), "place", error);
    check(!run(R"(mesh_remove {"id":"mein-baum"})"), "placed meshes stay");
    check(run(R"(mesh_set {"id":"mein-baum","scale":4})") && near(session.periodProps()[0].bounds.maximum.y, 4), "placements follow the mesh", error);
    check(run("game_play") && session.play().props().size() == 1 && near(session.play().props()[0].bounds.maximum.y, 4) && run("game_stop"), "play", error);
    check(run("project_save"), "save", error);
    std::vector<std::string> files;
    check(fg::project::collectExportFiles(project, session.manifest(), files, error) &&
          std::count(files.begin(), files.end(), "assets/models/mein-baum.glb") == 1, "export takes the files", error);
    // A missing file must not lock the project.
    fs::remove(project / "assets/models/mein-baum.glb");
    fg::editor::Session reopened(catalog);
    check(reopened.open(project, error) && reopened.periodProps().empty() && reopened.placements().size() == session.placements().size(), "open without the file", error);
    check(reopened.console("mesh_list {}", out, error) && out.at("meshes").size() == 3 && out.at("meshes")[2].contains("problem"), "the problem is named", error);

    std::cout << (ok ? "Mesh library passed\n" : "Mesh library FAILED\n");
    return ok ? 0 : 1;
}
