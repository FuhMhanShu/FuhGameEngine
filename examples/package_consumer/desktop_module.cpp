// Example launcher: game-owned code links the installed graphical SDK.
// The same module runs in the standalone player and the editor's play mode.
#include <fuhgame/host/desktop.hpp>

#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace fuhgame;
struct Counter { int ticks; };

project::NativeModule counterModule() {
    fuhglgraphics::io::Json initial;
    initial.type = fuhglgraphics::io::Json::Type::Number;
    initial.number = 5;
    project::NativeModule module;
    module.id = "native.example-counter";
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
                if (counter.ticks < 1000000000) ++counter.ticks;
            });
        }});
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
