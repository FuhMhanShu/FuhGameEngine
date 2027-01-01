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
    Json timedLayer, timing;
    CHECK(io::parseJson(R"({"start":0.1234567890123,"end":2})",timedLayer));
    CHECK(timingNumber(timedLayer.at("start"),"0.123456789","0.123456789",timing) &&
          timing.number == timedLayer.at("start").number);
    CHECK(timeWindowPatch(timedLayer,{"0.123456789","2"},{"0.123456789","3"},patch) &&
          patch.size() == 1 && patch.at("end").number == 3 && !patch.contains("start"));
    const auto previousTimePatch = io::writeJson(patch);
    CHECK(!timeWindowPatch(timedLayer,{"0.123456789","2"},{"1","bad"},patch) &&
          io::writeJson(patch) == previousTimePatch);
    CHECK((timeWindowFractions(8,2,6) == std::array<float,2>{.25f,.75f}));
    CHECK((timeWindowFractions(8,-1,9) == std::array<float,2>{0.f,1.f}));
    CHECK((timeWindowFractions(0,0,1) == std::array<float,2>{0.f,0.f}));
    CHECK((timeWindowFractions(8,4,4) == std::array<float,2>{0.f,0.f}));
    Json light, curve;
    CHECK(io::parseJson(R"({"kind":"light"})",light));
    Json mesh;
    CHECK(io::parseJson(R"({"kind":"mesh"})",mesh));
    CHECK(curvePoints(mesh).arr.empty() && !curveField(mesh));
    CHECK(presetCurvePatch(mesh).obj.empty() && constantCurvePatch(mesh).obj.empty());
    CHECK(io::writeJson(curvePoints(light),0) == "[[0,1],[1,1]]");
    CHECK(curvePointPatch(light,0,{"0","1"},{"0","1"},patch) && patch.obj.empty());
    CHECK(curvePointPatch(light,0,{"0","1"},{"0","1.0"},patch) && patch.obj.empty());
    CHECK(curvePointPatch(light,0,{"0","1"},{"0.5","0.25"},patch) &&
          patch.at("intensityCurve")[0][0].number == 0 &&
          patch.at("intensityCurve")[0][1].number == .25); // endpoint time is fixed
    const auto pulse = presetCurvePatch(light).at("intensityCurve");
    CHECK(pulse.arr.size() == 3 && pulse[1][0].number == .5 && pulse[1][1].number == 1);
    CHECK(constantCurvePatch(light).at("intensityCurve").isArray() &&
          constantCurvePatch(light).at("intensityCurve").arr.empty());
    light.obj["intensityCurve"] = pulse;
    std::size_t inserted=99;
    CHECK(insertCurvePoint(light,1,patch,inserted) && inserted == 2 &&
          patch.at("intensityCurve").arr.size() == 4 &&
          patch.at("intensityCurve")[2][0].number == .75 &&
          patch.at("intensityCurve")[2][1].number == .5);
    light.obj["intensityCurve"] = patch.at("intensityCurve");
    CHECK(removeCurvePoint(light,2,patch) &&
          io::writeJson(patch.at("intensityCurve"),0) == io::writeJson(pulse,0));
    CHECK(!removeCurvePoint(light,0,patch) && !removeCurvePoint(light,3,patch));
    CHECK(insertCurvePoint(light,3,patch,inserted) && inserted == 3);
    CHECK(io::parseJson(R"({"kind":"light","intensityCurve":[[0,0],[0.1234567890123,0.9876543210123],[1,0]]})",light));
    CHECK(curvePointPatch(light,1,{"0.123456789","0.987654321"},{"0.123456789","0.5"},patch));
    CHECK(patch.at("intensityCurve")[1][0].number == light.at("intensityCurve")[1][0].number &&
          patch.at("intensityCurve")[1][1].number == .5);
    const auto previousCurvePatch=io::writeJson(patch);
    CHECK(!curvePointPatch(light,1,{"0.12","0.98"},{"0.2","nan"},patch) &&
          io::writeJson(patch) == previousCurvePatch);
    CHECK(!curvePointPatch(mesh,0,{"0","1"},{"0","0"},patch));
    // Valid numeric syntax is passed to the authoritative recipe validator.
    CHECK(curvePointPatch(light,1,{"0.12","0.98"},{"1","2"},patch) &&
          patch.at("intensityCurve")[1][0].number == 1 &&
          patch.at("intensityCurve")[1][1].number == 2);
    curve.type=Json::Type::Array;
    for (std::size_t index=0;index<fuhgame::project::EffectLayer::maxCurveKeys;++index)
        curve.arr.push_back(curveKey(double(index)/15.0,1));
    light.obj["intensityCurve"]=curve;
    CHECK(!insertCurvePoint(light,2,patch,inserted));
    curve.arr={curveKey(0,0),curveKey(std::nextafter(1.0,0.0),.5),curveKey(1,1)};
    light.obj["intensityCurve"]=curve;
    CHECK(!insertCurvePoint(light,1,patch,inserted)); // no representable midpoint
    // The same adapter chooses the correct field, including for implicit
    // curves and invalid/unsupported types. Never materialize an emitter.
    CHECK(std::string(curveField(layer)) == "emissionCurve");
    CHECK(io::writeJson(curvePoints(layer),0) == "[[0,1],[1,1]]");
    CHECK(curvePointPatch(layer,0,{"0","1"},{"0","1.0"},patch) && patch.obj.empty());
    const auto rise=presetCurvePatch(layer);
    CHECK(rise.size()==1 && io::writeJson(rise.at("emissionCurve"),0)=="[[0,0],[0.25,0],[0.5,1],[1,1]]");
    layer.obj["emissionCurve"]=rise.at("emissionCurve");
    CHECK(insertCurvePoint(layer,1,patch,inserted) && inserted==2 && patch.size()==1 &&
          patch.at("emissionCurve")[2][0].number==.375 && patch.at("emissionCurve")[2][1].number==.5);
    layer.obj["emissionCurve"]=patch.at("emissionCurve");
    CHECK(curvePointPatch(layer,2,{"0.375","0.5"},{"0.375","0.25"},patch) &&
          patch.size()==1 && patch.at("emissionCurve")[2][1].number==.25);
    layer.obj["emissionCurve"]=patch.at("emissionCurve");
    CHECK(removeCurvePoint(layer,2,patch) && io::writeJson(patch,0)==io::writeJson(rise,0));
    CHECK(constantCurvePatch(layer).size()==1 && constantCurvePatch(layer).at("emissionCurve").isArray() &&
          constantCurvePatch(layer).at("emissionCurve").arr.empty());
    CHECK(!insertCurvePoint(mesh,0,patch,inserted) && !removeCurvePoint(mesh,1,patch));
    const auto sizeTarget=CurveTarget::ParticleSize;
    CHECK(std::string(curveField(layer,sizeTarget))=="sizeOverLife");
    CHECK(!curveField(light,sizeTarget) && curvePoints(light,sizeTarget).arr.empty());
    CHECK(presetCurvePatch(light,sizeTarget).obj.empty() && constantCurvePatch(light,sizeTarget).obj.empty());
    CHECK(io::writeJson(curvePoints(layer,sizeTarget),0)=="[[0,1],[1,1]]");
    CHECK(curvePointPatch(layer,0,{"0","1"},{"0","1"},patch,sizeTarget) && patch.obj.empty());
    const auto shrinking=presetCurvePatch(layer,sizeTarget);
    CHECK(shrinking.size()==1 && io::writeJson(shrinking.at("sizeOverLife"),0)=="[[0,1],[0.5,0.5],[1,0]]");
    layer.obj["sizeOverLife"]=shrinking.at("sizeOverLife");
    CHECK(insertCurvePoint(layer,1,patch,inserted,sizeTarget) && inserted==2 &&
          patch.size()==1 && patch.at("sizeOverLife")[2][0].number==.75 &&
          patch.at("sizeOverLife")[2][1].number==.25);
    layer.obj["sizeOverLife"]=patch.at("sizeOverLife");
    CHECK(curvePointPatch(layer,2,{"0.75","0.25"},{"0.75","0.125"},patch,sizeTarget) &&
          patch.size()==1 && patch.at("sizeOverLife")[2][1].number==.125);
    layer.obj["sizeOverLife"]=patch.at("sizeOverLife");
    CHECK(removeCurvePoint(layer,2,patch,sizeTarget) && io::writeJson(patch,0)==io::writeJson(shrinking,0));
    CHECK(constantCurvePatch(layer,sizeTarget).size()==1 &&
          constantCurvePatch(layer,sizeTarget).at("sizeOverLife").isArray() &&
          constantCurvePatch(layer,sizeTarget).at("sizeOverLife").arr.empty());
    Json adjacent;
    CHECK(io::parseJson(R"({"kind":"particles","sizeOverLife":[[0,1],[0.5,1],[0.5000000596046448,0],[1,0]]})",adjacent));
    CHECK(!insertCurvePoint(adjacent,1,patch,inserted,sizeTarget));
    const auto alphaTarget=CurveTarget::ParticleAlpha;
    CHECK(isParticleAgeCurve(alphaTarget) && isParticleAgeCurve(sizeTarget) &&
          !isParticleAgeCurve(CurveTarget::LayerTime));
    CHECK(std::string(curveField(layer,alphaTarget))=="alphaOverLife" &&
          !curveField(light,alphaTarget) && curvePoints(mesh,alphaTarget).arr.empty());
    CHECK(presetCurvePatch(light,alphaTarget).obj.empty() &&
          constantCurvePatch(light,alphaTarget).obj.empty());
    CHECK(io::writeJson(curvePoints(layer,alphaTarget),0)=="[[0,1],[1,1]]");
    CHECK(curvePointPatch(layer,0,{"0","1"},{"0","1.0"},patch,alphaTarget) && patch.obj.empty());
    const auto fading=presetCurvePatch(layer,alphaTarget);
    CHECK(fading.size()==1 && io::writeJson(fading.at("alphaOverLife"),0)=="[[0,0],[0.5,1],[1,0]]");
    layer.obj["alphaOverLife"]=fading.at("alphaOverLife");
    CHECK(insertCurvePoint(layer,1,patch,inserted,alphaTarget) && inserted==2 &&
          patch.size()==1 && patch.at("alphaOverLife")[2][0].number==.75 &&
          patch.at("alphaOverLife")[2][1].number==.5);
    layer.obj["alphaOverLife"]=patch.at("alphaOverLife");
    CHECK(curvePointPatch(layer,2,{"0.75","0.5"},{"0.75","0.125"},patch,alphaTarget) &&
          patch.size()==1 && patch.at("alphaOverLife")[2][1].number==.125);
    layer.obj["alphaOverLife"]=patch.at("alphaOverLife");
    CHECK(removeCurvePoint(layer,2,patch,alphaTarget) && io::writeJson(patch,0)==io::writeJson(fading,0));
    CHECK(constantCurvePatch(layer,alphaTarget).size()==1 &&
          constantCurvePatch(layer,alphaTarget).at("alphaOverLife").isArray() &&
          constantCurvePatch(layer,alphaTarget).at("alphaOverLife").arr.empty());
    adjacent.obj["alphaOverLife"]=adjacent.at("sizeOverLife");
    CHECK(!insertCurvePoint(adjacent,1,patch,inserted,alphaTarget));
    const auto colorTarget=CurveTarget::ParticleColor;
    CHECK(isParticleAgeCurve(colorTarget) && !curveField(light,colorTarget) && !curveField(mesh,colorTarget));
    CHECK(std::string(curveField(layer,colorTarget))=="colorOverLife" &&
          io::writeJson(curvePoints(layer,colorTarget),0)=="[[0,1,1,1],[1,1,1,1]]");
    CHECK(curvePointPatch(layer,0,{"0","1"},{"0","1.0"},patch,colorTarget,3) && patch.obj.empty());
    const auto tint=presetCurvePatch(layer,colorTarget);
    CHECK(tint.size()==1 && io::writeJson(tint.at("colorOverLife"),0)=="[[0,1,1,1],[0.5,0,1,1],[1,0,1,1]]");
    CHECK(io::parseJson(R"({"kind":"particles","colorOverLife":[[0,1,1,1],[0.5,0.2,0.123456789012345,0.4],[1,0,1,0]]})",layer));
    CHECK(insertCurvePoint(layer,1,patch,inserted,colorTarget) && inserted==2 &&
          patch.at("colorOverLife")[2][0].number==.75 && patch.at("colorOverLife")[2][1].number==.1 &&
          patch.at("colorOverLife")[2][3].number==.2);
    layer.obj["colorOverLife"]=patch.at("colorOverLife");
    const auto beforeColor=layer.at("colorOverLife")[2];
    CHECK(curvePointPatch(layer,2,{"0.75","0.2"},{"0.75","0.25"},patch,colorTarget,3) &&
          patch.at("colorOverLife")[2][1].number==beforeColor[1].number &&
          patch.at("colorOverLife")[2][2].number==beforeColor[2].number &&
          patch.at("colorOverLife")[2][3].number==.25);
    const auto beforeInvalid=io::writeJson(patch);
    CHECK(!curvePointPatch(layer,2,{"0.75","0.2"},{"0.75","bad"},patch,colorTarget,3) &&
          io::writeJson(patch)==beforeInvalid);
    CHECK(!curvePointPatch(layer,2,{"0.75","0.2"},{"0.75","0.1"},patch,colorTarget,4));
    CHECK(removeCurvePoint(layer,2,patch,colorTarget) && patch.at("colorOverLife").arr.size()==3);
    CHECK(constantCurvePatch(layer,colorTarget).at("colorOverLife").arr.empty());
    Json burstLayer;
    CHECK(io::parseJson(R"({"kind":"particles","bursts":[[0.1234567890123,160],[2,32]]})",burstLayer));
    int row=-1;
    CHECK(burstPoints(light).arr.empty() && burstPoints(mesh).arr.empty());
    CHECK(!burstPointPatch(light,-1,true,{"0","160"},{"0","160"},patch,row));
    CHECK(burstPointPatch(burstLayer,0,false,{"0.123456789","160"},{"0.123456789","160.0"},patch,row) &&
          patch.obj.empty() && row==0);
    CHECK(burstPointPatch(burstLayer,0,false,{"0.123456789","160"},{"0.123456789","128"},patch,row) &&
          patch.size()==1 && patch.at("bursts")[0][0].number==burstLayer.at("bursts")[0][0].number &&
          patch.at("bursts")[0][1].number==128 && patch.at("bursts")[1][1].number==32);
    CHECK(burstPointPatch(burstLayer,0,true,{"0.123456789","160"},{"1","24"},patch,row) &&
          row==1 && patch.at("bursts").arr.size()==3 && patch.at("bursts")[1][0].number==1);
    CHECK(burstPointPatch(burstLayer,0,true,{"0.123456789","160"},{"0","16"},patch,row) && row==0);
    const auto oldBurstPatch=io::writeJson(patch);
    CHECK(!burstPointPatch(burstLayer,0,false,{"0.123456789","160"},{"1","foo"},patch,row) &&
          io::writeJson(patch)==oldBurstPatch);
    CHECK(!burstPointPatch(burstLayer,8,false,{"0","160"},{"1","16"},patch,row));
    CHECK(removeBurstPoint(burstLayer,0,patch) && patch.at("bursts").arr.size()==1);
    burstLayer.obj["bursts"]=patch.at("bursts");
    CHECK(removeBurstPoint(burstLayer,0,patch) && patch.at("bursts").arr.empty());
    CHECK(!removeBurstPoint(light,0,patch));
    CHECK(io::parseJson(R"({"kind":"particles"})",burstLayer));
    CHECK(burstPointPatch(burstLayer,-1,true,{"0","160"},{"0","160"},patch,row) &&
          row==0 && patch.at("bursts")[0][0].number==0 && patch.at("bursts")[0][1].number==160);
    Json maxBursts; maxBursts.type=Json::Type::Array;
    for (std::size_t index=0;index<fuhgame::project::EffectLayer::maxBursts;++index)
        maxBursts.arr.push_back(curveKey(double(index),16));
    burstLayer.obj["bursts"]=maxBursts;
    CHECK(!burstPointPatch(burstLayer,0,true,{"0","16"},{"0.5","16"},patch,row));
    Json ribbonLayer;
    CHECK(io::parseJson(R"({"kind":"trail","ribbon":{"points":[[-1,0.1234567890123,0],[1,0.5,0]],"width":0.2,"blend":"alpha"}})",ribbonLayer));
    CHECK(hasRibbonControls(ribbonLayer) && !hasRibbonControls(light));
    CHECK(ribbonPoints(light).arr.empty() && ribbonPoints(ribbonLayer).arr.size()==2);
    CHECK(defaultRibbonPatch().at("ribbon").at("points").arr.size()==2);
    CHECK(ribbonPointPatch(ribbonLayer,0,false,{"-1","0.123456789","0"},{"-1.0","0.123456789","0"},patch,row) && patch.obj.empty());
    CHECK(ribbonPointPatch(ribbonLayer,0,false,{"-1","0.123456789","0"},{"-2","0.123456789","0"},patch,row) &&
          patch.at("ribbon").at("points")[0][1].number==ribbonLayer.at("ribbon").at("points")[0][1].number);
    CHECK(ribbonPointPatch(ribbonLayer,0,true,{"-1","0.123456789","0"},{"0","1.6","0"},patch,row) &&
          row==1 && patch.at("ribbon").at("points")[1][1].number==1.6 &&
          patch.at("ribbon").at("points")[2][0].number==1);
    const auto oldRibbonPatch=io::writeJson(patch);
    CHECK(!ribbonPointPatch(ribbonLayer,0,false,{"-1","0.123456789","0"},{"bad","1","0"},patch,row) &&
          io::writeJson(patch)==oldRibbonPatch);
    CHECK(!removeRibbonPoint(ribbonLayer,0,patch));
    ribbonLayer.obj["ribbon"]=patch.at("ribbon");
    CHECK(removeRibbonPoint(ribbonLayer,1,patch) && patch.at("ribbon").at("points").arr.size()==2);
    CHECK(ribbonWidthPatch(ribbonLayer,"0.2","0.35",patch) && patch.at("ribbon").at("width").number==.35 &&
          patch.at("ribbon").at("points").arr.size()==3);
    CHECK(ribbonWidthPatch(ribbonLayer,"0.2","0.20",patch) && patch.obj.empty());
    CHECK(ribbonBlendPatch(ribbonLayer,"additive",patch) && patch.at("ribbon").at("blend").str=="additive");
    CHECK(ribbonBlendPatch(ribbonLayer,"alpha",patch) && patch.obj.empty());
    CHECK(!ribbonBlendPatch(ribbonLayer,"unknown",patch));
    CHECK(!ribbonPointPatch(light,0,false,{"0","0","0"},{"1","0","0"},patch,row));
    auto& maxPoints=ribbonLayer.obj["ribbon"].obj["points"].arr;
    maxPoints.resize(fuhgame::project::EffectRibbon::maxPoints,maxPoints.front());
    CHECK(!ribbonPointPatch(ribbonLayer,0,true,{"-1","0","0"},{"0","1","0"},patch,row));
    // The chooser shares the production classifier and only emits stable IDs.
    fuhgame::project::Manifest manifest;
    manifest.assets = {{"z","effects/z.PNG"}, {"texture","effects/spark.png"},
                       {"mesh","effects/triangle.glb"}, {"mesh2","effects/triangle.gltf"},
                       {"invalid","effects/other.json"}, {"sound","effects/boom.wav"}};
    CHECK((referenceChoices(layer,manifest)==std::vector<std::string>{"texture","z"}));
    CHECK((referenceChoices(ribbonLayer,manifest)==std::vector<std::string>{"texture","z"}));
    CHECK((referenceChoices(mesh,manifest)==std::vector<std::string>{"mesh","mesh2"}));
    CHECK(referenceChoices(light,manifest).empty());
    Json decal;
    CHECK(io::parseJson(R"({"kind":"decal","asset":"texture"})",decal));
    CHECK((referenceChoices(decal,manifest)==std::vector<std::string>{"texture","z"}));
    CHECK(referenceChoices(fuhgame::project::EffectLayerKind::Decal,manifest)==referenceChoices(decal,manifest));
    CHECK(!referenceOptional(*referenceKind(decal)));
    CHECK(referencePatch(decal,manifest,"texture",patch) && patch.obj.empty());
    CHECK(!referencePatch(decal,manifest,"",patch) && patch.obj.empty());
    CHECK(!referencePatch(decal,manifest,"mesh",patch) && patch.obj.empty());
    CHECK(!referencePatch(decal,manifest,"sound",patch) && patch.obj.empty());
    CHECK(!referencePatch(decal,manifest,"missing",patch) && patch.obj.empty());
    CHECK(referencePatch(decal,manifest,"z",patch) && patch.at("asset").str=="z");
    CHECK(referencePatch(layer,manifest,"texture",patch) && patch.at("asset").str=="texture");
    layer.obj["asset"]=patch.at("asset");
    CHECK(referencePatch(layer,manifest,"texture",patch) && patch.obj.empty());
    CHECK(!referencePatch(layer,manifest,"mesh",patch) && patch.obj.empty());
    CHECK(!referencePatch(layer,manifest,"missing",patch) && patch.obj.empty());
    CHECK(referencePatch(layer,manifest,"",patch) && patch.contains("asset") && patch.at("asset").isNull());
    CHECK(!referencePatch(mesh,manifest,"",patch) && patch.at("asset").isNull());
    CHECK(referencePatch(mesh,manifest,"mesh",patch) && patch.at("asset").str=="mesh");
    CHECK(!referencePatch(light,manifest,"texture",patch));
    CHECK(referencePatch(ribbonLayer,manifest,"texture",patch) && patch.at("asset").str=="texture");
    std::cout << "Effect inspector numeric, palette, time, curve, burst, ribbon and asset patches: " << (failures ? "failed" : "passed") << '\n';
    return failures ? 1 : 0;
}
