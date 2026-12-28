#include "living_landscape.hpp"

#include <fuhgame/project/field_mesh.hpp>
#include "play_weather.hpp"

#include <fuhgame/project/level_world.hpp>
#include <fuhgl/gl/types.hpp>
#include <fuhglgraphics/procedural/building_materials.hpp>
#include <fuhglgraphics/procedural/detail_materials.hpp>
#include <fuhglgraphics/procedural/grass.hpp>
#include <fuhglgraphics/procedural/street_materials.hpp>
#include <fuhglgraphics/procedural/wildflowers.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <tuple>

namespace fuhgame::host {
namespace procedural = fuhglgraphics::procedural;
namespace render = fuhglgraphics::render;
using fuhgl::math::Mat4;
using fuhgl::math::Vec3;

namespace {
constexpr int roofKey = 100, streetKey = 200, detailKey = 300, trackKey = 301, rowKey = 302, beamKey = 303, turfKey = 304;
constexpr float impostorDistance = 130.f; // metres; closer the single branches show

fuhgl::Texture repeating(int size, const std::vector<unsigned char>& rgba) {
    fuhgl::Texture t(fuhgl::Texture::Target::Tex2D);
    t.bind();
    t.setImage2D(0, fuhgl::gl::GL_RGBA8, size, size, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, rgba.data());
    t.generateMipmap();
    t.setParameteri(fuhgl::gl::GL_TEXTURE_MIN_FILTER, fuhgl::gl::GL_LINEAR_MIPMAP_LINEAR);
    t.setParameteri(fuhgl::gl::GL_TEXTURE_MAG_FILTER, fuhgl::gl::GL_LINEAR);
    t.setParameteri(fuhgl::gl::GL_TEXTURE_WRAP_S, fuhgl::gl::GL_REPEAT);
    t.setParameteri(fuhgl::gl::GL_TEXTURE_WRAP_T, fuhgl::gl::GL_REPEAT);
    return t;
}
} // namespace

SurfaceTextures::Set& SurfaceTextures::load(int key) {
    const auto found = sets_.find(key);
    if (found != sets_.end()) return found->second;
    const auto data = key == detailKey ? procedural::makeDetailAtlas(256)
                    : key == trackKey ? procedural::makeTrackTextures(512)
                    : key == rowKey ? procedural::makeCropRowTextures(256)
                    : key == turfKey ? procedural::makeTurfTextures(512)
                    : key == beamKey ? procedural::makeBeamTextures(256)
                    : key >= streetKey ? procedural::makeStreetTextures(static_cast<procedural::StreetSurface>(key - streetKey), 512)
                    : key >= roofKey ? procedural::makeRoofTextures(static_cast<procedural::RoofMaterial>(key - roofKey), 256)
                                     : procedural::makeFacadeTextures(static_cast<procedural::FacadeMaterial>(key), 256);
    Set set;
    set.albedo = repeating(data.size, data.albedo);
    set.height = repeating(data.size, data.height);
    set.normal = repeating(data.size, data.normal);
    if (key == detailKey) // farther levels would mix neighbouring materials
        for (auto* texture : {&set.albedo, &set.height, &set.normal}) {
            texture->bind();
            texture->setParameteri(fuhgl::gl::GL_TEXTURE_MAX_LEVEL, 4);
        }
    set.parallax = data.parallaxScale;
    set.roughness = data.roughness;
    return sets_.emplace(key, std::move(set)).first->second;
}

void SurfaceTextures::apply(fuhglgraphics::scene::MeshEntry& entry, Set& set) const {
    entry.albedoTexture = &set.albedo;
    entry.normalMap = &set.normal;
    entry.heightMap = &set.height;
    entry.parallaxScale = set.parallax;
    entry.parallaxLayers = 16;
    entry.roughness = set.roughness;
}

void SurfaceTextures::applyFacade(fuhglgraphics::scene::MeshEntry& entry, int facade) {
    apply(entry, load(std::clamp(facade, 0, 5)));
    entry.materialId = facadeId;
}
void SurfaceTextures::applyRoof(fuhglgraphics::scene::MeshEntry& entry, int roof) {
    apply(entry, load(roofKey + std::clamp(roof, 0, 5)));
    entry.materialId = roofId;
}

void SurfaceTextures::applyStreet(fuhglgraphics::scene::MeshEntry& entry, int street) {
    apply(entry, load(streetKey + std::clamp(street, 0, int(procedural::StreetSurface::Count) - 1)));
    entry.materialId = streetId;
}

void SurfaceTextures::applyDetail(fuhglgraphics::scene::MeshEntry& entry) {
    apply(entry, load(detailKey));
    const float gain = 1.f / procedural::kDetailBrightness;
    entry.albedo = {gain, gain, gain};
    entry.materialId = detailId;
}

fuhgl::render::MeshData SurfaceTextures::rocky(const fuhgl::render::MeshData& mesh, float size) {
    constexpr std::size_t floats = fuhgl::render::MeshData::kFloatsPerVertex;
    const auto rock = procedural::DetailMaterial::Rock;
    const auto tile = procedural::detailTileMeters(rock);
    fuhgl::render::MeshData out;
    out.indices.reserve(mesh.indices.size());
    std::map<std::tuple<std::uint32_t, int, int, int>, std::uint32_t> made;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        Vec3 normal{}, middle{};
        for (int k = 0; k < 3; ++k) {
            const float* v = &mesh.vertices[mesh.indices[t + std::size_t(k)] * floats];
            normal = normal + Vec3{v[3], v[4], v[5]};
            middle = middle + Vec3{v[0], v[1], v[2]} * (1.f / 3.f);
        }
        const float x = std::abs(normal.x), y = std::abs(normal.y), z = std::abs(normal.z);
        const int axis = y >= x && y >= z ? 1 : x >= z ? 0 : 2;
        const auto across = [&](const Vec3& p) { return (axis == 0 ? p.z : p.x) / (tile.x * size); };
        const auto along = [&](const Vec3& p) { return (axis == 1 ? p.z : p.y) / (tile.y * size); };
        const int shiftU = int(std::floor(across(middle) / 8.f)) * 8, shiftV = int(std::floor(along(middle) / 8.f)) * 8; // whole tiles, stays inside the cell
        for (int k = 0; k < 3; ++k) {
            const auto index = mesh.indices[t + std::size_t(k)];
            const auto [at, fresh] = made.try_emplace({index, axis, shiftU, shiftV}, std::uint32_t(out.vertexCount()));
            if (fresh) {
                const float* v = &mesh.vertices[index * floats];
                out.vertices.insert(out.vertices.end(), v, v + floats);
                const Vec3 p{v[0], v[1], v[2]};
                out.vertices[out.vertices.size() - 2] = across(p) - float(shiftU) + procedural::kDetailStride * float(int(rock));
                out.vertices[out.vertices.size() - 1] = along(p) - float(shiftV);
            }
            out.indices.push_back(at->second);
        }
    }
    return out;
}

