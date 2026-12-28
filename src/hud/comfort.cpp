#include <fuhgame/hud/comfort.hpp>

#include <algorithm>

namespace fuhgame::hud {
namespace {
Comfort wantedNow;
}
void setComfort(const Comfort& wanted) {
    wantedNow = wanted;
    wantedNow.size = std::clamp(wanted.size, .75f, 1.5f);
}
const Comfort& comfort() { return wantedNow; }

HudStyle comfortable(HudStyle style) {
    style.size *= wantedNow.size;
    if (wantedNow.clearColours) {
        style.good = {.13f, .47f, .80f, 1.f};
        style.danger = {.90f, .49f, .05f, 1.f};
        style.hitOwn = {1.f, .60f, .16f, 1.f};
    }
    return style;
}

fuhgl::math::Vec3 fitLight(bool fits) {
    if (wantedNow.clearColours) return fits ? fuhgl::math::Vec3{.02f, .14f, .48f} : fuhgl::math::Vec3{.50f, .20f, .01f};
    return fits ? fuhgl::math::Vec3{.02f, .30f, .06f} : fuhgl::math::Vec3{.42f, .02f, .01f};
}

} // namespace fuhgame::hud
