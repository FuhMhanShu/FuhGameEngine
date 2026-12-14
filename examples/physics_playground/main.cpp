// A small, independent physics playground. Every visible body pose comes
// from the public World API; no Bullet header or renderer-driven motion.
#include <fuhgame/physics/world.hpp>
#include <fuhgame/platform/application.hpp>
#include <fuhgame/runtime/play_objects.hpp>
#include <fuhgl/gl/state.hpp>

#include <charconv>
#include <cmath>
#include <deque>
#include <fstream>
#include <iostream>
#include <string_view>

namespace {
using namespace fuhgame::physics;
using namespace fuhgl::math;
namespace render = fuhgl::render;
namespace gl = fuhgl::gl;

class PlaygroundCamera final : public fuhgl::Camera {
public:
    explicit PlaygroundCamera(bool continuousDemo = false) : continuousDemo_(continuousDemo) {}
    Vec3 eye() const override { return continuousDemo_ ? Vec3{-3.f, 10.f, 12.f} : Vec3{11.f, 8.f, 15.f}; }
    Mat4 view() const override { return lookAt(eye(), continuousDemo_ ? Vec3{0,0,0} : Vec3{0,1.8f,0}, {0,1,0}); }
    Mat4 projection(float aspect) const override { return perspective(radians(continuousDemo_ ? 35.f : 42.f), aspect, .1f, 100.f); }
    void update(float) override {}
private:
    bool continuousDemo_;
};

struct RenderBody {
    BodyHandle handle;
    render::Mesh mesh;
};
class Playground {
public:
    bool create(bool staticWorld, bool continuousDemo = false, bool jointsDemo = false) {
        bodies_.clear();
        discreteBall_ = {}; continuousBall_ = {};
        world_ = continuousDemo ? World::create({{0,0,0}}) : World::create();
        if (!world_) return false;
        if (continuousDemo) return createContinuousDemo();
        if (jointsDemo) return createJointsDemo();
        if (staticWorld) return createStaticWorld();
        RigidBodyDescription floor;
        floor.motion = MotionType::Static;
        floor.halfExtents = {6.f, .25f, 4.f};
        floor.pose.position = {0,-.25f,0};
        floor.layer = staticLayer;
        if (!add(floor, {.20f,.30f,.35f})) return false;
        // A three-body stack and a falling impactor.
        RigidBodyDescription box;
        for (int i=0;i<3;++i) {
            box.pose.position = {-2.f, .5f+i, 0};
            if (!add(box,{.17f,.72f,.82f})) return false;
        }
        box.pose.position = {-1.65f, 5.2f, .20f};
        box.pose.orientation = fromAxisAngle(.5f,{1,0,1});
        if (!add(box,{.98f,.48f,.18f})) return false;
        if (!world_->applyTorqueImpulse(bodies_.back().handle,{.08f,.1f,.10f})) return false;
        // A pitched ramp with a rolling ball; mesh and collider use the
        // exact same orientation returned from the solver.
        RigidBodyDescription ramp;
        ramp.motion = MotionType::Static;
        ramp.layer = staticLayer;
        ramp.halfExtents = {2.f,.18f,.8f};
        ramp.pose.position = {2.8f, .85f,-.2f};
        ramp.pose.orientation = fromAxisAngle(-.35f,{0,0,1});
        if (!add(ramp,{.35f,.48f,.60f})) return false;
        RigidBodyDescription ball;
        ball.collider = ColliderType::Sphere;
        ball.radius = .48f;
        ball.pose.position = {1.5f, 2.8f,-.20f};
        ball.restitution = .3f;
        if (!add(ball,{.98f,.77f,.16f})) return false;
        return true;
    }
    bool step() { return world_->step(1.f/60.f); }
    void printContinuousResult() const {
        if (discreteBall_ && continuousBall_)
            std::cout << "Discrete ball x=" << world_->state(discreteBall_)->pose.position.x
                      << ", CCD ball x=" << world_->state(continuousBall_)->pose.position.x << '\n';
    }
    std::vector<render::DrawItem> draws() const {
        std::vector<render::DrawItem> result;
        for (const auto& visual : bodies_) {
            if (const auto state = world_->state(visual.handle)) {
                result.push_back({&visual.mesh,nullptr,
                    translate(state->pose.position)*toMat4(state->pose.orientation)});
            }
        }
        return result;
    }
private:
    using Triangle = std::array<Vec3,3>;
    // Both the render mesh and Bullet collider use the very same triangles
    // (including the terrain cell diagonal). Visuals are stored relative to
    // the centre returned by the solver, just like the primitive bodies.
    bool addSurface(std::optional<BodyHandle> handle, const std::vector<Triangle>& triangles, Vec3 color) {
        if (!handle) return false;
        const auto state = world_->state(*handle);
        if (!state) return false;
        render::MeshData data;
        for (const auto& triangle : triangles) {
            const Vec3 normal = normalize(cross(triangle[1]-triangle[0],triangle[2]-triangle[0]));
            for (const auto vertex : triangle) {
                const Vec3 local = vertex-state->pose.position;
                data.vertices.insert(data.vertices.end(),{local.x,local.y,local.z,normal.x,normal.y,normal.z,
                    color.x,color.y,color.z,0,0});
            }
        }
        bodies_.emplace_back();
        bodies_.back().handle = *handle;
        bodies_.back().mesh.setMeshData(data);
        return true;
    }

