#include <fuhgame/physics/chunk_collision.hpp>
#include <fuhgame/physics/character_controller.hpp>
#include <fuhgame/physics/streamed_scene.hpp>
#include <fuhgl/render/simplify.hpp>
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

// The streamed landscape: terrain gets coarser with distance, objects only on
// request, and neither changes what the player collides with.
// Chunks made before a level is entered: the same ones the scene would build, none twice, nothing on the graphics card.
void chunksAhead() {
    const auto world=flatWorld();
    ReadyChunks ready;
    CHECK(StreamedScene::buildAhead(world,8,{},{},{0,0,0},0.f,ready)&&!ready.empty());
    const auto params=StreamedScene::settings(world,8);
    const auto wanted=stream::chunksInRadius(world,8,{0,0,0},params.loadRadius);
    CHECK(ready.size()==wanted.size());
    const auto cities=stream::prepareCityChunks(world,params);
    for (const auto coord:wanted) {
        PreparedChunk own;
        CHECK(ready.count(coord)&&prepareChunk(world,params,coord,own,&cities));
        const auto& made=ready[coord];
        CHECK(!made.uploaded&&made.meshes.empty()&&made.data.render.meshes.size()==own.render.meshes.size()&&
              made.data.collision.triangleCount()==own.collision.triangleCount());
    }
    const auto before=ready.size();
    CHECK(StreamedScene::buildAhead(world,8,{},{},{0,0,0},world.sizeX,ready)&&ready.size()==64&&before<64);
}

void landscapeLod() {
    auto world=flatWorld();
    for (int i=0;i<21*21;++i) world.heightmap[std::size_t(i)]=0.5f+0.5f*std::sin(float(i)*0.7f);
    std::vector<CollisionTriangle> deck;
    for (int z=0;z<8;++z) for (int x=0;x<8;++x) {
        const float u=-9.f+x,v=-9.f+z;
        quad(deck,{u,2,v},{u,2,v+1},{u+1,2,v+1},{u+1,2,v});
    }
    fuhglgraphics::procedural::PlacedMesh rock;
    rock.mesh=meshData(deck);
    world.rocks.push_back(rock);
    const auto off=StreamedScene::settings(world,2,{1,1});
    const auto standard=StreamedScene::settings(world,2);
    const auto objects=StreamedScene::settings(world,2,{4,3});
    CHECK(standard.terrainLods==4&&standard.objectLods==1&&objects.objectLods==3);
    CHECK(StreamedScene::settings(world,2,{99,99}).terrainLods==4&&StreamedScene::settings(world,2,{0,0}).objectLods==1);
    const auto cities=stream::prepareCityChunks(world,off);
    bool sawRocks=false;
    for (int z=0;z<2;++z) for (int x=0;x<2;++x) {
        PreparedChunk plain,coarse,all;
        CHECK(prepareChunk(world,off,{x,z},plain,&cities)&&prepareChunk(world,standard,{x,z},coarse,&cities)&&
              prepareChunk(world,objects,{x,z},all,&cities));
        CHECK(plain.collision.triangleCount()==coarse.collision.triangleCount()&&
              plain.collision.triangleCount()==all.collision.triangleCount());
        for (const auto& mesh:coarse.render.meshes) {
            const bool terrain=mesh.kind==stream::ChunkMeshKind::Terrain;
            CHECK(mesh.distances.size()+1==mesh.lods.size()&&(terrain?mesh.lods.size()==4:mesh.lods.size()==1));
            for (std::size_t i=1;i<mesh.lods.size();++i)
                CHECK(fuhgl::render::triangleCount(mesh.lods[i])<fuhgl::render::triangleCount(mesh.lods[i-1]));
        }
        for (const auto& mesh:all.render.meshes) if (mesh.kind==stream::ChunkMeshKind::Rocks) {
            sawRocks=true; CHECK(mesh.lods.size()>1);
        }
    }
    CHECK(sawRocks);
}

// A free camera far from the player: both places stay loaded, the player's ground comes first.
void playerAndViewChunks() {
    const auto world=flatWorld();
    const auto params=StreamedScene::settings(world,8);
    const float corner=world.sizeX*0.5f-world.sizeX/16.f;
    const fuhgl::math::Vec3 player{-corner,0,-corner},view{corner,0,corner};
    const auto alone=StreamedScene::wanted(world,params,player,std::nullopt);
    const auto both=StreamedScene::wanted(world,params,player,view);
    CHECK(!alone.empty()&&both.size()==2*alone.size());
    CHECK(both.front()==(stream::ChunkCoord{0,0})&&both[alone.size()]==(stream::ChunkCoord{7,7}));
    for (std::size_t i=0;i<alone.size();++i) CHECK(both[i]==alone[i]);
    CHECK(StreamedScene::wanted(world,params,player,player).size()==alone.size()); // nothing twice
    CHECK(!StreamedScene::inReach(world,params,{7,7},params.unloadRadius,player,std::nullopt));
    CHECK(StreamedScene::inReach(world,params,{7,7},params.unloadRadius,player,view));
    CHECK(StreamedScene::inReach(world,params,{0,0},params.unloadRadius,player,view));
}

// A road through a narrow cut: coarse terrain skips the cut and would bury it.
void roadsOnCoarseTerrain() {
    auto world=flatWorld();
    world.heightmap.assign(21*21,1.f);
    for (int z=0;z<21;++z) for (int x=4;x<=6;++x) world.heightmap[std::size_t(z*21+x)]=0.f;
    std::vector<CollisionTriangle> road;
    for (int z=0;z<20;++z) quad(road,{-5.5f,0.05f,-10.f+z},{-5.5f,0.05f,-9.f+z},{-4.5f,0.05f,-9.f+z},{-4.5f,0.05f,-10.f+z});
    world.roads=meshData(road);
    const auto params=StreamedScene::settings(world,1);
    const auto cities=stream::prepareCityChunks(world,params);
    // Highest terrain straight above/below the road's centre line, by ray.
    const auto highest=[](const fuhgl::render::MeshData& mesh) {
        TriangleBvh terrain; RayHit hit; float top=-100.f;
        if (!buildMeshCollision({&mesh},terrain)) return 100.f;
        for (float z=-9.4f;z<9.5f;z+=0.5f)
            if (terrain.raycast({-5.03f,10.f,z},{-5.03f,-10.f,z},hit)) top=std::max(top,hit.position.y);
        return top;
    };
    const auto raw=stream::buildChunk(world,params,{0,0},&cities);
    PreparedChunk prepared;
    CHECK(prepareChunk(world,params,{0,0},prepared,&cities));
    bool buried=false;
    for (std::size_t m=0;m<raw.meshes.size();++m) {
        if (raw.meshes[m].kind!=stream::ChunkMeshKind::Terrain) continue;
        const auto& fixed=prepared.render.meshes[m];
        CHECK(fixed.lods.size()==4&&fixed.lods[0].vertices==raw.meshes[m].lods[0].vertices); // full detail untouched
        for (std::size_t level=1;level<fixed.lods.size();++level) {
            buried|=highest(raw.meshes[m].lods[level])>0.05f;
            CHECK(highest(fixed.lods[level])<=0.051f);
        }
    }
    CHECK(buried); // the raw levels really have the problem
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

int main(){bvhQueries();chunkPreparation();chunksAhead();landscapeLod();playerAndViewChunks();roadsOnCoarseTerrain();streamedCharacter();return errors?1:0;}
