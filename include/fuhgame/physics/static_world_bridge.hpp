#pragma once

#include <fuhgame/physics/collision_world.hpp>
#include <fuhgame/physics/world.hpp>

namespace fuhgame::physics {

/// Mirrors the immutable terrain, static boxes (including doors), and resident
/// collision chunks of the existing CPU collision world into a solver.
/// The sources and the solver must outlive the bridge; call synchronize at
/// tick boundaries. Dynamic follower boxes are deliberately never mirrored.
class StaticWorldBridge {
public:
    /// Static restitution defaults to zero for standalone callers. The game
    /// runtime uses 1 so authored body bounce is preserved (Bullet combines
    /// the two materials by multiplication).
    StaticWorldBridge(World& world, const CollisionWorld& source, float restitution = 0.f) noexcept
        : world_(world), source_(source), restitution_(restitution) {}
    ~StaticWorldBridge();
    StaticWorldBridge(const StaticWorldBridge&) = delete;
    StaticWorldBridge& operator=(const StaticWorldBridge&) = delete;

    /// Invalid geometry returns false and keeps the previous mirror intact.
    /// Unchanged geometry retains its handles; unloading a chunk removes only
    /// that chunk's bodies, while the full-resolution heightfield remains.
    bool synchronize();
    /// Resolve a source static-box index after synchronize. Dynamic follower
    /// boxes and removed/disabled boxes never have a native handle.
    std::optional<BodyHandle> boxHandle(std::size_t index) const noexcept;

private:
    struct BoxMirror {
        StaticBox box;
        BodyHandle handle;
    };
    struct ChunkMirror {
        std::uint64_t revision;
        std::vector<BodyHandle> handles;
    };
    World& world_;
    const CollisionWorld& source_;
    float restitution_;
    bool initialized_ = false;
    BodyHandle terrain_;
    std::vector<BoxMirror> boxes_;
    std::map<fuhglgraphics::world::ChunkCoord, ChunkMirror> chunks_;
};

} // namespace fuhgame::physics
