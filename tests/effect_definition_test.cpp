#include <fuhgame/project/effect_definition.hpp>
#include <fuhgame/runtime/effect_playback.hpp>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

using namespace fuhgame::project;
using fuhgame::runtime::EffectPlayback;
namespace fs = std::filesystem;

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; \
} } while (0)

const char* recipe = R"({
    "formatVersion":1,"name":"Funkenschlag","duration":3,"layers":[
        {"id":"charge","kind":"particles","start":0,"end":1,"intensity":2,"size":0.5,"color":[1,0.3,0.1,1]},
        {"id":"light","kind":"light","start":0.5,"end":2},
        {"id":"trail","kind":"trail","start":1,"end":2,"asset":"image"},
        {"id":"wave","kind":"mesh","start":2,"end":3,"asset":"mesh"},
        {"id":"mark","kind":"decal","start":2,"end":3,"asset":"image"},
        {"id":"sound","kind":"sound","start":2,"end":2.5,"asset":"hit"}
    ]})";

struct TestDirectory {
    fs::path path;
    ~TestDirectory() {
        if (!path.empty()) { std::error_code ignored; fs::remove_all(path, ignored); }
    }
};

bool makeDirectory(TestDirectory& directory) {
    for (int attempt = 0; attempt < 100; ++attempt) {
        const auto candidate = fs::temp_directory_path() /
            ("fuhgame-effect-definition-test-" + std::to_string(attempt));
        std::error_code ec;
        if (fs::create_directory(candidate, ec)) { directory.path = candidate; return true; }
        if (ec && ec != std::errc::file_exists) return false;
    }
    return false;
}

