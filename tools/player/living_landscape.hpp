#pragma once

#include "breeze.hpp"

#include <fuhglgraphics/render/impostor.hpp>

#include <fuhgame/physics/streamed_scene.hpp>
#include <fuhgame/project/level_landscape.hpp>
#include <fuhglgraphics/procedural/ambient_life.hpp>
#include <fuhglgraphics/render/instance_batch.hpp>
#include <fuhglgraphics/scene/scene.hpp>
#include <fuhgl/gl/texture.hpp>
#include <fuhgl/render/material.hpp>
#include <fuhgl/render/simplify.hpp>

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fuhgame::host {

/// Wall and roof textures of FuhGlGraphics (colour, normal and parallax height map). Loaded on
/// first use, once per material. "standard" shows only the colour.
class SurfaceTextures {
public:
    /// `facade`/`roof`: number of the FacadeMaterial or RoofMaterial.
    void applyFacade(fuhglgraphics::scene::MeshEntry& entry, int facade);
    void applyRoof(fuhglgraphics::scene::MeshEntry& entry, int roof);
    /// `street`: number of the StreetSurface; UVs in texture repeats.
    void applyStreet(fuhglgraphics::scene::MeshEntry& entry, int street);
    /// Relief of models with vertex colours: UVs from fuhglgraphics::procedural::projectDetail().
    void applyDetail(fuhglgraphics::scene::MeshEntry& entry);
    /// Rough stone on any mesh with vertex colours, seen along the axis each triangle faces: writes the UVs.
    static fuhgl::render::MeshData rocky(const fuhgl::render::MeshData& mesh, float size);
    /// Dirt tracks, rows of a field and the flat beams of half-timbered houses.
    void applyTrack(fuhglgraphics::scene::MeshEntry& entry);
    void applyRows(fuhglgraphics::scene::MeshEntry& entry);
    void applyTurf(fuhglgraphics::scene::MeshEntry& entry);
    void applyBeams(fuhglgraphics::scene::MeshEntry& entry);
    /// "brick", "plaster", "stone", "wood", "adobe" or "concrete"; -1 = unknown.
    static int facadeNamed(const std::string& name);
    static int roofNamed(const std::string& name); ///< "clay-tiles", "slate", "shingles", "roof-thatch", "metal", "membrane"

    /// G-buffer material numbers, so rain looks different on each (HighQuality).
    static constexpr unsigned streetId = 20, facadeId = 21, roofId = 22, detailId = 23, figureDetailId = 24, figureId = 25;

private:
    struct Set { fuhgl::Texture albedo, height, normal; float parallax = 0.f, roughness = 0.85f; };
    Set& load(int key);
    void apply(fuhglgraphics::scene::MeshEntry& entry, Set& set) const;
    std::map<int, Set> sets_; ///< facade materials 0.., roof materials 100.., streets 200.., relief 300..
};

/// Everything of a level's "landscape" that moves or is drawn in masses: instanced trees, bushes
/// and grass that bend in the wind (picture "high"), animals, insects and drifting leaves.
class LivingLandscape {
public:
    /// Meshes by distance and what a batch draws at first; `room` for at least so many instances.
    struct Filling { std::vector<fuhgl::render::MeshData> levels; std::vector<float> distances; std::vector<fuhgl::math::Mat4> at; int room = 0; float bend = 0.f; bool grass = false, shadow = true; };
    /// All that has to be computed, without any object of the graphics card: made on any thread. (Even an empty
    /// fuhgl::render::Mesh needs the GL context.)
    struct Plan {
        Plan(const fuhglgraphics::procedural::GeneratedWorld& world, const project::LevelLandscape& settings, bool high, const std::vector<fuhgl::math::Vec3>& places);
        std::vector<Filling> grass; ///< with the wild flowers
        std::vector<Filling> forest;
        std::map<int, Filling> plants; ///< by prototype
        std::vector<fuhgl::render::MeshData> flowerTiles; ///< picture "standard"
        std::size_t tufts = 0, flowers = 0, trees = 0;
        std::unique_ptr<fuhglgraphics::procedural::AmbientLifeSystem> day, night;
        std::vector<std::unique_ptr<fuhglgraphics::procedural::AmbientLifeSystem>> flocks; ///< of the level data
    private:
        void addFlowers(const fuhglgraphics::procedural::GeneratedWorld& world, const project::LevelLandscape& settings, bool high, const std::vector<fuhgl::math::Vec3>& places);
    };
    /// GL thread, like everything below.
    LivingLandscape(const fuhglgraphics::procedural::GeneratedWorld& world, const project::LevelLandscape& settings, Plan plan);
    /// One small piece of work for the graphics card, e.g. one kind of plant; false: nothing was left. May run
    /// while another level is still drawn.
    bool upload();
    /// Joins the scene, with whatever upload() has not done yet.
    void attach(fuhglgraphics::scene::Node& parent);
    /// Follows the chunks: plants stand only where the ground is loaded.
    void sync(const physics::StreamedScene& chunks);
    /// Once per tick. `focus`: what the player looks at.
    void update(float seconds, const Breeze::Sky& sky, fuhgl::math::Vec3 focus);
    /// Once per frame: rebuilds the small animal and leaf meshes around the viewer.
    void draw(fuhgl::math::Vec3 viewer);
    const std::vector<fuhglgraphics::render::InstanceBatch*>& batches() const { return list_; }
    void setGrass(bool on);                            ///< tufts of grass, picture "high"
    Breeze& breeze() { return breeze_; }              ///< wind after the weather, whirled leaves, trodden plants
    std::string report();

private:
    struct Batch { fuhgl::render::LodMesh lod; fuhglgraphics::render::Impostor picture; fuhglgraphics::render::InstanceBatch batch; int capacity = 0; };
    bool create(Batch& batch, const Filling& filling);
    void picture(Batch& batch);
    void later(Batch& batch, Filling filling);

    const fuhglgraphics::procedural::GeneratedWorld& world_;
    fuhgl::render::Material plants_, sward_; ///< sward_: grass, brighter because its blades shade themselves
    std::map<int, Batch> prototypes_; ///< per shared plant mesh
    std::deque<Batch> grass_; ///< with the wild flowers
    std::deque<fuhgl::render::Mesh> flowerTiles_; ///< picture "standard"
    std::deque<std::function<void()>> uploads_; ///< what upload() still has to do
    bool living_ = false, attached_ = false;
    std::deque<Batch> forest_; ///< trees on the hills around the map, nearly always impostors
    std::vector<fuhglgraphics::render::InstanceBatch*> list_;
    std::unique_ptr<fuhglgraphics::procedural::AmbientLifeSystem> dayLife_, nightLife_;
    std::vector<std::unique_ptr<fuhglgraphics::procedural::AmbientLifeSystem>> flocks_; ///< of the level data
    fuhgl::render::Mesh bodyMesh_, glowMesh_;
    fuhglgraphics::scene::MeshEntry *body_ = nullptr, *glow_ = nullptr;
    std::size_t revision_ = 0, plantsShown_ = 0, grassShown_ = 0, flowersShown_ = 0, forestShown_ = 0;
    Breeze breeze_;
    bool grassOn_ = true;
    bool night_ = false, birdsOut_ = true;
};

} // namespace fuhgame::host
