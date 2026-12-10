#include <fuhgame/physics/chunk_collision.hpp>
#include <fuhgame/physics/character_controller.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <cmath>
#include <iostream>
#include <limits>

using namespace fuhgame::physics;
using namespace fuhgl::math;
namespace stream=fuhglgraphics::world;
using fuhglgraphics::procedural::GeneratedWorld;

namespace {
int errors=0;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; ++errors; } } while(false)

GeneratedWorld flatWorld() {
    GeneratedWorld world;
    world.gridW=world.gridH=21;
    world.sizeX=world.sizeZ=20.f;
    world.heightScale=1.f;
    world.heightmap.assign(21*21,0.f);
    return world;
}
void quad(std::vector<CollisionTriangle>& triangles,Vec3 a,Vec3 b,Vec3 c,Vec3 d,LayerMask layer=staticLayer) {
    triangles.push_back({a,b,c,layer});triangles.push_back({a,c,d,layer});
}
fuhgl::render::MeshData meshData(const std::vector<CollisionTriangle>& triangles) {
    fuhgl::render::MeshData mesh;
    for (const auto& triangle : triangles) for (Vec3 vertex : {triangle.a,triangle.b,triangle.c}) {
        mesh.indices.push_back(static_cast<unsigned>(mesh.vertexCount()));
        mesh.vertices.insert(mesh.vertices.end(),{vertex.x,vertex.y,vertex.z,0,1,0,1,1,1,0,0});
    }
    return mesh;
}

void bvhQueries() {
    std::vector<CollisionTriangle> triangles;
    for (int z=0;z<100;++z) for (int x=0;x<100;++x) {
        const float u=3.f*x,v=3.f*z;
        triangles.push_back({{u,2,v},{u+1,2,v},{u,2,v+1},4u});
    }
    triangles.push_back({{}, {}, {}, 4u}); // degenerate ignored
    TriangleBvh bvh;
    CHECK(bvh.build(triangles)&&bvh.triangleCount()==10000&&bvh.nodeCount()>1);
    RayHit hit;
    std::size_t tests=0;
    CHECK(bvh.raycast({120.2f,4,150.2f},{120.2f,0,150.2f},hit,4u,0.f,&tests));
    CHECK(hit.position.y==2.f&&hit.normal.y>0.99f&&hit.fraction==0.5f&&tests<32);
    std::cout << "BVH 10000 triangles: " << tests << " exact ray tests\n";
    CHECK(!bvh.raycast({120.2f,4,150.2f},{120.2f,0,150.2f},hit,staticLayer));
    // Point lies inside a triangle's rectangular bounds but outside the triangle.
    CHECK(!bvh.overlaps({{0.8f,1.9f,0.8f},{0.9f,2.1f,0.9f}}));
    CHECK(bvh.overlaps({{0.1f,1.9f,0.1f},{0.2f,2.1f,0.2f}}));
    CHECK(!bvh.blocksBody({{0.1f,2.f,0.1f},{0.2f,3.8f,0.2f}},0.7f,4u));
    CHECK(!bvh.build({{{std::numeric_limits<float>::quiet_NaN(),0,0},{1,0,0},{0,1,0},4u}}));
    CHECK(bvh.triangleCount()==10000); // transactional failure
}

void chunkPreparation() {
    auto world=flatWorld();
    std::vector<CollisionTriangle> bridge;
    quad(bridge,{-3,1,-1},{3,1,-1},{3,1,1},{-3,1,1});
    world.bridges=meshData(bridge);
    stream::StreamParams params;
    params.chunksPerSide=2;params.terrainLods=1;params.objectLods=1;
    PreparedChunk prepared;
    CHECK(prepareChunk(world,params,{1,0},prepared));
    const auto& chunk=prepared.render;
    std::size_t bridgeTriangles=0;
    for (const auto& mesh:chunk.meshes) if(mesh.kind==stream::ChunkMeshKind::Bridges)
        bridgeTriangles+=mesh.lods.front().indices.size()/3;
    CHECK(prepared.collision.triangleCount()==bridgeTriangles&&bridgeTriangles>0);
    CHECK(!prepareChunk(world,params,{2,0},prepared));
    auto malformed=chunk;
    auto bad=stream::ChunkMeshData{};
    bad.kind=stream::ChunkMeshKind::BuildingWalls;
    bad.lods.push_back(meshData(bridge));bad.lods.front().indices[0]=9999;
    malformed.meshes.push_back(std::move(bad));
    CHECK(!buildChunkCollision(malformed,prepared.collision));
    CHECK(prepared.collision.triangleCount()==bridgeTriangles);
}

void streamedCharacter() {
    auto terrain=flatWorld();
    CollisionWorld world(terrain);
    CharacterController controller;
    CharacterState body;
    CHECK(world.configureChunks(2));
    CHECK(controller.spawn(world,-4,0,body));
    for(int tick=0;tick<30;++tick)CHECK(controller.step(world,body,{1,0},false,1.f/60.f));
    CHECK(body.feet.x==-4.f&&body.feet.y==0.f&&body.grounded); // terrain fallback, no movement while missing
    std::vector<CollisionTriangle> geometry;
    // A ramp to a raised bridge deck, followed by a vertical wall; all meshes
    // have real open space beneath/beside them (not one solid bounding box).
    quad(geometry,{-3,0,-1},{1,1,-1},{1,1,1},{-3,0,1});
    quad(geometry,{1,1,-1},{5,1,-1},{5,1,1},{1,1,1});
    quad(geometry,{4,1,-1},{4,3,-1},{4,3,1},{4,1,1});
    TriangleBvh collider;
    CHECK(collider.build(geometry));
    CHECK(world.activateChunk({0,0},std::move(collider)));
    for(auto coord:{stream::ChunkCoord{0,1},{1,0},{1,1}}) {
        TriangleBvh empty; CHECK(empty.build({})&&world.activateChunk(coord,std::move(empty)));
    }
    CHECK(world.activeChunkCount()==4&&world.chunksReady(-4,0,0.35f));
    for(int tick=0;tick<120;++tick)CHECK(controller.step(world,body,{1,0},false,1.f/60.f));
    CHECK(body.grounded&&std::abs(body.feet.y-1.f)<0.001f&&body.feet.x>3.5f&&body.feet.x<3.66f);
    RayHit hit;
    CHECK(world.raycast({2,3,0},{2,-1,0},hit)&&std::abs(hit.position.y-1.f)<0.001f);
    CHECK(world.deactivateChunk({0,0})&&!world.isChunkActive({0,0}));
    for(int tick=0;tick<120;++tick)CHECK(controller.step(world,body,{1,0},false,1.f/60.f));
    CHECK(body.grounded&&body.feet.y==0.f&&body.feet.x<3.66f); // no fall through unloaded terrain
    CHECK(world.raycast({2,3,0},{2,-1,0},hit)&&hit.layer==terrainLayer);
}
}

int main(){bvhQueries();chunkPreparation();streamedCharacter();return errors?1:0;}