void SurfaceTextures::applyTrack(fuhglgraphics::scene::MeshEntry& entry) { apply(entry, load(trackKey)); }

void SurfaceTextures::applyRows(fuhglgraphics::scene::MeshEntry& entry) {
    apply(entry, load(rowKey));
    const float gain = 1.f / procedural::kRowBrightness;
    entry.albedo = {gain, gain, gain};
}

void SurfaceTextures::applyTurf(fuhglgraphics::scene::MeshEntry& entry) {
    apply(entry, load(turfKey));
    const float gain = 1.f / procedural::kDetailBrightness;
    entry.albedo = {gain, gain, gain};
}

void SurfaceTextures::applyBeams(fuhglgraphics::scene::MeshEntry& entry) {
    apply(entry, load(beamKey));
    const float gain = 1.f / procedural::kDetailBrightness;
    entry.albedo = {gain, gain, gain};
}

int SurfaceTextures::roofNamed(const std::string& name) {
    int index = 0;
    for (const char* known : {"clay-tiles", "slate", "shingles", "roof-thatch", "metal", "membrane"}) { // order of procedural::RoofMaterial
        if (name == known) return index;
        ++index;
    }
    return -1;
}

int SurfaceTextures::facadeNamed(const std::string& name) {
    int index = 0;
    for (const char* known : {"brick", "plaster", "stone", "wood", "adobe", "concrete"}) {
        if (name == known) return index;
        ++index;
    }
    return -1;
}

