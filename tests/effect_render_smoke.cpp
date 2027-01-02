// Real GPU/CPU forward adapter smoke: opaque illumination, particle pixels,
// depth preservation, budget and stop/loop/slot-reuse cleanup.
#include <fuhgame/runtime/effect_particle_renderer.hpp>
#include <fuhgame/runtime/effect_mesh_draws.hpp>
#include <fuhgl/fuhgl.hpp>
#include <fuhgl/gl/state.hpp>
#include <fuhgl/render.hpp>
#include <fuhglgraphics/scene/scene.hpp>
#include <fuhglgraphics/assets/mesh_pack.hpp>

#include <cmath>
#include <iostream>

using namespace fuhgame::runtime;
using namespace fuhgame::project;
using namespace fuhgl;
using namespace fuhgl::math;
using namespace fuhgl::gl;

namespace {
constexpr int width = 320, height = 240;
constexpr float aspect = float(width) / height;
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (0)

std::vector<unsigned char> readColor() {
    std::vector<unsigned char> color(std::size_t(width) * height * 4);
    readPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
    return color;
}
std::vector<float> readDepth() {
    std::vector<float> depth(std::size_t(width) * height);
    readPixels(0, 0, width, height, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
    return depth;
}
std::size_t changedPixels(const std::vector<unsigned char>& before, const std::vector<unsigned char>& after) {
    std::size_t changed = 0;
    for (std::size_t pixel = 0; pixel < before.size(); pixel += 4)
        if (before[pixel] != after[pixel] || before[pixel+1] != after[pixel+1] || before[pixel+2] != after[pixel+2])
            ++changed;
    return changed;
}
}

int main() {
    Window window;
    if (!window.create("Effect renderer smoke", 64, 64)) return 1;
    render::ForwardRenderer renderer;
    if (!renderer.create()) return 1;
    Renderbuffer color, depth;
    Framebuffer target;
    if (!color.create() || !depth.create() || !target.create()) return 1;
    color.bind(); color.storage(GL_RGBA8, width, height);
    depth.bind(); depth.storage(GL_DEPTH_COMPONENT24, width, height);
    target.bind();
    target.attachRenderbuffer(Framebuffer::Attachment::Color0, color);
    target.attachRenderbuffer(Framebuffer::Attachment::Depth, depth);
    if (!target.isComplete()) return 1;

    FirstPersonCamera camera;
    camera.position = {0, 2.3f, 6};
    const auto direction = normalize(Vec3{0, 1, 0} - camera.position);
    camera.yaw = std::atan2(direction.x, -direction.z);
    camera.pitch = std::asin(direction.y);
    render::Mesh ground, base;
    render::shapes::quad(ground, 8.f, {0.24f, 0.25f, 0.29f});
    render::shapes::box(base, {0.6f, 0.16f, 0.6f}, {0.3f, 0.25f, 0.25f});
    std::vector<render::DrawItem> opaque = {
        {&ground, nullptr, rotateX(-kPi * .5f)}, {&base, nullptr, translate({0,.16f,0})}};
    renderer.setAmbient({.15f,.15f,.15f});
    renderer.setClearColor({.02f,.03f,.05f});
    const auto drawOpaque = [&] {
        target.bind(); depthMask(true);
        renderer.render(camera, opaque, width, height);
    };
    drawOpaque();
    const auto baseline = readColor();

    EffectParticleRenderer particles;
    EffectPool effects;
    std::string error;
    EffectDefinition definition;
    definition.name = "Embers";
    definition.duration = 2.0;
    definition.loop = true;
    definition.layers = {
        {"sparks", EffectLayerKind::Particles, 0, 2, {}, 2, 1.5, {1,.3,.05,.5}},
        {"glow", EffectLayerKind::Light, 0, 2, {}, 5, 1.2, {1,.3,.05,1}}};
    CHECK(effects.setSink(&particles) && effects.registerRecipe("embers", definition, error));
    // The loading-screen pool is idle, does not render, and reuses an existing
    // resource on the first actual effect rather than compiling it in that tick.
    {
        EffectParticleRenderer warmed;
        EffectPool warmEffects;
        CHECK(warmed.warmUp(3) == 3 && warmed.idleCount() == 3);
        CHECK(warmed.readyCount() == 0 && warmed.warmUp(3) == 3);
        CHECK(warmEffects.setSink(&warmed) && warmEffects.registerRecipe("warm", definition, error));
        EffectHandle handle;
        CHECK(warmEffects.start("warm", {}, handle, error) && warmEffects.advance(0.0));
        CHECK(warmed.createdCount() == 3 && warmed.reusedCount() == 1 && warmed.readyCount() == 1);
        warmEffects.clear();
        CHECK(warmed.idleCount() == 3 && warmed.readyCount() == 0);
    }
    EffectHandle first, second;
    CHECK(effects.start("embers", {-.7f,.5f,0}, first, error));
    for (int tick = 0; tick < 60; ++tick) CHECK(effects.advance(1.0/60));
    CHECK(particles.readyCount() == 1 && particles.failedCount() == 0);
    CHECK(particles.allocatedCount() == 1 && particles.createdCount() == 1 &&
          particles.idleCount() == 0 && particles.reusedCount() == 0);
    CHECK(appendEffectLights(effects, renderer.lights()) == 1);
    drawOpaque();
    const auto illuminated = readColor();
    CHECK(changedPixels(baseline, illuminated) > 100);
    const auto previousDepth = readDepth();
    CHECK(particles.draw(camera, aspect) == 1);
    CHECK(changedPixels(illuminated, readColor()) > 100);
    CHECK(readDepth() == previousDepth);
    CHECK(functions().glGetError() == GL_NO_ERROR);

    // Independent layers; explicit move updates point light and subsequent emissions.
    CHECK(effects.start("embers", {1,.5f,0}, second, error));
    CHECK(effects.move(second, {2,.5f,0}) && effects.advance(1.0/60));
    renderer.clearLights();
    CHECK(appendEffectLights(effects, renderer.lights()) == 2 && renderer.lights()[1].position.x == 2);
    CHECK(particles.readyCount() == 2);
    CHECK(effects.stop(first) && particles.readyCount() == 1);
    CHECK(particles.idleCount() == 1 && particles.allocatedCount() == 2);
    CHECK(!effects.move(first, {}));
    CHECK(effects.advance(2.0) && particles.readyCount() == 1); // loop restarts its resource
    CHECK(particles.createdCount() == 2 && particles.reusedCount() == 1);
    effects.clear();
    renderer.clearLights();
    CHECK(particles.readyCount() == 0 && appendEffectLights(effects, renderer.lights()) == 0);
    CHECK(particles.idleCount() == 2 && particles.allocatedCount() == 2);
    drawOpaque();
    CHECK(particles.draw(camera, aspect) == 0 && readColor() == baseline);
    CHECK(functions().glGetError() == GL_NO_ERROR);

    // Both specialized forward shader modes must render real pixels on the
    // compute path and CPU fallback, and must preserve opaque scene depth.
    auto specialized = definition;
    specialized.layers.resize(1); // no light: changed pixels are particles
    auto& emitter = specialized.layers[0].emitter.emplace();
    emitter.rate = 220; emitter.speed = 0.8; emitter.lifetime = 1.5;
    emitter.spawnBox = {.15, .05, .15}; emitter.grow = .12;
    emitter.flame = true; emitter.temperature = 2200;
    CHECK(effects.registerRecipe("flame", specialized, error));
    emitter.flame = false; emitter.temperature = 0; emitter.blend = EffectBlend::Alpha;
    emitter.wind = {.35, 0, 0}; emitter.grow = .3;
    specialized.layers[0].color = {.55, .6, .65, .65};
    CHECK(effects.registerRecipe("smoke", specialized, error));
    CHECK(effects.start("flame", {-.7f,.5f,0}, first, error));
    CHECK(effects.start("smoke", {.7f,.6f,0}, second, error));
    // A zero tick borrows both idle slots but cannot emit. Old particles
    // must not appear even when the new layer uses a different shader mode.
    CHECK(effects.advance(0.0));
    CHECK(particles.readyCount() == 2 && particles.createdCount() == 2 &&
          particles.reusedCount() == 3 && particles.idleCount() == 0);
    drawOpaque();
    CHECK(particles.draw(camera, aspect) == 2 && readColor() == baseline);
    for (int tick = 0; tick < 60; ++tick) CHECK(effects.advance(1.0/60));
    drawOpaque();
    const auto specializedDepth = readDepth();
    CHECK(particles.draw(camera, aspect) == 2);
    const auto combined = readColor();
    CHECK(changedPixels(baseline, combined) > 100 && readDepth() == specializedDepth);
    CHECK(effects.stop(second));
    drawOpaque();
    CHECK(particles.draw(camera, aspect) == 1);
    const auto flameOnly = readColor();
    CHECK(changedPixels(baseline, flameOnly) > 100 && changedPixels(flameOnly, combined) > 100);
    effects.clear();
    CHECK(functions().glGetError() == GL_NO_ERROR);

    // A loop repeats the same handle/seed and the same tick sequence.
    // Read back before emission at the exact boundary, then replay.
    CHECK(effects.start("flame", {-.7f,.5f,0}, first, error));
    for (int tick = 0; tick < 60; ++tick) CHECK(effects.advance(1.0/60));
    drawOpaque();
    CHECK(particles.draw(camera, aspect) == 1);
    const auto firstCycle = readColor();
    CHECK(changedPixels(baseline, firstCycle) > 100);
    double elapsed = 0.0;
    CHECK(effects.elapsed(first, elapsed) && effects.advance(specialized.duration - elapsed));
    drawOpaque();
    CHECK(particles.draw(camera, aspect) == 1 && readColor() == baseline);
    for (int tick = 0; tick < 60; ++tick) CHECK(effects.advance(1.0/60));
    drawOpaque();
    CHECK(particles.draw(camera, aspect) == 1 && readColor() == firstCycle);
    effects.clear();
    CHECK(particles.createdCount() == 2 && particles.idleCount() == 2);

    // A pure one-shot burst creates real framebuffer pixels at zero rate.
    // Reuse and a loop must not leave the previous generation's particles.
    auto burst=definition;
    burst.layers.resize(1);
    burst.layers[0].emissionCurve={{0,0},{1,0}};
    burst.layers[0].bursts={{.25,160}};
    CHECK(effects.registerRecipe("burst",burst,error) &&
          effects.start("burst",{-.7f,.5f,0},first,error));
    CHECK(effects.advance(.125));
    drawOpaque();
    CHECK(particles.draw(camera,aspect)==1 && readColor()==baseline);
    CHECK(effects.advance(.0625) && effects.advance(.0625));
    for (int tick = 0; tick < 4; ++tick) CHECK(effects.advance(.0625));
    drawOpaque();
    const auto burstDepth=readDepth();
    CHECK(particles.draw(camera,aspect)==1);
    const auto burstFrame=readColor();
    CHECK(changedPixels(baseline,burstFrame)>100 && readDepth()==burstDepth);
    CHECK(effects.advance(0));
    drawOpaque();
    CHECK(particles.draw(camera,aspect)==1 && readColor()==burstFrame);
    CHECK(effects.advance(1.5));
    drawOpaque();
    CHECK(particles.draw(camera,aspect)==1 && readColor()==baseline);
    CHECK(effects.advance(.125) && effects.advance(.0625) && effects.advance(.0625));
    for (int tick = 0; tick < 4; ++tick) CHECK(effects.advance(.0625));
    drawOpaque();
    CHECK(particles.draw(camera,aspect)==1 && readColor()==burstFrame);
    effects.clear();
    CHECK(particles.createdCount()==2 && particles.idleCount()==2 &&
          functions().glGetError()==GL_NO_ERROR);

    // A static path uses the current pool position, preserves depth and vanishes
    // immediately on stop. No particle allocation is needed.
    EffectDefinition ribbonRecipe;
    ribbonRecipe.name = "Beam";
    ribbonRecipe.duration = 2;
    EffectLayer ribbonLayer;
    ribbonLayer.id = "beam"; ribbonLayer.kind = EffectLayerKind::Trail;
    ribbonLayer.end = 2; ribbonLayer.color = {0.1,1,1,1};
    ribbonLayer.ribbon = EffectRibbon{{{-1,0,0},{0,.8,0},{1,0,0}}, .35, EffectBlend::Alpha};
    ribbonRecipe.layers = {ribbonLayer};
    CHECK(effects.registerRecipe("beam", ribbonRecipe, error) &&
          effects.start("beam", {0,1,0}, first, error));
    drawOpaque();
    const auto ribbonDepth=readDepth();
    CHECK(particles.draw(camera,aspect,&effects)==1);
    const auto ribbonFrame=readColor();
    CHECK(changedPixels(baseline,ribbonFrame)>100 && readDepth()==ribbonDepth);
    CHECK(effects.move(first,{0,1.5f,0}));
    drawOpaque();
    CHECK(particles.draw(camera,aspect,&effects)==1 && changedPixels(ribbonFrame,readColor())>100);
    CHECK(effects.stop(first));
    drawOpaque();
    CHECK(particles.draw(camera,aspect,&effects)==0 && readColor()==baseline);

    // Existing particle simulation/shader, one shared sprite per immutable
    // snapshot. An entirely transparent RGBA8 pack must affect pixels, not
    // logical lifetimes. After Stop a warmed idle system must not retain it.
    {
        EffectParticleRenderer sprites;
        EffectPool spriteEffects;
        CHECK(spriteEffects.setSink(&sprites));
        auto spriteRecipe = specialized;
        spriteRecipe.layers[0].assetId = "sprite";
        auto& spriteConfig = *spriteRecipe.layers[0].emitter;
        spriteConfig.flame = false;
        spriteConfig.blend = EffectBlend::Alpha;
        spriteRecipe.layers[0].color = {1,1,1,1};
        auto makeAssets = [](int extent, unsigned char alpha) {
            auto assets = std::make_shared<ImportedEffectAssets>();
            auto& asset = (*assets)["sprite"];
            asset.record.type = fuhglgraphics::assets::AssetType::Texture;
            std::vector<unsigned char> pixels(std::size_t(extent)*extent*4, alpha);
            asset.bytes = fuhglgraphics::assets::packTextureRGBA8(extent, extent, pixels);
            asset.texture = ImportedEffectTexture{extent,extent};
            return assets;
        };
        auto transparent = makeAssets(1,0);
        CHECK(spriteEffects.registerRecipe("sprite",spriteRecipe,error,transparent));
        CHECK(spriteEffects.registerRecipe("plain",spriteRecipe,error));
        CHECK(sprites.warmUp(2)==2);
        // Upload with deliberately non-default unpack state; the tightly
        // packed CPU pointer must not be interpreted using a bound PBO.
        GLuint unpackBuffer = 0;
        auto& api = functions();
        api.glGenBuffers(1,&unpackBuffer);
        api.glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpackBuffer);
        api.glPixelStorei(GL_UNPACK_ALIGNMENT,8);
        api.glPixelStorei(0x0CF2,7); // GL_UNPACK_ROW_LENGTH
        api.glPixelStorei(0x0CF3,2); // GL_UNPACK_SKIP_ROWS
        api.glPixelStorei(0x0CF4,1); // GL_UNPACK_SKIP_PIXELS
        CHECK(spriteEffects.start("sprite",{0,1,0},first,error));
        CHECK(spriteEffects.advance(0.0));
        GLint state = 0;
        api.glGetIntegerv(0x88EF,&state); CHECK(state==GLint(unpackBuffer));
        api.glGetIntegerv(GL_UNPACK_ALIGNMENT,&state); CHECK(state==8);
        api.glGetIntegerv(0x0CF2,&state); CHECK(state==7);
        api.glGetIntegerv(0x0CF3,&state); CHECK(state==2);
        api.glGetIntegerv(0x0CF4,&state); CHECK(state==1);
        api.glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        api.glDeleteBuffers(1,&unpackBuffer);
        api.glPixelStorei(GL_UNPACK_ALIGNMENT,4);
        api.glPixelStorei(0x0CF2,0);
        api.glPixelStorei(0x0CF3,0);
        api.glPixelStorei(0x0CF4,0);
        CHECK(sprites.spriteTextureCount()==1 && sprites.spriteTextureBytes()==4);
        CHECK(spriteEffects.start("sprite",{1,1,0},second,error));
        for (int tick=0;tick<60;++tick) CHECK(spriteEffects.advance(1.0/60));
        const auto sharedSystems=sprites.systems(camera);
        CHECK(sharedSystems.size()==2);
        if (sharedSystems.size()==2)
            CHECK(sharedSystems[0]->spriteTexture() &&
                  sharedSystems[0]->spriteTexture()==sharedSystems[1]->spriteTexture());
        drawOpaque();
        CHECK(sprites.draw(camera,aspect)==2 && readColor()==baseline);
        CHECK(spriteEffects.stop(second) && sprites.spriteTextureCount()==1);
        CHECK(spriteEffects.stop(first) && sprites.spriteTextureCount()==0 && sprites.spriteTextureBytes()==0);
        CHECK(spriteEffects.start("plain",{0,1,0},first,error));
        for (int tick=0;tick<60;++tick) CHECK(spriteEffects.advance(1.0/60));
        const auto plainSystems=sprites.systems(camera);
        CHECK(plainSystems.size()==1 && !plainSystems[0]->spriteTexture());
        drawOpaque();
        CHECK(sprites.draw(camera,aspect)==1 && changedPixels(baseline,readColor())>100);
        spriteEffects.clear();

        // A ribbon borrows exactly the same texture as a particle layer.
        // Transparent texels do not draw, but Stop must release the texture
        // only after the final user leaves, including a particle idle reset.
        auto texturedBeam = ribbonRecipe;
        texturedBeam.layers[0].assetId = "sprite";
        CHECK(spriteEffects.registerRecipe("beam",texturedBeam,error,transparent));
        CHECK(spriteEffects.start("beam",{0,1,0},first,error));
        CHECK(spriteEffects.advance(0.0));
        CHECK(sprites.spriteTextureCount()==1 && sprites.spriteTextureBytes()==4);
        const auto transparentPaths = gatherEffectRibbons(spriteEffects);
        CHECK(transparentPaths.size()==1);
        CHECK(spriteEffects.start("sprite",{0,1,0},second,error));
        for (int tick=0;tick<60;++tick) CHECK(spriteEffects.advance(1.0/60));
        const auto pairedSystems = sprites.systems(camera);
        CHECK(pairedSystems.size()==1);
        if (transparentPaths.size()==1 && pairedSystems.size()==1)
            CHECK(sprites.ribbonDraw(transparentPaths[0]).texture &&
                  sprites.ribbonDraw(transparentPaths[0]).texture==pairedSystems[0]->spriteTexture());
        drawOpaque();
        CHECK(sprites.draw(camera,aspect,&spriteEffects)==2 && readColor()==baseline);
        CHECK(spriteEffects.stop(second) && sprites.spriteTextureCount()==1);
        CHECK(spriteEffects.stop(first) && sprites.spriteTextureCount()==0);
        CHECK(spriteEffects.registerRecipe("beam",texturedBeam,error));
        CHECK(spriteEffects.start("beam",{0,1,0},first,error));
        drawOpaque();
        CHECK(sprites.draw(camera,aspect,&spriteEffects)==1 && readColor()==ribbonFrame);
        spriteEffects.clear();

        // Deferred decal resource adapter is opt-in. The same imported
        // image is resident only once across particle/ribbon/decal windows.
        auto decalRecipe = ribbonRecipe;
        decalRecipe.layers[0].kind = EffectLayerKind::Decal;
        decalRecipe.layers[0].ribbon.reset();
        decalRecipe.layers[0].assetId = "sprite";
        CHECK(spriteEffects.registerRecipe("decal",decalRecipe,error,transparent));
        CHECK(spriteEffects.start("decal",{0,1,0},first,error));
        CHECK(sprites.decalDraws(spriteEffects).empty() && sprites.spriteTextureCount()==0);
        sprites.setDecalPresentationEnabled(true);
        CHECK(spriteEffects.advance(0.0));
        CHECK(sprites.decalDraws(spriteEffects).empty()); // no retry of old window
        CHECK(spriteEffects.stop(first));
        CHECK(spriteEffects.start("decal",{0,1,0},first,error));
        auto decals = sprites.decalDraws(spriteEffects);
        CHECK(decals.size()==1 && sprites.spriteTextureCount()==1 && sprites.spriteTextureBytes()==4);
        // Reinstall the shared catalog; the earlier plain beam must not bind.
        CHECK(spriteEffects.registerRecipe("beam",texturedBeam,error,transparent));
        CHECK(spriteEffects.start("beam",{0,1,0},second,error));
        const auto decalPaths = gatherEffectRibbons(spriteEffects);
        decals = sprites.decalDraws(spriteEffects);
        CHECK(decalPaths.size()==1 && decals.size()==1);
        if (decalPaths.size()==1 && decals.size()==1)
            CHECK(decals[0].albedoTexture && decals[0].albedoTexture==sprites.ribbonDraw(decalPaths[0]).texture);
        CHECK(sprites.spriteTextureCount()==1);
        CHECK(spriteEffects.stop(first) && sprites.decalDraws(spriteEffects).empty() && sprites.spriteTextureCount()==1);
        CHECK(spriteEffects.stop(second) && sprites.spriteTextureCount()==0);
        CHECK(spriteEffects.start("decal",{0,1,0},first,error));
        CHECK(sprites.decalDraws(spriteEffects).size()==1);
        sprites.setDecalPresentationEnabled(false);
        CHECK(sprites.decalDraws(spriteEffects).empty() && sprites.spriteTextureCount()==0);
        CHECK(spriteEffects.stop(first));
        sprites.setDecalPresentationEnabled(true);
        CHECK(spriteEffects.registerRecipe("decal",decalRecipe,error));
        CHECK(spriteEffects.start("decal",{0,1,0},first,error));
        CHECK(sprites.decalDraws(spriteEffects).empty() && sprites.spriteTextureCount()==0);
        spriteEffects.clear();
        // Window cap is independent of the number of unique cached images.
        CHECK(spriteEffects.registerRecipe("decal",decalRecipe,error,transparent));
        std::vector<EffectHandle> decalHandles;
        for (int index=0;index<fuhglgraphics::render::kMaxDecals+1;++index) {
            EffectHandle handle;
            CHECK(spriteEffects.start("decal",{0,1,0},handle,error));
            decalHandles.push_back(handle);
        }
        CHECK(sprites.decalDraws(spriteEffects).size()==fuhglgraphics::render::kMaxDecals);
        CHECK(sprites.spriteTextureCount()==1);
        CHECK(spriteEffects.stop(decalHandles.front()));
        CHECK(sprites.decalDraws(spriteEffects).size()==fuhglgraphics::render::kMaxDecals-1);
        spriteEffects.clear();
        CHECK(sprites.spriteTextureCount()==0);

        // Same ID but a distinct immutable catalog must not reuse stale pixels.
        auto opaqueSprite=makeAssets(1,255);
        CHECK(spriteEffects.registerRecipe("sprite",spriteRecipe,error,opaqueSprite));
        CHECK(spriteEffects.start("sprite",{0,1,0},first,error));
        for (int tick=0;tick<60;++tick) CHECK(spriteEffects.advance(1.0/60));
        drawOpaque();
        CHECK(sprites.draw(camera,aspect)==1 && changedPixels(baseline,readColor())>100);
        spriteEffects.clear();
        // A public caller might supply a corrupt snapshot rather than the
        // validated catalog. It must fall back without reading past the pack.
        auto malformed = makeAssets(1,255);
        (*malformed)["sprite"].bytes.pop_back();
        CHECK(spriteEffects.registerRecipe("sprite",spriteRecipe,error,malformed));
        CHECK(spriteEffects.start("sprite",{0,1,0},first,error) && spriteEffects.advance(0.0));
        CHECK(sprites.readyCount()==1 && sprites.spriteTextureCount()==0);
        spriteEffects.clear();
        // Count and byte budgets are independent of particle instance capacity.
        for (std::size_t index=0;index<EffectParticleRenderer::maxSpriteTextures+1;++index) {
            const auto id="sprite-"+std::to_string(index);
            CHECK(spriteEffects.registerRecipe(id,spriteRecipe,error,makeAssets(1,255)));
            EffectHandle handle;
            CHECK(spriteEffects.start(id,{0,1,0},handle,error));
        }
        CHECK(spriteEffects.advance(0.0));
        CHECK(sprites.spriteTextureCount()==EffectParticleRenderer::maxSpriteTextures &&
              sprites.spriteTextureBytes()==EffectParticleRenderer::maxSpriteTextures*4 &&
              sprites.readyCount()==EffectParticleRenderer::maxSpriteTextures+1);
        // The shared cap also applies to a ribbon with an independent texture.
        CHECK(spriteEffects.registerRecipe("beam-budget",texturedBeam,error,makeAssets(1,255)));
        CHECK(spriteEffects.start("beam-budget",{0,1,0},first,error));
        auto budgetPaths = gatherEffectRibbons(spriteEffects);
        CHECK(budgetPaths.size()==1 && !sprites.ribbonDraw(budgetPaths[0]).texture);
        CHECK(spriteEffects.registerRecipe("decal-budget",decalRecipe,error,makeAssets(1,255)));
        EffectHandle budgetDecal;
        CHECK(spriteEffects.start("decal-budget",{0,1,0},budgetDecal,error));
        CHECK(sprites.decalDraws(spriteEffects).empty());
        CHECK(spriteEffects.stopByAsset("sprite-0")==1);
        CHECK(spriteEffects.advance(0.0));
        CHECK(budgetPaths.size()==1 && !sprites.ribbonDraw(budgetPaths[0]).texture);
        CHECK(sprites.decalDraws(spriteEffects).empty()); // failed window never retries
        CHECK(spriteEffects.stop(budgetDecal));
        CHECK(spriteEffects.start("decal-budget",{0,1,0},budgetDecal,error));
        CHECK(sprites.decalDraws(spriteEffects).size()==1);
        CHECK(spriteEffects.stop(budgetDecal));
        CHECK(spriteEffects.stop(first));
        CHECK(spriteEffects.start("beam-budget",{0,1,0},first,error));
        budgetPaths = gatherEffectRibbons(spriteEffects);
        CHECK(budgetPaths.size()==1 && sprites.ribbonDraw(budgetPaths[0]).texture);
        spriteEffects.clearRecipes();
        CHECK(sprites.spriteTextureBytes()==0);
        for (int index=0;index<3;++index) {
            const auto id="large-"+std::to_string(index);
            CHECK(spriteEffects.registerRecipe(id,spriteRecipe,error,makeAssets(2048,255)));
            EffectHandle handle;
            CHECK(spriteEffects.start(id,{0,1,0},handle,error));
        }
        CHECK(spriteEffects.advance(0.0));
        CHECK(sprites.spriteTextureCount()==2 &&
              sprites.spriteTextureBytes()==EffectParticleRenderer::maxSpriteBytes &&
              sprites.readyCount()==3);
        spriteEffects.clearRecipes();
        sprites.clear();
        CHECK(sprites.spriteTextureCount()==0 && sprites.allocatedCount()==0);
        CHECK(api.glGetError()==GL_NO_ERROR);
    }

