// The stages of --benchmark-stages, their evaluation and the report.
#include "../tools/player/benchmark.hpp"

#include <fuhglgraphics/io/json.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace fuhgame::host;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main() {
    std::vector<double> times;
    for (int i = 100; i > 0; --i) times.push_back(i);
    const auto summary = summarize(times);
    CHECK(summary.count == 100 && summary.median == 51 && summary.p95 == 96 && summary.p99 == 100 && summary.slowest == 100 && summarize({}).count == 0);

    std::vector<BenchmarkStage> stages;
    std::string error;
    CHECK(parseBenchmarkStages("all", stages, error) && stages.size() == benchmarkStages().size());
    CHECK(parseBenchmarkStages("high,minimal", stages, error) && stages.size() == 2 && stages[0].name == "minimal"); // light to heavy
    CHECK(!parseBenchmarkStages("minimal,turbo", stages, error) && stages.size() == 2 && error.find("ultra") != std::string::npos);

    stages[0].width = 960;
    stages[0].height = 540;
    stages[0].frame = summarize({20, 21, 22});
    stages[0].simulation = summarize({1, 1, 1});
    stages[1].problem = "needs OpenGL 3.3";
    CHECK(stages[0].fluent() && !stages[1].fluent());
    const auto table = benchmarkTable(stages);
    CHECK(table.find("Heaviest fluent stage: minimal") != std::string::npos && table.find("not available: needs OpenGL 3.3") != std::string::npos);

    const auto file = std::filesystem::temp_directory_path() / "fuhgame-benchmark-test.json";
    CHECK(writeBenchmarkReport(file.u8string(), "P", "l", stages, error)); // without graphics the names stay empty
    std::ifstream input(file);
    fuhglgraphics::io::Json report;
    CHECK(fuhglgraphics::io::parseJson({std::istreambuf_iterator<char>(input), {}}, report));
    CHECK(report.at("heaviestFluentStage").str == "minimal" && report.at("stages").size() == 2 && report.at("stages")[0].at("frameMs").at("p99").number == 22 && report.at("stages")[1].contains("problem") && report.at("machine").contains("board"));
    input.close();
    std::filesystem::remove(file);
    CHECK(!writeBenchmarkReport("/no/such/folder/x.json", "P", "l", stages, error));
    if (!failures) std::puts("benchmark ok");
    return failures ? 1 : 0;
}
