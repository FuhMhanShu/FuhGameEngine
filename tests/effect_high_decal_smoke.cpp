// Exercise the actual HighQuality host with the same borrowed G8 descriptors
// used by the Player. Two simple receivers differ only in their material ID.
#include "../tools/player/high_quality.hpp"
#include <fuhgame/runtime/effect_particle_renderer.hpp>
#include <fuhgl/fuhgl.hpp>
#include <fuhgl/render.hpp>
#include <fuhglgraphics/assets/mesh_pack.hpp>
#include <algorithm>
#include <fstream>
#include <iostream>

using namespace fuhgame::runtime;
using namespace fuhgame::project;
using namespace fuhgl;
using namespace fuhgl::gl;
using namespace fuhgl::math;
namespace {
constexpr int width = 320, height = 240;
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (0)

using Pixels = std::vector<unsigned char>;
Pixels capture() {
    Pixels rgba(std::size_t(width)*height*4);
    readPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    return rgba;
}
std::size_t changedPixels(const Pixels& before, const Pixels& after) {
    std::size_t changed = 0;
    for (std::size_t i=0; i<before.size(); i+=4)
        if (!std::equal(before.begin()+i,before.begin()+i+3,after.begin()+i)) ++changed;
    return changed;
}
bool writePpm(const std::string& path, const Pixels& pixels) {
    std::ofstream out(path,std::ios::binary);
    out << "P6\n" << width << ' ' << height << "\n255\n";
    for (int y=height-1;y>=0;--y)
        for (int x=0;x<width;++x)
            out.write(reinterpret_cast<const char*>(pixels.data()+(std::size_t(y)*width+x)*4),3);
    return bool(out);
}
}
int main(int argc, char** argv) {
    Window window;
    if (!window.create("High decal smoke",64,64)) return 1;
    fuhgame::host::HighQuality high;
    std::string error;
    if (!high.create(width,height,0,error)) { std::cerr << error << '\n'; return 1; }
    auto options = graphicsOptions(true);
    for (auto& option : options) if (option.choices.empty()) option.on = option.id=="particles";
    high.setOptions(options);
    high.setPixelLimit(0);
    high.setUnderground(true);
    high.setDaylight(0,{});
    CHECK(high.decalsEnabled());
    Renderbuffer color;
    Framebuffer target;
    if (!color.create() || !target.create()) return 1;
    color.bind(); color.storage(GL_RGBA8,width,height);
    target.bind(); target.attachRenderbuffer(Framebuffer::Attachment::Color0,color);
    if (!target.isComplete()) return 1;

    FirstPersonCamera camera;
    camera.position={0,0,6};
    camera.yaw=0; camera.pitch=0;
    render::Mesh receiver;
    render::shapes::box(receiver,{0.8f,0.8f,0.15f},{0.6f,0.6f,0.6f});
    fuhglgraphics::scene::FrameData frame;
    frame.view.camera=&camera;
    frame.view.width=width; frame.view.height=height; frame.view.aspect=float(width)/height;
    frame.view.clearColor={.03f,.04f,.05f}; frame.view.ambient={.6f,.6f,.6f};
    frame.view.lights.push_back(render::Light::directional({0,-.2f,-1},{1,1,1},2));
    frame.view.items={{&receiver,nullptr,translate({-1,0,0})},{&receiver,nullptr,translate({1,0,0})}};
    frame.materialIds={1u,0u}; frame.castShadow={false,false};
    frame.subsurface={0,0}; frame.movers={nullptr,nullptr};

    auto assets=std::make_shared<ImportedEffectAssets>();
    auto& asset=(*assets)["mark"];
    asset.record.type=fuhglgraphics::assets::AssetType::Texture;
    // Original test pixels with opaque and transparent texels.
    asset.bytes=fuhglgraphics::assets::packTextureRGBA8(2,2,
        {20,220,70,255,20,220,70,255,20,220,70,255,20,220,70,0});
    asset.texture=ImportedEffectTexture{2,2};
    EffectDefinition recipe;
    recipe.name="Surface mark"; recipe.duration=2;
    EffectLayer layer;
    layer.id="mark"; layer.kind=EffectLayerKind::Decal; layer.assetId="mark";
    layer.start=0; layer.end=2; layer.size=1.3; layer.color={1,1,1,1};
    recipe.layers={layer};
    EffectParticleRenderer sink;
    EffectPool pool;
    sink.setDecalPresentationEnabled(high.decalsEnabled());
    CHECK(pool.setSink(&sink) && pool.registerRecipe("mark",recipe,error,assets));
    const auto draw=[&] {
        auto decals=sink.decalDraws(pool);
        high.render(frame,&target,nullptr,&decals);
        target.bind(); return capture();
    };
    const auto baseline=draw();
    EffectHandle masked, visible;
    CHECK(pool.start("mark",{1,0,.15},masked,error));
    CHECK(sink.decalDraws(pool).size()==1);
    CHECK(changedPixels(baseline,draw())==0); // ID 0 remains untouched
    CHECK(pool.start("mark",{-1,0,.15},visible,error));
    CHECK(sink.decalDraws(pool).size()==2);
    const auto marked=draw();
    const auto changed=changedPixels(baseline,marked);
    CHECK(changed>100);
    CHECK(pool.stop(visible));
    CHECK(changedPixels(baseline,draw())==0);
    CHECK(pool.stop(masked));
    CHECK(pool.start("mark",{-1,0,.15},visible,error));
    CHECK(sink.decalDraws(pool).size()==1);
    for (auto& option : options) if (option.id=="particles") option.on=false;
    high.setOptions(options);
    CHECK(!high.decalsEnabled());
    sink.setDecalPresentationEnabled(high.decalsEnabled());
    CHECK(sink.spriteTextureCount()==0 && changedPixels(baseline,draw())==0);
    CHECK(pool.stop(visible));
    if (argc==3) {
        CHECK(writePpm(argv[1],baseline));
        CHECK(writePpm(argv[2],marked));
    }
    std::cout << "High G8 decal pixels changed: " << changed << ", failures: " << failures << '\n';
    return failures ? 1 : 0;
}