    // Existing opaque pipeline, immutable imported geometry shared by two
    // effect instances. No additional scene/collision nodes or particle sink.
    EffectMeshDraws meshDraws;
    auto meshAssets = std::make_shared<ImportedEffectAssets>();
    auto& asset = (*meshAssets)["cube"];
    auto& geometry = asset.mesh.emplace();
    geometry.primitives.push_back(render::shapes::boxData({.4f,.4f,.4f},{1,1,1}));
    const auto& primitive = geometry.primitives.front();
    geometry.geometryBytes = primitive.vertices.size()*sizeof(float) +
        primitive.indices.size()*sizeof(unsigned int);
    const auto meshBytes = geometry.geometryBytes;
    EffectDefinition meshRecipe;
    meshRecipe.name = "Mesh";
    meshRecipe.duration = 2;
    EffectLayer meshLayer;
    meshLayer.id = "mesh"; meshLayer.kind = EffectLayerKind::Mesh;
    meshLayer.assetId = "cube"; meshLayer.end = 2; meshLayer.color = {0.1,1,1,1};
    meshRecipe.layers = {meshLayer};
    CHECK(effects.registerRecipe("mesh", meshRecipe, error, meshAssets));
    CHECK(effects.start("mesh", {-.7f,1,0}, first, error));
    meshAssets.reset(); // the pool and adapter own the immutable snapshot
    const auto drawMeshes = [&] {
        auto items = opaque;
        const auto count = meshDraws.append(&effects, items);
        target.bind(); depthMask(true);
        renderer.render(camera, items, width, height);
        return count;
    };
    CHECK(drawMeshes()==1 && meshDraws.assetCount()==1 && meshDraws.geometryBytes()==meshBytes);
    const auto meshFrame = readColor();
    CHECK(changedPixels(baseline, meshFrame)>100);
    // The Deferred adapter must preserve terrain/scene metadata and never
    // assign a transient effect a shadow, skin, tint or mover key.
    {
        fuhglgraphics::scene::FrameData frame;
        frame.view.items = opaque;
        frame.materialIds = {7u, 9u};
        frame.castShadow = {false, true};
        frame.subsurface = {.2f, .4f};
        frame.simTint = {true, false};
        frame.movers = {&ground, &base};
        CHECK(meshDraws.append(&effects, frame)==1 && frame.view.items.size()==3);
        CHECK((frame.materialIds==std::vector<std::uint32_t>{7u,9u,0u}));
        CHECK((frame.castShadow==std::vector<bool>{false,true,false}));
        CHECK((frame.subsurface==std::vector<float>{.2f,.4f,0.f}));
        CHECK((frame.simTint==std::vector<bool>{true,false,false}));
        CHECK((frame.movers==std::vector<const void*>{&ground,&base,nullptr}));
        CHECK(frame.skins.size()==3 && frame.skins.back()==nullptr);
        CHECK(frame.view.items[0].mesh==&ground && frame.view.items[1].mesh==&base);
    }
    {
        fuhglgraphics::scene::FrameData frame;
        frame.view.items = opaque;
        CHECK(meshDraws.append(&effects, frame)==1);
        CHECK((frame.castShadow==std::vector<bool>{true,true,false}));
        CHECK(frame.movers.size()==3 && frame.movers.back()==nullptr);
    }
    {
        fuhglgraphics::scene::FrameData frame;
        frame.view.items = opaque;
        CHECK(meshDraws.append(nullptr, frame)==0 && frame.view.items.size()==2);
        CHECK(frame.castShadow.empty() && frame.movers.empty());
    }
    CHECK(effects.start("mesh", {.7f,1,0}, second, error));
    CHECK(drawMeshes()==2 && meshDraws.assetCount()==1 && meshDraws.primitiveCount()==1);
    CHECK(changedPixels(meshFrame, readColor())>100);
    CHECK(effects.move(first,{-.7f,1.8f,0}) && effects.stop(second));
    CHECK(drawMeshes()==1 && changedPixels(meshFrame, readColor())>100);
    CHECK(effects.stop(first));
    CHECK(drawMeshes()==0 && readColor()==baseline && meshDraws.assetCount()==0);
    CHECK(functions().glGetError()==GL_NO_ERROR);