void documentChecks() {
    EffectDefinition effect;
    std::string error, encoded;
    CHECK(decodeEffectDefinition(recipe, effect, error) && error.empty());
    CHECK(effect.name == "Funkenschlag" && effect.layers.size() == 6);
    if (effect.layers.size() != 6) return;
    CHECK(effect.layers[0].kind == EffectLayerKind::Particles);
    CHECK(effect.layers[0].color[1] == 0.3 && effect.layers[0].intensity == 2);
    CHECK(effect.layers[1].size == 1 && effect.layers[1].assetId.empty());
    CHECK(encodeEffectDefinition(effect, encoded, error));
    EffectDefinition again;
    std::string roundtrip;
    CHECK(decodeEffectDefinition(encoded, again, error) && again == effect);
    CHECK(encodeEffectDefinition(again, roundtrip, error) && roundtrip == encoded);

    const auto rejects = [&](const std::string& json) {
        CHECK(!decodeEffectDefinition(json, again, error) && !error.empty() && again == effect);
    };
    rejects("{");
    rejects(std::string(EffectDefinition::maxDocumentBytes + 1, ' '));
    rejects(R"({"formatVersion":2,"name":"X","duration":1,"layers":[]})");
    rejects(R"({"formatVersion":1,"name":"X","\u006eame":"Y","duration":1,"layers":[]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[],"unknown":true})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"loop":1,"layers":[]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"unknown","start":0,"end":1}]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"light","start":0,"start":0,"end":1}]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"light","start":0,"end":1,"extra":1}]})");
    for (const std::string kind : {"fire", "haze"}) { // no file, no curve, a size a renderer can march through
        const auto burning = [&](const std::string& more) {
            return R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":")" + kind + R"(","start":0,"end":1)" + more + "}]}";
        };
        EffectDefinition fire, again; std::string text, problem;
        CHECK(decodeEffectDefinition(burning(R"(,"intensity":2,"size":1.4)"), fire, problem) && effectLayerKindName(fire.layers[0].kind) == kind);
        CHECK(encodeEffectDefinition(fire, text, problem) && decodeEffectDefinition(text, again, problem) && again == fire);
        rejects(burning(R"(,"intensity":11)"));
        rejects(burning(R"(,"size":31)"));
        rejects(burning(R"(,"size":0.05)"));
        rejects(burning(R"(,"asset":"flame")"));
        rejects(burning(R"(,"intensityCurve":[[0,1],[1,0]])"));
    }
    { // a shake: strength 0..1, no file, no curve
        const auto shake = [](const std::string& more) {
            return R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"shake","start":0,"end":1)" + more + "}]}";
        };
        EffectDefinition nudge; std::string text, problem;
        CHECK(decodeEffectDefinition(shake(R"(,"intensity":0.5,"size":12)"), nudge, problem) && nudge.layers[0].kind == EffectLayerKind::Shake);
        EffectDefinition again;
        CHECK(encodeEffectDefinition(nudge, text, problem) && decodeEffectDefinition(text, again, problem) && again == nudge);
        rejects(shake(R"(,"intensity":1.5)"));
        rejects(shake(R"(,"asset":"boom")"));
        rejects(shake(R"(,"intensityCurve":[[0,1],[1,0]])"));
    }
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"particles","start":0,"end":1,"color":[1,0,1]}]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"particles","start":0,"end":1,"asset":""}]})");
    const auto emitterDocument = [](const std::string& kind, const std::string& emitter) {
        return R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":")" +
            kind + R"(","start":0,"end":1,"emitter":)" + emitter + "}]}";
    };
    EffectDefinition specialized;
    CHECK(decodeEffectDefinition(emitterDocument("particles",
        R"({"spawnBox":[1,2,3],"direction":[0,-1,0],"rate":120,"speed":5,"spread":0.2,"lifetime":0.5,"grow":0,"gravity":-8,"wind":[1,0,2],"drag":0.1,"blend":"alpha","temperature":2000,"streak":0.02})"),
        specialized, error));
    CHECK(specialized.layers.size() == 1 && specialized.layers[0].emitter.has_value());
    if (specialized.layers.size() == 1 && specialized.layers[0].emitter) {
        const auto& emitter = *specialized.layers[0].emitter;
        CHECK(emitter.spawnBox[2] == 3 && emitter.direction[1] == -1 && emitter.rate == 120);
        CHECK(emitter.speed == 5 && emitter.spread == 0.2 && emitter.lifetime == 0.5 && emitter.grow == 0);
        CHECK(emitter.gravity == -8 && emitter.wind[2] == 2 && emitter.drag == 0.1);
        CHECK(emitter.blend == EffectBlend::Alpha && emitter.temperature == 2000 && emitter.streak == 0.02);
        CHECK(encodeEffectDefinition(specialized, roundtrip, error));
        EffectDefinition decoded;
        CHECK(decodeEffectDefinition(roundtrip, decoded, error) && decoded == specialized);
        auto invalid = specialized;
        invalid.layers[0].emitter->rate = std::numeric_limits<double>::quiet_NaN();
        CHECK(!validateEffectDefinition(invalid, error));
        invalid = specialized;
        invalid.layers[0].emitter->blend = static_cast<EffectBlend>(99);
        CHECK(!validateEffectDefinition(invalid, error));
    }
    CHECK(!effect.layers[0].emitter);
    EffectDefinition defaults;
    CHECK(decodeEffectDefinition(emitterDocument("particles", "{}"), defaults, error));
    CHECK(defaults.layers.size() == 1 && defaults.layers[0].emitter == EffectEmitterParameters{});
    for (const char* invalid : {
        "null", "[]", R"({"unknown":1})", R"({"rate":"80"})", R"({"rate":1001})",
        R"({"rate":1,"rate":2})", R"({"direction":[0,0,0]})", R"({"direction":[1,0]})",
        R"({"spawnBox":[-1,0,0]})", R"({"wind":[0,"x",0]})", R"({"lifetime":0})",
        R"({"temperature":500})", R"({"blend":"multiply"})", R"({"flame":1})",
        R"({"flame":true,"streak":0.02})", R"({"drag":-1})",
        R"({"heat":1})", R"({"volume":21})", R"({"volume":6,"flame":true})", R"({"volume":6,"streak":0.02})"})
        rejects(emitterDocument("particles", invalid));
    rejects(emitterDocument("light", "{}"));
    const auto rejectsValue = [&](auto change) {
        auto invalid = effect;
        change(invalid);
        std::string preserved = encoded;
        CHECK(!encodeEffectDefinition(invalid, preserved, error) && preserved == encoded && !error.empty());
    };
    rejectsValue([](auto& e) { e.duration = std::numeric_limits<double>::infinity(); });
    rejectsValue([](auto& e) { e.duration = 0.0; });
    rejectsValue([](auto& e) { e.name = " "; });
    rejectsValue([](auto& e) { e.layers[0].id = e.layers[1].id; });
    rejectsValue([](auto& e) { e.layers[0].start = -1; });
    rejectsValue([](auto& e) { e.layers[0].end = e.duration + 1; });
    rejectsValue([](auto& e) { e.layers[0].end = 0; });
    rejectsValue([](auto& e) { e.layers[0].size = std::numeric_limits<double>::quiet_NaN(); });
    rejectsValue([](auto& e) { e.layers[0].color[3] = 2; });
    rejectsValue([](auto& e) { e.layers[0].intensity = -1; });
    rejectsValue([](auto& e) { e.layers[0].kind = static_cast<EffectLayerKind>(-1); });
    rejectsValue([](auto& e) { e.layers[1].assetId = "image"; });
    rejectsValue([](auto& e) { e.layers[3].assetId.clear(); });
    rejectsValue([](auto& e) { e.layers[2].assetId = "../relative/path"; });
    rejectsValue([](auto& e) { e.layers.resize(EffectDefinition::maxLayers + 1); });
}

