#include <fuhgame/project/model_cache.hpp>

#include <fstream>
#include <iostream>

using namespace fuhgame::project;

int main() {
    int failures = 0, built = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAIL " << what << '\n'; ++failures; } };
    const auto folder = std::filesystem::temp_directory_path() / "fuhgame-model-cache-test";
    std::filesystem::remove_all(folder);
    const auto file = folder / "models.bin";
    const auto build = [&] {
        ++built;
        ModelMesh one;
        one.name = "zombie";
        one.frames.resize(2);
        one.frames[1].vertices = {1.f, 2.f, 3.f};
        one.frames[1].indices = {0u, 7u};
        one.stride = 1.5f;
        one.surface.vertices = {4.f};
        one.surfaceMaterial = "stone";
        one.lamp.intensity = 9.f;
        one.shine[1] = 0.5f;
        one.solid = ModelSolid::Box;
        one.fit[1] = .3f;
        one.sockets.resize(1); // named one by one: MSVC 18 crashes on nested lists here
        auto& head = one.sockets[0];
        head.name = "head";
        head.size[0] = head.size[2] = .2f;
        head.size[1] = .3f;
        head.frames.resize(2);
        for (int i = 0; i < 3; ++i) head.frames[0].at[i] = float(i + 1);
        head.frames[0].turn[1] = 1.f;
        head.frames[0].turn[3] = 0.f;
        one.stand = ModelStand::Lean;
        one.distant.resize(2);
        one.distant[0].vertices = {8.f};
        one.materials = {{{.1f, .2f, .3f}, "iron"}};
        std::vector<ModelMesh> made(2);
        made[0] = one;
        return made;
    };
    const auto same = [&](const std::vector<ModelMesh>& m) {
        return m.size() == 2 && m[0].name == "zombie" && m[0].frames.size() == 2 && m[0].frames[1].vertices == std::vector<float>{1.f, 2.f, 3.f} &&
               m[0].frames[1].indices.size() == 2 && m[0].frames[1].indices[1] == 7u && m[0].stride == 1.5f && m[0].surface.vertices.size() == 1 &&
               m[0].surfaceMaterial == "stone" && m[0].lamp.intensity == 9.f && m[0].shine[1] == 0.5f && m[0].materials.size() == 1 && m[0].materials[0].material == "iron" &&
               m[0].materials[0].color[2] == .3f && m[0].solid == ModelSolid::Box && m[0].stand == ModelStand::Lean && m[1].name.empty() &&
               m[0].fit[1] == .3f && m[0].distant.size() == 2 && m[0].distant[0].vertices == std::vector<float>{8.f} && m[0].sockets.size() == 1 && m[0].sockets[0].name == "head" && m[0].sockets[0].frames.size() == 2 && m[0].sockets[0].frames[0].turn[1] == 1.f;
    };
    check(same(cachedModels(file, "a", build)) && built == 1, "first start builds");
    check(same(cachedModels(file, "a", build)) && built == 1, "second start reads");
    check(same(cachedModels(file, "b", build)) && built == 2, "another key builds again");
    std::filesystem::resize_file(file, std::filesystem::file_size(file) - 5);
    check(same(cachedModels(file, "b", build)) && built == 3, "a damaged file builds again");
    check(same(cachedModels(file, "b", build)) && built == 3, "and is written anew");
    std::ofstream(folder / "blocked") << "x";
    check(same(cachedModels(folder / "blocked" / "models.bin", "a", build)), "no place to write");
    check(!fileStamp(file).empty() && fileStamp(folder / "none").empty(), "file stamp");
    std::filesystem::remove_all(folder);
    std::cout << "model cache: " << (failures ? "failed" : "passed") << '\n';
    return failures;
}