/// Meadows end gradually: towards every edge (paths, clearings, the end of the planted disc) the tufts
/// become fewer and lower instead of stopping at a line.
static void softenEdges(procedural::GrassField& field) {
    static constexpr float cell = 1.5f;
    std::map<std::pair<int, int>, int> count;
    const auto key = [](const Mat4& m) { return std::pair<int, int>{int(std::floor(m.m[12] / cell)), int(std::floor(m.m[14] / cell))}; };
    std::size_t total = 0;
    for (const auto& layer : field.layers) for (const auto& m : layer.transforms) { ++count[key(m)]; ++total; }
    if (count.empty()) return;
    const float usual = float(total) / float(count.size());
    for (auto& layer : field.layers) {
        std::vector<Mat4> kept;
        kept.reserve(layer.transforms.size());
        for (auto m : layer.transforms) {
            const auto [x, z] = key(m);
            float around = 0.f;
            for (int dz = -2; dz <= 2; ++dz)
                for (int dx = -2; dx <= 2; ++dx)
                    if (const auto found = count.find({x + dx, z + dz}); found != count.end()) around += std::min(float(found->second), usual);
            const float full = std::clamp((around / (25.f * usual) - 0.35f) / 0.5f, 0.f, 1.f); // about 0.5 at a straight edge
            const float dice = std::sin(m.m[12] * 127.1f + m.m[14] * 311.7f) * 43758.547f;
            if (dice - std::floor(dice) > 0.15f + 0.85f * full) continue;
            const float height = 0.45f + 0.55f * full;
            for (int i = 0; i < 12; ++i) if (i % 4 != 3) m.m[i] *= height;
            kept.push_back(m);
        }
        layer.transforms = std::move(kept);
    }
}

/// Not buildLodChain: merging edges makes loose leaves vanish.
static LivingLandscape::Filling plant(const fuhgl::render::MeshData& mesh, std::vector<Mat4> at, int room, float bend) {
    LivingLandscape::Filling filling;
    filling.levels = {mesh, project::distantPlant(mesh, 0.45f), project::distantPlant(mesh, 0.16f)};
    filling.distances = {55.f, 150.f};
    filling.at = std::move(at);
    filling.room = room;
    filling.bend = bend;
    return filling;
}

LivingLandscape::LivingLandscape(const procedural::GeneratedWorld& world, const project::LevelLandscape& settings, Plan plan)
    : world_(world), living_(settings.life), dayLife_(std::move(plan.day)), nightLife_(std::move(plan.night)), flocks_(std::move(plan.flocks)),
      grassShown_(plan.tufts), flowersShown_(plan.flowers), forestShown_(plan.trees),
      breeze_(world, float(settings.wind), float(settings.windDirection) * 0.01745329f, settings.life) {
    plants_.builtinShader = true;
    plants_.roughness = 0.9f;
    sward_.builtinShader = true;
    sward_.roughness = 0.9f;
    sward_.albedo = {1.3f, 1.28f, 1.15f};
    for (auto& filling : plan.grass) grass_.emplace_back(), later(grass_.back(), std::move(filling));
    for (auto& filling : plan.forest) forest_.emplace_back(), later(forest_.back(), std::move(filling));
    for (auto& [prototype, filling] : plan.plants) later(prototypes_[prototype], std::move(filling));
    for (auto& data : plan.flowerTiles) {
        flowerTiles_.emplace_back();
        auto kept = std::make_shared<fuhgl::render::MeshData>(std::move(data));
        uploads_.push_back([kept, &tile = flowerTiles_.back()] { tile.setMeshData(*kept); });
    }
}