void intensityCurveChecks() {
    EffectDefinition original, curved, decoded;
    std::string error, encoded;
    CHECK(decodeEffectDefinition(recipe, original, error));
    curved = original;
    auto& light = curved.layers[1];
    CHECK(sampleIntensityCurve(light, 1.25) == 1.0);
    light.intensityCurve = {{0, 0}, {0.5, 1}, {1, 0}};
    CHECK(validateEffectDefinition(curved, error) && !(curved == original));
    CHECK(encodeEffectDefinition(curved, encoded, error));
    CHECK(decodeEffectDefinition(encoded, decoded, error) && decoded == curved);
    CHECK(sampleIntensityCurve(light, 0) == 0 && sampleIntensityCurve(light, 0.5) == 0);
    CHECK(sampleIntensityCurve(light, 0.875) == 0.5);
    CHECK(sampleIntensityCurve(light, 1.25) == 1);
    CHECK(sampleIntensityCurve(light, 1.625) == 0.5);
    CHECK(sampleIntensityCurve(light, 2) == 0 && sampleIntensityCurve(light, 3) == 0);
    const auto document = [](const std::string& kind, const std::string& curve) {
        return R"({"formatVersion":1,"name":"Pulse","duration":1,"layers":[{"id":"a","kind":")" +
               kind + R"(","start":0,"end":1,"intensityCurve":)" + curve + "}]}";
    };
    for (const char* invalid : {
        "null", "{}", "[0,1]", "[[0,1]]", "[[0,1],[0,0],[1,1]]",
        "[[0,1],[0.8,1],[0.5,1],[1,1]]", "[[0.1,1],[1,1]]",
        "[[0,1],[0.9,1]]", "[[0,-0.1],[1,1]]", "[[0,1],[1,1.1]]",
        "[[0,true],[1,0]]", "[[0,1,1],[1,0]]", "[[0,1],[1,1],[1,0]]"})
        CHECK(!decodeEffectDefinition(document("light", invalid), decoded, error) && decoded == curved);
    CHECK(!decodeEffectDefinition(document("particles", "[[0,1],[1,0]]"), decoded, error) && decoded == curved);
    CHECK(!decodeEffectDefinition(document("particles", "[]"), decoded, error) && decoded == curved);
    const auto rejectsValue = [&](const EffectDefinition& invalid) {
        std::string preserved = encoded;
        CHECK(!encodeEffectDefinition(invalid, preserved, error) && preserved == encoded);
    };
    auto invalid = curved;
    invalid.layers[1].intensityCurve[1].factor = std::numeric_limits<double>::quiet_NaN();
    rejectsValue(invalid);
    invalid = curved;
    invalid.layers[0].intensityCurve = light.intensityCurve;
    rejectsValue(invalid);
    invalid = curved;
    auto& keys = invalid.layers[1].intensityCurve;
    keys.clear();
    for (std::size_t index = 0; index < EffectLayer::maxCurveKeys; ++index)
        keys.push_back({double(index) / double(EffectLayer::maxCurveKeys - 1), 0.5});
    CHECK(validateEffectDefinition(invalid, error));
    keys.insert(keys.begin() + 1, {0.001, 0.5});
    rejectsValue(invalid);
    CHECK(decodeEffectDefinition(document("light", "[]"), decoded, error));
    CHECK(decoded.layers[0].intensityCurve.empty());
    CHECK(encodeEffectDefinition(decoded, encoded, error) && encoded.find("intensityCurve") == std::string::npos);
}

