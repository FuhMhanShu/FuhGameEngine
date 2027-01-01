#include <fuhgame/editor/effect_draft.hpp>
#include <fuhgame/project/effect_assets.hpp>
#include "../tools/editor/effect_inspector.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;

int main() {
    const auto root = fs::temp_directory_path() / ("fuhgame-draft-unit-" + std::to_string(std::random_device{}()));
    std::error_code ec;
    if (!fs::create_directory(root, ec)) return 1;
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); } } cleanup{root};
    project::Manifest manifest;
    manifest.projectId = "draft-unit"; manifest.name = "Draft unit"; manifest.engineVersion = "1";
    manifest.assets = {{"spark", "spark.vfx.json", {}, {}, {}}, {"other", "other.vfx.json", {}, {}, {}}};
    // Type checking is about the registered source extension. The import
    // catalog, not the editor patch, validates the actual decoded content.
    manifest.assets.push_back({"tex", "sprite.PNG", {}, {}, {}});
    manifest.assets.push_back({"model", "shape.glb", {}, {}, {}});
    manifest.assets.push_back({"data", "data.json", {}, {}, {}});
    manifest.assets.push_back({"tex2", "second.png", {}, {}, {}});
    for (const auto* path : {"sprite.PNG", "shape.glb", "data.json", "second.png"})
        std::ofstream(root / path) << "source fixture";
    project::EffectDefinition initial;
    initial.name = "Spark";
    project::EffectLayer layer; layer.id = "particles"; initial.layers.push_back(layer);
    std::string error;
    if (!project::saveManifest(root, manifest, error) ||
        !project::saveEffectDefinition(root, manifest, "spark", initial, error) ||
        !project::saveEffectDefinition(root, manifest, "other", initial, error)) {
        std::cerr << error << '\n'; return 1;
    }
    editor::EffectDraft draft;
    Json reply;
    const auto call = [&](const char* name, const std::string& text = "{}") {
        Json args;
        return fuhglgraphics::io::parseJson(text, args, &error) &&
               draft.call(root, manifest, name, args, reply, error);
    };
    const auto patch = [&](int size) {
        return call("effect_patch_layer", "{\"layer\":\"particles\",\"changes\":{\"size\":" +
                    std::to_string(size) + "}}");
    };
    int failures = 0;
    #define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << " (" << error << ")\n"; ++failures; } } while (0)
    CHECK(call("effect_open", R"({"asset":"spark"})") && !draft.dirty());
    using Kind = project::EffectLayerKind;
    const auto& texture = manifest.assets[2];
    const auto& meshAsset = manifest.assets[3];
    CHECK(project::isImportedEffectReferenceCompatible(Kind::Particles, texture));
    CHECK(project::isImportedEffectReferenceCompatible(Kind::Trail, texture));
    CHECK(project::isImportedEffectReferenceCompatible(Kind::Decal, texture));
    CHECK(!project::isImportedEffectReferenceCompatible(Kind::Light, texture));
    CHECK(!project::isImportedEffectReferenceCompatible(Kind::Mesh, texture));
    CHECK(project::isImportedEffectReferenceCompatible(Kind::Mesh, meshAsset));
    CHECK(!project::isImportedEffectReferenceCompatible(Kind::Particles, meshAsset));
    CHECK(!project::isImportedEffectReferenceCompatible(Kind::Particles, manifest.assets[4]));
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"asset":"model","size":2}})") &&
          *draft.definition() == initial && !draft.dirty());
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"asset":"data"}})"));
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"asset":"other"}})"));
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"asset":"tex"}})") &&
          draft.definition()->layers[0].assetId == "tex");
    const auto textured = *draft.definition();
    CHECK(call("effect_undo") && *draft.definition() == initial);
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"asset":"model"}})") &&
          *draft.definition() == initial);
    CHECK(call("effect_redo") && *draft.definition() == textured);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"asset":"tex"}})") &&
          *draft.definition() == textured);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"asset":null}})") &&
          *draft.definition() == initial);
    project::EffectDefinition onDiskReference;
    CHECK(project::loadEffectDefinition(root, manifest, "spark", onDiskReference, error) &&
          onDiskReference == initial);
    CHECK(call("effect_replace", R"({"definition":{"formatVersion":1,"name":"Mesh","duration":1,"layers":[{"id":"model","kind":"mesh","start":0,"end":1,"asset":"model"}]}})"));
    const auto meshDraft = *draft.definition();
    CHECK(!call("effect_patch_layer", R"({"layer":"model","changes":{"asset":null}})") &&
          *draft.definition() == meshDraft);
    CHECK(!call("effect_patch_layer", R"({"layer":"model","changes":{"asset":"tex"}})") &&
          *draft.definition() == meshDraft);
    CHECK(call("effect_close", R"({"discard":true})") && call("effect_open", R"({"asset":"spark"})"));
    CHECK(call("effect_replace", R"({"definition":{"formatVersion":1,"name":"Decal","duration":1,"layers":[{"id":"mark","kind":"decal","start":0,"end":1,"asset":"tex"}]}})"));
    const auto decalDraft = *draft.definition();
    CHECK(!call("effect_patch_layer", R"({"layer":"mark","changes":{"asset":null}})") &&
          *draft.definition() == decalDraft);
    CHECK(!call("effect_patch_layer", R"({"layer":"mark","changes":{"asset":"model","size":2}})") &&
          *draft.definition() == decalDraft);
    CHECK(call("effect_patch_layer", R"({"layer":"mark","changes":{"asset":"tex2"}})") &&
          draft.definition()->layers[0].assetId == "tex2");
    const auto reassignedDecal = *draft.definition();
    CHECK(call("effect_undo") && *draft.definition() == decalDraft);
    CHECK(call("effect_redo") && *draft.definition() == reassignedDecal);
    CHECK(project::loadEffectDefinition(root, manifest, "spark", onDiskReference, error) && onDiskReference == initial);
    CHECK(call("effect_close", R"({"discard":true})") && call("effect_open", R"({"asset":"spark"})"));
    // Timeline authoring never rescales/clips existing layers. Use a second
    // asset for the saved roundtrip so the rest of the draft tests are independent.
    CHECK(call("effect_open", R"({"asset":"other"})"));
    // A decal is a single atomic draft edit with a required, typed source ID.
    CHECK(!call("effect_add_layer", R"({"id":"mark","kind":"decal"})") && !draft.dirty());
    CHECK(!call("effect_add_layer", R"({"id":"mark","kind":"decal","asset":"model"})") && !draft.dirty());
    CHECK(!call("effect_add_layer", R"({"id":"mark","kind":"decal","asset":"missing"})") && !draft.dirty());
    CHECK(!call("effect_add_layer", R"({"id":"mark","kind":"decal","asset":null})") && !draft.dirty());
    CHECK(!call("effect_add_layer", R"({"id":"mark","kind":"decal","asset":""})") && !draft.dirty());
    CHECK(!call("effect_add_layer", R"({"id":"mark","kind":"light","asset":"tex"})") && !draft.dirty());
    CHECK(call("effect_add_layer", R"({"id":"mark","kind":"decal","asset":"tex"})") && draft.dirty());
    const auto marked = *draft.definition();
    CHECK(marked.layers.size() == 2 && marked.layers.back().kind == Kind::Decal &&
          marked.layers.back().assetId == "tex" && marked.layers.back().start == 0 &&
          marked.layers.back().end == marked.duration && marked.layers.back().size == 1);
    CHECK(!call("effect_add_layer", R"({"id":"mark","kind":"decal","asset":"tex"})") && *draft.definition() == marked);
    CHECK(call("effect_undo") && !draft.dirty());
    CHECK(!call("effect_add_layer", R"({"id":"mark","kind":"decal","asset":"data"})") && !draft.dirty());
    CHECK(call("effect_redo") && *draft.definition() == marked);
    CHECK(project::loadEffectDefinition(root, manifest, "other", onDiskReference, error) && onDiskReference == initial);
    CHECK(call("effect_save") && !draft.dirty() && call("effect_close", R"({"discard":false})"));
    CHECK(call("effect_open", R"({"asset":"other"})") && *draft.definition() == marked);
    CHECK(call("effect_remove_layer", R"({"layer":"mark"})") && call("effect_save") && !draft.dirty());
    CHECK(!call("effect_set_timeline", R"({"duration":0.5,"loop":true})") && !draft.dirty());
    CHECK(!call("effect_set_timeline", R"({"duration":601,"loop":false})"));
    CHECK(!call("effect_set_timeline", R"({"duration":1,"loop":1})"));
    CHECK(!call("effect_set_timeline", R"({"duration":1,"loop":true,"extra":0})"));
    CHECK(call("effect_set_timeline", R"({"duration":2.5,"loop":true})") &&
          draft.definition()->duration == 2.5 && draft.definition()->loop &&
          draft.definition()->layers == initial.layers);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"start":0.5,"end":2}})") &&
          draft.definition()->layers[0].start == 0.5 && draft.definition()->layers[0].end == 2);
    const auto timed = *draft.definition();
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"start":2}})") && *draft.definition() == timed);
    CHECK(!call("effect_set_timeline", R"({"duration":1.5,"loop":false})") && *draft.definition() == timed);
    CHECK(call("effect_undo") && draft.definition()->layers == initial.layers);
    CHECK(call("effect_set_timeline", R"({"duration":2.5,"loop":true})") && reply.at("canRedo").asBool());
    CHECK(call("effect_redo") && *draft.definition() == timed);
    project::EffectDefinition diskTiming;
    CHECK(project::loadEffectDefinition(root, manifest, "other", diskTiming, error) && diskTiming == initial);
    CHECK(call("effect_save") && !draft.dirty());
    CHECK(call("effect_close", R"({"discard":false})") && call("effect_open", R"({"asset":"other"})") &&
          *draft.definition() == timed);
    CHECK(call("effect_open", R"({"asset":"spark"})") && *draft.definition() == initial);
    // Static trail authoring uses the same validated replacement and patch history.
    CHECK(call("effect_replace", R"({"definition":{"formatVersion":1,"name":"Beam","duration":1,"layers":[{"id":"beam","kind":"trail","start":0,"end":1}]}})"));
    CHECK(call("effect_patch_layer", R"({"layer":"beam","changes":{"ribbon":{"points":[[0,0,0],[1,1,0]],"width":0.2,"blend":"alpha"}}})"));
    const auto ribbonDraft = *draft.definition();
    CHECK(ribbonDraft.layers[0].ribbon && ribbonDraft.layers[0].ribbon->width==.2);
    CHECK(!call("effect_patch_layer", R"({"layer":"beam","changes":{"ribbon":{"points":[[0,0,0]]}}})") && *draft.definition()==ribbonDraft);
    CHECK(call("effect_undo") && !draft.definition()->layers[0].ribbon);
    CHECK(call("effect_redo") && *draft.definition()==ribbonDraft);
    CHECK(call("effect_patch_layer", R"({"layer":"beam","changes":{"ribbon":null}})") && !draft.definition()->layers[0].ribbon);
    CHECK(call("effect_close", R"({"discard":true})") && call("effect_open", R"({"asset":"spark"})") && *draft.definition()==initial);
    // Structural operations share the same validation, atomic edit and history.
    const auto layerIds = [&]() {
        std::vector<std::string> ids;
        for (const auto& layer : reply.at("definition").at("layers").arr) ids.push_back(layer.at("id").str);
        return ids;
    };
    CHECK(!call("effect_add_layer", R"({"id":"particles","kind":"light"})") && !draft.dirty());
    CHECK(!call("effect_add_layer", R"({"id":"../x","kind":"light"})"));
    CHECK(!call("effect_add_layer", R"({"id":"mesh","kind":"mesh"})"));
    CHECK(call("effect_add_layer", R"({"id":"extra","kind":"light"})") && draft.dirty());
    const auto constantLight = *draft.definition();
    CHECK(call("effect_patch_layer", R"({"layer":"extra","changes":{"intensityCurve":[[0,0],[0.5,1],[1,0]]}})"));
    const auto curvedLight = *draft.definition();
    CHECK(curvedLight.layers[1].intensityCurve.size() == 3);
    CHECK(!call("effect_patch_layer", R"({"layer":"extra","changes":{"intensityCurve":[[0,0],[0,1],[1,0]]}})") &&
          *draft.definition() == curvedLight);
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"intensityCurve":[[0,1],[1,0]]}})") &&
          *draft.definition() == curvedLight);
    CHECK(call("effect_undo") && *draft.definition() == constantLight);
    CHECK(call("effect_redo") && *draft.definition() == curvedLight);
    CHECK(call("effect_patch_layer", R"({"layer":"extra","changes":{"intensityCurve":[]}})") &&
          *draft.definition() == constantLight);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"emissionCurve":[[0,0],[0.5,1],[1,0]]}})"));
    const auto curvedParticle = *draft.definition();
    CHECK(curvedParticle.layers[0].emissionCurve.size() == 3 && !curvedParticle.layers[0].emitter);
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"emissionCurve":[[0,0],[0,1],[1,0]]}})") &&
          *draft.definition() == curvedParticle);
    CHECK(!call("effect_patch_layer", R"({"layer":"extra","changes":{"emissionCurve":[]}})") &&
          *draft.definition() == curvedParticle);
    CHECK(call("effect_undo") && *draft.definition() == constantLight);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"emissionCurve":[]}})") && reply.at("canRedo").asBool());
    CHECK(call("effect_redo") && *draft.definition() == curvedParticle);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"emissionCurve":[]}})") &&
          *draft.definition() == constantLight);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"sizeOverLife":[[0,1],[0.5,0.25],[1,0]]}})"));
    const auto sizedParticle = *draft.definition();
    CHECK(sizedParticle.layers[0].sizeOverLife.size() == 3 && !sizedParticle.layers[0].emitter &&
          sizedParticle.layers[0].emissionCurve.empty());
    CHECK(!call("effect_patch_layer", R"({"layer":"extra","changes":{"sizeOverLife":[]}})") &&
          *draft.definition() == sizedParticle);
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"sizeOverLife":[[0,1],[0.5,1],[0.5000000000000001,0],[1,0]]}})") &&
          *draft.definition() == sizedParticle);
    CHECK(call("effect_undo") && *draft.definition() == constantLight);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"sizeOverLife":[]}})") && reply.at("canRedo").asBool());
    CHECK(call("effect_redo") && *draft.definition() == sizedParticle);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"sizeOverLife":[]}})") &&
          *draft.definition() == constantLight);
    // Actual GUI adapter output goes through the same authoritative draft
    // transaction; no independent recipe or validation path exists in the UI.
    const auto patchCurve = [&](const Json& changes) {
        return call("effect_patch_layer", "{\"layer\":\"extra\",\"changes\":" +
                    fuhglgraphics::io::writeJson(changes,0) + "}");
    };
    const auto lightSnapshot = [&]() { return reply.at("definition").at("layers")[1]; };
    Json curveChanges;
    std::size_t selectedPoint=0;
    CHECK(patchCurve(editor_effect::presetCurvePatch(lightSnapshot())) && *draft.definition() == curvedLight);
    CHECK(editor_effect::insertCurvePoint(lightSnapshot(),1,curveChanges,selectedPoint) &&
          selectedPoint == 2 && patchCurve(curveChanges));
    const auto insertedCurve = *draft.definition();
    CHECK(editor_effect::curvePointPatch(lightSnapshot(),selectedPoint,{"0.75","0.5"},{"0.25","0.5"},curveChanges) &&
          !patchCurve(curveChanges) && *draft.definition() == insertedCurve);
    CHECK(call("effect_inspect"));
    CHECK(editor_effect::curvePointPatch(lightSnapshot(),selectedPoint,{"0.75","0.5"},{"0.75","0.25"},curveChanges) &&
          patchCurve(curveChanges) && draft.definition()->layers[1].intensityCurve[2].factor == .25);
    const auto editedCurve = *draft.definition();
    CHECK(editor_effect::removeCurvePoint(lightSnapshot(),selectedPoint,curveChanges) &&
          patchCurve(curveChanges) && *draft.definition() == curvedLight);
    CHECK(call("effect_undo") && *draft.definition() == editedCurve);
    CHECK(call("effect_redo") && *draft.definition() == curvedLight);
    CHECK(patchCurve(editor_effect::constantCurvePatch(lightSnapshot())) && *draft.definition() == constantLight);
    const auto particleSnapshot = [&]() { return reply.at("definition").at("layers")[0]; };
    const auto patchEmission = [&](const Json& changes) {
        return call("effect_patch_layer", "{\"layer\":\"particles\",\"changes\":" +
                    fuhglgraphics::io::writeJson(changes,0) + "}");
    };
    CHECK(patchEmission(editor_effect::presetCurvePatch(particleSnapshot())));
    const auto rising = *draft.definition();
    CHECK(rising.layers[0].emissionCurve.size()==4 && rising.layers[1]==constantLight.layers[1] &&
          !rising.layers[0].emitter);
    CHECK(editor_effect::insertCurvePoint(particleSnapshot(),1,curveChanges,selectedPoint) &&
          selectedPoint==2 && patchEmission(curveChanges));
    const auto insertedEmission = *draft.definition();
    CHECK(editor_effect::curvePointPatch(particleSnapshot(),2,{"0.375","0.5"},{"0.125","0.5"},curveChanges) &&
          !patchEmission(curveChanges) && *draft.definition()==insertedEmission);
    CHECK(call("effect_inspect"));
    CHECK(editor_effect::curvePointPatch(particleSnapshot(),2,{"0.375","0.5"},{"0.375","0.25"},curveChanges) &&
          patchEmission(curveChanges) && draft.definition()->layers[0].emissionCurve[2].factor==.25);
    const auto editedEmission = *draft.definition();
    CHECK(editor_effect::removeCurvePoint(particleSnapshot(),2,curveChanges) &&
          patchEmission(curveChanges) && *draft.definition()==rising);
    CHECK(call("effect_undo") && *draft.definition()==editedEmission);
    CHECK(call("effect_redo") && *draft.definition()==rising);
    const auto sizeTarget=editor_effect::CurveTarget::ParticleSize;
    CHECK(patchEmission(editor_effect::presetCurvePatch(particleSnapshot(),sizeTarget)));
    const auto shrinking=*draft.definition();
    CHECK(shrinking.layers[0].sizeOverLife.size()==3 &&
          shrinking.layers[0].emissionCurve==rising.layers[0].emissionCurve &&
          shrinking.layers[1]==rising.layers[1]);
    CHECK(editor_effect::insertCurvePoint(particleSnapshot(),1,curveChanges,selectedPoint,sizeTarget) &&
          selectedPoint==2 && patchEmission(curveChanges));
    CHECK(editor_effect::curvePointPatch(particleSnapshot(),2,{"0.75","0.25"},{"0.75","0.125"},
          curveChanges,sizeTarget) && patchEmission(curveChanges));
    const auto sizedDraft=*draft.definition();
    CHECK(sizedDraft.layers[0].sizeOverLife[2].factor==.125 &&
          sizedDraft.layers[0].emissionCurve==rising.layers[0].emissionCurve);
    CHECK(call("effect_undo") && draft.definition()->layers[0].sizeOverLife[2].factor==.25);
    CHECK(call("effect_redo") && *draft.definition()==sizedDraft);
    const auto alphaTarget=editor_effect::CurveTarget::ParticleAlpha;
    CHECK(patchEmission(editor_effect::presetCurvePatch(particleSnapshot(),alphaTarget)));
    const auto fading=*draft.definition();
    CHECK(fading.layers[0].alphaOverLife.size()==3 &&
          fading.layers[0].sizeOverLife==sizedDraft.layers[0].sizeOverLife &&
          fading.layers[0].emissionCurve==sizedDraft.layers[0].emissionCurve &&
          fading.layers[1]==sizedDraft.layers[1]);
    CHECK(!call("effect_patch_layer", R"({"layer":"extra","changes":{"alphaOverLife":[]}})") &&
          *draft.definition()==fading);
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"alphaOverLife":[[0,1],[0.5,1],[0.5000000000000001,0],[1,0]]}})") &&
          *draft.definition()==fading);
    CHECK(call("effect_undo") && *draft.definition()==sizedDraft);
    CHECK(patchEmission(editor_effect::constantCurvePatch(particleSnapshot(),alphaTarget)) &&
          reply.at("canRedo").asBool() && *draft.definition()==sizedDraft);
    CHECK(call("effect_redo") && *draft.definition()==fading);
    CHECK(editor_effect::insertCurvePoint(particleSnapshot(),1,curveChanges,selectedPoint,alphaTarget) &&
          selectedPoint==2 && patchEmission(curveChanges));
    CHECK(editor_effect::curvePointPatch(particleSnapshot(),2,{"0.75","0.5"},{"0.75","0.25"},
          curveChanges,alphaTarget) && patchEmission(curveChanges));
    const auto alphaDraft=*draft.definition();
    CHECK(alphaDraft.layers[0].alphaOverLife[2].factor==.25 &&
          alphaDraft.layers[0].sizeOverLife==sizedDraft.layers[0].sizeOverLife);
    CHECK(call("effect_undo") && draft.definition()->layers[0].alphaOverLife[2].factor==.5);
    CHECK(call("effect_redo") && *draft.definition()==alphaDraft);
    const auto colorTarget=editor_effect::CurveTarget::ParticleColor;
    CHECK(patchEmission(editor_effect::presetCurvePatch(particleSnapshot(),colorTarget)));
    const auto tinted=*draft.definition();
    CHECK(tinted.layers[0].colorOverLife.size()==3 &&
          tinted.layers[0].alphaOverLife==alphaDraft.layers[0].alphaOverLife &&
          tinted.layers[0].sizeOverLife==alphaDraft.layers[0].sizeOverLife &&
          tinted.layers[0].emissionCurve==alphaDraft.layers[0].emissionCurve &&
          tinted.layers[1]==alphaDraft.layers[1]);
    CHECK(!call("effect_patch_layer", R"({"layer":"extra","changes":{"colorOverLife":[]}})") &&
          *draft.definition()==tinted);
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"colorOverLife":[[0,1,1,1],[1,1,2,1]]}})") &&
          *draft.definition()==tinted);
    CHECK(call("effect_undo") && *draft.definition()==alphaDraft);
    CHECK(patchEmission(editor_effect::constantCurvePatch(particleSnapshot(),colorTarget)) &&
          reply.at("canRedo").asBool() && *draft.definition()==alphaDraft);
    CHECK(call("effect_redo") && *draft.definition()==tinted);
    CHECK(editor_effect::insertCurvePoint(particleSnapshot(),1,curveChanges,selectedPoint,colorTarget) &&
          selectedPoint==2 && patchEmission(curveChanges));
    CHECK(editor_effect::curvePointPatch(particleSnapshot(),2,{"0.75","1"},{"0.75","0.625"},
          curveChanges,colorTarget,2) && patchEmission(curveChanges));
    const auto tintedDraft=*draft.definition();
    CHECK((tintedDraft.layers[0].colorOverLife[2].factor==std::array<double,3>{0,.625,1}) &&
          tintedDraft.layers[0].alphaOverLife==alphaDraft.layers[0].alphaOverLife);
    CHECK(call("effect_undo") && draft.definition()->layers[0].colorOverLife[2].factor[1]==1);
    CHECK(call("effect_redo") && *draft.definition()==tintedDraft);
    CHECK(patchEmission(editor_effect::constantCurvePatch(particleSnapshot(),colorTarget)) &&
          *draft.definition()==alphaDraft);
    CHECK(patchEmission(editor_effect::constantCurvePatch(particleSnapshot(),alphaTarget)) &&
          *draft.definition()==sizedDraft);
    CHECK(patchEmission(editor_effect::constantCurvePatch(particleSnapshot(),sizeTarget)) &&
          *draft.definition()==rising);
    CHECK(patchEmission(editor_effect::constantCurvePatch(particleSnapshot())) && *draft.definition()==constantLight);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"bursts":[[0,16],[0.5,160]]}})"));
    const auto burstDraft=*draft.definition();
    CHECK(burstDraft.layers[0].bursts.size()==2 && burstDraft.layers[0].bursts[1].count==160 &&
          burstDraft.layers[1]==constantLight.layers[1]);
    CHECK(!call("effect_patch_layer", R"({"layer":"extra","changes":{"bursts":[]}})") &&
          *draft.definition()==burstDraft);
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"bursts":[[0,2.5]]}})") &&
          *draft.definition()==burstDraft);
    CHECK(!call("effect_patch_layer", R"({"layer":"particles","changes":{"end":0.5}})") &&
          *draft.definition()==burstDraft);
    CHECK(call("effect_undo") && *draft.definition()==constantLight);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"bursts":[]}})") &&
          reply.at("canRedo").asBool() && *draft.definition()==constantLight);
    CHECK(call("effect_redo") && *draft.definition()==burstDraft);
    CHECK(call("effect_patch_layer", R"({"layer":"particles","changes":{"bursts":[]}})") &&
          *draft.definition()==constantLight);
    // The GUI adapter submits the same patch as MCP; including invalid
    // values, no-op redo preservation, and removing the final event.
    int burstRow=-1;
    Json burstEdit;
    CHECK(editor_effect::burstPointPatch(particleSnapshot(),-1,true,{"0","160"},{"0.5","160"},burstEdit,burstRow) &&
          patchEmission(burstEdit) && burstRow==0);
    CHECK(editor_effect::burstPointPatch(particleSnapshot(),0,true,{"0.5","160"},{"0.25","48"},burstEdit,burstRow) &&
          patchEmission(burstEdit) && burstRow==0);
    const auto authoredBursts=*draft.definition();
    CHECK(authoredBursts.layers[0].bursts[0].seconds==.25 && authoredBursts.layers[0].bursts[1].seconds==.5);
    CHECK(editor_effect::burstPointPatch(particleSnapshot(),0,false,{"0.25","48"},{"0.5","48"},burstEdit,burstRow) &&
          !patchEmission(burstEdit) && *draft.definition()==authoredBursts);
    CHECK(editor_effect::burstPointPatch(particleSnapshot(),0,false,{"0.25","48"},{"0.25","1.5"},burstEdit,burstRow) &&
          !patchEmission(burstEdit) && *draft.definition()==authoredBursts);
    CHECK(editor_effect::burstPointPatch(particleSnapshot(),0,false,{"0.25","48"},{"0.25","64"},burstEdit,burstRow) &&
          patchEmission(burstEdit) && draft.definition()->layers[0].bursts[0].count==64);
    CHECK(call("effect_undo") && *draft.definition()==authoredBursts);
    CHECK(editor_effect::burstPointPatch(particleSnapshot(),0,false,{"0.25","48"},{"0.25","48.0"},burstEdit,burstRow) &&
          burstEdit.obj.empty());
    CHECK(call("effect_redo") && draft.definition()->layers[0].bursts[0].count==64);
    CHECK(editor_effect::removeBurstPoint(particleSnapshot(),0,burstEdit) && patchEmission(burstEdit));
    CHECK(editor_effect::removeBurstPoint(particleSnapshot(),0,burstEdit) && patchEmission(burstEdit) &&
          *draft.definition()==constantLight);
    CHECK(call("effect_move_layer", R"({"layer":"extra","index":0})") &&
          layerIds() == (std::vector<std::string>{"extra","particles"}));
    CHECK(!call("effect_move_layer", R"({"layer":"extra","index":1.5})"));
    CHECK(!call("effect_move_layer", R"({"layer":"extra","index":-1})"));
    CHECK(!call("effect_move_layer", R"({"layer":"extra","index":2})"));
    CHECK(!call("effect_remove_layer", R"({"layer":"missing"})"));
    CHECK(call("effect_undo") && layerIds() == (std::vector<std::string>{"particles","extra"}));
    CHECK(call("effect_move_layer", R"({"layer":"extra","index":1})") && reply.at("canRedo").asBool());
    CHECK(call("effect_redo") && layerIds() == (std::vector<std::string>{"extra","particles"}));
    CHECK(call("effect_remove_layer", R"({"layer":"extra"})") && !draft.dirty());
    CHECK(call("effect_remove_layer", R"({"layer":"particles"})") && layerIds().empty());
    CHECK(call("effect_add_layer", R"({"id":"beam","kind":"trail"})") && layerIds() == (std::vector<std::string>{"beam"}));
    const auto beam = *draft.definition();
    CHECK(beam.layers[0].kind == project::EffectLayerKind::Trail && beam.layers[0].ribbon &&
          *beam.layers[0].ribbon == project::starterEffectRibbon() &&
          beam.layers[0].start == 0 && beam.layers[0].end == beam.duration &&
          beam.layers[0].size == 1 && beam.layers[0].assetId.empty());
    CHECK(!call("effect_add_layer", R"({"id":"beam","kind":"trail"})") && *draft.definition() == beam);
    CHECK(call("effect_undo") && layerIds().empty());
    CHECK(call("effect_redo") && *draft.definition() == beam);
    CHECK(call("effect_undo") && layerIds().empty());
    CHECK(call("effect_add_layer", R"({"id":"new","kind":"particles"})") && layerIds() == (std::vector<std::string>{"new"}));
    CHECK(call("effect_undo") && layerIds().empty());
    CHECK(call("effect_undo") && !draft.dirty());
    for (std::size_t n = 1; n < project::EffectDefinition::maxLayers; ++n)
        CHECK(call("effect_add_layer", "{\"id\":\"new-" + std::to_string(n) + "\",\"kind\":\"light\"}"));
    CHECK(layerIds().size() == project::EffectDefinition::maxLayers);
    CHECK(!call("effect_add_layer", R"({"id":"overflow","kind":"light"})") &&
          layerIds().size() == project::EffectDefinition::maxLayers);
    project::EffectDefinition unchanged;
    CHECK(project::loadEffectDefinition(root, manifest, "spark", unchanged, error) && unchanged == initial);
    CHECK(call("effect_close", R"({"discard":true})") && call("effect_open", R"({"asset":"spark"})"));
    CHECK(patch(2) && draft.dirty());
    CHECK(!call("effect_open", R"({"asset":"other"})") && !call("effect_close", R"({"discard":false})"));
    CHECK(!patch(0) && !call("effect_patch_layer", R"({"layer":"particles","changes":{"asset":"missing"}})"));
    CHECK(call("effect_undo") && !draft.dirty());
    CHECK(patch(1) && reply.at("canRedo").asBool(false)); // no-op retains redo
    CHECK(call("effect_redo") && draft.dirty());
    CHECK(patch(3) && call("effect_undo") && patch(4) && !reply.at("canRedo").asBool(true));
    for (int size = 5; size < 45; ++size) CHECK(patch(size));
    for (std::size_t step = 0; step < editor::EffectDraft::historyLimit; ++step) CHECK(call("effect_undo"));
    CHECK(!call("effect_undo"));
    for (std::size_t step = 0; step < editor::EffectDraft::historyLimit; ++step) CHECK(call("effect_redo"));
    CHECK(!call("effect_redo"));
    project::EffectDefinition fromDisk;
    CHECK(project::loadEffectDefinition(root, manifest, "spark", fromDisk, error) && fromDisk == initial);
    CHECK(call("effect_save") && !draft.dirty());
    CHECK(project::loadEffectDefinition(root, manifest, "spark", fromDisk, error) && fromDisk.layers[0].size == 44);
    CHECK(patch(45));
    { std::ofstream out(root / "spark.vfx.json", std::ios::binary | std::ios::app); out << '\n'; }
    CHECK(!call("effect_save") && draft.dirty());
    CHECK(call("effect_close", R"({"discard":true})") && !draft.dirty());
    CHECK(call("effect_open", R"({"asset":"spark"})") && patch(46));
    project::Manifest changed = manifest; changed.assets[0].path = "external.vfx.json";
    CHECK(project::saveManifest(root, changed, error));
    CHECK(!call("effect_save") && !fs::exists(root / "external.vfx.json"));
    CHECK(project::saveManifest(root, manifest, error));
    CHECK(call("effect_close", R"({"discard":true})"));
    std::cout << (failures ? "Effect draft failed" : "Effect draft: validation, bounded history, no-op/redo, persistence and conflicts passed") << '\n';
    return failures ? 1 : 0;
}