LivingLandscape::Plan::Plan(const procedural::GeneratedWorld& world, const project::LevelLandscape& settings, bool high, const std::vector<Vec3>& places) {
    if (high && settings.grass > 0 && !places.empty()) {
        procedural::GrassParams params;
        params.seed = world.seed;
        params.density = 12.f; // the budget decides
        params.maxTufts = settings.grass;
        // One disc around all placements: overlapping discs would thin the grass out.
        Vec3 low = places.front(), top = low;
        for (const auto& p : places) {
            low = {std::min(low.x, p.x), 0.f, std::min(low.z, p.z)};
            top = {std::max(top.x, p.x), 0.f, std::max(top.z, p.z)};
        }
        params.focus.push_back({{(low.x + top.x) * 0.5f, (low.z + top.z) * 0.5f},
                                std::hypot(top.x - low.x, top.z - low.z) * 0.5f + 25.f});
        auto field = procedural::scatterGrass(world, params);
        const auto farmed = project::farmedPlaces(settings);
        const float clear = float(settings.clearRadius) * 0.6f; // grass may stand closer than trees
        for (auto& layer : field.layers) {
            auto& at = layer.transforms;
            at.erase(std::remove_if(at.begin(), at.end(), [&](const Mat4& m) {
                if (std::any_of(farmed.begin(), farmed.end(), [&](const Vec3& p) { return std::hypot(m.m[12] - p.x, m.m[14] - p.z) < 3.8f; })) return true;
                return std::any_of(places.begin(), places.end(), [&](const Vec3& p) {
                    return std::hypot(m.m[12] - p.x, m.m[14] - p.z) < clear; });
            }), at.end());
        }
        softenEdges(field);
        for (auto& layer : field.layers) {
            auto& at = layer.transforms;
            if (at.empty()) continue;
            // A meadow is lit like the ground it covers: normals mostly upwards, less contrast from root to tip.
            constexpr std::size_t step = fuhgl::render::MeshData::kFloatsPerVertex;
            Vec3 mean{};
            const auto corners = layer.tuft.vertexCount();
            for (std::size_t v = 0; v < corners; ++v)
                mean = mean + Vec3{layer.tuft.vertices[v * step + 6], layer.tuft.vertices[v * step + 7], layer.tuft.vertices[v * step + 8]} * (1.f / float(corners));
            for (std::size_t v = 0; v < corners; ++v) {
                float* f = &layer.tuft.vertices[v * step];
                const Vec3 n = fuhgl::math::normalize(Vec3{f[3], f[4], f[5]} * 0.35f + Vec3{0.f, 1.f, 0.f});
                const Vec3 c = Vec3{f[6], f[7], f[8]} * 0.35f + mean * 0.8f;
                f[3] = n.x, f[4] = n.y, f[5] = n.z, f[6] = c.x, f[7] = c.y, f[8] = c.z;
            }
            tufts += at.size();
            Filling filling;
            filling.levels = fuhgl::render::buildLodChain(layer.tuft, 2, 0.4f);
            if (filling.levels.size() > 1) filling.distances = {35.f};
            filling.at = std::move(at);
            filling.bend = 1.5f;
            filling.grass = true;
            grass.push_back(std::move(filling));
        }
    }
    if (settings.flowers > 0) addFlowers(world, settings, high, places);
    if (high) {
        // Woods on the hills around the map: a few of the map's own trees, far away and without shadows.
        std::map<int, std::vector<Mat4>> woods;
        std::vector<int> kinds;
        for (const auto& tree : world.trees)
            if (tree.prototype >= 0 && std::find(kinds.begin(), kinds.end(), tree.prototype) == kinds.end() && kinds.size() < 6) kinds.push_back(tree.prototype);
        if (!kinds.empty())
            for (const auto& spot : horizonTrees(world, 9000)) {
                const float size = float(settings.treeSize) * (1.6f + 0.9f * spot.variety);
                woods[kinds[std::size_t(spot.variety * 997.f) % kinds.size()]].push_back(
                    fuhgl::math::translate(spot.at) * fuhgl::math::rotateY(spot.variety * 6.283f) * fuhgl::math::scale(Vec3{size, size, size}));
            }
        for (auto& [kind, at] : woods) {
            trees += at.size();
            auto filling = plant(world.vegetationPrototypes[std::size_t(kind)], std::move(at), 0, 0.05f);
            filling.shadow = false;
            forest.push_back(std::move(filling));
        }
        // Trees and bushes of the map: sync() says which of them stand where the ground is loaded.
        std::map<int, int> count;
        for (const auto* all : {&world.trees, &world.bushes})
            for (const auto& one : *all)
                if (one.prototype >= 0 && one.prototype < int(world.vegetationPrototypes.size())) ++count[one.prototype];
        for (const auto& [prototype, number] : count) plants.emplace(prototype, plant(world.vegetationPrototypes[std::size_t(prototype)], {}, number, 0.1f));
    }
    if (!settings.life) return;
    procedural::AmbientLifeParams byDay;
    byDay.fireflies = false;
    byDay.maxDrawDistance = 160.f;
    procedural::AmbientLifeParams byNight;
    byNight.birds = byNight.fish = byNight.insects = byNight.particles = false;
    day = std::make_unique<procedural::AmbientLifeSystem>(procedural::AmbientLifeSystem::fromWorld(world, byDay));
    night = std::make_unique<procedural::AmbientLifeSystem>(procedural::AmbientLifeSystem::fromWorld(world, byNight));
    for (const auto& flock : settings.flocks) {
        // One system each: the size belongs to the system. Never right in front of the camera.
        procedural::LifeZone zone;
        zone.kind = procedural::LifeZone::Kind::BirdFlock;
        const float x = float(flock.x), z = float(flock.z);
        zone.center = {x, world.heightAt(x, z) + float(flock.height), z};
        zone.radius = float(flock.radius);
        zone.count = flock.count;
        procedural::AmbientLifeParams birds;
        birds.seed = world.seed ^ (0xB12Du + 977u * unsigned(flocks.size()));
        birds.birdScale = float(flock.size);
        birds.nearCullDistance = float(flock.radius);
        birds.maxDrawDistance = 160.f * std::max(1.f, float(flock.size));
        flocks.push_back(std::make_unique<procedural::AmbientLifeSystem>(std::vector<procedural::LifeZone>{zone}, world.windParams,
            [&world](float gx, float gz) { return world.heightAt(gx, gz); }, -1e9f, birds));
    }
}

