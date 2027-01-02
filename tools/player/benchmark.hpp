#pragma once

/// @file benchmark.hpp
/// @brief Measures a level in several graphics stages, one after the other, and reports which one runs fluently.

#include <cstddef>
#include <string>
#include <vector>

namespace fuhgame::host {

struct BenchmarkTimes { std::size_t count = 0; double median = 0.0, p95 = 0.0, p99 = 0.0, slowest = 0.0; }; ///< milliseconds
BenchmarkTimes summarize(std::vector<double> times);

struct BenchmarkStage {
    std::string name;
    bool high = false;     ///< deferred renderer, needs OpenGL 3.3
    int savings = 0;       ///< of the deferred renderer, 0 = full picture .. 3
    int objectLods = 1;    ///< detail levels of buildings and plants, 0 = as the game chooses for this graphics card
    float scale = 1.f;     ///< of the picture size
    std::string graphics;  ///< options of the picture, see runtime::changeGraphics(); empty = as given
    // Measured:
    int width = 0, height = 0;
    BenchmarkTimes frame, simulation; ///< simulation is part of the frame
    double loadMilliseconds = 0.0;    ///< from the start of the stage to its first picture
    double peakMegabytes = 0.0;       ///< memory of the whole program so far, 0 = not known here
    std::string problem;   ///< why it could not run
    bool fluent() const { return frame.count > 0 && frame.p95 <= 1000.0 / 30.0; } ///< 95 % of the pictures at 30 a second or better
};

/// The most memory this program has needed so far, in megabytes; 0 where the system does not say.
double peakMemory();

/// From light to heavy: minimal, standard, low, medium, high, ultra.
const std::vector<BenchmarkStage>& benchmarkStages();
/// "all" or names separated by commas; keeps the order from light to heavy.
bool parseBenchmarkStages(const std::string& text, std::vector<BenchmarkStage>& output, std::string& error);
std::string benchmarkTable(const std::vector<BenchmarkStage>& stages);
/// JSON with the machine, every stage and the heaviest fluent one. Needs a current graphics context.
bool writeBenchmarkReport(const std::string& file, const std::string& project, const std::string& level, const std::vector<BenchmarkStage>& stages, std::string& error);

} // namespace fuhgame::host
