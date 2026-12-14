#include <fuhgame/physics/triangle_bvh.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace fuhgame::physics {
namespace {
using namespace fuhgl::math;

bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
float axis(Vec3 v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
Vec3 minVec(Vec3 a, Vec3 b) { return {std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)}; }
Vec3 maxVec(Vec3 a, Vec3 b) { return {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)}; }
Aabb unite(Aabb a, Aabb b) { return {minVec(a.minimum,b.minimum),maxVec(a.maximum,b.maximum)}; }

bool boundsOverlap(const Aabb& a, const Aabb& b) {
    return a.minimum.x <= b.maximum.x && b.minimum.x <= a.maximum.x &&
           a.minimum.y <= b.maximum.y && b.minimum.y <= a.maximum.y &&
           a.minimum.z <= b.maximum.z && b.minimum.z <= a.maximum.z;
}

// Inclusive slabs: triangle bounds can be flat (zero extent) on an axis.
bool boundsRay(const Aabb& bounds, Vec3 start, Vec3 direction, float limit) {
    float enter = 0.f, exit = limit;
    for (int i = 0; i < 3; ++i) {
        const float delta = axis(direction,i), origin = axis(start,i);
        const float lo = axis(bounds.minimum,i), hi = axis(bounds.maximum,i);
        if (delta == 0.f) { if (origin < lo || origin > hi) return false; continue; }
        float first = (lo-origin)/delta, last = (hi-origin)/delta;
        if (first > last) std::swap(first,last);
        enter = std::max(enter,first); exit = std::min(exit,last);
        if (enter > exit) return false;
    }
    return true;
}

bool triangleRay(const CollisionTriangle& triangle, Vec3 start, Vec3 direction, float& fraction) {
    const Vec3 e1 = triangle.b-triangle.a, e2 = triangle.c-triangle.a;
    const Vec3 p = cross(direction,e2);
    const float det = dot(e1,p);
    if (std::abs(det) < 1e-10f) return false;
    const float inv = 1.f/det;
    const Vec3 t = start-triangle.a;
    const float u = dot(t,p)*inv;
    const Vec3 q = cross(t,e1);
    const float v = dot(direction,q)*inv;
    const float hit = dot(e2,q)*inv;
    constexpr float tolerance = 1e-6f;
    if (!std::isfinite(hit) || u < -tolerance || v < -tolerance || u+v > 1.f+tolerance || hit < 0.f || hit > 1.f) return false;
    fraction = hit;
    return true;
}

// Separating axis theorem: bounds already test the three box axes. Test the
// triangle plane and the nine edge x box-axis cross products. No allocations.
bool triangleBox(const CollisionTriangle& triangle, const Aabb& box) {
    const Vec3 center = box.minimum+(box.maximum-box.minimum)*0.5f;
    const Vec3 half = (box.maximum-box.minimum)*0.5f;
    const std::array<Vec3,3> points{triangle.a-center,triangle.b-center,triangle.c-center};
    const std::array<Vec3,3> edges{points[1]-points[0],points[2]-points[1],points[0]-points[2]};
    const auto separated = [&](Vec3 direction) {
        if (lengthSq(direction) < 1e-20f) return false;
        const float a=dot(points[0],direction), b=dot(points[1],direction), c=dot(points[2],direction);
        const float radius=half.x*std::abs(direction.x)+half.y*std::abs(direction.y)+half.z*std::abs(direction.z);
        return std::min({a,b,c}) > radius || std::max({a,b,c}) < -radius;
    };
    if (separated(cross(edges[0],edges[1]))) return false;
    for (Vec3 edge : edges) {
        if (separated(cross(edge,{1,0,0})) || separated(cross(edge,{0,1,0})) || separated(cross(edge,{0,0,1}))) return false;
    }
    return true;
}
}

bool TriangleBvh::build(const std::vector<CollisionTriangle>& triangles) {
    TriangleBvh next;
    next.primitives_.reserve(triangles.size());
    for (std::size_t i=0;i<triangles.size();++i) {
        const auto& t=triangles[i];
        if (!finite(t.a)||!finite(t.b)||!finite(t.c)||!t.layer||(t.layer&terrainLayer)) return false;
        const Vec3 normal=cross(t.b-t.a,t.c-t.a);
        const float squared=lengthSq(normal);
        if (!std::isfinite(squared)) return false;
        if (squared < 1e-16f) continue;
        const Aabb bounds{minVec(minVec(t.a,t.b),t.c),maxVec(maxVec(t.a,t.b),t.c)};
        const Vec3 center=bounds.minimum+(bounds.maximum-bounds.minimum)*0.5f;
        if (!finite(center)) return false;
        next.primitives_.push_back({t,bounds,normal/std::sqrt(squared),center,i});
    }
    if (!next.primitives_.empty()) next.split(0,next.primitives_.size());
    *this=std::move(next);
    return true;
}

