#include <fuhgame/editor/geo_fetch.hpp>

#include <fuhglgraphics/io/json.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <process.h>
#include <windows.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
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

/// Like run(), but captures the child's stdout into `out` (stderr still goes to
/// the parent's stderr) for tools that answer with JSON on stdout.
bool runCapture(const std::vector<std::string>& arguments, std::string& out, std::string& error) {
#ifdef _WIN32
    // Build one quoted command line and run it with CreateProcess, stdout on a pipe.
    std::string commandLine;
    for (const auto& argument : arguments) {
        if (!commandLine.empty()) commandLine += ' ';
        commandLine += "\"" + argument + "\"";
    }
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE readEnd = nullptr, writeEnd = nullptr;
    if (!CreatePipe(&readEnd, &writeEnd, &sa, 0)) { error = "Cannot create pipe"; return false; }
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writeEnd;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessA(nullptr, commandLine.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(readEnd); CloseHandle(writeEnd);
        error = "Cannot start " + arguments.front();
        return false;
    }
    CloseHandle(writeEnd);
    out.clear();
    char buffer[4096];
    DWORD n = 0;
    while (ReadFile(readEnd, buffer, sizeof(buffer), &n, nullptr) && n > 0) out.append(buffer, n);
    CloseHandle(readEnd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (code != 0) {
        error = "Geo tool failed (see stderr): " + fs::path(arguments[1]).filename().string();
        return false;
    }
    return true;
#else
    int pipefd[2] = {-1, -1};
    if (pipe(pipefd) != 0) { error = "Cannot create pipe"; return false; }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipefd[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipefd[0]);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", 0, 0);
    std::vector<char*> argv;
    for (const auto& argument : arguments) argv.push_back(const_cast<char*>(argument.c_str()));
    argv.push_back(nullptr);
    pid_t pid = 0;
    const int spawned = posix_spawnp(&pid, argv.front(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipefd[1]);
    if (spawned != 0) { close(pipefd[0]); error = "Cannot start " + arguments.front(); return false; }
    out.clear();
    char buffer[4096];
    ssize_t n = 0;
    while ((n = read(pipefd[0], buffer, sizeof(buffer))) > 0) out.append(buffer, std::size_t(n));
    close(pipefd[0]);
    int status = 0;
    if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        error = "Geo tool failed (see stderr): " + fs::path(arguments[1]).filename().string();
        return false;
    }
    return true;
#endif
}

/// Python and script directory shared by all geo tools (env or build defines).
std::pair<std::string, std::string> geoToolEnvironment() {
    auto python = environment("FUHGAME_PYTHON");
    auto scripts = environment("FUHGAME_GEO_PREP_DIR");
#ifdef FUHGAME_BUILD_PYTHON
    if (python.empty()) python = FUHGAME_BUILD_PYTHON;
#endif
#ifdef FUHGAME_BUILD_GEO_PREP_DIR
    if (scripts.empty()) scripts = FUHGAME_BUILD_GEO_PREP_DIR;
#endif
    return {python, scripts};
}

bool geoToolsAvailable(const std::string& python, const std::string& scripts, const char* script) {
    std::error_code ec;
    return !python.empty() && !scripts.empty() && fs::is_regular_file(fs::path(scripts) / script, ec);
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
    const auto [python, scripts] = geoToolEnvironment();
    if (!geoToolsAvailable(python, scripts, "fetch_terrarium.py")) return {};
    return scriptGeoFetcher(python, scripts);
}

GeoResolver scriptGeoResolver(fs::path python, fs::path scripts) {
    return [python = std::move(python), scripts = std::move(scripts)](
               const std::string& query, std::array<double, 4>& bbox, std::string& displayName, std::string& error) {
        std::string output;
        if (!runCapture({python.string(), (scripts / "geocode.py").string(), "--query", query}, output, error))
            return false;
        namespace io = fuhglgraphics::io;
        io::Json parsed;
        std::string parseError;
        if (!io::parseJson(output, parsed, &parseError)) {
            error = "geocode.py answered with invalid JSON: " + parseError;
            return false;
        }
        const auto& bboxValue = parsed.at("bbox");
        if (!bboxValue.isArray() || bboxValue.size() != 4) {
            error = "geocode.py answer has no bbox [lonMin, latMin, lonMax, latMax]";
            return false;
        }
        for (std::size_t i = 0; i < 4; ++i) {
            if (!bboxValue[i].isNumber() || !std::isfinite(bboxValue[i].number)) {
                error = "geocode.py bbox needs four finite numbers";
                return false;
            }
            bbox[i] = bboxValue[i].number;
        }
        if (parsed.contains("displayName") && parsed.at("displayName").isString())
            displayName = parsed.at("displayName").str;
        else
            displayName = query;
        return true;
    };
}

GeoResolver defaultGeoResolver() {
    const auto [python, scripts] = geoToolEnvironment();
    if (!geoToolsAvailable(python, scripts, "geocode.py")) return {};
    return scriptGeoResolver(python, scripts);
}

MapPreviewFetcher scriptMapPreviewFetcher(fs::path python, fs::path scripts) {
    return [python = std::move(python), scripts = std::move(scripts)](
               double lon, double lat, int zoom, int size, const fs::path& prefix, std::string& error) {
        std::string center = number(lon) + "," + number(lat);
        return run({python.string(), (scripts / "map_preview.py").string(), "--center", center,
                    "--zoom", std::to_string(zoom), "--size", std::to_string(size), "--out", prefix.string()}, error);
    };
}

MapPreviewFetcher defaultMapPreviewFetcher() {
    const auto [python, scripts] = geoToolEnvironment();
    if (!geoToolsAvailable(python, scripts, "map_preview.py")) return {};
    return scriptMapPreviewFetcher(python, scripts);
}

bool bboxFromCenterRadius(double lon, double lat, double radiusMeters, std::array<double, 4>& bbox) {
    if (!std::isfinite(lon) || !std::isfinite(lat) || !std::isfinite(radiusMeters) ||
        lon < -180 || lon > 180 || lat < -85 || lat > 85 || radiusMeters <= 0 || radiusMeters > 100000)
        return false;
    const double metersPerDegreeLat = 111320.0;
    const double metersPerDegreeLon = 111320.0 * std::cos(lat * 3.14159265358979323846 / 180.0);
    const double dLat = radiusMeters / metersPerDegreeLat;
    const double dLon = metersPerDegreeLon > 1.0 ? radiusMeters / metersPerDegreeLon : 0.25;
    bbox[0] = std::max(-180.0, lon - dLon);
    bbox[1] = std::max(-85.0, lat - dLat);
    bbox[2] = std::min(180.0, lon + dLon);
    bbox[3] = std::min(85.0, lat + dLat);
    return bbox[0] < bbox[2] && bbox[1] < bbox[3];
}

} // namespace fuhgame::editor
