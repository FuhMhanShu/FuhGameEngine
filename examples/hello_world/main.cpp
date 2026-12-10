#include "camera_actions.hpp"
#include "terrain_probe.hpp"
#include <fuhgame/platform/application.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhglgraphics/world/streaming.hpp>

#include <charconv>
#include <iostream>

int main(int argc, char** argv) {
    unsigned seed = 42;
    bool once = false;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "--once") {
            once = true;
        } else if (argument == "--seed" && index + 1 < argc) {
            const std::string_view value = argv[++index];
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, seed);
            if (parsed.ec == std::errc{} && parsed.ptr == end) continue;
            std::cerr << "Expected an unsigned integer seed\n";
            return 2;
        } else {
            std::cerr << "Usage: fuhgame_hello_world [--seed N] [--once]\n";
            return 2;
        }
    }

    fuhgame::Application application;
    std::string error;
    if (!application.open("FuhGameEngine - Seed World", 960, 540, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    namespace procedural = fuhglgraphics::procedural;
    auto world = procedural::generateWorld(procedural::worldPresetParams(seed));
    fuhgl::render::Mesh terrain;
    terrain.setMeshData(fuhglgraphics::world::chunkTerrainData(world, 1, {0, 0}, 1, 0.f));
    const std::vector<fuhgl::render::DrawItem> draws{{&terrain}};
    auto& renderer = application.renderer();
    renderer.setClearColor({0.36f, 0.55f, 0.75f});
    renderer.setAmbient({0.3f, 0.3f, 0.3f});
    renderer.addLight(fuhgl::render::Light::directional({0.4f, -1.f, -0.3f}, {1.f, 0.95f, 0.85f}, 1.4f));

    fuhgl::FirstPersonCamera camera;
    camera.position = {0.f, world.heightAt(0.f, 0.f) + 35.f, 40.f};
    camera.pitch = -0.55f;
    camera.moveSpeed = 25.f;
    auto& window = application.window();
    camera.attach(window); // Reuse relative mouse-look; replace only the keyboard handler.
    hello_world::CameraActions actions;
    window.setKeyCallback([&](fuhgl::Key key, fuhgl::Action event) {
        if (key == fuhgl::Key::Escape && event == fuhgl::Action::Press) window.setShouldClose(true);
        actions.key(key, event);
    });
    hello_world::TerrainProbe probe;
    if (once && !probe.create(960, 540)) {
        std::cerr << "Cannot create terrain probe framebuffer\n";
        return 1;
    }
    bool terrainVisible = false;
    application.run([&](double seconds) { actions.update(camera, seconds); },
                    [&](int width, int height, double) {
                        if (once) probe.bind();
                        renderer.render(camera, draws, width, height);
                        if (once) {
                            terrainVisible = probe.hasVisibleTerrain(960, 540);
                            window.setShouldClose(true);
                        }
                    });
    if (once && !terrainVisible) {
        std::cerr << "No terrain pixels reached the render target\n";
        return 1;
    }
    return 0;
}