    bool createContinuousDemo() {
        // Two separate tracks, identical metre-scale walls, balls and input
        // velocities. No gravity: the experiment isolates translation in X.
        // Orange (far track) is discrete; blue (near track) uses CCD.
        for (bool continuous : {false,true}) {
            const float z = continuous ? 1.8f : -1.8f;
            RigidBodyDescription track;
            track.motion = MotionType::Static;
            track.layer = staticLayer;
            track.halfExtents = {5.f,.09f,1.3f};
            track.pose.position = {0,-.09f,z};
            if (!add(track,{.24f,.32f,.39f})) return false;
            RigidBodyDescription wall;
            wall.motion = MotionType::Static;
            wall.layer = staticLayer;
            wall.halfExtents = {.04f,.8f,1.1f};
            wall.pose.position = {0,.8f,z};
            if (!add(wall,{.64f,.69f,.75f})) return false;
            RigidBodyDescription ball;
            ball.collider = ColliderType::Sphere;
            ball.radius = .35f;
            ball.pose.position = {-4,.5f,z};
            ball.continuousCollision = continuous;
            if (!add(ball,continuous ? Vec3{.12f,.72f,.95f} : Vec3{.98f,.48f,.12f})) return false;
            const auto body = bodies_.back().handle;
            (continuous ? continuousBall_ : discreteBall_) = body;
            // Exactly 8 m per 60 Hz tick if no collision occurs.
            if (!world_->setVelocity(body,{480,0,0},{})) return false;
        }
        return true;
    }

    bool createJointsDemo() {
        // Left: a rigid cantilever. Right: a swinging pendulum, connected at
        // its upper endpoint to a static post. The meshes follow solver poses.
        RigidBodyDescription floor;
        floor.motion = MotionType::Static;
        floor.layer = staticLayer;
        floor.halfExtents = {5.f,.15f,3.2f};
        floor.pose.position = {0,-.15f,0};
        if (!add(floor,{.25f,.32f,.39f})) return false;
        RigidBodyDescription support = floor;
        support.halfExtents = {.25f,2.f,.3f};
        support.pose.position = {-3,2,0};
        if (!add(support,{.60f,.67f,.73f})) return false;
        const auto fixedSupport = bodies_.back().handle;
        RigidBodyDescription beam;
        beam.halfExtents = {1.15f,.23f,.25f};
        beam.pose.position = {-1.65f,3.75f,0};
        if (!add(beam,{.12f,.72f,.95f})) return false;
        JointDescription fixed;
        fixed.a = fixedSupport; fixed.b = bodies_.back().handle;
        fixed.worldFrame.position = {-2.8f,3.75f,0};
        if (!world_->addJoint(fixed)) return false;
        // A visible load at the free end is joined rigidly to the beam.
        RigidBodyDescription load;
        load.halfExtents = {.33f,.33f,.33f};
        load.pose.position = {-.65f,3.20f,0};
        if (!add(load,{.12f,.72f,.95f})) return false;
        JointDescription connection;
        connection.a = fixed.b; connection.b = bodies_.back().handle;
        connection.worldFrame.position = {-.65f,3.55f,0};
        if (!world_->addJoint(connection)) return false;
        // The post is offset in depth so the pendulum can swing freely.
        support.pose.position = {2,2,-.55f};
        if (!add(support,{.60f,.67f,.73f})) return false;
        const auto hingeSupport = bodies_.back().handle;
        RigidBodyDescription arm;
        constexpr float initialTilt = .8f;
        const Vec3 pivot{2,3.85f,0};
        arm.halfExtents = {.14f,1.25f,.18f};
        arm.pose.orientation = fromAxisAngle(initialTilt,{0,0,1});
        arm.pose.position = pivot + Vec3{1.25f*std::sin(initialTilt),-1.25f*std::cos(initialTilt),0};
        if (!add(arm,{.98f,.48f,.12f})) return false;
        JointDescription hinge;
        hinge.type = JointType::Hinge;
        hinge.a = hingeSupport; hinge.b = bodies_.back().handle;
        hinge.worldFrame.position = pivot;
        hinge.hingeLimits = HingeLimits{-1.9f,.3f};
        return bool(world_->addJoint(hinge));
    }

