#include <fuhgame/entity/scene_binding.hpp>
#include <fuhglgraphics/scene/scene.hpp>

#include <iostream>
#include <limits>

using namespace fuhgame::entity;
namespace scene = fuhglgraphics::scene;

namespace {
int errors = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " #condition "\n"; ++errors; } } while (false)

void lifecycle() {
    Registry registry;
    scene::Scene graph;
    SceneBindings bindings(registry);
    auto& parent = graph.root().createChild("parent");
    auto& child = parent.createChild("child");
    const auto parentId = registry.create(), childId = registry.create(), otherId = registry.create();
    CHECK(!bindings.bind(otherId, graph.root()));
    // Reverse binding order proves that deleting a subtree settles in one sync.
    CHECK(bindings.bind(childId, child));
    CHECK(bindings.bind(parentId, parent));
    CHECK(!bindings.bind(otherId, parent));
    CHECK(!bindings.bind(parentId, child));
    CHECK(registry.get<SceneBinding>(childId)->node() == &child);
    graph.setChangeTracking(true);
    graph.updateWorldTransforms();
    LocalPose start, end;
    end.translation = {4.f, 2.f, -8.f};
    end.scale = {3.f, 3.f, 3.f};
    CHECK(bindings.applyPose(childId, start, end, 0.5f));
    CHECK(child.dirty() && child.translation.x == 2.f && child.translation.y == 1.f && child.scale.x == 2.f);
    graph.updateWorldTransforms();
    CHECK(!child.dirty());
    CHECK(!bindings.applyPose(childId, start, end, std::numeric_limits<float>::quiet_NaN()));
    CHECK(registry.destroy(parentId));
    CHECK(bindings.synchronize());
    CHECK(graph.root().childCount() == 0 && !registry.alive(childId));
    CHECK(registry.alive(otherId));

    auto& external = graph.root().createChild("external");
    CHECK(bindings.bind(otherId, external));
    CHECK(graph.root().removeChild(&external));
    CHECK(registry.get<SceneBinding>(otherId)->node() == nullptr); // invalid before sync
    CHECK(bindings.synchronize() && !registry.alive(otherId));
}

void detachmentAndShutdown() {
    Registry registry;
    scene::Scene graph;
    const auto entity = registry.create(), nestedId = registry.create(), survivor = registry.create();
    auto& node = graph.root().createChild("detached");
    auto& nested = node.createChild("nested");
    auto& survivorNode = graph.root().createChild("survivor");
    {
        SceneBindings bindings(registry);
        CHECK(bindings.bind(entity, node));
        CHECK(bindings.bind(nestedId, nested));
        CHECK(bindings.bind(survivor, survivorNode));
        auto detached = graph.root().takeChild(&node);
        CHECK(detached && !registry.get<SceneBinding>(entity)->node());
        CHECK(!registry.get<SceneBinding>(nestedId)->node());
        CHECK(bindings.synchronize());
        CHECK(!registry.alive(entity) && !registry.alive(nestedId));
        CHECK(detached->childCount() == 1); // caller owns that subtree
        CHECK(bindings.unbind(survivor));
        CHECK(registry.alive(survivor) && graph.root().childCount() == 1);
        CHECK(bindings.bind(survivor, survivorNode));
        CHECK(registry.remove<SceneBinding>(survivor));
        CHECK(bindings.synchronize() && registry.alive(survivor));
        CHECK(bindings.bind(survivor, survivorNode));
    }
    CHECK(registry.alive(survivor) && !registry.get<SceneBinding>(survivor));
    CHECK(graph.root().childCount() == 1);
}
}

int main() {
    lifecycle();
    detachmentAndShutdown();
    return errors ? 1 : 0;
}
