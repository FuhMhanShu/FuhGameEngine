#include <fuhgame/runtime/siting.hpp>

#include <fuhgl/math/func.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {

void syncSites(entity::Registry& registry, ModuleAnchors& anchors, std::map<std::string, bool>& own) {
    syncSites(registry, {[&](const std::string& id) { return anchors.count(id) > 0; },
                         [&](const std::string& id, fuhgl::math::Vec3 at, float turn) { anchors[id] = {at, turn}; },
                         [&](const std::string& id) { anchors.erase(id); }}, own);
}

void syncSites(entity::Registry& registry, const SiteStore& store, std::map<std::string, bool>& own) {
    for (auto& [id, present] : own) present = false;
    registry.each<Site>([&](entity::Entity, Site& site) {
        const auto mine = own.find(site.id);
        if (site.id.empty() || (mine == own.end() && store.has(site.id))) return; // the level comes first
        own[site.id] = true;
        store.put(site.id, site.at, fuhgl::math::radians(site.turn));
    });
    for (auto site = own.begin(); site != own.end();) {
        if (site->second) { ++site; continue; }
        store.drop(site->first);
        site = own.erase(site);
    }
}

bool siteFits(const NavGrid& grid, fuhgl::math::Vec3& at, const Siting& siting) {
    const float turn = fuhgl::math::radians(siting.turn), c = std::cos(turn), s = std::sin(turn);
    const int nx = std::max(1, int(std::ceil(2.f * siting.halfX / NavGrid::cell))), nz = std::max(1, int(std::ceil(2.f * siting.halfZ / NavGrid::cell)));
    float low = 1e30f, high = -1e30f;
    for (int i = 0; i <= nx; ++i)
        for (int k = 0; k <= nz; ++k) {
            const float x = siting.halfX * (2.f * float(i) / float(nx) - 1.f), z = siting.halfZ * (2.f * float(k) / float(nz) - 1.f);
            int column = 0, row = 0;
            const fuhgl::math::Vec3 point{at.x + c * x + s * z, at.y, at.z - s * x + c * z};
            if (!grid.cellAt(point, column, row) || !grid.walkable(column, row)) return false;
            low = std::min(low, grid.ground(column, row));
            high = std::max(high, grid.ground(column, row));
        }
    if (high - low > siting.steep) return false;
    at.y = high;
    return true;
}

bool siteClear(const physics::CollisionWorld& collision, fuhgl::math::Vec3 at, const Siting& siting) {
    constexpr float piece = 0.5f, lift = 0.35f, sky = 60.f; // columns of half a metre; kerbs and doorsteps are no obstacle
    const float turn = fuhgl::math::radians(siting.turn), c = std::cos(turn), s = std::sin(turn);
    const int nx = std::max(1, int(std::ceil(2.f * siting.halfX / piece))), nz = std::max(1, int(std::ceil(2.f * siting.halfZ / piece)));
    const float top = std::max(siting.height, lift + 0.1f);
    for (int i = 0; i <= nx; ++i)
        for (int k = 0; k <= nz; ++k) {
            const float x = siting.halfX * (2.f * float(i) / float(nx) - 1.f), z = siting.halfZ * (2.f * float(k) / float(nz) - 1.f);
            const fuhgl::math::Vec3 foot{at.x + c * x + s * z, at.y + lift, at.z - s * x + c * z};
            const physics::Aabb column{foot - fuhgl::math::Vec3{piece * 0.5f, 0.f, piece * 0.5f}, {foot.x + piece * 0.5f, at.y + top, foot.z + piece * 0.5f}};
            if (collision.meshBlocks(column, 2.f, physics::staticLayer)) return false; // 2: no triangle counts as ground
            for (const auto& box : collision.boxes())
                if (box.layer & physics::staticLayer && box.bounds.minimum.x < column.maximum.x && box.bounds.maximum.x > column.minimum.x && box.bounds.minimum.y < column.maximum.y &&
                    box.bounds.maximum.y > column.minimum.y && box.bounds.minimum.z < column.maximum.z && box.bounds.maximum.z > column.minimum.z) return false;
            physics::RayHit hit;
            if (collision.raycast(foot, foot + fuhgl::math::Vec3{0.f, sky, 0.f}, hit, physics::staticLayer)) return false; // indoors or under a roof
        }
    return true;
}

} // namespace fuhgame::runtime