void emissionCurveChecks() {
    EffectDefinition original, curved, decoded;
    std::string error, encoded;
    CHECK(decodeEffectDefinition(recipe, original, error));
    curved = original;
    auto& particle = curved.layers[0];
    particle.start = 0.5; particle.end = 2;
    CHECK(sampleEmissionCurve(particle, 1.25) == 1.0);
    particle.emissionCurve = {{0, 0}, {0.5, 1}, {1, 0}};
    CHECK(validateEffectDefinition(curved, error) && !(curved == original));
    CHECK(encodeEffectDefinition(curved, encoded, error));
    CHECK(decodeEffectDefinition(encoded, decoded, error) && decoded == curved);
    CHECK(sampleEmissionCurve(particle, 0) == 0 && sampleEmissionCurve(particle, 0.5) == 0);
    CHECK(sampleEmissionCurve(particle, 0.875) == 0.5);
    CHECK(sampleEmissionCurve(particle, 1.25) == 1);
    CHECK(sampleEmissionCurve(particle, 1.625) == 0.5);
    CHECK(sampleEmissionCurve(particle, 2) == 0 && sampleEmissionCurve(particle, 3) == 0);
    const auto document = [](const std::string& kind, const std::string& curve) {
        return R"({"formatVersion":1,"name":"Pulse","duration":1,"layers":[{"id":"a","kind":")" +
               kind + R"(","start":0,"end":1,"emissionCurve":)" + curve + "}]}";
    };
    for (const char* invalid : {
        "null", "{}", "[0,1]", "[[0,1]]", "[[0,1],[0,0],[1,1]]",
        "[[0,1],[0.8,1],[0.5,1],[1,1]]", "[[0.1,1],[1,1]]",
        "[[0,1],[0.9,1]]", "[[0,-0.1],[1,1]]", "[[0,1],[1,1.1]]",
        "[[0,true],[1,0]]", "[[0,1,1],[1,0]]", "[[0,1],[1,1],[1,0]]"})
        CHECK(!decodeEffectDefinition(document("particles", invalid), decoded, error) && decoded == curved);
    CHECK(!decodeEffectDefinition(document("light", "[[0,1],[1,0]]"), decoded, error) && decoded == curved);
    CHECK(!decodeEffectDefinition(document("light", "[]"), decoded, error) && decoded == curved);
    const auto rejectsValue = [&](const EffectDefinition& invalid) {
        std::string preserved = encoded;
        CHECK(!encodeEffectDefinition(invalid, preserved, error) && preserved == encoded);
    };
    auto invalid = curved;
    invalid.layers[0].emissionCurve[1].factor = std::numeric_limits<double>::quiet_NaN();
    rejectsValue(invalid);
    invalid = curved;
    invalid.layers[1].emissionCurve = particle.emissionCurve;
    rejectsValue(invalid);
    invalid = curved;
    auto& keys = invalid.layers[0].emissionCurve;
    keys.clear();
    for (std::size_t index = 0; index < EffectLayer::maxCurveKeys; ++index)
        keys.push_back({double(index) / double(EffectLayer::maxCurveKeys - 1), 0.5});
    CHECK(validateEffectDefinition(invalid, error));
    keys.insert(keys.begin() + 1, {0.001, 0.5});
    rejectsValue(invalid);
    CHECK(decodeEffectDefinition(document("particles", "[]"), decoded, error));
    CHECK(decoded.layers[0].emissionCurve.empty());
    CHECK(encodeEffectDefinition(decoded, encoded, error) && encoded.find("emissionCurve") == std::string::npos);
}

