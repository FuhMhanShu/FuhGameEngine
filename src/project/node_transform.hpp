#pragma once

#include <fuhglgraphics/scene/node.hpp>

namespace fuhgame::project::detail {
/// Shared rotation convention for authored prefab and level TRS.
inline void applyNodeTransform(fuhglgraphics::scene::Node& node,
    fuhgl::math::Vec3 translation, fuhgl::math::Vec3 degrees, fuhgl::math::Vec3 scale) {
    constexpr float radiansPerDegree = 0.01745329251994329577f;
    const auto x = fuhgl::math::fromAxisAngle(degrees.x * radiansPerDegree, {1.f, 0.f, 0.f});
    const auto y = fuhgl::math::fromAxisAngle(degrees.y * radiansPerDegree, {0.f, 1.f, 0.f});
    const auto z = fuhgl::math::fromAxisAngle(degrees.z * radiansPerDegree, {0.f, 0.f, 1.f});
    node.translation = translation;
    node.rotation = fuhgl::math::normalize(z * y * x);
    node.scale = scale;
    node.touch();
}
} // namespace fuhgame::project::detail
