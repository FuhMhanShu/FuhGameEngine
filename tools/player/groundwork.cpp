#include "groundwork.hpp"

#include "play_weather.hpp"

#include <fuhgame/project/level_world.hpp>
#include <fuhgame/runtime/scenery_ground.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::host {
using fuhgl::math::Vec3;
using fuhglgraphics::procedural::Era;
using fuhglgraphics::procedural::StreetSurface;

namespace {
constexpr float around = 25.f; // metres: the hero may cross somewhere else than expected
}

bool Groundwork::useful(const project::LevelDocument& level) {
    return level.world && level.world->kind != project::LevelWorldKind::Dungeon && level.world->landscape;
}

int Groundwork::chunksPerSide(const fuhglgraphics::procedural::GeneratedWorld& world) {
    return std::clamp(int(std::ceil(std::max(world.sizeX, world.sizeZ) / 128.f)), 2, 16);
}

StreetSurface Groundwork::pavement(const fuhglgraphics::procedural::GeneratedWorld& world) {
    return world.era == Era::Modern ? StreetSurface::Asphalt : world.era == Era::Antique ? StreetSurface::ConcreteSlabs : StreetSurface::Fieldstones;
}

physics::LandscapeLook Groundwork::look(const project::LevelLandscape& landscape, const fuhglgraphics::procedural::GeneratedWorld& world, bool high) {
    physics::LandscapeLook result;
    result.instancedPlants = high; // the standard renderer draws the baked chunk meshes
    const auto surface = pavement(world);
    // Stones larger than in reality: from the strategy camera real ones are only noise.
    const float tile = (surface == StreetSurface::Fieldstones ? 1.6f : 2.2f) * fuhglgraphics::procedural::streetTileMeters(surface).x;
    const bool worn = landscape.roadWear > 0 && surface != StreetSurface::Asphalt;
    result.prepare = [tile, &world, worn](fuhglgraphics::world::ChunkData& chunk) {
        prepareTownChunk(chunk, tile, 2.5f, worn ? &world : nullptr);
        joinHouses(chunk, world);
    };
    return result;
}

Groundwork::Groundwork(const Setup& setup, const std::optional<Vec3>& arrival) : setup_(setup) {
    const auto& world = *setup.world;
    const auto& landscape = *setup.level->world->landscape;
    std::string error;
    std::vector<project::LevelPlacement> placements;
    std::vector<Vec3> places;
    if (project::resolveLevel(*setup.level, *setup.manifest, {}, placements, error))
        for (const auto& placement : placements) {
            const auto& t = placement.transform.translation;
            places.push_back({float(t[0]), float(t[1]), float(t[2])});
        }
    plan_ = std::make_unique<LivingLandscape::Plan>(world, landscape, setup.high, places);
    if (landscape.roadWear > 0) wayside = std::make_unique<Wayside>(world, setup.high);
    horizon = surroundings(world);
    if (!arrival) return;
    physics::StreamedScene::buildAhead(world, chunksPerSide(world), lods(setup.objectLods), look(landscape, world, setup.high), *arrival, around, chunks);
    if (!landscape.walkAll) return;
    physics::CollisionWorld solid(world);
    std::size_t triangles = 0;
    if (!runtime::addSolidScenery(landscape, [&](float x, float z) { return world.heightAt(x, z); },
            [&](const std::string& name) { return setup.meshes->find(setup.root, *setup.manifest, name, error); }, solid, triangles, error) ||
        !grid.buildLand(solid, 0.4f, 1.8f, error)) grid.clear();
}

bool Groundwork::upload() {
    for (auto& entry : chunks)
        if (!entry.second.uploaded) {
            if (!entry.second.uploadNext()) chunks.erase(chunks.find(entry.first)); // the level tries again
            return true;
        }
    return (wayside && wayside->upload()) || living().upload();
}

LivingLandscape& Groundwork::living() {
    if (!living_) {
        living_ = std::make_unique<LivingLandscape>(*setup_.world, *setup_.level->world->landscape, std::move(*plan_));
        plan_.reset();
    }
    return *living_;
}

std::unique_ptr<LivingLandscape> Groundwork::takeLiving() {
    living();
    return std::move(living_);
}

bool Groundwork::fits(const fuhglgraphics::procedural::GeneratedWorld& world, bool high, int objectLods) const {
    return setup_.world == &world && setup_.high == high && setup_.objectLods == objectLods;
}

} // namespace fuhgame::host