void spawnBurstChecks() {
    EffectDefinition original, authored, decoded;
    std::string error, encoded;
    CHECK(decodeEffectDefinition(recipe, original, error));
    authored=original;
    authored.layers[0].bursts={{0,1},{.5,160},{.999,4096}};
    CHECK(validateEffectDefinition(authored,error) && !(authored==original));
    CHECK(encodeEffectDefinition(authored,encoded,error) &&
          decodeEffectDefinition(encoded,decoded,error) && decoded==authored);
    const auto document=[](const std::string& kind,const std::string& bursts) {
        return R"({"formatVersion":1,"name":"Burst","duration":2,"layers":[{"id":"a","kind":")" +
               kind + R"(","start":0.5,"end":1.5,"bursts":)" + bursts + "}]}";
    };
    for (const char* invalid : {
        "null", "{}", "[0,1]", "[[0]]", "[[0,1,2]]", "[[0,true]]", "[[false,1]]",
        "[[-0.1,1]]", "[[1,1]]", "[[0,0]]", "[[0,4097]]", "[[0,-1]]", "[[0,1.5]]",
        "[[0,1e100]]", "[[0.5,1],[0.5,2]]", "[[0.5,1],[0.25,2]]"})
        CHECK(!decodeEffectDefinition(document("particles",invalid),decoded,error) && decoded==authored);
    CHECK(!decodeEffectDefinition(document("light","[]"),decoded,error) && decoded==authored);
    CHECK(!decodeEffectDefinition(document("light","[[0,1]]"),decoded,error) && decoded==authored);
    auto invalid=authored;
    invalid.layers[0].bursts[0].seconds=std::numeric_limits<double>::quiet_NaN();
    std::string preserved=encoded;
    CHECK(!encodeEffectDefinition(invalid,preserved,error) && preserved==encoded);
    invalid=authored;
    invalid.layers[0].bursts[0].seconds=std::numeric_limits<double>::infinity();
    CHECK(!validateEffectDefinition(invalid,error));
    invalid=authored;
    invalid.layers[0].end=.5;
    CHECK(!validateEffectDefinition(invalid,error));
    invalid=authored;
    invalid.layers[1].bursts=authored.layers[0].bursts;
    CHECK(!validateEffectDefinition(invalid,error));
    invalid=authored;
    auto& many=invalid.layers[0].bursts;
    many.clear();
    for (std::size_t index=0;index<EffectLayer::maxBursts;++index)
        many.push_back({double(index)/32,1});
    CHECK(validateEffectDefinition(invalid,error));
    many.push_back({.75,1});
    CHECK(!encodeEffectDefinition(invalid,preserved,error) && preserved==encoded);
    CHECK(decodeEffectDefinition(document("particles","[]"),decoded,error) && decoded.layers[0].bursts.empty());
    CHECK(encodeEffectDefinition(decoded,encoded,error) && encoded.find("bursts")==std::string::npos);
}

void particleColorCurveChecks() {
    EffectDefinition original, curved, decoded;
    std::string error, encoded;
    CHECK(decodeEffectDefinition(recipe, original, error));
    curved=original;
    auto& keys=curved.layers[0].colorOverLife;
    keys={{0,{1,1,1}},{.5,{.25,.5,.75}},{1,{0,1,.5}}};
    CHECK(validateEffectDefinition(curved,error) && !(curved==original));
    CHECK(encodeEffectDefinition(curved,encoded,error) &&
          decodeEffectDefinition(encoded,decoded,error) && decoded==curved);
    const auto document=[](const std::string& kind,const std::string& curve) {
        return R"({"formatVersion":1,"name":"RGB","duration":1,"layers":[{"id":"a","kind":")" +
               kind + R"(","start":0,"end":1,"colorOverLife":)" + curve + "}]}";
    };
    for (const char* invalid : {
        "null", "{}", "[0,1]", "[[0,1,1,1]]", "[[0,1,1],[1,1,1,1]]",
        "[[0,1,1,1],[1,1,1,1,1]]", "[[0,1,true,1],[1,1,1,1]]",
        "[[0,1,-1,1],[1,1,1,1]]", "[[0,1,1,1],[1,1,1,1.1]]",
        "[[0.1,1,1,1],[1,1,1,1]]", "[[0,1,1,1],[0.9,1,1,1]]",
        "[[0,1,1,1],[0.5,1,1,1],[0.5,0,1,1],[1,0,1,1]]",
        "[[0,1,1,1],[0.8,1,1,1],[0.5,0,1,1],[1,0,1,1]]",
        "[[0,1,1,1],[0.5,1,1,1],[0.5000000000000001,0,1,1],[1,0,1,1]]",
        "[[0,1,1,1],[1e-40,1,1,1],[1,0,1,1]]"})
        CHECK(!decodeEffectDefinition(document("particles",invalid),decoded,error) && decoded==curved);
    CHECK(!decodeEffectDefinition(document("light","[]"),decoded,error) && decoded==curved);
    CHECK(!decodeEffectDefinition(document("light","[[0,1,1,1],[1,1,1,1]]"),decoded,error) && decoded==curved);
    auto invalid=curved;
    invalid.layers[0].colorOverLife[1].factor[2]=std::numeric_limits<double>::quiet_NaN();
    std::string preserved=encoded;
    CHECK(!encodeEffectDefinition(invalid,preserved,error) && preserved==encoded);
    invalid=curved;
    invalid.layers[1].colorOverLife=keys;
    CHECK(!encodeEffectDefinition(invalid,preserved,error) && preserved==encoded);
    invalid=curved;
    auto& many=invalid.layers[0].colorOverLife;
    many.clear();
    for (std::size_t index=0;index<EffectLayer::maxCurveKeys;++index)
        many.push_back({double(index)/double(EffectLayer::maxCurveKeys-1),{1,.5,0}});
    CHECK(validateEffectDefinition(invalid,error));
    many.insert(many.begin()+1,{.001,{1,1,1}});
    CHECK(!encodeEffectDefinition(invalid,preserved,error) && preserved==encoded);
    CHECK(decodeEffectDefinition(document("particles","[]"),decoded,error) &&
          decoded.layers[0].colorOverLife.empty());
    CHECK(encodeEffectDefinition(decoded,encoded,error) && encoded.find("colorOverLife")==std::string::npos);
}

