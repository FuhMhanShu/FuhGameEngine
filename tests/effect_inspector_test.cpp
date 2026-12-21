#include "../tools/editor/effect_inspector.hpp"

#include <iostream>

using namespace editor_effect;
int main() {
    int failures = 0;
    #define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (0)
    Json layer, patch;
    CHECK(io::parseJson(R"({"kind":"particles","intensity":1.234567890123,"color":[1,0.2,0.3,0.22],"emitter":{"speed":3}})",layer));
    CHECK(values(layer)[0] == 1.234567890123 && values(layer)[1] == 1 && values(layer)[2] == 80);
    const std::array<std::string,3> displayed{"1.23456789","1","80"};
    CHECK(numericPatch(displayed,displayed,true,patch) && patch.isObject() && patch.size() == 0);
    CHECK(numericPatch(displayed,{"1.23456789","1.75","150"},true,patch));
    CHECK(patch.size() == 2 && !patch.contains("intensity") && patch.at("size").number == 1.75 &&
          patch.at("emitter").size() == 1 && patch.at("emitter").at("rate").number == 150);
    const auto before = io::writeJson(patch);
    CHECK(!numericPatch(displayed,{"2","text","150"},true,patch) && io::writeJson(patch) == before);
    CHECK(!numericPatch(displayed,{"2","1e9999","150"},true,patch) && io::writeJson(patch) == before);
    CHECK(numericPatch(displayed,{"2","1","not applicable"},false,patch) &&
          patch.size() == 1 && patch.at("intensity").number == 2);
    // Range validation stays in EffectDraft; a syntactically valid value goes there.
    CHECK(numericPatch(displayed,{"-4","1","80"},true,patch) && patch.at("intensity").number == -4);
    patch = colorPatch(layer,0.12,1,0.12);
    CHECK(patch.size() == 1 && patch.at("color").arr.size() == 4 &&
          patch.at("color").arr[1].number == 1 && patch.at("color").arr[3].number == 0.22);
    CHECK(colorPatch(Json{},1,0,0).at("color").arr[3].number == 1);
    std::cout << "Effect inspector numeric and palette patches: " << (failures ? "failed" : "passed") << '\n';
    return failures ? 1 : 0;
}