    bool createStaticWorld() {
        HeightfieldDescription field;
        field.width = 7; field.depth = 5;
        field.sizeX = 12; field.sizeZ = 8;
        // A low ridge at the back and a shallow irregular valley beneath an
        // elevated pathway. This is native collision geometry, not a box.
        field.heights = {
            .6f,1.1f,1.5f,1.2f,.7f,1.2f,.5f,
            .2f,.6f,.5f,.4f,.1f,.3f,.6f,
            0,0,0,-.2f,-.5f,-.3f,.1f,
            0,0,0,-.2f,-.4f,-.3f,.2f,
            .1f,.1f,.2f,.1f,0,.2f,.5f
        };
        const auto vertex = [&](std::size_t x, std::size_t z) {
            return Vec3{-field.sizeX*.5f+float(x)*field.sizeX/float(field.width-1),
                         field.heights[x+field.width*z],
                         -field.sizeZ*.5f+float(z)*field.sizeZ/float(field.depth-1)};
        };
        std::vector<Triangle> terrain;
        for (std::size_t z=0;z+1<field.depth;++z) for (std::size_t x=0;x+1<field.width;++x) {
            terrain.push_back({vertex(x,z),vertex(x,z+1),vertex(x+1,z+1)});
            terrain.push_back({vertex(x,z),vertex(x+1,z+1),vertex(x+1,z)});
        }
        if (!addSurface(world_->addHeightfield(field),terrain,{.28f,.47f,.36f})) return false;
        StaticMeshDescription pathway;
        // A ramp and a raised deck: there is open space below the triangles.
        const auto quad = [&](Vec3 a,Vec3 b,Vec3 c,Vec3 d) {
            pathway.triangles.push_back({a,b,c});
            pathway.triangles.push_back({a,c,d});
        };
        quad({0,.15f,-1},{0,.15f,1},{2,1.2f,1},{2,1.2f,-1});
        quad({2,1.2f,-1},{2,1.2f,1},{5,1.2f,1},{5,1.2f,-1});
        if (!addSurface(world_->addStaticMesh(pathway),pathway.triangles,{.52f,.59f,.69f})) return false;
        RigidBodyDescription box;
        box.pose.position = {-3,4,0};
        box.pose.orientation = fromAxisAngle(.35f,{1,0,1});
        if (!add(box,{.17f,.72f,.82f})) return false;
        box.pose.position = {3.8f,4.2f,0};
        box.pose.orientation = {};
        if (!add(box,{.98f,.48f,.18f})) return false;
        RigidBodyDescription ball;
        ball.collider = ColliderType::Sphere;
        ball.radius = .48f;
        ball.pose.position = {1.5f,3.8f,0};
        ball.restitution = .2f;
        return add(ball,{.98f,.77f,.16f});
    }