void particleAgeCurveChecks(std::vector<EffectCurveKey> EffectLayer::* member, const char* field) {
    EffectDefinition original, curved, decoded;
    std::string error, encoded;
    CHECK(decodeEffectDefinition(recipe, original, error));
    curved = original;
    auto& particle = curved.layers[0];
    (particle.*member) = {{0, 1}, {0.5, 0.25}, {1, 0}};
    CHECK(validateEffectDefinition(curved, error) && !(curved == original));
    CHECK(encodeEffectDefinition(curved, encoded, error));
    CHECK(decodeEffectDefinition(encoded, decoded, error) && decoded == curved);
    CHECK(decoded.layers[0].emissionCurve.empty());
    const auto document = [field](const std::string& kind, const std::string& curve) {
        return R"({"formatVersion":1,"name":"Age","duration":1,"layers":[{"id":"a","kind":")" +
               kind + R"(","start":0,"end":1,")" + field + R"(":)" + curve + "}]}";
    };
    for (const char* invalid : {
        "null", "{}", "[0,1]", "[[0,1]]", "[[0,1],[0,0],[1,1]]",
        "[[0,1],[0.8,1],[0.5,1],[1,1]]", "[[0.1,1],[1,1]]",
        "[[0,1],[0.9,1]]", "[[0,-0.1],[1,1]]", "[[0,1],[1,1.1]]",
        "[[0,true],[1,0]]", "[[0,1,1],[1,0]]", "[[0,1],[1,1],[1,0]]",
        "[[0,1],[0.5000000000000001,1],[0.5000000000000002,0],[1,0]]",
        "[[0,1],[1e-40,1],[1,0]]", "[[0,1],[0.9999999999999999,1],[1,0]]"})
        CHECK(!decodeEffectDefinition(document("particles", invalid), decoded, error) && decoded == curved);
    CHECK(!decodeEffectDefinition(document("light", "[]"), decoded, error) && decoded == curved);
    CHECK(!decodeEffectDefinition(document("light", "[[0,1],[1,0]]"), decoded, error) && decoded == curved);
    const auto rejectsValue = [&](const EffectDefinition& invalid) {
        std::string preserved = encoded;
        CHECK(!encodeEffectDefinition(invalid, preserved, error) && preserved == encoded);
    };
    auto invalid = curved;
    (invalid.layers[0].*member)[1].factor = std::numeric_limits<double>::quiet_NaN();
    rejectsValue(invalid);
    invalid = curved;
    (invalid.layers[1].*member) = (particle.*member);
    rejectsValue(invalid);
    invalid = curved;
    auto& keys = (invalid.layers[0].*member);
    keys.clear();
    for (std::size_t index = 0; index < EffectLayer::maxCurveKeys; ++index)
        keys.push_back({double(index) / double(EffectLayer::maxCurveKeys - 1), 0.5});
    CHECK(validateEffectDefinition(invalid, error));
    keys.insert(keys.begin() + 1, {0.001, 0.5});
    rejectsValue(invalid);
    CHECK(decodeEffectDefinition(document("particles", "[]"), decoded, error));
    CHECK((decoded.layers[0].*member).empty());
    CHECK(encodeEffectDefinition(decoded, encoded, error) && encoded.find(field) == std::string::npos);
}