void LivingLandscape::attach(fuhglgraphics::scene::Node& parent) {
    if (attached_) return;
    attached_ = true;
    while (upload()) {}
    for (auto* some : {&grass_, &forest_})
        for (auto& layer : *some) if (layer.capacity > 0) list_.push_back(&layer.batch);
    for (auto& tile : flowerTiles_) {
        auto& entry = parent.createChild("wildflowers").attach<fuhglgraphics::scene::MeshComponent>().addMesh(&tile);
        entry.castShadow = false;
        entry.roughness = 0.9f;
        entry.subsurface = 0.03f; // no ink around single petals
    }
    if (!living_) return;
    auto& component = parent.createChild("life").attach<fuhglgraphics::scene::MeshComponent>();
    component.meshes.reserve(2); // the entries keep their addresses
    body_ = &component.addMesh(nullptr);
    body_->castShadow = false;
    glow_ = &component.addMesh(nullptr);
    glow_->castShadow = false;
    glow_->emissive = {2.2f, 2.6f, 0.7f};
}

bool LivingLandscape::upload() {
    if (uploads_.empty()) return false;
    const auto work = std::move(uploads_.front());
    uploads_.pop_front();
    work();
    return true;
}

void LivingLandscape::later(Batch& batch, Filling filling) {
    auto kept = std::make_shared<Filling>(std::move(filling));
    uploads_.push_back([this, &batch, kept] { if (create(batch, *kept) && !kept->grass) uploads_.push_back([this, &batch] { picture(batch); }); });
}