std::vector<CollisionTriangle> TriangleBvh::triangles() const {
    std::vector<CollisionTriangle> result;
    result.reserve(primitives_.size());
    for (const auto& primitive : primitives_) result.push_back(primitive.triangle);
    return result;
}

std::size_t TriangleBvh::split(std::size_t begin,std::size_t end) {
    Aabb bounds=primitives_[begin].bounds;
    Vec3 minCenter=primitives_[begin].center,maxCenter=minCenter;
    LayerMask layers=0;
    for(std::size_t i=begin;i<end;++i){
        bounds=unite(bounds,primitives_[i].bounds);
        minCenter=minVec(minCenter,primitives_[i].center);
        maxCenter=maxVec(maxCenter,primitives_[i].center);
        layers|=primitives_[i].triangle.layer;
    }
    const std::size_t index=nodes_.size();
    nodes_.push_back({bounds,begin,end-begin,0,0,layers});
    if(end-begin<=8)return index;
    const Vec3 extent=maxCenter-minCenter;
    const int splitAxis=extent.x>=extent.y&&extent.x>=extent.z?0:extent.y>=extent.z?1:2;
    const auto middle=begin+(end-begin)/2;
    std::nth_element(primitives_.begin()+begin,primitives_.begin()+middle,primitives_.begin()+end,
        [splitAxis](const Primitive& a,const Primitive& b){
            const float av=axis(a.center,splitAxis),bv=axis(b.center,splitAxis);
            return av==bv?a.ordinal<b.ordinal:av<bv;
        });
    const auto left=split(begin,middle),right=split(middle,end);
    nodes_[index].left=left;nodes_[index].right=right;nodes_[index].count=0;
    return index;
}

bool TriangleBvh::raycast(Vec3 start,Vec3 end,RayHit& hit,LayerMask mask,float minY,std::size_t* tests) const noexcept {
    if(tests)*tests=0;
    const Vec3 direction=end-start;
    if(nodes_.empty()||!mask||!finite(start)||!finite(direction)||!std::isfinite(minY)||minY<0.f||minY>1.f)return false;
    RayHit closest;
    bool found=false;
    visitRay(0,start,direction,mask,minY,found,closest,tests);
    if(found)hit=closest;
    return found;
}

void TriangleBvh::visitRay(std::size_t index,Vec3 start,Vec3 direction,LayerMask mask,float minY,bool& found,RayHit& hit,std::size_t* tests) const noexcept {
    const Node& node=nodes_[index];
    if(!(node.layers&mask)||!boundsRay(node.bounds,start,direction,hit.fraction))return;
    if(!node.count){visitRay(node.left,start,direction,mask,minY,found,hit,tests);visitRay(node.right,start,direction,mask,minY,found,hit,tests);return;}
    for(std::size_t i=node.begin;i<node.begin+node.count;++i){
        const Primitive& p=primitives_[i];
        if(!(p.triangle.layer&mask)||std::abs(p.normal.y)<minY||!boundsRay(p.bounds,start,direction,hit.fraction))continue;
        if(tests)++*tests;
        float fraction;
        if(triangleRay(p.triangle,start,direction,fraction)&&(!found||fraction<hit.fraction)){
            hit={fraction,start+direction*fraction,dot(p.normal,direction)>0.f?-p.normal:p.normal,p.triangle.layer};found=true;
        }
    }
}

bool TriangleBvh::overlaps(const Aabb& box,LayerMask mask) const noexcept {
    return !nodes_.empty()&&box.valid()&&visitBox(0,box,mask,false,0.f);
}
bool TriangleBvh::blocksBody(const Aabb& box,float minY,LayerMask mask) const noexcept {
    return !nodes_.empty()&&box.valid()&&std::isfinite(minY)&&minY>0.f&&visitBox(0,box,mask,true,minY);
}
bool TriangleBvh::visitBox(std::size_t index,const Aabb& box,LayerMask mask,bool support,float minY) const noexcept {
    const Node& node=nodes_[index];
    if(!(node.layers&mask)||!boundsOverlap(node.bounds,box))return false;
    if(!node.count)return visitBox(node.left,box,mask,support,minY)||visitBox(node.right,box,mask,support,minY);
    for(std::size_t i=node.begin;i<node.begin+node.count;++i){
        const Primitive& p=primitives_[i];
        if(!(p.triangle.layer&mask)||!boundsOverlap(p.bounds,box))continue;
        if(support&&std::abs(p.normal.y)>=minY){
            const float x=box.minimum.x+(box.maximum.x-box.minimum.x)*0.5f;
            const float z=box.minimum.z+(box.maximum.z-box.minimum.z)*0.5f;
            const auto& a=p.triangle.a;
            const float height=a.y-(p.normal.x*(x-a.x)+p.normal.z*(z-a.z))/p.normal.y;
            if(height<=box.minimum.y+0.0001f)continue;
        }
        if(triangleBox(p.triangle,box))return true;
    }
    return false;
}

} // namespace fuhgame::physics
