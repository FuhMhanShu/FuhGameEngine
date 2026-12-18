#include <fuhgame/physics/static_world_bridge.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>
#include <utility>

namespace fuhgame::physics {
namespace {

// Until the new mirror is complete, own every newly created handle. If
// validation fails partway through (or an allocation throws), remove those
// bodies without touching the old mirror.
class PendingBodies {
public:
    explicit PendingBodies(World& world) : world_(world) {}
    ~PendingBodies() { for (auto handle : handles_) world_.remove(handle); }
    BodyHandle remember(std::optional<BodyHandle> handle) {
        if (!handle) return {};
        try { handles_.push_back(*handle); }
        catch (...) { world_.remove(*handle); throw; }
        return *handle;
    }
    void commit() noexcept { handles_.clear(); }
private:
    World& world_;
    std::vector<BodyHandle> handles_;
};

bool sameBox(const StaticBox& first, const StaticBox& second) noexcept {
    return first.layer == second.layer && first.bounds.minimum == second.bounds.minimum
        && first.bounds.maximum == second.bounds.maximum && first.material == second.material
        && first.oriented == second.oriented;
}

} // namespace

StaticWorldBridge::~StaticWorldBridge() {
    if (terrain_) world_.remove(terrain_);
    for (const auto& entry : boxes_) if (entry.handle) world_.remove(entry.handle);
    for (const auto& entry : chunks_) for (auto handle : entry.second.handles) world_.remove(handle);
}

std::optional<BodyHandle> StaticWorldBridge::boxHandle(std::size_t index) const noexcept {
    if (index >= boxes_.size() || !boxes_[index].handle) return {};
    return boxes_[index].handle;
}

bool StaticWorldBridge::synchronize() {
    PendingBodies pending(world_);
    BodyHandle nextTerrain = terrain_;
    if (!initialized_) {
        const auto& terrain = source_.terrain();
        // An empty GeneratedWorld is also supported (e.g. dungeon-only).
        if (terrain.gridW != 0 || terrain.gridH != 0 || !terrain.heightmap.empty()) {
            if (source_.terrainSpacing() <= 0.f) return false;
            HeightfieldDescription field;
            field.restitution = restitution_;
            field.width = std::size_t(terrain.gridW);
            field.depth = std::size_t(terrain.gridH);
            field.sizeX = terrain.sizeX;
            field.sizeZ = terrain.sizeZ;
            field.heights.reserve(field.width * field.depth);
            for (std::size_t i = 0; i < field.width * field.depth; ++i)
                field.heights.push_back(terrain.heightmap[i] * terrain.heightScale);
            nextTerrain = pending.remember(world_.addHeightfield(field));
            if (!nextTerrain) return false;
        }
    }

    std::vector<BoxMirror> nextBoxes;
    nextBoxes.reserve(source_.boxes().size());
    for (const auto& box : source_.boxes()) {
        const auto index = nextBoxes.size();
        BodyHandle handle;
        if (box.layer && !(box.layer & dynamicLayer)) {
            if (index < boxes_.size() && boxes_[index].handle && sameBox(box, boxes_[index].box)) {
                handle = boxes_[index].handle;
            } else {
                RigidBodyDescription body;
                body.motion = MotionType::Static;
                if (box.oriented) {
                    body.halfExtents = box.oriented->halfExtents;
                    body.pose.position = box.oriented->center;
                    body.pose.orientation = box.oriented->orientation;
                } else {
                    body.halfExtents = (box.bounds.maximum - box.bounds.minimum) * .5f;
                    body.pose.position = box.bounds.minimum + body.halfExtents;
                }
                body.layer = box.layer;
                body.restitution = box.material ? box.material->restitution : restitution_;
                if (box.material) body.friction = box.material->friction;
                handle = pending.remember(world_.add(body));
                if (!handle) return false;
            }
        }
        nextBoxes.push_back({box, handle});
    }

    std::map<fuhglgraphics::world::ChunkCoord, ChunkMirror> nextChunks;
    for (const auto& entry : source_.residentChunks()) {
        const auto previous = chunks_.find(entry.first);
        if (previous != chunks_.end() && previous->second.revision == entry.second.revision) {
            nextChunks.emplace(entry.first, previous->second);
            continue;
        }
        ChunkMirror chunk{entry.second.revision, {}};
        // A Bullet collision object has one filter. Separate triangles by
        // their exact layer so existing query filtering retains its meaning.
        std::map<LayerMask, StaticMeshDescription> meshes;
        for (const auto& triangle : entry.second.collider.triangles()) {
            auto& mesh = meshes[triangle.layer];
            mesh.layer = triangle.layer;
            mesh.restitution = restitution_;
            mesh.triangles.push_back({triangle.a, triangle.b, triangle.c});
        }
        for (const auto& mesh : meshes) {
            auto handle = pending.remember(world_.addStaticMesh(mesh.second));
            if (!handle) return false;
            chunk.handles.push_back(handle);
        }
        nextChunks.emplace(entry.first, std::move(chunk));
    }

    // All changed geometry is ready. Remove only replaced/retired bodies;
    // stable bodies keep their broadphase identity and do not wake sleepers.
    for (std::size_t i = 0; i < boxes_.size(); ++i)
        if (boxes_[i].handle && (i >= nextBoxes.size() || boxes_[i].handle != nextBoxes[i].handle))
            world_.remove(boxes_[i].handle);
    for (const auto& entry : chunks_) {
        const auto next = nextChunks.find(entry.first);
        if (next == nextChunks.end() || next->second.revision != entry.second.revision)
            for (auto handle : entry.second.handles) world_.remove(handle);
    }
    terrain_ = nextTerrain;
    boxes_.swap(nextBoxes);
    chunks_.swap(nextChunks);
    initialized_ = true;
    pending.commit();
    return true;
}

} // namespace fuhgame::physics