void projectChecks() {
    TestDirectory directory;
    CHECK(makeDirectory(directory));
    if (directory.path.empty()) return;
    const auto& root = directory.path;
    std::string error;
    Manifest manifest;
    manifest.projectId = "vfx-test"; manifest.name = "Effects"; manifest.engineVersion = "0.1";
    manifest.assets = {{"fire", "fire.vfx.json", {}, {}, {}},
                       {"image", "spark.png", {}, {}, {}},
                       {"mesh", "wave.glb", {}, {}, {}},
                       {"hit", "hit.wav", {}, {}, {}}};
    // Assets are references at this stage: the renderer/decoder does not run.
    for (const char* file : {"spark.png", "wave.glb", "hit.wav"}) std::ofstream(root / file) << "fixture";
    CHECK(assetCategory(manifest.assets[0]) == "effekte");
    CHECK(isEffectPath("FIRE.VFX.JSON") && !isEffectPath("vfx.json") && !isEffectPath("fire.vfx.json.bak"));
    EffectDefinition effect, loaded;
    CHECK(decodeEffectDefinition(recipe, effect, error));
    effect.layers[1].intensityCurve = {{0, 0.25}, {0.5, 1}, {1, 0}};
    effect.layers[0].emissionCurve = {{0, 0}, {0.5, 1}, {1, 0.5}};
    effect.layers[0].sizeOverLife = {{0, 1}, {0.5, 0.25}, {1, 0}};
    effect.layers[0].alphaOverLife = {{0, 0}, {0.5, 1}, {1, 0}};
    effect.layers[0].colorOverLife = {{0,{1,1,1}},{.5,{.25,.5,.75}},{1,{0,1,0}}};
    effect.layers[0].bursts = {{0,16},{.5,160}};
    CHECK(saveEffectDefinition(root, manifest, "fire", effect, error));
    CHECK(loadEffectDefinition(root, manifest, "fire", loaded, error) && loaded == effect);
    CHECK(validateEffectAssets(root, manifest, error));
    auto otherProject = manifest;
    otherProject.projectId = "other-project";
    CHECK(loadEffectDefinition(root, otherProject, "fire", loaded, error) && loaded == effect);
    auto invalid = effect;
    invalid.layers[2].assetId = "missing";
    CHECK(!saveEffectDefinition(root, manifest, "fire", invalid, error) && error.find("missing") != std::string::npos);
    CHECK(loadEffectDefinition(root, manifest, "fire", loaded, error) && loaded == effect);
    invalid = effect;
    invalid.layers[5].assetId = "image";
    CHECK(!saveEffectDefinition(root, manifest, "fire", invalid, error));
    invalid = effect;
    invalid.layers[2].assetId = "fire";
    CHECK(!saveEffectDefinition(root, manifest, "fire", invalid, error));
    CHECK(!loadEffectDefinition(root, manifest, "image", loaded, error) && loaded == effect);
    auto conflicting = manifest;
    conflicting.startLevel = "FIRE.VFX.JSON";
    CHECK(!saveEffectDefinition(root, conflicting, "fire", effect, error));
    fs::remove(root / "spark.png");
    CHECK(!validateEffectAssets(root, manifest, error));
    CHECK(!loadEffectDefinition(root, manifest, "fire", loaded, error) && loaded == effect);
    std::ofstream(root / "spark.png") << "restored";
    CHECK(validateEffectAssets(root, manifest, error));

    // Verify that the requested file's own schema is checked, not just existence.
    std::ofstream(root / "fire.vfx.json") << "{}";
    CHECK(!validateEffectAssets(root, manifest, error));
    CHECK(loaded == effect);
}

