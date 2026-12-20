#pragma once

// Viewport authoring helpers. This tool deliberately uses overlay geometry and
// the project's Euler TRS rather than mutating a live scene::Node: every edit
// is a detached preview which the shell can commit through level_set_transform.
#include <fuhgame/project/level.hpp>
#include <fuhglgraphics/scene/picking.hpp>
#include <fuhglgraphics/ui/widgets.hpp>
#include <fuhgl/math/frustum.hpp>
#include <fuhgl/render/mesh.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

namespace editor_gizmo {
namespace math = fuhgl::math;
namespace ui = fuhglgraphics::ui;
namespace scene = fuhglgraphics::scene;
using Transform = fuhgame::project::LevelTransform;

enum class Mode { Select, Translate, Rotate, Scale };
inline math::Vec3 vector(const std::array<double,3>& v) { return {float(v[0]),float(v[1]),float(v[2])}; }
inline math::Vec3 axis(int i) {
    return {i == 0 ? 1.f : 0.f, i == 1 ? 1.f : 0.f, i == 2 ? 1.f : 0.f};
}
inline math::Quat rotation(const Transform& t) {
    // Same authored convention as project::detail::applyNodeTransform:
    // X is applied first, then Y, then Z.
    return math::fromAxisAngle(math::radians(float(t.rotationDegrees[2])), axis(2)) *
           math::fromAxisAngle(math::radians(float(t.rotationDegrees[1])), axis(1)) *
           math::fromAxisAngle(math::radians(float(t.rotationDegrees[0])), axis(0));
}
inline math::Mat4 model(const Transform& t) {
    return math::translate(vector(t.translation))*math::toMat4(rotation(t))*math::scale(vector(t.scale));
}
inline math::Vec3 point(const math::Mat4& m, math::Vec3 p) {
    const auto v = m*math::Vec4{p.x,p.y,p.z,1.f};
    return {v.x,v.y,v.z};
}
inline math::Vec3 direction(const math::Mat4& m, math::Vec3 p) {
    const auto v = m*math::Vec4{p.x,p.y,p.z,0.f};
    return {v.x,v.y,v.z};
}

/// Reuse the graphics library's slab/triangle picking, but use the actual
/// proxy boxes the forward editor draws. Transform a ray into box space;
/// keeping its direction unnormalized retains the original world-ray t.
inline std::optional<float> boxHit(const math::Ray& ray, const math::Mat4& matrix,
                                   math::Vec3 half = {0.6f,0.6f,0.6f}) {
    if (std::abs(matrix.determinant()) < 1e-12f) return {};
    const auto inverse = matrix.inverse();
    const scene::Ray local{point(inverse,ray.origin), direction(inverse,ray.dir)};
    float distance;
    if (!scene::rayIntersectAabb(local, half*(-1.f), half, distance)) return {};
    return distance;
}
/// Exact hit on a rotated box of the given half extents around `center`
/// (a physics body or trigger zone), not on its axis-aligned hull.
inline std::optional<float> orientedBoxHit(const math::Ray& ray, math::Vec3 center, math::Vec3 half, math::Quat orientation) {
    return boxHit(ray, math::translate(center)*math::toMat4(orientation), half);
}
inline std::optional<float> aabbHit(const math::Ray& ray, math::Vec3 lo, math::Vec3 hi) {
    float distance;
    if (!scene::rayIntersectAabb({ray.origin,ray.dir},lo,hi,distance)) return {};
    return distance;
}
inline std::optional<float> sphereHit(const math::Ray& ray, math::Vec3 centre, float radius) {
    const auto offset = ray.origin-centre;
    const float b = math::dot(offset,ray.dir), c = math::dot(offset,offset)-radius*radius;
    const float discriminant = b*b-c;
    if (discriminant < 0.f) return {};
    const float exit = -b+std::sqrt(discriminant);
    if (exit < 0.f) return {};
    return std::max(0.f,-b-std::sqrt(discriminant));
}
inline std::optional<float> meshHit(const math::Ray& ray, const fuhgl::render::MeshData& mesh,
                                   const math::Mat4& matrix, float maximum) {
    if (std::abs(matrix.determinant()) < 1e-12f) return {};
    const auto inverse = matrix.inverse();
    const scene::Ray local{point(inverse,ray.origin),direction(inverse,ray.dir)};
    const std::size_t count = mesh.vertexCount();
    const std::size_t indexCount = mesh.indices.empty() ? count : mesh.indices.size();
    const auto vertex = [&](std::size_t index) {
        const auto i = (mesh.indices.empty() ? index : mesh.indices[index])*fuhgl::render::MeshData::kFloatsPerVertex;
        return math::Vec3{mesh.vertices[i],mesh.vertices[i+1],mesh.vertices[i+2]};
    };
    float nearest = maximum;
    bool found = false;
    for (std::size_t i=0; i+2<indexCount; i+=3) {
        if (!mesh.indices.empty() && (mesh.indices[i]>=count || mesh.indices[i+1]>=count || mesh.indices[i+2]>=count)) continue;
        float t,u,v;
        if (scene::rayIntersectTriangle(local,vertex(i),vertex(i+1),vertex(i+2),t,u,v) && t < nearest) {
            nearest=t; found=true;
        }
    }
    return found ? std::optional<float>(nearest) : std::nullopt;
}

struct Projection {
    math::Mat4 viewProj;
    ui::Rect viewport;
    float fovY=0.f;
    std::optional<math::Vec2> project(math::Vec3 world) const {
        const auto clip=viewProj*math::Vec4{world.x,world.y,world.z,1.f};
        if (!(clip.w > 1e-5f) || clip.z < -clip.w || clip.z > clip.w) return {};
        const math::Vec2 result{viewport.x+(clip.x/clip.w+1.f)*viewport.w*.5f,
                                 viewport.y+(1.f-clip.y/clip.w)*viewport.h*.5f};
        if (!std::isfinite(result.x)||!std::isfinite(result.y)) return {};
        return result;
    }
    math::Ray ray(math::Vec2 screen) const {
        return math::rayFromScreen(viewProj,screen.x-viewport.x,screen.y-viewport.y,viewport.w,viewport.h);
    }
    float worldLength(math::Vec3 world) const {
        const auto clip=viewProj*math::Vec4{world.x,world.y,world.z,1.f};
        return 2.f*clip.w*std::tan(fovY*.5f)*76.f/viewport.h;
    }
};

inline math::Vec3 rotationAxis(const Transform& t, int i) {
    const auto z=math::fromAxisAngle(math::radians(float(t.rotationDegrees[2])),axis(2));
    const auto y=math::fromAxisAngle(math::radians(float(t.rotationDegrees[1])),axis(1));
    return i==0 ? z*y*axis(0) : i==1 ? z*axis(1) : axis(2);
}

struct Handle {
    int index=0; // 0..2 X/Y/Z; 3 uniform scale
    math::Vec3 worldAxis{};
    std::vector<math::Vec2> points;
    math::Vec2 label{};
};
struct Layout {
    Mode mode=Mode::Select;
    math::Vec3 worldPivot{};
    math::Vec2 pivot{};
    float radius=0.f;
    std::vector<Handle> handles;
};

inline Layout layout(const Projection& projection,const Transform& transform,Mode mode) {
    Layout result;
    result.mode=mode; result.worldPivot=vector(transform.translation);
    const auto pivot=projection.project(result.worldPivot);
    if (mode==Mode::Select || !pivot || !projection.viewport.contains(pivot->x,pivot->y)) return result;
    result.pivot=*pivot;
    result.radius=projection.worldLength(result.worldPivot);
    if (!std::isfinite(result.radius) || result.radius<=0.f) return result;
    for (int i=0;i<3;++i) {
        const auto a=mode==Mode::Rotate ? rotationAxis(transform,i) :
            mode==Mode::Scale ? rotation(transform)*axis(i) : axis(i);
        Handle h{i,a,{}};
        if (mode==Mode::Rotate) {
            // An edge-on rotation plane has no stable angular ray intersection.
            if (std::abs(math::dot(projection.ray(*pivot).dir,a))<.12f) continue;
            const auto u=math::normalize(math::cross(a,axis(std::abs(a.x)<.8f?0:1)));
            const auto v=math::cross(a,u);
            constexpr int steps=48;
            for(int j=0;j<=steps;++j) {
                const float angle=2.f*math::kPi*float(j)/steps;
                auto p=projection.project(result.worldPivot+(u*std::cos(angle)+v*std::sin(angle))*result.radius);
                if (!p) { h.points.clear();break; }
                h.points.push_back(*p);
            }
            if (h.points.empty()) continue;
        } else {
            auto end=projection.project(result.worldPivot+a*result.radius);
            if (!end || math::length(*end-*pivot)<14.f) continue;
            h.points={*pivot,*end};
        }
        h.label=h.points.back();
        result.handles.push_back(std::move(h));
    }
    if(mode==Mode::Scale) result.handles.push_back({3,{}, {*pivot},*pivot});
    if(mode==Mode::Rotate) {
        // Ring intersections are common. Choose points well separated from
        // other rings and from labels already placed (rather than putting all
        // labels at the same Euler-quadrant intersection).
        std::vector<math::Vec2> labels;
        for(auto& h:result.handles) {
            float best=-1.f;
            for(const auto candidate:h.points) {
                if(!projection.viewport.contains(candidate.x,candidate.y))continue;
                float labelSpace=48.f,ringSpace=24.f;
                for(auto label:labels)labelSpace=std::min(labelSpace,math::length(label-candidate));
                for(const auto& other:result.handles)if(other.index!=h.index)
                    for(auto p:other.points)ringSpace=std::min(ringSpace,math::length(p-candidate));
                const float score=2.f*labelSpace+ringSpace;
                if(score>best){best=score;h.label=candidate;}
            }
            labels.push_back(h.label);
        }
    }
    return result;
}

inline float segmentDistance(math::Vec2 p, math::Vec2 a, math::Vec2 b) {
    const auto ab=b-a;
    const float length2=math::dot(ab,ab);
    return math::length(p-(a+ab*std::clamp(length2>0.f?math::dot(p-a,ab)/length2:0.f,0.f,1.f)));
}

/// The rendered and interactive geometry share this exact polyline layout.
inline int hit(const Layout& l,math::Vec2 p) {
    // Label rectangles are part of the clickable grip, including all of
    // "Alle". Resolve overlapping axis labels by their centre distance.
    float labelDistance=std::numeric_limits<float>::max(); int label=-1;
    for(const auto& h:l.handles) {
        const auto centre=h.label;
        const float halfWidth=h.index==3?17.5f:8.5f;
        const float distance=math::length(p-centre);
        if(std::abs(p.x-centre.x)<=halfWidth && std::abs(p.y-centre.y)<=8.f && distance<labelDistance) {
            labelDistance=distance;label=h.index;
        }
    }
    if(label>=0)return label;
    float nearest=8.f; int index=-1;
    for(const auto& h:l.handles) {
        if(h.index==3) continue;
        for(std::size_t i=1;i<h.points.size();++i) {
            const auto a=l.mode==Mode::Rotate?h.points[i-1]:h.points[0]+(h.points[1]-h.points[0])*.25f;
            const float distance=segmentDistance(p,a,h.points[i]);
            if(distance<nearest) {nearest=distance;index=h.index;}
        }
    }
    return index;
}

inline std::optional<float> axisParameter(const math::Ray& ray, math::Vec3 pivot,math::Vec3 a) {
    const float k=math::dot(a,ray.dir),denom=1.f-k*k;
    if(denom<.001f) return {};
    const auto offset=ray.origin-pivot;
    const float value=(math::dot(offset,a)-k*math::dot(offset,ray.dir))/denom;
    return std::isfinite(value)?std::optional<float>(value):std::nullopt;
}
inline std::optional<math::Vec3> radial(const math::Ray& ray,math::Vec3 pivot,math::Vec3 normal,float radius) {
    const float divisor=math::dot(ray.dir,normal);
    if(std::abs(divisor)<.001f) return {};
    const float t=math::dot(pivot-ray.origin,normal)/divisor;
    const auto p=ray.origin+ray.dir*t-pivot;
    if(t<0.f||math::length(p)<radius*.08f) return {};
    return math::normalize(p);
}
inline double snap(double value,double step,bool enabled) {return enabled?std::round(value/step)*step:value;}
inline bool changed(const Transform& a,const Transform& b) {
    for(int i=0;i<3;++i)
        if(std::abs(a.translation[i]-b.translation[i])>1e-6 ||
           std::abs(a.rotationDegrees[i]-b.rotationDegrees[i])>1e-6 ||
           std::abs(a.scale[i]-b.scale[i])>1e-6) return true;
    return false;
}

/// Detached transaction. Pointer deltas are applied to the original TRS (not
/// to the preceding preview), except rotation's unwrapped angular accumulator.
/// It neither owns nor mutates a Session or a scene node.
class Drag {
public:
    bool begin(const std::string& id,const Transform& value,const Projection& projection,const Layout& l,
               int index,math::Vec2 mouse,bool snapEnabled) {
        cancel();
        const auto h=std::find_if(l.handles.begin(),l.handles.end(),[&](const auto& item){return item.index==index;});
        if(h==l.handles.end() || l.mode==Mode::Select) return false;
        start=preview=value; placement=id; mode=l.mode; activeAxis=index; frozen=l; projection_=projection;
        mouse_=mouse; snap_=snapEnabled; axis_=h->worldAxis; accum_=0.f;
        if(mode==Mode::Translate) {
            auto parameter=axisParameter(projection.ray(mouse),l.worldPivot,axis_);
            if(!parameter) return false;
            startAlong_=*parameter;
        } else if(mode==Mode::Rotate) {
            auto r=radial(projection.ray(mouse),l.worldPivot,axis_,l.radius);
            if(!r) return false;
            lastRadial_=*r;
        } else if(index<3) {
            const auto d=h->points.back()-l.pivot;
            length_=math::length(d); screenAxis_=d/length_;
        }
        active_=true;return true;
    }
    bool active() const {return active_;}
    void cancel() {active_=false;}
    void move(math::Vec2 mouse) {
        if(!active_||!std::isfinite(mouse.x)||!std::isfinite(mouse.y)) return;
        auto next=start;
        if(mode==Mode::Translate) {
            auto s=axisParameter(projection_.ray(mouse),frozen.worldPivot,axis_);
            if(!s)return;
            const double delta=snap(std::clamp(*s-startAlong_,-frozen.radius*40.f,frozen.radius*40.f),.25,snap_);
            next.translation[activeAxis]+=delta;
        } else if(mode==Mode::Rotate) {
            auto r=radial(projection_.ray(mouse),frozen.worldPivot,axis_,frozen.radius);
            if(!r)return;
            accum_+=std::atan2(math::dot(axis_,math::cross(lastRadial_,*r)),math::dot(lastRadial_,*r));
            lastRadial_=*r;
            next.rotationDegrees[activeAxis]+=snap(double(accum_)*180.0/math::kPi,15.,snap_);
        } else {
            const float movement=activeAxis==3 ? (mouse_.y-mouse.y)/76.f : math::dot(mouse-mouse_,screenAxis_)/length_;
            const double factor=std::clamp(snap(1.+movement,.1,snap_),.05,20.);
            for(int i=0;i<3;++i) if(activeAxis==3||activeAxis==i)
                next.scale[i]=start.scale[i]*factor;
        }
        preview=next;
    }
    std::string placement;
    Transform start,preview;
    Mode mode=Mode::Select;
    int activeAxis=-1;
    Layout frozen;
private:
    bool active_=false,snap_=true;
    Projection projection_;
    math::Vec2 mouse_{},screenAxis_{};
    math::Vec3 axis_{},lastRadial_{};
    float startAlong_=0.f,accum_=0.f,length_=1.f;
};

inline void render(ui::Batch2D& batch,const Layout& l,int active=-1) {
    constexpr math::Vec4 colors[]={{1.f,.31f,.29f,1},{.38f,.9f,.36f,1},{.35f,.65f,1.f,1},{1.f,.85f,.36f,1}};
    constexpr math::Vec4 shadow{.035f,.055f,.08f,.95f};
    for(const auto& h:l.handles) {
        const auto color=h.index==active?math::Vec4{1,1,.65f,1}:colors[h.index];
        for(std::size_t j=1;j<h.points.size();++j) {
            const auto a=h.points[j-1],b=h.points[j];
            batch.line(a.x,a.y,b.x,b.y,shadow,5.f);
            batch.line(a.x,a.y,b.x,b.y,color,h.index==active?3.5f:2.5f);
        }
    }
    for(const auto& h:l.handles) {
        const auto color=h.index==active?math::Vec4{1,1,.65f,1}:colors[h.index];
        const auto p=h.label;
        const std::string name=h.index==3?"Alle":std::string(1,"XYZ"[h.index]);
        const float width=h.index==3?35.f:17.f;
        if(l.mode==Mode::Translate) {
            const auto d=math::normalize(p-l.pivot), side=math::Vec2{-d.y,d.x};
            const auto a=p-d*12.f+side*5.f,b=p-d*12.f-side*5.f;
            batch.line(a.x,a.y,p.x,p.y,color,3.f);batch.line(b.x,b.y,p.x,p.y,color,3.f);
        }
        batch.fillRect({p.x-width*.5f,p.y-8.f,width,16.f},shadow,nullptr,{},2.f);
        batch.outlineRect({p.x-width*.5f,p.y-8.f,width,16.f},color,1.f,2.f);
        batch.text(ui::Font{1.f},name,p.x-float(name.size())*4.f,p.y-4.f,color);
    }
}
} // namespace editor_gizmo
