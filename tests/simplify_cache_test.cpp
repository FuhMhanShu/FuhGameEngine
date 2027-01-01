#include <fuhgame/hud/picture_cache.hpp>
#include <fuhgame/project/simplify_cache.hpp>

#include <fuhgl/render/simplify.hpp>
#include <fuhgl/render/solid.hpp>

#include <cmath>
#include <fstream>
#include <iostream>

using namespace fuhgame::project;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAIL " << what << '\n'; ++failures; } };
    const auto folder = std::filesystem::temp_directory_path() / "fuhgame-simplify-cache-test";
    std::filesystem::remove_all(folder);
    const auto file = folder / "cache" / "simpler.bin";
    using namespace fuhgl::render;
    const auto still = (makeSphere(1.f) | translated(makeCube({.5f, .5f, .5f}), {1.f, 0.f, 0.f}))->buildMeshData(24, {.7f, .5f, .3f});
    SimplifyCache::Frames moving(3, still);
    for (std::size_t f = 1; f < moving.size(); ++f)
        for (std::size_t v = 0; v < moving[f].vertexCount(); ++v) moving[f].vertices[v * MeshData::kFloatsPerVertex + 1] += .1f * float(f) * std::sin(3.f * moving[f].vertices[v * MeshData::kFloatsPerVertex]);
    const auto same = [](const std::vector<SimplifyCache::Frames>& a, const std::vector<SimplifyCache::Frames>& b) {
        if (a.size() != b.size()) return false;
        for (std::size_t l = 0; l < a.size(); ++l)
            for (std::size_t f = 0; f < a[l].size(); ++f) if (a[l][f].vertices != b[l][f].vertices || a[l][f].indices != b[l][f].indices) return false;
        return true;
    };
    SimplifyCache plain;
    const auto a = plain.simpler(moving, 2, true), b = plain.simpler({still}, 2, false);
    SimplifyOptions half;
    half.targetRatio = .5f, half.preserveDetail = 1.f;
    check(a.size() == 2 && a[0].size() == 3 && same({a[0]}, {simplifyFrames(moving, half)}) && same({a[1]}, {simplifyFrames(a[0], half)}), "the same as without");
    check(triangleCount(a[0][0]) * 10 < triangleCount(still) * 6 && triangleCount(a[1][0]) < triangleCount(a[0][0]) && triangleCount(b[1][0]) < triangleCount(b[0][0]), "gets simpler");
    plain.save();
    check(!std::filesystem::exists(file), "nothing stored without a file");
    for (int start = 0; start < 2; ++start) {
        SimplifyCache cache;
        cache.open(file, "program 1");
        check(same(cache.simpler(moving, 2, true), a) && same(cache.simpler({still}, 2, false), b), "the same with a file");
        check(cache.computed() == (start == 0 ? 2u : 0u), "the second start only reads");
        cache.save();
    }
    SimplifyCache other;
    other.open(file, "program 2");
    check(same(other.simpler(moving, 2, true), a) && other.computed() == 1, "another program computes again");
    auto changed = moving;
    changed[2].vertices[1] += .01f;
    SimplifyCache again;
    again.open(file, "program 1");
    again.simpler(changed, 2, true);
    check(again.computed() == 1, "a changed mesh is another mesh");
    for (const auto cut : {std::uintmax_t(5), std::filesystem::file_size(file) / 2}) {
        std::filesystem::resize_file(file, std::filesystem::file_size(file) - cut);
        SimplifyCache damaged;
        damaged.open(file, "program 1");
        check(same(damaged.simpler(moving, 2, true), a) && damaged.computed() == 1, "a damaged file only costs time");
    }
    { // frames that do not share their triangles
        const auto other = makeSphere(.7f)->buildMeshData(20, {.2f, .5f, .9f});
        const SimplifyCache::Frames mixed{still, other};
        SimplifyCache cache;
        cache.open(file, "program 3");
        const auto made = cache.simpler(mixed, 2, true);
        check(made.size() == 2 && same({made[0]}, {simplifyFrames(mixed, half)}) && same({made[1]}, {simplifyFrames(made[0], half)}), "different frames one by one");
        check(same(cache.simpler(mixed, 2, true), made) && cache.computed() == 2, "and known the next time");
    }
    check(plain.simpler({}, 2, true).empty(), "nothing in, nothing out");
    { // HUD pictures
        using fuhgame::hud::HudPicture;
        const auto pictures = folder / "pictures.bin";
        int drawn = 0;
        const auto draw = [&] { ++drawn; std::vector<HudPicture> all(2); all[0].name = "gold", all[0].size = 1, all[0].rgba = {1, 2, 3, 4}; all[1].name = "map", all[1].size = 2, all[1].height = 1, all[1].rgba.assign(8, 9); return all; };
        const auto right = [&](const std::vector<HudPicture>& p) { return p.size() == 2 && p[0].name == "gold" && p[0].rgba[3] == 4 && p[1].size == 2 && p[1].height == 1 && p[1].rgba.size() == 8; };
        check(right(fuhgame::hud::cachedPictures(pictures, "a", draw)) && right(fuhgame::hud::cachedPictures(pictures, "a", draw)) && drawn == 1, "pictures are drawn once");
        check(right(fuhgame::hud::cachedPictures(pictures, "b", draw)) && drawn == 2, "another key draws again");
        std::filesystem::resize_file(pictures, std::filesystem::file_size(pictures) - 3);
        check(right(fuhgame::hud::cachedPictures(pictures, "b", draw)) && drawn == 3, "a damaged file draws again");
    }
    std::filesystem::remove_all(folder);
    std::cout << "simplify cache: " << (failures ? "failed" : "passed") << '\n';
    return failures != 0;
}
