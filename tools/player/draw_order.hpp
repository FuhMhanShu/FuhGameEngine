#pragma once

#include <fuhgl/math/mat.hpp>
#include <fuhgl/render/lod.hpp>
#include <fuhgl/render/scene.hpp>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

namespace fuhgame::host {

/// Savings of the standard renderer only for graphics below OpenGL 3.3, such as the Raspberry Pi 5.
/// Anything newer keeps every lamp and the full detail; the high renderer has its own savings levels.
constexpr std::size_t standardLamps(bool oldGraphics) { return oldGraphics ? 3 : 10; }
constexpr int standardObjectLods(bool oldGraphics) { return oldGraphics ? 3 : 1; }

/// Near things first, so the depth test drops the hidden pixels behind them before their light is computed.
/// For the standard renderer, which lights every pixel it draws. Items without a known size keep their order at the end.
/// `sphereOf(item, sphere)` gives the bounding sphere in world space (w = radius) and returns false if there is none.
template <class Item, class SphereOf>
void sortFrontToBack(std::vector<Item>& items, const fuhgl::math::Vec3& eye, SphereOf&& sphereOf) {
    std::vector<std::pair<float, std::size_t>> order;
    order.reserve(items.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        fuhgl::math::Vec4 sphere{};
        const bool known = sphereOf(items[i], sphere);
        order.emplace_back(known ? length(fuhgl::math::Vec3{sphere.x, sphere.y, sphere.z} - eye) - sphere.w : std::numeric_limits<float>::max(), i);
    }
    std::sort(order.begin(), order.end()); // the index breaks ties: the same picture every time
    std::vector<Item> sorted;
    sorted.reserve(items.size());
    for (const auto& entry : order) sorted.push_back(std::move(items[entry.second]));
    items = std::move(sorted);
}

inline void sortFrontToBack(std::vector<fuhgl::render::DrawItem>& items, const fuhgl::math::Vec3& eye) {
    sortFrontToBack(items, eye, [](const fuhgl::render::DrawItem& item, fuhgl::math::Vec4& sphere) {
        if (!item.lod) return false;
        const auto local = item.lod->boundingSphere();
        const auto at = item.model * fuhgl::math::Vec4{local.x, local.y, local.z, 1.f};
        sphere = {at.x, at.y, at.z, local.w}; // the scale of the model is left out: it only decides the order
        return true;
    });
}

} // namespace fuhgame::host
