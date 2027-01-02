#include "benchmark.hpp"

#include <fuhgame/core/version.hpp>
#include <fuhgl/gl/info.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#if defined(__APPLE__)
#include <sys/resource.h>
#endif

namespace fuhgame::host {
namespace {
using fuhglgraphics::io::Json;
Json number(double value) { Json out; out.type = Json::Type::Number; out.number = value; return out; }
Json text(const std::string& value) { Json out; out.type = Json::Type::String; out.str = value; return out; }
Json truth(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json object() { Json out; out.type = Json::Type::Object; return out; }

Json timesJson(const BenchmarkTimes& times) {
    auto out = object();
    out.obj["median"] = number(times.median);
    out.obj["p95"] = number(times.p95);
    out.obj["p99"] = number(times.p99);
    out.obj["slowest"] = number(times.slowest);
    return out;
}

const char* platformName() {
#if defined(__EMSCRIPTEN__)
    return "browser";
#elif defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}

const char* processorName() {
#if defined(__EMSCRIPTEN__)
    return "wasm";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#else
    return "other";
#endif
}

/// E.g. "Raspberry Pi 5 Model B Rev 1.0"; empty on other machines.
std::string boardName() {
    std::ifstream file("/proc/device-tree/model", std::ios::binary);
    std::string name;
    std::getline(file, name, '\0');
    return name;
}
} // namespace

double peakMemory() {
#if defined(__linux__)
    std::ifstream status("/proc/self/status");
    for (std::string line; std::getline(status, line);)
        if (line.rfind("VmHWM:", 0) == 0) return double(std::atoll(line.c_str() + 6)) / 1024.0;
#elif defined(__APPLE__)
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) == 0) return double(usage.ru_maxrss) / 1048576.0;
#endif
    return 0.0;
}

BenchmarkTimes summarize(std::vector<double> times) {
    BenchmarkTimes result;
    if (times.empty()) return result;
    std::sort(times.begin(), times.end());
    result.count = times.size();
    result.median = times[times.size() / 2];
    result.p95 = times[std::min(times.size() - 1, times.size() * 95 / 100)];
    result.p99 = times[std::min(times.size() - 1, times.size() * 99 / 100)];
    result.slowest = times.back();
    return result;
}

const std::vector<BenchmarkStage>& benchmarkStages() {
    static const std::vector<BenchmarkStage> stages = [] {
        std::vector<BenchmarkStage> all;
        const auto add = [&](const char* name, bool high, int savings, int lods, float scale) {
            BenchmarkStage stage;
            stage.name = name;
            stage.high = high;
            stage.savings = savings;
            stage.objectLods = lods;
            stage.scale = scale;
            all.push_back(std::move(stage));
        };
        add("minimal", false, 0, 3, 0.75f);
        all.back().graphics = "all=off"; // the plain picture
        add("standard", false, 0, 0, 1.f);
        add("low", true, 3, 2, 1.f);
        add("medium", true, 2, 1, 1.f);
        add("high", true, 1, 1, 1.f);
        add("ultra", true, 0, 1, 1.f);
        return all;
    }();
    return stages;
}

bool parseBenchmarkStages(const std::string& list, std::vector<BenchmarkStage>& output, std::string& error) {
    std::vector<std::string> wanted;
    std::istringstream words(list);
    for (std::string word; std::getline(words, word, ',');) wanted.push_back(word);
    std::vector<BenchmarkStage> chosen;
    std::string names;
    for (const auto& stage : benchmarkStages()) {
        names += (names.empty() ? "" : ", ") + stage.name;
        if (list == "all" || std::find(wanted.begin(), wanted.end(), stage.name) != wanted.end()) chosen.push_back(stage);
    }
    for (const auto& word : wanted)
        if (word != "all" && std::none_of(chosen.begin(), chosen.end(), [&](const auto& stage) { return stage.name == word; })) chosen.clear();
    if (chosen.empty()) { error = "--benchmark-stages takes all or some of " + names; return false; }
    output = std::move(chosen);
    return true;
}

std::string benchmarkTable(const std::vector<BenchmarkStage>& stages) {
    std::string out = "Stage     size        median ms  95 % ms   99 % ms  slowest ms  game ms  load ms  memory MB  pictures/s\n", best;
    for (const auto& stage : stages) {
        char line[200];
        if (stage.frame.count == 0) std::snprintf(line, sizeof line, "%-9s not available: %.140s\n", stage.name.c_str(), stage.problem.c_str());
        else std::snprintf(line, sizeof line, "%-9s %4dx%-6d %9.1f %8.1f %9.1f %11.1f %8.1f %8.0f %10.0f %11.0f%s\n", stage.name.c_str(), stage.width, stage.height, stage.frame.median,
                           stage.frame.p95, stage.frame.p99, stage.frame.slowest, stage.simulation.median, stage.loadMilliseconds, stage.peakMegabytes, 1000.0 / std::max(0.01, stage.frame.median), stage.fluent() ? "  fluent" : "");
        out += line;
        if (stage.fluent()) best = stage.name;
    }
    return out + (best.empty() ? "No stage is fluent here (30 pictures a second)\n" : "Heaviest fluent stage: " + best + '\n');
}

bool writeBenchmarkReport(const std::string& file, const std::string& project, const std::string& level, const std::vector<BenchmarkStage>& stages, std::string& error) {
    auto report = object();
    report.obj["formatVersion"] = number(1);
    report.obj["project"] = text(project);
    report.obj["level"] = text(level);
    report.obj["engine"] = text(buildInfo().engineVersion);
    auto machine = object();
    const auto device = fuhgl::gl::queryDeviceInfo();
    machine.obj["platform"] = text(platformName());
    machine.obj["processor"] = text(processorName());
    machine.obj["board"] = text(boardName());
    machine.obj["threads"] = number(std::thread::hardware_concurrency());
    machine.obj["graphics"] = text(device.renderer);
    machine.obj["graphicsVersion"] = text(device.versionString);
    report.obj["machine"] = std::move(machine);
    Json list;
    list.type = Json::Type::Array;
    std::string best;
    for (const auto& stage : stages) {
        auto one = object();
        one.obj["name"] = text(stage.name);
        one.obj["quality"] = text(stage.high ? "high" : "standard");
        if (stage.high) one.obj["savings"] = number(stage.savings);
        one.obj["objectLods"] = number(stage.objectLods);
        if (stage.frame.count == 0) one.obj["problem"] = text(stage.problem);
        else {
            one.obj["width"] = number(stage.width);
            one.obj["height"] = number(stage.height);
            one.obj["frames"] = number(double(stage.frame.count));
            one.obj["frameMs"] = timesJson(stage.frame);
            one.obj["simulationMs"] = timesJson(stage.simulation);
            one.obj["loadMs"] = number(stage.loadMilliseconds);
            if (stage.peakMegabytes > 0.0) one.obj["peakMemoryMB"] = number(stage.peakMegabytes);
            one.obj["fluent"] = truth(stage.fluent());
        }
        if (stage.fluent()) best = stage.name;
        list.arr.push_back(std::move(one));
    }
    report.obj["stages"] = std::move(list);
    report.obj["heaviestFluentStage"] = best.empty() ? Json{} : text(best);
    std::ofstream out(std::filesystem::u8path(file), std::ios::binary | std::ios::trunc);
    out << fuhglgraphics::io::writeJson(report) << '\n';
    if (!out) { error = "Cannot write " + file; return false; }
    return true;
}

} // namespace fuhgame::host
