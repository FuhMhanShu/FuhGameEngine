#pragma once

/// @file breeze.hpp
/// @brief What the wind does to a level with a "landscape": its strength from the weather, leaves it whirls up now and
/// then, and the figures that bend grass and bushes aside. Both renderers read it.

#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhgl/render/mesh.hpp>

#include <cstdint>
#include <random>
#include <vector>

namespace fuhgame::host {

/// Marks trees and bushes for the renderer "standard" (fuhgl::render::tagSway), after simplifyPlants().
void markSwayingPlants(fuhglgraphics::procedural::GeneratedWorld& world);

class Breeze {
public:
    /// `base`: m/s of the level in fair weather, `direction`: radians it blows toward, 0 = +Z.
    Breeze(const fuhglgraphics::procedural::GeneratedWorld& world, float base, float direction, bool leaves);

    struct Sky { float day = 1.f, clouds = 0.f, rain = 0.f, storm = 0.f; };
    /// Once per tick. `focus`: what the player looks at.
    void update(float seconds, const Sky& sky, fuhgl::math::Vec3 focus);
    float speed() const { return speed_; }         ///< m/s now, swells and fades slowly
    float direction() const { return direction_; } ///< radians

    struct Figure { std::uint64_t id = 0; fuhgl::math::Vec3 feet{}; float radius = 1.1f; };
    /// Once per tick: everyone who walks. The nearest ones around the focus press plants down, softly and with a short echo.
    void walk(float seconds, const std::vector<Figure>& figures, fuhgl::math::Vec3 focus);
    const std::vector<fuhgl::math::Vec4>& pressed() const { return pressed_; } ///< feet and radius, at most 8

    /// Leaves in the air, as small two-sided triangles pairs with the colours of the plants they come from.
    void addLeaves(fuhgl::render::MeshData& mesh) const;
    std::size_t whirls() const { return whirls_.size(); }
    std::size_t whirlsSoFar() const { return started_; }

    static float speedFor(float base, const Sky& sky); ///< fair weather to storm

private:
    struct Leaf { float turn, radius, lift, late, size, spin; fuhgl::math::Vec3 colour; };
    struct Whirl { fuhgl::math::Vec3 at; float age = 0.f, life = 6.f, strength = 1.f; std::vector<Leaf> leaves; };
    struct Trace { std::uint64_t id; fuhgl::math::Vec3 feet; float radius, weight; bool here; };
    void start(fuhgl::math::Vec3 focus);

    const fuhglgraphics::procedural::GeneratedWorld& world_;
    float base_, direction_, speed_, clock_ = 0.f, wait_ = 6.f;
    bool leaves_;
    std::vector<Whirl> whirls_;
    std::size_t started_ = 0;
    std::vector<Trace> traces_;
    std::vector<fuhgl::math::Vec4> pressed_;
    std::mt19937 dice_{7u}; ///< looks only, never part of the rules
};

} // namespace fuhgame::host
