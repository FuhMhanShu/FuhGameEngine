// GL-free regression tests for the exact selection and manipulation math used
// by the forward editor, including negative/rotated scale and viewport resize.
#include "../tools/editor/transform_gizmo.hpp"
#include "../tools/editor/editor_camera.hpp"
#include "../tools/editor/physics_debug_overlay.hpp"

#include <iostream>

namespace g=editor_gizmo;
namespace m=fuhgl::math;
namespace ui=fuhglgraphics::ui;

#define CHECK(condition) do { if(!(condition)) {std::cerr<<"Failed at line "<<__LINE__<<": "<<#condition<<'\n';return 1;} } while(false)

bool near(double a,double b,double tolerance=.001) {return std::abs(a-b)<tolerance;}

int main() {
    // Nearest oriented proxy box, not the untransformed axis-aligned volume.
    const m::Ray ray{{0,0,10},{0,0,-1}};
    const auto nearBox=g::boxHit(ray,m::translate({0,0,4}));
    const auto farBox=g::boxHit(ray,m::translate({0,0,-2}));
    CHECK(nearBox && farBox && *nearBox<*farBox);
    CHECK(!g::boxHit(ray,m::translate({3,0,0})));
    const auto rotated=g::boxHit(ray,m::rotateY(m::radians(90.f))*m::scale({3,1,.5f}));
    CHECK(rotated && near(*rotated,8.2));
    CHECK(!g::boxHit(ray,m::scale({0,1,1})));
    {
        // A long box turned 90 degrees about Y: a ray along Z hits its long side,
        // a ray that only the unturned box would catch misses it.
        const auto turned=m::fromAxisAngle(m::radians(90.f),{0,1,0});
        const auto side=g::orientedBoxHit(ray,{0,0,0},{2.f,.5f,.25f},turned);
        CHECK(side && near(*side,8.f)); // the long side now spans z -2..2: first face at z=+2
        const m::Ray offAxis{{1.5f,0,10},{0,0,-1}};
        CHECK(g::aabbHit(offAxis,{-2.f,-.5f,-.25f},{2.f,.5f,.25f})); // the old unturned test would hit
        CHECK(!g::orientedBoxHit(offAxis,{0,0,0},{2.f,.5f,.25f},turned)); // the turned box is not there
        CHECK(g::orientedBoxHit(ray,{0,0,0},{2.f,.5f,.25f},m::Quat{}) && near(*g::orientedBoxHit(ray,{0,0,0},{2.f,.5f,.25f},m::Quat{}),9.75)); // unturned: the thin end faces the ray
    }
    CHECK(near(*g::sphereHit(ray,{0,0,3},2),5));
    CHECK(!g::sphereHit(ray,{5,0,3},2));
    fuhgl::render::MeshData triangle;
    for(const auto point:{m::Vec3{-1,-1,0},m::Vec3{1,-1,0},m::Vec3{0,1,0}}) {
        const float vertex[]={point.x,point.y,point.z,0,0,1,1,1,1,0,0};
        triangle.vertices.insert(triangle.vertices.end(),vertex,vertex+11);
    }
    CHECK(near(*g::meshHit(ray,triangle,m::translate({0,0,3})*m::scale({2,3,2}),20),7));
    CHECK(!g::meshHit(ray,triangle,m::translate({5,0,3}),20));
    CHECK(!g::meshHit(ray,triangle,m::translate({0,0,3}),6));

    editor_camera::OrbitCamera camera;
    camera.syncHome({});
    auto pose=camera.camera();
    g::Transform original;original.translation={0,.7,0};original.rotationDegrees={10,20,30};
    original.scale={1.5,.8,2};
    const auto rotatedX=g::rotation(original)*g::axis(0);
    CHECK(m::length(rotatedX-g::direction(g::model(original),{1.f/1.5f,0,0}))<.001f);
    g::Drag drag;
    // The projected gizmo centre aligns with the selection in wide, compact
    // and tall layouts; an identical world translation produces one snapped
    // transform independently of absolute window origin and aspect ratio.
    for(const ui::Rect viewport: {ui::Rect{278,101,532,501},ui::Rect{370,101,776,501},ui::Rect{200,80,532,1000}}) {
        auto fitted=pose;const float aspect=viewport.w/viewport.h;
        fitted.fovY=editor_window::fitVerticalFov(pose.fovY,aspect);
        const g::Projection projection{fitted.viewProj(aspect),viewport,fitted.fovY};
        const auto layout=g::layout(projection,original,g::Mode::Translate);
        const auto pivot=projection.project(g::vector(original.translation));
        CHECK(pivot && near(pivot->x,layout.pivot.x) && near(pivot->y,layout.pivot.y));
        CHECK(layout.handles.size()==3);
        const auto& x=layout.handles[0];
        CHECK(g::hit(layout,x.points.back())==0);
        CHECK(g::hit(layout,{viewport.x+1,viewport.y+1})==-1);
        CHECK(drag.begin("object",original,projection,layout,0,x.points.back(),true));
        const auto destination=projection.project(layout.worldPivot+g::axis(0)*(layout.radius+1.12f));
        CHECK(destination);
        drag.move(*destination);
        CHECK(near(drag.preview.translation[0],1.0));
        CHECK(near(drag.preview.translation[1],original.translation[1]));
        CHECK(drag.preview.rotationDegrees==original.rotationDegrees);
        CHECK(drag.preview.scale==original.scale);
        const auto previous=drag.preview;
        drag.move(*destination);
        CHECK(!g::changed(previous,drag.preview)); // no incremental drift
        drag.cancel();
        CHECK(!drag.active());

        const auto scale=g::layout(projection,original,g::Mode::Scale);
        CHECK(g::hit(scale,scale.pivot)==3);
        CHECK(drag.begin("object",original,projection,scale,3,scale.pivot,true));
        drag.move(scale.pivot+m::Vec2{0,-38});
        CHECK(near(drag.preview.scale[0],2.25) && near(drag.preview.scale[1],1.2) && near(drag.preview.scale[2],3));
        CHECK(drag.preview.translation==original.translation);
        CHECK(drag.preview.rotationDegrees==original.rotationDegrees);
        drag.move(scale.pivot+m::Vec2{0,5000});
        CHECK(drag.preview.scale[0]>0); // never collapse to zero
        drag.cancel();

        const auto spin=g::layout(projection,original,g::Mode::Rotate);
        CHECK(!spin.handles.empty());
        const auto& ring=spin.handles.front();
        CHECK(drag.begin("object",original,projection,spin,ring.index,ring.points[0],true));
        for(std::size_t i=1;i<=12;++i)drag.move(ring.points[i]);
        CHECK(near(drag.preview.rotationDegrees[ring.index]-original.rotationDegrees[ring.index],90));
        CHECK(drag.preview.translation==original.translation && drag.preview.scale==original.scale);
        drag.cancel();
    }
    g::Transform negative=original;negative.scale[0]=-1.;
    const g::Projection projection{pose.viewProj(1.2f),{0,0,600,500},pose.fovY};
    const auto handles=g::layout(projection,negative,g::Mode::Scale);
    CHECK(drag.begin("object",negative,projection,handles,3,handles.pivot,false));
    drag.move(handles.pivot+m::Vec2{0,-38});
    CHECK(near(drag.preview.scale[0],-1.5));
    CHECK(!g::changed(original,original));
    // Homogeneous clipping must keep rays inside resized viewport bounds,
    // even if both endpoints are outside or the start is behind the view.
    const g::Projection clip{m::Mat4{}, {20,30,200,100},1.f};
    const auto across=editor_debug::clipSegment(clip,{-2,0,0},{2,0,0});
    CHECK(across && near((*across)[0].x,20) && near((*across)[1].x,220));
    CHECK(!editor_debug::clipSegment(clip,{-3,2,0},{3,2,0}));
    const auto crossing=editor_debug::clipSegment(clip,{0,0,-2},{0,0,0});
    CHECK(crossing && near((*crossing)[0].x,120));
    fuhgame::editor::DebugCollider collider;
    collider.shape=fuhgame::physics::BodyShape::Capsule;collider.halfExtents={.5f,1.5f,.5f};
    collider.center={2,0,0};collider.orientation=m::fromAxisAngle(m::kPi*.5f,{0,0,1});
    float minX=100,maxX=-100;int segments=0;
    editor_debug::wireCollider(collider,[&](m::Vec3 a,m::Vec3 b){
        minX=std::min({minX,a.x,b.x});maxX=std::max({maxX,a.x,b.x});++segments;
    });
    CHECK(segments>24 && near(minX,.5) && near(maxX,3.5));
    CHECK(near(editor_debug::forceLength(10),1) && near(editor_debug::forceLength(500),2));
    std::cout<<"Oriented and triangle picking, projected grips, snapping, immutable preview and resize passed\n";
}
