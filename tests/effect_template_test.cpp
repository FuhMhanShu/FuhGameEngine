#include <fuhgame/project/effect_definition.hpp>
#include "../src/project/document_files.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>

using namespace fuhgame::project;
namespace fs = std::filesystem;
int main() {
    const auto root = fs::temp_directory_path() / ("fuhgame-vfx-template-" + std::to_string(std::random_device{}()));
    std::error_code ec;
    if (!fs::create_directory(root,ec)) return 1;
    struct Cleanup { fs::path path; ~Cleanup(){ std::error_code ignored; fs::remove_all(path,ignored); } } cleanup{root};
    Manifest manifest; manifest.projectId = "template-test"; manifest.name = "Template test"; manifest.engineVersion = "1";
    std::string error;
    if (!saveManifest(root, manifest,error)) return 1;
    const auto read = [](const fs::path& path) {
        std::ifstream input(path,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input),{});
    };
    int failures = 0;
    #define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << " (" << error << ")\n"; ++failures; } } while (0)
    EffectDefinition fire, sparks, decoded;
    CHECK(makeEffectTemplate("fire","Campfire",fire,error) && fire.loop && fire.duration == 8 &&
          fire.layers.size() == 2 && fire.layers[0].emitter->flame);
    CHECK(makeEffectTemplate("sparks","Sparks",sparks,error) && !sparks.loop && sparks.duration == 2.5 &&
          sparks.layers.size() == 2 && sparks.layers[0].emitter->streak > 0);
    const auto original = fire;
    CHECK(!makeEffectTemplate("missing","Name",fire,error) && fire == original);
    CHECK(!makeEffectTemplate("fire","",fire,error) && fire == original);
    std::string text;
    CHECK(encodeEffectDefinition(sparks,text,error) && decodeEffectDefinition(text,decoded,error) && decoded == sparks);
    Manifest output;
    const auto originalManifest = read(root / "project.json");
    CHECK(!createEffectTemplateAsset(root,manifest,"../escape","Bad","fire",output,error) &&
          !fs::exists(root / "effects") && output.assets.empty());
    CHECK(!createEffectTemplateAsset(root,manifest,"con","Bad","fire",output,error) &&
          !fs::exists(root / "effects"));
    CHECK(createEffectTemplateAsset(root,manifest,"my-fire","Campfire","fire",output,error) &&
          output.assets.size() == 1 && output.assets[0].category.empty() &&
          assetCategory(output.assets[0]) == "effekte" && output.assets[0].path == "effects/my-fire.vfx.json");
    const auto staged = output;
    const auto bytes = read(root / "effects/my-fire.vfx.json");
    CHECK(!bytes.empty() && read(root / "project.json") == originalManifest);
    CHECK(!detail::createProjectDocument(root,"effects/my-fire.vfx.json","replacement",error) &&
          read(root / "effects/my-fire.vfx.json") == bytes);
    CHECK(loadEffectDefinition(root,output,"my-fire",decoded,error) && decoded == original);
    CHECK(!createEffectTemplateAsset(root,staged,"my-fire","Duplicate","sparks",output,error) &&
          output.assets.size() == 1 && read(root / "effects/my-fire.vfx.json") == bytes);
    CHECK(!createEffectTemplateAsset(root,manifest,"my-fire","Orphan collision","spark",output,error));
    CHECK(!createEffectTemplateAsset(root,manifest,"my-fire","Orphan collision","sparks",output,error) &&
          read(root / "effects/my-fire.vfx.json") == bytes && output.assets.size() == 1);
    { std::ofstream out(root / "effects/foreign.vfx.json"); out << "foreign bytes"; }
    CHECK(!createEffectTemplateAsset(root,staged,"foreign","Existing","fire",output,error) &&
          read(root / "effects/foreign.vfx.json") == "foreign bytes");
    { std::ofstream out(root / "effects/Other.vfx.json"); out << "portable collision"; }
    CHECK(!createEffectTemplateAsset(root,staged,"other","Case collision","fire",output,error) &&
          read(root / "effects/Other.vfx.json") == "portable collision");
    CHECK(createEffectTemplateAsset(root,staged,"my-sparks","Sparks","sparks",output,error) &&
          output.assets.size() == 2 && loadEffectDefinition(root,output,"my-sparks",decoded,error) && decoded == sparks);
    CHECK(saveManifest(root,output,error) && validateEffectAssets(root,output,error));
    // Symlink test where the platform allows creation (Windows can prohibit it).
    ec.clear();
    fs::create_symlink(root / "missing",root / "effects/dangling.vfx.json",ec);
    if (!ec) {
        CHECK(!createEffectTemplateAsset(root,output,"dangling","Linked","fire",output,error) &&
              fs::is_symlink(root / "effects/dangling.vfx.json"));
    }
    const auto linkedRoot = root / "linked"; fs::create_directory(linkedRoot,ec);
    ec.clear(); fs::create_directory_symlink(root / "effects", linkedRoot / "effects",ec);
    if (!ec) CHECK(!createEffectTemplateAsset(linkedRoot,manifest,"bad","Linked folder","fire",output,error) &&
                   !fs::exists(root / "effects/bad.vfx.json"));
    std::cout << "Effect templates: validation, roundtrip, staged registration and no-overwrite " << (failures?"failed":"passed") << '\n';
    return failures ? 1 : 0;
}
