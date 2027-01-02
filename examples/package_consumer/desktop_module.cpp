// Example launcher: game-owned code links the installed graphical SDK.
// The same module runs in the standalone player and the editor's play mode.
#include <fuhgame/host/desktop.hpp>
#include <fuhgame/runtime/spawn.hpp>
#include <fuhgame/project/model_mesh.hpp>
#include <fuhgl/render/solid.hpp>

#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace fuhgame;
struct Counter { int ticks; bool paused = false; };

project::NativeModule counterModule() {
    fuhglgraphics::io::Json initial;
    initial.type = fuhglgraphics::io::Json::Type::Number;
    initial.number = 5;
    project::NativeModule module;
    module.id = "native.example-counter";
    // Neutral original test blocks from the existing shape API, with two
    // distinguishable frames to exercise model selection in the Ego overlay.
    module.models = [] {
        project::ModelMesh model;
        model.name = "example-hud-object";
        for (const fuhgl::math::Vec3 colour : {fuhgl::math::Vec3{.1f, 1.f, .1f}, {1.f, .02f, .85f}}) {
            auto mesh = fuhgl::render::shapes::boxData({.28f, .23f, .16f}, colour);
            for (std::size_t i = 1; i < mesh.vertices.size(); i += mesh.kFloatsPerVertex)
                mesh.vertices[i] += .35f;
            model.frames.push_back(std::move(mesh));
        }
        return std::vector<project::ModelMesh>{std::move(model)};
    };
    module.components.push_back({{"example.counter", 1, {
        {"initial", project::FieldKind::Integer, initial, 0.0, 100.0}}},
        [](entity::Registry& registry, entity::Entity handle,
           const fuhglgraphics::io::Json& fields, std::string&) {
            return registry.emplace<Counter>(handle, Counter{int(fields.at("initial").number)}) != nullptr;
        }});
    module.systems.push_back({{"example.count-tick", entity::Phase::Fixed, 0,
        {entity::ComponentAccess::write<Counter>()}},
        [](entity::Registry& registry, const entity::SystemStep&) {
            registry.each<Counter>([](entity::Entity, Counter& counter) {
                // Saturate even in extremely long-running sessions.
                if (!counter.paused && counter.ticks < 1000000000) ++counter.ticks;
            });
            // Buttons of the drawn HUD arrive as commands; the module destroys them.
            std::vector<std::pair<entity::Entity, std::string>> commands;
            registry.each<runtime::Command>([&](entity::Entity entity, runtime::Command& command) { commands.emplace_back(entity, command.name); });
            for (const auto& [entity, name] : commands) {
                registry.each<Counter>([&, &pressed = name](entity::Entity, Counter& counter) {
                    if (pressed == "hud.count") counter.paused = false;
                    if (pressed == "hud.pause") counter.paused = true;
                    if (pressed == "hud.reset") counter.ticks = 0;
                });
                registry.destroy(entity);
            }
        }});
    // The drawn HUD: the module says what to show; default style and font of the engine.
    module.hud = [](const entity::Registry& registry) {
        Counter shown{0};
        registry.each<Counter>([&](entity::Entity, const Counter& counter) { shown = counter; });
        hud::GameHud hud;
        hud.stocks = {{"", double(shown.ticks), {{0, "bulb-off"}, {30, "bulb"}}, ""}};
        hud.modes = {{"count", "bulb", "Zählen"}, {"pause", "bulb-off", "Pause"}};
        hud.modes[shown.paused ? 1 : 0].chosen = true;
        hud.info = hud::HudInfo{shown.paused ? "bulb-off" : "bulb", "Werkstatt", "Das Modul zählt jeden Tick.", float(shown.ticks % 60) / 60.f, std::to_string(shown.ticks % 60) + "/60"};
        hud.actions = {{"reset", "bulb-off", "Auf null"}};
        hud.accent = {0.36f, 0.62f, 0.90f};
        // Example of a non-interactive centre marker, authored by the module.
        hud.reticle = hud::HudReticle{"centre-marker", 32.f};
        hud.viewModel = hud::HudViewModel{"example-hud-object", 1, .25f, 1.f, .4f, 1.25f};
        return hud;
    };
    module.hudPictures = [] {
        const auto bulb = [](const char* name, fuhgl::math::Vec3 glass) {
            return hud::HudPainter().ellipse({.5f, .40f}, {.28f, .28f}, glass).polygon({{.38f, .66f}, {.62f, .66f}, {.58f, .88f}, {.42f, .88f}}, {.6f, .62f, .66f}).picture(name);
        };
        // Distinct test colour so the real screenshot can verify the centre.
        const auto marker = hud::HudPainter(64).stroke({.5f,.2f},{.5f,.8f},.12f,{1.f,0.f,1.f})
                                               .stroke({.2f,.5f},{.8f,.5f},.12f,{1.f,0.f,1.f}).picture("centre-marker");
        return std::vector<hud::HudPicture>{bulb("bulb", {1.f, .85f, .3f}), bulb("bulb-off", {.55f, .58f, .64f}), marker};
    };
    module.readout = [](const entity::Registry& registry) {
        std::vector<std::string> lines;
        registry.each<Counter>([&](entity::Entity, const Counter& counter) {
            if (lines.size() < 8) lines.push_back("Modul-Zaehler: " + std::to_string(counter.ticks));
        });
        return lines;
    };
    return module;
}
} // namespace

int main(int argc, char** argv) {
    fuhgame::project::NativeModuleCatalog catalog;
    std::string error;
    if (!catalog.add(counterModule(), error)) {
        std::cerr << error << '\n';
        return 1;
    }
    // Preserve argv[0] and the editor's original command line interface.
    if (argc > 1 && std::string(argv[1]) == "--editor") {
        std::vector<char*> arguments{argv[0]};
        arguments.insert(arguments.end(), argv + 2, argv + argc);
        const auto count = static_cast<int>(arguments.size());
        arguments.push_back(nullptr);
        return fuhgame::host::runEditor(count, arguments.data(), std::move(catalog));
    }
    return fuhgame::host::runPlayer(argc, argv, std::move(catalog));
}
