#pragma once

// X-ray diagnostics are viewport-local overlay lines. They use the actual
// render camera and homogeneous clipping, not another approximation of it.
#include <fuhgame/editor/physics_debug.hpp>
#include "transform_gizmo.hpp"
#include <array>
#include <cmath>

namespace editor_debug {
namespace math=fuhgl::math;
using fuhgame::editor::DebugCollider;
using fuhgame::physics::BodyShape;
inline constexpr math::Vec4 colliderColor{.25f,1.f,1.f,.9f}, approximateColor{1.f,.78f,.24f,.95f},
    contactColor{.35f,1.f,.42f,1.f}, gravityColor{1.f,.36f,.25f,1.f},
    forceColor{1.f,.42f,.94f,1.f}, rayColor{1.f,.9f,.25f,1.f}, rayRestColor{.62f,.66f,.72f,.9f};

/// Clip before dividing by w, including segments crossing the near plane.
/// Clamps screen endpoints to the actual logical viewport via clip volume.
inline std::optional<std::array<math::Vec2,2>> clipSegment(const editor_gizmo::Projection& projection,
        math::Vec3 start,math::Vec3 end) {
    auto a=projection.viewProj*math::Vec4(start,1.f);
    auto b=projection.viewProj*math::Vec4(end,1.f);
    const auto finite=[](math::Vec4 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::isfinite(v.w);};
    if(!finite(a)||!finite(b)) return {};
    const auto plane=[](math::Vec4 p,int i) {
        const float q=i<2?p.x:i<4?p.y:p.z;
        return p.w+(i%2?-q:q);
    };
    for(int i=0;i<6;++i) {
        const float fa=plane(a,i),fb=plane(b,i);
        if(fa<0&&fb<0)return {};
        if(fa<0) a=a+(b-a)*(fa/(fa-fb));
        else if(fb<0) b=a+(b-a)*(fa/(fa-fb));
    }
    if(a.w<1e-5f||b.w<1e-5f)return {};
    const auto screen=[&](math::Vec4 p){
        return math::Vec2{projection.viewport.x+(std::clamp(p.x/p.w,-1.f,1.f)+1)*projection.viewport.w*.5f,
            projection.viewport.y+(1-std::clamp(p.y/p.w,-1.f,1.f))*projection.viewport.h*.5f};
    };
    return std::array<math::Vec2,2>{screen(a),screen(b)};
}

/// World-space wire samples of the effective collider. The orientation is
/// the live centre-of-mass quaternion; capsule tips retain a spherical
/// radius regardless of the central cylinder length.
template<class Emit>
void wireCollider(const DebugCollider& c,Emit emit) {
    const auto h=c.halfExtents;
    const auto line=[&](math::Vec3 a,math::Vec3 b){emit(c.center+c.orientation*a,c.center+c.orientation*b);};
    if(c.shape==BodyShape::Box) {
        for(float y:{-h.y,h.y}) for(float z:{-h.z,h.z}) line({-h.x,y,z},{h.x,y,z});
        for(float x:{-h.x,h.x}) for(float z:{-h.z,h.z}) line({x,-h.y,z},{x,h.y,z});
        for(float x:{-h.x,h.x}) for(float y:{-h.y,h.y}) line({x,y,-h.z},{x,y,h.z});
        return;
    }
    constexpr int segments=24;
    const float r=h.x;
    const float stem=c.shape==BodyShape::Capsule?h.y-r:c.shape==BodyShape::Cylinder?h.y:0.f;
    for(float y:{-stem,stem}) {
        for(int i=0;i<segments;++i) {
            const auto point=[&](int n){const float a=2*math::kPi*n/segments;return math::Vec3{r*std::cos(a),y,r*std::sin(a)};};
            line(point(i),point(i+1));
        }
        if(stem==0)break;
    }
    for(int plane=0;plane<2;++plane) {
        const auto point=[&](float x,float y){return plane?math::Vec3{0,y,x}:math::Vec3{x,y,0};};
        if(stem>0.f) for(float x:{-r,r})line(point(x,-stem),point(x,stem));
        if(c.shape==BodyShape::Cylinder)continue;
        for(int i=0;i<segments;++i) {
            const float a=2*math::kPi*i/segments,b=2*math::kPi*(i+1)/segments,offset=i<segments/2?stem:-stem;
            line(point(r*std::cos(a),r*std::sin(a)+offset),point(r*std::cos(b),r*std::sin(b)+offset));
        }
    }
}

/// 10 N per metre, clamped to 2 m. The data retains the full SI value.
inline float forceLength(float newtons) {return std::clamp(newtons*.1f,0.f,2.f);}
inline void drawLine(fuhglgraphics::ui::Batch2D& batch,const editor_gizmo::Projection& p,
                     math::Vec3 a,math::Vec3 b,math::Vec4 color,float thickness=1.5f) {
    if(const auto points=clipSegment(p,a,b)) {
        const auto& x=(*points)[0];const auto& y=(*points)[1];
        if(math::length(y-x)>.01f)batch.line(x.x,x.y,y.x,y.y,color,thickness);
    }
}
inline void drawArrow(fuhglgraphics::ui::Batch2D& batch,const editor_gizmo::Projection& p,
                      math::Vec3 a,math::Vec3 b,math::Vec4 color) {
    drawLine(batch,p,a,b,color,2.f);
    const auto start=p.project(a),end=p.project(b);
    if(!start||!end||!p.viewport.contains(end->x,end->y)||math::length(*end-*start)<4.f)return;
    const auto d=math::normalize(*end-*start),perp=math::Vec2{-d.y,d.x};
    for(float sign:{-1.f,1.f}) {
        const auto wing=*end-d*8.f+perp*(sign*4.f);
        batch.line(end->x,end->y,wing.x,wing.y,color,2.f);
    }
}
} // namespace editor_debug
