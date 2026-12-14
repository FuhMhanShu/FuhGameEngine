// Tests the orbit controller and the actual editor viewport event adapter
// without a GL context. This includes raw HiDPI mapping and resize while held.
#include "../tools/editor/editor_camera.hpp"
#include <fuhgl/math/frustum.hpp>

#include <cmath>
#include <iostream>
#include <limits>

namespace ec = editor_camera;
namespace ew = editor_window;
namespace math = fuhgl::math;
namespace ui = fuhglgraphics::ui;

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "Failed at line " << __LINE__ << ": " << #condition << '\n'; return 1; } } while (false)

bool near(float a, float b, float tolerance = 0.001f) { return std::abs(a-b) < tolerance; }
bool near(math::Vec3 a, math::Vec3 b, float tolerance = 0.001f) {
    return math::length(a-b) < tolerance;
}

int main() {
    ec::OrbitCamera camera;
    ec::Home home;
    camera.syncHome(home);
    CHECK(near(camera.camera().position, home.position));
    const auto originalDistance = camera.distance();
    camera.orbit(100.f, -25.f, 500.f);
    CHECK(!near(camera.camera().position, home.position));
    CHECK(near(camera.distance(), originalDistance));
    CHECK(near(camera.target(), home.target));
    CHECK(near(camera.camera().forward(), math::normalize(camera.target()-camera.camera().position)));

    // A movement over the same fraction of the window yields the same angle.
    ec::OrbitCamera larger;
    larger.syncHome(home);
    larger.orbit(200.f, -50.f, 1000.f);
    CHECK(near(larger.camera().position, camera.camera().position));
    const auto orbitPosition = camera.camera().position;
    camera.syncHome(home);
    CHECK(near(camera.camera().position, orbitPosition)); // repeated render never resets user input

    const auto pose = camera.camera();
    const float unitsPerPixel = 2.f*camera.distance()*std::tan(pose.fovY*0.5f)/500.f;
    camera.pan(40.f, 0.f, 500.f, 1.2f);
    CHECK(near(camera.target(), home.target-pose.right()*(40.f*unitsPerPixel)));
    camera.zoom(3.f);
    CHECK(camera.distance() < originalDistance);
    camera.zoom(-3.f);
    CHECK(near(camera.distance(), originalDistance));
    camera.zoom(1000.f);
    CHECK(near(camera.distance(), 0.75f));
    camera.zoom(-1000.f);
    CHECK(near(camera.distance(), originalDistance*8.f));
    camera.orbit(0.f, 10000.f, 500.f);
    CHECK(camera.elevation() < math::kPi*.5f);
    camera.orbit(0.f, -10000.f, 500.f);
    CHECK(camera.elevation() > 0.f);
    camera.focus({10.f, 5.f, -20.f}, 2.f);
    CHECK(near(camera.target(), {10.f, 5.f, -20.f}));
    CHECK(near(camera.distance(), 7.f));

    // The target stays at the exact screen centre across changed aspects, with
    // the same fitted projection used by the editor's ground picker.
    for (float aspect : {0.5f, 1.06f, 2.f}) {
        auto fitted = camera.camera();
        fitted.fovY = ew::fitVerticalFov(fitted.fovY, aspect);
        const auto ray = math::rayFromScreen(fitted.viewProj(aspect), 250.f, 250.f, 500.f, 500.f);
        CHECK(near(ray.dir, fitted.forward(), .002f));
    }
    camera.reset();
    CHECK(near(camera.camera().position, home.position));
    CHECK(near(camera.distance(), originalDistance));
    ec::Home large{{1000,0,500}, {1500,1000,1000}, 2.f, 8000.f};
    camera.syncHome(large);
    CHECK(near(camera.camera().position, large.position));
    camera.focus({1000,0,500}, 1.f);
    CHECK(camera.camera().nearPlane < 2.f && camera.camera().farPlane >= 8000.f);
    const auto focused = camera.camera().position;
    camera.zoom(std::numeric_limits<float>::quiet_NaN());
    camera.pan(1.f, 2.f, 0.f, 1.f);
    CHECK(near(camera.camera().position, focused));

    ui::UiRoot root;
    auto& viewport = root.root.add<ec::ViewportImage>();
    auto& unrelated = root.root.add<ui::Button>();
    unrelated.rect = {1,1,100,30};
    ew::Pointer pointer;
    ew::Input input(root, pointer, [&] {
        viewport.rect = {100, 100, root.logicalWidth()-200, root.logicalHeight()-200};
    });
    input.setGeometryChanged([&] { viewport.cancelGesture(); });
    int clicks = 0, orbits = 0, pans = 0, wheels = 0, buttonClicks = 0;
    float totalDx = 0.f;
    viewport.clicked = [&](float, float) { ++clicks; };
    viewport.orbit = [&](float dx, float) { ++orbits; totalDx += dx; };
    viewport.pan = [&](float, float) { ++pans; };
    viewport.zoom = [&](float) { ++wheels; };
    unrelated.clicked.connect([&] { ++buttonClicks; });
    using Button = fuhgl::MouseButton;
    using Action = fuhgl::Action;
    auto press = [&](Button button) { input.mouseButton(button, Action::Press); };
    auto release = [&](Button button) { input.mouseButton(button, Action::Release); };

    // A real native-sized HiDPI window: small movement remains a click, large
    // movement is a gesture. A second button cannot steal a live capture.
    CHECK(input.synchronize({560,360,1120,720}));
    input.move(200,150); press(Button::Left); input.move(201,151); release(Button::Left);
    CHECK(clicks == 1 && orbits == 0);
    input.move(200,150); press(Button::Left); input.move(201,150); input.move(230,150);
    CHECK(orbits == 1 && near(totalDx,60.f));
    press(Button::Right); release(Button::Right);
    CHECK(root.captured() == &viewport);
    input.move(540,150); release(Button::Left); // finish outside the viewport
    CHECK(clicks == 1 && orbits == 2 && !root.captured());
    input.move(200,150); press(Button::Middle); input.move(220,160); release(Button::Middle);
    CHECK(pans == 1 && clicks == 1);
    // Shift+left drag uses exactly the same pan callback, even on a touchpad.
    ui::Event start; start.type = ui::EventType::MouseButton; start.button = ui::MouseButton::Left;
    start.down = true; start.x = 400; start.y = 300; start.modifiers = ui::ModShift;
    root.dispatch(start);
    ui::Event move; move.type = ui::EventType::MouseMove; move.x = 450; move.y = 330;
    root.dispatch(move);
    start.down = false; start.x = move.x; start.y = move.y;
    root.dispatch(start);
    CHECK(pans == 2 && clicks == 1);
    input.move(200,150); input.scroll(0, 1);
    input.move(20,10); input.scroll(0, 1);
    CHECK(wheels == 1);

    // Reprojection of a stationary native pointer during resize is not a
    // camera delta. Minimize must release the correct non-left capture.
    input.move(200,150); press(Button::Right); input.move(220,150);
    const int beforeResize = orbits;
    CHECK(input.synchronize({1120,720,1120,720}));
    CHECK(orbits == beforeResize);
    input.move(240,150); CHECK(orbits == beforeResize);
    release(Button::Right);
    input.move(400,300); press(Button::Middle);
    CHECK(root.captured() == &viewport);
    CHECK(!input.synchronize({0,0,0,0}));
    CHECK(!root.captured());
    CHECK(input.synchronize({1120,720,1120,720}));
    viewport.navigationEnabled = false;
    input.move(400,300); press(Button::Left); input.move(500,350); release(Button::Left);
    input.scroll(0, 1);
    CHECK(orbits == beforeResize && clicks == 1 && wheels == 1);
    input.move(20,10); press(Button::Left); release(Button::Left);
    CHECK(buttonClicks == 1);

    // A transform grip gets priority over navigation. It receives movement
    // and a single release, while geometry changes and Escape cancel instead.
    viewport.navigationEnabled=true;viewport.focusable=true;
    int begins=0,moves=0,ends=0,cancels=0;
    viewport.beginTool=[&](float,float){++begins;return true;};
    viewport.moveTool=[&](float,float){++moves;};
    viewport.endTool=[&]{++ends;};
    viewport.cancelTool=[&]{++cancels;};
    input.move(400,300);press(Button::Left);input.move(450,320);release(Button::Left);
    CHECK(begins==1 && moves>=1 && ends==1 && cancels==0 && orbits==beforeResize);
    input.move(400,300);press(Button::Left);input.move(450,320);
    CHECK(input.synchronize({1600,720,1600,720}));
    release(Button::Left);
    CHECK(begins==2 && ends==1 && cancels==1);
    input.move(400,300);press(Button::Left);input.move(450,320);
    ui::Event escape;escape.type=ui::EventType::Key;escape.key=ui::KeyEscape;escape.keyDown=true;
    root.dispatch(escape);release(Button::Left);
    CHECK(begins==3 && ends==1 && cancels==2 && orbits==beforeResize);
    std::cout << "Orbit pose, pan, zoom, focus, projection, resize and native viewport gestures passed\n";
}