    // A material-bearing snapshot adds no second pipeline or GPU texture.
    // The existing opaque renderer consumes the per-primitive preset.
    auto colored = std::make_shared<ImportedEffectAssets>();
    auto& coloredGeometry = (*colored)["cube"].mesh.emplace();
    coloredGeometry.primitives.push_back(render::shapes::boxData({.4f,.4f,.4f},{1,1,1}));
    coloredGeometry.geometryBytes = meshBytes;
    auto& materialSnapshot = coloredGeometry.materials.emplace();
    auto& imported = materialSnapshot.materials.emplace_back();
    imported.baseColor = {.5f, .25f, .75f, 1.f};
    imported.emissive = {.25f, .5f, .125f};
    imported.metallic = .25f; imported.roughness = .75f;
    materialSnapshot.primitiveMaterials = {0};
    CHECK(effects.registerRecipe("colored-mesh", meshRecipe, error, colored));
    CHECK(effects.start("colored-mesh", {-.7f,1,0}, first, error));
    {
        std::vector<render::DrawItem> items;
        CHECK(meshDraws.append(&effects, items)==1 && items.size()==1);
        const auto* preset = items.front().material;
        CHECK(preset && preset->builtinShader && !preset->albedoTexture);
        CHECK(std::abs(preset->albedo.x-.05f)<1e-6f && preset->albedo.y==.25f && preset->albedo.z==.75f);
        CHECK(std::abs(preset->emissive.x-.075f)<1e-6f && preset->emissive.y==.75f && preset->emissive.z==.875f);
        CHECK(preset->metallic==.25f && preset->roughness==.75f);
    }
    CHECK(drawMeshes()==1 && changedPixels(meshFrame, readColor())>100);
    CHECK(effects.stop(first));
    CHECK(drawMeshes()==0 && readColor()==baseline);