void ribbonChecks() {
    std::string error, encoded;
    EffectDefinition definition, roundtrip;
    CHECK(decodeEffectDefinition(recipe, definition, error));
    CHECK(!definition.layers[2].ribbon);
    definition.layers[2].ribbon = EffectRibbon{{{-1,0,0},{0,1,0},{1,0,0}}, .25, EffectBlend::Additive};
    CHECK(encodeEffectDefinition(definition, encoded, error));
    CHECK(decodeEffectDefinition(encoded, roundtrip, error) && roundtrip == definition);
    auto invalid = definition;
    invalid.layers[2].ribbon->points.resize(1);
    CHECK(!validateEffectDefinition(invalid, error));
    invalid = definition; invalid.layers[2].ribbon->points.resize(129);
    CHECK(!validateEffectDefinition(invalid, error));
    invalid = definition; invalid.layers[2].ribbon->points.assign(2, {0,0,0});
    CHECK(!validateEffectDefinition(invalid, error));
    invalid = definition; invalid.layers[2].ribbon->points[0][0] = 1001;
    CHECK(!validateEffectDefinition(invalid, error));
    invalid = definition; invalid.layers[2].ribbon->width = 0;
    CHECK(!validateEffectDefinition(invalid, error));
    invalid = definition; invalid.layers[2].ribbon->width = std::numeric_limits<double>::quiet_NaN();
    CHECK(!validateEffectDefinition(invalid, error));
    invalid = definition; invalid.layers[0].ribbon = invalid.layers[2].ribbon;
    CHECK(!validateEffectDefinition(invalid, error));
    auto moving = definition; // follows the movement, so no points
    moving.layers[2].ribbon = EffectRibbon{{}, .25, EffectBlend::Additive, .5};
    CHECK(encodeEffectDefinition(moving, encoded, error) && encoded.find("points") == std::string::npos);
    EffectDefinition again;
    CHECK(decodeEffectDefinition(encoded, again, error) && again == moving && !(again == definition));
    moving.layers[2].ribbon->seconds = 6; CHECK(!validateEffectDefinition(moving, error));
    moving.layers[2].ribbon->seconds = std::numeric_limits<double>::quiet_NaN(); CHECK(!validateEffectDefinition(moving, error));
    moving = definition; moving.layers[2].ribbon->seconds = .5; CHECK(!validateEffectDefinition(moving, error));
    CHECK(!decodeEffectDefinition(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"r","kind":"trail","start":0,"end":1,"ribbon":{"seconds":0}}]})", roundtrip, error) && roundtrip == definition);
    CHECK(!decodeEffectDefinition(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"r","kind":"trail","start":0,"end":1,"ribbon":{"points":[[0,0,0],[1,0,0]],"blend":"bad"}}]})", roundtrip, error) && roundtrip == definition);
}

void playbackChecks() {
    EffectDefinition effect;
    std::string error;
    CHECK(decodeEffectDefinition(recipe, effect, error));
    EffectPlayback playback;
    CHECK(!playback.playing() && !playback.layerActive(0));
    CHECK(playback.start(effect, error) && playback.playing() && playback.layerActive(0));
    CHECK(!playback.layerActive(1) && !playback.layerActive(100));
    CHECK(playback.advance(0.5) && playback.layerActive(0) && playback.layerActive(1));
    CHECK(playback.advance(0.5) && !playback.layerActive(0) && playback.layerActive(2));
    CHECK(playback.advance(1.0) && playback.layerActive(3) && playback.layerActive(4) && playback.layerActive(5));
    CHECK(!playback.advance(-1) && !playback.advance(std::numeric_limits<double>::infinity()) && playback.elapsed() == 2);
    auto invalid = effect;
    invalid.duration = 0;
    CHECK(!playback.start(invalid, error) && playback.playing() && playback.elapsed() == 2);
    CHECK(playback.advance(1.0) && !playback.playing() && playback.elapsed() == 3 && !playback.layerActive(3));
    CHECK(playback.advance(1.0) && playback.elapsed() == 3);

    effect.loop = true;
    CHECK(playback.start(effect, error));
    CHECK(playback.advance(6.5) && playback.elapsed() == 0.5 && playback.layerActive(0));
    CHECK(playback.advance(2.5) && playback.elapsed() == 0 && playback.layerActive(0) && !playback.layerActive(1));
    CHECK(playback.advance(std::numeric_limits<double>::max()) && std::isfinite(playback.elapsed()));
    CHECK(playback.elapsed() >= 0 && playback.elapsed() < effect.duration);
    playback.stop();
    CHECK(!playback.playing() && playback.elapsed() == 0 && !playback.layerActive(0));
    CHECK(playback.advance(20) && playback.elapsed() == 0);
}
} // namespace

int main() {
    documentChecks();
    intensityCurveChecks();
    emissionCurveChecks();
    particleAgeCurveChecks(&EffectLayer::sizeOverLife, "sizeOverLife");
    particleAgeCurveChecks(&EffectLayer::alphaOverLife, "alphaOverLife");
    particleColorCurveChecks();
    spawnBurstChecks();
    ribbonChecks();
    projectChecks();
    playbackChecks();
    if (failures) std::fprintf(stderr, "%d checks failed\n", failures);
    else std::puts("VFX definition, manifest assets and timeline checks passed");
    return failures ? 1 : 0;
}