/// Wild flowers: instanced in the wind with "high", otherwise fewer of them, joined to tiles.
void LivingLandscape::Plan::addFlowers(const procedural::GeneratedWorld& world, const project::LevelLandscape& settings, bool high, const std::vector<Vec3>& places) {
    procedural::WildflowerParams params;
    params.seed = world.seed + 7u;
    params.maxClumps = high ? settings.flowers : settings.flowers / 3;
    const auto farmed = project::farmedPlaces(settings);
    const float clear = std::max(1.5f, float(settings.clearRadius) * 0.35f);
    std::map<std::pair<int, int>, fuhgl::render::MeshData> tiles;
    for (auto& layer : procedural::scatterWildflowers(world, params)) {
        auto& at = layer.transforms;
        at.erase(std::remove_if(at.begin(), at.end(), [&](const Mat4& m) {
            const auto close = [&](float radius) { return [&m, radius](const Vec3& p) { return std::hypot(m.m[12] - p.x, m.m[14] - p.z) < radius; }; };
            return std::any_of(farmed.begin(), farmed.end(), close(3.8f)) || std::any_of(places.begin(), places.end(), close(clear));
        }), at.end());
        if (at.empty()) continue;
        flowers += at.size();
        const auto far = procedural::makeWildflowers(layer.kind, world.seed, false);
        if (high) {
            Filling filling;
            filling.levels = {procedural::makeWildflowers(layer.kind, world.seed), far};
            filling.distances = {30.f};
            filling.at = std::move(at);
            filling.bend = 1.2f;
            filling.grass = true;
            grass.push_back(std::move(filling));
            continue;
        }
        constexpr std::size_t step = fuhgl::render::MeshData::kFloatsPerVertex;
        for (const auto& m : at) {
            auto& tile = tiles[{int(std::floor(m.m[12] / 48.f)), int(std::floor(m.m[14] / 48.f))}];
            const auto first = unsigned(tile.vertexCount());
            for (std::size_t v = 0; v + step <= far.vertices.size(); v += step) {
                const float* f = &far.vertices[v];
                for (const float value : {m.m[0] * f[0] + m.m[4] * f[1] + m.m[8] * f[2] + m.m[12], m.m[1] * f[0] + m.m[5] * f[1] + m.m[9] * f[2] + m.m[13], m.m[2] * f[0] + m.m[6] * f[1] + m.m[10] * f[2] + m.m[14],
                                          0.f, 1.f, 0.f, f[6], f[7], f[8], 0.f, 0.f}) tile.vertices.push_back(value);
            }
            for (const auto i : far.indices) tile.indices.push_back(first + i);
        }
    }
    for (auto& [key, data] : tiles) flowerTiles.push_back(std::move(data));
}

bool LivingLandscape::create(Batch& batch, const Filling& filling) {
    const int room = std::max(filling.room, int(filling.at.size()));
    if (batch.capacity < room) {
        if (batch.lod.levelCount() == 0) {
            std::vector<fuhgl::render::Mesh> levels(filling.levels.size());
            for (std::size_t i = 0; i < levels.size(); ++i) levels[i].setMeshData(filling.levels[i]);
            if (!batch.lod.create(std::move(levels), filling.distances)) return false;
        }
        const int capacity = room + 8;
        if (!batch.batch.create(batch.lod, capacity)) { batch.capacity = 0; return false; }
        batch.capacity = capacity;
        batch.batch.material = filling.grass ? &sward_ : &plants_;
        batch.batch.wind = filling.bend;
        batch.batch.castShadow = !filling.grass && filling.shadow;
        batch.batch.subsurface = 0.35f; // marks thin leaves, see comicPlantInk
    }
    if (!filling.at.empty()) batch.batch.setTransforms(filling.at.data(), int(filling.at.size()));
    return true;
}

/// Far away one quad with a picture of the plant replaces its mesh.
void LivingLandscape::picture(Batch& batch) {
    fuhglgraphics::render::ImpostorBakeParams bake;
    bake.material = &plants_;
    if (batch.picture.bake(batch.lod.level(0), bake)) batch.batch.setImpostor(&batch.picture, impostorDistance);
}

