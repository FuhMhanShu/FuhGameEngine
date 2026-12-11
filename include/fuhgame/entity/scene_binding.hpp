#pragma once

#include <fuhgame/entity/registry.hpp>
#include <fuhgl/math.hpp>

namespace fuhglgraphics::scene { class Node; }

namespace fuhgame::entity {

/// Weak lifetime handle to a single scene node, not an owning pointer or a
/// second transform/hierarchy. Obtain a transient node only on the scene thread.
class SceneBinding {
public:
    SceneBinding() = default;
    SceneBinding(SceneBinding&&) noexcept = default;
    SceneBinding& operator=(SceneBinding&&) noexcept = default;
    fuhglgraphics::scene::Node* node() const noexcept;

private:
    struct Token {
        fuhglgraphics::scene::Node* node = nullptr;
        const fuhglgraphics::scene::Node* root = nullptr; // identity only; never dereferenced
        bool attached() const noexcept;
    };
    std::weak_ptr<Token> token_;
    friend class SceneBindings;
};

/// A temporary local TRS sample, not a component. The scene node remains the
/// authoritative transform; callers may supply previous/current fixed-step
/// samples for render interpolation without maintaining another scene tree.
struct LocalPose {
    fuhgl::math::Vec3 translation{};
    fuhgl::math::Quat rotation{};
    fuhgl::math::Vec3 scale{1.f, 1.f, 1.f};
};

/// Scene-thread adapter. A marker on the node owns a lifetime token; destroying
/// the node invalidates the weak handle immediately, even when its address is
/// subsequently reused. No gameplay data is stored in the marker.
/// The registry must outlive this adapter. Call synchronize() at a structural
/// boundary before gameplay/rendering, never inside a Registry::each callback.
class SceneBindings {
public:
    explicit SceneBindings(Registry& registry) : registry_(registry) {}
    ~SceneBindings();
    SceneBindings(const SceneBindings&) = delete;
    SceneBindings& operator=(const SceneBindings&) = delete;

    /// The registry owned by the caller and associated with this adapter.
    Registry& registry() noexcept { return registry_; }

    /// Join one live entity to one attached, non-root node. No duplicates.
    bool bind(Entity entity, fuhglgraphics::scene::Node& node);
    /// Explicit unbind preserves both objects (e.g. before transferring a node).
    bool unbind(Entity entity);
    /// Remove nodes belonging to destroyed entities; destroy entities whose
    /// nodes have died or been detached. Cascaded subtree deletions settle in
    /// this call regardless of the order in which the nodes were bound.
    bool synchronize();
    /// Write gameplay samples one way to the node, including change tracking.
    /// Returns false for a stale binding or a non-finite interpolation fraction.
    bool applyPose(Entity entity, const LocalPose& previous, const LocalPose& current, float fraction);

private:
    class Marker;
    using Token = SceneBinding::Token;
    struct Entry { Entity entity; std::weak_ptr<Token> token; };
    bool matches(const Entry& entry) const;
    static void detachMarker(const std::shared_ptr<Token>& token);
    Registry& registry_;
    std::vector<Entry> entries_;
};

} // namespace fuhgame::entity
