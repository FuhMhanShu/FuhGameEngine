#include <fuhgame/core/configuration.hpp>

#include <filesystem>
#include <fstream>
#include <string_view>
#include <utility>
#include <vector>

namespace fuhgame {
namespace {
using fuhglgraphics::io::Json;
using fuhglgraphics::io::parseJson;

bool overrideSetting(Json& settings, const std::string& key, const Json& value, std::string& error) {
    auto entry = settings.obj.find(key);
    if (entry == settings.obj.end()) {
        error = "Unknown setting: " + key;
        return false;
    }
    if (entry->second.type != value.type) {
        error = "Unexpected JSON type for setting: " + key;
        return false;
    }
    entry->second = value;
    return true;
}

bool applyFile(Json& settings, const std::string& path, std::string& error) {
    std::ifstream input(std::filesystem::u8path(path), std::ios::binary);
    if (!input) {
        error = "Cannot open configuration: " + path;
        return false;
    }

    std::string contents;
    char buffer[8192];
    while (input.read(buffer, sizeof buffer)) {
        contents.append(buffer, sizeof buffer);
    }
    contents.append(buffer, static_cast<std::size_t>(input.gcount()));
    if (input.bad() || !input.eof()) {
        error = "Cannot read configuration: " + path;
        return false;
    }

    Json overrides;
    if (!parseJson(contents, overrides, &error)) {
        error = path + ": " + error;
        return false;
    }
    if (!overrides.isObject()) {
        error = "Expected a JSON object in " + path;
        return false;
    }
    for (const auto& entry : overrides.obj) {
        if (!overrideSetting(settings, entry.first, entry.second, error)) {
            error = path + ": " + error;
            return false;
        }
    }
    return true;
}
} // namespace

bool loadConfiguration(const Json& defaults, int argumentCount, const char* const arguments[],
                       Json& output, std::string& error) {
    error.clear();
    if (!defaults.isObject()) {
        error = "Configuration defaults must be a JSON object";
        return false;
    }

    // Collect CLI values before applying anything: even a trailing --config
    // must have lower precedence than the first --set.
    std::string path;
    std::vector<std::string_view> overrides;
    for (int index = 0; index < argumentCount; ++index) {
        const std::string option = arguments[index];
        if (option != "--config" && option != "--set") {
            error = "Unknown configuration option: " + option;
            return false;
        }
        if (++index == argumentCount || !*arguments[index]) {
            error = "Missing value for " + option;
            return false;
        }
        if (option == "--set") {
            overrides.emplace_back(arguments[index]);
        } else if (path.empty()) {
            path = arguments[index];
        } else {
            error = "--config can only be supplied once";
            return false;
        }
    }

    Json candidate = defaults;
    if (!path.empty() && !applyFile(candidate, path, error)) {
        return false;
    }
    for (const auto assignment : overrides) {
        const auto separator = assignment.find('=');
        if (separator == std::string_view::npos || separator == 0) {
            error = "--set expects KEY=JSON";
            return false;
        }
        const std::string key(assignment.substr(0, separator));
        Json value;
        if (!parseJson(std::string(assignment.substr(separator + 1)), value, &error)) {
            error = "--set " + key + ": " + error;
            return false;
        }
        if (!overrideSetting(candidate, key, value, error)) {
            return false;
        }
    }

    output = std::move(candidate);
    return true;
}
} // namespace fuhgame