    // Two instances share one image upload, with the same material factors.
    // The existing pipeline must actually sample the texture, not merely bind it.
    auto textured = std::make_shared<ImportedEffectAssets>();
    auto& texturedGeometry = (*textured)["cube"].mesh.emplace(coloredGeometry);
    auto& texturedSnapshot = *texturedGeometry.materials;
    texturedSnapshot.materials[0].baseColorImage = 0;
    // Shared packed index must not allocate twice across texture roles.
    texturedSnapshot.materials[0].normalImage = 0;
    texturedSnapshot.images.push_back({2,2,{0,0,0,255,0,0,0,255,0,0,0,255,0,0,0,255}});
    CHECK(effects.start("colored-mesh", {-.7f,1,0}, first, error));
    CHECK(drawMeshes()==1);
    const auto factorFrame = readColor();
    CHECK(effects.stop(first));
    CHECK(effects.registerRecipe("textured-mesh", meshRecipe, error, textured));
    CHECK(effects.start("textured-mesh", {-.7f,1,0}, first, error));
    {
        auto& api = functions();
        GLuint unpack = 0;
        api.glGenBuffers(1,&unpack);
        api.glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
        api.glPixelStorei(GL_UNPACK_ALIGNMENT,8);
        api.glPixelStorei(0x0CF2,7);
        api.glPixelStorei(0x0CF3,2);
        api.glPixelStorei(0x0CF4,1);
        std::vector<render::DrawItem> items;
        CHECK(meshDraws.append(&effects,items)==1 && items.front().material->albedoTexture &&
              items.front().material->normalMap == items.front().material->albedoTexture);
        GLint state = 0;
        api.glGetIntegerv(0x88EF,&state); CHECK(state==GLint(unpack));
        api.glGetIntegerv(GL_UNPACK_ALIGNMENT,&state); CHECK(state==8);
        api.glGetIntegerv(0x0CF2,&state); CHECK(state==7);
        api.glGetIntegerv(0x0CF3,&state); CHECK(state==2);
        api.glGetIntegerv(0x0CF4,&state); CHECK(state==1);
        api.glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        api.glDeleteBuffers(1,&unpack);
        api.glPixelStorei(GL_UNPACK_ALIGNMENT,4);
        api.glPixelStorei(0x0CF2,0);
        api.glPixelStorei(0x0CF3,0);
        api.glPixelStorei(0x0CF4,0);
    }
    CHECK(drawMeshes()==1 && meshDraws.materialTextureCount()==1 && meshDraws.materialTextureBytes()==16);
    CHECK(changedPixels(factorFrame, readColor())>100);
    CHECK(effects.start("textured-mesh", {.7f,1,0}, second, error));
    {
        std::vector<render::DrawItem> items;
        CHECK(meshDraws.append(&effects, items)==2 && items.size()==2);
        CHECK(items[0].material->albedoTexture &&
              items[0].material->albedoTexture==items[1].material->albedoTexture);
        CHECK(meshDraws.materialTextureCount()==1 && meshDraws.materialTextureBytes()==16);
    }
    CHECK(effects.stop(first) && effects.stop(second));
    CHECK(drawMeshes()==0 && readColor()==baseline && meshDraws.materialTextureCount()==0 &&
          meshDraws.materialTextureBytes()==0);
    CHECK(functions().glGetError()==GL_NO_ERROR);

