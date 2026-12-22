#include <fuhgame/physics/chunk_collision.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace fuhgame::physics {
namespace stream = fuhglgraphics::world;
namespace {

bool solid(stream::ChunkMeshKind kind) {
    switch (kind) {
    case stream::ChunkMeshKind::Rocks:
    case stream::ChunkMeshKind::Roads:
    case stream::ChunkMeshKind::Bridges:
    case stream::ChunkMeshKind::BuildingWalls:
    case stream::ChunkMeshKind::BuildingRoof:
    case stream::ChunkMeshKind::BuildingDetail:
    case stream::ChunkMeshKind::BuildingGlass:
    case stream::ChunkMeshKind::CityGround:
    case stream::ChunkMeshKind::CityRoads:
    case stream::ChunkMeshKind::CityPavements:
    case stream::ChunkMeshKind::CityWalls: return true;
    default: return false; // vegetation, decorative clutter, terrain skirts
    }
}

bool appendMesh(const fuhgl::render::MeshData& mesh, std::vector<CollisionTriangle>& triangles) {
    constexpr std::size_t stride = fuhgl::render::MeshData::kFloatsPerVertex;
    if (mesh.vertices.size() % stride) return false;
    const auto vertexCount = mesh.vertexCount();
    const auto count = mesh.indices.empty() ? vertexCount : mesh.indices.size();
    if (count % 3) return false;
    auto index = [&](std::size_t i) { return mesh.indices.empty() ? i : static_cast<std::size_t>(mesh.indices[i]); };
    auto position = [&](std::size_t i) {
        const auto offset = index(i)*stride;
        return fuhgl::math::Vec3{mesh.vertices[offset],mesh.vertices[offset+1],mesh.vertices[offset+2]};
    };
    for (std::size_t i=0;i<count;i+=3) {
        if (index(i)>=vertexCount || index(i+1)>=vertexCount || index(i+2)>=vertexCount) return false;
        triangles.push_back({position(i),position(i+1),position(i+2),staticLayer});
    }
    return true;
}

/// Height lookup and correction on one terrain level: a grid of cells split
/// along the 00-to-11 diagonal, its skirt vertices share x/z with the edge.
class TerrainGrid {
public:
    explicit TerrainGrid(fuhgl::render::MeshData& mesh) : mesh_(mesh) {
        for (std::size_t v=0;v<mesh.vertexCount();++v) { xs_.push_back(at(v)[0]); zs_.push_back(at(v)[2]); }
        for (auto* axis : {&xs_,&zs_}) {
            std::sort(axis->begin(),axis->end());
            axis->erase(std::unique(axis->begin(),axis->end()),axis->end());
        }
        nodes_.resize(xs_.size()*zs_.size());
        for (std::size_t v=0;v<mesh.vertexCount();++v) {
            auto& node = nodes_[cell(zs_,at(v)[2])*xs_.size()+cell(xs_,at(v)[0])];
            node.vertices.push_back(v);
            node.height = node.vertices.size()==1 ? at(v)[1] : std::max(node.height,at(v)[1]);
        }
    }
    bool height(float x,float z,float& result) {
        if (xs_.size()<2 || zs_.size()<2 || x<xs_.front() || x>xs_.back() || z<zs_.front() || z>zs_.back()) return false;
        const auto i=std::min(cell(xs_,x),xs_.size()-2), j=std::min(cell(zs_,z),zs_.size()-2);
        const float u=(x-xs_[i])/(xs_[i+1]-xs_[i]), v=(z-zs_[j])/(zs_[j+1]-zs_[j]);
        const auto a=j*xs_.size()+i, d=a+xs_.size()+1;
        const auto b = v>=u ? a+xs_.size() : a+1; // the third corner on this side of the diagonal
        corners_[0]=a; corners_[1]=b; corners_[2]=d;
        const float high=std::max(u,v), low=std::min(u,v);
        result=nodes_[a].height*(1.f-high)+nodes_[b].height*(high-low)+nodes_[d].height*low;
        return true;
    }
    /// Lower the triangle found by the last height() call.
    void lower(float amount) {
        for (const auto corner : corners_) {
            nodes_[corner].height-=amount;
            for (const auto v : nodes_[corner].vertices) mesh_.vertices[v*fuhgl::render::MeshData::kFloatsPerVertex+1]-=amount;
        }
    }
private:
    struct Node { std::vector<std::size_t> vertices; float height=0.f; };
    const float* at(std::size_t v) const { return &mesh_.vertices[v*fuhgl::render::MeshData::kFloatsPerVertex]; }
    static std::size_t cell(const std::vector<float>& axis,float value) {
        return static_cast<std::size_t>(std::upper_bound(axis.begin(),axis.end(),value)-axis.begin())-1;
    }
    fuhgl::render::MeshData& mesh_;
    std::vector<float> xs_, zs_;
    std::vector<Node> nodes_;
    std::size_t corners_[3]{};
};

/// Roads keep full detail and lie centimetres above the full terrain; a coarse
/// terrain level would cover them. Lower it there, and only there.
void keepRoadsVisible(stream::ChunkData& chunk) {
    constexpr std::size_t stride=fuhgl::render::MeshData::kFloatsPerVertex;
    const auto terrain=std::find_if(chunk.meshes.begin(),chunk.meshes.end(),[](const auto& mesh) {
        return mesh.kind==stream::ChunkMeshKind::Terrain; });
    if (terrain==chunk.meshes.end() || terrain->lods.size()<2) return;
    std::vector<fuhgl::math::Vec3> samples; // where the road is, y = highest allowed terrain
    TerrainGrid fine(terrain->lods.front());
    const auto add=[&](fuhgl::math::Vec3 p) {
        float ground=0.f;
        if (fine.height(p.x,p.z,ground) && p.y>=ground) samples.push_back({p.x,std::max(ground,p.y-0.15f),p.z});
    };
    for (const auto& mesh : chunk.meshes) {
        if (mesh.kind!=stream::ChunkMeshKind::Roads && mesh.kind!=stream::ChunkMeshKind::CityGround &&
            mesh.kind!=stream::ChunkMeshKind::CityRoads && mesh.kind!=stream::ChunkMeshKind::CityPavements) continue;
        const auto& data=mesh.lods.front();
        const auto position=[&](std::size_t v) {
            return fuhgl::math::Vec3{data.vertices[v*stride],data.vertices[v*stride+1],data.vertices[v*stride+2]}; };
        for (std::size_t v=0;v<data.vertexCount();++v) add(position(v));
        for (std::size_t i=0;i+2<data.indices.size();i+=3)
            add((position(data.indices[i])+position(data.indices[i+1])+position(data.indices[i+2]))*(1.f/3.f));
    }
    for (std::size_t level=1;level<terrain->lods.size();++level) {
        TerrainGrid coarse(terrain->lods[level]);
        float height=0.f;
        for (const auto& sample : samples)
            if (coarse.height(sample.x,sample.z,height) && height>sample.y) coarse.lower(height-sample.y);
    }
}
}

