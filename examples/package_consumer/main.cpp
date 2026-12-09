#include <fuhgame/core/version.hpp>
#include <iostream>
#include <string_view>

int main() {
    const auto versions = fuhgame::buildInfo();
    std::cout << "FuhGameEngine " << versions.engineVersion
              << ", FuhGlGraphics " << versions.graphicsVersion << '\n';
    return std::string_view(versions.engineVersion) == EXPECTED_ENGINE_VERSION
        && !std::string_view(versions.graphicsVersion).empty() ? 0 : 1;
}