    // A normal-only image must be resident even without a base-color image.
    // The existing Deferred (or ForwardLook with relief) material path
    // consumes this preset; the plain forward renderer may ignore the map.
    auto normalOnly = std::make_shared<ImportedEffectAssets>();
    auto& normalGeometry = (*normalOnly)["cube"].mesh.emplace(coloredGeometry);
    normalGeometry.materials->materials[0].normalImage = 0;
    normalGeometry.materials->images.push_back({1,1,{250,128,160,255}});
    CHECK(effects.registerRecipe("normal-mesh", meshRecipe, error, normalOnly));
    CHECK(effects.start("normal-mesh", {-.7f,1,0}, first, error));
    {
        fuhglgraphics::scene::FrameData frame;
        CHECK(meshDraws.append(&effects, frame)==1 && frame.view.items.size()==1);
        CHECK(frame.view.items.front().material->normalMap &&
              !frame.view.items.front().material->albedoTexture);
        CHECK(meshDraws.materialTextureCount()==1 && meshDraws.materialTextureBytes()==4);
    }
    CHECK(effects.stop(first));
    CHECK(drawMeshes()==0 && readColor()==baseline && meshDraws.materialTextureCount()==0 &&
          meshDraws.materialTextureBytes()==0);
    CHECK(functions().glGetError()==GL_NO_ERROR);

