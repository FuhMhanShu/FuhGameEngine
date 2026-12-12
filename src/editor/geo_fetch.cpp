#include <fuhgame/editor/geo_fetch.hpp>

#include <cstdio>
#include <cstdlib>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace fuhgame::editor {
namespace {
namespace fs = std::filesystem;

std::string number(double value) {
    char text[64];
    std::snprintf(text, sizeof(text), "%.7f", value);
    return text;
}

bool run(const std::vector<std::string>& arguments, std::string& error) {
    std::vector<char*> argv;
    for (const auto& argument : arguments) argv.push_back(const_cast<char*>(argument.c_str()));
    argv.push_back(nullptr);
#ifdef _WIN32
    // _spawnv passes arguments through the C runtime command line; quote them.
    std::vector<std::string> quoted;
    for (const auto& argument : arguments) quoted.push_back("\"" + argument + "\"");
    std::vector<const char*> args;
    for (const auto& argument : quoted) args.push_back(argument.c_str());
    args.push_back(nullptr);
    const auto status = _spawnv(_P_WAIT, arguments.front().c_str(), args.data());
    if (status != 0) { error = "Geo tool failed: " + arguments[1]; return false; }
    return true;
#else
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, STDERR_FILENO, STDOUT_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", 0, 0);
    pid_t pid = 0;
    const int spawned = posix_spawnp(&pid, argv.front(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (spawned != 0) { error = "Cannot start " + arguments.front(); return false; }
    int status = 0;
    if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        error = "Geo tool failed (see stderr): " + fs::path(arguments[1]).filename().string();
        return false;
    }
    return true;
#endif
}

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}
} // namespace

GeoFetcher scriptGeoFetcher(fs::path python, fs::path scripts) {
    return [python = std::move(python), scripts = std::move(scripts)](
               const GeoRequest& request, const fs::path& prefix, std::string& error) {
        std::vector<std::string> terrain{python.string(), (scripts / "fetch_terrarium.py").string(), "--bbox"};
        for (double value : request.bbox) terrain.push_back(number(value));
        terrain.insert(terrain.end(), {"--zoom", std::to_string(request.zoom), "--out", prefix.string()});
        if (!run(terrain, error)) return false;
        if (!request.features) return true;
        auto sidecar = prefix; sidecar += ".json";
        auto features = prefix; features += "_osm";
        return run({python.string(), (scripts / "fetch_osm.py").string(), "--heightmap", sidecar.string(),
                    "--out", features.string()}, error);
    };
}

GeoFetcher defaultGeoFetcher() {
    auto python = environment("FUHGAME_PYTHON");
    auto scripts = environment("FUHGAME_GEO_PREP_DIR");
#ifdef FUHGAME_BUILD_PYTHON
    if (python.empty()) python = FUHGAME_BUILD_PYTHON;
#endif
#ifdef FUHGAME_BUILD_GEO_PREP_DIR
    if (scripts.empty()) scripts = FUHGAME_BUILD_GEO_PREP_DIR;
#endif
    std::error_code ec;
    if (python.empty() || scripts.empty() || !fs::is_regular_file(fs::path(scripts) / "fetch_terrarium.py", ec))
        return {};
    return scriptGeoFetcher(python, scripts);
}

} // namespace fuhgame::editor