void LivingLandscape::sync(const physics::StreamedScene& chunks) {
    if (chunks.revision() == revision_) return;
    revision_ = chunks.revision();
    std::map<int, std::vector<Mat4>> standing;
    std::map<int, bool> bush;
    chunks.forEachInstances([&](const fuhglgraphics::world::ChunkInstances& set) {
        auto& all = standing[set.prototype];
        all.insert(all.end(), set.world.begin(), set.world.end());
        bush[set.prototype] = set.kind == fuhglgraphics::world::ChunkMeshKind::Bushes;
    });
    list_.clear();
    plantsShown_ = 0;
    if (grassOn_) for (auto& layer : grass_) if (layer.capacity > 0) list_.push_back(&layer.batch);
    for (auto& layer : forest_) if (layer.capacity > 0) list_.push_back(&layer.batch);
    for (const auto& [prototype, at] : standing) {
        if (at.empty() || prototype < 0 || prototype >= int(world_.vegetationPrototypes.size())) continue;
        auto& batch = prototypes_[prototype];
        if (batch.capacity < int(at.size())) continue; // cannot happen: there is room for all of the map
        batch.batch.setTransforms(at.data(), int(at.size()));
        batch.batch.wind = bush[prototype] ? 0.5f : 0.10f;
        plantsShown_ += at.size();
        list_.push_back(&batch.batch);
    }
}

void LivingLandscape::setGrass(bool on) {
    if (on == grassOn_) return;
    grassOn_ = on;
    revision_ = 0; // the next sync() lists what is drawn
}

void LivingLandscape::update(float seconds, const Breeze::Sky& sky, Vec3 focus) {
    breeze_.update(seconds, sky, focus);
    night_ = sky.day < 0.4f;
    if (auto* life = night_ ? nightLife_.get() : dayLife_.get()) life->update(seconds);
    birdsOut_ = !night_ && sky.rain < 0.6f; // in heavy rain they sit in the trees
    if (birdsOut_) for (auto& flock : flocks_) flock->update(seconds);
}

void LivingLandscape::draw(Vec3 viewer) {
    auto* life = night_ ? nightLife_.get() : dayLife_.get();
    if (!life) return;
    life->setViewer(viewer);
    fuhgl::render::MeshData body, glow;
    life->buildMesh(body, glow, viewer);
    for (auto& flock : flocks_) {
        if (!birdsOut_) break;
        flock->setViewer(viewer);
        fuhgl::render::MeshData birds, none;
        flock->buildMesh(birds, none, viewer);
        const unsigned first = unsigned(body.vertexCount());
        body.vertices.insert(body.vertices.end(), birds.vertices.begin(), birds.vertices.end());
        for (const unsigned index : birds.indices) body.indices.push_back(first + index);
    }
    breeze_.addLeaves(body);
    const auto show = [](fuhglgraphics::scene::MeshEntry& entry, fuhgl::render::Mesh& mesh, const fuhgl::render::MeshData& data) {
        entry.mesh = data.vertices.empty() ? nullptr : &mesh;
        if (entry.mesh) mesh.setMeshData(data, fuhgl::Buffer::Usage::StreamDraw);
    };
    show(*body_, bodyMesh_, body);
    show(*glow_, glowMesh_, glow);
}

std::string LivingLandscape::report() {
    int pictures = 0;
    auto animals = dayLife_ ? dayLife_->entityCount() : 0;
    for (const auto& flock : flocks_) animals += flock->entityCount();
    for (auto* batch : list_) pictures += batch->visibleImpostors();
    return "Landscape: " + std::to_string(plantsShown_) + " instanced plants in " + std::to_string(prototypes_.size()) +
           " kinds, " + std::to_string(grassShown_) + " grass tufts, " + std::to_string(flowersShown_) + " clumps of wild flowers, " + std::to_string(forestShown_) + " trees on the horizon, " + std::to_string(pictures) + " plants in view as impostors, wind " + std::to_string(breeze_.speed()) + " m/s, " + std::to_string(breeze_.whirlsSoFar()) + " leaf whirls, " + std::to_string(breeze_.pressed().size()) + " figures in the grass, " +
           std::to_string(animals) + " animals and leaves by day, " +
           std::to_string(nightLife_ ? nightLife_->entityCount() : 0) + " fireflies by night";
}

} // namespace fuhgame::host