    { // A fire layer burns as particles until a renderer takes over its volume.
        EffectDefinition fireRecipe;
        CHECK(decodeEffectDefinition(R"({"formatVersion":1,"name":"Fire","duration":2,"layers":[{"id":"a","kind":"fire","start":0,"end":2,"size":1}]})", fireRecipe, error));
        EffectPool firePool;
        EffectParticleRenderer flames;
        CHECK(firePool.setSink(&flames) && firePool.registerRecipe("fire", fireRecipe, error));
        EffectHandle burning;
        CHECK(firePool.start("fire", {0,1,0}, burning, error));
        firePool.advance(.1);
        CHECK(flames.readyCount()==1);
        flames.setFireStandIn(false);
        CHECK(flames.readyCount()==0);
        firePool.advance(.1);
        CHECK(flames.readyCount()==0);
        flames.setFireStandIn(true);
        firePool.advance(.1);
        CHECK(flames.readyCount()==1);
        firePool.stop(burning);
        CHECK(flames.readyCount()==0);
        firePool.setSink(nullptr);
    }

    // Occlusion, roughness, metallic and emission: maps in the deferred variant,
    // mean values in the plain one. The same pair of images is uploaded once.
    auto maps = std::make_shared<ImportedEffectAssets>();
    auto& mapsGeometry = (*maps)["cube"].mesh.emplace(coloredGeometry);
    auto& mapsMaterial = mapsGeometry.materials->materials[0];
    mapsMaterial.occlusionImage = 0; mapsMaterial.metallicRoughnessImage = 1; mapsMaterial.emissiveImage = 2;
    mapsGeometry.materials->images = {{1,1,{51,0,0,255}}, {1,1,{0,102,204,255}}, {1,1,{255,0,0,255}}};
    CHECK(effects.registerRecipe("maps-mesh", meshRecipe, error, maps));
    CHECK(effects.start("maps-mesh", {-.7f,1,0}, first, error) && effects.start("maps-mesh", {.7f,1,0}, second, error));
    {
        std::vector<render::DrawItem> items;
        CHECK(meshDraws.append(&effects, items)==2);
        const auto* plain = items.front().material;
        CHECK(!plain->surfaceMap && !plain->emissiveMap && meshDraws.materialTextureCount()==0);
        CHECK(std::abs(plain->ao-.2f)<1e-5f && std::abs(plain->roughness-.3f)<1e-5f && std::abs(plain->metallic-.2f)<1e-5f);
        CHECK(plain->emissive.x>0.f && plain->emissive.y==0.f && plain->emissive.z==0.f);
        fuhglgraphics::scene::FrameData frame;
        CHECK(meshDraws.append(&effects, frame)==2);
        const auto* full = frame.view.items[0].material;
        CHECK(full->surfaceMap && full->emissiveMap && full->surfaceMap==frame.view.items[1].material->surfaceMap);
        CHECK(full->ao==1.f && full->roughness==.75f && full->metallic==.25f && full->emissive.y>0.f);
        CHECK(meshDraws.materialTextureCount()==2 && meshDraws.materialTextureBytes()==8);
    }
    CHECK(effects.stop(first) && effects.stop(second));
    CHECK(drawMeshes()==0 && readColor()==baseline && meshDraws.materialTextureBytes()==0);