bool buildMeshCollision(const std::vector<const fuhgl::render::MeshData*>& meshes, TriangleBvh& collider) {
    std::vector<CollisionTriangle> triangles;
    for (const auto* mesh : meshes)
        if (!mesh || !appendMesh(*mesh, triangles)) return false;
    return collider.build(triangles);
}

bool buildChunkCollision(const stream::ChunkData& chunk, TriangleBvh& collider) {
    for (const auto& instances : chunk.instances)
        if (solid(instances.kind) && !instances.world.empty()) return false;
    std::vector<CollisionTriangle> triangles;
    for (const auto& mesh : chunk.meshes) {
        if (!solid(mesh.kind)) continue;
        if (mesh.lods.empty() || !appendMesh(mesh.lods.front(),triangles)) return false;
    }
    return collider.build(triangles);
}

bool prepareChunk(const fuhglgraphics::procedural::GeneratedWorld& world,const stream::StreamParams& params,
                  stream::ChunkCoord coord,PreparedChunk& result,
                  const std::map<stream::ChunkCoord,stream::CityChunkParts>* cityParts) {
    if (params.chunksPerSide <= 0 || params.chunksPerSide > std::min(world.gridW-1,world.gridH-1) ||
        coord.x < 0 || coord.z < 0 || coord.x >= params.chunksPerSide || coord.z >= params.chunksPerSide ||
        params.instancedHouses || (params.streamCities && !cityParts)) return false;
    PreparedChunk prepared;
    prepared.render=stream::buildChunk(world,params,coord,cityParts);
    if (prepared.render.meshes.empty() || !buildChunkCollision(prepared.render,prepared.collision)) return false;
    keepRoadsVisible(prepared.render);
    result=std::move(prepared);
    return true;
}

} // namespace fuhgame::physics
