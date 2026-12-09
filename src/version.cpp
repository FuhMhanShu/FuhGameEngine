#include <fuhgame/core/version.hpp>
#include <fuhglgraphics/version.hpp>

namespace fuhgame {

BuildInfo buildInfo() noexcept {
    return {FUHGAME_VERSION_STRING, fuhglgraphics::versionString()};
}

} // namespace fuhgame
