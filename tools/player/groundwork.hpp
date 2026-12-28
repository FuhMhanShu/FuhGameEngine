#pragma once

/// @file groundwork.hpp
/// @brief Everything of a landscape level that takes long and can be made before the player enters it.

#include "living_landscape.hpp"
#include "town_look.hpp"

#include <fuhgame/project/mesh_library.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhglgraphics/procedural/street_materials.hpp>

#include <filesystem>
#include <memory>

namespace fuhgame::host {

/// Chunks, plants, waysides and the way grid of one level. compute() runs on a worker while another level is
/// played, upload() then takes one small step per picture on the GL thread. The world must stay where it is.
class Groundwork {
public:
    struct Setup {
        std::filesystem::path root;
        const project::Manifest* manifest = nullptr;
        const project::LevelDocument* level = nullptr;
        const fuhglgraphics::procedural::GeneratedWorld* world = nullptr;
        project::MeshLibrary* meshes = nullptr;
        bool high = false;
        int objectLods = 1;
    };
    /// Only outdoor levels with a "landscape" have something to prepare.
    static bool useful(const project::LevelDocument& level);

    /// Everything but chunks and grid, which the level can also make itself; with `arrival` those as well.
    Groundwork(const Setup& setup, const std::optional<fuhgl::math::Vec3>& arrival);
    /// False when nothing is left to upload.
    bool upload();
    /// Made for this world and picture?
    bool fits(const fuhglgraphics::procedural::GeneratedWorld& world, bool high, int objectLods) const;

    /// How a landscape is cut into chunks; the same values for buildAhead() and the StreamedScene.
    static int chunksPerSide(const fuhglgraphics::procedural::GeneratedWorld& world);
    static physics::LandscapeLod lods(int objects) { return {4, objects}; }
    /// Instancing and the worker's part of the look, without setup().
    static physics::LandscapeLook look(const project::LevelLandscape& landscape, const fuhglgraphics::procedural::GeneratedWorld& world, bool high);
    static fuhglgraphics::procedural::StreetSurface pavement(const fuhglgraphics::procedural::GeneratedWorld& world);

    physics::ReadyChunks chunks;
    /// GL thread: the plants, as far as they are uploaded.
    std::unique_ptr<LivingLandscape> takeLiving();
    std::unique_ptr<Wayside> wayside;
    fuhgl::render::MeshData horizon; ///< hills around the map
    runtime::NavGrid grid;           ///< empty: the level builds its own

private:
    LivingLandscape& living();
    Setup setup_;
    std::unique_ptr<LivingLandscape::Plan> plan_;
    std::unique_ptr<LivingLandscape> living_; ///< from plan_, with the first upload
};

} // namespace fuhgame::host
