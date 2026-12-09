#include <fuhgame/core/configuration.hpp>

#include <initializer_list>
#include <iostream>

using fuhglgraphics::io::Json;

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    Json defaults;
    std::string error;
    if (!fuhglgraphics::io::parseJson(
            R"({"phys.debug":false,"audio.volume":1,"name":"default","unchanged":3})", defaults, &error)) {
        return 1;
    }

    Json settings;
    auto load = [&](std::initializer_list<const char*> arguments) {
        return fuhgame::loadConfiguration(defaults, static_cast<int>(arguments.size()),
                                          arguments.begin(), settings, error);
    };
    if (!load({"--set", "audio.volume=0.5", "--config", argv[1], "--set", "audio.volume=0.25",
               "--set", R"(name="a=b")"}) ||
        !settings.at("phys.debug").asBool() || settings.at("audio.volume").asNumber() != 0.25 ||
        settings.at("unchanged").asInt() != 3 || settings.at("name").asString() != "a=b") {
        std::cerr << "Configuration precedence or JSON decoding failed: " << error << '\n';
        return 1;
    }

    const auto previous = fuhglgraphics::io::writeJson(settings);
    auto rejects = [&](std::initializer_list<const char*> arguments) {
        return !load(arguments) && !error.empty() && fuhglgraphics::io::writeJson(settings) == previous;
    };
    if (!rejects({"--config", argv[1], "--set", "unknown=0"}) ||
        !rejects({"--set", "phys.debug=1"}) || !rejects({"--set", "name=invalid"}) ||
        !rejects({"--config", "nonexistent-config-test-file.json"}) || !rejects({"--set"}) ||
        !rejects({"--config", argv[1], "--config", argv[1]})) {
        std::cerr << "Invalid configuration must report an error and preserve previous settings\n";
        return 1;
    }
    return load({}) && error.empty() && settings.at("audio.volume").asNumber() == 1 ? 0 : 1;
}