    bool add(const RigidBodyDescription& description, Vec3 color) {
        auto body = world_->add(description);
        if (!body) return false;
        bodies_.emplace_back();
        auto& visual = bodies_.back();
        visual.handle = *body;
        // Reuse the engine's existing banded sphere mesh, which makes the
        // angular motion visible rather than drawing a featureless sphere.
        BodySettings meshSettings;
        meshSettings.shape = description.collider == ColliderType::Sphere ? BodyShape::Ball : BodyShape::Box;
        meshSettings.halfExtents = description.collider == ColliderType::Sphere
            ? Vec3{description.radius,description.radius,description.radius} : description.halfExtents;
        visual.mesh.setMeshData(fuhgame::runtime::PlayObjects::bodyMesh(meshSettings,color));
        return true;
    }
    std::unique_ptr<World> world_;
    std::deque<RenderBody> bodies_;
    BodyHandle discreteBall_, continuousBall_;
};

/// Actual GPU readback in screenshot mode (also works on surfaceless EGL).
bool capture(fuhgl::render::ForwardRenderer& renderer, const PlaygroundCamera& camera,
             const Playground& playground, const std::string& path, int width, int height) {
    fuhgl::Renderbuffer color, depth;
    fuhgl::Framebuffer target;
    if (!color.create() || !depth.create() || !target.create()) return false;
    color.bind(); color.storage(gl::GL_RGBA8,width,height);
    depth.bind(); depth.storage(gl::GL_DEPTH_COMPONENT24,width,height);
    target.bind();
    target.attachRenderbuffer(fuhgl::Framebuffer::Attachment::Color0,color);
    target.attachRenderbuffer(fuhgl::Framebuffer::Attachment::Depth,depth);
    if (!target.isComplete()) return false;
    renderer.render(camera, playground.draws(), width, height);
    target.bind();
    std::vector<unsigned char> data(std::size_t(width)*height*4);
    gl::readPixels(0,0,width,height,gl::GL_RGBA,gl::GL_UNSIGNED_BYTE,data.data());
    std::ofstream output(path,std::ios::binary);
    output << "P6\n" << width << " " << height << "\n255\n";
    for (int y=height-1;y>=0;--y) for (int x=0;x<width;++x)
        output.write(reinterpret_cast<const char*>(&data[(y*width+x)*4]),3);
    return bool(output);
}
} // namespace

int main(int argc, char** argv) {
    std::string screenshot;
    int ticks=90;
    bool staticWorld=false, continuousDemo=false, jointsDemo=false, ticksExplicit=false;
    for (int i=1;i<argc;++i) {
        const std::string_view arg=argv[i];
        if (arg=="--screenshot" && i+1<argc) screenshot=argv[++i];
        else if (arg=="--static-world") staticWorld=true;
        else if (arg=="--ccd") continuousDemo=true;
        else if (arg=="--joints") jointsDemo=true;
        else if (arg=="--ticks" && i+1<argc) {
            ticksExplicit=true;
            const std::string_view value=argv[++i];
            const auto result=std::from_chars(value.data(),value.data()+value.size(),ticks);
            if (result.ec!=std::errc{} || result.ptr!=value.data()+value.size() || ticks<0 || ticks>6000) return 2;
        } else {
            std::cerr << "Usage: fuhgame_physics_playground [--static-world | --ccd | --joints] [--screenshot file.ppm --ticks N]\n";
            return 2;
        }
    }
    if (int(staticWorld)+int(continuousDemo)+int(jointsDemo)>1) return 2;
    if (continuousDemo && !ticksExplicit) ticks=1;
    if (!World::backendAvailable()) {
        std::cerr << "The physics playground requires FUHGAME_ENABLE_BULLET=ON\n"; return 1;
    }
    fuhgame::Application application;
    std::string error;
    if (!application.open("FuhGameEngine - Physik-Spielplatz",960,540,error)) {
        std::cerr << error << '\n'; return 1;
    }
    Playground playground;
    if (!playground.create(staticWorld,continuousDemo,jointsDemo)) return 1;
    PlaygroundCamera camera(continuousDemo);
    auto& renderer=application.renderer();
    renderer.setClearColor({.075f,.105f,.15f});
    renderer.setAmbient({.39f,.39f,.39f});
    renderer.addLight(render::Light::directional({.4f,-1.f,-.5f},{1,.97f,.88f},1.2f));
    if (!screenshot.empty()) {
        for (int i=0;i<ticks;++i) if (!playground.step()) return 1;
        playground.printContinuousResult();
        return capture(renderer,camera,playground,screenshot,960,540) ? 0 : 1;
    }
    auto& window=application.window();
    if (continuousDemo) std::cout << "CCD comparison: Space = one fixed tick, R = reset, Escape = exit\n";
    window.setKeyCallback([&](fuhgl::Key key,fuhgl::Action event) {
        if (event!=fuhgl::Action::Press) return;
        if (key==fuhgl::Key::Escape) window.setShouldClose(true);
        if (continuousDemo && key==fuhgl::Key::R && !playground.create(false,true)) window.setShouldClose(true);
        if (continuousDemo && key==fuhgl::Key::Space) {
            if (!playground.step()) window.setShouldClose(true);
            else playground.printContinuousResult();
        }
    });
    application.run([&](double) { if (!continuousDemo && !playground.step()) window.setShouldClose(true); },
        [&](int width,int height,double) { renderer.render(camera,playground.draws(),width,height); });
}