    // Cut-out: an image that is transparent everywhere leaves nothing of the mesh.
    auto cut = std::make_shared<ImportedEffectAssets>();
    auto& cutGeometry = (*cut)["cube"].mesh.emplace(coloredGeometry);
    cutGeometry.materials->materials[0].baseColorImage = 0;
    cutGeometry.materials->materials[0].alphaMode = 1;
    cutGeometry.materials->images = {{1,1,{255,255,255,100}}};
    CHECK(effects.registerRecipe("cut-mesh", meshRecipe, error, cut));
    CHECK(effects.start("cut-mesh", {-.7f,1,0}, first, error));
    CHECK(drawMeshes()==1 && readColor()==baseline);
    CHECK(effects.stop(first) && drawMeshes()==0);
    CHECK(functions().glGetError()==GL_NO_ERROR);

    // Independent primitives share geometry ownership but carry separate
    // presets. Missing, invalid and unsupported material assignments fall
    // back to the original opaque layer material without unsafe indexing.
    auto mixed = std::make_shared<ImportedEffectAssets>();
    auto& mixedGeometry = (*mixed)["cube"].mesh.emplace();
    mixedGeometry.primitives.assign(4, coloredGeometry.primitives.front());
    mixedGeometry.geometryBytes = 4*meshBytes;
    auto& mixedSnapshot = mixedGeometry.materials.emplace();
    mixedSnapshot.materials = {imported, imported};
    mixedSnapshot.materials[1].alphaMode = 3;
    mixedSnapshot.primitiveMaterials = {0, -1, 1, 99};
    CHECK(effects.registerRecipe("mixed-mesh", meshRecipe, error, mixed));
    CHECK(effects.start("mixed-mesh", {-.7f,1,0}, first, error));
    {
        std::vector<render::DrawItem> items;
        CHECK(meshDraws.append(&effects, items)==4 && items.size()==4);
        CHECK(items[0].material != items[1].material && items[0].material->metallic==.25f);
        for (std::size_t index=1; index<items.size(); ++index) {
            const auto* preset = items[index].material;
            CHECK(preset->albedo.x==.1f && preset->albedo.y==1.f && preset->albedo.z==1.f);
            CHECK(preset->metallic==0.f && preset->roughness==.5f);
        }
    }
    CHECK(effects.stop(first));
    CHECK(drawMeshes()==0 && readColor()==baseline);
    CHECK(functions().glGetError()==GL_NO_ERROR);

    // Distinct imported assets cannot exceed the context budget; releasing
    // the instances releases the corresponding geometry before the next draw.
    for (std::size_t index = 0; index <= EffectMeshDraws::maxAssets; ++index) {
        auto distinct = std::make_shared<ImportedEffectAssets>();
        auto& next = (*distinct)["cube"].mesh.emplace();
        next.primitives.push_back(render::shapes::boxData({.4f,.4f,.4f},{1,1,1}));
        next.geometryBytes = meshBytes;
        auto& boundedMaterial = next.materials.emplace();
        boundedMaterial.primitiveMaterials = {0};
        auto& boundedPreset = boundedMaterial.materials.emplace_back();
        boundedPreset.baseColorImage = 0;
        boundedPreset.normalImage = 0;
        if (index < 3)
            boundedMaterial.images.push_back({1024,1024,std::vector<unsigned char>(4*1024*1024,255)});
        const auto id = "mesh-" + std::to_string(index);
        CHECK(effects.registerRecipe(id, meshRecipe, error, distinct));
        CHECK(effects.start(id, {0,1,0}, first, error));
    }
    std::vector<render::DrawItem> boundedDraws;
    CHECK(meshDraws.append(&effects,boundedDraws)==EffectMeshDraws::maxAssets);
    CHECK(meshDraws.assetCount()==EffectMeshDraws::maxAssets &&
          meshDraws.geometryBytes()==meshBytes*EffectMeshDraws::maxAssets);
    CHECK(meshDraws.materialTextureCount()==2 &&
          meshDraws.materialTextureBytes()==EffectMeshDraws::maxMaterialTextureBytes);
    CHECK(boundedDraws[0].material->albedoTexture && boundedDraws[1].material->albedoTexture &&
          !boundedDraws[2].material->albedoTexture && !boundedDraws[2].material->normalMap);
    boundedDraws.clear();
    CHECK(meshDraws.append(&effects,boundedDraws)==EffectMeshDraws::maxAssets &&
          meshDraws.materialTextureCount()==2 && !boundedDraws[2].material->albedoTexture && !boundedDraws[2].material->normalMap);
    boundedDraws.clear();
    effects.clear();
    CHECK(meshDraws.append(&effects,boundedDraws)==0 && meshDraws.geometryBytes()==0 &&
          meshDraws.materialTextureCount()==0 && meshDraws.materialTextureBytes()==0);

    // A logical pool can exceed the visual budget without exceeding allocations.
    std::array<EffectHandle, EffectParticleRenderer::maxSystems + 1> handles;
    for (auto& handle : handles) CHECK(effects.start("embers", {}, handle, error));
    CHECK(effects.advance(1.0/60));
    CHECK(particles.readyCount() == EffectParticleRenderer::maxSystems && particles.pendingCount() == 1);
    CHECK(particles.allocatedCount() == EffectParticleRenderer::maxSystems &&
          particles.createdCount() == EffectParticleRenderer::maxSystems);
    CHECK(effects.stop(handles.front()) && effects.advance(1.0/60));
    CHECK(particles.readyCount() == EffectParticleRenderer::maxSystems && particles.pendingCount() == 0);
    CHECK(particles.allocatedCount() == EffectParticleRenderer::maxSystems &&
          particles.createdCount() == EffectParticleRenderer::maxSystems);
    effects.clear();

    // A smaller budget: the nearest to the camera are drawn, nothing is allocated anew, the game's pool keeps all.
    std::array<EffectHandle, 6> spread;
    for (std::size_t i = 0; i < spread.size(); ++i) CHECK(effects.start("embers", {float(i) * 10.f, 0, 0}, spread[i], error));
    EffectBudget few;
    few.systems = 2;
    few.eye = fuhgl::math::Vec3{50, 0, 0};
    particles.setBudget(few);
    CHECK(effects.advance(1.0/60));
    const auto places = [&] {
        std::vector<float> xs;
        for (const auto* system : particles.systems(camera)) xs.push_back(system->emitter().position.x);
        std::sort(xs.begin(), xs.end());
        return xs;
    };
    CHECK(places() == (std::vector<float>{40.f, 50.f}) && particles.pendingCount() == 4 && effects.activeCount() == 6);
    few.eye = fuhgl::math::Vec3{0, 0, 0}; // the camera moves: others take their places
    particles.setBudget(few);
    CHECK(effects.advance(1.0/60) && places() == (std::vector<float>{0.f, 10.f}));
    std::vector<fuhgl::render::Light> nearLights;
    few.lights = 2; // and the nearest light, each recipe has one
    few.eye = fuhgl::math::Vec3{50, 0, 0};
    CHECK(appendEffectLights(effects, nearLights, few) == 2 && nearLights[0].position.x == 50.f && nearLights[1].position.x == 40.f);
    few.systems = 0;
    particles.setBudget(few);
    CHECK(effects.advance(1.0/60) && particles.readyCount() == 0);
    particles.setBudget({});
    CHECK(effects.advance(1.0/60) && particles.readyCount() == 6);
    CHECK(particles.createdCount() == EffectParticleRenderer::maxSystems);
    effects.clear();
    CHECK(particles.readyCount() == 0 && particles.idleCount() == EffectParticleRenderer::maxSystems);
    drawOpaque();
    CHECK(particles.draw(camera, aspect) == 0 && readColor() == baseline);
    CHECK(effects.setSink(nullptr));
    particles.clear();
    CHECK(particles.allocatedCount() == 0 && particles.idleCount() == 0 &&
          particles.createdCount() == 0 && particles.reusedCount() == 0 &&
          particles.pendingCount() == 0 && particles.failedCount() == 0 &&
          functions().glGetError() == GL_NO_ERROR);
    std::cout << "Effect renderer smoke: " << (failures ? "failed" : "passed") << ", GL " << version().major << '.' << version().minor << '\n';
    return failures ? 1 : 0;
}
