// Qt-free FuhGameEditor shell. The UI never mutates runtime nodes: all
// authoring operations pass through the same session dispatcher as MCP.
#include <fuhgame/core/version.hpp>
#include <fuhgame/host/desktop.hpp>
#include <fuhgame/editor/session.hpp>
#include <fuhgame/editor/physics_debug.hpp>
#include <fuhgame/gameplay/human_figures.hpp>
#include <fuhgame/project/project_export.hpp>
#include <fuhgame/project/effect_definition.hpp>
#include <fuhgame/project/project_template.hpp>
#include <fuhgame/project/level_logic.hpp>
#include <fuhgame/runtime/effect_particle_renderer.hpp>
#include <fuhgame/runtime/effect_shake.hpp>
#include <fuhgame/runtime/effect_mesh_draws.hpp>
#include <fuhgame/runtime/play_hud.hpp>
#include <fuhgame/runtime/texts.hpp>
#include <fuhgame/runtime/play_objects.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include <fuhglgraphics/world/streaming.hpp>
#include <fuhglgraphics/ui/ui_root.hpp>
#include <fuhglgraphics/ui/widgets.hpp>
#include <fuhglgraphics/ui/text_area.hpp>
#include "window_layout.hpp"
#include "retro_style.hpp"
#include "editor_camera.hpp"
#include "transform_gizmo.hpp"
#include "physics_debug_overlay.hpp"
#include "geo_map.hpp"
#include "effect_inspector.hpp"
#include "quest_inspector.hpp"
#include "quest_graph_panel.hpp"
#include "scene_panel.hpp"
#include "condition_inspector.hpp"
#include "../player/scene_media.hpp"
#include "../player/town_look.hpp"
#include <fuhgl/render/forward_renderer.hpp>
#include <fuhgl/render/mesh.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhgl/gl/state.hpp>
#include <fuhgl/math/frustum.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>

namespace {
namespace ui = fuhglgraphics::ui;
namespace io = fuhglgraphics::io;
namespace ed = fuhgame::editor;
namespace math = fuhgl::math;
namespace gizmo = editor_gizmo;
namespace gl = fuhgl::gl;
namespace fs = std::filesystem;
using io::Json;
constexpr int width = editor_window::designWidth, height = editor_window::designHeight;
constexpr int viewWidth = editor_window::designViewWidth, viewHeight = editor_window::designViewHeight;

Json stringJson(const std::string& value) { Json j; j.type = Json::Type::String; j.str = value; return j; }
Json objectJson() { Json j; j.type = Json::Type::Object; return j; }
/// Breaks plain text into lines of at most `width` characters (UTF-8 aware, at spaces).
std::string wrapText(const std::string& text, std::size_t width) {
    std::string out, line, word;
    auto length = [](const std::string& s) { std::size_t n = 0; for (unsigned char c : s) n += (c & 0xC0) != 0x80; return n; };
    auto flushWord = [&] {
        if (word.empty()) return;
        if (!line.empty() && length(line) + 1 + length(word) > width) { out += line + "\n"; line.clear(); }
        line += (line.empty() ? "" : " ") + word; word.clear();
    };
    for (char c : text) {
        if (c == ' ') flushWord();
        else if (c == '\n') { flushWord(); out += line + "\n"; line.clear(); }
        else word += c;
    }
    flushWord();
    return out + line;
}
std::string numberText(double value) {
    std::ostringstream out; out << std::setprecision(9) << value; return out.str();
}

/// Read-only, compact time-window diagram. The list below it provides
/// keyboard/mouse selection of every layer; the diagram follows that selection.
class EffectTimelineChart : public ui::Label {
public:
    double duration = 0.0;
    double playhead = -1.0; ///< Negative when the preview stage is closed.
    int selected = -1;
    struct Row { std::string name; double start, end; };
    std::vector<Row> rows;
    void render(ui::Batch2D& batch, const ui::Theme& theme, float ox, float oy) const override {
        const ui::Rect bounds{ox + rect.x, oy + rect.y, rect.w, rect.h};
        if (bounds.w <= 0 || bounds.h <= 0 || duration <= 0) return;
        const auto font = ui::Font{1.f};
        const float labelWidth = bounds.w * .34f;
        const float trackWidth = bounds.w - labelWidth;
        const float rowHeight = bounds.h / 4.f;
        const int first = std::clamp(selected - 1, 0, std::max(0,int(rows.size()) - 4));
        batch.pushScissor(bounds);
        for (int index = first; index < std::min(int(rows.size()),first + 4); ++index) {
            const auto& row = rows[std::size_t(index)];
            const float y = bounds.y + float(index - first) * rowHeight;
            const auto segments = editor_effect::timeWindowFractions(duration,row.start,row.end);
            batch.text(font,editor_style::ellipsis(row.name,font,labelWidth - 4.f),bounds.x,y + 2.f,
                       index == selected ? theme.accent : theme.text);
            const ui::Rect track{bounds.x + labelWidth,y + 2.f,trackWidth,std::max(1.f,rowHeight - 4.f)};
            batch.fillRect(track,theme.controlBg);
            if (segments[1] > segments[0])
                batch.fillRect({track.x + track.w * segments[0],track.y,
                    track.w * (segments[1] - segments[0]),track.h},index == selected ? theme.accent : theme.selection);
        }
        if (playhead >= 0.0 && std::isfinite(playhead)) {
            const float cursor = float(std::clamp(playhead / duration,0.0,1.0));
            const float x = bounds.x + labelWidth + cursor*trackWidth;
            batch.fillRect({std::min(x,bounds.right()-1.f),bounds.y,1.f,bounds.h},theme.text);
        }
        batch.popScissor();
    }
};

/// Read-only plot of the selected envelope. Layer-time curves have a
/// preview clock cursor; particle-age curves have independent particle clocks.
class EffectCurveChart : public ui::Label {
public:
    Json points;
    int selected = -1;
    double playhead = -1.0; ///< Normalized layer progress, negative outside the window.
    bool particleAge = false; ///< Age, rather than elapsed layer time, on the horizontal axis.
    std::size_t channel = 1; ///< Selected RGB component, or the scalar factor.
    void render(ui::Batch2D& batch, const ui::Theme& theme, float ox, float oy) const override {
        const ui::Rect bounds{ox+rect.x,oy+rect.y,rect.w,rect.h};
        const ui::Rect plot{bounds.x+22.f,bounds.y+7.f,bounds.w-30.f,bounds.h-26.f};
        if (plot.w < 2.f || plot.h < 2.f || points.arr.empty()) return;
        const auto font = ui::Font{1.f};
        batch.pushScissor(bounds);
        batch.fillRect(plot,theme.controlBg);
        for (int step=0; step<=4; ++step) {
            const float fraction = float(step)*.25f;
            batch.fillRect({plot.x+fraction*(plot.w-1.f),plot.y,1.f,plot.h},theme.selection);
            batch.fillRect({plot.x,plot.y+fraction*(plot.h-1.f),plot.w,1.f},theme.selection);
        }
        batch.text(font,"1",bounds.x+4.f,plot.y,theme.text);
        batch.text(font,"0",bounds.x+4.f,plot.bottom()-8.f,theme.text);
        batch.text(font,"0",plot.x,plot.bottom()+3.f,theme.text);
        batch.text(font,particleAge ? "Alter" : "Zeit",plot.x+plot.w*.5f-16.f,plot.bottom()+3.f,theme.text);
        batch.text(font,"1",plot.right()-8.f,plot.bottom()+3.f,theme.text);
        const auto position = [&](const Json& key) {
            return std::array<float,2>{plot.x+float(key[0].number)*plot.w,
                plot.bottom()-float(key[channel].number)*plot.h};
        };
        // One existing UI-batch line per pair of neighboring keys.
        for (std::size_t index=1; index<points.arr.size(); ++index) {
            const auto first=position(points.arr[index-1]), second=position(points.arr[index]);
            batch.line(first[0],first[1],second[0],second[1],theme.accent,2.f);
        }
        if (playhead >= 0.0 && playhead <= 1.0)
            batch.fillRect({plot.x+float(playhead)*plot.w,plot.y,1.f,plot.h},theme.text);
        for (std::size_t index=0; index<points.arr.size(); ++index) {
            const auto point=position(points.arr[index]);
            const bool active=int(index)==selected;
            const float radius=active ? 4.f : 3.f;
            batch.fillCircle(point[0],point[1],radius,active ? theme.text : theme.accent);
        }
        batch.popScissor();
    }
};

/// Real offscreen framebuffer; texture is composited into the UI viewport.
struct Target {
    fuhgl::Framebuffer framebuffer;
    fuhgl::Texture color;
    fuhgl::Renderbuffer depth;
    bool create(int w, int h) {
        if (!framebuffer.create() || !color.create(fuhgl::Texture::Target::Tex2D) || !depth.create()) return false;
        color.bind();
        color.setImage2D(0, gl::GL_RGBA8, w, h, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, nullptr);
        color.setParameteri(gl::GL_TEXTURE_MIN_FILTER, gl::GL_LINEAR);
        color.setParameteri(gl::GL_TEXTURE_MAG_FILTER, gl::GL_LINEAR);
        depth.bind(); depth.storage(gl::GL_DEPTH_COMPONENT24, w, h);
        framebuffer.bind(); framebuffer.setSize(w, h);
        framebuffer.attachTexture2D(fuhgl::Framebuffer::Attachment::Color0, color);
        framebuffer.attachRenderbuffer(fuhgl::Framebuffer::Attachment::Depth, depth);
        return framebuffer.isComplete();
    }
};

/// List whose items can be dragged out: a left press arms the drag, moving
/// past a small threshold starts it and the release reports the drop point.
/// The UI root keeps the mouse captured on the list for the whole gesture.
class DragListBox : public ui::ListBox {
public:
    std::function<bool(int)> canDrag;
    std::function<void(int, float, float)> dragMoved;
    std::function<void(int, float, float)> dropped;
    std::function<void()> cancelled;
    bool dragging() const { return active_; }
    bool onEvent(const ui::Event& e) override {
        if (e.type == ui::EventType::MouseButton && e.button == ui::MouseButton::Left) {
            if (e.down) {
                const bool handled = ListBox::onEvent(e);
                item_ = containsAbs(e.x, e.y) ? selected.get() : -1;
                if (item_ >= 0 && canDrag && !canDrag(item_)) item_ = -1;
                startX_ = e.x; startY_ = e.y; active_ = false;
                return handled;
            }
            const bool wasActive = active_;
            active_ = false;
            const int item = item_; item_ = -1;
            if (wasActive) { if (dropped) dropped(item, e.x, e.y); return true; }
            return ListBox::onEvent(e);
        }
        if (e.type == ui::EventType::MouseMove && item_ >= 0 && pressed) {
            if (!active_ && std::hypot(e.x - startX_, e.y - startY_) > 6.f) active_ = true;
            if (active_) { if (dragMoved) dragMoved(item_, e.x, e.y); return true; }
        }
        if (e.type == ui::EventType::Key && e.keyDown && e.key == ui::KeyEscape && active_) {
            active_ = false; item_ = -1; if (cancelled) cancelled(); return true;
        }
        return ListBox::onEvent(e);
    }
private:
    int item_ = -1;
    bool active_ = false;
    float startX_ = 0.f, startY_ = 0.f;
};

/// Slider for document edits: `value` follows the mouse for a live preview, `committed`
/// fires once on release (or per key press). The wheel is left to the scroll area.
class CommitSlider : public ui::Slider {
public:
    std::function<void()> committed;
    bool onEvent(const ui::Event& e) override {
        if (e.type == ui::EventType::Wheel) return false;
        const bool wasPressed = pressed;
        const float before = value.get();
        const bool handled = Slider::onEvent(e);
        const bool released = wasPressed && !pressed;
        const bool typed = e.type == ui::EventType::Key && value.get() != before;
        if ((released || typed) && committed) committed();
        return handled;
    }
};

/// Scrolls every scroll area around `widget` (a tool box page) so it is on screen, as a user would.
void revealWidget(ui::UiRoot& uiRoot, ui::Widget& widget) {
    uiRoot.layout();
    for (auto* up = widget.parent; up; up = up->parent)
        if (auto* area = dynamic_cast<ui::ScrollArea*>(up)) { area->scrollTo(widget); uiRoot.layout(); }
}

/// Presses the visible, enabled button or checkbox with this caption through the UI dispatch.
bool clickCaption(ui::UiRoot& uiRoot, editor_window::Input& input, const std::string& caption) {
    uiRoot.layout();
    ui::Widget* found = nullptr;
    std::function<void(ui::Widget&, bool)> visit = [&](ui::Widget& widget, bool shown) {
        shown = shown && widget.visible;
        if (auto* b = dynamic_cast<ui::Button*>(&widget); b && shown && b->enabled && b->text.get() == caption) found = b;
        if (auto* c = dynamic_cast<ui::Checkbox*>(&widget); c && shown && c->enabled && c->label == caption) found = c;
        if (auto* c = dynamic_cast<ui::Container*>(&widget))
            for (auto& child : c->children) visit(*child, shown);
    };
    visit(uiRoot.root, true);
    if (!found) { std::cerr << "--click: no enabled button or checkbox \"" << caption << "\"\n"; return false; }
    revealWidget(uiRoot, *found);
    input.moveLogical(found->abs.x + found->abs.w*0.5f, found->abs.y + found->abs.h*0.5f);
    input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
    const bool hit = uiRoot.captured() == found;
    input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
    return hit;
}

class Shell {
public:
    explicit Shell(ed::Session& session) : session_(session) {}
    ~Shell() {
        // Session outlives the window: detach this context-owned sink first.
        session_.effectPreview().stop();
        session_.effectPreview().setSink(nullptr);
        session_.play().stop();
        session_.play().setEffectSink(nullptr);
        scenePool_.clear();
        scenePool_.setSink(nullptr);
        effectParticles_.clear(); // release idle and active storage before context teardown
        effectMeshes_.clear();
    }
    ui::UiRoot uiRoot;
    ui::Panel *questRun_ = nullptr, *treePanel_ = nullptr, *assetsPanel_ = nullptr, *viewPanel_ = nullptr, *consolePanel_ = nullptr;
    bool init() {
        if (!uiRoot.create() || !viewport_.create(viewWidth, viewHeight) || !renderer_.create() ||
            !session_.play().setEffectSink(&effectShake_) ||
            !session_.effectPreview().setSink(&effectShake_)) return false;
        effectShake_.setNext(&effectParticles_);
        effectShake_.setReaction(&cameraReaction_);
        effectShake_.setViewer([this] {
            auto& play = session_.play(); // the stage of a recipe is always near
            return !play.running() ? math::Vec3{0,1.f,0} : strategic() ? strategy_.focus() : play.playerFeet();
        });
        previewCamera_.syncHome({{0.f,1.f,0.f},{3.f,2.4f,4.f},0.05f,100.f});
        fuhgl::render::shapes::box(proxy_, {0.6f,0.6f,0.6f}, {0.22f,0.65f,0.79f});
        fuhgl::render::shapes::box(triggerBar_, {0.5f,0.5f,0.5f}, {0.25f,0.95f,0.35f});
        fuhgl::render::shapes::box(fixedJointMesh_, {0.5f,0.5f,0.5f}, {1.f,0.72f,0.16f});
        fuhgl::render::shapes::box(hingeJointMesh_, {0.5f,0.5f,0.5f}, {0.79f,0.35f,1.f});
        fuhgl::render::shapes::box(motorJointMesh_, {0.5f,0.5f,0.5f}, {0.24f,0.9f,0.48f});
        fuhgl::render::shapes::box(sliderJointMesh_, {0.5f,0.5f,0.5f}, {0.20f,0.56f,1.f});
        fuhgl::render::shapes::box(springJointMesh_, {0.5f,0.5f,0.5f}, {0.20f,0.92f,0.92f});
        fuhgl::render::shapes::box(ballJointMesh_, {0.5f,0.5f,0.5f}, {1.f,0.42f,0.65f});
        fuhgame::physics::BodySettings ballMarker;
        ballMarker.shape = fuhgame::physics::BodyShape::Ball;
        ballPivotMesh_.setMeshData(fuhgame::runtime::PlayObjects::bodyMesh(ballMarker, {1.f,0.42f,0.65f}));
        fuhgl::render::shapes::box(triggerSpent_, {0.5f,0.5f,0.5f}, {0.55f,0.58f,0.6f});
        const auto& character = session_.play().characterSettings();
        player_.setMeshData(fuhgame::runtime::PlayObjects::characterMesh(character, false));
        playerCapsule_.setMeshData(fuhgame::runtime::PlayObjects::characterMesh(character, true));
        fuhgl::render::shapes::box(triggerOccupied_, {0.5f,0.5f,0.5f}, {1.f,0.68f,0.18f});
        fuhgl::render::shapes::box(spawnMarker_, {0.25f,0.45f,0.25f}, {0.75f,0.2f,0.95f});
        fuhgl::render::shapes::box(selected_, {0.6f,0.6f,0.6f}, {0.98f,0.67f,0.23f});
        fuhgl::render::shapes::box(floor_, {7.f,0.06f,7.f}, {0.21f,0.25f,0.30f});
        fuhgl::render::shapes::box(grid_, {7.f,0.012f,0.014f}, {0.34f,0.38f,0.43f});
        renderer_.setClearColor({0.09f,0.12f,0.17f});
        uiRoot.theme = editor_style::theme();
        uiRoot.root.padding = 0;
        uiRoot.root.background = editor_style::canvas;

        // Header: name, project state and the always-needed actions.
        title_ = &addLabel(uiRoot.root, {16,8,300,26}, "FuhGame Editor", 2.f);
        header_ = &addLabel(uiRoot.root, {16,38,440,20}, "", 1.f);
        header_->color = editor_style::mutedText;
        play_ = &button(uiRoot.root, {466,14,96,34}, "Spielen", [this]{ command(session_.play().running() ? "game_stop" : "game_play"); });
        play_->tooltip = "Probiere dein Level aus. Laufen: WASD oder Pfeile, Springen: Leertaste, Tür: E";
        pause_ = &button(uiRoot.root, {568,14,90,34}, "Pause", [this]{
            command(session_.play().paused() ? "game_pause {\"paused\":false}" : "game_pause {\"paused\":true}"); });
        pause_->tooltip = "Hält das Spiel an oder lässt es weiterlaufen";
        undo_ = &button(uiRoot.root, {664,14,118,34}, "Rückgängig", [this]{ command("command_undo"); });
        undo_->tooltip = "Macht den letzten Schritt rückgängig (Strg+Z)";
        redo_ = &button(uiRoot.root, {788,14,124,34}, "Wiederholen", [this]{ command("command_redo"); });
        redo_->tooltip = "Holt den rückgängig gemachten Schritt zurück (Strg+Y)";
        auto& save = button(uiRoot.root, {918,14,104,34}, "Speichern", [this]{ command("project_save"); });
        save.tooltip = "Speichert das Level in den Projektordner (Strg+S)"; save_ = &save;
        auto& share = button(uiRoot.root, {1028,14,118,34}, "Weitergeben", [this]{ exportGame(); });
        share.tooltip = "Macht aus deinem Spiel einen Ordner, den andere ohne Editor spielen können"; share_ = &share;
        auto& help = button(uiRoot.root, {1152,14,80,34}, "Hilfe", [this]{ setHelp(!help_->visible); });
        help.tooltip = "Zeigt eine kurze Anleitung"; helpBtn_ = &help;

        // Left: what is in the level, and the building blocks to add.
        auto& tree = panel({12,68,250,262},"SZENE"); treePanel_ = &tree;
        addLabel(tree,{0,0,234,18},"Klicke ein Objekt an:",1.f);
        sceneList_ = &tree.add<ui::ListBox>();
        sceneList_->rect = {0,22,234,204}; sceneList_->itemHeight = 24; sceneList_->fontScale = 1.f;
        sceneList_->tooltip = "Alle Objekte im Level. Ein Klick wählt es aus; rechts im Reiter \"Objekt\" kannst du es ändern.";
        sceneList_->selected.onChanged().connect([this] {
            if (refreshing_) return;
            const int index = sceneList_->selected.get();
            if (index >= 0 && static_cast<std::size_t>(index) < session_.placements().size()) {
                auto args = objectJson(); args.obj["id"] = stringJson(session_.placements()[index].id);
                invoke("level_select", args);
                if (tab_ != 5) showTab(0); // Keep the physics inspector while comparing objects.
            }
        });
        auto& assets = panel({12,338,250,272},"BAUSTEINE"); assetsPanel_ = &assets;
        addLabel(assets,{0,0,234,18},"In die 3D-Ansicht ziehen:",1.f);
        assets_ = &assets.add<DragListBox>(); assets_->rect = {0,22,234,214}; assets_->itemHeight = 24; assets_->fontScale = 1.f;
        assets_->tooltip = "Halte einen Baustein mit der Maus fest und lass ihn in der 3D-Ansicht los.";
        assets_->canDrag = [this](int item) { return item < int(assetIds_.size()) && !assetIds_[item].empty(); };
        assets_->dragMoved = [this](int item, float x, float y) {
            dragPoint_ = pick(x, y);
            say(dragPoint_ ? "Loslassen setzt \"" + assetIds_[item] + "\" bei " + pointText(*dragPoint_) + "."
                                              : "Ziehe \"" + assetIds_[item] + "\" auf den Boden in der 3D-Ansicht.");
        };
        assets_->dropped = [this](int item, float x, float y) {
            dragPoint_.reset();
            const auto point = pick(x, y);
            if (!point) { say("Nicht gesetzt: Lass den Baustein über dem Boden in der 3D-Ansicht los."); return; }
            // Centimetre grid keeps the level file readable; y follows the ground again.
            auto at = *point;
            at.x = std::round(at.x*100.f)/100.f; at.z = std::round(at.z*100.f)/100.f;
            at.y = shownWorld_ ? std::round(shownWorld_->heightAt(at.x, at.z)*100.f)/100.f : 0.f;
            const auto* p = &at;
            auto args = objectJson(); args.obj["prefabAsset"] = stringJson(assetIds_[item]);
            Json translation; translation.type = Json::Type::Array;
            for (float v : {p->x, p->y, p->z}) { Json n; n.type = Json::Type::Number; n.number = std::round(double(v)*100.0)/100.0; translation.arr.push_back(n); }
            args.obj["translation"] = std::move(translation);
            invoke("level_place", args);
            showTab(0);
        };
        assets_->cancelled = [this] { dragPoint_.reset(); say("Ziehen abgebrochen."); };

        // Middle: the 3D view (a click on a dungeon room selects it).
        auto& view = panel({270,68,548,542},"3D-ANSICHT"); viewPanel_ = &view;
        static_cast<editor_style::Panel&>(view).accentTitle = true;
        auto& image = view.add<editor_camera::ViewportImage>(); view_ = &image;
        image.clicked = [this](float x, float y) { viewportClicked(x, y); }; image.rect = {0,0,viewWidth,viewHeight};
        image.tex = &viewport_.color; image.uv = {0,1,1,-1};
        image.tooltip = "Klick: wählen. Ziehen: Ansicht drehen. Umschalt+ziehen: Ansicht schieben. Rad: Zoom.";
        image.orbit = [this](float dx, float dy) {
            if (strategic()) { strategy_.rotate(-dx * 0.005f); strategy_.tilt(dy * 0.005f); return; }
            activeViewCamera().orbit(dx, dy, view_->abs.h);
        };
        image.pan = [this](float dx, float dy) {
            if (strategic()) {
                const float metres = strategy_.distance() / std::max(1.f, view_->abs.h);
                strategy_.pan(-dx * metres, dy * metres);
                return;
            }
            const auto [pixelWidth, pixelHeight] = viewportPixels();
            activeViewCamera().pan(dx, dy, view_->abs.h, float(pixelWidth)/pixelHeight);
        };
        image.zoom = [this](float steps) {
            if (strategic()) strategy_.zoom(steps);
            else activeViewCamera().zoom(steps);
        };
        image.focusable = true; // Escape can cancel a captured transform.
        image.beginTool = [this](float x,float y) { return beginGizmo({x,y}); };
        image.moveTool = [this](float x,float y) { moveGizmo({x,y}); };
        image.endTool = [this] { finishGizmo(); };
        image.cancelTool = [this] { cancelGizmo(); };
        image.overlay = [this](ui::Batch2D& batch) {
            if (!stageOpen() && physicsDebugTab_->visible) renderPhysicsDebug(batch);
            if (showGizmos()) gizmo::render(batch,gizmoLayout(),jointPivotDrag_.active()?jointPivotDrag_.activeAxis:gizmoDrag_.active()?gizmoDrag_.activeAxis:-1);
        };

        // View-only controls sit in the viewport title bar, not on the 3D
        // image. Therefore they never block scene selection or picking.
        zoomOut_ = &button(uiRoot.root, {}, "-", [this] { activeViewCamera().zoom(-1.f); });
        zoomOut_->tooltip = "Weiter weg schauen (Mausrad nach unten)";
        zoomIn_ = &button(uiRoot.root, {}, "+", [this] { activeViewCamera().zoom(1.f); });
        zoomIn_->tooltip = "Näher heran schauen (Mausrad nach oben)";
        focusView_ = &button(uiRoot.root, {}, "Objekt zeigen", [this] { focusSelected(); });
        focusView_->tooltip = "Die Kamera zum gewählten Objekt bewegen";
        resetView_ = &button(uiRoot.root, {}, "Übersicht", [this] { activeViewCamera().reset(); });
        resetView_->tooltip = "Die ganze Welt wieder von der Startposition aus sehen";
        const char* modeNames[] = {"Wählen","Schieben","Drehen","Größe"};
        const char* modeTips[] = {"Klicke ein Objekt an. Ziehen dreht die Ansicht.",
            "Ziehe einen farbigen Griff, um das Objekt zu verschieben",
            "Ziehe einen farbigen Ring, um das Objekt zu drehen",
            "Ziehe X/Y/Z für eine Richtung, Alle für gleichmäßige Größe"};
        for (int i=0;i<4;++i) {
            auto& control=button(uiRoot.root,{},modeNames[i],[this,i]{ setGizmoMode(gizmo::Mode(i)); });
            toolButtons_[i]=&control; control.tooltip=modeTips[i];
            static_cast<editor_style::Button&>(control).role=editor_style::ButtonRole::Tab;
        }
        snapTool_=&button(uiRoot.root,{},"Raster",[this]{ snapGizmo_=!snapGizmo_;updateTools(); });
        snapTool_->tooltip="Raster: 25 cm beim Schieben, 15 Grad beim Drehen, 10 % bei Größe";
        static_cast<editor_style::Button*>(snapTool_)->role=editor_style::ButtonRole::Tab;

        // Right: a tool box (like QToolBox) of focused pages instead of one crowded panel;
        // every page header shows its full title.
        const char* tabNames[tabCount] = {"Objekt", "Welt", "Räume", "Dinge", "Spiel", "Physik", "Orte", "Effekte", "Meshes", "Klänge", "Quests", "Szenen"};
        toolBox_ = &uiRoot.root.add<editor_style::ToolBox>();
        const char* tabTips[tabCount] = {"Das ausgewählte Objekt verschieben, drehen, kopieren oder löschen",
                                  "Einen Dungeon erzeugen und einstellen", "Einzelne Räume ändern und festlegen, was darin erscheint",
                                  "Möbel, Türen, Werkzeug, Kisten und Lampen aus Mittelalter, Antike und Moderne",
                                  "Bälle und Kisten, die fallen und rollen, und Auslöser, die etwas melden",
                                  "Gewicht, Abprallen und Reibung des gewählten Körpers ändern",
                                  "Echte Orte aus der Landkarte holen: Ort suchen, Bereich auf der Karte wählen, importieren",
                                   "Vorhandene Effekte öffnen und ihre Partikel oder Lichter bearbeiten",
                                   "Alle 3D-Modelle des Spiels ansehen, verändern oder eigene importieren",
                                   "Klänge und Musik des Spiels anhören, einstellen, erzeugen oder importieren",
                                   "Quest-Graphen öffnen, Knoten und Verbindungen bearbeiten",
                                   "Zwischenszenen auf einer Zeitachse bauen: Kamera, Figuren, Licht, Bilder, Töne, Texte"};
        for (int i = 0; i < tabCount; ++i) {
            auto& header = button(*toolBox_, {0, 0, 282, 26}, tabNames[i], [this, i]{ showTab(i); });
            header.tooltip = tabTips[i];
            toolBox_->addPage(static_cast<editor_style::Button&>(header));
        }
        buildPage_ = 0; buildObjectTab(); buildNativeTab();
        buildPage_ = 1; buildGenerator();
        buildPage_ = 6; buildGeoTab();
        buildPage_ = 2; buildRoomsTab();
        buildPage_ = 3; buildThingsTab();
        buildPage_ = 4; buildGameTab(); buildJointTab(); buildJointGeometryTab(); buildServoTab(); buildBreakTab();
        buildPage_ = 5; buildPhysicsTab(); buildColliderTab(); buildMaterialTab(); buildPhysicsDebugTab(); buildPhysicsCheckTab();
        buildPage_ = 4; buildLogicTab();
        buildPage_ = 7; buildEffectTab(); buildEffectCreateTab(); buildEffectStructureTab(); buildEffectTimelineTab(); buildEffectCurveTab(); buildEffectBurstTab(); buildEffectRibbonTab(); buildEffectReferenceTab();
        buildPage_ = 8; buildMeshTab(); buildMeshMarksTab();
        buildPage_ = 9; buildSoundTab();
        buildPage_ = 10; buildQuestTab(); buildQuestGraph(); buildQuestOverview(); buildConditionTab(); buildPredicateTab(); buildFactTab();
        buildPage_ = 11; buildSceneTab();
        showTab(0);

        // Bottom: plain-language messages; commands for advanced users.
        auto& console = panel({12,618,1096,92},"MELDUNGEN"); consolePanel_ = &console;
        consoleOutput_ = &console.add<ui::TextArea>();
        consoleOutput_->rect = {0,0,640,51}; consoleOutput_->readOnly = true;
        consoleOutput_->fontScale = 1.f; // keep several readable lines in the compact console

        consoleInput_ = &console.add<ui::LineEdit>(); consoleInput_->rect = {650,0,330,26}; consoleInput_->fontScale = 1.1f;
        consoleInput_->placeholder = "Befehl, z. B. level_list"; consoleInput_->maxLength = 4096;
        consoleInput_->tooltip = "Für Fortgeschrittene: dieselben Befehle wie im MCP-Modus (Name, dann JSON)";
        consoleExecute_ = &button(console,{986,0,94,26},"Ausführen",[this]{ executeInput(); });
        consoleExecute_->fontScale = 1.f;
        consoleInput_->committed.connect([this]{ executeInput(); });
        consoleHint_ = &addLabel(console,{650,32,430,18},"Profi-Befehle: siehe Doku \"Befehle\"",1.f);

        buildHelp();
        // Tall scene/asset lists fill their panels. Inspector/control layouts
        // grow in both directions but cap vertical expansion to stay compact.
        for (auto* p : {treePanel_, assetsPanel_}) editor_style::adaptPanel(*p, uiRoot, 1.3f, true);
        editor_style::adaptPanel(*objectTab_, uiRoot, 1.3f, true);
        editor_style::adaptPanel(*nativeTab_, uiRoot);
        for (auto* p : {generator_, geoTab_, roomsTab_, thingsTab_, gameTab_, jointTab_, jointGeometryTab_, servoTab_, breakTab_, physicsTab_, colliderTab_, materialTab_, physicsDebugTab_, physicsCheckTab_, logicTab_, effectTab_, effectCreateTab_, effectStructureTab_, effectTimelineTab_, effectCurveTab_, effectBurstTab_, effectRibbonTab_, effectReferenceTab_, meshTab_, meshMarksTab_, soundTab_, questTab_, overviewTab_, conditionTab_, predicateTab_, factTab_, sceneTab_, help_, consolePanel_})
            editor_style::adaptPanel(*p, uiRoot);
        refresh();
        say("Willkommen! Ziehe einen Baustein in die 3D-Ansicht oder baue im Reiter \"Welt\" einen Dungeon.\n"
                               "Eine Anleitung gibt es oben rechts unter \"Hilfe\".");
        return true;
    }
    bool command(const std::string& line) {
        if (gizmoDrag_.active() || jointPivotDrag_.active()) view_->cancelGesture();
        Json result; std::string error;
        const bool ok = session_.console(line, result, error);
        report(line, ok, result, error);
        refresh();
        return ok;
    }
    /// Upload the generated geo world (terrain, roads, buildings) whenever the
    /// session's world changes; the session caches it across placement edits.
    void updateWorld() {
        auto world = session_.world();
        auto dungeon = session_.dungeon();
        if (world == shownWorld_ && dungeon == shownDungeon_) return;
        shownWorld_ = world; shownDungeon_ = dungeon; worldMeshes_.clear(); worldModels_.clear(); propMeshes_.clear(); worldExtent_ = 0.f;
        if (dungeon) {
            // Architecture in world space, then every baked prop at its pose.
            for (const auto* part : {&dungeon->level.floors, &dungeon->level.walls, &dungeon->level.trim, &dungeon->level.decor}) {
                if (part->vertices.empty()) continue;
                worldMeshes_.emplace_back(); worldMeshes_.back().setMeshData(*part); worldModels_.push_back(math::Mat4{});
            }
            for (const auto& prop : dungeon->props) {
                propMeshes_.push_back(prop.mesh.vertices.empty() ? -1 : int(worldMeshes_.size()));
                if (prop.mesh.vertices.empty()) continue;
                worldMeshes_.emplace_back(); worldMeshes_.back().setMeshData(prop.mesh);
                worldModels_.push_back(math::translate(prop.position) * math::rotateY(prop.yaw));
            }
            const auto& b = dungeon->level.bounds;
            worldExtent_ = std::max(b.maximum.x - b.minimum.x, b.maximum.z - b.minimum.z);
            return;
        }
        if (!world) return;
        namespace stream = fuhglgraphics::world;
        stream::StreamParams params;
        params.chunksPerSide = 4; params.terrainLods = params.objectLods = 1; params.streamCities = true;
        // Planted landscapes have thousands of trees; at full detail they need gigabytes. For the
        // overview here every plant type is reduced once; Player and placements are not affected.
        std::unique_ptr<fuhglgraphics::procedural::GeneratedWorld> sparse;
        if (world->trees.size() + world->bushes.size() > 2000) {
            sparse = std::make_unique<fuhglgraphics::procedural::GeneratedWorld>(*world);
            for (auto& plant : sparse->vegetationPrototypes) {
                // Loose leaves cannot be collapsed one by one: merge what shares a grid cell, coarser until it is light.
                math::Vec3 low{1e9f,1e9f,1e9f}, high{-1e9f,-1e9f,-1e9f};
                for (std::size_t i = 0; i + fuhgl::render::MeshData::kFloatsPerVertex <= plant.vertices.size(); i += fuhgl::render::MeshData::kFloatsPerVertex) {
                    const float* v = &plant.vertices[i];
                    low = {std::min(low.x,v[0]), std::min(low.y,v[1]), std::min(low.z,v[2])};
                    high = {std::max(high.x,v[0]), std::max(high.y,v[1]), std::max(high.z,v[2])};
                }
                const float size = std::max({high.x-low.x, high.y-low.y, high.z-low.z});
                for (float cells = 8.f; cells >= 3.f && size > 0.f && fuhgl::render::triangleCount(plant) > 200; cells -= 1.f) {
                    auto light = fuhgl::render::clusterSimplify(plant, size/cells);
                    if (light.indices.empty()) break;
                    if (cells > 3.f && fuhgl::render::triangleCount(light) > 200) continue;
                    plant = std::move(light);
                }
            }
        }
        const auto& shown = sparse ? *sparse : *world;
        const auto cities = stream::prepareCityChunks(shown, params);
        for (int z = 0; z < params.chunksPerSide; ++z)
            for (int x = 0; x < params.chunksPerSide; ++x)
                for (const auto& entry : stream::buildChunk(shown, params, {x, z}, &cities).meshes) {
                    if (entry.lods.empty() || entry.lods.front().vertices.empty()) continue;
                    worldMeshes_.emplace_back();
                    worldMeshes_.back().setMeshData(entry.lods.front());
                    worldModels_.push_back(math::Mat4{});
                }
        worldExtent_ = std::max(world->sizeX, world->sizeZ);
    }
    /// WASD / arrows / space move the player while a play run is active and
    /// no text field has focus (unhandled UI key events only).
    void onUnhandled(const ui::Event& event) {
        if (event.type != ui::EventType::Key) return;
        const int key = event.key >= 'A' && event.key <= 'Z' ? event.key - 'A' + 'a' : event.key;
        const int index = key == 'w' || key == ui::KeyUp ? 0 : key == 's' || key == ui::KeyDown ? 1 :
                          key == 'a' || key == ui::KeyLeft ? 2 : key == 'd' || key == ui::KeyRight ? 3 : -1;
        if (index >= 0) keys_[index] = event.keyDown;
        if (key == ' ' && event.keyDown) jump_ = true;
        if (key == 'e' && event.keyDown) interact_ = true;
        if (key >= '1' && key <= '9' && event.keyDown && session_.play().running()) itemKey_ = key - '0'; // use an item
        if (key == 'r' && event.keyDown && session_.play().running() &&
            session_.play().outcome() != fuhgame::runtime::GameOutcome::Playing) command("game_restart");
        if (key == 'c' && event.keyDown && session_.play().running()) {
            cameraMode_ = (cameraMode_ + 1) % (strategyStarted_ ? 4 : 3);
            updateCameraControls();
            const char* names[4] = {"von hinten", "von oben", "aus den Augen", "über dem Spielfeld"};
            say(std::string("Kamera: ") + names[cameraMode_] + ". Nochmal C schaltet weiter.");
        }
        if (!event.keyDown) return;
        const bool ctrl = (event.modifiers & ui::ModCtrl) != 0;
        if (!ctrl && key >= 'a' && key <= 'z' && session_.play().running()) { // like the Player: every letter key
            std::string ignored; // no native module: nobody takes it
            session_.play().moduleCommand(std::string("key.") + char(key), ignored);
        }
        if (ctrl && key == 'z' && session_.canUndo()) command("command_undo");
        else if (ctrl && key == 'y' && session_.canRedo()) command("command_redo");
        else if (ctrl && key == 's') command("project_save");
        else if (key == ui::KeyDelete && !session_.play().running()) selectionCommand("level_delete");
        else if (key == ui::KeyEscape) setHelp(false);
    }
    /// Reflow the work areas and toolbars in logical units. Child widgets and
    /// row/font metrics are adjusted by the panel layout strategy, including
    /// the pre-input UiRoot layout pass during native window resizes.
    void relayout() {
        const editor_window::ShellLayout layout(uiRoot);
        treePanel_->rect = layout.scene();
        assetsPanel_->rect = layout.assets();
        questRun_->rect = {layout.scene().x, layout.scene().y, layout.scene().w, layout.assets().bottom() - layout.scene().y};
        viewPanel_->rect = help_->rect = layout.view();
        consolePanel_->rect = layout.console();
        const auto viewportContent = viewPanel_->contentArea(viewPanel_->rect);
        // A cutscene needs its time axis: the picture above it is then as wide as in the game.
        const float axis = scenes_.visible() ? std::clamp(viewportContent.h - viewportContent.w * 9.f / 16.f, 200.f, viewportContent.h * .5f) : 0.f;
        view_->rect = {0, 0, viewportContent.w, viewportContent.h - axis};
        timeline_->rect = {0, viewportContent.h - axis, viewportContent.w, axis};
        questPanel_.view().rect = {0, 0, viewportContent.w, viewportContent.h};
        overview_->rect = questPanel_.view().rect;
        const auto viewportPanel = layout.view();
        float toolX=viewportContent.x+6.f;
        const float toolWidths[]={76.f,90.f,74.f,68.f,79.f};
        int toolIndex=0;
        for(auto* control : {toolButtons_[0],toolButtons_[1],toolButtons_[2],toolButtons_[3],snapTool_}) {
            const float controlWidth=toolWidths[toolIndex++];
            control->rect={toolX,viewportContent.y+6.f,controlWidth,25.f};
            control->fontScale=editor_style::typography(1.f,uiRoot.scale);
            toolX+=controlWidth+4.f;
        }
        float cameraRight = viewportPanel.right()-5.f;
        const float cameraWidths[] = {105.f, 138.f, 28.f, 28.f};
        int cameraIndex = 0;
        for (auto* control : {resetView_, focusView_, zoomIn_, zoomOut_}) {
            const float controlWidth = cameraWidths[cameraIndex++];
            control->rect = {cameraRight-controlWidth, viewportPanel.y+3.f, controlWidth, 20.f};
            control->fontScale = editor_style::typography(1.f, uiRoot.scale);
            cameraRight -= controlWidth+4.f;
        }
        const auto inspector = layout.inspector();
        toolBox_->rect = {inspector.x, 68.f, inspector.w, inspector.bottom() - 68.f};
        toolBox_->headerHeight = std::round(26.f * std::min(std::max(1.f, uiRoot.scale), 1.15f));
        // Pages scroll below their reference height rather than squeezing rows together.
        toolBox_->minPageHeight = 460.f;
        uiRoot.layout();
        for (auto* panel : {treePanel_, assetsPanel_, questRun_, viewPanel_, consolePanel_, objectTab_, nativeTab_, generator_, roomsTab_, thingsTab_, gameTab_, jointTab_, jointGeometryTab_, servoTab_, breakTab_, physicsTab_, colliderTab_, materialTab_, physicsDebugTab_, physicsCheckTab_, logicTab_, effectTab_, effectCreateTab_, effectStructureTab_, effectTimelineTab_, effectCurveTab_, effectBurstTab_, effectRibbonTab_, effectReferenceTab_, meshTab_, meshMarksTab_, questTab_, overviewTab_, conditionTab_, predicateTab_, factTab_, sceneTab_, help_})
            panel->fontScale = editor_style::typography(1.25f, uiRoot.scale, panel->rect.w / 282.f, 1.f);
        uiRoot.theme.fontScale = editor_style::typography(1.25f, uiRoot.scale);

        for (std::size_t i = 0; i < toolBox_->count(); ++i)
            toolBox_->header(i).fontScale = editor_style::typography(1.15f, uiRoot.scale, inspector.w / 282.f, 1.f);
        // Distribute additional header width to the action buttons, with a
        // cap so very wide screens do not become six enormous buttons.
        const float actionScale = 1.f + std::min(480.f, layout.extraWidth) / 2400.f;
        const float actionWidth = 766.f * actionScale;
        const float actionX = uiRoot.logicalWidth() - 12.f - actionWidth;
        float x = actionX;
        const float widths[] = {96, 90, 118, 124, 104, 118, 80};
        int index = 0;
        for (auto* button : {play_, pause_, undo_, redo_, save_, share_, helpBtn_}) {
            const float buttonWidth = widths[index++] * actionScale;
            button->rect = {x, 14, buttonWidth, 32.f};
            button->fontScale = editor_style::typography(1.25f, uiRoot.scale, actionScale, 1.f);
            x += buttonWidth + 6.f*actionScale;
        }
        title_->rect.w = std::max(1.f, actionX - 28.f);
        title_->fontScale = editor_style::typography(2.f, uiRoot.scale);
        header_->rect.w = title_->rect.w;
        header_->fontScale = editor_style::typography(1.f, uiRoot.scale);
    }
    bool frame(const editor_window::Geometry& geometry, const Target* screen, float dt) {
        const int w = geometry.framebufferWidth, h = geometry.framebufferHeight;
        geometry.apply(uiRoot);
        relayout();
        const auto [pixelWidth, pixelHeight] = viewportPixels();
        if (viewport_.framebuffer.width() != pixelWidth || viewport_.framebuffer.height() != pixelHeight) {
            // Allocate only on resize; keep the old target intact on failure.
            Target resized;
            if (!resized.create(pixelWidth, pixelHeight)) {
                std::cerr << "Could not resize the editor 3D framebuffer\n";
                return false;
            }
            viewport_ = std::move(resized); // Image points to the stable color member address.
        }
        updateWorld();
        auto& play = session_.play();
        if (play.running() && !play.paused()) {
            // Camera looks north (-Z): W/S move along Z, A/D along X.
            fuhgame::runtime::PlayInput input;
            input.move = {float(keys_[3]) - float(keys_[2]), float(keys_[1]) - float(keys_[0])};
            if (strategic()) { // the keys move the view, the figure waits
                const float step = strategy_.distance() * 0.8f * dt;
                strategy_.pan(input.move.x * step, -input.move.y * step);
                input.move = {0.f, 0.f};
            }
            input.jump = jump_; jump_ = false;
            input.interact = interact_; interact_ = false;
            std::string error;
            input.itemKey = itemKey_; itemKey_ = 0;
            if (!play.update(dt, input, error)) { say("Das Spiel wurde angehalten: " + error); command("game_stop"); }
            else if (play.levelLoad()) {
                const auto target = play.levelLoad()->level;
                if (!session_.followLevelLoad(error)) say("Levelwechsel ging nicht: " + error);
                else { say("Level " + target + " (Spiel läuft weiter)"); refresh(); }
            }
        }
        updateStrategyView(dt);
        showTriggerMessages();
        if (!play.running()) debugRay_.reset();
        updatePhysicsDebug();
        updateServoStatus();
        updateBreakStatus();
        {
            const auto* doors = play.running() ? play.doors() : nullptr;
            const int door = doors ? doors->nearest(play.playerFeet()) : -1;
            header_->text = headerBase_ + (door < 0 ? "" : doors->open(std::size_t(door)) ? "   E: Tür zu" : "   E: Tür auf");
        }
        auto& preview = session_.effectPreview();
        const bool replaying = preview.seeking(); // a jump in time must not shake
        preview.update(dt);
        cameraReaction_.step(dt, session_.play().running() || (preview.open() && !replaying));
        refreshPreviewControls();
        const bool sceneJumped = scenes_.update(dt);
        if (scenes_.visible()) playSceneEffects(sceneJumped); else if (!sceneEffects_.empty()) { sceneEffects_.clear(); scenePool_.clear(); }
        viewPanel_->title = scenes_.visible() ? "ZWISCHENSZENE" : questPanel_.visible() ? "QUEST-GRAPH" : overview_->visible ? "QUESTS IM ÜBERBLICK" : preview.open() ? "EFFEKT-VORSCHAU" : meshStageOpen() ? "MESH-VORSCHAU" : "3D-ANSICHT";
        viewport_.framebuffer.bind();
        if (preview.open()) renderEffectStage(pixelWidth, pixelHeight);
        else if (meshStageOpen()) { effectMeshes_.clear(); renderMeshStage(pixelWidth, pixelHeight, dt); }
        else renderLevelView(pixelWidth, pixelHeight, dt);
        if (screen) screen->framebuffer.bind(); else fuhgl::Framebuffer::unbind();
        gl::viewport(0,0,w,h); gl::clearColor(0.075f,0.09f,0.12f,1);
        gl::clear(gl::ClearBit::Color | gl::ClearBit::Depth);
        uiRoot.update(dt); uiRoot.render();
        return true;
    }
    void renderLevelView(int pixelWidth, int pixelHeight, float dt) {
        auto& play = session_.play();
        std::vector<fuhgl::render::DrawItem> draws;
        if (shownWorld_ || shownDungeon_) {
            const std::size_t first = draws.size();
            for (std::size_t i = 0; i < worldMeshes_.size(); ++i) draws.push_back({&worldMeshes_[i],nullptr,worldModels_[i]});
            // Doors of the running game: open ones are slid into the wall.
            if (const auto* doors = play.running() ? play.doors() : nullptr)
                for (std::size_t d = 0; d < doors->count(); ++d)
                    if (doors->prop(d) < propMeshes_.size() && propMeshes_[doors->prop(d)] >= 0)
                        draws[first + std::size_t(propMeshes_[doors->prop(d)])].model = doors->model(d);
        } else {
            draws.push_back({&floor_,nullptr,math::translate({0,-0.13f,0}) * (scenes_.visible() ? math::scale(math::Vec3{8.f,1.f,8.f}) : math::Mat4{})}); // a scene looks farther
            for (int i = -7; i <= 7 && !throughScene(); ++i) {
                draws.push_back({&grid_,nullptr,math::translate({0,-0.05f,float(i)})});
                draws.push_back({&grid_,nullptr,math::translate({float(i),-0.05f,0}) *
                    math::rotateY(math::radians(90.f))});
            }
        }
        if (play.running() && cameraMode_ != 2 && cameraMode_ != 3) { // not from far above, not from inside the figure
            const auto& c = play.characterSettings();
            const bool native = play.objects() && play.objects()->bodies().usingBullet();
            draws.push_back({native ? &playerCapsule_ : &player_,nullptr,
                math::translate(play.playerFeet() + math::Vec3{0,c.height*0.5f,0})});
        }
        updatePeriodMeshes();
        std::set<std::string> withProps;
        const auto* playLogic = play.running() ? play.logic() : nullptr; // rules may hide things while playing
        for (std::size_t i = 0; i < session_.periodProps().size() && i < periodMeshes_.size(); ++i) {
            const auto& prop = session_.periodProps()[i];
            withProps.insert(prop.placement);
            if (playLogic && playLogic->hidden(prop.placement)) continue;
            const auto first=draws.size();
            const auto* mesh = &periodMeshes_[i];
            if (prop.animated && play.running()) { // clips run while playing, the editor shows their first frame
                auto& frames = animatedMeshes_[prop.animated];
                if (frames.empty()) for (const auto& frame : prop.animated->frames) { frames.emplace_back(); frames.back().setMeshData(frame); }
                mesh = &frames[fuhgame::project::animationFrame(frames.size(), prop.animated->seconds, double(play.ticks())/60.0)];
            }
            draws.push_back({mesh,nullptr,prop.model});
            if (prop.placement == session_.selection() && !throughScene()) { // orange plate under the selected thing
                const auto& b = prop.bounds;
                draws.push_back({&selected_,nullptr,math::translate({(b.minimum.x+b.maximum.x)*0.5f, b.minimum.y+0.02f,
                    (b.minimum.z+b.maximum.z)*0.5f}) * math::scale(math::Vec3{std::max(0.2f,(b.maximum.x-b.minimum.x)*0.5f+0.15f)/0.6f,
                    0.02f/0.6f, std::max(0.2f,(b.maximum.z-b.minimum.z)*0.5f+0.15f)/0.6f})});
            }
            if(auto delta=previewDelta(prop.placement))
                for(std::size_t draw=first;draw<draws.size();++draw) draws[draw].model=*delta*draws[draw].model;
        }
        addModuleModels(draws, withProps);
        addGameObjects(draws, withProps);
        for (const auto& placement : session_.placements()) {
            const auto* anchor = session_.anchor(placement.id);
            if (!anchor || withProps.count(placement.id) || (playLogic && playLogic->hidden(placement.id))) continue;
            if (throughScene()) continue; // marks of places without a body
            const auto* mesh = placement.id == session_.selection() ? &selected_ : &proxy_;
            const auto placementModel=gizmoDrag_.active() && gizmoDrag_.placement==placement.id
                ? gizmo::model(gizmoDrag_.preview) : anchor->localMatrix();
            for (const auto& child : anchor->children()) addNodes(*child, placementModel, mesh, draws);
        }
        if (generator_->visible && shownDungeon_ && selectedRoom_ >= 0 && selectedRoom_ < int(shownDungeon_->level.rooms.size())) {
            // Selected room: a thin slab over its floor (selected_ is a 0.6 half-extent box).
            const auto& room = shownDungeon_->level.rooms[std::size_t(selectedRoom_)];
            draws.push_back({&selected_,nullptr,math::translate(room.center + math::Vec3{0,0.06f,0}) *
                math::scale(math::Vec3{room.halfInterior.x/0.6f, 0.05f, room.halfInterior.z/0.6f})});
        }
        if (shownDungeon_) // spawn-rule spawns: violet posts on their sockets
            for (const auto& spawn : shownDungeon_->spawns) {
                const auto& t = spawn.transform.translation;
                draws.push_back({&spawnMarker_,nullptr,math::translate({float(t[0]), float(t[1]) + 0.45f, float(t[2])})});
            }
        if (dragPoint_ && thingList_->dragging() && !thingPreviewKey_.empty()) {
            draws.push_back({&thingPreview_,nullptr,math::translate(*dragPoint_)});
        } else if (dragPoint_ && gameList_->dragging() && gamePreview_ >= 0) {
            const float size = gameSize_->value.get();
            if (gamePreview_ >= 5) {
                fuhgame::project::GameNpc npc;
                npc.behavior = gameKinds_[gamePreview_];
                draws.push_back({&npcMeshFor(npc),nullptr,math::translate(*dragPoint_)});
            } else if (gamePreview_ == 3) {
                const float half = std::max(0.5f, size);
                addZoneEdges({*dragPoint_ - math::Vec3{half,0,half}, *dragPoint_ + math::Vec3{half,2.f,half}}, triggerBar_, draws);
            } else {
                fuhgame::physics::BodySettings s;
                s.shape = gamePreview_ == 0 ? fuhgame::physics::BodyShape::Ball : fuhgame::physics::BodyShape::Box;
                s.halfExtents = {size*0.5f, size*0.5f, size*0.5f};
                s.mass = gamePreview_ == 2 ? 20.f : 1.f;
                draws.push_back({&bodyMeshFor(s, gamePreview_ == 4),nullptr,math::translate(*dragPoint_ + math::Vec3{0, gameDrop_->value.get() + size*0.5f, 0})});
            }
        } else if (dragPoint_) {
            const float s = shownWorld_ ? std::max(1.f, worldExtent_/150.f) : 1.f; // dungeons use room scale
            draws.push_back({&selected_,nullptr,math::translate(*dragPoint_ + math::Vec3{0,0.3f*s,0}) * math::scale(math::Vec3{s,s,s})});
        }
        // A camera move is never an editor command or a runtime transform.
        // Adjust the overview only if the world framing changes, and keep the
        // edit pose alive while the independent play session is running.
        editCamera_.syncHome(overviewCamera());
        auto camera = editCamera_.camera();
        auto target = editCamera_.target();
        if (play.running()) {
            target = play.playerFeet() + math::Vec3{0,1.2f,0};
            camera.position = target + (shownDungeon_ ? math::Vec3{0,9.f,5.5f} : math::Vec3{0,3.5f,7.f});
            if (cameraMode_ == 1) camera.position = target + math::Vec3{0,14.f,8.f};
            if (cameraMode_ == 2) {
                camera.position = play.playerFeet() + math::Vec3{0,1.65f,0};
                target = camera.position + math::Vec3{0,-0.15f,-1.f};
            }
            camera.nearPlane = 0.1f; camera.farPlane = std::max(1000.f, worldExtent_*2.f);
            const auto direction = math::normalize(target - camera.position);
            camera.yaw = std::atan2(direction.x,-direction.z);
            camera.pitch = std::asin(direction.y);
        }
        if (strategic()) target = strategy_.focus();
        fuhgame::runtime::CinematicFrame scene;
        if (scenes_.visible()) {
            scene = sceneFrame();
            addSceneActors(scene, draws);
            if (scene.view) target = scene.view->look;
        }
        updateLights(target, dt);
        if (scenes_.visible()) {
            if (scene.sky && scene.sky->light && !shownDungeon_) { // a hint of the time of day; the real sky is the Player's
                const float day = float(*scene.sky->light);
                renderer_.setAmbient(math::Vec3{0.12f,0.14f,0.22f} + math::Vec3{0.26f,0.24f,0.16f} * day);
                renderer_.lights().front().color = renderer_.lights().front().color * (0.12f + 0.88f * day);
            }
            for (const auto& light : scene.lights) renderer_.addLight(fuhgl::render::Light::point(light.at, light.color, light.intensity, light.range));
            fuhgame::runtime::appendEffectLights(scenePool_, renderer_.lights());
        }
        lastCamera_ = camera;
        camera.fovY = editor_window::fitVerticalFov(camera.fovY, float(pixelWidth) / pixelHeight);
        const fuhgame::runtime::ReactionCamera eye(strategic() ? static_cast<const fuhgl::Camera&>(strategy_) : camera, cameraReaction_, true);
        const fuhgame::runtime::CinematicCamera sceneEye(eye, scene);
        if (scene.view && !scenes_.freeCamera) { renderScene(sceneEye, scene, draws, pixelWidth, pixelHeight); return; }
        effectMeshes_.append(play.running() ? play.effects() : scenes_.visible() ? &scenePool_ : nullptr, draws);
        renderer_.render(eye,draws,pixelWidth,pixelHeight);
        if (scenes_.visible()) effectParticles_.draw(eye, float(pixelWidth) / pixelHeight, &scenePool_);
        if (play.running()) effectParticles_.draw(eye, float(pixelWidth) / pixelHeight, play.effects());
        if (play.running() && play.logic() && (!play.logic()->empty() || !play.nativeHudLines().empty()) && playHud_.create()) {
            auto content = fuhgame::runtime::hudContent(play.logic(), {}, "R: nochmal");
            content.lines.insert(content.lines.end(), play.nativeHudLines().begin(), play.nativeHudLines().end());
            playHud_.draw(content, pixelWidth, pixelHeight, std::max(1.f, float(pixelHeight) / 540.f));
        }
    }
    // ---- Reiter "Szenen": cutscenes on a time axis (CIN-14) ----
    void buildSceneTab() {
        auto& pane = tabPanel("ZWISCHENSZENEN"); sceneTab_ = &pane;
        timeline_ = &viewPanel_->add<editor_scene::Timeline>();
        scenes_.build(pane, *timeline_, {
            [this](const std::string& tool, const Json& args) { return invoke(tool, args); },
            [this](const std::string& tool, const Json& args, Json& result) { std::string error; return session_.call(tool, args, result, error); },
            [this] { return session_.cinematic(); },
            [this] { return std::make_pair(editCamera_.camera().position, editCamera_.target()); },
            [this](const std::string& id, math::Vec3& at, float& yaw) { const auto stage = session_.cinematicStage(); return stage.place(id, at, yaw); },
            [this](const std::string& words) { say(words); }});
        scenes_.hear = [this](const std::string& name) { // one sound at a time, enough to judge the timing
            Json args = objectJson(), heard; std::string error;
            args.obj["name"] = stringJson(name);
            if (session_.call("audio_play", args, heard, error)) return;
            args = objectJson();
            for (const auto& asset : session_.manifest().assets) if (asset.id == name) args.obj["file"] = stringJson(asset.path);
            if (args.size() > 0) session_.call("audio_play", args, heard, error);
        };
    }
    bool throughScene() const { return scenes_.visible() && !scenes_.freeCamera; } ///< no help lines then
    fuhgame::runtime::CinematicFrame sceneFrame() const {
        auto stage = session_.cinematicStage();
        if (shownWorld_) stage.ground = [this](float x, float z) { return shownWorld_->heightAt(x, z); };
        const auto& scene = *session_.cinematic();
        return fuhgame::runtime::cinematicFrame(scene, std::min(scenes_.now(), double(scene.duration) - 0.001), stage);
    }
    void addSceneActors(const fuhgame::runtime::CinematicFrame& scene, std::vector<fuhgl::render::DrawItem>& draws) {
        namespace rt = fuhgame::runtime;
        for (auto shown = sceneActors_.begin(); shown != sceneActors_.end();)
            if (std::none_of(scene.actors.begin(), scene.actors.end(), [&](const auto& one) { return one.id == shown->first; })) shown = sceneActors_.erase(shown); else ++shown;
        for (const auto& one : scene.actors) {
            const auto posed = [&](const rt::CinematicPose& pose, fuhgl::render::MeshData& out) {
                const auto& model = moduleModel(pose.model);
                if (!model.source) return false;
                const auto at = rt::poseFrames(pose, model.source->frames.size(), model.source->stride);
                const auto first = fuhgame::project::wholeFrame(*model.source, at.first);
                if (at.share < 0.01f || at.first == at.second || !rt::blendPoses(first, fuhgame::project::wholeFrame(*model.source, at.second), at.share, out)) out = first;
                return true;
            };
            fuhgl::render::MeshData now, old, mixed;
            if (!posed(one, now)) continue; // the check names it
            if (one.share < 1.f && !one.before.model.empty() && posed(one.before, old) && rt::blendPoses(old, now, one.share, mixed)) now = std::move(mixed);
            auto& mesh = sceneActors_[one.id];
            if (!mesh) mesh = std::make_unique<fuhgl::render::Mesh>();
            mesh->setMeshData(now, fuhgl::Buffer::Usage::DynamicDraw);
            draws.push_back({mesh.get(), nullptr, math::translate(one.at) * math::rotateY(one.yaw)});
        }
    }
    /// The effects of this moment. After a jump they start anew and run up to here, at most the last ten seconds.
    void playSceneEffects(bool jumped) {
        const auto& scene = *session_.cinematic();
        const double now = scenes_.now();
        if (jumped || sceneStamp_ != &scene || now < sceneEffectsAt_) { scenePool_.clear(); sceneEffects_.clear(); sceneEffectsAt_ = std::max(0.0, now - 10000.0); }
        if (sceneStamp_ != &scene || sceneCatalog_ != session_.history().log().size()) {
            sceneStamp_ = &scene, sceneCatalog_ = session_.history().log().size();
            std::string error;
            if (!scenePool_.loadCatalog(session_.root(), session_.manifest(), error)) return;
            if (!scenePool_.setSink(&effectParticles_)) return;
        }
        auto stage = session_.cinematicStage();
        for (; sceneEffectsAt_ <= now; sceneEffectsAt_ += 1000.0 / 60.0) {
            const auto frame = fuhgame::runtime::cinematicFrame(scene, sceneEffectsAt_, stage);
            for (auto shown = sceneEffects_.begin(); shown != sceneEffects_.end();)
                if (std::none_of(frame.effects.begin(), frame.effects.end(), [&](const auto& one) { return one.id == shown->first; })) { scenePool_.stop(shown->second); shown = sceneEffects_.erase(shown); } else ++shown;
            for (const auto& one : frame.effects) {
                const fuhgame::runtime::EffectPosition at{one.at.x, one.at.y, one.at.z};
                if (const auto shown = sceneEffects_.find(one.id); shown != sceneEffects_.end()) { scenePool_.move(shown->second, at); continue; }
                std::string error;
                scenePool_.start(one.effect, at, sceneEffects_[one.id], error);
            }
            scenePool_.advance(1.0 / 60.0);
        }
    }
    /// Through the camera of the scene, with its pictures and words: as in the Player, without sky, bloom and blur.
    void renderScene(const fuhgl::Camera& eye, fuhgame::runtime::CinematicFrame scene, std::vector<fuhgl::render::DrawItem>& draws, int pixelWidth, int pixelHeight) {
        namespace rt = fuhgame::runtime;
        effectMeshes_.append(&scenePool_, draws);
        renderer_.render(eye, draws, pixelWidth, pixelHeight);
        effectParticles_.draw(eye, float(pixelWidth) / pixelHeight, &scenePool_);
        if (!sceneHud_) { sceneHud_ = std::make_unique<rt::HudRenderer>(); if (!sceneHud_->create({}, {})) std::cerr << "Cannot draw the words of a cutscene\n"; }
        if (!sceneMedia_ || sceneMediaRoot_ != session_.root()) { sceneMediaRoot_ = session_.root(); sceneMedia_ = std::make_unique<fuhgame::host::SceneMedia>(session_.root(), session_.manifest(), session_.mediaFormats()); std::string ignored; rt::loadTexts(session_.root(), ignored); }
        sceneMedia_->show(session_.cinematic(), "draft", scenes_.now(), *sceneHud_, !scenes_.playing);
        for (auto* words : {&scene.subtitle, &scene.title}) if (*words) for (auto* one : {&(*words)->speaker, &(*words)->text}) if (!one->empty()) *one = rt::text(*one);
        sceneHud_->drawCinematic(scene, "", {}, pixelWidth, pixelHeight);
    }
    /// Scripted work with the time axis: a bar or diamond is clicked, dragged by milliseconds, or its end is.
    bool clickScene(editor_window::Input& input, const std::string& id, int kind, float by) {
        if (kind == 40) { if (scenes_.chooseScene(id)) return true; std::cerr << "No scene " << id << '\n'; return false; }
        if (kind == 41) { if (scenes_.chooseField(id)) return true; std::cerr << "No field " << id << '\n'; return false; }
        if (kind == 42 || kind == 46) {
            auto& field = kind == 42 ? scenes_.value() : scenes_.name();
            uiRoot.layout(); revealWidget(uiRoot, field);
            input.moveLogical(field.abs.x + 10.f, field.abs.y + field.abs.h * .5f);
            input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press); input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
            field.selectAll();
            for (const unsigned char character : id) input.character(character);
            return field.text.get() == id;
        }
        if (kind == 43) return scenes_.chooseKind(id);
        auto& view = scenes_.view();
        relayout(); uiRoot.layout();
        float x = 0.f, y = 0.f;
        if (kind == 47) { x = view.xOf(double(by)), y = view.abs.y + 7.f; }
        else if (!view.place(id, kind == 45, x, y)) { std::cerr << "Not on the time axis: " << id << '\n'; return false; }
        input.moveLogical(x, y);
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
        if (kind != 47 && by != 0.f) for (int i = 1; i <= 4; ++i) input.moveLogical(x + (view.xOf(double(by)) - view.xOf(0.0)) * float(i) / 4.f, y);
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
        const bool good = kind == 47 ? std::abs(scenes_.now() - double(by)) < 40.0 : !view.selected.empty();
        if (!good) std::cerr << "The time axis did not take it, it stands at " << scenes_.now() << " ms\n";
        return good;
    }
    /// Synthetic gesture through the real UI dispatch (used by --drag and smoke tests).
    /// x/y are logical units relative to the current viewport.
    /// ASSET "thing:KIND" drags a period prop from the "Dinge" tab (current era);
    /// "game:ball|box|heavy|trigger|anchor|patrol|chase|guard" a building block from the "Spiel" tab.
    bool simulateDrag(editor_window::Input& input, const std::string& asset, float x, float y) {
        DragListBox* list = assets_;
        int index = -1;
        if (asset.rfind("thing:", 0) == 0) {
            showTab(3); thingFamily_->selected = 0; refreshThings(); list = thingList_;
            const auto found = std::find(thingKinds_.begin(), thingKinds_.end(), asset.substr(6));
            if (found != thingKinds_.end()) index = int(found - thingKinds_.begin());
        } else if (asset.rfind("game:", 0) == 0) {
            showTab(4); list = gameList_;
            for (int i = 0; i < 8; ++i) if (asset.substr(5) == gameKinds_[i]) index = i;
        } else {
            const auto found = std::find(assetIds_.begin(), assetIds_.end(), asset);
            if (found != assetIds_.end()) index = int(found - assetIds_.begin());
        }
        uiRoot.layout();
        if (index < 0) { std::cerr << "--drag: no draggable asset " << asset << '\n'; return false; }
        auto* assets_ = list;
        assets_->ensureVisible(index);
        const float sx = assets_->abs.x + 30.f, sy = assets_->abs.y + (index + 0.5f)*assets_->itemHeight - assets_->scroll;
        const float tx = view_->abs.x + x, ty = view_->abs.y + y;
        const auto before = session_.placements().size();
        input.moveLogical(sx, sy);
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
        for (int i = 1; i <= 4; ++i)
            input.moveLogical(sx + (tx-sx)*i/4.f, sy + (ty-sy)*i/4.f);
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
        return session_.placements().size() == before + 1;
    }
    /// Files dropped onto the window: .glb models go into the mesh library.
    void filesDropped(const std::vector<std::string>& paths) {
        if (session_.play().running()) { say("Stoppe zuerst das Spiel, dann kannst du Dateien importieren."); return; }
        for (const auto& path : paths) {
            const auto dot = path.find_last_of('.');
            auto kind = dot == std::string::npos ? std::string() : path.substr(dot);
            for (auto& c : kind) c = char(std::tolower(static_cast<unsigned char>(c)));
            const bool sound = kind == ".ogg" || kind == ".wav";
            if (tab_ == 7 && !effectSnapshot_.at("asset").str.empty()) { // an open effect takes the file
                if (!effectStructureTab_->visible && !effectReferenceTab_->visible) { effectTab_->visible = false; effectStructureTab_->visible = true; refreshEffectTab(); suggestEffectLayerId(); }
                importEffectFile(path);
                continue;
            }
            showTab(sound ? 9 : 8);
            if (sound) importSound(path); else importMesh(path, false);
        }
    }
    /// Scripted: fills the name field of the tab "Klänge" and selects that sound if there is one.
    bool setSoundName(const std::string& name) { soundWanted_ = {name, false}; showTab(9); soundName_->text = name; return true; }
    void setMeshFile(const std::string& path) { showTab(8); meshFile_->text = path; }
    bool selectMesh(const std::string& id) {
        showTab(8);
        const auto found = std::find(meshIds_.begin(), meshIds_.end(), id);
        if (found == meshIds_.end()) { std::cerr << "--mesh: unknown mesh " << id << '\n'; return false; }
        meshList_->selected = int(found - meshIds_.begin());
        return true;
    }
    /// Scripted drag of a mesh slider (--mesh-value FIELD VALUE); FIELD like in meshFields_.
    bool simulateMeshSlider(editor_window::Input& input, const std::string& field, float value) {
        for (std::size_t i = 0; i < meshSliders_.size(); ++i) {
            if (field != meshFields_[i]) continue;
            auto& slider = *meshSliders_[i];
            revealWidget(uiRoot, slider); uiRoot.layout();
            const auto& r = slider.abs;
            const auto at = [&](float v) {
                return r.x + ui::Slider::kHandleW*.5f + (v - slider.min)/(slider.max - slider.min)*(r.w - ui::Slider::kHandleW); };
            input.moveLogical(at(slider.value.get()), r.y + r.h*.5f);
            input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
            input.moveLogical(at(value), r.y + r.h*.5f);
            input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
            return std::abs(slider.value.get() - value) < slider.step*.5f;
        }
        std::cerr << "--mesh-value: unknown field " << field << '\n';
        return false;
    }
    /// Scripted slider gesture through the real UI dispatch (--detail PERCENT).
    bool simulateDetail(editor_window::Input& input, float percent, bool release) {
        showTab(0);
        revealWidget(uiRoot, *detail_);
        uiRoot.layout();
        if (!detail_->visible) { std::cerr << "--detail: no period prop selected\n"; return false; }
        const auto& r = detail_->abs;
        const auto at = [&](float v) {
            return r.x + ui::Slider::kHandleW*.5f + (v - detail_->min)/(detail_->max - detail_->min)*(r.w - ui::Slider::kHandleW); };
        const float y = r.y + r.h*.5f;
        input.moveLogical(at(detail_->value.get()), y);
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
        input.moveLogical(at(percent), y);
        const bool reached = detailPercent() == int(percent);
        if (release) input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
        return reached;
    }
    void openGenerator() { showTab(1); }
    /// Sun and ambient for every view; in a dungeon also its torches and lamps,
    /// the 60 nearest to the focus (renderer limit 64), with a gentle flicker.
    /// Draw a neutral, independent stage with the same renderer and particle
    /// bridge as the running game. No level/physics object is part of it.
    void renderEffectStage(int pixelWidth, int pixelHeight) {
        std::vector<fuhgl::render::DrawItem> draws;
        draws.push_back({&floor_,nullptr,math::translate({0,-0.13f,0})});
        for (int i = -3; i <= 3; ++i) {
            draws.push_back({&grid_,nullptr,math::translate({0,-0.05f,float(i)})});
            draws.push_back({&grid_,nullptr,math::translate({float(i),-0.05f,0}) *
                math::rotateY(math::radians(90.f))});
        }
        renderer_.clearLights();
        renderer_.setAmbient({0.23f,0.23f,0.23f});
        renderer_.addLight(fuhgl::render::Light::directional({0.4f,-1.f,-0.5f},{1.f,1.f,1.f},0.7f));
        fuhgame::runtime::appendEffectLights(session_.effectPreview().pool(), renderer_.lights());
        auto camera = previewCamera_.camera();
        const float aspect = float(pixelWidth) / pixelHeight;
        camera.fovY = editor_window::fitVerticalFov(camera.fovY, aspect);
        effectMeshes_.append(&session_.effectPreview().pool(), draws);
        const fuhgame::runtime::ReactionCamera shaken(camera, cameraReaction_, true);
        renderer_.render(shaken, draws, pixelWidth, pixelHeight);
        effectParticles_.draw(shaken, aspect, &session_.effectPreview().pool());
    }
    void updateLights(const math::Vec3& focus, float dt) {
        clock_ += dt;
        renderer_.clearLights();
        renderer_.setAmbient(shownDungeon_ ? math::Vec3{0.24f,0.23f,0.22f} : math::Vec3{0.38f,0.38f,0.38f});
        renderer_.addLight(fuhgl::render::Light::directional({0.4f,-1.f,-0.5f},{1.f,0.95f,0.86f},shownDungeon_ ? 0.75f : 1.3f));
        // Dungeon torches plus the light hints of lit period props ("Dinge").
        std::vector<fuhglgraphics::procedural::DungeonLevelLight> owned;
        for (const auto& prop : session_.periodProps())
            for (const auto& hint : prop.lights) {
                owned.emplace_back();
                owned.back().position = hint.position; owned.back().color = hint.color;
                owned.back().intensity = hint.intensity; owned.back().radius = hint.radius; owned.back().flicker = hint.flicker;
            }
        std::vector<const fuhglgraphics::procedural::DungeonLevelLight*> lights;
        if (shownDungeon_) for (const auto& light : shownDungeon_->level.lights) lights.push_back(&light);
        for (const auto& light : owned) lights.push_back(&light);
        const auto distance = [&](const auto* light) { return math::length(light->position - focus); };
        std::sort(lights.begin(), lights.end(), [&](const auto* a, const auto* b) { return distance(a) < distance(b); });
        for (std::size_t i = 0; i < lights.size() && i < 60; ++i) {
            const auto& light = *lights[i];
            const float flicker = light.flicker ? 0.92f + 0.08f*std::sin(clock_*9.f + float(i)*1.7f) : 1.f;
            renderer_.addLight(fuhgl::render::Light::point(light.position, light.color, light.intensity*flicker, light.radius*1.3f));
        }
        if (const auto* effects = session_.play().effects())
            fuhgame::runtime::appendEffectLights(*effects, renderer_.lights());
    }
    /// A short click selects the nearest editable placement. The world and
    /// room tabs retain their room-picking workflow, with no tool interference.
    void viewportClicked(float x, float y) {
        if (session_.play().running() && strategic() && !stageOpen()) { // click a place of the game
            const float w = std::max(1.f, view_->abs.w), h = std::max(1.f, view_->abs.h);
            clickedTarget_ = fuhgame::runtime::pick(strategy_.eye(),
                strategy_.rayDirection((x - view_->abs.x) / w, (y - view_->abs.y) / h, w / h), session_.play().pickTargets());
            std::string error;
            if (!session_.play().pickTarget(clickedTarget_, error)) say(error);
            return;
        }
        if (session_.play().running() || stageOpen()) return;
        if(jointGeometryTab_->visible) {
            const auto projection=editProjection();
            if(!projection)return;
            int nearest=-1;float distance=14.f;
            for(std::size_t i=0;i<jointGeometryIds_.size();++i) {
                const auto& joint=session_.level().joints[i];
                const auto preview=joint.id==jointGeometryId_?jointGeometryDraft():std::optional<fuhgame::project::LevelJoint>{};
                const auto pivot=jointRestPivot(preview?*preview:joint);
                if(!pivot)continue;
                const auto projected=projection->project(*pivot);
                if(projected && math::length(*projected-math::Vec2{x,y})<distance) {
                    distance=math::length(*projected-math::Vec2{x,y});nearest=int(i);
                }
            }
            if(nearest>=0) {
                jointGeometryList_->selected=nearest;
                jointGeometryList_->ensureVisible(nearest);
            }
            return; // camera clicks must not leave the joint editor
        }
        if (tab_!=1 && tab_!=2) {
            if (auto id=pickPlacement(x,y)) {
                auto args=objectJson();args.obj["id"]=stringJson(*id);
                if (tab_ != 5) showTab(0);
                invoke("level_select",args);
                if (sceneList_->selected.get()>=0) sceneList_->ensureVisible(sceneList_->selected.get());
                return;
            }
        }
        const auto content = session_.dungeon();
        const auto point = pick(x, y);
        if (!content || !point) return;
        int found = -1;
        for (const auto& room : content->level.rooms)
            if (std::abs(point->x - room.center.x) <= room.halfInterior.x && std::abs(point->z - room.center.z) <= room.halfInterior.z)
                found = int(room.id);
        if (found < 0) { say("Dort ist kein Raum (Gang oder außerhalb)."); return; }
        selectedRoom_ = found;
        showTab(2);
        refreshing_ = true; roomList_->selected = found; roomList_->ensureVisible(found); refreshing_ = false;
        refreshRoomOverride();
        say("Raum " + roomList_->items[std::size_t(found)] + " ausgewählt. Rechts kannst du ihn ändern.");
    }
    /// Synthetic click at viewport pixels through the UI dispatch (--view-click).
    bool clickViewport(editor_window::Input& input, float x, float y) {
        uiRoot.layout();
        const float targetX = view_->abs.x + x, targetY = view_->abs.y + y;
        if (!view_->containsAbs(targetX, targetY)) return false;
        input.moveLogical(targetX, targetY);
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
        const bool hit = uiRoot.captured() == view_;
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
        return hit;
    }
    /// Scripted camera gestures pass through the same coordinate conversion,
    /// capture and click/drag distinction as the native event loop.
    bool navigateViewport(editor_window::Input& input, int operation, float dx, float dy) {
        uiRoot.layout();
        const float x = view_->abs.x+view_->abs.w*0.5f, y = view_->abs.y+view_->abs.h*0.5f;
        input.moveLogical(x, y);
        if (!view_->visible || !view_->navigationEnabled || uiRoot.hovered() != view_) return false;
        if (operation == 6) { input.scroll(0, dx); return true; }
        const auto mouse = operation == 5 ? fuhgl::MouseButton::Middle : fuhgl::MouseButton::Left;
        input.mouseButton(mouse, fuhgl::Action::Press);
        const bool hit = uiRoot.captured() == view_;
        input.moveLogical(x+dx, y+dy);
        input.mouseButton(mouse, fuhgl::Action::Release);
        return hit;
    }
    /// Test the real hit geometry rather than calling a transform handler.
    /// Amount is logical-pixel movement for linear grips, degrees around a ring.
    bool simulateGizmo(editor_window::Input& input,const std::string& axisName,float amount,bool cancel) {
        uiRoot.layout();
        const auto layout=gizmoLayout();
        const int axis=axisName=="X"?0:axisName=="Y"?1:axisName=="Z"?2:axisName=="Alle"?3:-1;
        const auto h=std::find_if(layout.handles.begin(),layout.handles.end(),[&](const auto& handle){return handle.index==axis;});
        if(h==layout.handles.end() || !std::isfinite(amount)) {
            std::cerr<<"--gizmo-drag: visible handle not found: "<<axisName<<'\n';return false;
        }
        math::Vec2 start=h->points.back();
        std::vector<math::Vec2> path;
        if(layout.mode==gizmo::Mode::Rotate) {
            const int count=int(h->points.size())-1;
            int first=-1;
            for(int i=0;i<count;++i) {
                if(gizmo::hit(layout,h->points[std::size_t(i)])==axis &&
                   view_->abs.contains(h->points[std::size_t(i)].x,h->points[std::size_t(i)].y)) {first=i;break;}
            }
            if(first<0)return false;
            start=h->points[std::size_t(first)];
            const int steps=std::clamp(int(std::lround(std::clamp(amount,-360.f,360.f)*count/360.f)),-count,count);
            for(int i=1;i<=std::abs(steps);++i)
                path.push_back(h->points[std::size_t((first+(steps<0?-i:i)+count)%count)]);
        } else {
            const auto travel=axis==3?math::Vec2{0,-amount}:math::normalize(start-layout.pivot)*amount;
            for(int i=1;i<=5;++i)path.push_back(start+travel*(float(i)/5.f));
        }
        if(jointGeometryTab_->visible) {
            const auto* joint=selectedJointGeometry();
            if(!joint)return false;
            const auto before=fuhgame::project::levelJointJson(*joint);
            const auto historySize=session_.history().log().size();
            const auto old=jointGeometryDraft();
            if(!old)return false;
            const auto oldGeometry=fuhgame::project::levelJointJson(*old);
            input.moveLogical(start.x,start.y);
            input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Press);
            if(!jointPivotDrag_.active()) {
                input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Release);return false;
            }
            for(const auto& p:path) input.moveLogical(p.x,p.y);
            const auto* during=selectedJointGeometry();
            const bool detached=during && io::writeJson(fuhgame::project::levelJointJson(*during))==io::writeJson(before) &&
                session_.history().log().size()==historySize;
            if(cancel) {
                ui::Event escape;escape.type=ui::EventType::Key;escape.key=ui::KeyEscape;escape.keyDown=true;
                uiRoot.dispatch(escape);
            }
            input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Release);
            const auto* after=selectedJointGeometry();const auto next=jointGeometryDraft();
            if(!detached || jointPivotDrag_.active() || !after || !next ||
               io::writeJson(fuhgame::project::levelJointJson(*after))!=io::writeJson(before) || session_.history().log().size()!=historySize)return false;
            const bool unchanged=io::writeJson(fuhgame::project::levelJointJson(*next))==io::writeJson(oldGeometry);
            return cancel?unchanged:!unchanged;
        }
        const auto* placement=selectedPlacement();
        if(!placement)return false;
        const std::string id=placement->id;
        const auto previous=placement->transform;
        const auto historySize=session_.history().log().size();
        input.moveLogical(start.x,start.y);
        input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Press);
        if(!gizmoDrag_.active()) {
            input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Release);return false;
        }
        for(const auto& p:path) input.moveLogical(p.x,p.y);
        // Preview must not modify the authored transform or command history.
        const auto* during=selectedPlacement();
        const bool detached=during && during->id==id && !gizmo::changed(previous,during->transform) &&
                            session_.history().log().size()==historySize;
        if(cancel) {
            ui::Event escape;escape.type=ui::EventType::Key;escape.key=ui::KeyEscape;escape.keyDown=true;
            uiRoot.dispatch(escape);
        }
        input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Release);
        const auto* after=selectedPlacement();
        if(!detached || gizmoDrag_.active() || !after || after->id!=id) return false;
        return cancel ? !gizmo::changed(previous,after->transform) && session_.history().log().size()==historySize :
                        gizmo::changed(previous,after->transform) && session_.history().log().size()==historySize+1;
    }
    /// Project candidate points on a proxy and click through native UI events.
    /// Useful for exact picking regression tests at different aspect ratios.
    bool clickPlacement(editor_window::Input& input,const std::string& id) {
        uiRoot.layout();
        const auto projection=editProjection();
        const auto* anchor=session_.anchor(id);
        if(!projection || !anchor)return false;
        std::vector<math::Vec3> candidates;
        const auto visit=[&](const auto& self,const auto& node,const math::Mat4& parent)->void {
            const auto model=parent*node.localMatrix();
            candidates.push_back(gizmo::point(model,{}));
            for(const auto& child:node.children())self(self,*child,model);
        };
        for(const auto& child:anchor->children())visit(visit,*child,anchor->localMatrix());
        for(const auto& visual:session_.moduleProps()) if(visual.placement==id) {
            const auto& model=moduleModel(visual.model);
            if(model.source) candidates.push_back(gizmo::point(visualMatrix(visual),(model.low+model.high)*0.5f));
        }
        for(const auto& world:candidates) if(const auto position=projection->project(world)) {
            const auto picked=pickPlacement(position->x,position->y);
            if(picked && *picked==id && clickViewport(input,position->x-view_->abs.x,position->y-view_->abs.y))
                return session_.selection()==id;
        }
        return false;
    }
    void cancelViewportGesture() { view_->cancelGesture(); }
    /// Clicks room `index` in the generator's room list (real UI events).
    bool clickRoom(editor_window::Input& input, int index) { showTab(2); return clickRow(input, *roomList_, index, "--room") && selectedRoom_ == index; }
    /// Clicks row `index` of the spawn-rule list (the last row is "(new rule)").
    bool clickRule(editor_window::Input& input, int index) { showTab(2); return clickRow(input, *ruleList_, index, "--rule") && selectedRule_ == index; }
    bool clickRow(editor_window::Input& input, ui::ListBox& list, int index, const char* option) {
        uiRoot.layout();
        bool shown = true;
        for (const ui::Widget* w = &list; w; w = w->parent) shown = shown && w->visible;
        if (!shown || index < 0 || index >= int(list.items.size())) {
            std::cerr << option << ": no row " << index << " in the visible tab\n"; return false;
        }
        revealWidget(uiRoot, list);
        list.ensureVisible(index);
        input.moveLogical(list.abs.x + 30.f, list.abs.y + (index + 0.5f)*list.itemHeight - list.scroll);
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
        const bool hit = uiRoot.captured() == &list;
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
        return hit;
    }
    /// Exercise the effect list via native mouse events using stable IDs.
    bool clickEffectRow(editor_window::Input& input, const std::string& id, bool layer) {
        if (!effectTab_->visible && !(layer && (effectStructureTab_->visible || effectTimelineTab_->visible))) return false;
        const auto& ids = layer ? effectLayerIds_ : effectAssetIds_;
        const auto found = std::find(ids.begin(),ids.end(),id);
        if (found == ids.end()) return false;
        return clickRow(input,layer ? *(effectTimelineTab_->visible ? effectTimelineLayers_ : effectStructureTab_->visible ? effectStructureLayers_ : effectLayers_) : *effectAssets_,int(found-ids.begin()),"--effect-row");
    }
    bool clickEffectReferenceRow(editor_window::Input& input,const std::string& id) {
        if (effectStructureTab_->visible) {
            const auto found=std::find(effectDecalAssetIds_.begin(),effectDecalAssetIds_.end(),id);
            return found!=effectDecalAssetIds_.end() &&
                clickRow(input,*effectDecalAssets_,int(found-effectDecalAssetIds_.begin()),"--effect-reference");
        }
        if (!effectReferenceTab_->visible) return false;
        const auto found=std::find(effectReferenceIds_.begin(),effectReferenceIds_.end(),id);
        return found!=effectReferenceIds_.end() &&
            clickRow(input,*effectReferenceRows_,int(found-effectReferenceIds_.begin()),"--effect-reference");
    }
    /// Native pointer selection by stable quest ID for GUI regression tests.
    bool clickQuestRow(editor_window::Input& input,const std::string& id,int kind) {
        if (!questTab_->visible) return false;
        const auto& ids=kind==22?questAssetIds_:kind==23?questNodeIds_:questEdgeIds_;
        const auto found=std::find(ids.begin(),ids.end(),id);
        if (found==ids.end()) return false;
        return clickRow(input,*(kind==22?questAssets_:kind==23?questNodes_:questEdges_),int(found-ids.begin()),"--quest-row");
    }
    /// Works the quest graph with the mouse: a node, a connection, a form row; a value goes through the keyboard.
    bool clickGraph(editor_window::Input& input,const std::string& id,int kind) {
        if (!questPanel_.visible()) { std::cerr<<"The quest graph is not open\n"; return false; }
        if (kind==32) { if (questPanel_.chooseField(id)) return true; std::cerr<<"No field "<<id<<"; fields: "<<questPanel_.fields()<<'\n'; return false; }
        if (kind==34) return questPanel_.chooseKind(id);
        if (kind==33) {
            auto& field=questPanel_.value();
            uiRoot.layout(); revealWidget(uiRoot,field);
            input.moveLogical(field.abs.x+10.f,field.abs.y+field.abs.h*.5f);
            input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Press); input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Release);
            field.selectAll();
            for (const unsigned char character:id) input.character(character);
            return field.text.get()==id;
        }
        float x=0.f,y=0.f;
        uiRoot.layout();
        if (!questPanel_.place(id,kind==31,x,y)) { std::cerr<<"Not in the quest graph: "<<id<<'\n'; return false; }
        input.moveLogical(x,y);
        input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Press); input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Release);
        const auto& chosen=kind==31?questPanel_.view().selectedEdge:questPanel_.view().selectedNode;
        if (chosen!=id) std::cerr<<"Clicked "<<id<<" at "<<x<<", "<<y<<" but chose '"<<chosen<<"'\n";
        return chosen==id;
    }
    bool clickConditionRow(editor_window::Input& input,const std::string& row) {
        if (!conditionTab_->visible || row.empty()) return false;
        int index=0;
        for (const char digit:row) {
            if (digit<'0' || digit>'9' || index>256) return false;
            index=index*10+digit-'0';
        }
        return clickRow(input,*conditionTree_,index,"--condition-row");
    }
    bool clickFactChoice(editor_window::Input& input,const std::string& row) {
        if (!factTab_->visible || row.empty()) return false;
        int index=0;
        for (char digit:row) {
            if (digit<'0' || digit>'9' || index>4096) return false;
            index=index*10+digit-'0';
        }
        return clickRow(input,*factChoices_,index,"--fact-choice");
    }
    /// Scripted regression entry point: choose an actual popup row via the
    /// same native-position adapter as a child's mouse, not by setting Property.
    bool clickJointCombo(editor_window::Input& input, const std::string& field, int row) {
        ui::ComboBox* box = field == "first" ? jointA_ : field == "second" ? jointB_ :
                            field == "kind" ? jointKind_ : field == "axis" ? jointAxis_ : field == "pivot" ? jointPivot_ : field == "motor" ? jointMotor_ : field == "servo-joint" ? servoJoint_ :
                            field == "servo-trigger" ? servoTrigger_ : field == "servo-phase" ? servoPhase_ : field == "collider" ? colliderShape_ : field == "material" ? materialPreset_ : field == "geometry-axis" ? jointGeometryAxis_ :
                            field == "condition-type" ? conditionType_ : field == "condition-op" ? conditionOperator_ : nullptr;
        uiRoot.layout();
        if(field=="collider" || field=="material" || field=="geometry-axis") {
            auto* activePanel=field=="collider"?colliderTab_:field=="material"?materialTab_:jointGeometryTab_;
            const auto page=toolBox_->page(std::size_t(tab_)).contentArea(toolBox_->page(std::size_t(tab_)).abs);
            // The input target must use the tool box page's real resized bounds,
            // not its original 1120x720 reference rectangle over the viewport.
            if(std::abs(activePanel->abs.x-page.x)>1.f || std::abs(activePanel->abs.w-page.w)>1.f ||
               activePanel->abs.h+1.f<page.h) return false;
        }
        if ((!jointTab_->visible && !servoTab_->visible && !colliderTab_->visible && !materialTab_->visible && !jointGeometryTab_->visible && !conditionTab_->visible) || !box || !box->enabled || row < 0 ||
            row >= int(box->items.size()) || row >= box->maxVisibleItems ||
            int(box->items.size()) > box->maxVisibleItems) return false;
        const auto click = [&](float x, float y) {
            input.moveLogical(x,y);
            input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Press);
            input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Release);
        };
        if (!box->isOpen()) revealWidget(uiRoot, *box);
        if (!box->isOpen()) click(box->abs.x+box->abs.w*.5f,box->abs.y+box->abs.h*.5f);
        if (!box->isOpen()) return false;
        const auto popup = box->popupRect();
        click(popup.x+popup.w*.5f,popup.y+2.f+(row+.5f)*box->itemHeight);
        return !box->isOpen() && box->selected.get()==row;
    }
    /// Enter an offset via focus and normal character events, for the GUI smoke.
    bool typeJointOffset(editor_window::Input& input, int axis, const std::string& value) {
        uiRoot.layout();
        ui::LineEdit* field = nullptr;
        if (jointTab_->visible && axis >= 0 && axis < int(jointOffsets_.size())) field=jointOffsets_[std::size_t(axis)];
        if (jointTab_->visible && axis >= 7 && axis < 10) field=jointSpringFields_[std::size_t(axis-7)];
        if (breakTab_->visible && axis >= 10 && axis < 12) field=breakFields_[std::size_t(axis-10)];
        if (physicsTab_->visible && axis >= 12 && axis < 15) field=physicsFields_[std::size_t(axis-12)];
        if (colliderTab_->visible && axis >= 15 && axis < 21) field=colliderFields_[std::size_t(axis-15)];
        if (materialTab_->visible && axis >= 21 && axis < 23) field=materialFields_[std::size_t(axis-21)];
        if (materialTab_->visible && axis == 23) field=materialName_;
        if (jointGeometryTab_->visible && axis>=24 && axis<29)field=jointGeometryFields_[std::size_t(axis-24)];
        if (physicsDebugTab_->visible && axis>=29 && axis<35)field=debugRayFields_[std::size_t(axis-29)];
        if (servoTab_->visible && axis >= 3 && axis < 7) field=servoFields_[std::size_t(axis-3)];
        if (effectTab_->visible && axis >= 35 && axis < 38) field=effectFields_[std::size_t(axis-35)];
        if (effectStructureTab_->visible && axis == 38) field=effectLayerId_;
        if (effectTimelineTab_->visible && axis >= 39 && axis < 42) field=effectTimelineFields_[std::size_t(axis-39)];
        if (effectTimelineTab_->visible && axis == 42) field=effectSeekTime_;
        if (effectCurveTab_->visible && axis >= 43 && axis < 45) field=effectCurveFields_[std::size_t(axis-43)];
        if (effectCurveTab_->visible && axis == 45) field=effectCurveSeekTime_;
        if (effectBurstTab_->visible && axis >= 46 && axis < 48) field=effectBurstFields_[std::size_t(axis-46)];
        if (effectBurstTab_->visible && axis == 48) field=effectBurstSeekTime_;
        if (effectRibbonTab_->visible && axis >= 49 && axis < 52) field=effectRibbonFields_[std::size_t(axis-49)];
        if (effectRibbonTab_->visible && axis == 52) field=effectRibbonWidth_;
        if (effectRibbonTab_->visible && axis == 53) field=effectRibbonSeekTime_;
        if (questTab_->visible && axis == 54) field=questNewId_;
        if (overviewTab_->visible && axis == 54) field=overviewId_;
        if (questTab_->visible && axis == 55) field=questField_;
        if (conditionTab_->visible && axis == 56) field=conditionLeft_;
        if (conditionTab_->visible && axis == 57) field=conditionRight_;
        if (predicateTab_->visible && axis == 58) field=predicateValue_;
        if (factTab_->visible && axis>=59 && axis<67) field=factFields_[std::size_t(axis-59)];
        if (!field) return false;
        if (!field->enabled || value.empty()) return false;
        revealWidget(uiRoot, *field);
        input.moveLogical(field->abs.x+field->abs.w*.5f,field->abs.y+field->abs.h*.5f);
        input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Press);
        input.mouseButton(fuhgl::MouseButton::Left,fuhgl::Action::Release);
        if (!field->focused) return false;
        // A mouse click positions the caret even with selectAllOnFocus.
        // Select the old value exactly as a user would before typing.
        input.key(fuhgl::Key::LeftControl,fuhgl::Action::Press);
        input.key(fuhgl::Key::A,fuhgl::Action::Press);
        input.key(fuhgl::Key::A,fuhgl::Action::Release);
        input.key(fuhgl::Key::LeftControl,fuhgl::Action::Release);
        for (const unsigned char character : value) input.character(character);
        if (field->text.get() == value) return true;
        std::cerr << "--joint-offset: expected " << value << ", got " << field->text.get() << '\n';
        return false;
    }
    /// Presses the visible, enabled button with this caption through the UI dispatch.
    bool click(editor_window::Input& input, const std::string& caption) { return clickCaption(uiRoot, input, caption); }
    void message(const std::string& text) { say(text); }
    // "Weitergeben": save, then export next to the project folder into the
    // first free <project>-spiel(-N) folder.
    void exportGame() {
        if (session_.play().running()) command("game_stop");
        if (session_.dirty() && !command("project_save")) return;
        std::error_code ec;
        const auto project = std::filesystem::absolute(session_.root(), ec).lexically_normal();
        auto base = project.filename().empty() ? project.parent_path() : project;
        std::filesystem::path folder;
        for (int n = 1; n < 100; ++n) {
            folder = base.parent_path() / (base.filename().string() + "-spiel" + (n > 1 ? "-" + std::to_string(n) : ""));
            if (!std::filesystem::exists(folder, ec)) break;
        }
        auto args = objectJson(); args.obj["folder"] = stringJson(folder.string());
        invoke("project_export", args);
    }
private:
    ed::Session& session_;
    Target viewport_;
    fuhgl::render::ForwardRenderer renderer_;
    fuhgame::runtime::EffectParticleRenderer effectParticles_;
    fuhgame::runtime::CameraReaction cameraReaction_;
    fuhgame::runtime::EffectShake effectShake_;
    fuhgame::runtime::EffectMeshDraws effectMeshes_;
    fuhgame::runtime::PlayHud playHud_; ///< rule HUD over the 3D view while playing
    fuhgl::render::Mesh proxy_, selected_, floor_, grid_, player_, playerCapsule_, spawnMarker_;
    bool keys_[4]{}, jump_ = false;
    ui::Label *title_ = nullptr, *header_ = nullptr, *selectedLabel_ = nullptr, *prefabLabel_ = nullptr;
    ui::TextArea* consoleOutput_ = nullptr;
    ui::Label* consoleHint_ = nullptr;
    ui::Button* consoleExecute_ = nullptr;
    CommitSlider* detail_ = nullptr; ///< "Polygone" of the selected period prop
    ui::Label *partsLabel_ = nullptr, *detailLabel_ = nullptr, *detailValue_ = nullptr, *detailInfo_ = nullptr;
    ui::Button *play_ = nullptr, *pause_ = nullptr, *undo_ = nullptr, *redo_ = nullptr, *duplicate_ = nullptr, *delete_ = nullptr, *snap_ = nullptr;
    ui::Button *save_ = nullptr, *share_ = nullptr, *helpBtn_ = nullptr;
    std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> shownWorld_;
    std::shared_ptr<const fuhgame::project::LevelDungeonContent> shownDungeon_;
    std::deque<fuhgl::render::Mesh> worldMeshes_;
    std::vector<math::Mat4> worldModels_;
    std::vector<int> propMeshes_; ///< dungeon prop index -> worldMeshes_ index (-1 = empty)
    bool interact_ = false;
    int itemKey_ = 0; ///< use key 1 .. 9 pressed since the last frame
    float clock_ = 0.f;
    std::string headerBase_;
    // World generator panel (shares the inspector's place).
    ui::Panel *objectTab_ = nullptr, *generator_ = nullptr, *roomsTab_ = nullptr, *help_ = nullptr;
    static constexpr int tabCount = 12;
    ui::Panel* questTab_ = nullptr;
    ui::Panel* conditionTab_ = nullptr;
    ui::Panel *predicateTab_ = nullptr, *factTab_ = nullptr;
    ui::ListBox *predicateSchemas_ = nullptr, *predicateArguments_ = nullptr, *factChoices_ = nullptr;
    ui::LineEdit* predicateValue_ = nullptr;
    ui::Label* predicateHint_ = nullptr;
    ui::Button *conditionPredicate_ = nullptr, *conditionFactLeft_ = nullptr, *conditionFactRight_ = nullptr,
               *predicateStage_ = nullptr, *predicateFact_ = nullptr;
    ui::ComboBox* factScope_ = nullptr;
    std::array<ui::LineEdit*,8> factFields_{};
    Json predicateCatalog_, factCatalog_;
    std::vector<std::string> predicateArgumentNames_;
    editor_condition::ArgumentTexts predicateForm_;
    std::vector<Json> visibleFactChoices_;
    enum class FactTarget { Left, Right, Predicate };
    FactTarget factTarget_=FactTarget::Left;
    ui::ListBox* conditionTree_ = nullptr;
    ui::Label *conditionStatus_ = nullptr, *conditionLeftLabel_ = nullptr, *conditionRightLabel_ = nullptr;
    ui::ComboBox *conditionType_ = nullptr, *conditionOperator_ = nullptr;
    ui::LineEdit *conditionLeft_ = nullptr, *conditionRight_ = nullptr;
    ui::Button *questGuard_ = nullptr, *questCondition_ = nullptr, *questGraph_ = nullptr;
    editor_quest::GraphPanel questPanel_;
    editor_scene::ScenePanel scenes_;
    editor_scene::Timeline* timeline_ = nullptr;
    ui::Panel* sceneTab_ = nullptr;
    std::map<std::string, std::unique_ptr<fuhgl::render::Mesh>> sceneActors_;
    fuhgame::runtime::EffectPool scenePool_;
    std::map<std::string, fuhgame::runtime::EffectHandle> sceneEffects_;
    const void* sceneStamp_ = nullptr;
    std::size_t sceneCatalog_ = 0;
    double sceneEffectsAt_ = 0.0;
    std::unique_ptr<fuhgame::runtime::HudRenderer> sceneHud_;
    std::filesystem::path sceneMediaRoot_;
    std::unique_ptr<fuhgame::host::SceneMedia> sceneMedia_;
    bool fromGraph_ = false; ///< the condition tab goes back to the graph
    ui::Button *conditionApply_ = nullptr, *conditionAppend_ = nullptr, *conditionRemove_ = nullptr,
               *conditionAnd_ = nullptr, *conditionOr_ = nullptr, *conditionNot_ = nullptr,
               *conditionCompare_ = nullptr, *conditionStatusLeaf_ = nullptr,
               *conditionUndo_ = nullptr, *conditionRedo_ = nullptr, *conditionSave_ = nullptr;
    std::string conditionAsset_, conditionGuardId_, conditionField_="condition"; ///< field: path in the node or quest form
    std::vector<editor_condition::Row> conditionRows_;
    ui::ListBox *questAssets_ = nullptr, *questNodes_ = nullptr, *questEdges_ = nullptr;
    ui::LineEdit *questNewId_ = nullptr, *questField_ = nullptr;
    ui::Label *questStatus_ = nullptr, *questFieldLabel_ = nullptr;
    ui::Button *questOpen_ = nullptr, *questCreate_ = nullptr, *questApply_ = nullptr, *questWait_ = nullptr,
               *questObjective_ = nullptr, *questBranch_ = nullptr, *questConnect_ = nullptr, *questRemove_ = nullptr,
               *questUndo_ = nullptr, *questRedo_ = nullptr, *questSave_ = nullptr, *questValidate_ = nullptr,
               *questClose_ = nullptr, *questDiscard_ = nullptr;
    std::vector<std::string> questAssetIds_, questNodeIds_, questEdgeIds_;
    Json questSnapshot_; // read-only projection of Session, never a second draft
    ui::Panel *effectTab_ = nullptr, *effectCreateTab_ = nullptr, *effectStructureTab_ = nullptr, *effectTimelineTab_ = nullptr;
    ui::Panel* effectCurveTab_ = nullptr;
    ui::Panel* effectBurstTab_ = nullptr;
    ui::ListBox* effectBurstRows_ = nullptr;
    ui::Label* effectBurstStatus_ = nullptr;
    std::array<ui::LineEdit*,2> effectBurstFields_{}; ///< seconds since layer start, count
    ui::LineEdit* effectBurstSeekTime_ = nullptr;
    ui::Button *effectBurstOpen_ = nullptr, *effectBurstAdd_ = nullptr, *effectBurstApply_ = nullptr,
               *effectBurstRemove_ = nullptr, *effectBurstPrev_ = nullptr, *effectBurstNext_ = nullptr,
               *effectBurstUndo_ = nullptr, *effectBurstRedo_ = nullptr, *effectBurstSave_ = nullptr,
               *effectBurstPlay_ = nullptr, *effectBurstPause_ = nullptr, *effectBurstStop_ = nullptr,
               *effectBurstSeek_ = nullptr;
    std::string effectBurstAsset_, effectBurstLayer_;
    int effectBurstRow_ = -1; ///< UI selection only, not a second draft
    ui::Panel* effectReferenceTab_ = nullptr;
    ui::ListBox* effectReferenceRows_ = nullptr;
    ui::Label *effectReferenceStatus_ = nullptr, *effectReferenceCurrent_ = nullptr;
    ui::Button *effectReferenceOpen_ = nullptr, *effectReferenceApply_ = nullptr,
               *effectReferenceClear_ = nullptr, *effectReferenceUndo_ = nullptr,
               *effectReferenceRedo_ = nullptr, *effectReferenceSave_ = nullptr;
    std::vector<std::string> effectReferenceIds_;
    std::string effectReferenceAsset_, effectReferenceLayer_;
    ui::Panel* effectRibbonTab_ = nullptr;
    ui::ListBox* effectRibbonRows_ = nullptr;
    ui::Label* effectRibbonStatus_ = nullptr;
    ui::Label* effectRibbonFirstLabel_ = nullptr;
    std::array<ui::Label*, 2> effectRibbonOtherLabels_{};
    ui::Button* effectRibbonMoving_ = nullptr;
    std::array<ui::LineEdit*,3> effectRibbonFields_{};
    ui::LineEdit *effectRibbonWidth_ = nullptr, *effectRibbonSeekTime_ = nullptr;
    ui::Button *effectRibbonOpen_ = nullptr, *effectRibbonInit_ = nullptr, *effectRibbonClear_ = nullptr,
               *effectRibbonPrev_ = nullptr, *effectRibbonNext_ = nullptr, *effectRibbonAdd_ = nullptr,
               *effectRibbonApply_ = nullptr, *effectRibbonRemove_ = nullptr, *effectRibbonWidthApply_ = nullptr,
               *effectRibbonAlpha_ = nullptr, *effectRibbonAdditive_ = nullptr, *effectRibbonUndo_ = nullptr,
               *effectRibbonRedo_ = nullptr, *effectRibbonSave_ = nullptr, *effectRibbonPlay_ = nullptr,
               *effectRibbonPause_ = nullptr, *effectRibbonStop_ = nullptr, *effectRibbonSeek_ = nullptr;
    std::string effectRibbonAsset_, effectRibbonLayer_;
    int effectRibbonRow_ = -1; ///< selection only; edits go through the shared draft

    EffectCurveChart* effectCurveChart_ = nullptr;
    ui::Label *effectCurveStatus_ = nullptr, *effectCurveSelection_ = nullptr, *effectCurveFactorLabel_ = nullptr, *effectCurveProgressLabel_ = nullptr;
    std::array<ui::LineEdit*,2> effectCurveFields_{}; ///< normalized progress/factor
    ui::LineEdit* effectCurveSeekTime_ = nullptr;
    std::array<ui::Button*,3> effectColorChannels_{};
    ui::Button *effectColorCurveOpen_ = nullptr;
    ui::Button *effectCurveOpen_ = nullptr, *effectSizeCurveOpen_ = nullptr, *effectAlphaCurveOpen_ = nullptr, *effectCurvePrevious_ = nullptr, *effectCurveNext_ = nullptr,
               *effectCurveApply_ = nullptr, *effectCurveInsert_ = nullptr, *effectCurveRemove_ = nullptr,
               *effectCurvePreset_ = nullptr, *effectCurveConstant_ = nullptr, *effectCurveUndo_ = nullptr,
               *effectCurveRedo_ = nullptr, *effectCurveSave_ = nullptr, *effectCurvePlay_ = nullptr,
               *effectCurvePause_ = nullptr, *effectCurveStop_ = nullptr, *effectCurveSeek_ = nullptr;
    std::string effectCurveAsset_, effectCurveLayer_; ///< selection identity, never an editable recipe
    std::size_t effectCurvePoint_ = 0;
    std::size_t effectCurveChannel_ = 1; ///< View selection (R/G/B), not recipe history.
    editor_effect::CurveTarget effectCurveTarget_ = editor_effect::CurveTarget::LayerTime;
    ui::ListBox* effectTimelineLayers_ = nullptr;
    ui::Label* effectTimelineStatus_ = nullptr;
    ui::Checkbox* effectTimelineLoop_ = nullptr;
    std::array<ui::LineEdit*, 3> effectTimelineFields_{}; ///< duration, selected start/end
    ui::Button *effectTimelineOpen_ = nullptr, *effectTimelineApply_ = nullptr,
               *effectWindowApply_ = nullptr, *effectTimelineUndo_ = nullptr,
               *effectTimelineRedo_ = nullptr, *effectTimelineSave_ = nullptr;
    ui::Button *effectTimelinePlay_ = nullptr, *effectTimelinePause_ = nullptr, *effectTimelineStop_ = nullptr;
    EffectTimelineChart* effectTimelineChart_ = nullptr;
    ui::LineEdit* effectSeekTime_ = nullptr;
    ui::Button* effectSeek_ = nullptr;
    ui::ListBox* effectStructureLayers_ = nullptr;
    ui::ListBox* effectDecalAssets_ = nullptr;
    std::vector<std::string> effectDecalAssetIds_;
    ui::Button* effectAddDecal_ = nullptr;
    ui::LineEdit* effectLayerId_ = nullptr;
    ui::Label* effectStructureStatus_ = nullptr;
    ui::Button *effectStructureOpen_ = nullptr, *effectAddParticles_ = nullptr, *effectAddLight_ = nullptr,
               *effectAddTrail_ = nullptr, *effectAddShake_ = nullptr, *effectAddFire_ = nullptr, *effectAddHaze_ = nullptr,
               *effectMoveUp_ = nullptr, *effectMoveDown_ = nullptr, *effectRemoveLayer_ = nullptr,
               *effectStructureUndo_ = nullptr, *effectStructureRedo_ = nullptr, *effectStructureSave_ = nullptr;
    ui::LineEdit *effectNewId_ = nullptr, *effectNewName_ = nullptr;
    ui::Label* effectPresetLabel_ = nullptr;
    std::string effectPreset_ = "fire";
    ui::ListBox *effectAssets_ = nullptr, *effectLayers_ = nullptr;
    ui::Label *effectStatus_ = nullptr, *effectColor_ = nullptr;
    std::array<ui::LineEdit*, 3> effectFields_{};
    std::array<ui::Label*, 3> effectFieldLabels_{};
    ui::Button *effectSoundLoop_ = nullptr, *effectAddMesh_ = nullptr, *effectAddSound_ = nullptr;
    ui::LineEdit* effectFile_ = nullptr;
    ui::Label* effectReferenceNote_ = nullptr;
    std::array<ui::Button*, 3> effectColors_{};
    ui::Button *effectOpen_ = nullptr, *effectApply_ = nullptr, *effectUndo_ = nullptr,
               *effectRedo_ = nullptr, *effectSave_ = nullptr, *effectClose_ = nullptr, *effectDiscard_ = nullptr;
    ui::Button *effectPreviewStart_ = nullptr, *effectPreviewPause_ = nullptr, *effectPreviewStop_ = nullptr;
    std::vector<std::string> effectAssetIds_, effectLayerIds_;
    Json effectSnapshot_; ///< Last read-only command response, never a second editable recipe.
    editor_style::ToolBox* toolBox_ = nullptr;
    int buildPage_ = 0; ///< tool box page the next tabPanel() goes to
    ui::Button *apply_ = nullptr;
    int tab_ = 0;
    ui::Panel* nativeTab_ = nullptr;
    ui::Button *nativeOpen_ = nullptr, *nativeApply_ = nullptr, *nativeReset_ = nullptr;
    ui::ListBox* nativeList_ = nullptr;
    ui::Label *nativeDetail_ = nullptr, *nativeStatus_ = nullptr;
    ui::LineEdit* nativeScalar_ = nullptr;
    std::array<ui::LineEdit*, 3> nativeVector_{};
    ui::Checkbox* nativeBoolean_ = nullptr;
    editor_style::ComboBox* nativeAsset_ = nullptr;
    Json nativeFields_; ///< Validated authored inspector values, never runtime handles.
    std::string nativePlacement_;
    bool loadingNative_ = false;
    ui::Panel* geoTab_ = nullptr;
    ui::LineEdit* geoPlace_ = nullptr;
    ui::Button* geoSearch_ = nullptr;
    editor_style::ComboBox* geoMapZoom_ = nullptr;
    ui::Button* geoLoadMap_ = nullptr;
    editor_geo::GeoMapView* geoMap_ = nullptr;
    ui::Label* geoStatus_ = nullptr;
    ui::LineEdit* geoId_ = nullptr;
    editor_style::ComboBox* geoImportZoom_ = nullptr;
    ui::Button* geoImport_ = nullptr;
    ed::MapPreviewFetcher mapPreview_ = ed::defaultMapPreviewFetcher();
    double mapCenter_[2] = {12.135, 50.495}; // Plauen
    bool mapRequested_ = false;
    ui::Panel* physicsTab_ = nullptr;
    ui::Panel* colliderTab_ = nullptr;
    ui::Panel* materialTab_ = nullptr;
    ui::ComboBox* materialPreset_ = nullptr;
    ui::Label *materialTarget_=nullptr,*materialStatus_=nullptr;
    ui::Button *materialOpen_=nullptr,*materialApply_=nullptr,*materialReset_=nullptr,*materialSave_=nullptr,*materialDelete_=nullptr;
    std::array<ui::LineEdit*,2> materialFields_{};
    ui::LineEdit* materialName_=nullptr;
    std::vector<std::string> materialIds_;
    std::vector<Json> materialValues_;
    Json materialOriginal_;
    bool loadingMaterial_=false;
    ui::ComboBox* colliderShape_ = nullptr;
    ui::Label *colliderTarget_=nullptr, *colliderHint_=nullptr, *colliderStatus_=nullptr, *colliderPreviewLabel_=nullptr;
    std::array<ui::LineEdit*,6> colliderFields_{};
    ui::Button *colliderOpen_=nullptr, *colliderApply_=nullptr, *colliderReset_=nullptr;
    bool loadingCollider_=false;
    static constexpr std::array<const char*,4> colliderTypes_{"box","ball","capsule","cylinder"};
    static constexpr std::array<const char*,4> colliderNames_{"Kiste","Kugel","Kapsel","Zylinder"};
    ui::Panel* physicsDebugTab_=nullptr;
    ui::Panel* physicsCheckTab_=nullptr;
    ui::Label* checkStatus_=nullptr;
    ui::Label* checkDetail_=nullptr;
    ui::ListBox* checkIssues_=nullptr;
    std::array<ui::Button*,2> checkShow_{};
    ui::Button* checkFix_=nullptr;
    std::vector<fuhgame::runtime::PhysicsIssue> checkResults_;
    ui::Checkbox *debugColliders_=nullptr,*debugContacts_=nullptr,*debugForces_=nullptr;
    std::array<ui::Checkbox*,4> debugLayers_{};
    std::array<ui::LineEdit*,6> debugRayFields_{};
    ui::Label *debugBackend_=nullptr,*debugCounts_=nullptr,*debugForceStatus_=nullptr,*debugRayStatus_=nullptr,*debugRayTick_=nullptr;
    ui::Button* debugTrace_=nullptr;
    ed::PhysicsDebugSnapshot debugSnapshot_;
    std::optional<ed::PhysicsDebugRay> debugRay_;
    ui::ListBox* physicsBodies_ = nullptr;
    ui::Label *physicsSelection_ = nullptr, *physicsStatus_ = nullptr, *physicsShape_ = nullptr;
    ui::Button *physicsApply_ = nullptr, *physicsReset_ = nullptr;
    ui::Checkbox* physicsCcd_ = nullptr;
    std::array<ui::LineEdit*, 3> physicsFields_{};
    Json physicsBodyRows_;
    std::string physicsPlacement_;
    bool loadingPhysics_ = false;
    ui::Label* roomStats_ = nullptr;
    ui::Button *generate_ = nullptr, *reroll_ = nullptr, *clearWorld_ = nullptr;
    ui::ComboBox* worldType_ = nullptr;
    ui::ComboBox* era_ = nullptr;
    ui::LineEdit *seed_ = nullptr, *gridWidth_ = nullptr, *gridDepth_ = nullptr, *rooms_ = nullptr, *loops_ = nullptr, *cellSize_ = nullptr;
    ui::Slider *largeRooms_ = nullptr, *doors_ = nullptr;
    ui::Label *largeRoomsValue_ = nullptr, *doorsValue_ = nullptr, *worldNote_ = nullptr, *worldStats_ = nullptr;
    ui::Checkbox *furnish_ = nullptr, *ornate_ = nullptr;
    ui::ListBox* roomList_ = nullptr;
    ui::LineEdit* roomTag_ = nullptr;
    ui::Checkbox* roomEmpty_ = nullptr;
    ui::ComboBox* roomType_ = nullptr; ///< "type" (keep the generated role) or a new role
    static constexpr const char* roomTypes_[13] = {"", "hall", "chamber", "storage", "vault", "workshop", "chapel", "prison", "kitchen", "refectory", "armory", "library", "crypt"};
    ui::Button* roomSet_ = nullptr;
    int selectedRoom_ = -1;
    // Spawn rules ("Was erscheint in den Räumen?") on the rooms tab.
    ui::Button *ruleSet_ = nullptr, *ruleDelete_ = nullptr;
    ui::ListBox* ruleList_ = nullptr;
    ui::ComboBox *ruleMatch_ = nullptr, *rulePrefab_ = nullptr;
    ui::LineEdit* ruleCount_ = nullptr;
    int selectedRule_ = -1;                 ///< -1 or rules.size() = "(neue Regel)"
    // Period props ("Dinge"): era, family filter, draggable kinds, parameters.
    ui::Panel* thingsTab_ = nullptr;
    ui::ComboBox *thingEra_ = nullptr, *thingFamily_ = nullptr;
    DragListBox* thingList_ = nullptr;
    ui::LineEdit* thingSeed_ = nullptr;
    ui::Slider *thingVariation_ = nullptr, *thingWear_ = nullptr;
    ui::Label *thingVariationValue_ = nullptr, *thingWearValue_ = nullptr;
    std::vector<std::string> thingKinds_;   ///< generator key per list item
    fuhgl::render::Mesh thingPreview_;      ///< the dragged thing, drawn at the drop point
    std::string thingPreviewKey_;
    std::map<std::shared_ptr<const fuhgame::project::ModelMesh>, std::deque<fuhgl::render::Mesh>> animatedMeshes_; ///< of placed clips
    std::deque<fuhgl::render::Mesh> periodMeshes_; ///< per session period prop
    const void* periodSource_ = nullptr; std::size_t periodCount_ = 0; std::uint64_t periodStamp_ = ~0ull;
    std::vector<std::string> matchTags_, matchTypes_, prefabIds_; ///< per combo item
    static std::string ruleText(const fuhgame::project::DungeonSpawnRule& rule) {
        std::string where = !rule.tag.empty() ? "<" + rule.tag + ">" : "";
        if (!rule.roomType.empty()) where += (where.empty() ? "" : " ") + std::string(roomTypeGerman(rule.roomType));
        return std::to_string(rule.count) + "x " + rule.prefabAssetId + " in " + (where.empty() ? "allen Räumen" : where);
    }
    /// Rule fields show the selected rule (defaults for a new one).
    void refreshRuleFields() {
        const auto& world = session_.level().world;
        const bool dungeon = world && world->kind == fuhgame::project::LevelWorldKind::Dungeon;
        const auto rules = dungeon ? world->dungeon.spawnRules : std::vector<fuhgame::project::DungeonSpawnRule>{};
        const bool existing = selectedRule_ >= 0 && selectedRule_ < int(rules.size());
        fuhgame::project::DungeonSpawnRule rule;
        if (existing) rule = rules[std::size_t(selectedRule_)];
        int match = 0;
        for (std::size_t i = 0; i < matchTags_.size(); ++i)
            if (matchTags_[i] == rule.tag && matchTypes_[i] == rule.roomType) match = int(i);
        ruleMatch_->selected = match;
        const auto prefab = std::find(prefabIds_.begin(), prefabIds_.end(), rule.prefabAssetId);
        rulePrefab_->selected = prefab != prefabIds_.end() ? int(prefab - prefabIds_.begin()) : prefabIds_.empty() ? -1 : 0;
        ruleCount_->text = std::to_string(rule.count);
        const bool editable = dungeon && !session_.play().running();
        ruleMatch_->enabled = rulePrefab_->enabled = ruleCount_->enabled = ruleSet_->enabled = editable && !prefabIds_.empty();
        ruleDelete_->enabled = editable && existing;
        ruleSet_->text = existing ? "Ändern" : "Hinzufügen";
        ruleSet_->tooltip = existing ? "Ändert die gewählte Regel" : "Legt eine neue Regel an";
    }
    static Json ruleJson(const fuhgame::project::DungeonSpawnRule& rule) {
        auto item = objectJson();
        item.obj["tag"] = rule.tag.empty() ? Json{} : stringJson(rule.tag);
        item.obj["roomType"] = rule.roomType.empty() ? Json{} : stringJson(rule.roomType);
        item.obj["prefabAsset"] = stringJson(rule.prefabAssetId);
        Json count; count.type = Json::Type::Number; count.number = rule.count;
        item.obj["count"] = count;
        return item;
    }
    /// Add, replace (Set) or delete one rule: the whole list goes to
    /// dungeon_spawn_rules as one undo step.
    void applyRule(bool remove) {
        const auto& world = session_.level().world;
        if (!world || world->kind != fuhgame::project::LevelWorldKind::Dungeon) return;
        auto rules = world->dungeon.spawnRules;
        const bool existing = selectedRule_ >= 0 && selectedRule_ < int(rules.size());
        if (remove) {
            if (!existing) return;
            rules.erase(rules.begin() + selectedRule_);
        } else {
            const int match = ruleMatch_->selected.get(), prefab = rulePrefab_->selected.get();
            Json count;
            if (!io::parseJson(ruleCount_->text.get(), count) || !count.isNumber() || std::trunc(count.number) != count.number ||
                count.number < 1 || count.number > 4) { say("Bitte bei \"Stück\" eine Zahl von 1 bis 4 eintragen."); return; }
            if (match < 0 || match >= int(matchTags_.size()) || prefab < 0 || prefab >= int(prefabIds_.size())) return;
            fuhgame::project::DungeonSpawnRule rule{matchTags_[std::size_t(match)], matchTypes_[std::size_t(match)],
                                                    prefabIds_[std::size_t(prefab)], int(count.number)};
            if (existing) rules[std::size_t(selectedRule_)] = rule;
            else { rules.push_back(rule); selectedRule_ = int(rules.size()) - 1; }
        }
        auto args = objectJson();
        Json list; list.type = Json::Type::Array;
        for (const auto& rule : rules) list.arr.push_back(ruleJson(rule));
        args.obj["rules"] = list;
        invoke("dungeon_spawn_rules", args);
    }
    /// Override fields show the selected room's current override.
    void refreshRoomOverride() {
        const auto content = session_.dungeon();
        const auto& world = session_.level().world;
        const bool valid = content && selectedRoom_ >= 0 && selectedRoom_ < int(content->level.rooms.size());
        roomTag_->enabled = roomEmpty_->enabled = roomSet_->enabled = valid && !session_.play().running();
        // Entrance and exit keep their role.
        roomType_->enabled = valid && !session_.play().running() && unsigned(selectedRoom_) != content->level.entrance &&
                             unsigned(selectedRoom_) != content->level.exit;
        std::string tag, type; bool empty = false;
        if (valid && world)
            for (const auto& o : world->dungeon.roomOverrides)
                if (int(o.room) == selectedRoom_) { tag = o.tag; empty = o.clearProps; type = o.type; }
        roomTag_->text = tag; roomEmpty_->checked = empty;
        roomType_->selected = int(std::find(std::begin(roomTypes_), std::end(roomTypes_), type) - std::begin(roomTypes_)) % 13;
    }
    void applyRoomOverride() {
        if (selectedRoom_ < 0) return;
        auto args = objectJson();
        Json room; room.type = Json::Type::Number; room.number = selectedRoom_;
        args.obj["room"] = room;
        args.obj["tag"] = roomTag_->text.get().empty() ? Json{} : stringJson(roomTag_->text.get());
        Json empty; empty.type = Json::Type::Bool; empty.boolean = roomEmpty_->checked.get();
        args.obj["clearProps"] = empty;
        if (roomType_->enabled) {
            const int type = std::clamp(roomType_->selected.get(), 0, 5);
            args.obj["type"] = type == 0 ? Json{} : stringJson(roomTypes_[type]);
        }
        invoke("dungeon_room_override", args);
    }
    static constexpr const char* eras_[3] = {"medieval", "antique", "modern"};
    /// German names of the generator's room types (same order as DungeonRoomType).
    static const char* roomTypeGerman(const std::string& type) {
        static const std::pair<const char*, const char*> names[] = {{"entrance","Eingang"}, {"exit","Ausgang"}, {"hall","Halle"},
            {"chamber","Kammer"}, {"storage","Lager"}, {"vault","Schatzkammer"}, {"workshop","Werkstatt"},
            {"chapel","Kapelle"}, {"prison","Kerker"}, {"kitchen","Küche"}, {"refectory","Speisesaal"}, {"armory","Waffenkammer"},
            {"library","Bibliothek"}, {"crypt","Grabkammer"}};
        for (const auto& n : names) if (type == n.first) return n.second;
        return "?";
    }
    ui::Panel& tabPanel(const std::string& title) {
        // Reference rect 282x508: the panel's ReferenceLayout scales from it to the page size.
        auto& p = toolBox_->page(std::size_t(buildPage_)).add<editor_style::Panel>();
        p.rect = {0, 0, 282, 508}; p.title = title; p.titleBarHeight = 25; p.padding = 8; p.clipContent = true;
        return p;
    }
    void showTab(int index) {
        view_->cancelGesture();
        if (index != 7 && session_.effectPreview().open()) {
            Json response; std::string error;
            session_.call("effect_preview_stop", objectJson(), response, error);
        }
        tab_ = index;
        sceneTab_->visible = index == 11;
        if (index == 11) scenes_.refresh(!session_.play().running()); else scenes_.hide();
        nativeTab_->visible = false;
        objectTab_->visible = index == 0; generator_->visible = index == 1; roomsTab_->visible = index == 2;
        thingsTab_->visible = index == 3; gameTab_->visible = index == 4;
        physicsTab_->visible = index == 5;
        geoTab_->visible = index == 6;
        effectTab_->visible = index == 7;
        meshTab_->visible = index == 8; meshMarksTab_->visible = false;
        if (index == 8) refreshMeshTab();
        soundTab_->visible = index == 9;
        if (index == 9) refreshSoundTab();
        questTab_->visible = index == 10;
        showOverview(false);
        showQuestGraph(false);
        conditionTab_->visible = false;
        predicateTab_->visible = factTab_->visible = false;
        if (index == 10) refreshQuestTab();
        effectCreateTab_->visible = false;
        effectStructureTab_->visible = false;
        effectTimelineTab_->visible = false;
        effectCurveTab_->visible = false;
        effectBurstTab_->visible = false;
        effectRibbonTab_->visible = false;
        effectReferenceTab_->visible = false;
        if (index == 7) refreshEffectTab();
        if (index == 6) refreshGeoTab();
        colliderTab_->visible = false;
        materialTab_->visible = false;
        physicsDebugTab_->visible = false;
        physicsCheckTab_->visible = false;
        if (index == 5) refreshPhysics();
        jointTab_->visible = false;
        jointGeometryTab_->visible = false;
        servoTab_->visible = false;
        breakTab_->visible = false;
        if (logicTab_) logicTab_->visible = false;
        toolBox_->setCurrent(index);
        if(help_) updateTools();
    }
    // Quest inspector: list-based first authoring surface. Every edit delegates
    // to the exact same Session command as MCP; only selection lives in the UI.
    void buildQuestTab() {
        auto& pane=tabPanel("QUESTS BEARBEITEN"); questTab_=&pane;
        auto list=[&](float y,float h) -> ui::ListBox* {
            auto& box=pane.add<ui::ListBox>(); box.rect={0,y,266,h}; box.itemHeight=21; box.fontScale=1.f; return &box;
        };
        auto field=[&](float x,float y,float w,const char* hint) -> ui::LineEdit* {
            auto& input=pane.add<ui::LineEdit>(); input.rect={x,y,w,26}; input.placeholder=hint;
            input.maxLength=64; input.selectAllOnFocus=true; return &input;
        };
        questAssets_=list(0,44);
        questOpen_=&button(pane,{0,47,266,25},"Quest öffnen",[this] {
            auto args=objectJson(); args.obj["asset"]=stringJson(questId(questAssets_,questAssetIds_)); invoke("quest_open",args);
        });
        questNewId_=field(0,76,130,"Neue Quest-ID");
        questCreate_=&button(pane,{136,76,130,26},"Quest anlegen",[this] {
            const auto id=questNewId_->text.get();
            auto args=objectJson(); args.obj["id"]=stringJson(id);
            if (!invoke("quest_create",args) || !command("project_save")) return;
            questNewId_->text=std::string{};
            args=objectJson(); args.obj["asset"]=stringJson(id); invoke("quest_open",args);
        });
        questCreate_->tooltip="Erstellt Start und Complete, speichert die neue Asset-Registrierung und öffnet die Quest. Nur bei gespeichertem Projekt.";
        questStatus_=&addLabel(pane,{0,105,156,18},"Keine Quest geöffnet",1.f);
        addLabel(pane,{0,125,266,18},"Knoten (ID / Typ)",1.f);
        questNodes_=list(144,65);
        questFieldLabel_=&addLabel(pane,{0,212,266,18},"Knoten auswählen",1.f);
        questField_=field(0,231,130,"Wert");
        questApply_=&button(pane,{136,231,130,26},"Wert übernehmen",[this] {
            Json args;
            if (editor_quest::fieldEdit(questGraph(),questId(questNodes_,questNodeIds_),questField_->text.get(),args))
                invoke("quest_batch",args);
            else say("Gültige Tickzahl (1–1000000) oder ID einer booleschen Deklaration eingeben.");
        });
        addLabel(pane,{0,261,266,18},"Verbindungen (Quelle > Ziel)",1.f);
        questEdges_=list(280,44);
        questWait_=&button(pane,{0,327,86,25},"+ Warten",[this]{ insertQuestNode("wait-ticks"); });
        questObjective_=&button(pane,{90,327,86,25},"+ Ziel",[this]{ insertQuestNode("objective"); });
        questBranch_=&button(pane,{180,327,86,25},"+ Zweig",[this]{ insertQuestNode("branch"); });
        questWait_->tooltip="Fügt einen 60-Tick-Warteknoten in die gewählte Verbindung ein.";
        questObjective_->tooltip="Fügt ein Ziel mit Erfolgspfad und explizitem Fehlschlag-Ende ein.";
        questBranch_->tooltip="Fügt eine boolesche Verzweigung mit neuer lokaler Variable (true) und Fail-Ende ein.";
        questConnect_=&button(pane,{0,355,130,25},"Ziel verbinden",[this] {
            Json args;
            if (editor_quest::retarget(questGraph(),questId(questEdges_,questEdgeIds_),questId(questNodes_,questNodeIds_),args))
                invoke("quest_batch",args);
        });
        questConnect_->tooltip="Verbindet die ausgewählte Kante mit dem ausgewählten Knoten. Ungültige Graphen werden abgelehnt.";
        questRemove_=&button(pane,{136,355,130,25},"Warten entfernen",[this] {
            Json args;
            if (editor_quest::removeWait(questGraph(),questId(questNodes_,questNodeIds_),args)) invoke("quest_batch",args);
        });
        questUndo_=&button(pane,{0,383,86,25},"Quest Undo",[this]{ invoke("quest_undo",objectJson()); });
        questRedo_=&button(pane,{90,383,86,25},"Quest Redo",[this]{ invoke("quest_redo",objectJson()); });
        questValidate_=&button(pane,{180,383,86,25},"Prüfen",[this]{ invoke("quest_validate",objectJson()); });
        questSave_=&button(pane,{0,411,86,25},"Quest Save",[this]{ invoke("quest_save",objectJson()); });
        questClose_=&button(pane,{90,411,86,25},"Quest zu",[this]{ closeQuest(false); });
        questDiscard_=&button(pane,{180,411,86,25},"Verwerfen",[this]{ closeQuest(true); });
        questDiscard_->tooltip="Schließt die Quest und verwirft ausdrücklich alle ungespeicherten Quest-Änderungen.";
        questGuard_=&button(pane,{0,439,130,25},"+ Guard",[this]{ insertQuestNode("guard"); });
        questGuard_->tooltip="Fügt einen Guard mit wahr-, falsch- und Fehlerpfad ein.";
        questCondition_=&button(pane,{136,439,130,25},"Bedingung öffnen",[this]{ openConditionTab(); });
        questGraph_=&button(pane,{160,103,106,21},"Graph öffnen",[this]{ openQuestGraph(); });
        button(pane,{0,467,266,25},"Regeln und Übersicht",[this]{ openQuestOverview(); })
            .tooltip="Was startet von selbst, welche Quest hängt von welcher ab? Dazu Vorlagen für neue Quests.";
        questGraph_->tooltip="Zeigt die Quest als Graph über der 3D-Ansicht, mit Formular und Testlauf.";
        questAssets_->selected.onChanged().connect([this]{ if (!refreshing_) refreshQuestControls(); });
        questNodes_->selected.onChanged().connect([this]{ if (!refreshing_) refreshQuestControls(); });
        questEdges_->selected.onChanged().connect([this]{ if (!refreshing_) refreshQuestControls(); });
    }
    /// QE-12: all quests together. Left the whole game as a picture, right its
    /// automatic starts, the ties between quests and a start for new ones.
    void buildQuestOverview() {
        auto& pane=tabPanel("QUESTS IM ÜBERBLICK"); overviewTab_=&pane;
        overview_=&viewPanel_->add<editor_quest::GraphView>();
        overview_->visible=false;
        overview_->caption="Ein Pfeil heißt: löst aus oder verändert.";
        overview_->nodeChosen=[this](const std::string& id){ overview_->selectedNode=id; overview_->selectedEdge.clear(); fillOverviewLists(); };
        overview_->edgeChosen=[this](const std::string& id){ overview_->selectedEdge=id; };
        const auto list=[&](float y,float height) {
            auto& box=pane.add<ui::ListBox>(); box.rect={0,y,266,height};
            box.itemHeight=19; box.fontScale=1.f; return &box;
        };
        const auto choice=[&](ui::Rect rect) {
            auto& box=pane.add<editor_style::ComboBox>(); box.rect=rect; box.fontScale=1.f; box.maxVisibleItems=10; return &box;
        };
        button(pane,{0,0,130,25},"Zurück zu Quests",[this]{ closeQuestOverview(); });
        overviewOpen_=&button(pane,{136,0,130,25},"Quest zeigen",[this]{ openFromOverview(overview_->selectedNode); });
        overviewOpen_->tooltip="Öffnet die gewählte Quest als Graph.";
        addLabel(pane,{0,30,266,18},"Startet von selbst:",1.f);
        overviewRules_=list(49,82);
        const auto tell=[this](const ui::ListBox& box) { // the whole sentence: the lists are narrow
            const int row=box.selected.get();
            if (!refreshing_ && row>=0 && std::size_t(row)<box.items.size()) overview_->caption=box.items[std::size_t(row)];
        };
        overviewRules_->selected.onChanged().connect([this,tell]{ tell(*overviewRules_); });
        overviewRules_->activated.connect([this]{ openRule(); });
        overviewRule_=&button(pane,{0,134,266,25},"Regel bearbeiten",[this]{ openRule(); });
        overviewRule_->tooltip="Öffnet den Startknoten dieser Quest: Ereignis, Bedingung, einmal oder immer wieder.";
        overviewTies_=&addLabel(pane,{0,164,266,18},"Zusammenhänge:",1.f);
        overviewLinks_=list(183,101);
        overviewLinks_->selected.onChanged().connect([this,tell]{ tell(*overviewLinks_); });
        addLabel(pane,{0,290,80,18},"Neue Quest",1.f);
        overviewId_=&pane.add<ui::LineEdit>(); overviewId_->rect={90,287,176,25}; overviewId_->maxLength=64; overviewId_->fontScale=1.f;
        overviewId_->placeholder="Name, z. B. suche"; overviewId_->tooltip="Kleine Buchstaben, Ziffern und Bindestriche.";
        overviewTemplate_=choice({0,316,266,25});
        overviewCreate_=&button(pane,{0,344,266,25},"Aus Vorlage anlegen",[this] {
            const int row=overviewTemplate_->selected.get();
            if (row<0 || std::size_t(row)>=overviewTemplateIds_.size()) return;
            auto args=objectJson(); args.obj["template"]=stringJson(overviewTemplateIds_[std::size_t(row)]);
            createFromOverview(std::move(args),"");
        });
        addLabel(pane,{0,376,266,18},"Oder als Regel: Wenn ... dann ...",1.f);
        overviewEvent_=choice({0,395,266,25});
        overviewAction_=choice({0,423,266,25});
        overviewOnce_=&pane.add<ui::Checkbox>(); overviewOnce_->rect={0,452,100,24}; overviewOnce_->label="Nur einmal"; overviewOnce_->fontScale=1.f; overviewOnce_->checked=true;
        overviewAddRule_=&button(pane,{104,452,162,25},"Regel anlegen",[this] {
            const int event=overviewEvent_->selected.get(), action=overviewAction_->selected.get();
            if (event<0 || std::size_t(event)>=overviewEventIds_.size()) return;
            auto args=objectJson(); args.obj["event"]=stringJson(overviewEventIds_[std::size_t(event)]);
            if (action>0 && std::size_t(action)<=overviewActionIds_.size()) args.obj["action"]=stringJson(overviewActionIds_[std::size_t(action-1)]);
            Json once; once.type=Json::Type::Bool; once.boolean=overviewOnce_->checked.get(); args.obj["once"]=once;
            createFromOverview(std::move(args),"start");
        });
        overviewAddRule_->tooltip="Legt eine kleine Quest an, die nur diese Regel enthält. Genaueres trägst du danach im Graphen ein.";
    }
    void createFromOverview(Json args,const std::string& node) {
        const auto id=overviewId_->text.get();
        args.obj["id"]=stringJson(id);
        if (!invoke("quest_create",args) || !command("project_save")) return;
        overviewId_->text=std::string{};
        openFromOverview(id,node);
    }
    void openRule() {
        const int row=overviewRules_->selected.get();
        const auto& rules=overviewState_.at("rules").arr;
        if (row>=0 && std::size_t(row)<rules.size()) {
            const auto quest=rules[std::size_t(row)].at("quest").str;
            openFromOverview(quest,"start");
        }
    }
    void openFromOverview(const std::string& id,const std::string& node=std::string{}) {
        if (id.empty()) return;
        if (questSnapshot_.at("asset").str!=id) {
            auto args=objectJson(); args.obj["asset"]=stringJson(id);
            if (!invoke("quest_open",args)) return; // an unsaved quest stays open, the message says so
        }
        showOverview(false); openQuestGraph();
        if (node.empty()) return;
        questPanel_.view().nodeChosen(node);
        questPanel_.chooseField("quest.triggers.0.event.id");
    }
    void showOverview(bool on) {
        overviewTab_->visible=overview_->visible=on;
        treePanel_->visible=assetsPanel_->visible=!on;
        for (auto* control : {resetView_, focusView_, zoomIn_, zoomOut_}) control->visible=!on;
    }
    void openQuestOverview() { questTab_->visible=false; showOverview(true); toolBox_->page(10).scrollY=0.f; refreshOverview(); overview_->fit(); }
    void closeQuestOverview() { showOverview(false); questTab_->visible=true; refreshQuestTab(); }
    void refreshOverview() {
        Json state, choices; std::string error;
        overviewState_={};
        if (session_.call("quest_overview",objectJson(),state,error)) overviewState_=std::move(state);
        else say("Die Quests lassen sich nicht lesen: "+error);
        overview_->show(overviewState_.at("picture"),overviewState_.at("places"));
        overview_->warned.clear();
        for (const auto& id : overviewState_.at("unstarted").arr) overview_->warned.insert(id.str);
        const auto keep=[](ui::ComboBox& box,std::vector<std::string> items,int first) {
            const int row=box.selected.get();
            box.items=std::move(items);
            box.selected=box.items.empty()?-1:row>=0 && row<int(box.items.size())?row:std::min(first,int(box.items.size())-1);
        };
        if (session_.call("quest_templates",objectJson(),choices,error)) {
            std::vector<std::string> names, events, actions{"dann: nur die Quest starten"};
            overviewTemplateIds_.clear(); overviewEventIds_.clear(); overviewActionIds_.clear();
            for (const auto& item : choices.at("templates").arr) { overviewTemplateIds_.push_back(item.at("id").str); names.push_back(item.at("name").str); }
            for (const auto& item : choices.at("events").arr) { overviewEventIds_.push_back(item.str); events.push_back("Wenn: "+item.str); }
            for (const auto& item : choices.at("actions").arr) { overviewActionIds_.push_back(item.str); actions.push_back("dann: "+item.str); }
            keep(*overviewTemplate_,std::move(names),1); keep(*overviewEvent_,std::move(events),0); keep(*overviewAction_,std::move(actions),0);
        }
        const bool editable=!session_.play().running() && !session_.dirty() && !session_.manifest().game.empty();
        overviewCreate_->enabled=overviewAddRule_->enabled=overviewId_->enabled=editable;
        fillOverviewLists();
    }
    void fillOverviewLists() {
        const auto& chosen=overview_->selectedNode;
        overviewRules_->items.clear();
        for (const auto& rule : overviewState_.at("rules").arr) overviewRules_->items.push_back(rule.at("text").str);
        if (overviewRules_->items.empty()) overviewRules_->selected=-1;
        else if (overviewRules_->selected.get()<0 || overviewRules_->selected.get()>=int(overviewRules_->items.size())) overviewRules_->selected=0;
        overviewRule_->enabled=!overviewRules_->items.empty() && !session_.play().running();
        overviewOpen_->enabled=!chosen.empty() && !session_.play().running();
        overviewTies_->text=chosen.empty()?"Zusammenhänge:":"Zusammenhänge von "+chosen+":";
        overviewLinks_->items.clear();
        for (const auto& link : overviewState_.at("links").arr) {
            const auto& from=link.at("from").str; const auto& to=link.at("to").str; const auto& kind=link.at("kind").str; const auto& via=link.at("via").str;
            if (!chosen.empty() && from!=chosen && to!=chosen) continue;
            overviewLinks_->items.push_back(kind=="subquest"?from+" enthält "+to:kind=="event"?from+" meldet "+via+" an "+to:
                kind=="ending"?to+" wartet auf das Ende von "+from:kind=="state"?to+" fragt nach "+from:from+" ändert "+via+" für "+to);
        }
        for (const auto& id : overviewState_.at("unstarted").arr)
            if (chosen.empty() || id.str==chosen) overviewLinks_->items.push_back(id.str+": nichts startet diese Quest");
    }
    ui::Panel* overviewTab_ = nullptr;
    editor_quest::GraphView* overview_ = nullptr;
    ui::ListBox *overviewRules_ = nullptr, *overviewLinks_ = nullptr;
    ui::Label* overviewTies_ = nullptr;
    ui::LineEdit* overviewId_ = nullptr;
    ui::ComboBox *overviewTemplate_ = nullptr, *overviewEvent_ = nullptr, *overviewAction_ = nullptr;
    ui::Checkbox* overviewOnce_ = nullptr;
    ui::Button *overviewOpen_ = nullptr, *overviewRule_ = nullptr, *overviewCreate_ = nullptr, *overviewAddRule_ = nullptr;
    std::vector<std::string> overviewTemplateIds_, overviewEventIds_, overviewActionIds_;
    Json overviewState_;
    void buildQuestGraph() {
        auto& pane=tabPanel("QUEST-GRAPH");
        auto& run=panel({12,68,250,542},"TESTLAUF"); questRun_=&run;
        auto& view=viewPanel_->add<editor_quest::GraphView>();
        questPanel_.build(pane,run,view,{
            [this](const std::string& tool,const Json& args){ return invoke(tool,args); },
            [this](const std::string& tool,const Json& args,Json& result){ std::string error; const bool ok=session_.call(tool,args,result,error); if (!ok) say(error); return ok; },
            [this]{ closeQuestGraph(); },
            [this](const std::string& node,const std::string& field){ openConditionTab(node,field); }});
        editor_style::adaptPanel(run,uiRoot,1.3f,true);
    }
    const Json& questGraph() const { return questSnapshot_.at("definition"); }
    static std::string questId(const ui::ListBox* list,const std::vector<std::string>& ids) {
        const int row=list->selected.get();
        return row>=0 && row<int(ids.size()) ? ids[std::size_t(row)] : std::string{};
    }
    static void questSelect(ui::ListBox* list,const std::vector<std::string>& ids,const std::string& id) {
        const auto found=std::find(ids.begin(),ids.end(),id);
        list->selected=ids.empty()?-1:found==ids.end()?0:int(found-ids.begin());
    }
    void closeQuest(bool discard) {
        auto args=objectJson(); Json flag; flag.type=Json::Type::Bool; flag.boolean=discard;
        args.obj["discard"]=flag; invoke("quest_close",args);
    }
    void insertQuestNode(const std::string& kind) {
        Json args;
        if (editor_quest::insert(questGraph(),questId(questEdges_,questEdgeIds_),kind,args))
            invoke("quest_batch",args);
    }
    void refreshQuestTab() {
        const bool previous=refreshing_; refreshing_=true;
        const auto asset=questId(questAssets_,questAssetIds_), node=questId(questNodes_,questNodeIds_),
                   edge=questId(questEdges_,questEdgeIds_), oldDraft=questSnapshot_.at("asset").str;
        questAssets_->items.clear(); questAssetIds_.clear();
        Json assets; std::string error;
        if (session_.call("quest_list",objectJson(),assets,error)) for (const auto& entry : assets.arr) {
            questAssetIds_.push_back(entry.at("id").str); questAssets_->items.push_back(entry.at("id").str);
        }
        questSnapshot_={}; Json snapshot;
        if (session_.call("quest_inspect",objectJson(),snapshot,error)) questSnapshot_=std::move(snapshot);
        const auto current=questSnapshot_.at("asset").str;
        questSelect(questAssets_,questAssetIds_,current!=oldDraft && !current.empty()?current:asset);
        questNodes_->items.clear(); questNodeIds_.clear();
        for (const auto& entry : questGraph().at("nodes").arr) {
            questNodeIds_.push_back(entry.at("id").str);
            questNodes_->items.push_back(entry.at("id").str+" / "+entry.at("kind").str);
        }
        questEdges_->items.clear(); questEdgeIds_.clear();
        for (const auto& entry : questGraph().at("edges").arr) {
            questEdgeIds_.push_back(entry.at("id").str);
            const auto& from=entry.at("from"); const auto& to=entry.at("to");
            questEdges_->items.push_back(from.at("node").str+"."+from.at("port").str+" > "+to.at("node").str+"."+to.at("port").str);
        }
        questSelect(questNodes_,questNodeIds_,oldDraft==current?node:std::string{});
        questSelect(questEdges_,questEdgeIds_,oldDraft==current?edge:std::string{});
        refreshQuestControls(); refreshing_=previous;
        questGraph_->enabled=!current.empty();
        if (questPanel_.visible()) { if (current.empty()) closeQuestGraph(); else questPanel_.refresh(questSnapshot_,!session_.play().running()); }
    }
    void refreshQuestControls() {
        const bool editable=!session_.play().running();
        const auto id=questSnapshot_.at("asset").str;
        const bool opened=!id.empty(), dirty=questSnapshot_.at("dirty").asBool();
        const auto nodeId=questId(questNodes_,questNodeIds_), edgeId=questId(questEdges_,questEdgeIds_);
        const auto* node=editor_quest::find(questGraph().at("nodes"),nodeId);
        const auto kind=node?node->at("kind").str:std::string{};
        questStatus_->text=opened?id+(dirty?" (ungespeichert)":" (gespeichert)"):"Keine Quest geöffnet";
        questOpen_->enabled=editable && !dirty && !questId(questAssets_,questAssetIds_).empty();
        questCreate_->enabled=questNewId_->enabled=editable && !session_.dirty() && !session_.manifest().game.empty();
        questField_->enabled=questApply_->enabled=editable && (kind=="wait-ticks" || kind=="branch");
        questFieldLabel_->text=kind=="wait-ticks"?"Wartezeit (Ticks)":kind=="branch"?"Boolesche Variable (ID)":node?"Typ: "+kind:"Knoten auswählen";
        questField_->text=kind=="wait-ticks"?numberText(node->at("ticks").number):kind=="branch"?node->at("variable").str:std::string{};
        questWait_->enabled=questObjective_->enabled=questBranch_->enabled=questGuard_->enabled=editable && !edgeId.empty();
        questCondition_->enabled=editable && kind=="guard";
        questConnect_->enabled=editable && !edgeId.empty() && node && kind!="start";
        Json removal;
        questRemove_->enabled=editable && editor_quest::removeWait(questGraph(),nodeId,removal);
        questUndo_->enabled=editable && questSnapshot_.at("canUndo").asBool();
        questRedo_->enabled=editable && questSnapshot_.at("canRedo").asBool();
        questSave_->enabled=editable && dirty; questValidate_->enabled=opened;
        questClose_->enabled=editable && opened && !dirty; questDiscard_->enabled=editable && dirty;
    }
    // Condition inspector uses the existing QuestDraft and asset-local history.
    // The only retained UI state is the selected guard and temporary tree path.
    void buildConditionTab() {
        auto& pane=tabPanel("BEDINGUNGEN"); conditionTab_=&pane;
        button(pane,{0,0,266,25},"Zurück zu Quests",[this]{ leaveConditionTab(); });
        conditionStatus_=&addLabel(pane,{0,28,266,18},"",1.f);
        conditionTree_=&pane.add<ui::ListBox>(); conditionTree_->rect={0,48,266,88};
        conditionTree_->itemHeight=21; conditionTree_->fontScale=1.f;
        using Edit=editor_condition::Edit;
        conditionAnd_=&button(pane,{0,140,86,25},"UND bilden",[this]{ editCondition(Edit::And); });
        conditionOr_=&button(pane,{90,140,86,25},"ODER bilden",[this]{ editCondition(Edit::Or); });
        conditionNot_=&button(pane,{180,140,86,25},"NICHT",[this]{ editCondition(Edit::Not); });
        conditionAppend_=&button(pane,{0,168,130,25},"+ Kind",[this]{ editCondition(Edit::Append); });
        conditionRemove_=&button(pane,{136,168,130,25},"Kind entfernen",[this]{ editCondition(Edit::Remove); });
        conditionCompare_=&button(pane,{0,196,130,25},"Als Vergleich",[this]{
            editCondition(Edit::Replace,editor_quest::constantCondition());
        });
        conditionStatusLeaf_=&button(pane,{136,196,130,25},"Als Status",[this]{
            Json leaf;
            if (editor_condition::status("fact:narrative|boolean|game|||||ready","value",leaf))
                editCondition(Edit::Replace,leaf);
        });
        conditionCompare_->tooltip=conditionStatusLeaf_->tooltip="Ersetzt den markierten Teilbaum ausdrücklich durch ein neues Blatt.";
        addLabel(pane,{0,224,130,18},"Datentyp",1.f);
        addLabel(pane,{136,224,130,18},"Operator / Status",1.f);
        conditionType_=&pane.add<editor_style::ComboBox>(); conditionType_->rect={0,243,130,26};
        conditionType_->items={"boolean","integer","number","string","asset-id"}; conditionType_->maxVisibleItems=5;
        conditionOperator_=&pane.add<editor_style::ComboBox>(); conditionOperator_->rect={136,243,130,26};
        conditionOperator_->maxVisibleItems=6;
        conditionLeftLabel_=&addLabel(pane,{0,272,266,18},"Linker Operand",1.f);
        conditionLeft_=&pane.add<ui::LineEdit>(); conditionLeft_->rect={0,291,190,26};
        conditionFactLeft_=&button(pane,{196,291,70,26},"Fakt links",[this]{ openFactTab(FactTarget::Left); });
        conditionRightLabel_=&addLabel(pane,{0,320,266,18},"Rechter Operand",1.f);
        conditionRight_=&pane.add<ui::LineEdit>(); conditionRight_->rect={0,339,190,26};
        conditionFactRight_=&button(pane,{196,339,70,26},"Fakt rechts",[this]{ openFactTab(FactTarget::Right); });
        for (auto* field:{conditionLeft_,conditionRight_}) {
            field->maxLength=4096; field->selectAllOnFocus=true;
            field->tooltip="Literal (true, Zahl oder Zeichenkette in Anführungszeichen) oder fact:namespace|query|scope|id|level|placement|owner|subject. Leere Felder beibehalten.";
        }
        conditionApply_=&button(pane,{0,369,266,25},"Bedingung übernehmen",[this]{ applyConditionFields(); });
        conditionUndo_=&button(pane,{0,397,130,25},"Bedingung Undo",[this]{ invoke("quest_undo",objectJson()); });
        conditionRedo_=&button(pane,{136,397,130,25},"Bedingung Redo",[this]{ invoke("quest_redo",objectJson()); });
        button(pane,{0,425,130,25},"Guard prüfen",[this]{ invoke("quest_validate",objectJson()); });
        conditionSave_=&button(pane,{136,425,130,25},"Guard speichern",[this]{ invoke("quest_save",objectJson()); });
        conditionPredicate_=&button(pane,{0,453,266,25},"Prädikat wählen",[this]{ openPredicateTab(); });
        conditionTree_->selected.onChanged().connect([this]{ if (!refreshing_) refreshConditionFields(); });
        conditionTab_->visible=false;
    }
    const Json* conditionRoot() {
        const auto* document=editor_condition::document(questSnapshot_.obj["definition"],conditionGuardId_,conditionField_);
        return document?document->find("root"):nullptr;
    }
    editor_condition::Path conditionPath() const {
        const auto row=conditionTree_->selected.get();
        return row>=0 && row<int(conditionRows_.size())?conditionRows_[std::size_t(row)].path:editor_condition::Path{};
    }
    const Json* selectedCondition() {
        const auto* root=conditionRoot();
        return root?editor_condition::at(*root,conditionPath()):nullptr;
    }
    void openConditionTab() { openConditionTab(questId(questNodes_,questNodeIds_),"condition"); }
    void openConditionTab(const std::string& node,const std::string& field) {
        conditionAsset_=questSnapshot_.at("asset").str;
        conditionGuardId_=node; conditionField_=field; fromGraph_=questPanel_.visible();
        if (!conditionRoot()) return;
        conditionRows_.clear();
        Json catalog; std::string error;
        predicateCatalog_={}; factCatalog_={};
        if (session_.call("quest_node_catalog",objectJson(),catalog,error)) {
            for (const auto& descriptor:catalog.arr) if (descriptor.at("kind").str=="guard") {
                predicateCatalog_=descriptor.at("predicates"); factCatalog_=descriptor.at("facts"); break;
            }
        } else say(error);
        questTab_->visible=false; showQuestGraph(false); conditionTab_->visible=true;
        toolBox_->page(10).scrollY=0.f;
        refreshConditionTab();
    }
    void leaveConditionTab() {
        if (!fromGraph_) { showTab(10); return; }
        conditionTab_->visible=false; showQuestGraph(true); refreshQuestTab();
    }
    /// The graph takes the 3D view, its test run the scene column.
    void showQuestGraph(bool on) {
        questPanel_.show(on);
        treePanel_->visible=assetsPanel_->visible=!on;
        for (auto* control : {resetView_, focusView_, zoomIn_, zoomOut_}) control->visible=!on;
    }
    void openQuestGraph() { questTab_->visible=false; showQuestGraph(true); toolBox_->page(10).scrollY=0.f; refreshQuestTab(); }
    void closeQuestGraph() { showQuestGraph(false); questTab_->visible=true; refreshQuestTab(); }
    void refreshConditionTab() {
        const auto* root=conditionRoot();
        if (!root || conditionAsset_!=questSnapshot_.at("asset").str) {
            leaveConditionTab(); return;
        }
        const auto oldPath=conditionPath();
        const bool previous=refreshing_; refreshing_=true;
        conditionRows_=editor_condition::rows(*root); conditionTree_->items.clear();
        int selected=0;
        for (std::size_t row=0;row<conditionRows_.size();++row) {
            conditionTree_->items.push_back(conditionRows_[row].label);
            if (conditionRows_[row].path==oldPath) selected=int(row);
        }
        conditionTree_->selected=selected;
        refreshConditionFields();
        refreshing_=previous;
    }
    static void selectConditionToken(ui::ComboBox* box,const std::string& token) {
        const auto found=std::find(box->items.begin(),box->items.end(),token);
        box->selected=found==box->items.end()?0:int(found-box->items.begin());
    }
    static std::string conditionToken(const ui::ComboBox* box) {
        const auto index=box->selected.get();
        return index>=0 && index<int(box->items.size())?box->items[std::size_t(index)]:std::string{};
    }
    void refreshConditionFields() {
        const auto* selected=selectedCondition();
        const auto kind=selected?selected->at("kind").str:std::string{};
        const bool editable=selected && !session_.play().running();
        const bool compare=kind=="compare", status=kind=="status";
        conditionStatus_->text=conditionGuardId_+(questSnapshot_.at("dirty").asBool()?" (ungespeichert)":" (gespeichert)");
        conditionType_->enabled=editable && compare;
        conditionOperator_->enabled=conditionLeft_->enabled=conditionApply_->enabled=editable && (compare || status);
        conditionRight_->enabled=editable && compare;
        conditionFactLeft_->enabled=editable && (compare || status);
        conditionFactRight_->enabled=editable && compare;
        conditionPredicate_->enabled=editable && !predicateCatalog_.arr.empty();
        conditionLeftLabel_->text=status?"Exakte Faktadresse":compare?"Linker Operand":"Kein editierbares Blatt";
        conditionRightLabel_->text=compare?"Rechter Operand":kind=="predicate"?"Prädikat wählen zum Bearbeiten":"";
        conditionOperator_->items=status?std::vector<std::string>{"value","unknown","unloaded","destroyed","unavailable"}:
            std::vector<std::string>{"eq","ne","lt","le","gt","ge"};
        selectConditionToken(conditionType_,compare?selected->at("type").str:"boolean");
        selectConditionToken(conditionOperator_,status?selected->at("expected").str:compare?selected->at("operator").str:"eq");
        conditionLeft_->text=compare?editor_condition::operandText(selected->at("left")):
            status?editor_condition::factText(selected->at("fact")):std::string{};
        conditionRight_->text=compare?editor_condition::operandText(selected->at("right")):std::string{};
        conditionAnd_->enabled=conditionOr_->enabled=conditionNot_->enabled=conditionCompare_->enabled=conditionStatusLeaf_->enabled=editable;
        conditionAppend_->enabled=editable && (kind=="all" || kind=="any");
        auto parentPath=conditionPath(); const auto* root=conditionRoot();
        const Json* parent=nullptr;
        if (root && !parentPath.empty()) { parentPath.pop_back(); parent=editor_condition::at(*root,parentPath); }
        conditionRemove_->enabled=editable && parent && parent->at("children").size()>1;
        conditionUndo_->enabled=editable && questSnapshot_.at("canUndo").asBool();
        conditionRedo_->enabled=editable && questSnapshot_.at("canRedo").asBool();
        conditionSave_->enabled=editable && questSnapshot_.at("dirty").asBool();
    }
    void editCondition(editor_condition::Edit operation,const Json& replacement=Json{}) {
        Json args; std::string error;
        if (!editor_condition::edit(questGraph(),conditionGuardId_,conditionPath(),operation,replacement,args,error,conditionField_)) {
            say(error); return;
        }
        invoke("quest_batch",args);
    }
    void applyConditionFields() {
        const auto* selected=selectedCondition();
        if (!selected) return;
        Json replacement;
        const auto kind=selected->at("kind").str;
        const bool valid=kind=="compare"?
            editor_condition::comparison(conditionToken(conditionType_),conditionToken(conditionOperator_),
                                         conditionLeft_->text.get(),conditionRight_->text.get(),replacement):
            kind=="status" && editor_condition::status(conditionLeft_->text.get(),conditionToken(conditionOperator_),replacement);
        if (!valid) { say("Gültige Literale oder vollständige Faktadresse eingeben."); return; }
        editCondition(editor_condition::Edit::Replace,replacement);
    }
    // The following authoring forms stage only field values. They never own
    // a graph or mutate world state; one predicate commit uses quest_batch.
    void buildPredicateTab() {
        auto& pane=tabPanel("NATIVE PRÄDIKATE"); predicateTab_=&pane;
        button(pane,{0,0,266,25},"Zurück zur Bedingung",[this]{ returnToCondition(); });
        addLabel(pane,{0,30,266,18},"Ausgewählte Modul-Schemas",1.f);
        predicateSchemas_=&pane.add<ui::ListBox>(); predicateSchemas_->rect={0,50,266,88};
        predicateSchemas_->itemHeight=21; predicateSchemas_->fontScale=1.f;
        addLabel(pane,{0,144,266,18},"Benötigte Argumente (Name / Typ)",1.f);
        predicateArguments_=&pane.add<ui::ListBox>(); predicateArguments_->rect={0,164,266,88};
        predicateArguments_->itemHeight=21; predicateArguments_->fontScale=1.f;
        predicateHint_=&addLabel(pane,{0,258,266,18},"",1.f);
        predicateValue_=&pane.add<ui::LineEdit>(); predicateValue_->rect={0,279,190,26};
        predicateValue_->maxLength=4096; predicateValue_->selectAllOnFocus=true;
        predicateValue_->tooltip="Typisiertes JSON-Literal oder exakte Faktadresse.";
        predicateFact_=&button(pane,{196,279,70,26},"Fakt",[this]{ openFactTab(FactTarget::Predicate); });
        predicateStage_=&button(pane,{0,310,266,25},"Argument übernehmen",[this]{ stagePredicateArgument(); });
        button(pane,{0,345,266,25},"Prädikat übernehmen",[this]{ commitPredicate(); });
        addLabel(pane,{0,375,266,18},"Version und Typen stammen aus dem Modul.",1.f);
        predicateSchemas_->selected.onChanged().connect([this]{ if (!refreshing_) selectPredicateSchema(false); });
        predicateArguments_->selected.onChanged().connect([this]{ if (!refreshing_) refreshPredicateValue(); });
        predicateTab_->visible=false;
    }
    const Json* selectedPredicateSchema() const {
        const auto index=predicateSchemas_->selected.get();
        return index>=0 && index<int(predicateCatalog_.size())?&predicateCatalog_.arr[std::size_t(index)]:nullptr;
    }
    std::string selectedPredicateArgument() const {
        const auto index=predicateArguments_->selected.get();
        return index>=0 && index<int(predicateArgumentNames_.size())?predicateArgumentNames_[std::size_t(index)]:std::string{};
    }
    void returnToCondition() {
        predicateTab_->visible=factTab_->visible=false;
        conditionTab_->visible=true;
        toolBox_->page(10).scrollY=0.f;
    }
    void openPredicateTab() {
        if (predicateCatalog_.arr.empty() || !selectedCondition()) return;
        const auto* current=selectedCondition();
        const bool previous=refreshing_; refreshing_=true;
        predicateSchemas_->items.clear();
        int selected=0;
        for (std::size_t index=0;index<predicateCatalog_.size();++index) {
            const auto& schema=predicateCatalog_.arr[index];
            predicateSchemas_->items.push_back(schema.at("id").str+" v"+numberText(schema.at("version").number));
            if (current->at("kind").str=="predicate" && current->at("id").str==schema.at("id").str &&
                current->at("version").number==schema.at("version").number) selected=int(index);
        }
        predicateSchemas_->selected=selected;
        selectPredicateSchema(true);
        refreshing_=previous;
        conditionTab_->visible=false; predicateTab_->visible=true;
        toolBox_->page(10).scrollY=0.f;
    }
    void selectPredicateSchema(bool loadExisting) {
        const bool previous=refreshing_; refreshing_=true;
        predicateForm_.clear(); predicateArgumentNames_.clear(); predicateArguments_->items.clear();
        const auto* schema=selectedPredicateSchema(); const auto* current=selectedCondition();
        if (schema) for (const auto& [name,type]:schema->at("parameters").obj) {
            predicateArgumentNames_.push_back(name);
            predicateArguments_->items.push_back(name+" / "+type.str);
            auto value=editor_condition::initialArgument(type.str);
            if (loadExisting && current && current->at("kind").str=="predicate" &&
                current->at("id").str==schema->at("id").str &&
                current->at("version").number==schema->at("version").number) {
                if (const auto* existing=current->at("arguments").find(name)) value=editor_condition::operandText(*existing);
            }
            predicateForm_[name]=std::move(value);
        }
        predicateArguments_->selected=predicateArgumentNames_.empty()?-1:0;
        refreshPredicateValue(); refreshing_=previous;
    }
    void refreshPredicateValue() {
        const auto name=selectedPredicateArgument();
        const auto* schema=selectedPredicateSchema();
        const bool enabled=schema && !name.empty() && !session_.play().running();
        predicateValue_->enabled=predicateFact_->enabled=predicateStage_->enabled=enabled;
        predicateHint_->text=enabled?name+" ("+schema->at("parameters").at(name).str+")":"Keine Argumente erforderlich";
        predicateValue_->text=enabled?predicateForm_.at(name):std::string{};
    }
    bool stagePredicateArgument() {
        const auto name=selectedPredicateArgument();
        if (name.empty()) return true;
        Json parsed;
        if (!editor_condition::parseOperand(predicateValue_->text.get(),parsed)) {
            say("Gültiges Literal oder Faktadresse eingeben."); return false;
        }
        predicateForm_[name]=predicateValue_->text.get();
        return true;
    }
    void commitPredicate() {
        const auto* schema=selectedPredicateSchema();
        if (!schema || !stagePredicateArgument() || session_.play().running()) return;
        std::set<std::string> assets;
        for (const auto& asset:session_.manifest().assets) assets.insert(asset.id);
        Json leaf,args; std::string error;
        if (!editor_condition::predicate(*schema,predicateForm_,assets,leaf,error) ||
            !editor_condition::edit(questGraph(),conditionGuardId_,conditionPath(),
                                    editor_condition::Edit::Replace,leaf,args,error,conditionField_)) { say(error); return; }
        returnToCondition();
        invoke("quest_batch",args);
    }
    void buildFactTab() {
        auto& pane=tabPanel("FAKTADRESSE"); factTab_=&pane;
        button(pane,{0,0,266,25},"Fakt abbrechen",[this]{ closeFactTab(); });
        addLabel(pane,{0,29,266,18},"Provider / deklarierte Fakten",1.f);
        factChoices_=&pane.add<ui::ListBox>(); factChoices_->rect={0,49,266,88};
        factChoices_->itemHeight=21; factChoices_->fontScale=1.f;
        const char* labels[]={"Namespace","Query","Scope","Scope-ID","Level-ID","Placement-ID","Owner-ID","Subject"};
        for (std::size_t index=0;index<8;++index) {
            const float x=float(index%2)*136.f, y=143.f+float(index/2)*50.f;
            addLabel(pane,{x,y,130,18},labels[index],1.f);
            if (index==2) {
                factScope_=&pane.add<editor_style::ComboBox>(); factScope_->rect={x,y+19,130,26};
                factScope_->items={"game","level","region","faction","quest","instance","entity","dynamic-entity","spawned-npc"};
                factScope_->maxVisibleItems=9;
            } else {
                auto& field=pane.add<ui::LineEdit>(); factFields_[index]=&field;
                field.rect={x,y+19,130,26}; field.maxLength=128; field.selectAllOnFocus=true;
            }
        }
        button(pane,{0,347,266,25},"Fakt übernehmen",[this]{ commitFact(); });
        addLabel(pane,{0,378,266,18},"Nur Adressen, keine Live-Werte.",1.f);
        factChoices_->selected.onChanged().connect([this]{
            if (refreshing_) return;
            const auto index=factChoices_->selected.get();
            if (index>=0 && index<int(visibleFactChoices_.size()))
                setFactFields(editor_condition::factFields(visibleFactChoices_[std::size_t(index)].at("address")));
        });
        factScope_->selected.onChanged().connect([this]{ if (!refreshing_) refreshFactScope(); });
        factTab_->visible=false;
    }
    void refreshFactScope() {
        const auto scope=conditionToken(factScope_);
        const bool entity=scope=="entity", dynamic=scope=="dynamic-entity", npc=scope=="spawned-npc";
        const bool enabled[]={true,true,false,scope!="game",entity||dynamic||npc,entity,dynamic,true};
        for (std::size_t index=0;index<8;++index) if (factFields_[index]) {
            factFields_[index]->enabled=enabled[index];
            if (!enabled[index]) factFields_[index]->text=std::string{};
        }
    }
    void setFactFields(const editor_condition::FactFields& fields) {
        const bool previous=refreshing_; refreshing_=true;
        selectConditionToken(factScope_,fields[2]);
        for (std::size_t index=0;index<8;++index) if (factFields_[index]) factFields_[index]->text=fields[index];
        refreshFactScope(); refreshing_=previous;
    }
    void openFactTab(FactTarget target) {
        factTarget_=target;
        std::string type, value;
        if (target==FactTarget::Predicate) {
            const auto* schema=selectedPredicateSchema(); const auto name=selectedPredicateArgument();
            if (!schema || name.empty()) return;
            type=schema->at("parameters").at(name).str; value=predicateValue_->text.get();
        } else {
            const auto* selected=selectedCondition();
            if (!selected) return;
            if (selected->at("kind").str=="compare") type=conditionToken(conditionType_);
            value=target==FactTarget::Left?conditionLeft_->text.get():conditionRight_->text.get();
        }
        const bool previous=refreshing_; refreshing_=true;
        visibleFactChoices_.clear(); factChoices_->items.clear();
        for (const auto& choice:factCatalog_.arr) if (type.empty() || type==choice.at("type").str) {
            visibleFactChoices_.push_back(choice);
            factChoices_->items.push_back(choice.at("label").str+" ("+choice.at("type").str+")");
        }
        factChoices_->selected=-1;
        Json fact;
        if (editor_condition::parseFact(value,fact)) setFactFields(editor_condition::factFields(fact));
        else setFactFields({"","","game","","","","",""});
        refreshing_=previous;
        predicateTab_->visible=conditionTab_->visible=false; factTab_->visible=true;
        toolBox_->page(10).scrollY=0.f;
    }
    void closeFactTab() {
        factTab_->visible=false;
        predicateTab_->visible=factTarget_==FactTarget::Predicate;
        conditionTab_->visible=!predicateTab_->visible;
        toolBox_->page(10).scrollY=0.f;
    }
    void commitFact() {
        editor_condition::FactFields fields{};
        fields[2]=conditionToken(factScope_);
        for (std::size_t index=0;index<8;++index) if (factFields_[index]) fields[index]=factFields_[index]->text.get();
        std::string value,error;
        if (!editor_condition::factAddress(fields,value,error)) { say(error); return; }
        auto* target=factTarget_==FactTarget::Left?conditionLeft_:factTarget_==FactTarget::Right?conditionRight_:predicateValue_;
        target->text=value;
        closeFactTab();
    }
    // ---- Reiter "Klänge": the audio document of the project (audio.json) ----
    struct SoundTemplate { const char *name, *recipe; }; ///< SEED is replaced
    static const std::vector<SoundTemplate>& soundTemplates() {
        static const std::vector<SoundTemplate> all{
            {"Knall", R"({"type":"synth","seed":SEED,"seconds":1.6,"reverb":{"wet":0.3,"seconds":1.4,"damp":2500},"layers":[
                {"wave":"drum","frequency":45,"decay":0.35,"drive":1.5},{"wave":"noise","lowpass":[[0,5000],[0.5,300]],"decay":0.25,"gain":0.8},{"wave":"grains","frequency":400,"at":0.1,"seconds":1,"count":40,"gain":0.3,"vary":0.5}]})"},
            {"Schlag auf Holz", R"({"type":"synth","seed":SEED,"seconds":0.4,"layers":[{"wave":"wood","frequency":180,"decay":0.06,"vary":0.5},{"wave":"drum","frequency":80,"decay":0.05,"gain":0.5,"vary":0.5}]})"},
            {"Schlag auf Metall", R"({"type":"synth","seed":SEED,"seconds":1,"layers":[{"wave":"metal","frequency":900,"decay":0.25,"vary":0.5},{"wave":"drum","frequency":90,"decay":0.04,"gain":0.4}]})"},
            {"Glocke", R"({"type":"synth","seed":SEED,"seconds":3,"reverb":{"wet":0.25,"seconds":2},"layers":[{"wave":"bell","frequency":440,"decay":0.9,"vary":0.4,"release":0.5}]})"},
            {"Zischen", R"({"type":"synth","seed":SEED,"seconds":0.6,"layers":[{"wave":"noise","highpass":[[0,300],[0.25,1500],[0.6,400]],"lowpass":[[0,900],[0.25,5000],[0.6,1200]],"envelope":[[0,0],[0.25,1],[0.6,0]]}]})"},
            {"Zauber", R"({"type":"synth","seed":SEED,"seconds":1.2,"reverb":{"wet":0.4,"seconds":1.5,"damp":7000},"layers":[
                {"wave":"sine","frequency":[[0,300],[0.4,1200]],"harmonics":[1,0.3,0.2],"vibrato":[28,0.03],"decay":0.25,"vary":0.4},{"wave":"bell","frequency":1300,"decay":0.15,"repeat":5,"every":0.06,"vary":0.9,"gain":0.25}]})"},
            {"Knurren", R"({"type":"synth","seed":SEED,"seconds":1.5,"layers":[{"wave":"voice","frequency":[[0,70],[0.5,95],[1.5,55]],"vowels":"uoau","rough":0.9,"breath":0.4,"attack":0.15,"release":0.4,"drive":1,"vary":0.6}]})"},
            {"Münzen", R"({"type":"synth","seed":SEED,"seconds":0.8,"layers":[{"wave":"metal","frequency":3200,"decay":0.06,"repeat":7,"every":0.05,"vary":0.9}]})"},
            {"Fund", R"({"type":"synth","seed":SEED,"seconds":2,"reverb":{"wet":0.35,"seconds":1.5},"layers":[{"wave":"pluck","frequency":440,"decay":0.4},{"wave":"pluck","frequency":587,"decay":0.4,"at":0.08},{"wave":"pluck","frequency":880,"decay":0.5,"at":0.16}]})"},
            {"Musik: ruhig", R"({"type":"music","seed":SEED,"bpm":80,"beats":32,"tracks":[
                {"instrument":"lute","notes":"d3:0.5 a3:0.5 d4:0.5 f4:0.5 a4:0.5 f4:0.5 d4:0.5 a3:0.5 c3:0.5 g3:0.5 c4:0.5 e4:0.5 g4:0.5 e4:0.5 c4:0.5 g3:0.5","repeat":4,"gain":0.7,"pan":-0.2},
                {"instrument":"strings","notes":"d3+a3:4 c3+g3:4 f3+c4:4 c3+g3:4","repeat":2,"gain":0.25},
                {"instrument":"flute","notes":"a4:2 g4:1 f4:1 e4:3 r:1 f4:2 a4:1 c5:1 g4:3 r:1 a4:2 g4:1 f4:1 e4:2 c4:2 d4:6 r:2","gain":0.35,"pan":0.2,"reverb":0.6}]})"},
            {"Musik: Kampf", R"({"type":"music","seed":SEED,"bpm":130,"beats":32,"tracks":[
                {"instrument":"bow","notes":"d2:0.5 d2:0.5 a2:0.5 d2:0.5 bb2:0.5 d2:0.5 a2:0.5 f2:0.5","repeat":8,"gain":0.7,"transpose":12},
                {"instrument":"drum","notes":"x:1.5 x:1 x:0.5 x:1","repeat":8,"gain":0.9},{"instrument":"snare","notes":"r:1 x:1","repeat":16,"gain":0.25},
                {"instrument":"horn","notes":"d3:2 f3:1 g3:1 a3:4 bb3:2 a3:2 g3:2 f3:2 d3:2 f3:1 a3:1 d4:4 c#4:8","gain":0.6}]})"}};
        return all;
    }
    void buildSoundTab() {
        auto& g = tabPanel("KLÄNGE UND MUSIK");
        soundTab_ = &g;
        soundList_ = &g.add<ui::ListBox>(); soundList_->rect = {0,0,266,126}; soundList_->itemHeight = 21; soundList_->fontScale = 1.f;
        soundList_->tooltip = "Der Name sagt, wann es klingt: death.robot spielt, wenn ein Modell robot fällt";
        soundList_->selected.onChanged().connect([this] { if (!refreshing_ && !soundRefreshing_) showSound(); });
        soundInfo_ = &addLabel(g,{0,130,266,18},"",1.f); soundInfo_->color = {0.62f,0.68f,0.75f,1.f};
        soundPlay_ = &button(g,{0,152,130,28},"Anhören",[this] { hearSound(); });
        soundPlay_->tooltip = "Hat ein Klang mehrere Dateien, kommt bei jedem Klick die nächste";
        button(g,{136,152,130,28},"Stille",[this] { invoke("audio_stop", objectJson()); }).tooltip = "Beendet, was gerade zu hören ist";
        const char* names[4] = {"Lautstärke", "Tonhöhe", "Hörweite", "Pause"};
        const char* tips[4] = {"Wie laut er im Spiel ist", "Höher oder tiefer als die Datei", "So viele Meter weit ist er zu hören", "So lange wartet er, bis er wieder klingen darf"};
        const float lows[4] = {0,50,10,0}, highs[4] = {200,200,400,100}, steps[4] = {5,5,10,5};
        for (std::size_t i = 0; i < 4; ++i) {
            const float y = 186.f + float(i)*25.f;
            soundNames_[i] = &addLabel(g,{0,y+3,86,18},names[i],1.f);
            auto& slider = g.add<CommitSlider>(); soundSliders_[i] = &slider;
            slider.rect = {88,y,122,20}; slider.min = lows[i]; slider.max = highs[i]; slider.step = steps[i]; slider.tooltip = tips[i];
            soundValues_[i] = &addLabel(g,{214,y+3,52,18},"",1.f);
            slider.value.onChanged().connect([this, i] { if (!soundRefreshing_) soundTexts(i); });
            slider.committed = [this, i] { commitSound(i); };
        }
        soundRemove_ = &button(g,{0,290,266,26},"Entfernen",[this] {
            const auto* row = selectedSound(); if (!row) { say("Wähle zuerst einen Klang in der Liste aus."); return; }
            invoke("audio_delete", soundArgs(*row)); });
        soundRemove_->tooltip = "Nimmt den Klang aus dem Spiel. Die Datei bleibt im Projektordner.";
        addLabel(g,{0,324,266,18},"Name (leer: der gewählte Klang):",1.f);
        soundName_ = &g.add<ui::LineEdit>(); soundName_->rect = {0,344,266,26}; soundName_->maxLength = 80; soundName_->fontScale = 1.f;
        soundName_->placeholder = "z. B. death.robot"; soundName_->tooltip = "Neuer Name: neuer Klang. Vorhandener Name: noch eine Variante.";
        soundTemplate_ = &button(g,{0,376,130,28},"",[this] { soundPreset_ = (soundPreset_ + 1) % soundTemplates().size(); templateText(); });
        soundTemplate_->tooltip = "Was erzeugt wird. Klick schaltet weiter.";
        button(g,{136,376,130,28},"Erzeugen",[this] { generateSound(); }).tooltip = "Rechnet einen neuen Klang aus. Jeder Klick klingt etwas anders.";
        soundFile_ = &g.add<ui::LineEdit>(); soundFile_->rect = {0,412,266,26}; soundFile_->maxLength = 1024; soundFile_->fontScale = 1.f;
        soundFile_->placeholder = "Pfad zu einer OGG- oder WAV-Datei"; soundFile_->tooltip = "Oder zieh die Datei einfach in das Fenster.";
        button(g,{0,444,130,28},"Importieren",[this] { importSound(soundFile_->text.get()); }).tooltip = "Holt die Datei ins Projekt und gibt sie dem Klang";
        soundMusic_ = &button(g,{136,444,130,28},"Als: Klang",[this] { soundAsMusic_ = !soundAsMusic_; soundMusic_->text = soundAsMusic_ ? "Als: Musik" : "Als: Klang"; });
        soundMusic_->tooltip = "Ob die Datei ein Klang oder eine Musikschleife wird";
        for (auto* control : {soundTemplate_, soundMusic_, soundRemove_}) control->fontScale = 1.f;
        templateText();
    }
    struct SoundRow { std::string name; bool music = false; };
    void templateText() { soundTemplate_->text = soundTemplates()[soundPreset_].name; }
    const SoundRow* selectedSound() const {
        const int row = soundList_->selected.get();
        return row >= 0 && row < int(soundRows_.size()) ? &soundRows_[std::size_t(row)] : nullptr;
    }
    static Json soundArgs(const SoundRow& row) {
        auto args = objectJson();
        args.obj["kind"] = stringJson(row.music ? "music" : "sound");
        args.obj["name"] = stringJson(row.name);
        return args;
    }
    void hearSound() {
        const auto* row = selectedSound();
        if (!row) { say("Wähle zuerst einen Klang in der Liste aus."); return; }
        auto args = objectJson();
        if (row->music) args.obj["file"] = stringJson(sounds_.music.at(row->name).file); // a sound may have the same name
        else args.obj["name"] = stringJson(row->name);
        invoke("audio_play", args);
    }
    void refreshSoundTab() {
        const auto* before = selectedSound();
        const SoundRow keep = !soundWanted_.name.empty() ? soundWanted_ : before ? *before : SoundRow{};
        soundWanted_ = {};
        std::string error;
        if (!session_.audioDefinition(sounds_, error)) { sounds_ = {}; say("Klänge nicht lesbar: " + error); }
        soundRefreshing_ = true;
        soundRows_.clear(); soundList_->items.clear();
        for (const auto& [name, track] : sounds_.music) { soundRows_.push_back({name, true}); soundList_->items.push_back("Musik: " + name); }
        for (const auto& [name, cue] : sounds_.cues) {
            soundRows_.push_back({name, false});
            soundList_->items.push_back(name + (cue.files.empty() ? "  (stumm)" : cue.files.size() > 1 ? "  (" + std::to_string(cue.files.size()) + ")" : ""));
        }
        int row = soundRows_.empty() ? -1 : 0;
        for (std::size_t i = 0; i < soundRows_.size(); ++i) if (soundRows_[i].name == keep.name && soundRows_[i].music == keep.music) row = int(i);
        soundList_->selected = row;
        if (row >= 0) soundList_->ensureVisible(row);
        soundRefreshing_ = false;
        showSound();
    }
    void soundTexts(std::size_t i) {
        const auto* row = selectedSound();
        const int value = int(std::round(soundSliders_[i]->value.get()));
        soundValues_[i]->text = i < 2 ? std::to_string(value) + " %" : i == 2 ? std::to_string(value) + " m"
            : numberText(double(value) / (row && row->music ? 10.0 : 20.0)) + " s";
    }
    void showSound() {
        const auto* row = selectedSound();
        soundRefreshing_ = true;
        double values[4] = {100, 100, 90, 0};
        if (!row) soundInfo_->text = "Noch keine Klänge. Erzeuge oder importiere einen!";
        else if (row->music) {
            const auto& track = sounds_.music.at(row->name);
            values[0] = track.gain * 100; values[3] = track.fade * 10;
            soundInfo_->text = track.file;
        } else {
            const auto& cue = sounds_.cues.at(row->name);
            values[0] = cue.gain * 100; values[1] = cue.pitch * 100; values[2] = cue.farthest; values[3] = cue.cooldown * 20;
            soundInfo_->text = cue.files.empty() ? std::string("bleibt absichtlich stumm") : std::to_string(cue.files.size()) + (cue.files.size() == 1 ? " Datei: " : " Dateien: ") + cue.files[0];
        }
        soundInfo_->tooltip = soundInfo_->text.get();
        for (std::size_t i = 0; i < 4; ++i) {
            const bool fits = row && (!row->music || i == 0 || i == 3);
            soundSliders_[i]->visible = soundNames_[i]->visible = soundValues_[i]->visible = fits || !row;
            soundSliders_[i]->enabled = fits;
            soundSliders_[i]->setValue(float(values[i]));
            soundTexts(i);
        }
        soundNames_[3]->text = row && row->music ? "Überblenden" : "Pause";
        soundPlay_->enabled = soundRemove_->enabled = row != nullptr;
        soundRefreshing_ = false;
    }
    void commitSound(std::size_t i) {
        const auto* row = selectedSound();
        if (!row) return;
        const double value = std::round(soundSliders_[i]->value.get());
        auto args = soundArgs(*row), change = objectJson();
        Json number; number.type = Json::Type::Number;
        number.number = i < 2 ? value / 100.0 : i == 2 ? value : value / (row->music ? 10.0 : 20.0);
        change.obj[i == 0 ? "gain" : i == 1 ? "pitch" : i == 2 ? "far" : row->music ? "fade" : "cooldown"] = number;
        if (i == 2 && !row->music && sounds_.cues.at(row->name).nearest >= value) { // full level only near by
            Json close = number;
            close.number = value * 0.2;
            change.obj["near"] = close;
        }
        args.obj["value"] = std::move(change);
        soundWanted_ = *row;
        invoke("audio_set", args);
    }
    /// The name in the field, else the selected one.
    std::string soundTarget(bool music) const {
        if (!soundName_->text.get().empty()) return soundName_->text.get();
        const auto* row = selectedSound();
        return row && row->music == music ? row->name : std::string{};
    }
    void generateSound() {
        const auto& preset = soundTemplates()[soundPreset_];
        std::string recipe = preset.recipe;
        const bool music = recipe.find("\"music\"") != std::string::npos;
        const auto name = soundTarget(music);
        if (name.empty()) { say(music ? "Gib der Musik einen Namen, zum Beispiel tag." : "Gib dem Klang einen Namen, zum Beispiel death.robot."); return; }
        const auto seed = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count() % 1000000);
        recipe.replace(recipe.find("SEED"), 4, seed);
        auto args = objectJson();
        if (!io::parseJson(recipe, args.obj["recipe"])) return;
        std::string file = name;
        for (auto& c : file) if (c == '.') c = '-';
        args.obj["file"] = stringJson("assets/audio/" + file + "-" + seed + ".sound.json");
        args.obj[music ? "music" : "sound"] = stringJson(name);
        soundWanted_ = {name, music};
        invoke("audio_generate", args);
        if (const auto* row = selectedSound(); row && row->name == name) { // hear the new one, not an older variant
            auto hear = objectJson(); hear.obj["file"] = args.obj["file"];
            invoke("audio_play", hear);
        }
    }
    void importSound(const std::string& path) {
        if (path.empty()) { say("Trag den Pfad einer OGG- oder WAV-Datei ein oder zieh sie in das Fenster."); return; }
        const auto name = soundTarget(soundAsMusic_);
        if (name.empty()) { say("Gib zuerst einen Namen ein oder wähle einen Klang aus."); return; }
        Json result; std::string error;
        const bool ok = session_.importSoundFile(std::filesystem::u8path(path), name, soundAsMusic_, result, error);
        report("audio_import", ok, result, error);
        if (ok) { soundWanted_ = {name, soundAsMusic_}; soundFile_->text = std::string{}; }
        refresh();
    }
    ui::Panel* soundTab_ = nullptr;
    ui::ListBox* soundList_ = nullptr;
    ui::Label* soundInfo_ = nullptr;
    std::array<CommitSlider*, 4> soundSliders_{};
    std::array<ui::Label*, 4> soundNames_{}, soundValues_{};
    ui::Button *soundPlay_ = nullptr, *soundRemove_ = nullptr, *soundTemplate_ = nullptr, *soundMusic_ = nullptr;
    ui::LineEdit *soundName_ = nullptr, *soundFile_ = nullptr;
    fuhgame::project::AudioDefinition sounds_;
    std::vector<SoundRow> soundRows_;
    SoundRow soundWanted_; ///< to select after the next refresh
    std::size_t soundPreset_ = 0;
    bool soundRefreshing_ = false, soundAsMusic_ = false;

    // ---- Reiter "Meshes": the models of the game (native module) and imported ones ----
    static constexpr const char* meshFields_[6] = {"percent", "scale", "yaw", "red", "green", "blue"};
    bool meshStageOpen() const { return meshTab_ && (meshTab_->visible || marksOpen()) && !session_.play().running(); }
    /// The 3D view shows an own stage instead of the level.
    bool stageOpen() const { return session_.effectPreview().open() || meshStageOpen(); }
    void buildMeshTab() {
        auto& g = tabPanel("MESHES DES SPIELS");
        meshTab_ = &g;
        meshList_ = &g.add<ui::ListBox>(); meshList_->rect = {0,0,266,106}; meshList_->itemHeight = 21; meshList_->fontScale = 1.f;
        meshList_->tooltip = "Alle Modelle: aus dem Spiel und importierte. Ein * heißt: verändert.";
        meshList_->selected.onChanged().connect([this] { if (!refreshing_ && !meshRefreshing_) showMesh(); });
        meshInfo_ = &addLabel(g,{0,110,266,18},"",1.f); meshInfo_->color = {0.62f,0.68f,0.75f,1.f};
        const char* names[6] = {"Polygone", "Größe", "Drehung", "Rot", "Grün", "Blau"};
        const char* tips[6] = {"Wie viele Dreiecke bleiben. Weniger ist schneller.", "Wie groß das Modell überall im Spiel ist",
            "Dreht das Modell, falls es in die falsche Richtung schaut", "Mehr oder weniger Rot", "Mehr oder weniger Grün", "Mehr oder weniger Blau"};
        const float lows[6] = {5,10,-180,0,0,0}, highs[6] = {100,300,180,200,200,200}, steps[6] = {5,5,15,5,5,5};
        for (std::size_t i = 0; i < 6; ++i) {
            const float y = 132.f + float(i)*25.f;
            addLabel(g,{0,y+3,86,18},names[i],1.f);
            auto& slider = g.add<CommitSlider>(); meshSliders_[i] = &slider;
            slider.rect = {88,y,122,20}; slider.min = lows[i]; slider.max = highs[i]; slider.step = steps[i]; slider.tooltip = tips[i];
            meshValues_[i] = &addLabel(g,{214,y+3,52,18},"",1.f);
            slider.value.onChanged().connect([this, i] { if (!meshRefreshing_) { meshTexts(i); uploadMesh(true); } });
            slider.committed = [this, i] { commitMesh(i); };
        }
        meshClip_ = &button(g,{0,284,266,26},"",[this] { nextClip(); });
        meshClip_->tooltip = "Eine Datei kann mehrere Animationen haben. Klick schaltet zur nächsten, am Ende: steht still.";
        meshStrideLabel_ = &addLabel(g,{0,318,86,18},"Schritt",1.f);
        meshStride_ = &g.add<CommitSlider>(); meshStride_->rect = {88,315,112,20};
        meshStride_->min = 0; meshStride_->max = 400; meshStride_->step = 10;
        meshStride_->tooltip = "Weg je Schrittfolge. Rutschen die Füße? Dann zieh hier. Ganz links: automatisch.";
        meshStrideValue_ = &addLabel(g,{204,318,62,18},"",1.f);
        meshStride_->value.onChanged().connect([this] { if (!meshRefreshing_) strideText(); });
        meshStride_->committed = [this] {
            auto args = objectJson(); args.obj["id"] = stringJson(selectedMesh());
            Json number; number.type = Json::Type::Number; number.number = std::round(meshStride_->value.get())/100.0;
            args.obj["stride"] = number;
            invoke("mesh_set", args);
        };
        meshPlace_ = &button(g,{0,340,130,28},"Hinstellen",[this] { meshCall("mesh_place"); });
        meshPlace_->tooltip = "Stellt das Modell in die Mitte des Levels";
        meshReset_ = &button(g,{136,340,130,28},"Zurücksetzen",[this] { meshCall("mesh_reset"); });
        meshReset_->tooltip = "Macht alle Änderungen an diesem Modell weg";
        addLabel(g,{0,378,266,18},"Eigenes Modell (GLB-Datei):",1.f);
        meshFile_ = &g.add<ui::LineEdit>(); meshFile_->rect = {0,398,266,26}; meshFile_->maxLength = 1024; meshFile_->fontScale = 1.f;
        meshFile_->placeholder = "Pfad zur Datei"; meshFile_->tooltip = "Oder zieh die Datei einfach in das Fenster.";
        button(g,{0,430,130,28},"Importieren",[this] { importMesh(meshFile_->text.get(), false); }).tooltip = "Holt die Datei als neues Modell ins Projekt";
        meshReplace_ = &button(g,{136,430,130,28},"Ersetzen",[this] { importMesh(meshFile_->text.get(), true); });
        meshReplace_->tooltip = "Das ausgewählte Modell sieht danach aus wie die Datei";
        meshMarksOpen_ = &button(g,{136,464,130,26},"Marker",[this] { showMeshMarks(true); });
        meshMarksOpen_->tooltip = "Effekte und Klänge zu einem Moment der Animation, zum Beispiel Funken beim Schlag";
        meshMarksOpen_->fontScale = 1.f;
        meshRemove_ = &button(g,{0,464,130,26},"Entfernen",[this] { meshCall("mesh_remove"); });
        meshRemove_->tooltip = "Nimmt ein importiertes Modell wieder aus dem Projekt";
        for (auto* control : {meshPlace_, meshReset_, meshReplace_, meshRemove_}) control->fontScale = 1.f;
    }
    // VFX-D: marks on the time line of the chosen mesh. Every change is one mesh_set.
    void buildMeshMarksTab() {
        auto& g = tabPanel("MARKER DER ANIMATION"); meshMarksTab_ = &g; g.visible = false;
        button(g,{0,0,130,26},"Zurück",[this] { showMeshMarks(false); });
        markName_ = &addLabel(g,{136,5,130,18},"",1.f);
        markList_ = &g.add<ui::ListBox>(); markList_->rect = {0,32,266,92}; markList_->itemHeight = 21; markList_->fontScale = 1.f;
        markList_->selected.onChanged().connect([this] { if (!meshRefreshing_) showMark(); });
        markAdd_ = &button(g,{0,130,130,26},"+ Marker",[this] { addMark(); });
        markAdd_->tooltip = "Setzt einen Marker an die Stelle des Reglers";
        markRemove_ = &button(g,{136,130,130,26},"- Marker",[this] {
            auto marks = shownMarks(); const int row = markList_->selected.get();
            if (row >= 0 && row < int(marks.size())) { marks.erase(marks.begin() + row); sendMarks(marks); }
        });
        addLabel(g,{0,167,86,18},"Moment",1.f);
        markTime_ = &g.add<CommitSlider>(); markTime_->rect = {88,164,122,20}; markTime_->min = 0; markTime_->max = 98; markTime_->step = 2;
        markTime_->tooltip = "Das Modell zeigt das Bild zu diesem Moment.";
        markTimeValue_ = &addLabel(g,{214,167,52,18},"",1.f);
        markTime_->value.onChanged().connect([this] { markTimeValue_->text = std::to_string(int(markTime_->value.get())) + " %"; });
        markTime_->committed = [this] { changeMark([this](auto& mark) { mark.at = std::round(markTime_->value.get()) / 100.0; }); };
        addLabel(g,{0,196,86,18},"Effekt",1.f);
        markEffect_ = &g.add<editor_style::ComboBox>(); markEffect_->rect = {88,192,178,26}; markEffect_->fontScale = 1.f;
        markEffect_->selected.onChanged().connect([this] { if (!meshRefreshing_) changeMark([this](auto& mark) { const int row = markEffect_->selected.get(); mark.effect = row > 0 ? markEffect_->items[std::size_t(row)] : std::string{}; }); });
        addLabel(g,{0,226,86,18},"Körperteil",1.f);
        markSocket_ = &g.add<editor_style::ComboBox>(); markSocket_->rect = {88,222,178,26}; markSocket_->fontScale = 1.f; markSocket_->maxVisibleItems = 10;
        markSocket_->selected.onChanged().connect([this] { if (!meshRefreshing_) changeMark([this](auto& mark) { const int row = markSocket_->selected.get(); mark.socket = row > 0 ? markSocket_->items[std::size_t(row)] : std::string{}; }); });
        const char* ways[3] = {"Rechts", "Höhe", "Vorn"};
        for (std::size_t i = 0; i < 3; ++i) {
            const float y = 254.f + float(i) * 25.f;
            addLabel(g,{0,y+3,86,18},ways[i],1.f);
            auto& slider = g.add<CommitSlider>(); markOffset_[i] = &slider;
            slider.rect = {88,y,122,20}; slider.min = -200; slider.max = 200; slider.step = 5;
            markOffsetValue_[i] = &addLabel(g,{214,y+3,52,18},"",1.f);
            slider.value.onChanged().connect([this, i] { markOffsetValue_[i]->text = std::to_string(int(markOffset_[i]->value.get())) + " cm"; });
            slider.committed = [this, i] { changeMark([this, i](auto& mark) { mark.offset[i] = (i == 2 ? -1.0 : 1.0) * std::round(markOffset_[i]->value.get()) / 100.0; }); };
        }
        markFollow_ = &g.add<ui::Checkbox>(); markFollow_->rect = {0,332,266,24}; markFollow_->label = "Effekt bleibt am Körperteil";
        markFollow_->checked.onChanged().connect([this] { if (!meshRefreshing_) changeMark([this](auto& mark) { mark.follow = markFollow_->checked.get(); }); });
        addLabel(g,{0,365,86,18},"Klang",1.f);
        markSound_ = &g.add<ui::LineEdit>(); markSound_->rect = {88,361,112,26}; markSound_->maxLength = 128; markSound_->fontScale = 1.f;
        markSound_->placeholder = "Name"; markSound_->tooltip = "Name eines Klangs aus dem Reiter Klänge";
        markSoundSet_ = &button(g,{204,361,62,26},"Setzen",[this] { changeMark([this](auto& mark) { mark.sound = markSound_->text.get(); }); });
        markOriginal_ = &button(g,{0,395,266,26},"Marker des Spiels nehmen",[this] {
            auto args = objectJson(); args.obj["id"] = stringJson(selectedMesh()); args.obj["marks"] = Json{}; invoke("mesh_set", args);
        });
        addLabel(g,{0,430,266,18},"Der Würfel zeigt die Stelle.",1.f);
        addLabel(g,{0,448,266,18},"Den Effekt selbst siehst du beim Spielen.",1.f);
    }
    void showMeshMarks(bool on) { meshTab_->visible = !on; meshMarksTab_->visible = on; if (on) refreshMarks(); }
    bool marksOpen() const { return meshMarksTab_ && meshMarksTab_->visible; }
    /// The marks in use: the stored ones, else those of the game module.
    std::vector<fuhgame::project::ModelMark> shownMarks() const {
        const int row = meshList_->selected.get();
        if (row < 0 || row >= int(meshEntries_.size())) return {};
        const auto& entry = meshEntries_[std::size_t(row)];
        return entry.settings.marks ? *entry.settings.marks : entry.source ? entry.source->marks : std::vector<fuhgame::project::ModelMark>{};
    }
    void sendMarks(const std::vector<fuhgame::project::ModelMark>& marks) {
        auto args = objectJson(); args.obj["id"] = stringJson(selectedMesh()); args.obj["marks"] = fuhgame::project::encodeModelMarks(marks);
        invoke("mesh_set", args);
    }
    void addMark() {
        auto marks = shownMarks();
        fuhgame::project::ModelMark mark;
        mark.at = std::round(markTime_->value.get()) / 100.0;
        if (markEffect_->items.size() < 2) { say("Lege zuerst im Reiter Effekte einen Effekt an."); return; }
        mark.effect = markEffect_->items[std::size_t(std::max(1, markEffect_->selected.get()))];
        markWanted_ = mark.at;
        marks.push_back(mark);
        sendMarks(marks);
    }
    template<class Change> void changeMark(Change&& change) {
        auto marks = shownMarks(); const int row = markList_->selected.get();
        if (row < 0 || row >= int(marks.size())) return;
        auto next = marks[std::size_t(row)];
        change(next);
        if (next == marks[std::size_t(row)]) return;
        if (next.effect.empty() && next.sound.empty()) { say("Ein Marker braucht einen Effekt oder einen Klang."); showMark(); return; }
        markWanted_ = next.at;
        marks[std::size_t(row)] = next;
        sendMarks(marks);
    }
    void refreshMarks() {
        if (!marksOpen()) return;
        const int row = meshList_->selected.get();
        const auto* entry = row >= 0 && row < int(meshEntries_.size()) ? &meshEntries_[std::size_t(row)] : nullptr;
        meshRefreshing_ = true;
        markName_->text = entry ? entry->settings.id : std::string("kein Modell");
        markEffect_->items = {"kein Effekt"}; markSocket_->items = {"Füße"};
        for (const auto& asset : session_.manifest().assets) if (fuhgame::project::assetCategory(asset) == "effekte") markEffect_->items.push_back(asset.id);
        if (entry && entry->source) for (const auto& socket : entry->source->sockets) markSocket_->items.push_back(socket.name);
        const auto marks = shownMarks();
        int chosen = marks.empty() ? -1 : std::min(std::max(0, markList_->selected.get()), int(marks.size()) - 1);
        markList_->items.clear();
        for (std::size_t i = 0; i < marks.size(); ++i) {
            const auto& mark = marks[i];
            markList_->items.push_back(std::to_string(int(std::round(mark.at * 100))) + " %: " + (mark.effect.empty() ? mark.sound : mark.effect) + (mark.socket.empty() ? "" : " an " + mark.socket));
            if (markWanted_ && std::abs(mark.at - *markWanted_) < 1e-6) chosen = int(i);
        }
        markWanted_.reset();
        markList_->selected = chosen;
        markOriginal_->enabled = entry && entry->settings.marks.has_value();
        markAdd_->enabled = entry && entry->source && marks.size() < fuhgame::project::ModelMark::maxPerModel;
        meshRefreshing_ = false;
        showMark();
    }
    void showMark() {
        const auto marks = shownMarks(); const int row = markList_->selected.get();
        const bool there = row >= 0 && row < int(marks.size());
        const auto mark = there ? marks[std::size_t(row)] : fuhgame::project::ModelMark{};
        meshRefreshing_ = true;
        const auto choose = [](ui::ComboBox* box, const std::string& name) { box->selected = 0; for (std::size_t i = 1; i < box->items.size(); ++i) if (box->items[i] == name) box->selected = int(i); };
        if (there) markTime_->setValue(float(mark.at * 100));
        markTimeValue_->text = std::to_string(int(markTime_->value.get())) + " %";
        choose(markEffect_, mark.effect); choose(markSocket_, mark.socket);
        for (std::size_t i = 0; i < 3; ++i) { markOffset_[i]->enabled = there; markOffset_[i]->setValue(float(mark.offset[i] * (i == 2 ? -100 : 100))); markOffsetValue_[i]->text = std::to_string(int(markOffset_[i]->value.get())) + " cm"; }
        markFollow_->checked = mark.follow; markFollow_->enabled = markSocket_->enabled = markSound_->enabled = markSoundSet_->enabled = markRemove_->enabled = there;
        markSound_->text = mark.sound;
        meshRefreshing_ = false;
    }
    void strideText() {
        const int cm = int(std::round(meshStride_->value.get()));
        meshStrideValue_->text = cm == 0 ? std::string("auto") : std::to_string(cm) + " cm";
    }
    void nextClip() {
        const int row = meshList_->selected.get();
        if (row < 0 || row >= int(meshEntries_.size())) return;
        const auto& notes = meshEntries_[std::size_t(row)].notes;
        if (notes.animations.empty()) return;
        const auto now = std::find(notes.animations.begin(), notes.animations.end(), notes.animation);
        const auto next = notes.animation.empty() ? notes.animations.begin() : now + 1;
        auto args = objectJson(); args.obj["id"] = stringJson(meshEntries_[std::size_t(row)].settings.id);
        args.obj["animation"] = stringJson(next == notes.animations.end() ? fuhgame::project::noAnimation : *next);
        invoke("mesh_set", args);
    }
    std::string selectedMesh() const {
        const int row = meshList_->selected.get();
        return row >= 0 && row < int(meshIds_.size()) ? meshIds_[std::size_t(row)] : std::string{};
    }
    void meshCall(const char* tool) {
        const auto id = selectedMesh();
        if (id.empty()) { say("Wähle zuerst ein Modell in der Liste aus."); return; }
        auto args = objectJson(); args.obj["id"] = stringJson(id);
        invoke(tool, args);
    }
    void importMesh(const std::string& path, bool replace) {
        if (path.empty()) { say("Trag den Pfad einer GLB-Datei ein oder zieh sie in das Fenster."); return; }
        const auto target = replace ? selectedMesh() : std::string{};
        if (replace && target.empty()) { say("Wähle zuerst das Modell aus, das ersetzt werden soll."); return; }
        Json result; std::string error;
        const bool ok = session_.importMeshFile(std::filesystem::u8path(path), target, result, error);
        report("mesh_import", ok, result, error);
        if (ok) meshWanted_ = result.at("id").str;
        refresh();
        if (ok) meshFile_->text = std::string{};
    }
    static std::string importText(const Json& result) {
        std::string text = "Importiert: " + result.at("id").str + ", " + numberText(result.at("triangles").number) + " Dreiecke.";
        const auto& notes = result.at("notes");
        if (result.at("frames").number > 1) text += " Animation: " + result.at("animation").str + ".";
        if (notes.at("tooLargeToAnimate").boolean) text += " Zu viele Dreiecke für eine Animation, es steht still.";
        if (notes.at("tooManyBones").boolean) text += " Mehr als 256 Knochen, das Modell bewegt sich nicht.";
        if (notes.at("texturesUnreadable").number > 0) text += " Eine Textur war nicht lesbar.";
        if (result.at("triangles").number > 50000) text += " Tipp: Zieh Polygone nach links, das Modell ist sehr fein.";
        return text;
    }
    void refreshMeshTab() {
        const auto keep = meshWanted_.empty() ? selectedMesh() : meshWanted_;
        meshWanted_.clear();
        std::string error;
        meshRefreshing_ = true;
        if (!session_.meshes(meshEntries_, error)) { meshEntries_.clear(); say("Meshes nicht lesbar: " + error); }
        meshIds_.clear(); meshList_->items.clear();
        int row = meshEntries_.empty() ? -1 : 0;
        for (const auto& entry : meshEntries_) {
            const auto& s = entry.settings;
            if (s.id == keep) row = int(meshIds_.size());
            meshIds_.push_back(s.id);
            const bool changed = !s.unchanged() || (entry.fromModule && !s.file.empty());
            meshList_->items.push_back(s.id + (changed ? " *" : "") + (!entry.problem.empty() ? "  (fehlt!)" : entry.fromModule ? "" : "  (Import)"));
        }
        meshList_->selected = row;
        meshRefreshing_ = false;
        showMesh();
    }
    fuhgame::project::MeshSettings sliderSettings() const {
        auto s = session_.meshSettings(selectedMesh());
        const auto value = [&](std::size_t i) { return double(std::round(meshSliders_[i]->value.get())); };
        s.percent = int(value(0)); s.scale = value(1)/100.0; s.yaw = value(2);
        s.tint = {{value(3)/100.0, value(4)/100.0, value(5)/100.0}};
        return s;
    }
    void meshTexts(std::size_t i) {
        meshValues_[i]->text = std::to_string(int(std::round(meshSliders_[i]->value.get()))) + (i == 2 ? " Grad" : " %");
    }
    void showMesh() {
        const int row = meshList_->selected.get();
        const auto* entry = row >= 0 && row < int(meshEntries_.size()) ? &meshEntries_[std::size_t(row)] : nullptr;
        const bool usable = entry && entry->problem.empty();
        meshRefreshing_ = true;
        const auto settings = entry ? entry->settings : fuhgame::project::MeshSettings{};
        const double values[6] = {double(settings.percent), settings.scale*100, settings.yaw, settings.tint[0]*100, settings.tint[1]*100, settings.tint[2]*100};
        for (std::size_t i = 0; i < 6; ++i) { meshSliders_[i]->enabled = usable; meshSliders_[i]->setValue(float(values[i])); meshTexts(i); }
        const bool clips = usable && !entry->notes.animations.empty();
        meshClip_->visible = clips;
        if (clips) meshClip_->text = "Animation: " + (entry->notes.animation.empty() ? std::string("steht still") : entry->notes.animation);
        const bool moves = usable && entry->source->frames.size() > 1;
        meshStride_->visible = meshStrideLabel_->visible = meshStrideValue_->visible = moves;
        meshStride_->setValue(float(settings.stride*100)); strideText();
        meshRefreshing_ = false;
        meshPlace_->enabled = usable; meshReset_->enabled = meshReplace_->enabled = entry != nullptr;
        meshRemove_->enabled = entry && !entry->fromModule;
        uploadMesh(false);
        refreshMarks();
        if (!entry) meshInfo_->text = "Noch keine Modelle. Importiere eines!";
        else if (!usable) meshInfo_->text = "Problem: " + entry->problem;
        meshInfo_->tooltip = meshInfo_->text.get();
    }
    /// Upload the selected mesh with its changes. While a slider moves only the first frame is computed.
    void uploadMesh(bool dragging) {
        const int row = meshList_->selected.get();
        const auto* entry = row >= 0 && row < int(meshEntries_.size()) ? &meshEntries_[std::size_t(row)] : nullptr;
        if (!entry || !entry->source) { meshFrames_.clear(); return; }
        fuhgame::project::ModelMesh model;
        if (dragging) model.frames = {entry->source->frames[0]};
        else model.frames = entry->source->frames;
        model.surface = entry->source->surface;
        model.surfaceMaterial = entry->source->surfaceMaterial;
        fuhgame::project::applyMeshSettings(dragging ? sliderSettings() : entry->settings, model);
        for (std::size_t i = 0; i < model.frames.size(); ++i) model.frames[i] = fuhgame::project::wholeFrame(model, i);
        meshFrames_.clear();
        math::Vec3 low{1e9f,1e9f,1e9f}, high{-1e9f,-1e9f,-1e9f};
        for (const auto& frame : model.frames) { meshFrames_.emplace_back(); meshFrames_.back().setMeshData(frame); }
        const auto& vertices = model.frames[0].vertices;
        for (std::size_t i = 0; i + fuhgl::render::MeshData::kFloatsPerVertex <= vertices.size(); i += fuhgl::render::MeshData::kFloatsPerVertex) {
            low = {std::min(low.x,vertices[i]), std::min(low.y,vertices[i+1]), std::min(low.z,vertices[i+2])};
            high = {std::max(high.x,vertices[i]), std::max(high.y,vertices[i+1]), std::max(high.z,vertices[i+2])};
        }
        const auto size = high - low;
        std::ostringstream text;
        text << fuhgl::render::triangleCount(model.frames[0]) << " Dreiecke";
        if (entry->source->frames.size() > 1) text << ", " << entry->source->frames.size() << " Bilder";
        text << std::fixed << std::setprecision(1) << ", " << size.y << " m hoch";
        meshInfo_->text = text.str();
        // Frame the mesh once per selection; dragging "Größe" must visibly change its size.
        if (meshShown_ == entry->settings.id) return;
        meshShown_ = entry->settings.id;
        const float reach = std::max(0.05f, math::length(size));
        const auto middle = (low + high)*0.5f;
        meshCamera_.syncHome({middle, middle + math::Vec3{0.55f,0.35f,-0.95f}*(reach*1.45f), reach*0.02f, reach*60.f + 50.f});
    }
    void commitMesh(std::size_t field) {
        const auto id = selectedMesh();
        if (id.empty()) return;
        const auto next = sliderSettings();
        auto args = objectJson(); args.obj["id"] = stringJson(id);
        Json number; number.type = Json::Type::Number;
        if (field == 0) { number.number = next.percent; args.obj["percent"] = number; }
        else if (field == 1) { number.number = next.scale; args.obj["scale"] = number; }
        else if (field == 2) { number.number = next.yaw; args.obj["yaw"] = number; }
        else {
            auto tint = session_.meshSettings(id).tint; // a value outside the slider range survives
            tint[field - 3] = next.tint[field - 3];
            Json list; list.type = Json::Type::Array;
            for (double part : tint) { number.number = part; list.arr.push_back(number); }
            args.obj["tint"] = std::move(list);
        }
        invoke("mesh_set", args);
    }
    /// The selected mesh alone on a grid (1 m squares); animations play once per second.
    void renderMeshStage(int pixelWidth, int pixelHeight, float dt) {
        meshTime_ += dt;
        std::vector<fuhgl::render::DrawItem> draws;
        draws.push_back({&floor_,nullptr,math::translate({0,-0.13f,0})});
        for (int i = -3; i <= 3; ++i) {
            draws.push_back({&grid_,nullptr,math::translate({0,-0.05f,float(i)})});
            draws.push_back({&grid_,nullptr,math::translate({float(i),-0.05f,0}) * math::rotateY(math::radians(90.f))});
        }
        if (!meshFrames_.empty()) {
            const int row = meshList_->selected.get();
            const auto* source = row >= 0 && row < int(meshEntries_.size()) ? meshEntries_[std::size_t(row)].source.get() : nullptr;
            const auto index = fuhgame::project::animationFrame(meshFrames_.size(), source && source->seconds > 0.f ? source->seconds : 1.f, meshTime_);
            const auto shown = marksOpen() ? std::min(meshFrames_.size() - 1, std::size_t(markTime_->value.get() / 100.f * float(meshFrames_.size()) + 1e-4f)) : index;
            draws.push_back({&meshFrames_[shown],nullptr,math::Mat4{}});
            const auto marks = marksOpen() ? shownMarks() : std::vector<fuhgame::project::ModelMark>{};
            if (const int mark = markList_->selected.get(); mark >= 0 && mark < int(marks.size()) && source) {
                fuhgame::project::ModelMesh places; // the sockets at the size and turn the mesh is shown with
                places.sockets = source->sockets;
                fuhgame::project::applyMeshSettings(meshEntries_[std::size_t(row)].settings, places);
                const auto& o = marks[std::size_t(mark)].offset;
                const auto at = fuhgame::runtime::socketPoint(places.sockets, marks[std::size_t(mark)].socket, {{}, 0.f, {1.f,1.f,1.f}, shown}, {float(o[0]), float(o[1]), float(o[2])});
                draws.push_back({&spawnMarker_,nullptr,math::translate(at) * math::scale(math::Vec3{0.12f,0.12f,0.12f})});
            }
        }
        renderer_.clearLights();
        renderer_.setAmbient({0.38f,0.38f,0.38f}); // together about 1, so colours look as they are
        renderer_.addLight(fuhgl::render::Light::directional({-0.4f,-1.f,0.7f},{1.f,0.97f,0.9f},0.75f));
        if (!meshCamera_.ready()) meshCamera_.syncHome({{0.f,1.f,0.f},{2.f,2.f,-4.f},0.05f,100.f});
        auto camera = meshCamera_.camera();
        camera.fovY = editor_window::fitVerticalFov(camera.fovY, float(pixelWidth)/pixelHeight);
        renderer_.render(camera, draws, pixelWidth, pixelHeight);
    }
    ui::Panel* meshTab_ = nullptr;
    ui::ListBox* meshList_ = nullptr;
    ui::Label* meshInfo_ = nullptr;
    std::array<CommitSlider*, 6> meshSliders_{};
    std::array<ui::Label*, 6> meshValues_{};
    ui::Button* meshClip_ = nullptr;
    ui::Panel* meshMarksTab_ = nullptr;
    ui::Label *markName_ = nullptr, *markTimeValue_ = nullptr;
    ui::ListBox* markList_ = nullptr;
    ui::Button *meshMarksOpen_ = nullptr, *markAdd_ = nullptr, *markRemove_ = nullptr, *markSoundSet_ = nullptr, *markOriginal_ = nullptr;
    CommitSlider* markTime_ = nullptr;
    std::array<CommitSlider*, 3> markOffset_{};
    std::array<ui::Label*, 3> markOffsetValue_{};
    ui::ComboBox *markEffect_ = nullptr, *markSocket_ = nullptr;
    ui::Checkbox* markFollow_ = nullptr;
    ui::LineEdit* markSound_ = nullptr;
    std::optional<double> markWanted_; ///< choose the mark at this moment after a change
    CommitSlider* meshStride_ = nullptr;
    ui::Label *meshStrideLabel_ = nullptr, *meshStrideValue_ = nullptr;
    ui::Button *meshPlace_ = nullptr, *meshReset_ = nullptr, *meshReplace_ = nullptr, *meshRemove_ = nullptr;
    ui::LineEdit* meshFile_ = nullptr;
    std::vector<fuhgame::project::MeshLibrary::Entry> meshEntries_;
    std::vector<std::string> meshIds_;
    std::deque<fuhgl::render::Mesh> meshFrames_;
    std::string meshShown_, meshWanted_; ///< framed mesh; mesh to select after an import
    bool meshRefreshing_ = false;
    float meshTime_ = 0.f;

    // VFX-B.2.1: only registered recipes and stable layer IDs. All changes,
    // undo/redo and disk writes go through the same validated Session commands
    // as MCP; the widget state is a view of the current draft.
    void buildEffectTab() {
        auto& pane = tabPanel("EFFEKTE BEARBEITEN");
        effectTab_ = &pane;
        addLabel(pane,{0,0,266,18},"Vorhandenen Effekt wählen:",1.f);
        effectAssets_ = &pane.add<ui::ListBox>(); effectAssets_->rect = {0,20,266,45};
        effectAssets_->itemHeight = 21; effectAssets_->fontScale = 1.f;
        effectAssets_->selected.onChanged().connect([this] {
            if (!refreshing_) effectOpen_->enabled = effectAssets_->selected.get() >= 0;
        });
        effectOpen_ = &button(pane,{0,69,130,26},"Effekt öffnen",[this] {
            const int row = effectAssets_->selected.get();
            if (row < 0 || row >= int(effectAssetIds_.size())) return;
            auto args = objectJson(); args.obj["asset"] = stringJson(effectAssetIds_[std::size_t(row)]);
            invoke("effect_open",args);
        });
        effectOpen_->tooltip = "Öffnet das Rezept. Ungespeicherte Änderungen werden nicht verworfen.";
        button(pane,{136,69,130,26},"Neue Vorlage",[this] {
            effectTab_->visible = false; effectCreateTab_->visible = true;
            chooseEffectPreset("fire");
        }).tooltip = "Einen neuen Effekt aus Feuer oder Funken anlegen und speichern.";
        effectStatus_ = &addLabel(pane,{0,99,266,18},"Kein Effekt geöffnet",1.f);
        effectLayers_ = &pane.add<ui::ListBox>(); effectLayers_->rect = {0,121,266,47};
        effectLayers_->itemHeight = 21; effectLayers_->fontScale = 1.f;
        effectLayers_->tooltip = "Wähle die Partikel-, Licht- oder andere Schicht aus.";
        effectLayers_->selected.onChanged().connect([this] { if (!refreshing_) refreshEffectFields(); });
        effectStructureOpen_ = &button(pane,{0,169,130,25},"Schichten verwalten",[this] {
            effectStructureLayers_->selected = effectLayers_->selected.get();
            effectTab_->visible = false; effectStructureTab_->visible = true;
            refreshEffectTab();
            suggestEffectLayerId();
        });
        effectStructureOpen_->tooltip = "Partikel, Licht, Strahlen und Decals hinzufügen, Schichten verschieben oder entfernen.";
        effectTimelineOpen_ = &button(pane,{136,169,130,25},"Zeitachse",[this] {
            effectTimelineLayers_->selected = effectLayers_->selected.get();
            effectTab_->visible = false; effectTimelineTab_->visible = true;
            refreshEffectTab();
        });
        effectTimelineOpen_->tooltip = "Dauer, Wiederholung und Schichtfenster einstellen.";
        effectCurveOpen_ = &button(pane,{0,196,266,26},"Lichtkurve",[this] {
            openEffectCurve(editor_effect::CurveTarget::LayerTime);
        });
        effectCurveOpen_->tooltip = "Lichtstärke oder Geburtenrate im Schichtfenster bearbeiten.";
        effectSoundLoop_ = &button(pane,{0,196,266,26},"Klang wiederholen: nein",[this] {
            if (const auto* layer = selectedEffectLayer()) patchEffectLayer(editor_effect::soundLoopPatch(!editor_effect::soundLoops(*layer)));
        });
        effectSoundLoop_->tooltip = "Ja: Der Klang läuft, bis die Schicht endet, zum Beispiel ein Knistern. Nein: Er spielt einmal.";
        effectColorCurveOpen_ = &button(pane,{136,196,130,26},"Farbkurve",[this] {
            openEffectCurve(editor_effect::CurveTarget::ParticleColor);
        });
        effectColorCurveOpen_->tooltip = "RGB-Faktoren über das individuelle Partikelalter bearbeiten.";
        effectSizeCurveOpen_ = &button(pane,{0,224,130,26},"Größenkurve",[this] {
            openEffectCurve(editor_effect::CurveTarget::ParticleSize);
        });
        effectSizeCurveOpen_->tooltip = "Größe der einzelnen Partikel über ihre Lebenszeit bearbeiten.";
        effectAlphaCurveOpen_ = &button(pane,{136,224,130,26},"Deckkraftkurve",[this] {
            openEffectCurve(editor_effect::CurveTarget::ParticleAlpha);
        });
        effectAlphaCurveOpen_->tooltip = "Deckkraft der einzelnen Partikel über ihre Lebenszeit bearbeiten.";
        effectBurstOpen_ = &button(pane,{0,254,130,26},"Spawn-Bursts",[this] {
            effectTab_->visible=false; effectBurstTab_->visible=true;
            refreshEffectTab();
        });
        effectBurstOpen_->tooltip="Einzelne Partikelstöße zu frei wählbaren Zeiten im Schichtfenster.";
        effectRibbonOpen_ = &button(pane,{0,254,130,26},"Pfadpunkte",[this] {
            effectTab_->visible=false; effectRibbonTab_->visible=true;
            refreshEffectTab();
        });
        effectRibbonOpen_->tooltip="Lokale XYZ-Punkte, Breite und Mischung der Trail-Schicht bearbeiten.";
        effectReferenceOpen_ = &button(pane,{136,254,130,26},"Asset wählen",[this] {
            effectTab_->visible=false; effectReferenceTab_->visible=true;
            refreshEffectTab();
        });
        effectReferenceOpen_->tooltip="Bild, 3D-Modell oder Klang der Schicht auswählen oder aus einer Datei holen.";
        const char* labels[] = {"Stärke", "Größe", "Partikel/s"};
        const char* tips[] = {"Stärke: 0 bis 100", "Größe: 0.001 bis 1000",
                              "Geburten pro Sekunde (0 bis 1000), vor Multiplikation mit Stärke"};
        for (std::size_t i = 0; i < effectFields_.size(); ++i) {
            const float y = 284.f + float(i)*29.f;
            effectFieldLabels_[i] = &addLabel(pane,{0,y+4,130,18},labels[i],1.f);
            auto& field = pane.add<ui::LineEdit>(); effectFields_[i] = &field;
            field.rect = {138,y,128,26}; field.maxLength = 24;
            field.selectAllOnFocus = true; field.tooltip = tips[i];
        }
        effectApply_ = &button(pane,{0,372,266,26},"Werte übernehmen",[this]{ applyEffectFields(); });
        effectApply_->tooltip = "Übernimmt die eingegebenen Zahlen als einen rückgängig machbaren Schritt.";
        effectColor_ = &addLabel(pane,{0,402,266,18},"Farbe",1.f);
        effectColors_[0] = &button(pane,{0,424,86,26},"Feuerrot",[this]{ setEffectColor(1.0,0.26,0.035); });
        effectColors_[1] = &button(pane,{90,424,86,26},"Grün",[this]{ setEffectColor(0.12,1.0,0.12); });
        effectColors_[2] = &button(pane,{180,424,86,26},"Blau",[this]{ setEffectColor(0.2,0.55,1.0); });
        for (auto* control : effectColors_) control->tooltip = "Ändert die Schichtfarbe, behält die Deckkraft. Zahlen zuerst übernehmen.";
        effectUndo_ = &button(pane,{0,456,130,26},"Effekt zurück",[this]{ invoke("effect_undo",objectJson()); });
        effectRedo_ = &button(pane,{136,456,130,26},"Effekt wiederholen",[this]{ invoke("effect_redo",objectJson()); });
        effectSave_ = &button(pane,{0,488,266,26},"Effekt speichern",[this]{ invoke("effect_save",objectJson()); });
        effectSave_->tooltip = "Speichert nur das Rezept; ein laufendes Spiel behält seine bisherige Fassung.";
        effectClose_ = &button(pane,{0,520,130,26},"Effekt schließen",[this]{ command("effect_close {\"discard\":false}"); });
        effectDiscard_ = &button(pane,{136,520,130,26},"Entwurf verwerfen",[this]{ command("effect_close {\"discard\":true}"); });
        effectDiscard_->tooltip = "Verwirft alle noch nicht gespeicherten Rezeptänderungen und schließt den Entwurf.";
        effectPreviewStart_ = &button(pane,{0,552,266,26},"Vorschau starten",[this] {
            invoke("effect_preview_start",objectJson());
        });
        effectPreviewStart_->tooltip = "Zeigt den aktuellen Entwurf auf einer neutralen 3D-Bühne ab Zeit null, auch ungespeichert.";
        effectPreviewPause_ = &button(pane,{0,584,130,26},"Vorschau Pause",[this] {
            command(session_.effectPreview().paused() ?
                "effect_preview_pause {\"paused\":false}" : "effect_preview_pause {\"paused\":true}");
        });
        effectPreviewStop_ = &button(pane,{136,584,130,26},"Vorschau Stopp",[this] {
            invoke("effect_preview_stop",objectJson());
        });
    }
    // A compact separate page keeps the existing inspector focused. The same
    // effect_create / project_save / effect_open commands are available to MCP.
    void buildEffectCreateTab() {
        auto& pane = tabPanel("NEUER EFFEKT");
        effectCreateTab_ = &pane;
        button(pane,{0,0,266,26},"Zurück zu Effekten",[this]{ showTab(7); });
        addLabel(pane,{0,38,266,18},"1. Vorlage wählen",1.f);
        button(pane,{0,62,130,30},"Feuer",[this]{ chooseEffectPreset("fire"); })
            .tooltip = "Ein fortlaufendes Feuer mit Flammen und warmem Licht.";
        button(pane,{136,62,130,30},"Funken",[this]{ chooseEffectPreset("sparks"); })
            .tooltip = "Ein kurzer Effekt mit fliegenden Funken und Licht.";
        effectPresetLabel_ = &addLabel(pane,{0,100,266,18},"",1.f);
        addLabel(pane,{0,136,266,18},"2. Name",1.f);
        effectNewName_ = &pane.add<ui::LineEdit>(); effectNewName_->rect = {0,158,266,28};
        effectNewName_->selectAllOnFocus = true; effectNewName_->maxLength = 128;
        addLabel(pane,{0,198,266,18},"Kennung (optional ändern)",1.f);
        effectNewId_ = &pane.add<ui::LineEdit>(); effectNewId_->rect = {0,220,266,28};
        effectNewId_->maxLength = 64; effectNewId_->selectAllOnFocus = true;
        effectNewId_->tooltip = "Stabile eindeutige Kennung: Kleinbuchstaben, Zahlen, - _ .";
        button(pane,{0,262,266,30},"Anlegen und speichern",[this]{ createEffectFromPreset(); })
            .tooltip = "Erstellt ein neues Rezept, speichert die Registrierung und öffnet es. Vorhandene Dateien bleiben unverändert.";
        auto& hint = addLabel(pane,{0,306,266,76},"",1.f);
        hint.text = "Vorher Projekt speichern und Spiel stoppen.\nRückgängig entfernt die Registrierung,\nnicht die Rezeptdatei.";
        hint.wrap = true;
    }
    // Separate page: the structure list remains readable while the numeric
    // inspector stays compact. Both pages read only the shared draft snapshot.
    void buildEffectStructureTab() {
        auto& pane = tabPanel("SCHICHTEN");
        effectStructureTab_ = &pane;
        button(pane,{0,0,266,26},"Zurück zu Effekten",[this] {
            effectLayers_->selected = effectStructureLayers_->selected.get();
            showTab(7);
        });
        effectStructureStatus_ = &addLabel(pane,{0,32,266,18},"",1.f);
        effectStructureLayers_ = &pane.add<ui::ListBox>();
        effectStructureLayers_->rect = {0,54,266,90};
        effectStructureLayers_->itemHeight = 21; effectStructureLayers_->fontScale = 1.f;
        effectStructureLayers_->selected.onChanged().connect([this] {
            if (!refreshing_) refreshStructureButtons();
        });
        effectMoveUp_ = &button(pane,{0,148,130,26},"Nach oben",[this]{ moveEffectLayer(-1); });
        effectMoveDown_ = &button(pane,{136,148,130,26},"Nach unten",[this]{ moveEffectLayer(1); });
        effectRemoveLayer_ = &button(pane,{0,178,266,26},"Schicht entfernen",[this] {
            const int row = effectStructureLayers_->selected.get();
            if (row < 0 || row >= int(effectLayerIds_.size())) return;
            auto args = objectJson(); args.obj["layer"] = stringJson(effectLayerIds_[std::size_t(row)]);
            invoke("effect_remove_layer",args);
        });
        effectRemoveLayer_->tooltip = "Entfernt nur die Schicht im Entwurf. Mit Rückgängig wiederherstellen.";
        addLabel(pane,{0,208,266,18},"Neue Kennung (änderbar)",1.f);
        effectLayerId_ = &pane.add<ui::LineEdit>(); effectLayerId_->rect = {0,228,266,26};
        effectLayerId_->maxLength = 128; effectLayerId_->selectAllOnFocus = true;
        effectAddParticles_ = &button(pane,{0,258,86,26},"+ Partikel",[this]{ addEffectLayer("particles"); });
        effectAddLight_ = &button(pane,{90,258,86,26},"+ Licht",[this]{ addEffectLayer("light"); });
        effectAddTrail_ = &button(pane,{180,258,86,26},"+ Strahl",[this]{ addEffectLayer("trail"); });
        effectAddTrail_->tooltip = "Sichtbaren Strahl mit zwei Pfadpunkten im Entwurf anlegen.";
        effectStructureUndo_ = &button(pane,{0,405,130,26},"Effekt zurück",[this]{ invoke("effect_undo",objectJson()); });
        effectStructureRedo_ = &button(pane,{136,405,130,26},"Effekt wiederholen",[this]{ invoke("effect_redo",objectJson()); });
        effectStructureSave_ = &button(pane,{0,435,266,26},"Effekt speichern",[this]{ invoke("effect_save",objectJson()); });
        effectAddShake_ = &button(pane,{0,465,266,26},"+ Kamera-Ruck",[this]{ addEffectLayer("shake"); });
        effectAddShake_->tooltip = "Kurzer Ruck der Kamera, wenn die Schicht beginnt. Spieler können ihn abschalten.";
        effectAddFire_ = &button(pane,{0,495,130,26},"+ Feuer",[this]{ addEffectLayer("fire"); });
        effectAddFire_->tooltip = "Räumliche Flamme. Der Editor und die Standardgrafik zeigen dafür eine Partikelflamme.";
        effectAddHaze_ = &button(pane,{136,495,130,26},"+ Hitzeflimmern",[this]{ addEffectLayer("haze"); });
        effectAddHaze_->tooltip = "Flimmernde heiße Luft. Nur auf der hohen Grafikstufe zu sehen, nicht im Editor.";
        addLabel(pane,{0,288,266,18},"Aus Datei: Bild, Modell oder Klang",1.f);
        effectDecalAssets_ = &pane.add<ui::ListBox>();
        effectDecalAssets_->rect = {0,308,266,63};
        effectDecalAssets_->itemHeight = 21; effectDecalAssets_->fontScale = 1.f;
        effectDecalAssets_->selected.onChanged().connect([this] {
            if (!refreshing_) refreshStructureButtons();
        });
        const auto addFile = [this](const char* kind) {
            const int row = effectDecalAssets_->selected.get();
            if (row >= 0 && std::size_t(row) < effectDecalAssetIds_.size())
                addEffectLayer(kind, effectDecalAssetIds_[std::size_t(row)]);
        };
        effectAddDecal_ = &button(pane,{0,375,86,26},"+ Decal",[addFile]{ addFile("decal"); });
        effectAddMesh_ = &button(pane,{90,375,86,26},"+ Mesh",[addFile]{ addFile("mesh"); });
        effectAddMesh_->tooltip = "Das gewählte 3D-Modell als Schicht im Entwurf anlegen.";
        effectAddSound_ = &button(pane,{180,375,86,26},"+ Klang",[addFile]{ addFile("sound"); });
        effectAddSound_->tooltip = "Den gewählten Klang als Schicht im Entwurf anlegen. Er folgt dem Effekt.";
        effectAddDecal_->tooltip = "Marke mit dem gewählten Bild im Entwurf anlegen. Nur High-Player projiziert Decals.";
    }
    // C.1: time windows already exist in the v1 recipe and the Player.
    // Present them without duplicating playback, validation or history.
    void buildEffectTimelineTab() {
        auto& pane = tabPanel("ZEITACHSE");
        effectTimelineTab_ = &pane;
        button(pane,{0,0,266,26},"Zurück zu Effekten",[this] {
            effectLayers_->selected = effectTimelineLayers_->selected.get();
            showTab(7);
        });
        effectTimelineStatus_ = &addLabel(pane,{0,29,266,18},"",1.f);
        addLabel(pane,{0,50,130,20},"Dauer (s)",1.f);
        auto& duration = pane.add<ui::LineEdit>(); effectTimelineFields_[0] = &duration;
        duration.rect = {138,48,128,26}; duration.maxLength = 24; duration.selectAllOnFocus = true;
        duration.tooltip = "0.001 bis 600 Sekunden; alle Schichten müssen in die Dauer passen.";
        effectTimelineLoop_ = &pane.add<ui::Checkbox>();
        effectTimelineLoop_->rect = {0,78,130,24}; effectTimelineLoop_->label = "Wiederholen";
        effectTimelineLoop_->fontScale = 1.f;
        effectTimelineApply_ = &button(pane,{136,77,130,26},"Dauer übernehmen",[this]{ applyEffectTimeline(); });
        effectTimelineApply_->tooltip = "Dauer und Wiederholung gemeinsam übernehmen.";
        auto& seek = pane.add<ui::LineEdit>(); effectSeekTime_ = &seek;
        seek.rect = {0,104,130,24}; seek.maxLength = 24; seek.selectAllOnFocus = true;
        seek.placeholder = "Zeit in s";
        seek.tooltip = "Vorschau-Zeit in Sekunden (0 bis Dauer).";
        effectSeek_ = &button(pane,{136,103,130,26},"Springen (s)",[this] {
            Json seconds;
            if (!io::parseJson(effectSeekTime_->text.get(),seconds) || !seconds.isNumber()) {
                say("Bitte eine gültige Vorschau-Zeit in Sekunden eingeben."); return;
            }
            auto args = objectJson(); args.obj["seconds"] = seconds;
            invoke("effect_preview_seek",args);
        });
        effectSeek_->tooltip = "Von vorne bis zur Zeit simulieren und dort pausieren. Nur Vorschau, kein Rezept-Edit.";
        effectTimelineChart_ = &pane.add<EffectTimelineChart>();
        effectTimelineChart_->rect = {0,130,266,80};
        effectTimelineChart_->tooltip = "Balken: aktive Zeit; hell markiert die gewählte Schicht. Weitere Schichten in der Liste auswählen.";
        effectTimelineLayers_ = &pane.add<ui::ListBox>();
        effectTimelineLayers_->rect = {0,214,266,66};
        effectTimelineLayers_->itemHeight = 21; effectTimelineLayers_->fontScale = 1.f;
        effectTimelineLayers_->selected.onChanged().connect([this] {
            if (!refreshing_) refreshTimelineFields(false);
        });
        const char* labels[] = {"Start (s)","Ende (s)"};
        for (std::size_t index = 0; index < 2; ++index) {
            const float y = 284.f + float(index)*29.f;
            addLabel(pane,{0,y+3,130,18},labels[index],1.f);
            auto& field = pane.add<ui::LineEdit>(); effectTimelineFields_[index+1] = &field;
            field.rect = {138,y,128,26}; field.maxLength = 24; field.selectAllOnFocus = true;
            field.tooltip = "0 <= Start < Ende <= Dauer; am Ende stoppt die Schicht.";
        }
        effectWindowApply_ = &button(pane,{0,344,266,26},"Zeitfenster übernehmen",[this]{ applyEffectWindow(); });
        effectTimelineUndo_ = &button(pane,{0,374,130,26},"Effekt zurück",[this]{ invoke("effect_undo",objectJson()); });
        effectTimelineRedo_ = &button(pane,{136,374,130,26},"Effekt wiederholen",[this]{ invoke("effect_redo",objectJson()); });
        effectTimelineSave_ = &button(pane,{0,404,266,26},"Effekt speichern",[this]{ invoke("effect_save",objectJson()); });
        effectTimelinePlay_ = &button(pane,{0,434,266,26},"Vorschau starten",[this]{ invoke("effect_preview_start",objectJson()); });
        effectTimelinePause_ = &button(pane,{0,464,130,26},"Vorschau Pause",[this] {
            command(session_.effectPreview().paused() ?
                "effect_preview_pause {\"paused\":false}" : "effect_preview_pause {\"paused\":true}");
        });
        effectTimelineStop_ = &button(pane,{136,464,130,26},"Vorschau Stopp",[this]{ invoke("effect_preview_stop",objectJson()); });
    }
    void openEffectCurve(editor_effect::CurveTarget target) {
        const auto* layer=selectedEffectLayer();
        if (!layer || !editor_effect::curveField(*layer,target)) return;
        if (effectCurveTarget_!=target) {
            effectCurvePoint_=0;
            effectCurveChannel_=1;
        }
        effectCurveTarget_=target;
        effectTab_->visible=false; effectCurveTab_->visible=true;
        refreshEffectTab();
    }
    // A separate curve page keeps beginner controls simple. Every button that
    // edits an envelope uses effect_patch_layer, just like the MCP interface.
    void buildEffectCurveTab() {
        auto& pane=tabPanel("KURVE");
        effectCurveTab_=&pane;
        button(pane,{0,0,266,26},"Zurück zu Effekten",[this]{ showTab(7); });
        effectCurveStatus_=&addLabel(pane,{0,30,266,18},"",1.f);
        effectCurveChart_=&pane.add<EffectCurveChart>();
        effectCurveChart_->rect={0,53,266,104};
        effectCurveChart_->tooltip="Zeit im Schichtfenster (waagerecht) und relative Lichtstärke (senkrecht).";
        effectCurveSelection_=&addLabel(pane,{0,161,266,18},"",1.f);
        effectCurvePrevious_=&button(pane,{0,183,130,26},"Voriger Punkt",[this] {
            if (effectCurvePoint_>0) --effectCurvePoint_;
            refreshCurveFields();
        });
        effectCurveNext_=&button(pane,{136,183,130,26},"Nächster Punkt",[this] {
            ++effectCurvePoint_; refreshCurveFields();
        });
        const char* labels[]={"Zeit (0 bis 1)","Stärke (0 bis 1)"};
        for (std::size_t index=0;index<2;++index) {
            const float x=float(index)*136.f;
            auto& label=addLabel(pane,{x,213,130,18},labels[index],1.f);
            if (index==0) effectCurveProgressLabel_=&label;
            else effectCurveFactorLabel_=&label;
            auto& field=pane.add<ui::LineEdit>(); effectCurveFields_[index]=&field;
            field.rect={x,233,130,26}; field.maxLength=24; field.selectAllOnFocus=true;
        }
        effectCurveFields_[0]->tooltip="Fortschritt im Schichtfenster; erster und letzter Zeitpunkt bleiben fest.";
        effectCurveFields_[1]->tooltip="0 = aus, 1 = volle eingestellte Lichtstärke.";
        effectCurveApply_=&button(pane,{0,263,266,26},"Punkt übernehmen",[this] { applyCurvePoint(); });
        effectCurveInsert_=&button(pane,{0,293,130,26},"Punkt hinzufügen",[this] {
            const auto* layer=selectedEffectLayer(); Json changes; std::size_t inserted=0;
            if (!layer || !editor_effect::insertCurvePoint(*layer,effectCurvePoint_,changes,inserted,effectCurveTarget_)) {
                say("Kein weiterer Punkt in diesem Intervall möglich."); return;
            }
            effectCurvePoint_=inserted; patchEffectLayer(std::move(changes));
        });
        effectCurveRemove_=&button(pane,{136,293,130,26},"Punkt entfernen",[this] {
            const auto* layer=selectedEffectLayer(); Json changes;
            if (layer && editor_effect::removeCurvePoint(*layer,effectCurvePoint_,changes,effectCurveTarget_)) {
                --effectCurvePoint_; patchEffectLayer(std::move(changes));
            }
        });
        effectCurvePreset_=&button(pane,{0,323,130,26},"Lichtpuls",[this] {
            const auto* layer=selectedEffectLayer();
            if (!layer || !editor_effect::curveField(*layer,effectCurveTarget_)) return;
            effectCurvePoint_=1; patchEffectLayer(editor_effect::presetCurvePatch(*layer,effectCurveTarget_));
        });
        effectCurveConstant_=&button(pane,{136,323,130,26},"Konstant",[this] {
            const auto* layer=selectedEffectLayer();
            if (!layer || !editor_effect::curveField(*layer,effectCurveTarget_)) return;
            effectCurvePoint_=0; patchEffectLayer(editor_effect::constantCurvePatch(*layer,effectCurveTarget_));
        });
        effectCurvePreset_->tooltip="Von dunkel über volle Stärke zur Mitte zurück zu dunkel. Ersetzt die Kurve.";
        effectCurveConstant_->tooltip="Entfernt die Kurve; das Licht bleibt gleich stark.";
        effectCurveUndo_=&button(pane,{0,353,130,26},"Effekt zurück",[this]{ invoke("effect_undo",objectJson()); });
        effectCurveRedo_=&button(pane,{136,353,130,26},"Effekt wiederholen",[this]{ invoke("effect_redo",objectJson()); });
        effectCurveSave_=&button(pane,{0,383,266,26},"Effekt speichern",[this]{ invoke("effect_save",objectJson()); });
        effectCurvePlay_=&button(pane,{0,413,266,26},"Vorschau starten",[this]{ invoke("effect_preview_start",objectJson()); });
        effectCurvePause_=&button(pane,{0,443,130,26},"Vorschau Pause",[this] {
            command(session_.effectPreview().paused() ?
                "effect_preview_pause {\"paused\":false}" : "effect_preview_pause {\"paused\":true}");
        });
        effectCurveStop_=&button(pane,{136,443,130,26},"Vorschau Stopp",[this]{ invoke("effect_preview_stop",objectJson()); });
        auto& seek=pane.add<ui::LineEdit>(); effectCurveSeekTime_=&seek;
        seek.rect={0,473,130,26}; seek.maxLength=24; seek.selectAllOnFocus=true;
        seek.placeholder="Zeit in s";
        effectCurveSeek_=&button(pane,{136,473,130,26},"Springen (s)",[this] {
            Json seconds;
            if (!io::parseJson(effectCurveSeekTime_->text.get(),seconds) || !seconds.isNumber()) {
                say("Bitte eine gültige Vorschau-Zeit in Sekunden eingeben."); return;
            }
            auto args=objectJson(); args.obj["seconds"]=seconds; invoke("effect_preview_seek",args);
        });
        // Selecting a channel only changes the chart and input view. The key
        // time is shared by all three components, never independently edited.
        const char* channelNames[]={"Rot (R)","Grün (G)","Blau (B)"};
        for (std::size_t index=0;index<effectColorChannels_.size();++index) {
            effectColorChannels_[index]=&button(pane,{float(index)*90.f,503,86,26},channelNames[index],[this,index] {
                effectCurveChannel_=index+1;
                refreshCurveFields();
            });
            effectColorChannels_[index]->tooltip="Diesen RGB-Kanal anzeigen und bearbeiten.";
        }
    }
    void refreshCurveFields() {
        const auto* layer=selectedEffectLayer();
        const auto asset=effectSnapshot_.at("asset").str;
        const auto layerId=layer ? layer->at("id").str : std::string{};
        if (asset!=effectCurveAsset_ || layerId!=effectCurveLayer_) {
            effectCurvePoint_=0; effectCurveAsset_=asset; effectCurveLayer_=layerId;
        }
        auto points=editor_effect::curvePoints(layer ? *layer : Json{},effectCurveTarget_);
        const bool available=!points.arr.empty();
        const bool particles=layer && layer->at("kind").str=="particles";
        // Same page, chart, history and patch path for all supported envelopes.
        // A particle-age curve has no single playhead: each particle has its own age.
        const bool particleSize=effectCurveTarget_==editor_effect::CurveTarget::ParticleSize;
        const bool particleAlpha=effectCurveTarget_==editor_effect::CurveTarget::ParticleAlpha;
        const bool particleColor=effectCurveTarget_==editor_effect::CurveTarget::ParticleColor;
        const bool particleAge=editor_effect::isParticleAgeCurve(effectCurveTarget_);
        const std::size_t channel=particleColor ? effectCurveChannel_ : 1;
        const char* channelLabels[]={"Rot (0-1)","Grün (0-1)","Blau (0-1)"};
        effectCurveChart_->channel=channel;
        for (std::size_t index=0;index<effectColorChannels_.size();++index) {
            effectColorChannels_[index]->visible=particleColor;
            effectColorChannels_[index]->enabled=available && channel!=index+1;
        }
        effectCurveChart_->particleAge=particleAge;
        effectCurveProgressLabel_->text=particleAge ? "Alter (0-1)" : "Zeit (0-1)";
        effectCurveFields_[0]->tooltip=particleAge ?
            "Individuelles Partikelalter; Geburt=0, Lebensende=1. Endpunkte bleiben fest." :
            "Fortschritt im Schichtfenster; erster und letzter Zeitpunkt bleiben fest.";
        effectCurveFactorLabel_->text=particleColor ? channelLabels[channel-1] : particleAlpha ? "Deckkraft" : particleSize ? "Größe (0-1)" :
            particles ? "Rate (0-1)" : "Stärke (0-1)";
        effectCurveChart_->tooltip=particleColor ?
            "Individuelles Partikelalter (waagerecht) und ausgewählter RGB-Faktor (senkrecht)." :
            particleAlpha ?
            "Individuelles Partikelalter (waagerecht) und relativer Deckkraftfaktor (senkrecht)." :
            particleSize ?
            "Individuelles Partikelalter (waagerecht) und relativer Größenfaktor (senkrecht)." :
            particles ?
            "Zeit im Schichtfenster (waagerecht) und relative Geburtenrate (senkrecht)." :
            "Zeit im Schichtfenster (waagerecht) und relative Lichtstärke (senkrecht).";
        effectCurveFields_[1]->tooltip=particleColor ?
            "0 = kein Anteil dieses Farbkanals, 1 = unverändert. Keine Deckkraftänderung." :
            particleAlpha ?
            "0 = unsichtbar, 1 = volle Deckkraft der Schichtfarbe. Die Simulation läuft weiter." :
            particleSize ?
            "0 = unsichtbar, 1 = volle Größe inklusive Wachstum." : particles ? "0 = keine neuen Partikel, 1 = volle Geburtenrate." :
            "0 = aus, 1 = volle eingestellte Lichtstärke.";
        effectCurvePreset_->text=particleColor ? "Rot ausblenden" : particleAlpha ? "Ein/Ausblenden" : particleSize ? "Schrumpfen" : particles ? "Ansteigen" : "Lichtpuls";
        effectCurvePreset_->tooltip=particleColor ?
            "Rot von voller Stärke bis zur Mitte ausblenden; Grün und Blau unverändert. Ersetzt die RGB-Kurve." :
            particleAlpha ?
            "Von unsichtbar über volle Deckkraft zur Mitte zurück zu unsichtbar. Ersetzt die Kurve." :
            particleSize ?
            "Volle Größe bei Geburt, dann bis zum Lebensende schrumpfen. Ersetzt die Kurve." : particles ? "Kurze Pause, dann volle Geburtenrate. Ersetzt die Kurve." :
            "Von dunkel über volle Stärke zur Mitte zurück zu dunkel. Ersetzt die Kurve.";
        effectCurveConstant_->tooltip=particleColor ?
            "Entfernt nur die RGB-Kurve; Grundfarbe und Deckkraft bleiben." :
            particleAlpha ?
            "Entfernt nur die Deckkraftkurve; Schichtfarbe und übrige Alterseffekte bleiben." :
            particleSize ?
            "Entfernt nur die Größenkurve; Grundgröße und Wachstum bleiben." : particles ? "Entfernt die Kurve; die Geburtenrate bleibt konstant." :
            "Entfernt die Kurve; das Licht bleibt gleich stark.";
        if (available) effectCurvePoint_=std::min(effectCurvePoint_,points.arr.size()-1);
        else effectCurvePoint_=0;
        const bool interior=available && effectCurvePoint_>0 && effectCurvePoint_+1<points.arr.size();
        effectCurveStatus_->text=available ? layerId+
            (effectSnapshot_.at("dirty").asBool() ? " * (Entwurf)" : " (gespeichert)") : "Wähle Partikel oder Licht";
        effectCurveSelection_->text=available ? "Punkt "+std::to_string(effectCurvePoint_+1)+
            " / "+std::to_string(points.arr.size())+(particleColor ? " | "+std::string(channelLabels[channel-1]) : "") : "Keine Kurve";
        effectCurveFields_[0]->enabled=interior;
        effectCurveFields_[1]->enabled=available;
        for (std::size_t index=0;index<2;++index)
            effectCurveFields_[index]->text=available ? numberText(points.arr[effectCurvePoint_][index==0 ? 0 : channel].number) : std::string{};
        effectCurvePrevious_->enabled=available && effectCurvePoint_>0;
        effectCurveNext_->enabled=available && effectCurvePoint_+1<points.arr.size();
        effectCurveApply_->enabled=effectCurvePreset_->enabled=effectCurveConstant_->enabled=available;
        effectCurveInsert_->enabled=available && points.arr.size()<fuhgame::project::EffectLayer::maxCurveKeys;
        effectCurveRemove_->enabled=interior;
        effectCurveUndo_->enabled=effectSnapshot_.at("canUndo").asBool();
        effectCurveRedo_->enabled=effectSnapshot_.at("canRedo").asBool();
        effectCurveSave_->enabled=effectSnapshot_.at("dirty").asBool();
        effectCurveChart_->points=std::move(points);
        effectCurveChart_->selected=available ? int(effectCurvePoint_) : -1;
    }
    void applyCurvePoint() {
        const auto* layer=selectedEffectLayer();
        if (!layer || !effectCurveApply_->enabled) return;
        const auto points=editor_effect::curvePoints(*layer,effectCurveTarget_);
        if (effectCurvePoint_ >= points.arr.size()) return;
        const auto& point=points.arr[effectCurvePoint_];
        const std::size_t channel=effectCurveTarget_==editor_effect::CurveTarget::ParticleColor ? effectCurveChannel_ : 1;
        const std::array<std::string,2> displayed{numberText(point[0].number),numberText(point[channel].number)};
        const std::array<std::string,2> edited{effectCurveFields_[0]->text.get(),effectCurveFields_[1]->text.get()};
        Json changes;
        if (!editor_effect::curvePointPatch(*layer,effectCurvePoint_,displayed,edited,changes,effectCurveTarget_,channel)) {
            say("Bitte gültige Zahlen für den Punkt eingeben."); return;
        }
        if (!changes.obj.empty()) patchEffectLayer(std::move(changes));
    }
    // C.4.2: an editable list of discrete birth requests, not a curve.
    // Every edit uses the one validated recipe patch and preview/history path.
    void buildEffectBurstTab() {
        auto& pane=tabPanel("PARTIKELSTÖSSE");
        effectBurstTab_=&pane;
        button(pane,{0,0,266,26},"Zurück zu Effekten",[this]{ showTab(7); });
        effectBurstStatus_=&addLabel(pane,{0,30,266,18},"",1.f);
        addLabel(pane,{0,51,266,18},"Zeit ab Schichtstart / Anzahl",1.f);
        effectBurstRows_=&pane.add<ui::ListBox>();
        effectBurstRows_->rect={0,72,266,108};
        effectBurstRows_->itemHeight=21; effectBurstRows_->fontScale=1.f;
        effectBurstRows_->selected.onChanged().connect([this] {
            if (refreshing_) return;
            effectBurstRow_=effectBurstRows_->selected.get();
            refreshBurstFields();
        });
        effectBurstPrev_=&button(pane,{0,184,130,26},"Voriger Stoß",[this] {
            effectBurstRows_->selected=effectBurstRow_-1;
        });
        effectBurstNext_=&button(pane,{136,184,130,26},"Nächster Stoß",[this] {
            effectBurstRows_->selected=effectBurstRow_+1;
        });
        const char* labels[]={"Sekunden","Anzahl"};
        for (std::size_t index=0;index<2;++index) {
            const float x=float(index)*136.f;
            addLabel(pane,{x,214,130,18},labels[index],1.f);
            auto& field=pane.add<ui::LineEdit>(); effectBurstFields_[index]=&field;
            field.rect={x,234,130,26}; field.maxLength=24; field.selectAllOnFocus=true;
        }
        effectBurstFields_[0]->tooltip="Sekunden ab Schichtstart, kleiner als die Schichtdauer.";
        effectBurstFields_[1]->tooltip="Ganze Partikelanzahl von 1 bis 4096.";
        effectBurstAdd_=&button(pane,{0,264,130,26},"Stoß hinzufügen",[this]{ applyBurstPoint(true); });
        effectBurstAdd_->tooltip="Fügt die eingegebene Zeit und Anzahl als neuen Stoß ein.";
        effectBurstApply_=&button(pane,{136,264,130,26},"Stoß übernehmen",[this]{ applyBurstPoint(false); });
        effectBurstApply_->tooltip="Ändert nur den ausgewählten Stoß; Zeiten müssen aufsteigend bleiben.";
        effectBurstRemove_=&button(pane,{0,294,266,26},"Stoß entfernen",[this] {
            const auto* layer=selectedEffectLayer(); Json changes;
            if (layer && editor_effect::removeBurstPoint(*layer,effectBurstRow_,changes))
                patchEffectLayer(std::move(changes));
        });
        effectBurstUndo_=&button(pane,{0,324,130,26},"Effekt zurück",[this]{ invoke("effect_undo",objectJson()); });
        effectBurstRedo_=&button(pane,{136,324,130,26},"Effekt wiederholen",[this]{ invoke("effect_redo",objectJson()); });
        effectBurstSave_=&button(pane,{0,354,266,26},"Effekt speichern",[this]{ invoke("effect_save",objectJson()); });
        effectBurstPlay_=&button(pane,{0,384,266,26},"Vorschau starten",[this]{ invoke("effect_preview_start",objectJson()); });
        effectBurstPause_=&button(pane,{0,414,130,26},"Vorschau Pause",[this] {
            command(session_.effectPreview().paused() ?
                "effect_preview_pause {\"paused\":false}" : "effect_preview_pause {\"paused\":true}");
        });
        effectBurstStop_=&button(pane,{136,414,130,26},"Vorschau Stopp",[this]{ invoke("effect_preview_stop",objectJson()); });
        auto& seek=pane.add<ui::LineEdit>(); effectBurstSeekTime_=&seek;
        seek.rect={0,444,130,26}; seek.maxLength=24; seek.selectAllOnFocus=true;
        seek.placeholder="Zeit in s";
        effectBurstSeek_=&button(pane,{136,444,130,26},"Springen (s)",[this] {
            Json seconds;
            if (!io::parseJson(effectBurstSeekTime_->text.get(),seconds) || !seconds.isNumber()) {
                say("Bitte eine gültige Vorschau-Zeit in Sekunden eingeben."); return;
            }
            auto args=objectJson(); args.obj["seconds"]=seconds; invoke("effect_preview_seek",args);
        });
        auto& hint=addLabel(pane,{0,478,266,60},"Max. 16 Stöße. Die normale Partikelrate bleibt unverändert.",1.f);
        hint.wrap=true;
    }
    void refreshBurstFields() {
        const auto* layer=selectedEffectLayer();
        const auto asset=effectSnapshot_.at("asset").str;
        const auto layerId=layer ? layer->at("id").str : std::string{};
        const bool available=layer && editor_effect::hasBurstControls(*layer);
        const auto points=editor_effect::burstPoints(layer ? *layer : Json{});
        const bool identityChanged=asset!=effectBurstAsset_ || layerId!=effectBurstLayer_;
        if (identityChanged) {
            effectBurstAsset_=asset; effectBurstLayer_=layerId; effectBurstRow_=0;
            effectBurstRows_->scroll=0.f;
        }
        if (points.arr.empty()) effectBurstRow_=-1;
        else effectBurstRow_=std::clamp(effectBurstRow_,0,int(points.arr.size())-1);
        const bool selected=effectBurstRow_>=0;
        const bool wasRefreshing=refreshing_; refreshing_=true;
        effectBurstRows_->items.clear();
        for (const auto& point : points.arr)
            effectBurstRows_->items.push_back(numberText(point[0].number)+" s   /   "+numberText(point[1].number));
        effectBurstRows_->selected=effectBurstRow_;
        if (selected) effectBurstRows_->ensureVisible(effectBurstRow_);
        else effectBurstRows_->scroll=0.f;
        refreshing_=wasRefreshing;
        effectBurstStatus_->text=available ? layerId+"  "+std::to_string(points.arr.size())+"/16"+
            (effectSnapshot_.at("dirty").asBool() ? " *" : "") : "Wähle eine Partikelschicht";
        effectBurstRows_->enabled=available;
        effectBurstFields_[0]->text=available ? (selected ? numberText(points[std::size_t(effectBurstRow_)][0].number) : "0") : "";
        effectBurstFields_[1]->text=available ? (selected ? numberText(points[std::size_t(effectBurstRow_)][1].number) : "160") : "";
        for (auto* field : effectBurstFields_) field->enabled=available;
        effectBurstPrev_->enabled=selected && effectBurstRow_>0;
        effectBurstNext_->enabled=selected && std::size_t(effectBurstRow_+1)<points.arr.size();
        effectBurstApply_->enabled=effectBurstRemove_->enabled=selected;
        effectBurstAdd_->enabled=available && points.arr.size()<fuhgame::project::EffectLayer::maxBursts;
        effectBurstUndo_->enabled=effectSnapshot_.at("canUndo").asBool();
        effectBurstRedo_->enabled=effectSnapshot_.at("canRedo").asBool();
        effectBurstSave_->enabled=effectSnapshot_.at("dirty").asBool();
    }
    void applyBurstPoint(bool add) {
        const auto* layer=selectedEffectLayer();
        if (!layer) return;
        const auto points=editor_effect::burstPoints(*layer);
        const bool selected=effectBurstRow_>=0 && std::size_t(effectBurstRow_)<points.arr.size();
        const std::array<std::string,2> displayed=selected ?
            std::array<std::string,2>{numberText(points[std::size_t(effectBurstRow_)][0].number),
                                     numberText(points[std::size_t(effectBurstRow_)][1].number)} :
            std::array<std::string,2>{"0","160"};
        const std::array<std::string,2> edited{effectBurstFields_[0]->text.get(),effectBurstFields_[1]->text.get()};
        Json changes; int row=effectBurstRow_;
        if (!editor_effect::burstPointPatch(*layer,effectBurstRow_,add,displayed,edited,changes,row)) {
            say("Bitte gültige Zahlen für Zeit und Anzahl eingeben."); return;
        }
        if (changes.obj.empty()) return;
        const int previous=effectBurstRow_;
        effectBurstRow_=row;
        if (!patchEffectLayer(std::move(changes))) {
            effectBurstRow_=previous; refreshBurstFields();
        }
    }
    // C.5.4: an ordered list of existing recipe coordinates, not new geometry.
    void buildEffectRibbonTab() {
        auto& pane=tabPanel("PFADPUNKTE");
        effectRibbonTab_=&pane;
        button(pane,{0,0,266,26},"Zurück zu Effekten",[this]{ showTab(7); });
        effectRibbonStatus_=&addLabel(pane,{0,30,266,18},"",1.f);
        effectRibbonInit_=&button(pane,{0,51,130,26},"Strahl anlegen",[this] {
            patchEffectLayer(editor_effect::defaultRibbonPatch());
        });
        effectRibbonInit_->tooltip="Ein festes Band aus Punkten, zum Beispiel ein Lichtstrahl.";
        effectRibbonMoving_=&button(pane,{136,51,130,26},"Spur anlegen",[this] {
            patchEffectLayer(editor_effect::movingRibbonPatch());
        });
        effectRibbonMoving_->tooltip="Ein Band, das einem bewegten Effekt folgt, zum Beispiel hinter einem Pfeil.";
        effectRibbonClear_=&button(pane,{136,51,130,26},"Pfad leeren",[this] {
            patchEffectLayer(editor_effect::ribbonPatch(Json{}));
        });
        effectRibbonClear_->tooltip="Entfernt Strahl oder Spur aus der Schicht.";
        effectRibbonRows_=&pane.add<ui::ListBox>();
        effectRibbonRows_->rect={0,81,266,108};
        effectRibbonRows_->itemHeight=21; effectRibbonRows_->fontScale=1.f;
        effectRibbonRows_->selected.onChanged().connect([this] {
            if (refreshing_) return;
            effectRibbonRow_=effectRibbonRows_->selected.get();
            refreshRibbonFields();
        });
        effectRibbonPrev_=&button(pane,{0,193,130,26},"Voriger Punkt",[this] {
            effectRibbonRows_->selected=effectRibbonRow_-1;
        });
        effectRibbonNext_=&button(pane,{136,193,130,26},"Nächster Punkt",[this] {
            effectRibbonRows_->selected=effectRibbonRow_+1;
        });
        const char* labels[]={"X (lokal)","Y (Höhe)","Z (lokal)"};
        for (std::size_t axis=0;axis<3;++axis) {
            const float x=float(axis)*90.f;
            auto& name=addLabel(pane,{x,223,86,18},labels[axis],1.f);
            if (axis==0) effectRibbonFirstLabel_=&name;
            else effectRibbonOtherLabels_[axis-1]=&name;
            auto& field=pane.add<ui::LineEdit>(); effectRibbonFields_[axis]=&field;
            field.rect={x,243,86,26}; field.maxLength=24; field.selectAllOnFocus=true;
            field.tooltip="Lokaler Abstand zum Effektursprung: -1000 bis 1000.";
        }
        effectRibbonAdd_=&button(pane,{0,273,130,26},"Punkt einfügen",[this]{ applyRibbonPoint(true); });
        effectRibbonAdd_->tooltip="Fügt die eingegebenen XYZ-Werte nach dem ausgewählten Punkt ein.";
        effectRibbonApply_=&button(pane,{136,273,130,26},"Punkt übernehmen",[this]{ applyRibbonPoint(false); });
        effectRibbonRemove_=&button(pane,{0,303,266,26},"Punkt entfernen",[this] {
            const auto* layer=selectedEffectLayer(); Json changes;
            if (layer && editor_effect::removeRibbonPoint(*layer,effectRibbonRow_,changes))
                patchEffectLayer(std::move(changes));
        });
        addLabel(pane,{0,333,130,18},"Breite (Weltmaß)",1.f);
        auto& width=pane.add<ui::LineEdit>(); effectRibbonWidth_=&width;
        width.rect={0,354,130,26}; width.maxLength=24; width.selectAllOnFocus=true;
        effectRibbonWidthApply_=&button(pane,{136,354,130,26},"Breite übernehmen",[this] {
            const auto* layer=selectedEffectLayer(); Json changes;
            if (!layer) return;
            if (!editor_effect::ribbonWidthPatch(*layer,numberText(layer->at("ribbon").at("width").number),
                                                 effectRibbonWidth_->text.get(),changes))
                say("Bitte eine gültige Breite eingeben.");
            else if (!changes.obj.empty()) patchEffectLayer(std::move(changes));
        });
        effectRibbonAlpha_=&button(pane,{0,384,130,26},"Durchscheinend",[this]{ applyRibbonBlend("alpha"); });
        effectRibbonAdditive_=&button(pane,{136,384,130,26},"Leuchtend",[this]{ applyRibbonBlend("additive"); });
        effectRibbonUndo_=&button(pane,{0,414,130,26},"Effekt zurück",[this]{ invoke("effect_undo",objectJson()); });
        effectRibbonRedo_=&button(pane,{136,414,130,26},"Effekt wiederholen",[this]{ invoke("effect_redo",objectJson()); });
        effectRibbonSave_=&button(pane,{0,444,266,26},"Effekt speichern",[this]{ invoke("effect_save",objectJson()); });
        effectRibbonPlay_=&button(pane,{0,474,266,26},"Vorschau starten",[this]{ invoke("effect_preview_start",objectJson()); });
        effectRibbonPause_=&button(pane,{0,504,130,26},"Vorschau Pause",[this] {
            command(session_.effectPreview().paused() ?
                "effect_preview_pause {\"paused\":false}" : "effect_preview_pause {\"paused\":true}");
        });
        effectRibbonStop_=&button(pane,{136,504,130,26},"Vorschau Stopp",[this]{ invoke("effect_preview_stop",objectJson()); });
        auto& seek=pane.add<ui::LineEdit>(); effectRibbonSeekTime_=&seek;
        seek.rect={0,534,130,26}; seek.maxLength=24; seek.selectAllOnFocus=true; seek.placeholder="Zeit in s";
        effectRibbonSeek_=&button(pane,{136,534,130,26},"Springen (s)",[this] {
            Json seconds;
            if (!io::parseJson(effectRibbonSeekTime_->text.get(),seconds) || !seconds.isNumber()) {
                say("Bitte eine gültige Vorschau-Zeit in Sekunden eingeben."); return;
            }
            auto args=objectJson(); args.obj["seconds"]=seconds; invoke("effect_preview_seek",args);
        });
    }
    void buildEffectReferenceTab() {
        auto& pane=tabPanel("ASSET WÄHLEN");
        effectReferenceTab_=&pane;
        button(pane,{0,0,266,26},"Zurück zu Effekten",[this]{ showTab(7); });
        effectReferenceStatus_=&addLabel(pane,{0,30,266,18},"",1.f);
        effectReferenceCurrent_=&addLabel(pane,{0,52,266,18},"",1.f);
        addLabel(pane,{0,76,266,18},"Passende registrierte Assets",1.f);
        effectReferenceRows_=&pane.add<ui::ListBox>();
        effectReferenceRows_->rect={0,98,266,168};
        effectReferenceRows_->itemHeight=21; effectReferenceRows_->fontScale=1.f;
        effectReferenceRows_->selected.onChanged().connect([this] {
            if (!refreshing_) refreshReferenceButtons();
        });
        effectReferenceApply_=&button(pane,{0,270,130,26},"Asset übernehmen",[this] {
            const int row=effectReferenceRows_->selected.get();
            if (row>=0 && std::size_t(row)<effectReferenceIds_.size())
                applyEffectReference(effectReferenceIds_[std::size_t(row)]);
        });
        effectReferenceClear_=&button(pane,{136,270,130,26},"Ohne Asset",[this] {
            applyEffectReference("");
        });
        effectReferenceClear_->tooltip="Entfernt nur die optionale Textur, niemals die Quelldatei.";
        effectReferenceUndo_=&button(pane,{0,302,130,26},"Effekt zurück",[this]{ invoke("effect_undo",objectJson()); });
        effectReferenceRedo_=&button(pane,{136,302,130,26},"Effekt wiederholen",[this]{ invoke("effect_redo",objectJson()); });
        effectReferenceSave_=&button(pane,{0,334,266,26},"Effekt speichern",[this]{ invoke("effect_save",objectJson()); });
        addLabel(pane,{0,372,266,18},"Neue Datei (PNG, JPG, GLB, OGG, WAV):",1.f);
        effectFile_=&pane.add<ui::LineEdit>(); effectFile_->rect={0,392,266,26}; effectFile_->maxLength=1024; effectFile_->fontScale=1.f;
        effectFile_->placeholder="Pfad zur Datei"; effectFile_->tooltip="Oder zieh die Datei einfach in das Fenster.";
        button(pane,{0,424,130,26},"Importieren",[this]{ importEffectFile(effectFile_->text.get()); })
            .tooltip="Holt die Datei ins Projekt und gibt sie der Schicht, wenn sie passt.";
        button(pane,{136,424,130,26},"Neu laden",[this]{ invoke("effect_preview_start",objectJson()); refreshReferenceNote(); })
            .tooltip="Liest alle Dateien des Effekts neu und startet die Vorschau. Gut nach einer Änderung im Malprogramm.";
        effectReferenceNote_=&addLabel(pane,{0,456,266,18},"",1.f);
    }
    void importEffectFile(const std::string& path) {
        if (path.empty()) { say("Trag den Pfad einer Datei ein oder zieh sie in das Fenster."); return; }
        Json result; std::string error;
        const bool ok=session_.importEffectFile(std::filesystem::u8path(path),result,error);
        report("effect_asset_import",ok,result,error);
        refresh();
        if (!ok) return;
        effectFile_->text=std::string{};
        const auto id=result.at("asset").str;
        if (effectStructureTab_->visible) {
            const auto found=std::find(effectDecalAssetIds_.begin(),effectDecalAssetIds_.end(),id);
            if (found!=effectDecalAssetIds_.end()) { effectDecalAssets_->selected=int(found-effectDecalAssetIds_.begin()); effectDecalAssets_->ensureVisible(effectDecalAssets_->selected.get()); }
            refreshStructureButtons();
        } else applyEffectReference(id);
    }
    void refreshReferenceNote() {
        const auto& notes=session_.effectPreview().notes();
        effectReferenceNote_->text=notes.empty() ? std::string{} : "Nicht lesbar: "+notes.front();
        effectReferenceNote_->tooltip=notes.empty() ? std::string{} : notes.front();
    }
    void applyEffectReference(const std::string& id) {
        const auto* layer=selectedEffectLayer();
        Json changes;
        if (layer && editor_effect::referencePatch(*layer,session_.manifest(),id,changes) &&
            !changes.obj.empty()) patchEffectLayer(std::move(changes));
    }
    void refreshReferenceButtons() {
        const auto* layer=selectedEffectLayer();
        const int row=effectReferenceRows_->selected.get();
        const auto kind=layer ? editor_effect::referenceKind(*layer) : std::nullopt;
        const auto current=layer ? layer->at("asset").str : std::string{};
        effectReferenceApply_->enabled=kind && row>=0 && std::size_t(row)<effectReferenceIds_.size() &&
            current!=effectReferenceIds_[std::size_t(row)];
        effectReferenceClear_->enabled=kind && editor_effect::referenceOptional(*kind) && !current.empty();
        effectReferenceUndo_->enabled=effectSnapshot_.at("canUndo").asBool();
        effectReferenceRedo_->enabled=effectSnapshot_.at("canRedo").asBool();
        effectReferenceSave_->enabled=effectSnapshot_.at("dirty").asBool();
    }
    void refreshEffectReferences() {
        if (!effectReferenceTab_->visible) return;
        const auto* layer=selectedEffectLayer();
        const auto asset=effectSnapshot_.at("asset").str;
        const auto layerId=layer ? layer->at("id").str : std::string{};
        const int oldRow=effectReferenceRows_->selected.get();
        const auto current=layer ? layer->at("asset").str : std::string{};
        const bool sameLayer=asset==effectReferenceAsset_ && layerId==effectReferenceLayer_;
        const auto selected=sameLayer && oldRow>=0 && std::size_t(oldRow)<effectReferenceIds_.size() ?
            effectReferenceIds_[std::size_t(oldRow)] : current;
        effectReferenceAsset_=asset; effectReferenceLayer_=layerId;
        if (!sameLayer) effectReferenceRows_->scroll=0.f;
        effectReferenceIds_=editor_effect::referenceChoices(layer ? *layer : Json{},session_.manifest());
        const bool wasRefreshing=refreshing_; refreshing_=true;
        effectReferenceRows_->items=effectReferenceIds_;
        const auto found=std::find(effectReferenceIds_.begin(),effectReferenceIds_.end(),selected);
        effectReferenceRows_->selected=found==effectReferenceIds_.end() ? -1 : int(found-effectReferenceIds_.begin());
        effectReferenceRows_->enabled=!effectReferenceIds_.empty();
        if (found!=effectReferenceIds_.end()) effectReferenceRows_->ensureVisible(int(found-effectReferenceIds_.begin()));
        refreshing_=wasRefreshing;
        effectReferenceStatus_->text=layerId+(effectSnapshot_.at("dirty").asBool() ? " * (Entwurf)" : "");
        effectReferenceCurrent_->text=current.empty() ? "Aktuell: ohne Asset" : "Aktuell: "+current;
        effectReferenceCurrent_->tooltip=current;
        refreshReferenceNote();
        refreshReferenceButtons();
    }
    void refreshRibbonFields() {
        const auto* layer=selectedEffectLayer();
        const auto asset=effectSnapshot_.at("asset").str;
        const auto layerId=layer ? layer->at("id").str : std::string{};
        const bool available=layer && editor_effect::hasRibbonControls(*layer);
        const auto points=editor_effect::ribbonPoints(layer ? *layer : Json{});
        if (asset!=effectRibbonAsset_ || layerId!=effectRibbonLayer_) {
            effectRibbonAsset_=asset; effectRibbonLayer_=layerId; effectRibbonRow_=0;
            effectRibbonRows_->scroll=0.f;
        }
        effectRibbonRow_=points.arr.empty() ? -1 : std::clamp(effectRibbonRow_,0,int(points.arr.size())-1);
        const bool selected=effectRibbonRow_>=0;
        const bool wasRefreshing=refreshing_; refreshing_=true;
        effectRibbonRows_->items.clear();
        for (std::size_t index=0;index<points.arr.size();++index) {
            const auto& point=points[index];
            effectRibbonRows_->items.push_back(std::to_string(index+1)+": "+numberText(point[0].number)+
                " / "+numberText(point[1].number)+" / "+numberText(point[2].number));
        }
        effectRibbonRows_->selected=effectRibbonRow_;
        if (selected) effectRibbonRows_->ensureVisible(effectRibbonRow_);
        else effectRibbonRows_->scroll=0.f;
        refreshing_=wasRefreshing;
        const double seconds=layer ? editor_effect::ribbonSeconds(*layer) : 0.0; // > 0: a band behind a moving effect
        const bool moving=seconds>0.0, band=selected || moving;
        effectRibbonStatus_->text=moving ? layerId+"  Spur "+numberText(seconds)+" s"+(effectSnapshot_.at("dirty").asBool() ? " *" : "") :
            available ? layerId+"  "+std::to_string(points.arr.size())+"/128"+
            (effectSnapshot_.at("dirty").asBool() ? " *" : "") : "Wähle eine Trail-Schicht";
        effectRibbonRows_->enabled=selected;
        effectRibbonInit_->enabled=effectRibbonMoving_->enabled=available && !band;
        effectRibbonClear_->visible=effectRibbonClear_->enabled=band; // one place for two: only one of them makes sense
        effectRibbonMoving_->visible=!band;
        // A moving band has no points to choose.
        for (ui::Widget* part : std::initializer_list<ui::Widget*>{effectRibbonRows_,effectRibbonPrev_,effectRibbonNext_,effectRibbonAdd_,effectRibbonRemove_,
                                                                   effectRibbonFields_[1],effectRibbonFields_[2],effectRibbonOtherLabels_[0],effectRibbonOtherLabels_[1]})
            part->visible=!moving;
        effectRibbonFirstLabel_->text=moving ? "Dauer (s)" : "X (lokal)";
        for (std::size_t axis=0;axis<3;++axis) {
            effectRibbonFields_[axis]->enabled=selected;
            effectRibbonFields_[axis]->text=selected ? numberText(points[std::size_t(effectRibbonRow_)][axis].number) : "";
        }
        if (moving) { effectRibbonFields_[0]->enabled=true; effectRibbonFields_[0]->text=numberText(seconds); }
        effectRibbonPrev_->enabled=selected && effectRibbonRow_>0;
        effectRibbonNext_->enabled=selected && std::size_t(effectRibbonRow_+1)<points.arr.size();
        effectRibbonApply_->enabled=band;
        effectRibbonApply_->text=moving ? "Dauer übernehmen" : "Punkt übernehmen";
        effectRibbonRemove_->enabled=selected && points.arr.size()>2;
        effectRibbonAdd_->enabled=selected && points.arr.size()<fuhgame::project::EffectRibbon::maxPoints;
        effectRibbonWidth_->enabled=effectRibbonWidthApply_->enabled=band;
        effectRibbonWidth_->text=band ? numberText(layer->at("ribbon").at("width").number) : "";
        effectRibbonAlpha_->enabled=band && layer->at("ribbon").at("blend").str!="alpha";
        effectRibbonAdditive_->enabled=band && layer->at("ribbon").at("blend").str!="additive";
        effectRibbonUndo_->enabled=effectSnapshot_.at("canUndo").asBool();
        effectRibbonRedo_->enabled=effectSnapshot_.at("canRedo").asBool();
        effectRibbonSave_->enabled=effectSnapshot_.at("dirty").asBool();
    }
    void applyRibbonPoint(bool insert) {
        const auto* layer=selectedEffectLayer(); if (!layer) return;
        if (const double seconds=editor_effect::ribbonSeconds(*layer); seconds>0.0) {
            Json changes;
            if (insert) return;
            if (!editor_effect::ribbonSecondsPatch(*layer,numberText(seconds),effectRibbonFields_[0]->text.get(),changes)) say("Bitte eine gültige Dauer eingeben.");
            else if (!changes.obj.empty()) patchEffectLayer(std::move(changes));
            return;
        }
        const auto points=editor_effect::ribbonPoints(*layer);
        if (effectRibbonRow_<0 || std::size_t(effectRibbonRow_)>=points.arr.size()) return;
        std::array<std::string,3> displayed,edited;
        for (std::size_t axis=0;axis<3;++axis) {
            displayed[axis]=numberText(points[std::size_t(effectRibbonRow_)][axis].number);
            edited[axis]=effectRibbonFields_[axis]->text.get();
        }
        Json changes; int row=effectRibbonRow_;
        if (!editor_effect::ribbonPointPatch(*layer,effectRibbonRow_,insert,displayed,edited,changes,row)) {
            say("Bitte gültige XYZ-Zahlen eingeben."); return;
        }
        if (changes.obj.empty()) return;
        const int previous=effectRibbonRow_; effectRibbonRow_=row;
        if (!patchEffectLayer(std::move(changes))) { effectRibbonRow_=previous; refreshRibbonFields(); }
    }
    void applyRibbonBlend(const std::string& blend) {
        const auto* layer=selectedEffectLayer(); Json changes;
        if (layer && editor_effect::ribbonBlendPatch(*layer,blend,changes) && !changes.obj.empty())
            patchEffectLayer(std::move(changes));
    }
    const Json* selectedTimelineLayer() const {
        const auto& layers = effectSnapshot_.at("definition").at("layers").arr;
        const int row = effectTimelineLayers_->selected.get();
        return row >= 0 && row < int(layers.size()) ? &layers[std::size_t(row)] : nullptr;
    }
    void refreshTimelineFields(bool full) {
        const auto& definition = effectSnapshot_.at("definition");
        const bool opened = !effectSnapshot_.at("asset").str.empty();
        if (full) {
            effectTimelineStatus_->text = opened ? effectSnapshot_.at("asset").str +
                (effectSnapshot_.at("dirty").asBool() ? " * (Entwurf)" : " (gespeichert)") : "Kein Effekt geöffnet";
            effectTimelineFields_[0]->enabled = effectTimelineLoop_->enabled = effectTimelineApply_->enabled = opened;
            effectTimelineFields_[0]->text = opened ? numberText(definition.at("duration").number) : std::string{};
            effectTimelineLoop_->checked = definition.at("loop").asBool();
            effectTimelineUndo_->enabled = opened && effectSnapshot_.at("canUndo").asBool();
            effectTimelineRedo_->enabled = opened && effectSnapshot_.at("canRedo").asBool();
            effectTimelineSave_->enabled = opened && effectSnapshot_.at("dirty").asBool();
        }
        const auto* layer = selectedTimelineLayer();
        const char* keys[] = {"start","end"};
        for (std::size_t index = 0; index < 2; ++index) {
            effectTimelineFields_[index+1]->enabled = layer != nullptr;
            effectTimelineFields_[index+1]->text = layer ? numberText(layer->at(keys[index]).number) : std::string{};
        }
        effectWindowApply_->enabled = layer != nullptr;
        effectTimelineChart_->selected = effectTimelineLayers_->selected.get();
    }
    void applyEffectTimeline() {
        if (!effectTimelineApply_->enabled) return;
        const auto& definition = effectSnapshot_.at("definition");
        const auto& duration = definition.at("duration");
        Json number;
        if (!editor_effect::timingNumber(duration,numberText(duration.number),effectTimelineFields_[0]->text.get(),number)) {
            say("Bitte eine gültige Dauer in Sekunden eingeben."); return;
        }
        auto args = objectJson(); args.obj["duration"] = number;
        Json loop; loop.type = Json::Type::Bool; loop.boolean = effectTimelineLoop_->checked.get();
        args.obj["loop"] = loop;
        invoke("effect_set_timeline",args);
    }
    void applyEffectWindow() {
        const auto* layer = selectedTimelineLayer();
        if (!layer) return;
        const std::array<std::string,2> displayed{numberText(layer->at("start").number),numberText(layer->at("end").number)};
        const std::array<std::string,2> edited{effectTimelineFields_[1]->text.get(),effectTimelineFields_[2]->text.get()};
        Json changes;
        if (!editor_effect::timeWindowPatch(*layer,displayed,edited,changes)) {
            say("Bitte gültige Start- und Endzeiten in Sekunden eingeben."); return;
        }
        if (changes.obj.empty()) return;
        auto args = objectJson(); args.obj["layer"] = layer->at("id"); args.obj["changes"] = std::move(changes);
        invoke("effect_patch_layer",args);
    }
    void suggestEffectLayerId() {
        for (std::size_t n = 1; n <= 65; ++n) {
            const auto id = "schicht-" + std::to_string(n);
            if (std::find(effectLayerIds_.begin(),effectLayerIds_.end(),id) == effectLayerIds_.end()) {
                effectLayerId_->text = id; return;
            }
        }
        effectLayerId_->text = std::string{};
    }
    /// Preserve a selected manifest ID across refreshes, never a row index.
    /// On switching recipes a new decal requires a deliberate image choice.
    void refreshDecalChoices(bool sameDraft) {
        const int row = effectDecalAssets_->selected.get();
        const auto previous = sameDraft && row >= 0 && std::size_t(row) < effectDecalAssetIds_.size()
            ? effectDecalAssetIds_[std::size_t(row)] : std::string{};
        effectDecalAssetIds_ = editor_effect::layerFiles(session_.manifest());
        effectDecalAssets_->items = effectDecalAssetIds_;
        const auto found = std::find(effectDecalAssetIds_.begin(), effectDecalAssetIds_.end(), previous);
        effectDecalAssets_->selected = found == effectDecalAssetIds_.end() ? -1 :
            int(found - effectDecalAssetIds_.begin());
        if (!sameDraft) effectDecalAssets_->scroll = 0.f;
    }
    void refreshStructureButtons() {
        const bool opened = !effectSnapshot_.at("asset").str.empty();
        const int row = effectStructureLayers_->selected.get(), count = int(effectLayerIds_.size());
        const bool selected = opened && row >= 0 && row < count;
        effectMoveUp_->enabled = selected && row > 0;
        effectMoveDown_->enabled = selected && row+1 < count;
        effectRemoveLayer_->enabled = selected;
        effectLayerId_->enabled = effectAddParticles_->enabled = effectAddLight_->enabled =
            effectAddTrail_->enabled = effectAddShake_->enabled = effectAddFire_->enabled = effectAddHaze_->enabled = opened && count < 64;
        effectDecalAssets_->enabled = opened && count < 64 && !effectDecalAssetIds_.empty();
        const int imageRow = effectDecalAssets_->selected.get();
        const bool file = effectDecalAssets_->enabled && imageRow >= 0 && std::size_t(imageRow) < effectDecalAssetIds_.size();
        using Kind = fuhgame::project::EffectLayerKind;
        const auto serves = [&](Kind kind) { return file && editor_effect::servesAs(effectDecalAssetIds_[std::size_t(imageRow)], kind, session_.manifest()); };
        effectAddDecal_->enabled = serves(Kind::Decal);
        effectAddMesh_->enabled = serves(Kind::Mesh);
        effectAddSound_->enabled = serves(Kind::Sound);
        effectStructureUndo_->enabled = opened && effectSnapshot_.at("canUndo").asBool();
        effectStructureRedo_->enabled = opened && effectSnapshot_.at("canRedo").asBool();
        effectStructureSave_->enabled = opened && effectSnapshot_.at("dirty").asBool();
        effectStructureStatus_->text = std::to_string(count) + " / 64 Schichten" +
            (effectSnapshot_.at("dirty").asBool() ? " *" : "");
    }
    void addEffectLayer(const std::string& kind, std::string imageId = {}) {
        const auto id = effectLayerId_->text.get();
        auto args = objectJson(); args.obj["id"] = stringJson(id); args.obj["kind"] = stringJson(kind);
        if (!imageId.empty()) args.obj["asset"] = stringJson(imageId);
        if (!command("effect_add_layer " + io::writeJson(args,0))) return;
        const auto found = std::find(effectLayerIds_.begin(),effectLayerIds_.end(),id);
        if (found != effectLayerIds_.end()) effectStructureLayers_->selected = int(found-effectLayerIds_.begin());
        suggestEffectLayerId();
        refreshStructureButtons();
    }
    void moveEffectLayer(int delta) {
        const int row = effectStructureLayers_->selected.get(), target = row+delta;
        if (row < 0 || row >= int(effectLayerIds_.size()) || target < 0 || target >= int(effectLayerIds_.size())) return;
        auto args = objectJson(); args.obj["layer"] = stringJson(effectLayerIds_[std::size_t(row)]);
        Json index; index.type = Json::Type::Number; index.number = target; args.obj["index"] = index;
        invoke("effect_move_layer",args);
    }
    void chooseEffectPreset(const std::string& preset) {
        effectPreset_ = preset;
        const std::string prefix = preset == "fire" ? "feuer" : "funken";
        const std::string name = preset == "fire" ? "Feuer" : "Funken";
        effectPresetLabel_->text = preset == "fire" ? "Feuer: fortlaufend" : "Funken: 2,5 Sekunden";
        // Suggest a free stable ID, without guessing or touching any file.
        for (int n = 1; n <= 1024; ++n) {
            const std::string id = prefix + "-" + std::to_string(n);
            if (std::none_of(session_.manifest().assets.begin(),session_.manifest().assets.end(),
                    [&](const auto& asset){ return asset.id == id; })) {
                effectNewId_->text = id; effectNewName_->text = name + " " + std::to_string(n);
                return;
            }
        }
        effectNewId_->text = std::string{}; effectNewName_->text = name;
    }
    void createEffectFromPreset() {
        const auto id = effectNewId_->text.get();
        auto args = objectJson(); args.obj["id"] = stringJson(id);
        args.obj["name"] = stringJson(effectNewName_->text.get());
        args.obj["template"] = stringJson(effectPreset_);
        if (!command("effect_create " + io::writeJson(args,0))) return;
        // Creation is explicit, and the command refused any unrelated unsaved
        // changes. On save failure keep the staged registration for retry.
        const bool saved = command("project_save");
        showTab(7);
        if (!saved) return;
        const auto found = std::find(effectAssetIds_.begin(),effectAssetIds_.end(),id);
        if (found != effectAssetIds_.end()) effectAssets_->selected = int(found-effectAssetIds_.begin());
        command("effect_open {\"asset\":" + jsonText(id) + "}");
    }
    const Json* selectedEffectLayer() const {
        const int row = effectLayers_->selected.get();
        if (row < 0 || row >= int(effectLayerIds_.size())) return nullptr;
        const auto& id = effectLayerIds_[std::size_t(row)];
        for (const auto& layer : effectSnapshot_.at("definition").at("layers").arr)
            if (layer.at("id").str == id) return &layer;
        return nullptr;
    }
    void refreshEffectFields() {
        const auto* layer = selectedEffectLayer();
        const bool particles = layer && layer->at("kind").str == "particles";
        // Only layer types with a currently rendered representation have controls.
        const auto kind = layer ? layer->at("kind").str : std::string{};
        const bool sound = kind == "sound", shake = kind == "shake", fire = kind == "fire", haze = kind == "haze";
        const bool plain = sound || shake || fire || haze; // neither colour nor curves
        const bool editable = layer && (kind != "trail" || layer->at("ribbon").isObject());
        effectFieldLabels_[0]->text = sound ? "Lautstärke" : "Stärke";
        effectFieldLabels_[1]->text = sound ? "Laut bis (m)" : shake ? "Voll bis (m)" : fire || haze ? "Höhe (m)" : "Größe";
        effectFieldLabels_[2]->text = sound ? "Tonhöhe" : "Partikel/s";
        effectFields_[2]->tooltip = sound ? "Tonhöhe und Tempo: 0.5 bis 2, 1 ist wie aufgenommen" : "Geburten pro Sekunde (0 bis 1000), vor Multiplikation mit Stärke";
        effectSoundLoop_->visible = effectSoundLoop_->enabled = sound;
        effectSoundLoop_->text = sound && editor_effect::soundLoops(*layer) ? "Klang wiederholen: ja" : "Klang wiederholen: nein";
        effectCurveOpen_->visible = !plain;
        const auto values = editor_effect::values(layer ? *layer : Json{});
        for (std::size_t i = 0; i < effectFields_.size(); ++i) {
            effectFields_[i]->enabled = editable && (i != 2 || particles || sound);
            effectFields_[i]->text = effectFields_[i]->enabled ? numberText(values[i]) : std::string{};
        }
        effectApply_->enabled = editable;
        effectCurveOpen_->enabled = layer && editor_effect::curveField(*layer);
        effectCurveOpen_->text = particles ? "Emissionskurve" : "Lichtkurve";
        effectCurveOpen_->rect.w=particles ? 130.f : 266.f;
        effectColorCurveOpen_->visible=particles;
        effectColorCurveOpen_->enabled=particles;
        effectSizeCurveOpen_->enabled=particles;
        effectSizeCurveOpen_->visible=particles;
        effectAlphaCurveOpen_->enabled=particles;
        effectAlphaCurveOpen_->visible=particles;
        refreshCurveFields();
        effectBurstOpen_->visible=effectBurstOpen_->enabled=particles;
        refreshBurstFields();
        effectRibbonOpen_->visible=effectRibbonOpen_->enabled=layer && editor_effect::hasRibbonControls(*layer);
        refreshRibbonFields();
        effectReferenceOpen_->visible=effectReferenceOpen_->enabled=layer && editor_effect::referenceKind(*layer).has_value();
        refreshEffectReferences();
        for (auto* control : effectColors_) control->enabled = editable && !plain;
        std::string colorText = "Farbe: -";
        if (editable && !plain) {
            const auto& color = layer->at("color").arr;
            colorText = "RGB: ";
            for (std::size_t i = 0; i < 3; ++i) {
                if (i) colorText += " / ";
                colorText += std::to_string(int(std::round(100.0*(color.size() == 4 ? color[i].number : 1.0)))) + "%";
            }
        }
        effectColor_->text = colorText;
    }
    void refreshPreviewControls() {
        const auto& preview = session_.effectPreview();
        effectPreviewStart_->enabled = !effectSnapshot_.at("asset").str.empty() && !session_.play().running();
        effectPreviewPause_->enabled = preview.active() && !preview.seeking();
        effectPreviewPause_->text = preview.paused() ? "Vorschau Weiter" : "Vorschau Pause";
        effectPreviewStop_->enabled = preview.open();
        effectTimelinePlay_->enabled = effectPreviewStart_->enabled;
        effectTimelinePause_->enabled = effectPreviewPause_->enabled;
        effectTimelinePause_->text = preview.paused() ? "Vorschau Weiter" : "Vorschau Pause";
        effectTimelineStop_->enabled = preview.open();
        effectTimelineChart_->playhead = preview.open() ? preview.elapsed() : -1.0;
        effectCurvePlay_->enabled=effectPreviewStart_->enabled;
        effectCurvePause_->enabled=effectPreviewPause_->enabled;
        effectCurvePause_->text=effectPreviewPause_->text.get();
        effectCurveStop_->enabled=preview.open();
        effectCurveSeekTime_->enabled=effectCurveSeek_->enabled=preview.open();
        effectBurstPlay_->enabled=effectPreviewStart_->enabled;
        effectBurstPause_->enabled=effectPreviewPause_->enabled;
        effectBurstPause_->text=effectPreviewPause_->text.get();
        effectBurstStop_->enabled=preview.open();
        effectBurstSeekTime_->enabled=effectBurstSeek_->enabled=preview.open();
        effectRibbonPlay_->enabled=effectPreviewStart_->enabled;
        effectRibbonPause_->enabled=effectPreviewPause_->enabled;
        effectRibbonPause_->text=effectPreviewPause_->text.get();
        effectRibbonStop_->enabled=preview.open();
        effectRibbonSeekTime_->enabled=effectRibbonSeek_->enabled=preview.open();
        effectCurveChart_->playhead=-1.0;
        if (const auto* layer=selectedEffectLayer(); preview.open() && layer &&
            effectCurveTarget_==editor_effect::CurveTarget::LayerTime && editor_effect::curveField(*layer)) {
            const double start=layer->at("start").number, end=layer->at("end").number;
            if (end>start && preview.elapsed()>=start && preview.elapsed()<end)
                effectCurveChart_->playhead=(preview.elapsed()-start)/(end-start);
        }
        effectSeekTime_->enabled = effectSeek_->enabled = preview.open();
        if (effectTimelineTab_->visible) {
            effectTimelineStatus_->text = preview.seeking() ?
                "Springe: " + numberText(preview.elapsed()) + " / " + numberText(preview.seekTarget()) + " s" :
                (!effectSnapshot_.at("asset").str.empty() ? effectSnapshot_.at("asset").str +
                    (effectSnapshot_.at("dirty").asBool() ? " * (Entwurf)" : " (gespeichert)") : "Kein Effekt geöffnet");
        }
        focusView_->enabled = !preview.open() && !session_.selection().empty();
    }
    void refreshEffectTab() {
        // Selecting another row or switching tabs never discards the session draft.
        const bool wasRefreshing = refreshing_;
        refreshing_ = true;
        const int assetRow = effectAssets_->selected.get();
        const std::string previousAsset = assetRow >= 0 && assetRow < int(effectAssetIds_.size()) ?
            effectAssetIds_[std::size_t(assetRow)] : std::string{};
        const int layerRow = (effectTimelineTab_->visible ? effectTimelineLayers_ : effectStructureTab_->visible ? effectStructureLayers_ : effectLayers_)->selected.get();
        const std::string previousLayer = layerRow >= 0 && layerRow < int(effectLayerIds_.size()) ?
            effectLayerIds_[std::size_t(layerRow)] : std::string{};
        const std::string oldDraft = effectSnapshot_.at("asset").str;
        effectAssets_->items.clear(); effectAssetIds_.clear();
        for (const auto& entry : session_.manifest().assets) {
            if (!fuhgame::project::isEffectPath(entry.path)) continue;
            effectAssetIds_.push_back(entry.id); effectAssets_->items.push_back(entry.id);
        }
        const auto selectedAsset = std::find(effectAssetIds_.begin(),effectAssetIds_.end(),previousAsset);
        effectAssets_->selected = effectAssetIds_.empty() ? -1 :
            (selectedAsset == effectAssetIds_.end() ? 0 : int(selectedAsset-effectAssetIds_.begin()));
        effectOpen_->enabled = !effectAssetIds_.empty();
        Json snapshot; std::string error;
        effectSnapshot_ = {};
        if (session_.call("effect_inspect",objectJson(),snapshot,error)) effectSnapshot_ = std::move(snapshot);
        const auto& assetId = effectSnapshot_.at("asset").str;
        const bool opened = !assetId.empty(), dirty = effectSnapshot_.at("dirty").asBool();
        effectStatus_->text = opened ? assetId + (dirty ? " * (Entwurf)" : " (gespeichert)") : "Kein Effekt geöffnet";
        effectStatus_->tooltip = opened ? effectSnapshot_.at("definition").at("name").str : error;
        effectLayers_->items.clear(); effectLayerIds_.clear();
        for (const auto& layer : effectSnapshot_.at("definition").at("layers").arr) {
            const auto& kind = layer.at("kind").str;
            effectLayerIds_.push_back(layer.at("id").str);
            effectLayers_->items.push_back(layer.at("id").str + (kind == "particles" ? " (Partikel)" : kind == "light" ? " (Licht)" : kind == "sound" ? " (Klang)" : kind == "shake" ? " (Ruck)" : kind == "fire" ? " (Feuer)" : kind == "haze" ? " (Flimmern)" : " (" + kind + ")"));
        }
        const auto selectedLayer = std::find(effectLayerIds_.begin(),effectLayerIds_.end(),previousLayer);
        effectLayers_->selected = effectLayerIds_.empty() ? -1 :
            (oldDraft != assetId || selectedLayer == effectLayerIds_.end() ? 0 : int(selectedLayer-effectLayerIds_.begin()));
        effectStructureLayers_->items = effectLayers_->items;
        effectStructureLayers_->selected = effectLayers_->selected.get();
        effectStructureOpen_->enabled = opened;
        effectTimelineOpen_->enabled = opened;
        effectTimelineLayers_->items.clear();
        effectTimelineChart_->rows.clear();
        effectTimelineChart_->duration = effectSnapshot_.at("definition").at("duration").asNumber();
        for (const auto& layer : effectSnapshot_.at("definition").at("layers").arr) {
            const double start = layer.at("start").number, end = layer.at("end").number;
            effectTimelineLayers_->items.push_back(layer.at("id").str + "  " + numberText(start) + "-" + numberText(end) + " s");
            effectTimelineChart_->rows.push_back({layer.at("id").str,start,end});
        }
        effectTimelineLayers_->selected = effectLayers_->selected.get();
        refreshTimelineFields(true);
        refreshDecalChoices(oldDraft == assetId);
        refreshStructureButtons();
        effectUndo_->enabled = opened && effectSnapshot_.at("canUndo").asBool();
        effectRedo_->enabled = opened && effectSnapshot_.at("canRedo").asBool();
        effectSave_->enabled = dirty;
        effectClose_->enabled = opened;
        effectDiscard_->enabled = dirty;
        refreshEffectFields();
        refreshPreviewControls();
        refreshing_ = wasRefreshing;
    }
    bool patchEffectLayer(Json changes) {
        const auto* layer = selectedEffectLayer();
        if (!layer) return false;
        auto args = objectJson(); args.obj["layer"] = layer->at("id");
        args.obj["changes"] = std::move(changes);
        return invoke("effect_patch_layer",args);
    }
    void applyEffectFields() {
        const auto* layer = selectedEffectLayer();
        if (!layer || !effectApply_->enabled) return;
        const auto values = editor_effect::values(*layer);
        std::array<std::string,3> displayed, edited;
        for (std::size_t i = 0; i < effectFields_.size(); ++i) {
            displayed[i] = numberText(values[i]);
            edited[i] = effectFields_[i]->text.get();
        }
        Json changes;
        if (!editor_effect::numericPatch(displayed,edited,*layer,changes)) {
            say("Bitte gültige Zahlen eingeben, z. B. 1.5."); return;
        }
        if (!changes.obj.empty()) patchEffectLayer(std::move(changes));
    }
    void setEffectColor(double red, double green, double blue) {
        const auto* layer = selectedEffectLayer();
        if (!layer || !effectApply_->enabled) return;
        patchEffectLayer(editor_effect::colorPatch(*layer,red,green,blue));
    }
    void buildObjectTab() {
        auto& inspector = tabPanel("AUSGEWÄHLTES OBJEKT");
        objectTab_ = &inspector;
        selectedLabel_ = &addLabel(inspector,{0,0,266,25},"",1.5f);
        prefabLabel_ = &addLabel(inspector,{0,28,266,20},"",1.f);
        const char* labels[] = {"Position (X / Y / Z)", "Drehung in Grad (X / Y / Z)", "Größe (X / Y / Z)"};
        const char* tips[] = {"Wo das Objekt steht. Y ist die Höhe.", "Wie weit das Objekt gedreht ist. Y dreht es wie ein Karussell.",
                              "Wie groß das Objekt ist. 1 ist normal, 2 doppelt so groß."};
        for (int group = 0; group < 3; ++group) {
            addLabel(inspector,{0.f,58.f+group*68.f,266,20},labels[group],1.f);
            for (int axis = 0; axis < 3; ++axis) {
                auto& field = inspector.add<ui::LineEdit>();
                field.rect = {axis*92.f,80.f+group*68.f,82,28};
                field.selectAllOnFocus = true; field.maxLength = 24; field.tooltip = tips[group];
                fields_[group*3+axis] = &field;
            }
        }
        apply_ = &button(inspector,{0,262,266,30},"Übernehmen",[this]{ applyTransform(); });
        apply_->tooltip = "Setzt die Zahlen oben für das Objekt";
        duplicate_ = &button(inspector,{0,300,84,28},"Kopieren",[this]{ selectionCommand("level_duplicate"); });
        duplicate_->fontScale = 1.f; duplicate_->tooltip = "Macht eine Kopie des Objekts";
        snap_ = &button(inspector,{91,300,84,28},"Auf Boden",[this]{ selectionCommand("level_snap_to_ground"); });
        snap_->fontScale = 1.f; snap_->tooltip = "Stellt das Objekt genau auf den Boden";
        delete_ = &button(inspector,{182,300,84,28},"Löschen",[this]{ selectionCommand("level_delete"); });
        delete_->fontScale = 1.f; delete_->tooltip = "Entfernt das Objekt (Entf). Rückgängig holt es zurück.";
        nativeOpen_ = &button(inspector,{140,334,126,26},"Modulwerte",[this] {
            objectTab_->visible=false; nativeTab_->visible=true; refreshNative();
        });
        nativeOpen_->fontScale=1.f;
        nativeOpen_->tooltip="Eigene Spielwerte dieses Objekts ändern; der Baustein bleibt unverändert.";
        partsLabel_ = &addLabel(inspector,{0,340,140,20},"Baustein-Teile:",1.f);
        entities_ = &inspector.add<ui::ListBox>(); entities_->rect = {0,362,266,98}; entities_->fontScale = 1.f; entities_->itemHeight = 20;
        // Period props only: fewer polygons with a live preview (prop_set_detail).
        detailLabel_ = &addLabel(inspector,{0,338,96,18},"Polygone",1.f);
        detail_ = &inspector.add<CommitSlider>(); detail_->rect = {98,335,118,20};
        detail_->min = float(fuhgame::project::LevelPlacement::minMeshDetail); detail_->max = 100.f; detail_->step = 5.f;
        detail_->tooltip = "Weniger Polygone machen das Spiel schneller. Schau in der 3D-Ansicht, ob es noch gut aussieht.";
        detailValue_ = &addLabel(inspector,{222,338,44,18},"",1.f);
        detailInfo_ = &addLabel(inspector,{0,358,266,18},"",1.f); detailInfo_->color = {0.62f,0.68f,0.75f,1.f};
        detail_->value.onChanged().connect([this] { if (!refreshing_) previewDetail(); });
        detail_->committed = [this] { applyDetail(); };
    }
    int detailPercent() const { return int(std::round(detail_->value.get())); }
    void showDetailText(std::size_t drawn, std::size_t full) {
        detailValue_->text = std::to_string(detailPercent()) + " %";
        detailInfo_->text = std::to_string(drawn) + " von " + std::to_string(full) + " Dreiecken";
    }
    /// While the slider moves: only the GPU mesh of the selected prop changes, not the document.
    void previewDetail() {
        const auto& props = session_.periodProps();
        std::size_t drawn = 0, full = 0;
        for (std::size_t i = 0; i < props.size() && i < periodMeshes_.size(); ++i) {
            if (props[i].placement != session_.selection()) continue;
            fuhglgraphics::procedural::PropAsset asset; fuhgl::render::MeshData mesh; std::string error; std::size_t count = 0;
            if (!fuhgame::project::generatePeriodProp(props[i].spec, asset, error) ||
                !fuhgame::project::bakePeriodPropMesh(asset, detailPercent(), mesh, error, &count)) { say("Vorschau nicht möglich: " + error); return; }
            periodMeshes_[i].setMeshData(mesh);
            drawn += fuhgl::render::triangleCount(mesh); full += count;
        }
        showDetailText(drawn, full);
    }
    void applyDetail() {
        for (const auto& prop : session_.periodProps())
            if (prop.placement == session_.selection()) {
                if (prop.detailPercent == detailPercent()) return;
                auto args = objectJson(); args.obj["id"] = stringJson(session_.selection());
                Json number; number.type = Json::Type::Number; number.number = detailPercent();
                args.obj["percent"] = number;
                periodSource_ = nullptr; // also restores the mesh when the command is refused
                invoke("prop_set_detail", args);
                return;
            }
    }
    void refreshDetail() {
        std::size_t drawn = 0, full = 0; int percent = 0;
        for (const auto& prop : session_.periodProps())
            if (prop.placement == session_.selection() && prop.detailPercent > 0) {
                percent = prop.detailPercent; full += prop.fullTriangles; drawn += fuhgl::render::triangleCount(prop.mesh);
            }
        const bool shown = percent > 0;
        detail_->visible = detailLabel_->visible = detailValue_->visible = detailInfo_->visible = shown;
        const float down = shown ? 44.f : 0.f; // the parts list makes room below the slider
        partsLabel_->rect.y = 340.f + down; nativeOpen_->rect.y = 334.f + down;
        entities_->rect.y = 362.f + down; entities_->rect.h = 98.f - down;
        if (shown) { detail_->setValue(float(percent)); detailValue_->text = std::to_string(percent) + " %"; }
        if (shown) detailInfo_->text = std::to_string(drawn) + " von " + std::to_string(full) + " Dreiecken";
    }
    /// One schema-driven inspector for every trusted native game module.
    /// The UI reads native_inspect and writes exclusively via native_set_field.
    void buildNativeTab() {
        auto& pane=tabPanel("MODULWERTE");
        nativeTab_=&pane;
        button(pane,{0,0,266,28},"Zurück zum Objekt",[this]{
            nativeTab_->visible=false; objectTab_->visible=true;
        });
        addLabel(pane,{0,36,266,20},"Eigenschaft auswählen:",1.f);
        nativeList_=&pane.add<ui::ListBox>();
        nativeList_->rect={0,60,266,106}; nativeList_->fontScale=1.f; nativeList_->itemHeight=23;
        nativeDetail_=&addLabel(pane,{0,174,266,60},"",1.f);
        nativeDetail_->wrap=true;
        nativeScalar_=&pane.add<ui::LineEdit>();
        nativeScalar_->rect={0,240,266,30}; nativeScalar_->maxLength=4096; nativeScalar_->selectAllOnFocus=true;
        for (int axis=0;axis<3;++axis) {
            auto& field=pane.add<ui::LineEdit>();
            field.rect={float(axis*90),240,86,30}; field.maxLength=32; field.selectAllOnFocus=true;
            field.tooltip=std::string(1,"XYZ"[axis]); nativeVector_[axis]=&field;
        }
        nativeBoolean_=&pane.add<ui::Checkbox>();
        nativeBoolean_->rect={0,240,266,30}; nativeBoolean_->label="Aktiv"; nativeBoolean_->fontScale=1.f;
        nativeAsset_=&pane.add<editor_style::ComboBox>();
        nativeAsset_->rect={0,240,266,30}; nativeAsset_->itemHeight=22;
        nativeApply_=&button(pane,{0,280,266,30},"Wert übernehmen",[this]{ applyNative(false); });
        nativeReset_=&button(pane,{0,318,266,30},"Bausteinwert verwenden",[this]{ applyNative(true); });
        nativeReset_->fontScale=1.f;
        nativeStatus_=&addLabel(pane,{0,360,266,65},"",1.f); nativeStatus_->wrap=true;
        nativeList_->selected.onChanged().connect([this]{ if(!loadingNative_) loadNativeField(); });
    }
    void refreshNative() {
        const auto placement=session_.selection();
        int oldRow=placement==nativePlacement_ ? nativeList_->selected.get() : 0;
        nativePlacement_=placement;
        Json response; std::string error; auto args=objectJson();
        args.obj["id"]=stringJson(placement);
        nativeFields_=Json{};
        if (!placement.empty() && session_.call("native_inspect",args,response,error))
            nativeFields_=response.at("fields");
        loadingNative_=true;
        nativeList_->items.clear();
        for (const auto& field:nativeFields_.arr)
            nativeList_->items.push_back(field.at("field").str + (field.at("overridden").asBool() ? " *" : ""));
        nativeOpen_->visible=!nativeFields_.arr.empty();
        nativeList_->selected=nativeFields_.arr.empty() ? -1 : std::max(0,std::min(oldRow,int(nativeFields_.arr.size())-1));
        loadingNative_=false;
        loadNativeField();
    }
    void loadNativeField() {
        const auto row=nativeList_->selected.get();
        const bool present=row>=0 && std::size_t(row)<nativeFields_.arr.size();
        nativeScalar_->visible=nativeBoolean_->visible=nativeAsset_->visible=false;
        for(auto* field:nativeVector_) field->visible=false;
        nativeApply_->enabled=present; nativeReset_->enabled=false;
        if(!present) {
            nativeDetail_->text="Keine eigenen Modulwerte am gewählten Objekt.";
            nativeStatus_->text=""; return;
        }
        const auto& field=nativeFields_.arr[std::size_t(row)];
        const auto& kind=field.at("kind").str;
        const auto& value=field.at("value");
        const auto title=field.at("entity").str+" / "+field.at("component").str;
        nativeDetail_->text=title+"\n"+field.at("field").str;
        std::string range;
        if (field.at("minimum").isNumber()) range+="Min: "+numberText(field.at("minimum").number)+"  ";
        if (field.at("maximum").isNumber()) range+="Max: "+numberText(field.at("maximum").number);
        const bool overridden=field.at("overridden").asBool();
        nativeStatus_->text=(overridden ? "Eigener Wert. " : "Vom Baustein geerbt. ")+range;
        nativeReset_->enabled=overridden;
        if(kind=="boolean") { nativeBoolean_->visible=true; nativeBoolean_->checked=value.asBool(); }
        else if(kind=="vec3") {
            for(int axis=0;axis<3;++axis) {
                nativeVector_[axis]->visible=true;
                nativeVector_[axis]->text=io::writeJson(value.arr[std::size_t(axis)],0);
            }
        } else if(kind=="asset") {
            nativeAsset_->visible=true; nativeAsset_->items.clear();
            int selected=-1;
            for(const auto& asset:session_.manifest().assets) {
                if(asset.id==value.str) selected=int(nativeAsset_->items.size());
                nativeAsset_->items.push_back(asset.id);
            }
            nativeAsset_->selected=selected;
        } else {
            nativeScalar_->visible=true;
            nativeScalar_->text=kind=="string" ? value.str : io::writeJson(value,0);
        }
    }
    void applyNative(bool reset) {
        const auto row=nativeList_->selected.get();
        if(row<0 || std::size_t(row)>=nativeFields_.arr.size()) return;
        const auto field=nativeFields_.arr[std::size_t(row)];
        const auto& kind=field.at("kind").str;
        Json value;
        if(!reset) {
            if(kind=="boolean") { value.type=Json::Type::Bool;value.boolean=nativeBoolean_->checked.get(); }
            else if(kind=="string") value=stringJson(nativeScalar_->text.get());
            else if(kind=="asset") {
                const auto asset=nativeAsset_->selected.get();
                if(asset<0 || std::size_t(asset)>=nativeAsset_->items.size()) { say("Bitte einen Baustein auswählen.");return; }
                value=stringJson(nativeAsset_->items[std::size_t(asset)]);
            } else if(kind=="vec3") {
                value.type=Json::Type::Array;
                for(auto* coordinate:nativeVector_) {
                    Json number;
                    if(!io::parseJson(coordinate->text.get(),number)||!number.isNumber()) { say("Bitte drei Zahlen eingeben.");return; }
                    value.arr.push_back(number);
                }
            } else if(!io::parseJson(nativeScalar_->text.get(),value)||!value.isNumber()) {
                say("Bitte eine Zahl eingeben.");return;
            }
        }
        auto args=objectJson();
        args.obj["id"]=stringJson(nativePlacement_);
        for(const auto* key:{"entity","component","field"}) args.obj[key]=field.at(key);
        args.obj["value"]=std::move(value);
        invoke("native_set_field",args);
    }
    void buildGenerator() {
        auto& g = tabPanel("WELT BAUEN");
        generator_ = &g;
        auto rowLabel = [&](float y, const char* text) { addLabel(g,{0,y+6,118,18},text,1.f); };
        auto field = [&](float x, float y, float w, const char* tip) -> ui::LineEdit& {
            auto& f = g.add<ui::LineEdit>(); f.rect = {x,y,w,26}; f.selectAllOnFocus = true; f.maxLength = 12; f.tooltip = tip; return f;
        };
        rowLabel(0,"Welt-Typ");
        worldType_ = &g.add<editor_style::ComboBox>(); worldType_->rect = {122,0,144,26}; worldType_->itemHeight = 22;
        worldType_->items = {"Leer", "Dungeon", "Landschaft"};
        worldType_->tooltip = "Welche Art von Welt das Level bekommen soll";
        worldType_->selected.onChanged().connect([this]{ onWorldTypeChanged(); });
        rowLabel(32,"Epoche");
        era_ = &g.add<editor_style::ComboBox>(); era_->rect = {122,32,144,26}; era_->itemHeight = 22;
        era_->items = {"Mittelalter", "Antike", "Moderne"};
        era_->tooltip = "Aus welcher Zeit Möbel, Türen und Wände stammen";
        rowLabel(64,"Zufallszahl");
        seed_ = &field(122,64,70,"Jede Zahl ergibt einen anderen Dungeon. Gleiche Zahl = gleicher Dungeon.");
        reroll_ = &button(g,{198,64,68,26},"Würfeln",[this]{ generate(true); });
        reroll_->fontScale = 1.f; reroll_->tooltip = "Nimmt die nächste Zufallszahl: ein neuer Dungeon";
        rowLabel(96,"Felder B / T");
        gridWidth_ = &field(122,96,68,"Wie viele Felder der Dungeon breit ist (2 bis 24)");
        gridDepth_ = &field(198,96,68,"Wie viele Felder der Dungeon tief ist (2 bis 24)");
        rowLabel(128,"Räume/Rundwege");
        rooms_ = &field(122,128,68,"Wie viele Räume es gibt (2 bis 64)");
        loops_ = &field(198,128,68,"Zusätzliche Verbindungen, damit man im Kreis laufen kann");
        rowLabel(160,"Feldgröße (m)");
        cellSize_ = &field(122,160,68,"Wie groß ein Feld in Metern ist (6 bis 20)");
        auto slider = [&](float y, const char* text, const char* tip, ui::Slider*& out, ui::Label*& value) {
            rowLabel(y,text);
            out = &g.add<ui::Slider>(); out->rect = {122,y+3,100,20}; out->min = 0; out->max = 1; out->step = 0.05f; out->tooltip = tip;
            value = &addLabel(g,{228,y+6,38,18},"",1.f);
            auto* label = value; auto* control = out;
            out->value.onChanged().connect([label, control] {
                std::ostringstream out; out << int(std::round(control->value.get()*100.f)) << " %"; label->text = out.str(); });
        };
        slider(192,"Große Räume","Wie oft Räume doppelt oder vierfach so groß werden",largeRooms_,largeRoomsValue_);
        slider(222,"Türen","Wie viele Durchgänge eine Tür bekommen",doors_,doorsValue_);
        furnish_ = &g.add<ui::Checkbox>(); furnish_->rect = {0,254,120,24}; furnish_->label = "Möbel";
        furnish_->tooltip = "Tische, Kisten, Fackeln und mehr in die Räume stellen";
        ornate_ = &g.add<ui::Checkbox>(); ornate_->rect = {122,254,144,24}; ornate_->label = "Verzierungen";
        ornate_->tooltip = "Fliesen, Mauermuster und Zierleisten";
        generate_ = &button(g,{0,286,172,30},"Erzeugen",[this]{ generate(false); });
        generate_->tooltip = "Baut die Welt mit diesen Einstellungen";
        clearWorld_ = &button(g,{178,286,88,30},"Entfernen",[this]{ command("world_clear"); });
        clearWorld_->fontScale = 1.f; clearWorld_->tooltip = "Entfernt die Welt. Deine Objekte bleiben.";
        worldNote_ = &addLabel(g,{0,324,266,18},"",1.f);
        worldStats_ = &addLabel(g,{0,344,266,18},"",1.f);
        const char* tips[] = {"So geht's:", "1. Welt-Typ oben wählen.", "2. Einstellungen darunter.", "3. \"Erzeugen\" drücken.",
                              "4. Nicht schön? \"Würfeln\"!", "5. Räume änderst du im Reiter", "   \"Räume\"."};
        for (int i = 0; i < 6; ++i) addLabel(g,{0,376.f+i*20.f,266,18},tips[i],1.f).color = {0.62f,0.68f,0.75f,1.f};
    }
    void onWorldTypeChanged() {
        const int sel = worldType_->selected.get();
        if (sel == 0) {
            command("world_clear");
        } else if (sel == 1) {
            generate(false);
        } else if (sel == 2) {
            showTab(6);
        }
    }
    // --- "Orte" tab: interactive map + geo_import ------------------------------
    void buildGeoTab() {
        auto& g = tabPanel("ECHTE ORTE");
        geoTab_ = &g;
        auto rowLabel = [&](float y, const char* text) { addLabel(g,{0,y+6,118,18},text,1.f); };
        rowLabel(0,"Ort");
        geoPlace_ = &g.add<ui::LineEdit>(); geoPlace_->rect = {122,0,144,26};
        geoPlace_->placeholder = "z. B. Plauen"; geoPlace_->maxLength = 200; geoPlace_->selectAllOnFocus = true;
        geoPlace_->tooltip = "Ein Ortsname, z. B. \"Plauen\" oder \"Berlin, Germany\"";
        geoPlace_->committed.connect([this]{ geoSearch(); });
        geoSearch_ = &button(g,{0,30,84,26},"Suchen",[this]{ geoSearch(); });
        geoSearch_->fontScale = 1.f; geoSearch_->tooltip = "Sucht den Ort und zentriert die Karte darauf";
        geoMapZoom_ = &g.add<editor_style::ComboBox>(); geoMapZoom_->rect = {122,30,62,26}; geoMapZoom_->itemHeight = 20;
        geoMapZoom_->items = {"10","11","12","13","14","15"};
        geoMapZoom_->selected = 3;
        geoMapZoom_->tooltip = "Detailgrad der Vorschaubarte (10 = Land, 15 = Stadt)";
        geoLoadMap_ = &button(g,{190,30,76,26},"Laden",[this]{ loadMapPreview(); });
        geoLoadMap_->fontScale = 1.f; geoLoadMap_->tooltip = "Lädt die Karte um die aktuelle Mitte";
        geoMap_ = &g.add<editor_geo::GeoMapView>(); geoMap_->rect = {0,62,266,266};
        geoMap_->tooltip = "Ziehe mit der Maus ein Rechteck: das wird importiert";
        geoStatus_ = &addLabel(g,{0,332,266,18},"",1.f);
        rowLabel(354,"Name");
        geoId_ = &g.add<ui::LineEdit>(); geoId_->rect = {122,354,144,26}; geoId_->text = "ort";
        geoId_->maxLength = 48; geoId_->tooltip = "Name für den Ort (kleine Buchstaben, Zahlen, Minus)";
        rowLabel(384,"Genauigkeit");
        geoImportZoom_ = &g.add<editor_style::ComboBox>(); geoImportZoom_->rect = {122,384,62,26}; geoImportZoom_->itemHeight = 20;
        geoImportZoom_->items = {"13","14","15"}; geoImportZoom_->selected = 2;
        geoImportZoom_->tooltip = "Genauigkeit der Höhendaten (15 ist am genauesten)";
        geoImport_ = &button(g,{0,414,140,30},"Importieren",[this]{ geoImportFromMap(); });
        geoImport_->tooltip = "Holt Gelände und Straßen für das gewählte Rechteck";
        const char* tips[] = {"So geht's:", "1. Ort oben eingeben und \"Suchen\".", "2. Auf der Karte ein Rechteck", "   aufziehen (oder ganze Karte).",
                              "3. \"Importieren\" drücken.", "4. Speichern nicht vergessen!"};
        for (int i = 0; i < 6; ++i) addLabel(g,{0,454.f+i*20.f,266,18},tips[i],1.f).color = {0.62f,0.68f,0.75f,1.f};
    }
    void refreshGeoTab() {
        if (!geoTab_) return;
        const bool editable = !session_.play().running();
        for (ui::Widget* w : std::initializer_list<ui::Widget*>{geoPlace_, geoSearch_, geoMapZoom_, geoLoadMap_, geoId_, geoImportZoom_, geoImport_})
            w->enabled = editable;
        if (!mapRequested_ && !geoMap_->hasImage() && !std::getenv("FUHGAME_EDITOR_NO_AUTO_MAP")) {
            mapRequested_ = true;
            loadMapPreview();
        }
    }
    bool loadMapPreview() {
        if (!mapPreview_) { say("Karten-Download nicht eingerichtet (FUHGAME_PYTHON, FUHGAME_GEO_PREP_DIR)."); return false; }
        std::error_code ec;
        const auto dir = fs::temp_directory_path() / "fuhgame-map-preview";
        fs::create_directories(dir, ec);
        const auto prefix = dir / "preview";
        const int zoom = 10 + geoMapZoom_->selected.get();
        std::string error;
        say("Karte wird geladen ...");
        if (!mapPreview_(mapCenter_[0], mapCenter_[1], zoom, 512, prefix, error)) { say("Karte laden fehlgeschlagen: " + error); return false; }
        if (!geoMap_->load(prefix.string() + ".png", prefix.string() + ".json", error)) { say("Karte laden fehlgeschlagen: " + error); return false; }
        geoStatus_->text = "Karte geladen. Rechteck aufziehen zum Auswählen.";
        return true;
    }
    void geoSearch() {
        const auto query = geoPlace_->text.get();
        if (query.empty()) { say("Erst einen Ort eingeben, z. B. \"Plauen\"."); return; }
        auto resolver = ed::defaultGeoResolver();
        if (!resolver) { say("Ortssuche nicht eingerichtet (FUHGAME_PYTHON, FUHGAME_GEO_PREP_DIR)."); return; }
        std::array<double,4> bbox{};
        std::string displayName, error;
        say("Suche \"" + query + "\" ...");
        if (!resolver(query, bbox, displayName, error)) { say("Ort nicht gefunden: " + error); return; }
        mapCenter_[0] = 0.5 * (bbox[0] + bbox[2]);
        mapCenter_[1] = 0.5 * (bbox[1] + bbox[3]);
        if (loadMapPreview()) geoMap_->setSelectionBBox(bbox.data());
        geoStatus_->text = displayName;
    }
    void geoImportFromMap() {
        if (!geoMap_->hasImage()) { say("Erst eine Karte laden (\"Laden\" oder Ort suchen)."); return; }
        double bbox[4] = {0,0,0,0};
        if (!geoMap_->selectionBBox(bbox)) { say("Keine Karte geladen."); return; }
        std::ostringstream cmd;
        cmd << "geo_import {\"id\":\"" << geoId_->text.get() << "\",\"bbox\":[" << numberText(bbox[0]) << "," << numberText(bbox[1])
            << "," << numberText(bbox[2]) << "," << numberText(bbox[3]) << "],\"zoom\":" << (13 + geoImportZoom_->selected.get()) << "}";
        command(cmd.str());
    }
    static constexpr const char* thingEras_[3] = {"medieval", "antique", "modern"};
    static constexpr const char* thingFamilies_[6] = {"", "furniture", "door", "tool", "container", "lighting"};
    /// German names in generator order (FuhGlGraphics PA-2 kind lists).
    static std::string thingName(int era, int index) {
        static const char* names[3][30] = {
            {"Bocktisch", "Bank", "Hocker", "Stuhl", "Bett", "Regal", "Brettertür", "Bogentür", "Falltür", "Fallgitter",
             "Hammer", "Axt", "Mistgabel", "Schaufel", "Amboss", "Fass", "Truhe", "Kiste", "Eimer", "Sack",
             "Kerzenleuchter", "Laterne", "Wandfackel", "Feuerschale", "Kronleuchter", "Lesepult", "Schleifstein",
             "Sense", "Kessel", "Kerzenständer"},
            {"Klismos-Stuhl", "Klappstuhl", "Liege", "Dreibeintisch", "Thron", "Schrank", "Kassettentür", "Tempeltür",
             "Luke", "Gittertor", "Sichel", "Spitzhacke", "Hacke", "Dreizack", "Handmühle", "Amphore", "Vorratskrug",
             "Wasserkrug", "Truhe", "Korb", "Öllampe", "Kandelaber", "Laterne", "Feuerbecken", "Hängeleuchter",
             "Steintisch", "Altar", "Waage", "Mischgefäß", "Wandlampe"},
            {"Schreibtisch", "Bürostuhl", "Sofa", "Bett", "Bücherregal", "Barhocker", "Zimmertür", "Glastür",
             "Schiebetür", "Bodenluke", "Hammer", "Schraubenschlüssel", "Schraubenzieher", "Akkubohrer", "Trittleiter",
             "Mülltonne", "Ölfass", "Kanister", "Karton", "Werkzeugkasten", "Schreibtischlampe", "Stehlampe",
             "Hängelampe", "Wandleuchte", "Baustrahler", "Aktenschrank", "Feuerlöscher", "Schubkarre", "Kunststoffkiste",
             "Straßenlaterne"}};
        return era >= 0 && era < 3 && index >= 0 && index < 30 ? names[era][index] : "?";
    }
    void buildThingsTab() {
        auto& g = tabPanel("DINGE AUS DER EPOCHE");
        thingsTab_ = &g;
        auto rowLabel = [&](float y, const char* text) { addLabel(g,{0,y+6,118,18},text,1.f); };
        rowLabel(0,"Epoche");
        thingEra_ = &g.add<editor_style::ComboBox>(); thingEra_->rect = {122,0,144,26}; thingEra_->itemHeight = 22;
        thingEra_->items = {"Mittelalter", "Antike", "Moderne"};
        thingEra_->tooltip = "Aus welcher Zeit die Dinge stammen";
        thingEra_->selected = 0;
        rowLabel(32,"Gruppe");
        thingFamily_ = &g.add<editor_style::ComboBox>(); thingFamily_->rect = {122,32,144,26}; thingFamily_->itemHeight = 22;
        thingFamily_->items = {"Alle", "Möbel", "Türen", "Werkzeug", "Behälter", "Licht"};
        thingFamily_->tooltip = "Zeigt nur eine Gruppe von Dingen";
        thingFamily_->selected = 0;
        thingEra_->selected.onChanged().connect([this]{ refreshThings(); });
        thingFamily_->selected.onChanged().connect([this]{ refreshThings(); });
        addLabel(g,{0,66,266,18},"In die 3D-Ansicht ziehen:",1.f);
        thingList_ = &g.add<DragListBox>(); thingList_->rect = {0,86,266,196}; thingList_->itemHeight = 21; thingList_->fontScale = 1.f;
        thingList_->tooltip = "Halte ein Ding mit der Maus fest und lass es in der 3D-Ansicht los.";
        thingList_->canDrag = [this](int item) { return item >= 0 && item < int(thingKinds_.size()); };
        thingList_->dragMoved = [this](int item, float x, float y) {
            updateThingPreview(item);
            dragPoint_ = pick(x, y);
            say(dragPoint_ ? "Loslassen stellt \"" + thingList_->items[std::size_t(item)] + "\" bei " + pointText(*dragPoint_) + " hin."
                           : "Ziehe es auf den Boden in der 3D-Ansicht.");
        };
        thingList_->dropped = [this](int item, float x, float y) {
            dragPoint_.reset();
            const auto point = pick(x, y);
            if (!point) { say("Nicht hingestellt: Lass das Ding über dem Boden in der 3D-Ansicht los."); return; }
            placeThing(item, *point);
        };
        thingList_->cancelled = [this] { dragPoint_.reset(); say("Ziehen abgebrochen."); };
        rowLabel(290,"Zufallszahl");
        thingSeed_ = &g.add<ui::LineEdit>(); thingSeed_->rect = {122,290,70,26}; thingSeed_->selectAllOnFocus = true;
        thingSeed_->maxLength = 10; thingSeed_->text = std::string("1");
        thingSeed_->tooltip = "Jede Zahl ergibt eine etwas andere Form. Gleiche Zahl = gleiches Ding.";
        auto& roll = button(g,{198,290,68,26},"Würfeln",[this]{
            std::uint32_t seed = 1;
            try { seed = std::uint32_t(std::stoul(thingSeed_->text.get())) + 1; } catch (...) {}
            thingSeed_->text = std::to_string(seed); thingPreviewKey_.clear();
            say("Neue Zufallszahl " + std::to_string(seed) + ". Ziehe das Ding jetzt in die 3D-Ansicht.");
        });
        roll.fontScale = 1.f; roll.tooltip = "Nimmt die nächste Zufallszahl: eine neue Form";
        auto slider = [&](float y, const char* text, const char* tip, float value, ui::Slider*& out, ui::Label*& label) {
            rowLabel(y,text);
            out = &g.add<ui::Slider>(); out->rect = {122,y+3,100,20}; out->min = 0; out->max = 1; out->step = 0.05f; out->tooltip = tip;
            label = &addLabel(g,{228,y+6,38,18},"",1.f);
            auto* l = label; auto* control = out;
            out->value.onChanged().connect([this, l, control] {
                std::ostringstream text; text << int(std::round(control->value.get()*100.f)) << " %"; l->text = text.str();
                thingPreviewKey_.clear(); });
            out->setValue(value);
        };
        slider(322,"Abwechslung","Wie stark sich Größe und Form verändern dürfen",0.5f,thingVariation_,thingVariationValue_);
        slider(352,"Abnutzung","Wie alt und benutzt das Ding aussieht",0.25f,thingWear_,thingWearValue_);
        auto& place = button(g,{0,386,266,30},"In die Mitte stellen",[this]{
            const int item = thingList_->selected.get();
            if (item < 0 || item >= int(thingKinds_.size())) { say("Wähle zuerst ein Ding in der Liste aus."); return; }
            math::Vec3 at{0,0,0};
            if (shownDungeon_)
                for (const auto& room : shownDungeon_->level.rooms)
                    if (room.type == fuhglgraphics::procedural::DungeonRoomType::Entrance) at = {room.center.x, 0.f, room.center.z};
            if (shownWorld_) at.y = shownWorld_->heightAt(at.x, at.z);
            placeThing(item, at);
        });
        place.tooltip = "Stellt das ausgewählte Ding in die Mitte (im Dungeon: in den Eingang)";
        const char* tips[] = {"Lampen leuchten beim Spielen.", "Ändern: im Reiter \"Objekt\"."};
        for (int i = 0; i < 2; ++i) addLabel(g,{0,426.f+i*20.f,266,18},tips[i],1.f).color = {0.62f,0.68f,0.75f,1.f};
        refreshThings();
    }
    void refreshThings() {
        const int era = std::clamp(thingEra_->selected.get(), 0, 2);
        const int family = std::clamp(thingFamily_->selected.get(), 0, 5);
        thingList_->items.clear(); thingKinds_.clear();
        const auto kinds = fuhgame::project::periodPropKinds(thingEras_[era]);
        for (std::size_t i = 0; i < kinds.size(); ++i) {
            if (family > 0 && fuhgame::project::periodPropFamily(thingEras_[era], kinds[i]) != thingFamilies_[family]) continue;
            thingList_->items.push_back(thingName(era, int(i)));
            thingKinds_.push_back(kinds[i]);
        }
        thingList_->selected = thingKinds_.empty() ? -1 : 0;
        thingPreviewKey_.clear();
    }
    fuhgame::project::PeriodProp thingSpec(int item) const {
        fuhgame::project::PeriodProp prop;
        prop.era = thingEras_[std::clamp(thingEra_->selected.get(), 0, 2)];
        prop.kind = thingKinds_[std::size_t(item)];
        try { prop.seed = std::uint32_t(std::stoul(thingSeed_->text.get())); } catch (...) { prop.seed = 1; }
        prop.variation = std::round(thingVariation_->value.get()*100.0)/100.0;
        prop.wear = std::round(thingWear_->value.get()*100.0)/100.0;
        return prop;
    }
    void updateThingPreview(int item) {
        if (item < 0 || item >= int(thingKinds_.size())) return;
        const auto spec = thingSpec(item);
        const auto key = spec.era + "/" + spec.kind + "/" + std::to_string(spec.seed) + "/" +
                         numberText(spec.variation) + "/" + numberText(spec.wear);
        if (key == thingPreviewKey_) return;
        fuhglgraphics::procedural::PropAsset asset; fuhgl::render::MeshData mesh; std::string error;
        if (fuhgame::project::generatePeriodProp(spec, asset, error) && fuhglgraphics::procedural::bakeProp(asset, 0, mesh))
            thingPreview_.setMeshData(mesh);
        thingPreviewKey_ = key;
    }
    void placeThing(int item, math::Vec3 at) {
        if (item < 0 || item >= int(thingKinds_.size())) return;
        const auto spec = thingSpec(item);
        auto args = objectJson();
        args.obj["era"] = stringJson(spec.era); args.obj["kind"] = stringJson(spec.kind);
        Json number; number.type = Json::Type::Number;
        number.number = spec.seed; args.obj["seed"] = number;
        number.number = spec.variation; args.obj["variation"] = number;
        number.number = spec.wear; args.obj["wear"] = number;
        Json translation; translation.type = Json::Type::Array;
        for (float v : {at.x, at.y, at.z}) { number.number = std::round(double(v)*100.0)/100.0; translation.arr.push_back(number); }
        args.obj["translation"] = std::move(translation);
        thingPlacedName_ = thingList_->items[std::size_t(item)];
        invoke("prop_create", args);
        thingPlacedName_.clear();
    }
    std::string thingPlacedName_;

    // ---- Reiter "Spiel": Bälle, Kisten und Auslöser-Zonen ----
    static constexpr const char* gameKinds_[8] = {"ball", "box", "heavy", "trigger", "anchor", "patrol", "chase", "guard"};
    void buildGameTab() {
        auto& g = tabPanel("SPIEL-BAUSTEINE");
        gameTab_ = &g;
        addLabel(g,{0,0,266,18},"In die 3D-Ansicht ziehen:",1.f);
        gameList_ = &g.add<DragListBox>(); gameList_->rect = {0,20,266,105}; gameList_->itemHeight = 21; gameList_->fontScale = 1.f;
        gameList_->items = {"Ball (hüpft und rollt)", "Kiste (lässt sich schieben)", "Schwere Kiste", "Auslöser-Zone (unsichtbar)", "Halterung (bleibt fest)",
                            "Wache (läuft hin und her)", "Jäger (verfolgt dich)", "Wächter (bleibt stehen)"};
        gameList_->selected = 0;
        gameList_->tooltip = "Halte einen Baustein mit der Maus fest und lass ihn in der 3D-Ansicht los.";
        gameList_->canDrag = [](int item) { return item >= 0 && item < 8; };
        gameList_->dragMoved = [this](int item, float x, float y) {
            dragPoint_ = pick(x, y);
            gamePreview_ = item;
            say(dragPoint_ ? "Loslassen stellt \"" + gameList_->items[std::size_t(item)] + "\" bei " + pointText(*dragPoint_) + " hin."
                           : "Ziehe ihn auf den Boden in der 3D-Ansicht.");
        };
        gameList_->dropped = [this](int item, float x, float y) {
            dragPoint_.reset(); gamePreview_ = -1;
            const auto point = pick(x, y);
            if (!point) { say("Nicht hingestellt: Lass den Baustein über dem Boden in der 3D-Ansicht los."); return; }
            placeGame(item, *point);
        };
        gameList_->cancelled = [this] { dragPoint_.reset(); gamePreview_ = -1; say("Ziehen abgebrochen."); };
        auto slider = [&](float y, const char* text, const char* tip, float lo, float hi, float step, float value,
                          const char* unit, ui::Slider*& out) {
            addLabel(g,{0,y+6,118,18},text,1.f);
            out = &g.add<ui::Slider>(); out->rect = {122,y+3,96,20}; out->min = lo; out->max = hi; out->step = step; out->tooltip = tip;
            auto* label = &addLabel(g,{222,y+6,48,18},"",1.f);
            auto* control = out;
            out->value.onChanged().connect([label, control, unit] {
                std::ostringstream text;
                if (std::string(unit) == "%") text << int(std::round(control->value.get()*100.f)) << " %";
                else text << std::fixed << std::setprecision(1) << control->value.get() << ' ' << unit;
                label->text = text.str(); });
            out->setValue(value);
        };
        slider(130,"Größe","Wie groß der Baustein ist (in Metern)",0.2f,3.f,0.1f,0.8f,"m",gameSize_);
        slider(160,"Starthöhe","Höhe über dem Boden. Eine Halterung bleibt dort, andere Körper fallen.",0.f,8.f,0.5f,3.f,"m",gameDrop_);
        slider(190,"Sprungkraft","Wie stark Ball und Kiste vom Boden abprallen",0.f,0.9f,0.05f,0.6f,"%",gameBounce_);
        gameContinuous_ = &g.add<ui::Checkbox>(); gameContinuous_->rect = {0,220,266,24};
        gameContinuous_->label = "Schutz vor Durchrutschen"; gameContinuous_->fontScale = 1.f;
        gameContinuous_->checked = true;
        gameContinuous_->tooltip = "Hilft schnellen Bällen und Kisten, nicht durch Wände zu rutschen. Wirkt mit Bullet-Physik.";
        addLabel(g,{0,252,266,18},"Nur für Auslöser:",1.f).color = {0.62f,0.68f,0.75f,1.f};
        gameMessage_ = &g.add<ui::LineEdit>(); gameMessage_->rect = {0,272,266,26}; gameMessage_->maxLength = 120;
        gameMessage_->text = std::string("Geschafft!"); gameMessage_->selectAllOnFocus = true;
        gameMessage_->tooltip = "Diese Meldung erscheint beim Spielen, wenn jemand in die Zone kommt";
        gameOnce_ = &g.add<ui::Checkbox>(); gameOnce_->rect = {0,304,120,24}; gameOnce_->label = "Nur einmal"; gameOnce_->fontScale = 1.f;
        gameOnce_->checked = true; gameOnce_->tooltip = "An: meldet sich nur beim ersten Mal. Aus: jedes Mal.";
        gameWho_ = &g.add<editor_style::ComboBox>(); gameWho_->rect = {126,304,140,26}; gameWho_->itemHeight = 22; gameWho_->fontScale = 1.f;
        gameWho_->items = {"nur Spieler", "nur Dinge", "alle"};
        gameWho_->selected = 0;
        gameWho_->tooltip = "Wer die Zone auslöst: du, ein Ball oder eine Kiste, oder alle";
        auto& place = button(g,{0,342,266,30},"In die Mitte stellen",[this]{
            const int item = gameList_->selected.get();
            if (item < 0 || item >= 8) { say("Wähle zuerst einen Baustein in der Liste aus."); return; }
            math::Vec3 at{0,0,0};
            if (shownDungeon_)
                for (const auto& room : shownDungeon_->level.rooms)
                    if (room.type == fuhglgraphics::procedural::DungeonRoomType::Entrance) at = {room.center.x, 0.f, room.center.z};
            if (shownWorld_) at.y = shownWorld_->heightAt(at.x, at.z);
            placeGame(item, at);
        });
        place.tooltip = "Stellt den ausgewählten Baustein in die Mitte (im Dungeon: in den Eingang)";
        button(g,{0,384,130,30},"Verbindungen", [this] {
            gameTab_->visible = false;
            jointTab_->visible = true;
            refreshJoints();
        }).tooltip = "Verbinde Bälle, Kisten und feste Halterungen.";
        button(g,{136,384,130,30},"Ziele", [this] {
            gameTab_->visible=false;
            servoTab_->visible=true;
            refreshServos();
        }).tooltip = "Zielpositionen und Auslöser für Scharniere und Schieber einstellen.";
        addLabel(g,{0,435,110,18},"Kamera:",1.f);
        levelCamera_ = &g.add<editor_style::ComboBox>(); levelCamera_->rect = {112,430,154,26}; levelCamera_->itemHeight = 22;
        levelCamera_->fontScale = 1.f; levelCamera_->items = {"hinter dir", "von oben", "aus den Augen"};
        levelCamera_->selected = 0;
        levelCamera_->tooltip = "Mit welcher Kamera dieses Level beim Spielen startet (wechseln geht immer mit C)";
        button(g,{0,464,266,30},"Spielregeln", [this] {
            gameTab_->visible = false;
            logicTab_->visible = true;
            refreshLogic();
        }).tooltip = "Punkte zählen, Zeit stoppen, gewinnen und verlieren: Wenn ... dann ...";
        // Only offer settings that matter to the selected building block.
        const auto updateBlockControls = [this] {
            const int item = gameList_->selected.get();
            const bool moving = item >= 0 && item < 3;
            const bool trigger = item == 3;
            const bool npc = item >= 5;
            gameBounce_->enabled = gameContinuous_->enabled = moving;
            gameDrop_->enabled = !trigger && !npc;
            gameSize_->enabled = !npc;
            gameMessage_->enabled = gameOnce_->enabled = gameWho_->enabled = trigger;
        };
        gameList_->selected.onChanged().connect(updateBlockControls);
        updateBlockControls();
        levelCamera_->selected.onChanged().connect([this] {
            if (refreshing_) return;
            const char* names[] = {"behind", "above", "eyes"};
            command(std::string("level_set_camera {\"camera\":\"") + names[std::clamp(levelCamera_->selected.get(), 0, 2)] + "\"}");
        });
    }
    /// Game rules ("Spielregeln"): the level's rules as sentences, ready-made
    /// templates that add a rule (and the variable or timer it needs) as one undo step.
    void buildLogicTab() {
        auto& g = tabPanel("SPIELREGELN");
        logicTab_ = &g;
        button(g,{0,0,96,28},"Zurück",[this]{ showTab(4); }).tooltip = "Zurück zu den Spiel-Bausteinen";
        logicLevel_ = &g.add<editor_style::ComboBox>(); logicLevel_->rect = {102,0,164,28}; logicLevel_->itemHeight = 22;
        logicLevel_->fontScale = 1.f;
        logicLevel_->tooltip = "Level des Spiels: hier ein anderes zum Bearbeiten öffnen (erst speichern).\n"
                               "Neues Level: Befehl level_create {\"id\":\"keller\"}";
        logicLevel_->selected.onChanged().connect([this] {
            if (refreshing_) return;
            const int row = logicLevel_->selected.get();
            if (row < 0 || row >= int(logicLevelIds_.size()) || logicLevelIds_[std::size_t(row)] == session_.level().id) return;
            command("level_open {\"id\":" + jsonText(logicLevelIds_[std::size_t(row)]) + "}");
        });
        addLabel(g,{0,36,266,18},"Regeln (Wenn ... dann ...):",1.f);
        logicRules_ = &g.add<ui::ListBox>(); logicRules_->rect = {0,56,266,120}; logicRules_->itemHeight = 19; logicRules_->fontScale = 1.f;
        logicRules_->tooltip = "Eine Regel anklicken: unten steht sie ganz.";
        logicRules_->selected.onChanged().connect([this] { if (!refreshing_) showLogicRule(); });
        logicRuleText_ = &g.add<ui::TextArea>(); logicRuleText_->rect = {0,180,266,52};
        logicRuleText_->readOnly = true; logicRuleText_->fontScale = 1.f;
        button(g,{0,236,266,26},"Regel löschen",[this] {
            const int row = logicRules_->selected.get();
            if (row < 0 || row >= int(logicRuleIds_.size())) { say("Wähle zuerst eine Regel aus."); return; }
            command("logic_delete {\"kind\":\"rule\",\"id\":" + jsonText(logicRuleIds_[std::size_t(row)]) + "}");
        }).tooltip = "Löscht die ausgewählte Regel (Rückgängig holt sie zurück).";
        addLabel(g,{0,272,266,18},"Neue Regel aus Vorlage:",1.f);
        logicTemplate_ = &g.add<editor_style::ComboBox>(); logicTemplate_->rect = {0,292,266,26}; logicTemplate_->itemHeight = 22;
        logicTemplate_->fontScale = 1.f;
        logicTemplate_->items = {"Einsammeln: Zone gibt +1 Punkt", "Ziel: Zone = gewonnen", "Falle: Zone = verloren",
                                 "Punkte-Ziel: ab Zahl gewonnen", "Countdown: Zahl Sekunden", "Begrüßung beim Start",
                                 "Gefangen: Figur berührt dich = verloren",
                                 "Aufheben: Zone gibt Gegenstand (Text)", "Tür: E öffnet mit Gegenstand (Text)",
                                 "Ausgang: E = Level (Text = Level-ID)", "Leben: Zone schadet Zahl je Sekunde",
                                 "Heiltrank: Taste heilt Zahl Leben",
                                 "Effekt: Zone startet Effekt (Asset)", "Sound: Zone spielt Klang (Asset)"};
        logicTemplate_->selected = 0;
        logicTemplate_->tooltip = "Für Zonen-Vorlagen erst eine Auslöser-Zone, für \"Gefangen\" eine Figur in der Szene auswählen.\n"
                                  "Gegenstände, Leben und Heiltrank gelten im ganzen Spiel (game.json, sofort gespeichert).\n"
                                  "Effekt/Sound: Unten das Asset aus der Liste wählen (Kategorie effekte/ton im Manifest).";
        addLabel(g,{0,328,44,18},"Text",1.f);
        logicText_ = &g.add<ui::LineEdit>(); logicText_->rect = {46,324,220,26}; logicText_->maxLength = 120;
        logicText_->text = std::string("Geschafft!"); logicText_->selectAllOnFocus = true;
        logicText_->tooltip = "Meldung oder Text für Gewonnen/Verloren";
        addLabel(g,{0,360,44,18},"Zahl",1.f);
        logicNumber_ = &g.add<ui::LineEdit>(); logicNumber_->rect = {46,356,80,26}; logicNumber_->maxLength = 8;
        logicNumber_->text = std::string("3"); logicNumber_->selectAllOnFocus = true;
        logicNumber_->tooltip = "Punkte für \"Punkte-Ziel\", Sekunden für \"Countdown\"";
        addLabel(g,{0,392,44,18},"Asset",1.f);
        logicAsset_ = &g.add<editor_style::ComboBox>(); logicAsset_->rect = {46,388,220,26}; logicAsset_->itemHeight = 20;
        logicAsset_->fontScale = 1.f;
        logicAsset_->tooltip = "Effekt- oder Sound-Asset aus dem Projekt (Kategorie effekte/ton).";
        button(g,{132,416,134,26},"Hinzufügen",[this] { addLogicTemplate(); })
            .tooltip = "Fügt die Regel hinzu. Ein Klick auf Rückgängig nimmt alles wieder weg.";
        logicValues_ = &g.add<ui::TextArea>(); logicValues_->rect = {0,448,266,34};
        logicValues_->readOnly = true; logicValues_->fontScale = 1.f;
    }
    static std::string jsonText(const std::string& text) {
        Json value; value.type = Json::Type::String; value.str = text;
        return io::writeJson(value, 0);
    }
    void refreshLogic() {
        if (!logicRules_) return;
        if (logicLevel_) { // the levels of the game, the open one selected
            Json game; std::string ignored;
            logicLevelIds_.clear(); logicLevel_->items.clear();
            int open = 0;
            if (session_.console("game_get", game, ignored))
                for (const auto& level : game.at("levels").arr) {
                    if (!level.at("id").isString()) continue;
                    if (level.at("open").asBool(false)) open = int(logicLevelIds_.size());
                    logicLevelIds_.push_back(level.at("id").str);
                    logicLevel_->items.push_back("Level " + level.at("id").str);
                }
            logicLevel_->selected = logicLevelIds_.empty() ? -1 : open;
        }
        if (logicAsset_) { // effect and sound assets of the project
            logicAssetIds_.clear(); logicAsset_->items.clear();
            Json assets; std::string ignored;
            const int kind = logicTemplate_ ? logicTemplate_->selected.get() : 0;
            const char* category = (kind == 12) ? "effekte" : (kind == 13) ? "ton" : "effekte";
            if (session_.console(std::string("asset_list {\"category\":\"") + category + "\"}", assets, ignored))
                for (const auto& asset : assets.at("assets").arr)
                    if (asset.contains("id") && asset.at("id").isString()) {
                        logicAssetIds_.push_back(asset.at("id").str);
                        logicAsset_->items.push_back(asset.at("id").str);
                    }
            logicAsset_->selected = logicAssetIds_.empty() ? -1 : 0;
        }
        const auto& logic = session_.level().logic;
        const int old = logicRules_->selected.get();
        logicRuleIds_.clear(); logicRules_->items.clear();
        for (const auto& rule : logic.rules) {
            logicRuleIds_.push_back(rule.id);
            logicRules_->items.push_back(fuhgame::project::describeLogicRule(rule));
        }
        logicRules_->selected = logicRuleIds_.empty() ? -1 : std::clamp(old, 0, int(logicRuleIds_.size()) - 1);
        showLogicRule();
        std::string values;
        for (const auto& v : logic.variables)
            values += "Wert \"" + (v.label.empty() ? v.id : v.label) + "\" (" + v.id + "): " + numberText(v.initial) +
                      (v.hud ? ", angezeigt" : "") + "\n";
        for (const auto& t : logic.timers)
            values += "Timer \"" + (t.label.empty() ? t.id : t.label) + "\" (" + t.id + "): " + numberText(t.seconds) + " s" +
                      (t.autostart ? ", startet sofort" : "") + "\n";
        if (values.empty()) values = "Noch keine Werte und Zeiten.\nVorlagen legen sie an.";
        logicValues_->text = wrapText(values, 33);
    }
    void showLogicRule() {
        const int row = logicRules_->selected.get();
        const auto& rules = session_.level().logic.rules;
        logicRuleText_->text = row >= 0 && row < int(rules.size())
            ? wrapText(fuhgame::project::describeLogicRule(rules[std::size_t(row)]), 33)
            : std::string(rules.empty() ? "Noch keine Regeln. Wähle unten eine Vorlage." : "");
    }
    void addLogicTemplate() {
        const int kind = logicTemplate_->selected.get();
        const std::string zone = session_.selection();
        const bool isZone = std::any_of(session_.gameObjects().begin(), session_.gameObjects().end(),
            [&](const auto& object) { return object.placement == zone && object.trigger; });
        if ((kind <= 2 || (kind >= 7 && kind <= 10)) && !isZone) { say("Wähle zuerst eine Auslöser-Zone in der Szene aus (Reiter \"Spiel\": Auslöser-Zone)."); return; }
        const bool isNpc = std::any_of(session_.npcs().begin(), session_.npcs().end(),
            [&](const auto& npc) { return npc.placement == zone; });
        if (kind == 6 && !isNpc) { say("Wähle zuerst eine Figur in der Szene aus (Reiter \"Spiel\": Wache, Jäger oder Wächter)."); return; }
        const std::string text = logicText_->text.get();
        double number = 0;
        try { number = std::stod(logicNumber_->text.get()); } catch (...) { number = -1; }
        if ((kind == 3 || kind == 4 || kind == 10 || kind == 11) && !(number > 0 && number <= 86400)) { say("Gib bei \"Zahl\" eine Zahl über 0 ein."); return; }
        if ((kind == 12 || kind == 13)) {
            if (!isZone) { say("Wähle zuerst eine Auslöser-Zone in der Szene aus (Reiter \"Spiel\": Auslöser-Zone)."); return; }
            const int assetRow = logicAsset_->selected.get();
            if (assetRow < 0 || assetRow >= int(logicAssetIds_.size())) { say("Lege zuerst ein Asset an (Reiter \"Dinge\" oder Effekt-Editor)."); return; }
            const std::string assetId = logicAssetIds_[std::size_t(assetRow)];
            const auto& logic0 = session_.level().logic;
            std::vector<std::string> steps;
            const std::string enter = "{\"event\":\"zone_enter\",\"source\":" + jsonText(zone) + "}";
            if (kind == 12)
                steps.push_back("{\"tool\":\"logic_set_rule\",\"arguments\":{\"rule\":{\"id\":\"fx-" + zone + "\",\"when\":" + enter +
                                ",\"then\":[{\"do\":\"effect\",\"target\":" + jsonText(assetId) + ",\"at\":" + jsonText(zone) + "}]}}}");
            else
                steps.push_back("{\"tool\":\"logic_set_rule\",\"arguments\":{\"rule\":{\"id\":\"snd-" + zone + "\",\"when\":" + enter +
                                ",\"then\":[{\"do\":\"sound\",\"target\":" + jsonText(assetId) + ",\"at\":" + jsonText(zone) + "}]}}}");
            std::string batch = "command_batch {\"label\":\"Spielregel\",\"commands\":[";
            for (std::size_t i = 0; i < steps.size(); ++i) batch += (i ? "," : "") + steps[i];
            batch += "]}";
            if (command(batch)) say("Neue Regel hinzugefügt. Zum Ausprobieren oben auf \"Spielen\" klicken.");
            return;
        }
        // Game-wide parts (items, health) go to game.json first: they are saved at once.
        const auto slug = [](const std::string& label) {
            std::string id;
            for (std::size_t i = 0; i < label.size(); ++i) {
                const unsigned char c = static_cast<unsigned char>(label[i]);
                if (c == 0xC3 && i + 1 < label.size()) { // ä ö ü ß (UTF-8)
                    const unsigned char n = static_cast<unsigned char>(label[++i]);
                    id += n == 0xA4 || n == 0x84 ? "ae" : n == 0xB6 || n == 0x96 ? "oe" : n == 0xBC || n == 0x9C ? "ue" : n == 0x9F ? "ss" : "-";
                } else if (std::isalnum(c)) id += char(std::tolower(c));
                else if (!id.empty() && id.back() != '-') id += '-';
            }
            while (!id.empty() && id.back() == '-') id.pop_back();
            return id.substr(0, 48);
        };
        const auto gameHas = [&](const char* list, const std::string& id) {
            Json game; std::string ignored;
            if (!session_.console("game_get", game, ignored) || !game.contains(list)) return false;
            for (const auto& entry : game.at(list).arr) if (entry.contains("id") && entry.at("id").str == id) return true;
            return false;
        };
        const auto gameSet = [&](const std::string& kind, const std::string& value) {
            return command("game_set {\"kind\":\"" + kind + "\",\"value\":" + value + "}");
        };
        const auto ensureHealth = [&] {
            if (!gameHas("variables", "health") &&
                !gameSet("variable", R"({"id":"health","initial":100,"min":0,"max":100,"hud":true,"label":"Leben"})")) return false;
            if (!gameHas("rules", "dead") &&
                !gameSet("rule", R"({"id":"dead","when":{"event":"variable","source":"game.health"},"if":[{"variable":"game.health","compare":"<=","value":0}],"then":[{"do":"lose","text":"Keine Kraft mehr"}]})"))
                return false;
            return true;
        };
        std::string item;
        if (kind == 7 || kind == 8) {
            const std::string label = text.empty() || text == "Geschafft!" ? "Schlüssel" : text;
            item = slug(label);
            if (item.empty()) { say("Schreib bei \"Text\" den Namen des Gegenstands, z. B. Schlüssel."); return; }
            if (!gameHas("items", item) && !gameSet("item", "{\"id\":" + jsonText(item) + ",\"label\":" + jsonText(label) + "}")) return;
        }
        if (kind == 9) {
            Json game; std::string ignored; bool known = false;
            if (session_.console("game_get", game, ignored))
                for (const auto& level : game.at("levels").arr) known = known || (level.at("id").isString() && level.at("id").str == text);
            if (!known) { say("Schreib bei \"Text\" die ID eines Levels des Projekts (Reiter Spiel: Level)."); return; }
        }
        if (kind == 10 && !ensureHealth()) return;
        if (kind == 11) {
            if (!ensureHealth()) return;
            if (!gameHas("items", "potion") &&
                !gameSet("item", R"({"id":"potion","label":"Heiltrank","max":3,"usable":true})")) return;
            if (!gameSet("rule", "{\"id\":\"drink\",\"when\":{\"event\":\"item_use\",\"source\":\"potion\"},\"then\":["
                                 "{\"do\":\"add\",\"target\":\"game.health\",\"value\":" + numberText(number) + "},"
                                 "{\"do\":\"item_take\",\"target\":\"potion\",\"value\":1}]}")) return;
            say("Heiltrank: Taste 1 heilt " + numberText(number) + " Leben (game.json). Mit \"Aufheben\" und Text Heiltrank "
                "legst du Tränke in die Welt.");
            return;
        }
        const auto& logic = session_.level().logic;
        std::vector<std::string> steps;
        const auto ensureScore = [&] {
            if (!logic.variable("score"))
                steps.push_back(R"({"tool":"logic_set_variable","arguments":{"variable":{"id":"score","label":"Punkte","hud":true,"min":0}}})");
        };
        const auto withText = [&](const char* action, const char* fallback) {
            return std::string("{\"do\":\"") + action + "\",\"text\":" + jsonText(text.empty() ? fallback : text) + "}";
        };
        const auto rule = [&](const std::string& id, const std::string& when, const std::string& conditions, const std::string& actions) {
            steps.push_back("{\"tool\":\"logic_set_rule\",\"arguments\":{\"rule\":{\"id\":" + jsonText(id) + ",\"when\":" + when +
                            (conditions.empty() ? "" : ",\"if\":" + conditions) + ",\"then\":" + actions + "}}}");
        };
        const std::string enter = "{\"event\":\"zone_enter\",\"source\":" + jsonText(zone) + "}";
        if (kind == 0) {
            ensureScore();
            rule("collect-" + zone, enter, "", "[{\"do\":\"add\",\"target\":\"score\",\"value\":1},{\"do\":\"hide\",\"target\":" + jsonText(zone) + "}]");
        } else if (kind == 1) rule("goal-" + zone, enter, "", "[" + withText("win", "Geschafft!") + "]");
        else if (kind == 2) rule("trap-" + zone, enter, "", "[" + withText("lose", "Erwischt!") + "]");
        else if (kind == 3) {
            ensureScore();
            rule("score-goal", R"({"event":"variable","source":"score"})",
                 "[{\"variable\":\"score\",\"compare\":\">=\",\"value\":" + numberText(number) + "}]", "[" + withText("win", "Geschafft!") + "]");
        } else if (kind == 4) {
            steps.push_back("{\"tool\":\"logic_set_timer\",\"arguments\":{\"timer\":{\"id\":\"countdown\",\"seconds\":" + numberText(number) +
                            ",\"autostart\":true,\"hud\":true,\"label\":\"Zeit\"}}}");
            rule("countdown-end", R"({"event":"timer","source":"countdown"})", "", "[" + withText("lose", "Die Zeit ist um!") + "]");
        } else if (kind == 7) {
            rule("take-" + zone, enter, "", "[{\"do\":\"item_give\",\"target\":" + jsonText(item) + ",\"value\":1},"
                 "{\"do\":\"hide\",\"target\":" + jsonText(zone) + "}]");
        } else if (kind == 8) {
            const std::string use = "{\"event\":\"zone_use\",\"source\":" + jsonText(zone) + "}";
            rule("locked-" + zone, use, "[{\"item\":" + jsonText(item) + ",\"compare\":\"<\",\"value\":1}]",
                 "[{\"do\":\"message\",\"text\":\"Abgeschlossen.\"}]");
            rule("open-" + zone, use, "[{\"item\":" + jsonText(item) + ",\"compare\":\">=\",\"value\":1}]",
                 "[{\"do\":\"item_take\",\"target\":" + jsonText(item) + ",\"value\":1},{\"do\":\"hide\",\"target\":" +
                 jsonText(zone) + "}]");
        } else if (kind == 9) {
            rule("exit-" + zone, "{\"event\":\"zone_use\",\"source\":" + jsonText(zone) + "}", "",
                 "[{\"do\":\"level_load\",\"target\":" + jsonText(text) + "}]");
        } else if (kind == 10) {
            steps.push_back("{\"tool\":\"logic_set_rule\",\"arguments\":{\"rule\":{\"id\":" + jsonText("hurt-" + zone) +
                ",\"when\":{\"event\":\"zone_stay\",\"source\":" + jsonText(zone) + "},\"cooldown\":1,\"then\":["
                "{\"do\":\"add\",\"target\":\"game.health\",\"value\":" + numberText(-number) + "}]}}}");
        } else if (kind == 6) {
            rule("caught-" + zone, "{\"event\":\"npc_touch\",\"source\":" + jsonText(zone) + "}", "",
                 "[" + withText("lose", "Erwischt!") + "]");
        } else {
            rule("welcome", R"({"event":"start"})", "", "[" + withText("message", "Los geht's!") + "]");
        }
        std::string batch = "command_batch {\"label\":\"Spielregel\",\"commands\":[";
        for (std::size_t i = 0; i < steps.size(); ++i) batch += (i ? "," : "") + steps[i];
        batch += "]}";
        if (command(batch)) say("Neue Regel: " + logicRules_->items.back() + "\nZum Ausprobieren oben auf \"Spielen\" klicken.");
    }
    void buildJointTab() {
        auto& panel = tabPanel("VERBINDUNGEN");
        jointTab_ = &panel;
        button(panel,{0,0,130,28},"Zurück zu Spiel",[this]{ showTab(4); });
        button(panel,{136,0,130,28},"Bruchgrenzen",[this] {
            jointTab_->visible=false; breakTab_->visible=true; refreshBreaks();
        }).tooltip="Optional Kraft- und Drehmomentgrenzen für jede Verbindung einstellen.";
        addLabel(panel,{0,38,266,18},"1. Zwei Bausteine wählen",1.f);
        auto combo = [&](float y, const char* text) -> editor_style::ComboBox* {
            auto& label = addLabel(panel,{0,y+6,76,18},text,1.f);
            if (std::string(text) == "Motor") jointMotorLabel_ = &label;
            auto& box = panel.add<editor_style::ComboBox>();
            box.rect = {78,y,188,28}; box.itemHeight = 24; box.fontScale = 1.f;
            return &box;
        };
        jointA_ = combo(59,"Erster");
        jointB_ = combo(93,"Zweiter");
        jointA_->tooltip = jointB_->tooltip = "Wähle Bälle, Kisten oder feste Halterungen. Mindestens einer muss beweglich sein.";
        addLabel(panel,{0,128,266,18},"2. Wie und wo?",1.f);
        jointKind_ = combo(150,"Art");
        jointKind_->items = {"Fest", "Scharnier 90 Grad", "Scharnier frei", "Schieber +/- 1 m", "Schieber +/- 3 m", "Schieber frei", "Schieber eigener Weg", "Scharnier eigener Winkel", "Kugelgelenk frei", "Feder / Dämpfer"};
        jointKind_->maxVisibleItems = int(jointKind_->items.size());
        jointKind_->selected = 0;
        jointKind_->tooltip = "Fest: wie zusammengeklebt. Scharnier: drehen. Schieber: gerade schieben, ohne Drehen. Die Meter sind der Weg in jede Richtung. Kugelgelenk: frei um einen Punkt drehen. Feder: elastische Bewegung entlang der Achse.";
        jointAxis_ = combo(184,"Achse");
        jointAxis_->items = {"X (waagerecht)", "Y (senkrecht)", "Z (waagerecht)"};
        jointAxis_->selected = 2;
        jointAxis_->tooltip = "Scharnier: drehen um diese Achse. Schieber: entlang dieser Achse schieben.";
        jointPivot_ = combo(218,"Punkt");
        jointPivot_->items = {"In der Mitte", "Am ersten", "Am zweiten", "Selbst bestimmen"};
        jointPivot_->selected = 0;
        jointPivot_->tooltip = "Der Punkt, um den sich das Gelenk dreht. Wähle eine einfache Position oder verschiebe ihn selbst.";
        const char* labels[] = {"X", "Y", "Z"};
        for (int i = 0; i < 3; ++i) {
            addLabel(panel,{float(i*89),259,17,18},labels[i],1.f);
            auto& field = panel.add<ui::LineEdit>();
            field.rect = {float(i*89+18),253,66,28}; field.selectAllOnFocus = true; field.maxLength = 16;
            field.text = std::string("0"); field.tooltip = "Abstand vom Mittelpunkt in Metern (+ oder -). Y ist die Höhe.";
            jointOffsets_[i] = &field;
        }
        jointMotor_ = combo(286,"Motor");
        jointMotor_->items = {"Aus", "Langsam vor", "Langsam zurück", "Schnell vor", "Schnell zurück", "Bremsen", "Eigene Werte (KI)"};
        jointMotor_->selected = 0;
        jointMotor_->tooltip = "Scharnier: langsam 45, schnell 180 Grad/s (100 Nm). Schieber: langsam 0,5, schnell 2 m/s (100 N). Bremsen: Zieltempo null. Eigene Werte per KI.";
        // The passive spring parameters occupy the same space as the motor
        // controls. Explicit units in tooltips, no forced preset.
        const char* springLabels[] = {"k","c","Ruhe"};
        const char* springValues[] = {"100","10","0"};
        const char* springTips[] = {"Federsteifigkeit k in N/m (0..100000)", "Dämpfung c in Ns/m (0..100000)", "Ruhelage relativ zur Startpose in m (-1000..1000)"};
        for (int i=0;i<3;++i) {
            jointSpringLabels_[i] = &addLabel(panel,{float(i*89),291,42,18},springLabels[i],1.f);
            jointSpringLabels_[i]->visible = false;
            auto& field = panel.add<ui::LineEdit>();
            field.rect = {float(i*89+(i==2?35:18)),286,float(i==2?49:66),28};
            field.text = std::string(springValues[i]); field.tooltip = springTips[i];
            field.selectAllOnFocus = true; field.maxLength = 16; field.visible = false;
            jointSpringFields_[i]=&field;
        }
        jointCreate_ = &button(panel,{0,319,266,28},"Verbinden",[this]{ createJoint(); });
        jointList_ = &panel.add<ui::ListBox>(); jointList_->rect = {0,369,266,47};
        jointList_->itemHeight = 24; jointList_->fontScale = 1.f;
        jointRemove_ = &button(panel,{0,420,130,28},"Verbindung lösen",[this] {
            const int index = jointList_->selected.get();
            if (index < 0 || index >= int(session_.level().joints.size())) return;
            auto args = objectJson(); args.obj["id"] = stringJson(session_.level().joints[std::size_t(index)].id);
            invoke("joint_delete",args);
        });
        jointSetMotor_ = &button(panel,{136,420,130,28},"Motor ändern",[this] {
            if (!jointSetMotor_->enabled) return;
            const auto& joint = session_.level().joints[std::size_t(jointList_->selected.get())];
            auto args = objectJson(); args.obj["id"] = stringJson(joint.id);
            if (joint.kind == "spring") {
                const auto spring = readSpringFields();
                if (!spring) return;
                args.obj["spring"] = fuhgame::project::levelSpringJson(*spring);
                invoke("joint_set_spring",args);
            } else if (joint.kind == "slider") {
                args.obj["sliderMotor"] = fuhgame::project::levelSliderMotorJson(sliderMotorPreset());
                invoke(session_.play().running() ? "game_joint_slider_motor" : "joint_set_slider_motor",args);
            } else {
                args.obj["motor"] = fuhgame::project::levelMotorJson(motorPreset());
                invoke(session_.play().running() ? "game_joint_motor" : "joint_set_motor",args);
            }
        });
        jointGeometryOpen_=&button(panel,{0,453,266,27},"Gelenk bearbeiten",[this]{
            const int row=jointList_->selected.get();
            if(row<0 || row>=int(session_.level().joints.size())) return;
            jointGeometryId_=session_.level().joints[std::size_t(row)].id;
            jointTab_->visible=false; jointGeometryTab_->visible=true;
            refreshJointGeometry();updateTools();
        });
        jointGeometryOpen_->tooltip="Punkt mit den XYZ-Griffen verschieben; Achse und Grenzen frei einstellen.";
        // Keep the creation feedback as a tooltip without crowding the list.
        jointHint_ = &addLabel(panel,{0,350,266,18},"Deine Verbindungen",1.f);
        jointHint_->color=editor_style::mutedText;
        for (auto* control : {jointA_,jointB_,jointKind_,jointPivot_,jointMotor_}) control->selected.onChanged().connect([this]{ updateJointControls(); });
        jointList_->selected.onChanged().connect([this]{ loadJointMotorPreset(); updateJointControls(); });
    }

    /// The geometry editor works on a detached draft. Moving a handle is
    /// just another way of typing its offset; only Apply is a document edit.
    void buildJointGeometryTab() {
        auto& pane=tabPanel("GELENKGEOMETRIE");
        jointGeometryTab_=&pane;
        button(pane,{0,0,266,27},"Zurück zu Verbindungen",[this]{
            view_->cancelGesture();jointGeometryTab_->visible=false;jointTab_->visible=true;
            refreshJoints();
            const auto& joints=session_.level().joints;
            const auto selected=std::find_if(joints.begin(),joints.end(),[&](const auto& joint){return joint.id==jointGeometryId_;});
            if(selected!=joints.end()) {
                jointList_->selected=int(selected-joints.begin());
                jointList_->ensureVisible(jointList_->selected.get());
            }
            updateTools();
        });
        jointGeometryList_=&pane.add<ui::ListBox>();
        jointGeometryList_->rect={0,34,266,58};jointGeometryList_->itemHeight=23;jointGeometryList_->fontScale=1.f;
        jointGeometryList_->tooltip="Wähle die Verbindung, nicht einen einzelnen Körper.";
        jointGeometryKind_=&addLabel(pane,{0,100,266,20},"",1.f);
        addLabel(pane,{0,129,266,18},"Punkt: Versatz in Metern",1.f);
        for(int i=0;i<3;++i) {
            addLabel(pane,{float(i*89),158,18,18},std::string(1,"XYZ"[i]),1.f);
            auto& field=pane.add<ui::LineEdit>();field.rect={float(i*89+18),151,66,29};
            field.maxLength=24;field.selectAllOnFocus=true;
            field.tooltip="Versatz vom Mittelpunkt der Körper; Griff in der 3D-Ansicht ziehen.";
            jointGeometryFields_[i]=&field;
        }
        jointGeometryCenter_=&button(pane,{0,188,130,27},"Punkt in Mitte",[this]{
            for(int i=0;i<3;++i) jointGeometryFields_[i]->text=std::string("0");
        });
        jointGeometryReset_=&button(pane,{136,188,130,27},"Entwurf verwerfen",[this]{loadJointGeometry();});
        addLabel(pane,{0,232,76,20},"Achse",1.f);
        auto& axis=pane.add<editor_style::ComboBox>();jointGeometryAxis_=&axis;
        axis.rect={78,225,188,29};axis.itemHeight=23;axis.fontScale=1.f;
        axis.items={"X (waagerecht)","Y (senkrecht)","Z (waagerecht)"};
        axis.tooltip="Weltachse für Scharnier, Schieber oder Feder. Keine Achse bei Fest/Kugel.";
        jointGeometryLimited_=&pane.add<ui::Checkbox>();
        jointGeometryLimited_->rect={0,264,266,25};jointGeometryLimited_->label="Bewegung begrenzen";
        jointGeometryLimited_->fontScale=1.f;
        jointGeometryLabels_[0]=&addLabel(pane,{0,300,130,18},"",1.f);
        jointGeometryLabels_[1]=&addLabel(pane,{136,300,130,18},"",1.f);
        for(int i=0;i<2;++i) {
            auto& field=pane.add<ui::LineEdit>();field.rect={float(i*136),322,130,28};
            field.maxLength=24;field.selectAllOnFocus=true;
            jointGeometryFields_[3+i]=&field;
        }
        jointGeometrySnap_=&pane.add<ui::Checkbox>();
        jointGeometrySnap_->rect={0,362,266,25};jointGeometrySnap_->label="Raster 25 cm";
        jointGeometrySnap_->fontScale=1.f;jointGeometrySnap_->checked=true;
        jointGeometryApply_=&button(pane,{0,395,266,30},"Geometrie übernehmen",[this]{applyJointGeometry();});
        jointGeometryHint_=&addLabel(pane,{0,433,266,20},"XYZ-Griffe ziehen.",1.f);
        jointGeometryHint_->tooltip="Änderungen bleiben Entwurf bis Übernehmen; Escape bricht den aktuellen Zug ab.";
        jointGeometryList_->selected.onChanged().connect([this]{
            if(loadingJointGeometry_) return;
            view_->cancelGesture();
            const int row=jointGeometryList_->selected.get();
            jointGeometryId_=row>=0 && row<int(jointGeometryIds_.size())?jointGeometryIds_[std::size_t(row)]:"";
            loadJointGeometry();
        });
        jointGeometryLimited_->checked.onChanged().connect([this]{if(!loadingJointGeometry_) updateJointGeometryControls();});
    }
    const fuhgame::project::LevelJoint* selectedJointGeometry() const {
        const auto& joints=session_.level().joints;
        const auto found=std::find_if(joints.begin(),joints.end(),[&](const auto& joint){return joint.id==jointGeometryId_;});
        return found==joints.end()?nullptr:&*found;
    }
    void refreshJointGeometry() {
        if(!jointGeometryTab_ || !jointGeometryTab_->visible) return;
        loadingJointGeometry_=true;
        jointGeometryIds_.clear();jointGeometryList_->items.clear();
        int row=-1;
        for(const auto& joint:session_.level().joints) {
            if(joint.id==jointGeometryId_) row=int(jointGeometryIds_.size());
            jointGeometryIds_.push_back(joint.id);
            jointGeometryList_->items.push_back(joint.id+" ("+joint.kind+")");
        }
        jointGeometryList_->selected=row;
        loadingJointGeometry_=false;loadJointGeometry();
    }
    void loadJointGeometry() {
        const auto* joint=selectedJointGeometry();
        loadingJointGeometry_=true;
        const auto offset=joint && joint->pivotOffset?*joint->pivotOffset:std::array<double,3>{};
        for(int i=0;i<3;++i) jointGeometryFields_[i]->text=numberText(offset[std::size_t(i)]);
        jointGeometryAxis_->selected=joint && joint->axis=="x"?0:joint && joint->axis=="y"?1:2;
        const bool hinge=joint && joint->kind=="hinge";
        const bool linear=joint && (joint->kind=="slider" || joint->kind=="spring");
        jointGeometryLimited_->checked=joint && (joint->limitDegrees.has_value() || joint->travelMeters.has_value());
        const auto travel=joint && joint->travelMeters?*joint->travelMeters:std::array<double,2>{-1.,1.};
        jointGeometryFields_[3]->text=numberText(hinge?joint->limitDegrees.value_or(90.):travel[0]);
        jointGeometryFields_[4]->text=numberText(travel[1]);
        jointGeometryLabels_[0]->text=hinge?"+/- Grad":linear?"Min. (m)":"";
        jointGeometryLabels_[1]->text=linear?"Max. (m)":"";
        const std::string kind=!joint?"Keine Verbindung":joint->kind=="fixed"?"Fest":joint->kind=="ball"?"Kugelgelenk":hinge?"Scharnier":joint->kind=="spring"?"Feder / Dämpfer":"Schieber";
        jointGeometryKind_->text=joint?kind+": "+joint->a+" + "+joint->b:kind;
        jointGeometryKind_->tooltip=jointGeometryKind_->text.get();
        loadingJointGeometry_=false;updateJointGeometryControls();
    }
    void updateJointGeometryControls() {
        const auto* joint=selectedJointGeometry();
        const bool edit=joint && !session_.play().running();
        const bool hinge=joint && joint->kind=="hinge";
        const bool linear=joint && (joint->kind=="slider" || joint->kind=="spring");
        for(int i=0;i<3;++i) jointGeometryFields_[i]->enabled=edit;
        jointGeometryAxis_->enabled=edit && (hinge || linear);
        jointGeometryLimited_->enabled=edit && (hinge || linear);
        for(int i=0;i<2;++i) {
            jointGeometryFields_[3+i]->visible=jointGeometryLabels_[i]->visible=i==0?(hinge||linear):linear;
            jointGeometryFields_[3+i]->enabled=edit && jointGeometryLimited_->checked.get() && (i==0?(hinge||linear):linear);
        }
        jointGeometryApply_->enabled=jointGeometryCenter_->enabled=jointGeometryReset_->enabled=jointGeometrySnap_->enabled=edit;
        jointGeometryHint_->text=session_.play().running()?"Zum Ändern: Spiel stoppen":!joint?"Wähle eine Verbindung.":"XYZ-Griffe ziehen.";
    }
    static std::optional<double> geometryNumber(const ui::LineEdit* field,double original) {
        auto value=field->text.get();
        // Keep exact stored doubles when readable formatting rounded them.
        if(value==numberText(original)) return original;
        std::replace(value.begin(),value.end(),',','.');
        try {
            std::size_t end=0; const double parsed=std::stod(value,&end);
            if(end==value.size() && std::isfinite(parsed)) return parsed;
        } catch(const std::exception&) {}
        return {};
    }
    std::optional<fuhgame::project::LevelJoint> jointGeometryDraft(std::string* error=nullptr) const {
        const auto* joint=selectedJointGeometry();
        if(!joint) return {};
        auto candidate=fuhgame::project::levelJointJson(*joint);
        auto number=[](double value){Json result;result.type=Json::Type::Number;result.number=value;return result;};
        auto invalid=[&](){if(error)*error="Bitte gültige Zahlen für Punkt und Grenzen eingeben.";return std::optional<fuhgame::project::LevelJoint>{};};
        Json offset;offset.type=Json::Type::Array;
        const auto original=joint->pivotOffset.value_or(std::array<double,3>{});
        bool nonzero=false;
        for(int i=0;i<3;++i) {
            const auto v=geometryNumber(jointGeometryFields_[i],original[std::size_t(i)]);
            if(!v)return invalid();
            nonzero|=*v!=0.;offset.arr.push_back(number(*v));
        }
        if(nonzero || joint->pivotOffset)candidate.obj["pivotOffset"]=offset;
        else candidate.obj.erase("pivotOffset");
        const bool hinge=joint->kind=="hinge",linear=joint->kind=="slider" || joint->kind=="spring";
        if(hinge || linear) {
            const char* axes[]={"x","y","z"};
            candidate.obj["axis"]=stringJson(axes[std::clamp(jointGeometryAxis_->selected.get(),0,2)]);
        }
        if(hinge) {
            candidate.obj["limitDegrees"]=Json{};
            if(jointGeometryLimited_->checked.get()) {
                const auto angle=geometryNumber(jointGeometryFields_[3],joint->limitDegrees.value_or(90.));
                if(!angle)return invalid();
                candidate.obj["limitDegrees"]=number(*angle);
            }
        }
        if(linear) {
            candidate.obj.erase("travelMeters");
            if(jointGeometryLimited_->checked.get()) {
                const auto originalTravel=joint->travelMeters.value_or(std::array<double,2>{-1.,1.});
                Json travel;travel.type=Json::Type::Array;
                for(int i=0;i<2;++i) {
                    const auto v=geometryNumber(jointGeometryFields_[3+i],originalTravel[std::size_t(i)]);
                    if(!v)return invalid();
                    travel.arr.push_back(number(*v));
                }
                candidate.obj["travelMeters"]=std::move(travel);
            }
        }
        fuhgame::project::LevelJoint draft;std::string explanation;
        if(!fuhgame::project::parseLevelJoint(candidate,draft,explanation)) {
            if(error)*error=explanation;return {};
        }
        return draft;
    }
    void applyJointGeometry() {
        if(session_.play().running())return;
        std::string error;const auto draft=jointGeometryDraft(&error);
        if(!draft){say(error);return;}
        const auto encoded=fuhgame::project::levelJointJson(*draft);
        auto args=objectJson();args.obj["id"]=encoded.at("id");
        args.obj["pivotOffset"]=encoded.at("pivotOffset");
        if(draft->kind=="hinge" || draft->kind=="slider" || draft->kind=="spring") args.obj["axis"]=encoded.at("axis");
        if(draft->kind=="hinge") args.obj["limitDegrees"]=encoded.at("limitDegrees");
        if(draft->kind=="slider" || draft->kind=="spring") args.obj["travelMeters"]=encoded.at("travelMeters");
        invoke("joint_set_geometry",args);
    }
    std::optional<math::Vec3> jointRestPivot(const fuhgame::project::LevelJoint& joint) const {
        std::optional<math::Vec3> first,second;
        for(const auto& object:session_.gameObjects()) if(object.body) {
            if(object.placement==joint.a)first=fuhgame::runtime::PlayObjects::bodyCenter(object);
            if(object.placement==joint.b)second=fuhgame::runtime::PlayObjects::bodyCenter(object);
        }
        if(!first || !second)return {};
        return fuhgame::runtime::PlayObjects::jointPivot(joint,*first,*second);
    }
    void buildPhysicsTab() {
        auto& panel = tabPanel("PHYSIK DES OBJEKTS");
        physicsTab_ = &panel;
        physicsSelection_ = &addLabel(panel,{0,0,266,20},"",1.15f);
        addLabel(panel,{0,29,266,18},"Körper im Objekt:",1.f);
        physicsBodies_ = &panel.add<ui::ListBox>();
        physicsBodies_->rect = {0,50,266,62}; physicsBodies_->itemHeight=24; physicsBodies_->fontScale=1.f;
        physicsBodies_->tooltip = "Bei mehreren Körpern kannst du jeden einzeln einstellen.";
        physicsShape_ = &addLabel(panel,{0,122,266,20},"",1.f);
        const char* names[] = {"Masse (kg)", "Abprallen (0-1)", "Reibung (0-1)"};
        const char* tips[] = {"Wie schwer ist der Körper? 0,05 bis 1000 kg.",
            "0: springt nicht zurück. 1: maximal elastisch. Freie Zahl von 0 bis 1.",
            "0: gleitet leicht. 1: viel Reibung. Freie Zahl von 0 bis 1."};
        for (int i=0; i<3; ++i) {
            addLabel(panel,{0,float(147+i*38),135,20},names[i],1.f);
            auto& field = panel.add<ui::LineEdit>(); field.rect = {138,float(141+i*38),128,28};
            field.maxLength=24; field.selectAllOnFocus=true; field.tooltip=tips[i];
            physicsFields_[i]=&field;
        }
        physicsCcd_ = &panel.add<ui::Checkbox>(); physicsCcd_->rect={0,260,266,25};
        physicsCcd_->label = "Schutz vor Durchrutschen"; physicsCcd_->fontScale=1.f;
        physicsCcd_->tooltip = "Bullet: schützt schnelle Körper vor dem Durchqueren dünner Wände.";
        physicsApply_ = &button(panel,{0,291,266,30},"Physik übernehmen",[this]{applyPhysics(false);});
        physicsReset_ = &button(panel,{0,325,266,28},"Bausteinwerte zurück",[this]{applyPhysics(true);});
        physicsReset_->fontScale=1.f;
        physicsReset_->tooltip = "Entfernt nur die eigenen Werte dieses Körpers; danach gelten wieder die Baustein-/Variantenwerte.";
        physicsStatus_ = &addLabel(panel,{0,358,266,20},"",1.f);
        materialOpen_=&button(panel,{0,383,266,27},"Material bearbeiten",[this]{
            physicsTab_->visible=false;materialTab_->visible=true;loadMaterialFields();
        });
        materialOpen_->tooltip="Kontaktwerte und optionale Vorlagen, auch für feste Körper.";
        colliderOpen_=&button(panel,{0,420,266,27},"Kollisionsform bearbeiten",[this]{
            physicsTab_->visible=false;colliderTab_->visible=true;loadColliderFields();
        });
        colliderOpen_->tooltip="Form, Maße und Versatz mit Vorschau im 3D-Fenster.";
        button(panel,{0,452,130,28},"Spiel-Bausteine",[this]{showTab(4);}).tooltip="Neue Körper und Auslöser anlegen.";
        button(panel,{136,452,130,28},"Verbindungen",[this]{showTab(4);gameTab_->visible=false;jointTab_->visible=true;refreshJoints();});
        button(panel,{0,486,130,28},"Physik-Debug",[this]{
            physicsTab_->visible=false;physicsDebugTab_->visible=true;
            updatePhysicsDebug();
        }).tooltip="Zeigt Kollisionsformen, echte Kontakte, Kraftpfeile und Teststrahlen.";
        button(panel,{136,486,130,28},"Physik prüfen",[this]{
            physicsTab_->visible=false;physicsCheckTab_->visible=true;runPhysicsCheck();
        }).tooltip="Sucht typische Fehler im Aufbau, ohne das Spiel zu starten.";
        physicsBodies_->selected.onChanged().connect([this]{if(!loadingPhysics_) loadPhysicsFields();});
    }
    /// Optional expert panel: x-ray overlays never interfere with editing
    /// transforms or change the isolated play snapshot. The simple collider
    /// toggle is the only layer enabled by default.
    void buildPhysicsDebugTab() {
        auto& pane=tabPanel("PHYSIK-DEBUG");
        physicsDebugTab_=&pane;
        button(pane,{0,0,266,27},"Zurück zu Physik",[this]{
            physicsDebugTab_->visible=false;physicsTab_->visible=true;refreshPhysics();
        });
        debugBackend_=&addLabel(pane,{0,32,266,18},"",1.f);
        debugCounts_=&addLabel(pane,{0,54,266,18},"",1.f);
        const auto checkbox=[&](float y,const std::string& caption,bool initial){
            auto& box=pane.add<ui::Checkbox>();box.rect={0,y,266,24};box.label=caption;box.fontScale=1.f;box.checked=initial;return &box;
        };
        debugColliders_=checkbox(77,"Kollisionsformen",true);
        addLabel(pane,{21,101,245,18},"Türkis / gelb: Hülle",1.f).color=editor_debug::colliderColor;
        debugContacts_=checkbox(121,"Kontaktpunkte",false);
        addLabel(pane,{21,145,245,18},"Grün: Punkt + Normale",1.f).color=editor_debug::contactColor;
        debugForces_=checkbox(165,"Kraftpfeile",false);
        addLabel(pane,{21,190,245,18},"Rot: Gewicht; Pink: Kontakt",1.f).color=editor_debug::forceColor;
        debugForceStatus_=&addLabel(pane,{0,211,266,18},"10 N = 1 m, max. 2 m",1.f);
        debugForceStatus_->tooltip="Gewicht = Masse × g; Kontakt = gemeldeter Normalimpuls / Tickdauer, nicht die Gesamtkraft.";
        addLabel(pane,{0,239,266,18},"Teststrahl (XYZ in m)",1.05f);
        const char* labels[]={"Von","Ziel"};
        for(int row=0;row<2;++row) {
            addLabel(pane,{0,float(267+row*35),43,18},labels[row],1.f);
            for(int axis=0;axis<3;++axis) {
                auto& field=pane.add<ui::LineEdit>();field.rect={float(44+axis*74),float(260+row*35),70,28};
                field.maxLength=24;field.selectAllOnFocus=true;field.tooltip=std::string(labels[row])+" "+std::string(1,"XYZ"[axis])+" in Weltmetern";
                const double defaults[]={1,4,0,1,-1,0};
                field.text=numberText(defaults[row*3+axis]);debugRayFields_[row*3+axis]=&field;
            }
        }
        const char* layerNames[]={"Boden","Fest","Körper","Spieler"};
        for(int i=0;i<4;++i) {
            auto& box=pane.add<ui::Checkbox>();box.rect={float((i%2)*136),float(331+i/2*26),130,24};
            box.label=layerNames[i];box.fontScale=1.f;box.checked=i<3;debugLayers_[i]=&box;
        }
        debugTrace_=&button(pane,{0,388,160,29},"Strahl testen",[this]{traceDebugRay();});
        button(pane,{166,388,100,29},"Löschen",[this]{debugRay_.reset();updatePhysicsDebug();});
        debugRayStatus_=&addLabel(pane,{0,423,266,20},"",1.f);
        debugRayTick_=&addLabel(pane,{0,446,266,20},"",1.f);
        debugRayStatus_->tooltip="Gelb bis zum ersten Treffer, Grau danach. Weiße Normale am Treffer. Die Messung bleibt am gemessenen Tick.";
    }
    /// P4.6: the same check as the MCP tool physics_check, in plain words.
    /// Selecting a hint shows its objects; simple cases can be fixed directly.
    void buildPhysicsCheckTab() {
        auto& pane=tabPanel("PHYSIK PRÜFEN");
        physicsCheckTab_=&pane;
        button(pane,{0,0,266,27},"Zurück zu Physik",[this]{
            physicsCheckTab_->visible=false;physicsTab_->visible=true;refreshPhysics();
        });
        button(pane,{0,32,266,29},"Jetzt prüfen",[this]{runPhysicsCheck();})
            .tooltip="Prüft alle Körper und Verbindungen des Levels. Das Level bleibt unverändert.";
        checkStatus_=&addLabel(pane,{0,68,266,20},"",1.f);
        checkIssues_=&pane.add<ui::ListBox>();
        checkIssues_->rect={0,92,266,122};checkIssues_->itemHeight=24;checkIssues_->fontScale=1.f;
        checkIssues_->tooltip="Klick einen Hinweis an, um die Erklärung und die Objekte zu sehen.";
        checkDetail_=&addLabel(pane,{0,222,266,112},"",1.f);
        checkDetail_->wrap=true;
        for(int i=0;i<2;++i) {
            checkShow_[std::size_t(i)]=&button(pane,{0,float(340+i*33),266,28},"",[this,i]{showCheckPlacement(i);});
            checkShow_[std::size_t(i)]->fontScale=1.f;
            checkShow_[std::size_t(i)]->tooltip="Wählt das Objekt aus und zeigt es in der 3D-Ansicht.";
        }
        checkFix_=&button(pane,{0,412,266,29},"Schutz einschalten",[this]{fixCheckIssue();});
        checkFix_->tooltip="Schaltet den Schutz vor Durchrutschen für diesen Körper ein (rückgängig machbar).";
        checkIssues_->selected.onChanged().connect([this]{showCheckIssue();});
    }
    static std::string checkTitle(const fuhgame::runtime::PhysicsIssue& issue) {
        if(issue.code=="start_overlap") return "Ineinander";
        if(issue.code=="mass_ratio") return "Ungleich schwer";
        if(issue.code=="tunneling_risk") return "Rutscht durch";
        return issue.code;
    }
    static std::string checkExplanation(const fuhgame::runtime::PhysicsIssue& issue) {
        if(issue.code=="start_overlap")
            return "Diese Körper beginnen ineinander und springen beim Start auseinander. Schiebe sie ein Stück auseinander.";
        if(issue.code=="mass_ratio")
            return "Verbindung \""+issue.joint+"\": ein Körper ist über 100-mal schwerer. Das wackelt. Massen angleichen oder an eine Halterung hängen.";
        if(issue.code=="tunneling_risk")
            return "Kleiner Körper ohne Schutz vor Durchrutschen. Wenn er schnell ist, kann er durch dünne Wände fallen.";
        return issue.message;
    }
    void runPhysicsCheck() {
        checkResults_=fuhgame::runtime::PlayObjects::check(session_.gameObjects(),session_.level().joints);
        checkIssues_->items.clear();
        for(const auto& issue:checkResults_) checkIssues_->items.push_back(checkTitle(issue)+": "+issue.placements.front());
        checkStatus_->text=checkResults_.empty()?"Alles in Ordnung - keine Hinweise.":
            std::to_string(checkResults_.size())+(checkResults_.size()==1?" Hinweis gefunden":" Hinweise gefunden");
        checkStatus_->color=checkResults_.empty()?math::Vec4{.45f,.9f,.45f,1.f}:math::Vec4{1.f,.78f,.3f,1.f};
        checkIssues_->selected=checkResults_.empty()?-1:0;
        showCheckIssue();
        std::cout<<"PHYSICS_CHECK issues="<<checkResults_.size();
        for(const auto& issue:checkResults_) std::cout<<' '<<issue.code;
        std::cout<<'\n';
    }
    const fuhgame::runtime::PhysicsIssue* selectedCheckIssue() const {
        const int row=checkIssues_->selected.get();
        return row>=0 && std::size_t(row)<checkResults_.size()?&checkResults_[std::size_t(row)]:nullptr;
    }
    void showCheckIssue() {
        const auto* issue=selectedCheckIssue();
        checkDetail_->text=issue?checkExplanation(*issue):"";
        for(std::size_t i=0;i<2;++i) {
            const bool has=issue && i<issue->placements.size();
            checkShow_[i]->visible=has;
            if(has) checkShow_[i]->text="Zeigen: "+issue->placements[i];
        }
        checkFix_->visible=issue!=nullptr;
        if(issue) {
            if(issue->code=="start_overlap") {
                checkFix_->text="Auseinanderschieben";
                checkFix_->tooltip="Schiebt den beweglichen Körper ein Stück zur Seite, bis nichts mehr ineinander steckt (rückgängig machbar).";
            } else if(issue->code=="mass_ratio") {
                checkFix_->text="Gewichte angleichen";
                checkFix_->tooltip="Macht den schweren Körper höchstens 50-mal so schwer wie den leichten (rückgängig machbar).";
            } else {
                checkFix_->text="Schutz einschalten";
                checkFix_->tooltip="Schaltet den Schutz vor Durchrutschen für diesen Körper ein (rückgängig machbar).";
            }
        }
        checkFix_->enabled=!session_.play().running();
    }
    void showCheckPlacement(int index) {
        const auto* issue=selectedCheckIssue();
        if(!issue || std::size_t(index)>=issue->placements.size()) return;
        auto args=objectJson();args.obj["id"]=stringJson(issue->placements[std::size_t(index)]);
        invoke("level_select",args);
        focusSelected();
    }
    void fixCheckIssue() {
        const auto* issue=selectedCheckIssue();
        if(!issue || issue->placements.empty()) return;
        // The same command as the MCP tool physics_fix: one undoable edit.
        Json result; std::string error; auto args=objectJson();
        args.obj["code"]=stringJson(issue->code);
        args.obj["placement"]=stringJson(issue->placements.front());
        if(!session_.call("physics_fix",args,result,error)) {say(error);return;}
        runPhysicsCheck();
    }
    void traceDebugRay() {
        std::array<float,6> values{};
        for(int i=0;i<6;++i) {
            auto text=debugRayFields_[i]->text.get();std::replace(text.begin(),text.end(),',','.');
            try {
                std::size_t end=0;const double number=std::stod(text,&end);
                if(end!=text.size()||!std::isfinite(number)||std::abs(number)>1e6)throw std::out_of_range("coordinate");
                values[i]=float(number);
            } catch(const std::exception&) {say("Bitte sechs gültige XYZ-Koordinaten eingeben.");return;}
        }
        fuhgame::physics::LayerMask mask=0;
        for(int i=0;i<4;++i)if(debugLayers_[i]->checked.get())mask|=1u<<i;
        ed::PhysicsDebugRay ray;std::string error;
        if(!ed::tracePhysicsDebugRay(session_,{values[0],values[1],values[2]},{values[3],values[4],values[5]},mask,ray,error)) {
            say(error);return;
        }
        debugRay_=std::move(ray);
        std::cout<<"DEBUG_RAY tick="<<debugRay_->tick<<" hit="<<(debugRay_->hit?1:0)<<" layer="<<(debugRay_->hit?debugRay_->hit->layer:0)<<'\n';
        updatePhysicsDebug();
    }
    void updatePhysicsDebug() {
        if(!physicsDebugTab_->visible)return;
        debugSnapshot_=ed::capturePhysicsDebug(session_);
        const bool running=debugSnapshot_.running;
        debugBackend_->text=!running?"Entwurf: Startformen":debugSnapshot_.backend=="bullet"?"Spiel: Bullet":"Spiel: Lightweight";
        std::string count=std::to_string(debugSnapshot_.colliders.size())+" Körper";
        if(debugSnapshot_.colliderCount>debugSnapshot_.colliders.size())count+="/"+std::to_string(debugSnapshot_.colliderCount);
        if(debugSnapshot_.contactsAvailable) {
            count+=" | "+std::to_string(debugSnapshot_.contacts.size());
            if(debugSnapshot_.contactCount>debugSnapshot_.contacts.size())count+="/"+std::to_string(debugSnapshot_.contactCount);
            count+=" Kontakte";
        }
        else count+=" | keine Messung";
        debugCounts_->text=count;debugCounts_->tooltip="Körper gesamt: "+std::to_string(debugSnapshot_.colliderCount)+
            "; Kontakte gesamt: "+std::to_string(debugSnapshot_.contactCount)+". Begrenzte Diagnosestichprobe, nicht begrenzte Simulation.";
        debugTrace_->enabled=running;
        for(auto* field:debugRayFields_)field->enabled=running;
        for(auto* layer:debugLayers_)layer->enabled=running;
        if(!running||(debugRay_&&debugRay_->tick>debugSnapshot_.tick))debugRay_.reset();
        std::ostringstream distance;
        if(debugRay_&&debugRay_->hit) distance<<std::fixed<<std::setprecision(3)<<math::length(debugRay_->hit->position-debugRay_->start);
        debugRayStatus_->text=!running?"Zum Testen: Spiel starten":!debugRay_?"Strahl frei eingeben":
            debugRay_->hit?"Treffer nach "+distance.str()+" m":"Kein Treffer";
        debugRayTick_->text=debugRay_?"Messung: Tick "+std::to_string(debugRay_->tick):"";
    }
    void renderPhysicsDebug(ui::Batch2D& batch) const {
        if(!lastCamera_)return;
        const auto [pixelWidth,pixelHeight]=viewportPixels();
        auto camera=*lastCamera_;
        const float aspect=float(pixelWidth)/pixelHeight;
        camera.fovY=editor_window::fitVerticalFov(camera.fovY,aspect);
        const gizmo::Projection projection{camera.viewProj(aspect),view_->abs,camera.fovY};
        using namespace editor_debug;
        if(debugColliders_->checked.get()) for(const auto& collider:debugSnapshot_.colliders) {
            wireCollider(collider,[&](math::Vec3 a,math::Vec3 b){
                drawLine(batch,projection,a,b,collider.approximate?approximateColor:colliderColor);
            });
        }
        if(debugForces_->checked.get()) {
            for(const auto& collider:debugSnapshot_.colliders)if(collider.gravityNewtons>0.f)
                drawArrow(batch,projection,collider.center,collider.center+math::Vec3{0,-forceLength(collider.gravityNewtons),0},gravityColor);
            for(const auto& contact:debugSnapshot_.contacts)if(contact.meanNormalForce>0.f)
                drawArrow(batch,projection,contact.position,contact.position+contact.normalOnB*forceLength(contact.meanNormalForce),forceColor);
        }
        if(debugContacts_->checked.get()) for(const auto& contact:debugSnapshot_.contacts) {
            if(const auto position=projection.project(contact.position))if(view_->abs.contains(position->x,position->y))
                batch.fillCircle(position->x,position->y,3.f,contactColor);
            drawArrow(batch,projection,contact.position,contact.position+contact.normalOnB*.35f,contactColor);
        }
        if(debugRay_) {
            if(const auto hit=debugRay_->hit) {
                drawLine(batch,projection,debugRay_->start,hit->position,rayColor,2.5f);
                drawLine(batch,projection,hit->position,debugRay_->end,rayRestColor,1.5f);
                if(const auto position=projection.project(hit->position))if(view_->abs.contains(position->x,position->y))
                    batch.fillCircle(position->x,position->y,4.f,rayColor);
                drawArrow(batch,projection,hit->position,hit->position+hit->normal*.6f,{1,1,1,1});
            } else drawLine(batch,projection,debugRay_->start,debugRay_->end,rayColor,2.5f);
        }
    }
    const Json* selectedPhysicsBody() const {
        const int row = physicsBodies_->selected.get();
        return row>=0 && row<int(physicsBodyRows_.arr.size()) ? &physicsBodyRows_.arr[std::size_t(row)] : nullptr;
    }
    void refreshPhysics() {
        if (!physicsBodies_) return;
        loadingPhysics_=true;
        const auto* previous = selectedPhysicsBody();
        const std::string entity = previous && physicsPlacement_==session_.selection() ? previous->at("entity").str : "";
        physicsPlacement_=session_.selection();
        physicsBodyRows_=Json{}; physicsBodies_->items.clear();
        Json result; std::string error; auto args=objectJson(); args.obj["id"]=stringJson(physicsPlacement_);
        if (!physicsPlacement_.empty() && session_.call("body_inspect",args,result,error))
            physicsBodyRows_=result.at("bodies");
        int selected = physicsBodyRows_.arr.empty() ? -1 : 0;
        for (std::size_t i=0; i<physicsBodyRows_.arr.size(); ++i) {
            const auto& item=physicsBodyRows_.arr[i];
            physicsBodies_->items.push_back(item.at("entity").str + (item.at("stationary").boolean ? " (fest)" : " (beweglich)"));
            if(item.at("entity").str==entity) selected=int(i);
        }
        physicsBodies_->selected=selected;
        physicsSelection_->text=physicsPlacement_.empty() ? "Wähle links ein Objekt" : physicsPlacement_;
        physicsSelection_->tooltip=physicsPlacement_;
        loadingPhysics_=false;
        loadPhysicsFields();
    }
    void loadPhysicsFields() {
        const auto* item=selectedPhysicsBody();
        const bool moving=item && !item->at("stationary").boolean;
        const bool editing=moving && !session_.play().running();
        std::string shapeName="Kiste";
        if(item) for(std::size_t i=0;i<colliderTypes_.size();++i)
            if(item->at("shape").str==colliderTypes_[i]) shapeName=colliderNames_[i];
        physicsShape_->text=item ? shapeName+(moving ? " - beweglich" : " - bleibt fest") : "Kein Physik-Körper vorhanden";
        colliderOpen_->enabled=item!=nullptr;
        materialOpen_->enabled=item!=nullptr;
        const char* keys[]={"mass","bounce","friction"};
        for (int i=0;i<3;++i) {
            physicsFields_[i]->enabled=editing;
            physicsFields_[i]->text=moving ? numberText(item->at("properties").at(keys[i]).number) : "";
        }
        physicsCcd_->enabled=editing; physicsCcd_->checked=moving && item->at("properties").at("ccd").boolean;
        physicsApply_->enabled=editing;
        physicsReset_->enabled=editing && (item->at("overridden").boolean || item->at("materialOverridden").boolean);
        physicsStatus_->text=session_.play().running() ? "Zum Ändern: Spiel stoppen" : !moving ? "Wähle einen beweglichen Körper" :
            item->at("overridden").boolean ? "Eigene Werte (nur dieses Objekt)" : "Werte vom Baustein";
        if(colliderTab_ && colliderTab_->visible) loadColliderFields();
        if(materialTab_ && materialTab_->visible) loadMaterialFields();
    }
    void applyPhysics(bool reset) {
        const auto* item=selectedPhysicsBody();
        if(!item || item->at("stationary").boolean || session_.play().running()) return;
        auto args=objectJson(); args.obj["id"]=stringJson(physicsPlacement_);
        args.obj["entity"]=item->at("entity");
        if(reset) args.obj["properties"]=Json{};
        else {
            // Preserve full underlying precision for untouched fields; the
            // GUI's readable formatting must never silently round other values.
            const auto& original=item->at("properties");
            const char* keys[]={"mass","bounce","friction"};
            std::array<double,3> values{};
            for(int i=0;i<3;++i) {
                const auto parsed=servoNumber(physicsFields_[i]); if(!parsed) return;
                const double previous=original.at(keys[i]).number;
                values[i]=physicsFields_[i]->text.get()==numberText(previous) ? previous : *parsed;
            }
            const fuhgame::project::LevelBodyProperties properties{values[0],values[1],values[2],physicsCcd_->checked.get()};
            if(!properties.valid()) {say("Masse: 0,05 bis 1000 kg. Abprallen und Reibung: 0 bis 1.");return;}
            args.obj["properties"]=fuhgame::project::levelBodyPropertiesJson(properties);
        }
        invoke("body_set_properties",args);
    }
    void buildMaterialTab() {
        auto& pane=tabPanel("KONTAKTMATERIAL");
        materialTab_=&pane;
        button(pane,{0,0,266,27},"Zurück zu Physik",[this]{showTab(5);});
        materialTarget_=&addLabel(pane,{0,35,266,20},"",1.f);
        addLabel(pane,{0,65,266,20},"Vorlage wählen (optional)",1.f);
        auto& combo=pane.add<editor_style::ComboBox>();materialPreset_=&combo;
        combo.rect={0,89,266,29};combo.itemHeight=23;combo.fontScale=1.f;combo.maxVisibleItems=7;
        combo.tooltip="Vorlagen liefern nur Startwerte. Erst Übernehmen ändert den Körper.";
        combo.selected.onChanged().connect([this]{
            if(loadingMaterial_) return;
            const int row=materialPreset_->selected.get();
            if(row>=0 && row<int(materialValues_.size())) setMaterialDraft(materialValues_[std::size_t(row)]);
            const bool custom=row>=5 && row<int(materialIds_.size());
            materialDelete_->enabled=custom && !session_.play().running();
            if(custom) materialName_->text=materialIds_[std::size_t(row)];
        });
        const char* labels[]={"Reibung (0-1)","Abprallen (0-1)"};
        for(int i=0;i<2;++i) {
            addLabel(pane,{0,float(145+i*39),135,20},labels[i],1.f);
            auto& field=pane.add<ui::LineEdit>();field.rect={138,float(139+i*39),128,28};
            field.maxLength=24;field.selectAllOnFocus=true;
            materialFields_[i]=&field;
        }
        materialApply_=&button(pane,{0,225,266,30},"Material übernehmen",[this]{applyMaterial(false);});
        materialReset_=&button(pane,{0,261,266,28},"Material zurücksetzen",[this]{applyMaterial(true);});
        materialStatus_=&addLabel(pane,{0,303,266,20},"",1.f);
        addLabel(pane,{0,334,266,20},"Eigene Vorlage (Level)",1.f);
        auto& name=pane.add<ui::LineEdit>();materialName_=&name;
        name.rect={0,358,266,28};name.maxLength=128;name.selectAllOnFocus=true;
        name.tooltip="Vorlagen-ID, z. B. boden_glatt; frei wählbare Werte.";
        materialSave_=&button(pane,{0,393,266,28},"Vorlage speichern",[this]{saveMaterialPreset(false);});
        materialDelete_=&button(pane,{0,427,266,28},"Vorlage löschen",[this]{saveMaterialPreset(true);});
    }
    void setMaterialDraft(const Json& values) {
        materialOriginal_=values;
        const char* keys[]={"friction","bounce"};
        for(int i=0;i<2;++i) materialFields_[i]->text=values.isObject()?numberText(values.at(keys[i]).number):"";
    }
    void loadMaterialFields() {
        if(!materialPreset_) return;
        const auto* item=selectedPhysicsBody();
        const bool editable=item && !session_.play().running();
        loadingMaterial_=true;
        materialTarget_->text=item?physicsPlacement_+" / "+item->at("entity").str:"Kein Physik-Körper";
        materialTarget_->tooltip=materialTarget_->text.get();
        materialPreset_->items.clear();materialIds_.clear();materialValues_.clear();
        auto add=[&](const std::string& id,const std::string& label,const Json& value){
            materialIds_.push_back(id);materialPreset_->items.push_back(label);materialValues_.push_back(value);
        };
        add("","Aktuelle / freie Werte",item?item->at("material"):Json{});
        const auto& builtins=fuhgame::project::builtinContactMaterials();
        const char* ids[]={"wood","metal","rubber","ice"};
        const char* labels[]={"Holz","Metall","Gummi","Eis"};
        for(int i=0;i<4;++i)
            add(ids[i],labels[i],fuhgame::project::levelContactMaterialJson(builtins.at(ids[i])));
        for(const auto& entry:session_.level().materialPresets)
            add(entry.first,entry.first,fuhgame::project::levelContactMaterialJson(entry.second));
        materialPreset_->selected=0;
        setMaterialDraft(materialValues_.front());
        materialPreset_->enabled=editable;
        for(auto* field:materialFields_) field->enabled=editable;
        materialName_->enabled=editable;materialName_->text=std::string{};
        materialApply_->enabled=editable;
        materialReset_->enabled=editable && item->at("materialOverridden").boolean;
        materialSave_->enabled=editable;materialDelete_->enabled=false;
        materialStatus_->text=session_.play().running()?"Zum Ändern: Spiel stoppen":
            item && item->at("materialOverridden").boolean?"Eigene Kontaktwerte":"Geerbte Kontaktwerte";
        loadingMaterial_=false;
    }
    std::optional<fuhgame::project::LevelContactMaterial> materialDraft() {
        std::array<double,2> values{};
        const char* keys[]={"friction","bounce"};
        for(int i=0;i<2;++i) {
            const auto parsed=servoNumber(materialFields_[i]);if(!parsed) return {};
            const double original=materialOriginal_.at(keys[i]).number;
            values[i]=materialFields_[i]->text.get()==numberText(original)?original:*parsed;
        }
        const fuhgame::project::LevelContactMaterial material{values[0],values[1]};
        if(!material.valid()) {say("Kontaktwerte müssen zwischen 0 und 1 liegen.");return {};}
        return material;
    }
    void applyMaterial(bool reset) {
        const auto* item=selectedPhysicsBody();
        if(!item || session_.play().running()) return;
        auto args=objectJson();args.obj["id"]=stringJson(physicsPlacement_);args.obj["entity"]=item->at("entity");
        if(reset) args.obj["material"]=Json{};
        else {const auto draft=materialDraft();if(!draft) return;args.obj["material"]=fuhgame::project::levelContactMaterialJson(*draft);}
        invoke("body_set_material",args);
    }
    void saveMaterialPreset(bool remove) {
        if(session_.play().running()) return;
        auto args=objectJson();
        const int row=materialPreset_->selected.get();
        if(remove && (row<5 || row>=int(materialIds_.size()))) return;
        args.obj["id"]=stringJson(remove?materialIds_[std::size_t(row)]:materialName_->text.get());
        if(remove) args.obj["material"]=Json{};
        else {const auto draft=materialDraft();if(!draft) return;args.obj["material"]=fuhgame::project::levelContactMaterialJson(*draft);}
        invoke("material_set_preset",args);
    }
    void buildColliderTab() {
        auto& pane=tabPanel("KOLLISIONSFORM");
        colliderTab_=&pane;
        button(pane,{0,0,266,27},"Zurück zu Physik",[this]{showTab(5);});
        colliderTarget_=&addLabel(pane,{0,35,266,19},"",1.f);
        addLabel(pane,{0,65,58,22},"Form",1.f);
        auto& combo=pane.add<editor_style::ComboBox>(); colliderShape_=&combo;
        combo.rect={62,60,204,29};combo.itemHeight=24;combo.fontScale=1.f;combo.maxVisibleItems=4;
        combo.tooltip="Wähle die Form, mit der dieser Körper tatsächlich kollidiert.";
        combo.selected.onChanged().connect([this]{if(!loadingCollider_) updateColliderInputs();});
        addLabel(pane,{0,102,266,20},"Größe in Metern (X / Y / Z)",1.f);
        addLabel(pane,{0,183,266,20},"Versatz in Metern (X / Y / Z)",1.f);
        for(int i=0;i<6;++i) {
            addLabel(pane,{float(i%3*90),float(i<3?126:207),86,18},std::string(1,"XYZ"[i%3]),1.f);
            auto& field=pane.add<ui::LineEdit>();field.rect={float(i%3*90),float(i<3?145:226),86,30};
            field.maxLength=24;field.selectAllOnFocus=true;
            field.tooltip=i<3?"Volle Abmessung vor Skalierung, 0,1 bis 100 m.":"Verschiebt nur die Kollisionsform, nicht den Objekt-Anker (-100 bis 100 m).";
            colliderFields_[i]=&field;
        }
        colliderHint_=&addLabel(pane,{0,268,266,20},"",1.f);
        colliderPreviewLabel_=&addLabel(pane,{0,298,266,19},"Gelber Umriss = Vorschau",1.f);
        colliderApply_=&button(pane,{0,329,266,30},"Form übernehmen",[this]{applyCollider(false);});
        colliderReset_=&button(pane,{0,365,266,28},"Form zurücksetzen",[this]{applyCollider(true);});
        colliderStatus_=&addLabel(pane,{0,408,266,20},"",1.f);
        colliderStatus_->tooltip="Die Änderung gilt nur für den gewählten Körper dieser Instanz.";
    }
    void updateColliderInputs() {
        const auto* item=selectedPhysicsBody();
        int shape=colliderShape_->selected.get();
        bool editable=item && !session_.play().running();
        for(int i=0;i<6;++i)
            colliderFields_[i]->enabled=editable && !(i==2 && shape>0) && !(i==1 && shape==1);
        // Locked axes cannot diverge: the actual values are derived from X.
        colliderHint_->text=shape==1?"X = Durchmesser (alle Achsen)":
            shape==2?"X = Durchmesser, Y = Gesamthöhe":
            shape==3?"X = Durchmesser, Y = Höhe":"X Breite / Y Höhe / Z Tiefe";
        if(shape>0) colliderFields_[2]->text="wie X";
        if(shape==1) colliderFields_[1]->text="wie X";
        // When returning to a shape using these axes, restore a useful free
        // starting value instead of leaving a non-numeric placeholder.
        for(int i=1;i<=2;++i)
            if(colliderFields_[i]->enabled && colliderFields_[i]->text.get()=="wie X")
                colliderFields_[i]->text=colliderFields_[0]->text.get();
    }
    static std::string colliderNumberText(double value) {
        // Float prefab dimensions such as 0.8 must not appear as 0.800000012.
        // Draft parsing retains the exact stored value if this text is untouched.
        std::ostringstream stream;stream<<std::setprecision(7)<<value;return stream.str();
    }
    void loadColliderFields() {
        if(!colliderShape_) return;
        const auto* item=selectedPhysicsBody();
        const bool editable=item && !session_.play().running();
        loadingCollider_=true;
        colliderTarget_->text=item?physicsPlacement_+" / "+item->at("entity").str:"Kein Physik-Körper";
        colliderTarget_->tooltip=colliderTarget_->text.get();
        colliderShape_->items.clear();
        const bool stationary=item && item->at("stationary").boolean;
        const int count=stationary?1:4;
        int shape=0;
        for(int i=0;i<count;++i) {
            colliderShape_->items.push_back(colliderNames_[i]);
            if(item && item->at("shape").str==colliderTypes_[i]) shape=i;
        }
        colliderShape_->selected=shape;colliderShape_->enabled=editable && !stationary;
        for(int i=0;i<6;++i)
            colliderFields_[i]->text=item?colliderNumberText(item->at("collider").at(i<3?"size":"offset")[i%3].number):"";
        colliderApply_->enabled=editable;
        colliderReset_->enabled=editable && item->at("colliderOverridden").boolean;
        colliderPreviewLabel_->text=session_.play().running()?"Spiel läuft: echte Körper":"Gelber Umriss = Vorschau";
        colliderStatus_->text=session_.play().running()?"Zum Ändern: Spiel stoppen":
            stationary?"Fester Körper: Kiste":item && item->at("colliderOverridden").boolean?"Eigene Form (nur dieses Objekt)":"Form vom Baustein";
        loadingCollider_=false;updateColliderInputs();
    }
    std::optional<fuhgame::project::LevelCollider> colliderDraft() const {
        const auto* item=selectedPhysicsBody();
        const int shape=colliderShape_->selected.get();
        if(!item || shape<0 || shape>=4 || session_.play().running()) return {};
        fuhgame::project::LevelCollider draft;
        draft.shape=colliderTypes_[shape];
        // Silently validate intermediate typed fragments; they are not edits
        // and must not emit errors every render frame. Apply reports an error.
        for(int i=0;i<6;++i) {
            if(i==2 && shape>0) {draft.size[2]=draft.size[0];continue;}
            if(i==1 && shape==1) {draft.size[1]=draft.size[0];continue;}
            auto text=colliderFields_[i]->text.get();std::replace(text.begin(),text.end(),',','.');
            const double original=item->at("collider").at(i<3?"size":"offset")[i%3].number;
            try {
                std::size_t end=0;
                const double value=std::stod(text,&end);
                if(end!=text.size() || !std::isfinite(value)) return {};
                (i<3?draft.size:draft.offset)[i%3]=text==colliderNumberText(original)?original:value;
            } catch(const std::exception&) {return {};}
        }
        if(!draft.valid()) return {};
        return draft;
    }
    void applyCollider(bool reset) {
        const auto* item=selectedPhysicsBody();
        if(!item || session_.play().running()) return;
        auto args=objectJson();args.obj["id"]=stringJson(physicsPlacement_);args.obj["entity"]=item->at("entity");
        if(reset) args.obj["collider"]=Json{};
        else {
            const auto draft=colliderDraft();
            if(!draft) {say("Maße 0,1 bis 100 m, Versatz -100 bis 100 m; Kapsel: Höhe mindestens Durchmesser.");return;}
            args.obj["collider"]=fuhgame::project::levelColliderJson(*draft);
        }
        invoke("body_set_collider",args);
    }
    void buildBreakTab() {
        auto& pane=tabPanel("BRECHBARE VERBINDUNGEN");
        breakTab_=&pane;
        button(pane,{0,0,266,28},"Zurück zu Verbindungen",[this]{
            breakTab_->visible=false; jointTab_->visible=true; refreshJoints();
        });
        addLabel(pane,{0,40,266,20},"1. Verbindung wählen",1.f);
        breakList_=&pane.add<ui::ListBox>();
        breakList_->rect={0,65,266,104}; breakList_->fontScale=1.f; breakList_->itemHeight=24;
        addLabel(pane,{0,182,266,18},"2. Grenze (0 = aus)",1.f);
        const char* labels[]={"Kraft (N)","Moment (Nm)"};
        const char* tips[]={"Resultierende Solver-Kraft in N, 0.01 bis 100000000 oder 0 für aus.",
            "Größtes Reaktionsmoment um einen Körpermittelpunkt in Nm, 0.01 bis 100000000 oder 0 für aus."};
        for (int i=0;i<2;++i) {
            addLabel(pane,{0,float(212+i*36),104,20},labels[i],1.f);
            auto& field=pane.add<ui::LineEdit>(); field.rect={108,float(206+i*36),158,28};
            field.text=std::string("0"); field.selectAllOnFocus=true; field.maxLength=20; field.tooltip=tips[i];
            breakFields_[i]=&field;
        }
        breakApply_=&button(pane,{0,286,266,28},"Grenzen setzen",[this] {
            const auto* joint=selectedBreakJoint();
            if (!joint || session_.play().running()) return;
            const auto force=servoNumber(breakFields_[0]), torque=servoNumber(breakFields_[1]);
            if (!force || !torque) return;
            std::optional<fuhgame::project::LevelBreakLimits> limits;
            if (*force!=0. || *torque!=0.) {
                limits.emplace();
                if (*force!=0.) limits->forceNewtons=*force;
                if (*torque!=0.) limits->torqueNewtonMeters=*torque;
                if (!limits->valid()) { say("0 = aus, sonst 0,01 bis 100000000."); return; }
            }
            auto args=objectJson(); args.obj["id"]=stringJson(joint->id);
            args.obj["breakLimits"]=fuhgame::project::levelBreakLimitsJson(limits);
            invoke("joint_set_break",args);
        });
        addLabel(pane,{0,328,266,19},"3. Zustand im Spiel",1.f);
        breakStatus_=&addLabel(pane,{0,351,266,20},"",1.f);
        breakForce_=&addLabel(pane,{0,378,266,18},"",1.f);
        breakTorque_=&addLabel(pane,{0,401,266,18},"",1.f);
        addLabel(pane,{0,437,266,18},"Bruch wirkt nur im Spiel.",1.f);
        breakList_->selected.onChanged().connect([this]{loadBreakFields();});
    }
    const fuhgame::project::LevelJoint* selectedBreakJoint() const {
        const int row=breakList_->selected.get();
        if (row<0 || row>=int(breakIds_.size())) return nullptr;
        const auto& joints=session_.level().joints;
        const auto found=std::find_if(joints.begin(),joints.end(),[&](const auto& joint){return joint.id==breakIds_[std::size_t(row)];});
        return found==joints.end() ? nullptr : &*found;
    }
    const fuhgame::runtime::PlayObjects::Connection* selectedBreakConnection() const {
        const auto* joint=selectedBreakJoint();
        const auto* objects=session_.play().objects();
        if (!joint || !objects) return nullptr;
        for (const auto& connection:objects->connections()) if (connection.spec.id==joint->id) return &connection;
        return nullptr;
    }
    void refreshBreaks() {
        if (!breakList_) return;
        const int oldRow=breakList_->selected.get();
        const std::string oldId=oldRow>=0 && oldRow<int(breakIds_.size()) ? breakIds_[std::size_t(oldRow)] : "";
        breakIds_.clear(); breakList_->items.clear();
        for (const auto& joint:session_.level().joints) {
            breakIds_.push_back(joint.id);
            breakList_->items.push_back(joint.id+" ("+joint.kind+")");
        }
        const auto found=std::find(breakIds_.begin(),breakIds_.end(),oldId);
        breakList_->selected=breakIds_.empty() ? -1 : found==breakIds_.end() ? 0 : int(found-breakIds_.begin());
        loadBreakFields();
    }
    void loadBreakFields() {
        const auto* joint=selectedBreakJoint();
        const auto* connection=selectedBreakConnection();
        const auto limits=connection ? connection->spec.breakLimits : joint ? joint->breakLimits : std::nullopt;
        breakFields_[0]->text=numberText(limits && limits->forceNewtons ? *limits->forceNewtons : 0.);
        breakFields_[1]->text=numberText(limits && limits->torqueNewtonMeters ? *limits->torqueNewtonMeters : 0.);
        const bool editing=joint && !session_.play().running();
        for (auto* field:breakFields_) field->enabled=editing;
        breakApply_->enabled=editing;
        updateBreakStatus();
    }
    void updateBreakStatus() {
        if (!breakTab_ || !breakTab_->visible || !breakStatus_) return;
        const auto* joint=selectedBreakJoint();
        const auto* connection=selectedBreakConnection();
        std::optional<fuhgame::physics::JointLoad> load;
        if (connection) {
            const auto state=session_.play().objects()->bodies().jointState(connection->handle);
            load=connection->broken ? std::optional<fuhgame::physics::JointLoad>(connection->broken->load)
                : state ? state->load : std::nullopt;
            breakStatus_->text=connection->broken ? "Gebrochen" : state ? "Aktiv" : "Inaktiv";
        } else breakStatus_->text=!joint ? "Keine Verbindung" : joint->breakLimits ? "Grenzen eingestellt" : "Unzerbrechlich";
        breakForce_->text=load ? "Kraft: "+numberText(load->forceNewtons)+" N" : "Kraft: -";
        breakTorque_->text=load ? "Moment: "+numberText(load->torqueNewtonMeters)+" Nm" : "Moment: -";
        breakStatus_->color=connection && connection->broken ? math::Vec4{1.f,.42f,.28f,1.f} : editor_style::mutedText;
    }

    void buildServoTab() {
        auto& pane=tabPanel("ZIELE UND AUSLÖSER");
        servoTab_=&pane;
        button(pane,{0,0,266,28},"Zurück zu Spiel",[this]{ showTab(4); });
        auto combo=[&](float y,const char* caption) {
            addLabel(pane,{0,y+3,78,20},caption,1.f);
            auto& box=pane.add<editor_style::ComboBox>(); box.rect={78,y,188,28};
            box.fontScale=1.f; box.itemHeight=22; return &box;
        };
        auto field=[&](std::size_t index,float y,const char* caption) {
            auto& label=addLabel(pane,{0,y+3,130,20},caption,1.f);
            auto& input=pane.add<ui::LineEdit>(); input.rect={130,y,136,28};
            input.selectAllOnFocus=true; input.maxLength=18; input.text=std::string("0");
            servoFields_[index]=&input;
            return &label;
        };
        servoJoint_=combo(34,"Gelenk");
        servoTargetLabel_=field(0,68,"Ziel");
        button(pane,{0,100,130,25},"Start (0)",[this]{servoFields_[0]->text=std::string("0");});
        button(pane,{136,100,130,25},"Ende (+)",[this]{
            if (const auto* joint=selectedServoJoint()) {
                const double target=joint->kind=="slider" ? (joint->travelMeters ? (*joint->travelMeters)[1] : 1.) :
                    (joint->limitDegrees ? *joint->limitDegrees : 90.);
                servoFields_[0]->text=numberText(target);
            }
        });
        servoSpeedLabel_=field(1,130,"Tempo");
        servoEffortLabel_=field(2,164,"Kraft");
        servoApply_=&button(pane,{0,198,130,28},"Ziel setzen",[this]{
            if (const auto servo=readServoFields()) submitServo(servo);
        });
        servoOff_=&button(pane,{136,198,130,28},"Automatik aus",[this]{ submitServo(std::nullopt); });
        servoStatusLabel_=&addLabel(pane,{0,232,266,19},"Wenn ein Auslöser reagiert:",1.f);
        servoTrigger_=combo(254,"Zone");
        servoPhase_=combo(288,"Wann");
        servoPhase_->items={"Beim Betreten","Beim Verlassen"}; servoPhase_->selected=0;
        servoRuleLabel_=field(3,322,"Neues Ziel");
        servoAdd_=&button(pane,{0,356,266,28},"Regel hinzufügen",[this]{
            auto servo=readServoFields();
            const int index=servoTrigger_->selected.get();
            if (!servo || index<0 || index>=int(servoTriggers_.size())) return;
            const auto target=servoNumber(servoFields_[3]); if (!target) return;
            const auto& trigger=servoTriggers_[std::size_t(index)];
            const std::string phase=servoPhase_->selected.get()==0 ? "enter" : "exit";
            auto rule=std::find_if(servo->actions.begin(),servo->actions.end(),[&](const auto& entry){return entry.trigger==trigger && entry.phase==phase;});
            if (rule==servo->actions.end()) servo->actions.push_back({trigger,phase,*target});
            else rule->target=*target;
            submitServo(servo);
        });
        servoRuleList_=&pane.add<ui::ListBox>(); servoRuleList_->rect={0,390,266,44}; servoRuleList_->fontScale=1.f; servoRuleList_->itemHeight=22;
        servoDelete_=&button(pane,{0,438,266,28},"Regel löschen",[this]{
            auto servo=readServoFields(); const int row=servoRuleList_->selected.get();
            if (!servo || row<0 || row>=int(servo->actions.size())) return;
            servo->actions.erase(servo->actions.begin()+row); submitServo(servo);
        });
        servoJoint_->selected.onChanged().connect([this]{loadServoFields();});
        servoRuleList_->selected.onChanged().connect([this]{
            servoDelete_->enabled=servoRuleList_->selected.get()>=0 && servoRuleList_->selected.get()<int(servoRuleList_->items.size());
        });
    }

    /// The form works with stable IDs and never stores a pointer across a
    /// document edit. Arbitrary numeric values are accepted by the same
    /// validated command contract as MCP.
    const fuhgame::project::LevelJoint* selectedServoJoint() const {
        const int row=servoJoint_->selected.get();
        if (row<0 || row>=int(servoJointIds_.size())) return nullptr;
        const auto& joints=session_.level().joints;
        const auto found=std::find_if(joints.begin(),joints.end(),[&](const auto& joint){return joint.id==servoJointIds_[std::size_t(row)];});
        return found==joints.end() ? nullptr : &*found;
    }
    std::optional<fuhgame::project::LevelServo> selectedServo() const {
        const auto* joint=selectedServoJoint();
        if (!joint) return {};
        if (const auto* objects=session_.play().objects())
            for (const auto& connection : objects->connections())
                if (connection.spec.id==joint->id) return connection.servo;
        return joint->servo;
    }
    void refreshServos() {
        if (!servoJoint_) return;
        const auto* old=selectedServoJoint();
        const std::string oldId=old ? old->id : "";
        servoJointIds_.clear(); servoJoint_->items.clear();
        for (const auto& joint : session_.level().joints) if (joint.kind=="slider" || joint.kind=="hinge") {
            servoJointIds_.push_back(joint.id); servoJoint_->items.push_back(joint.id+(joint.kind=="slider" ? " (Schieber)" : " (Scharnier)"));
        }
        const auto found=std::find(servoJointIds_.begin(),servoJointIds_.end(),oldId);
        servoJoint_->selected=servoJointIds_.empty() ? -1 : found==servoJointIds_.end() ? 0 : int(found-servoJointIds_.begin());
        servoTriggers_.clear();
        for (const auto& object : session_.gameObjects()) if (object.trigger &&
            std::any_of(session_.level().authored.begin(),session_.level().authored.end(),[&](const auto& placement){return placement.id==object.placement;}) &&
            std::none_of(servoTriggers_.begin(),servoTriggers_.end(),[&](const auto& id){return id==object.placement;}))
            servoTriggers_.push_back(object.placement);
        servoTrigger_->items=servoTriggers_;
        servoTrigger_->selected=servoTriggers_.empty() ? -1 : std::clamp(servoTrigger_->selected.get(),0,int(servoTriggers_.size())-1);
        loadServoFields();
    }
    void loadServoFields() {
        const auto* joint=selectedServoJoint();
        const bool linear=joint && joint->kind=="slider";
        const auto servo=selectedServo();
        servoTargetLabel_->text=linear ? "Ziel (m)" : "Ziel (Grad)";
        servoRuleLabel_->text=linear ? "Neues Ziel (m)" : "Neues Ziel (Grad)";
        servoSpeedLabel_->text=linear ? "Tempo (m/s)" : "Tempo (Grad/s)";
        servoEffortLabel_->text=linear ? "Kraft (N)" : "Drehkraft (Nm)";
        servoFields_[0]->text=numberText(servo ? servo->target : 0.);
        servoFields_[1]->text=numberText(servo ? servo->maxSpeed : linear ? 1. : 90.);
        servoFields_[2]->text=numberText(servo ? servo->maxEffort : 100.);
        servoFields_[3]->text=std::string("0");
        for (auto* field : servoFields_) field->enabled=joint!=nullptr;
        servoApply_->enabled=joint!=nullptr;
        servoOff_->enabled=servo.has_value();
        servoAdd_->enabled=joint && !servoTriggers_.empty();
        servoRuleList_->items.clear();
        if (servo) for (const auto& rule : servo->actions)
            servoRuleList_->items.push_back(rule.trigger+(rule.phase=="enter" ? " rein: " : " raus: ")+numberText(rule.target));
        servoRuleList_->selected=servoRuleList_->items.empty() ? -1 : std::clamp(servoRuleList_->selected.get(),0,int(servoRuleList_->items.size())-1);
        servoDelete_->enabled=servoRuleList_->selected.get()>=0;
        updateServoStatus();
    }
    void updateServoStatus() {
        if (!servoTab_ || !servoTab_->visible || !servoStatusLabel_) return;
        // A live trigger can change the goal between UI commands. Display
        // its true value separately without overwriting an in-progress edit.
        if (!session_.play().running()) {
            servoStatusLabel_->text="Wenn ein Auslöser reagiert:";
            return;
        }
        const auto* joint=selectedServoJoint();
        const auto servo=selectedServo();
        servoStatusLabel_->text=joint && servo ? "Laufziel: "+numberText(servo->target)+(joint->kind=="slider" ? " m" : " Grad")+" | Regeln" : "Automatik aus | Regeln";
    }
    std::optional<double> servoNumber(ui::LineEdit* field) {
        try {
            auto value=field->text.get(); std::replace(value.begin(),value.end(),',','.');
            std::size_t end=0; const double number=std::stod(value,&end);
            if (end==value.size() && std::isfinite(number)) return number;
        } catch (const std::exception&) {}
        say("Bitte gib eine gültige Zahl ein."); return {};
    }
    std::optional<fuhgame::project::LevelServo> readServoFields() {
        if (!selectedServoJoint()) return {};
        const auto target=servoNumber(servoFields_[0]), speed=servoNumber(servoFields_[1]), effort=servoNumber(servoFields_[2]);
        if (!target || !speed || !effort) return {};
        auto servo=selectedServo().value_or(fuhgame::project::LevelServo{});
        servo.target=*target; servo.maxSpeed=*speed; servo.maxEffort=*effort;
        return servo;
    }
    void submitServo(const std::optional<fuhgame::project::LevelServo>& servo) {
        if (const auto* joint=selectedServoJoint()) {
            auto args=objectJson(); args.obj["id"]=stringJson(joint->id);
            args.obj["servo"]=fuhgame::project::levelServoJson(servo);
            invoke(session_.play().running() ? "game_joint_servo" : "joint_set_servo",args);
        }
    }

    /// Keep endpoint choices by stable ID across edits and undo, never by
    /// transient body indices. Exclude generated/multi-body/trigger placements.
    void refreshJoints() {
        const auto previous = [&](ui::ComboBox* box) -> std::string {
            const auto index = box->selected.get();
            return index >= 0 && index < int(jointBodyIds_.size()) ? jointBodyIds_[std::size_t(index)] : std::string{};
        };
        const auto oldA = previous(jointA_), oldB = previous(jointB_);
        const int oldRow = jointList_->selected.get();
        jointBodyIds_.clear();
        jointStationary_.clear();
        std::vector<std::string> labels;
        for (const auto& placement : session_.level().authored) {
            const auto count = std::count_if(session_.gameObjects().begin(), session_.gameObjects().end(), [&](const auto& object) {
                return object.placement == placement.id && object.body.has_value();
            });
            if (count == 1) {
                const auto body = std::find_if(session_.gameObjects().begin(), session_.gameObjects().end(), [&](const auto& object) {
                    return object.placement == placement.id && object.body.has_value();
                });
                jointBodyIds_.push_back(placement.id);
                jointStationary_.push_back(body->body->stationary);
                labels.push_back(placement.id + (body->body->stationary ? " (fest)" : ""));
            }
        }
        jointA_->items = jointB_->items = labels;
        const auto choose = [&](const std::string& id, int fallback) {
            const auto found = std::find(jointBodyIds_.begin(), jointBodyIds_.end(), id);
            return found == jointBodyIds_.end() ? (fallback < int(jointBodyIds_.size()) ? fallback : -1)
                                              : int(found - jointBodyIds_.begin());
        };
        jointA_->selected = choose(oldA,0); jointB_->selected = choose(oldB,1);
        jointList_->items.clear();
        for (const auto& joint : session_.level().joints)
            jointList_->items.push_back((joint.kind == "fixed" ? "Fest: " : joint.kind == "ball" ? "Kugel: " : joint.kind == "spring" ? "Feder: " : joint.servo ? "Ziel: " : joint.kind == "slider" ? (joint.sliderMotor ? "Schubmotor: " : "Schieber: ") : joint.motor ? "Motor: " : "Scharnier: ") + joint.a + " + " + joint.b);
        jointList_->selected = jointList_->items.empty() ? -1 : std::clamp(oldRow, 0, int(jointList_->items.size())-1);
        loadJointMotorPreset();
        updateJointControls();
    }

    /// Presets are deliberately limited to intuitive choices. Keep arbitrary
    /// authored/AI values intact instead of rounding or overwriting them.
    static constexpr std::array<double,6> motorSpeeds_{0,45,-45,180,-180,0};
    std::optional<fuhgame::project::LevelMotor> motorPreset() const {
        const int row = jointMotor_->selected.get();
        if (row <= 0 || row >= int(motorSpeeds_.size())) return std::nullopt;
        return fuhgame::project::LevelMotor{motorSpeeds_[std::size_t(row)],100};
    }

    static constexpr std::array<double,6> sliderSpeeds_{0,.5,-.5,2,-2,0};
    std::optional<fuhgame::project::LevelSliderMotor> sliderMotorPreset() const {
        const int row = jointMotor_->selected.get();
        if (row <= 0 || row >= int(sliderSpeeds_.size())) return std::nullopt;
        return fuhgame::project::LevelSliderMotor{sliderSpeeds_[std::size_t(row)],100};
    }

    void loadJointMotorPreset() {
        const int row = jointList_->selected.get();
        if (row < 0 || row >= int(session_.level().joints.size())) return;
        const auto& joint = session_.level().joints[std::size_t(row)];
        if (joint.spring) {
            jointKind_->selected = 9;
            jointAxis_->selected = joint.axis == "x" ? 0 : joint.axis == "y" ? 1 : 2;
            jointSpringFields_[0]->text = numberText(joint.spring->stiffnessNewtonsPerMeter);
            jointSpringFields_[1]->text = numberText(joint.spring->dampingNewtonSecondsPerMeter);
            jointSpringFields_[2]->text = numberText(joint.spring->equilibriumMeters);
        }
        auto motor = joint.motor;
        auto sliderMotor = joint.sliderMotor;
        // A running game owns its own motor state; never write it into the level.
        if (const auto* objects = session_.play().objects()) {
            // In play mode these fields are read-only: show the selected
            // connection rather than stale defaults for a new connection.
            const auto bodyRow = [&](const std::string& id) {
                const auto found = std::find(jointBodyIds_.begin(),jointBodyIds_.end(),id);
                return found == jointBodyIds_.end() ? -1 : int(found-jointBodyIds_.begin());
            };
            jointA_->selected = bodyRow(joint.a);
            jointB_->selected = bodyRow(joint.b);
            int kind = joint.kind == "ball" ? 8 : joint.kind == "spring" ? 9 : 0;
            if (joint.kind == "hinge") kind = !joint.limitDegrees ? 2 : *joint.limitDegrees == 90. ? 1 : 7;
            if (joint.kind == "slider") {
                kind = 5;
                if (joint.travelMeters) {
                    const auto travel = *joint.travelMeters;
                    kind = travel[0] == -1. && travel[1] == 1. ? 3 :
                           travel[0] == -3. && travel[1] == 3. ? 4 : 6;
                }
            }
            jointKind_->selected = kind;
            jointAxis_->selected = joint.axis == "x" ? 0 : joint.axis == "y" ? 1 : 2;
            jointPivot_->selected = joint.pivotOffset ? 3 : 0;
            for (std::size_t i = 0; i < jointOffsets_.size(); ++i)
                jointOffsets_[i]->text = numberText(joint.pivotOffset ? (*joint.pivotOffset)[i] : 0.);
            for (const auto& connection : objects->connections()) if (connection.spec.id == joint.id) {
                if (const auto state = objects->bodies().jointState(connection.handle)) {
                    motor.reset();
                    sliderMotor.reset();
                    if (state->sliderMotor) sliderMotor = fuhgame::project::LevelSliderMotor{
                        state->sliderMotor->metersPerSecond, state->sliderMotor->maxForce};
                    if (state->motor) motor = fuhgame::project::LevelMotor{
                        state->motor->radiansPerSecond * 180.0 / fuhgl::math::kPi, state->motor->maxTorque};
                }
                break;
            }
        }
        int preset = motor ? 6 : 0;
        if (motor && std::abs(motor->maxTorque - 100) < 0.01) {
            for (std::size_t i = 1; i < motorSpeeds_.size(); ++i)
                if (std::abs(motor->speedDegreesPerSecond - motorSpeeds_[i]) < 0.01) preset = int(i);
        }
        if (joint.kind == "slider") {
            preset = sliderMotor ? 6 : 0;
            if (sliderMotor && std::abs(sliderMotor->maxForce - 100) < 0.01)
                for (std::size_t i = 1; i < sliderSpeeds_.size(); ++i)
                    if (std::abs(sliderMotor->speedMetersPerSecond - sliderSpeeds_[i]) < 0.01) preset = int(i);
        }
        jointMotor_->selected = preset;
    }

    void updateJointControls() {
        if (!jointCreate_) return;
        const bool editing = !session_.play().running();
        const int a = jointA_->selected.get(), b = jointB_->selected.get();
        const bool two = a >= 0 && b >= 0 && a != b && a < int(jointBodyIds_.size()) && b < int(jointBodyIds_.size());
        const bool bothFixed = two && jointStationary_[std::size_t(a)] && jointStationary_[std::size_t(b)];
        bool duplicate = false;
        if (two) for (const auto& joint : session_.level().joints) {
            const auto& first = jointBodyIds_[std::size_t(a)];
            const auto& second = jointBodyIds_[std::size_t(b)];
            duplicate |= (joint.a == first && joint.b == second) || (joint.a == second && joint.b == first);
        }
        jointA_->enabled = jointB_->enabled = editing && !jointBodyIds_.empty();
        jointKind_->enabled = editing;
        const int kind = jointKind_->selected.get();
        const bool driveKind = kind >= 1 && kind <= 7;
        jointAxis_->enabled = editing && (driveKind || kind == 9);
        jointPivot_->enabled = editing;
        for (auto* field : jointOffsets_) field->enabled = editing && jointPivot_->selected.get() == 3;
        const int row = jointList_->selected.get();
        const bool selectedDriven = row >= 0 && row < int(session_.level().joints.size()) &&
            (session_.level().joints[std::size_t(row)].kind == "hinge" ||
             session_.level().joints[std::size_t(row)].kind == "slider");
        const bool validPreset = jointMotor_->selected.get() >= 0 && jointMotor_->selected.get() < int(motorSpeeds_.size());
        const bool springMode = kind == 9;
        const bool selectedSpring = row >= 0 && row < int(session_.level().joints.size()) && session_.level().joints[std::size_t(row)].kind == "spring";
        jointMotorLabel_->visible = jointMotor_->visible = !springMode;
        for (auto* label : jointSpringLabels_) label->visible = springMode;
        for (auto* field : jointSpringFields_) { field->visible = springMode; field->enabled = editing && springMode; }
        jointMotor_->enabled = !springMode && (selectedDriven || (editing && driveKind));
        jointSetMotor_->text = springMode ? "Feder ändern" : "Motor ändern";
        jointSetMotor_->enabled = springMode ? editing && selectedSpring : selectedDriven && validPreset;
        jointCreate_->enabled = editing && (kind == 0 || kind == 8 || kind == 9 || (kind >= 1 && kind <= 5 && validPreset)) && two && !bothFixed && !duplicate && session_.level().joints.size() < fuhgame::project::maxLevelJoints;
        jointRemove_->enabled = editing && jointList_->selected.get() >= 0 && jointList_->selected.get() < int(jointList_->items.size());
        jointGeometryOpen_->enabled=row>=0 && row<int(session_.level().joints.size());
        jointCreate_->tooltip = !editing ? (selectedDriven ? "Motor ändern wirkt nur im Spiel." : "Zum Ändern: Spiel stoppen") : jointBodyIds_.size() < 2 ? "Stelle zuerst zwei Bausteine hin."
            : bothFixed ? "Einer muss sich bewegen können." : duplicate ? "Diese beiden sind schon verbunden." : "Farbe zeigt Verbindungsart";
    }

    std::optional<fuhgame::project::LevelSpring> readSpringFields() {
        const auto stiffness = servoNumber(jointSpringFields_[0]);
        const auto damping = servoNumber(jointSpringFields_[1]);
        const auto equilibrium = servoNumber(jointSpringFields_[2]);
        if (!stiffness || !damping || !equilibrium) return {};
        const fuhgame::project::LevelSpring spring{*stiffness,*damping,*equilibrium};
        if (!spring.valid()) { say("k/c: 0 bis 100000 (einer positiv), Ruhelage: +/-1000 m."); return {}; }
        return spring;
    }

    void createJoint() {
        if (!jointCreate_->enabled) return;
        const auto a = jointA_->selected.get(), b = jointB_->selected.get();
        std::string id;
        for (std::size_t n = 1; n <= fuhgame::project::maxLevelJoints; ++n) {
            id = "connection-" + std::to_string(n);
            if (std::none_of(session_.level().joints.begin(), session_.level().joints.end(),
                    [&](const auto& joint){ return joint.id == id; })) break;
        }
        auto args = objectJson();
        args.obj["id"] = stringJson(id);
        args.obj["a"] = stringJson(jointBodyIds_[std::size_t(a)]);
        args.obj["b"] = stringJson(jointBodyIds_[std::size_t(b)]);
        const int kind = jointKind_->selected.get();
        args.obj["kind"] = stringJson(kind == 0 ? "fixed" : kind == 8 ? "ball" : kind == 9 ? "spring" : kind >= 3 ? "slider" : "hinge");
        if (kind == 9) {
            const auto spring = readSpringFields();
            if (!spring) return;
            args.obj["spring"] = fuhgame::project::levelSpringJson(*spring);
            const char* axes[] = {"x","y","z"};
            args.obj["axis"] = stringJson(axes[std::clamp(jointAxis_->selected.get(),0,2)]);
        }
        if (kind >= 1 && kind <= 5) {
            if (kind >= 3) {
                if (const auto motor = sliderMotorPreset()) args.obj["sliderMotor"] = fuhgame::project::levelSliderMotorJson(motor);
                if (kind == 3 || kind == 4) {
                    const double range = kind == 3 ? 1. : 3.;
                    Json travel; travel.type = Json::Type::Array;
                    for (const double endpoint : {-range,range}) {
                        Json value; value.type = Json::Type::Number; value.number = endpoint; travel.arr.push_back(value);
                    }
                    args.obj["travelMeters"] = std::move(travel);
                }
            } else if (const auto motor = motorPreset()) args.obj["motor"] = fuhgame::project::levelMotorJson(motor);
            const char* axes[] = {"x","y","z"};
            args.obj["axis"] = stringJson(axes[std::clamp(jointAxis_->selected.get(),0,2)]);
            if (kind == 1) {
                Json limit; limit.type = Json::Type::Number; limit.number = 90;
                args.obj["limitDegrees"] = limit;
            }
        }
        const int pivot = jointPivot_->selected.get();
        if (pivot != 0) {
            std::array<double,3> offset{};
            if (pivot == 3) {
                for (std::size_t i = 0; i < offset.size(); ++i) {
                    try {
                        auto text = jointOffsets_[i]->text.get();
                        std::replace(text.begin(), text.end(), ',', '.');
                        std::size_t end = 0;
                        offset[i] = std::stod(text, &end);
                        if (end != text.size() || !std::isfinite(offset[i]) || std::abs(offset[i]) > 1000000.0)
                            throw std::invalid_argument("offset");
                    } catch (const std::exception&) { say("Gib bei X, Y und Z eine Zahl ein."); return; }
                }
            } else {
                // Presets use the exact same rest centres as the game runtime.
                math::Vec3 first{}, second{};
                for (const auto& object : session_.gameObjects()) if (object.body) {
                    if (object.placement == jointBodyIds_[std::size_t(a)]) first = fuhgame::runtime::PlayObjects::bodyCenter(object);
                    if (object.placement == jointBodyIds_[std::size_t(b)]) second = fuhgame::runtime::PlayObjects::bodyCenter(object);
                }
                const auto value = (pivot == 1 ? first-second : second-first)*.5f;
                offset = {value.x,value.y,value.z};
            }
            Json vector; vector.type = Json::Type::Array;
            for (double coordinate : offset) { Json value; value.type = Json::Type::Number; value.number = coordinate; vector.arr.push_back(value); }
            args.obj["pivotOffset"] = std::move(vector);
        }
        invoke("joint_create",args);
    }

    void placeGame(int item, math::Vec3 at) {
        if (item < 0 || item >= 8) return;
        const std::string kind = gameKinds_[item];
        auto args = objectJson();
        Json number; number.type = Json::Type::Number;
        auto round = [](double v) { return std::round(v*100.0)/100.0; };
        if (item >= 5) { // NPC: behaviour only; tune speed and sight with npc_create on the console
            args.obj["behavior"] = stringJson(kind);
            Json translation; translation.type = Json::Type::Array;
            for (float v : {at.x, at.y, at.z}) { number.number = round(double(v)); translation.arr.push_back(number); }
            args.obj["translation"] = std::move(translation);
            gamePlacedName_ = gameList_->items[std::size_t(item)].substr(0, gameList_->items[std::size_t(item)].find(" ("));
            invoke("npc_create", args);
            gamePlacedName_.clear();
            return;
        }
        const double size = round(gameSize_->value.get());
        Json sizes; sizes.type = Json::Type::Array;
        if (kind == "trigger") {
            for (double v : {std::max(1.0, size*2.0), 2.0, std::max(1.0, size*2.0)}) { number.number = v; sizes.arr.push_back(number); }
            args.obj["size"] = sizes;
            const auto message = gameMessage_->text.get();
            if (!message.empty()) args.obj["message"] = stringJson(message);
            Json once; once.type = Json::Type::Bool; once.boolean = gameOnce_->checked.get();
            args.obj["once"] = once;
            const char* who[3] = {"player", "things", "any"};
            args.obj["who"] = stringJson(who[std::clamp(gameWho_->selected.get(), 0, 2)]);
        } else {
            args.obj["shape"] = stringJson(kind == "ball" ? "ball" : "box");
            for (int i = 0; i < 3; ++i) { number.number = size; sizes.arr.push_back(number); }
            args.obj["size"] = sizes;
            number.number = round(gameBounce_->value.get()); args.obj["bounce"] = number;
            Json continuous; continuous.type = Json::Type::Bool; continuous.boolean = gameContinuous_->checked.get();
            args.obj["ccd"] = continuous;
            number.number = kind == "heavy" ? 20.0 : kind == "ball" ? 0.5 : 2.0; args.obj["mass"] = number;
            if (kind == "anchor") { Json fixed; fixed.type = Json::Type::Bool; fixed.boolean = true; args.obj["stationary"] = fixed; }
            at.y += float(round(gameDrop_->value.get()));
        }
        Json translation; translation.type = Json::Type::Array;
        for (float v : {at.x, at.y, at.z}) { number.number = round(double(v)); translation.arr.push_back(number); }
        args.obj["translation"] = std::move(translation);
        gamePlacedName_ = gameList_->items[std::size_t(item)].substr(0, gameList_->items[std::size_t(item)].find(" ("));
        invoke(kind == "trigger" ? "trigger_create" : "body_create", args);
        gamePlacedName_.clear();
    }
    std::string gamePlacedName_;
    ui::Panel* gameTab_ = nullptr;
    ui::Panel* logicTab_ = nullptr;
    ui::ListBox* logicRules_ = nullptr;
    ui::TextArea *logicRuleText_ = nullptr, *logicValues_ = nullptr;
    editor_style::ComboBox* logicTemplate_ = nullptr;
    editor_style::ComboBox* logicLevel_ = nullptr;
    editor_style::ComboBox* logicAsset_ = nullptr;
    std::vector<std::string> logicAssetIds_;
    std::vector<std::string> logicLevelIds_;
    ui::LineEdit *logicText_ = nullptr, *logicNumber_ = nullptr;
    std::vector<std::string> logicRuleIds_;
    ui::Panel* jointTab_ = nullptr;
    ui::Panel* jointGeometryTab_ = nullptr;
    ui::ListBox* jointGeometryList_=nullptr;
    ui::ComboBox* jointGeometryAxis_=nullptr;
    ui::Checkbox *jointGeometryLimited_=nullptr,*jointGeometrySnap_=nullptr;
    ui::Button *jointGeometryOpen_=nullptr,*jointGeometryApply_=nullptr,*jointGeometryCenter_=nullptr,*jointGeometryReset_=nullptr;
    ui::Label *jointGeometryKind_=nullptr,*jointGeometryHint_=nullptr;
    std::array<ui::Label*,2> jointGeometryLabels_{};
    std::array<ui::LineEdit*,5> jointGeometryFields_{};
    std::vector<std::string> jointGeometryIds_;
    std::string jointGeometryId_;
    bool loadingJointGeometry_=false;
    ui::Panel* servoTab_ = nullptr;
    ui::Panel* breakTab_ = nullptr;
    ui::ListBox* breakList_ = nullptr;
    std::array<ui::LineEdit*,2> breakFields_{};
    ui::Button* breakApply_ = nullptr;
    ui::Label *breakStatus_=nullptr,*breakForce_=nullptr,*breakTorque_=nullptr;
    std::vector<std::string> breakIds_;
    ui::ComboBox *servoJoint_=nullptr,*servoTrigger_=nullptr,*servoPhase_=nullptr;
    std::array<ui::LineEdit*,4> servoFields_{};
    ui::Label *servoTargetLabel_=nullptr,*servoSpeedLabel_=nullptr,*servoEffortLabel_=nullptr,*servoRuleLabel_=nullptr,*servoStatusLabel_=nullptr;
    ui::Button *servoApply_=nullptr,*servoOff_=nullptr,*servoAdd_=nullptr,*servoDelete_=nullptr;
    ui::ListBox* servoRuleList_=nullptr;
    std::vector<std::string> servoJointIds_,servoTriggers_;
    ui::ComboBox *jointA_ = nullptr, *jointB_ = nullptr, *jointKind_ = nullptr, *jointAxis_ = nullptr, *jointPivot_ = nullptr, *jointMotor_ = nullptr;
    std::array<ui::LineEdit*,3> jointOffsets_{}, jointSpringFields_{};
    std::array<ui::Label*,3> jointSpringLabels_{};
    ui::Label* jointMotorLabel_ = nullptr;
    ui::ListBox* jointList_ = nullptr;
    ui::Button *jointCreate_ = nullptr, *jointRemove_ = nullptr, *jointSetMotor_ = nullptr;
    ui::Label* jointHint_ = nullptr;
    std::vector<std::string> jointBodyIds_;
    std::vector<bool> jointStationary_;
    DragListBox* gameList_ = nullptr;
    ui::Slider *gameSize_ = nullptr, *gameDrop_ = nullptr, *gameBounce_ = nullptr;
    ui::LineEdit* gameMessage_ = nullptr;
    ui::Checkbox *gameOnce_ = nullptr, *gameContinuous_ = nullptr;
    ui::ComboBox* gameWho_ = nullptr;
    ui::ComboBox* levelCamera_ = nullptr;
    bool wasPlaying_ = false;       ///< play start picks the level's start camera
    int gamePreview_ = -1;
    int cameraMode_ = 0;            ///< play camera: 0 behind, 1 above, 2 eyes (key C)          ///< list item being dragged
    std::size_t breaksShown_ = 0; ///< runtime fracture events already displayed
    std::size_t messagesShown_ = 0; ///< trigger messages already shown in this run
    std::map<std::string, fuhgl::render::Mesh> bodyMeshes_; ///< by shape and size
    fuhgl::render::Mesh triggerBar_, triggerSpent_, triggerOccupied_, fixedJointMesh_, hingeJointMesh_, motorJointMesh_, sliderJointMesh_, ballJointMesh_, ballPivotMesh_, springJointMesh_;
    const fuhgl::render::Mesh& bodyMeshFor(const fuhgame::physics::BodySettings& s, bool stationary = false) {
        std::ostringstream key;
        key << int(s.shape) << '/' << s.halfExtents.x << '/' << s.halfExtents.y << '/' << s.halfExtents.z << '/' << stationary << '/' << (s.mass >= 10.f);
        auto found = bodyMeshes_.find(key.str());
        if (found != bodyMeshes_.end()) return found->second;
        auto& mesh = bodyMeshes_[key.str()];
        mesh.setMeshData(fuhgame::runtime::PlayObjects::bodyMesh(s, stationary ? math::Vec3{0.24f,0.6f,0.72f} : s.shape == fuhgame::physics::BodyShape::Ball
            ? math::Vec3{0.85f,0.25f,0.2f} : s.mass >= 10.f ? math::Vec3{0.45f,0.42f,0.4f} : math::Vec3{0.72f,0.52f,0.3f}));
        return mesh;
    }
    /// A figure as an animated human (same avatar as in the player, seeded from
    /// the placement id), or null when it cannot be made (then the capsule).
    struct EditorHuman {
        fuhgame::gameplay::HumanFigures figure;
        fuhgl::render::Mesh body, disc;
        math::Vec3 feet{};
        std::uint64_t tick = 0;
        bool posed = false;
    };
    std::map<std::string, EditorHuman> humans_;
    EditorHuman* humanFor(const std::string& placement, const fuhgame::project::GameNpc& npc) {
        std::ostringstream key;
        key << placement << '/' << npc.height << '/' << npc.radius << '/' << npc.behavior;
        auto found = humans_.find(key.str());
        if (found != humans_.end()) return found->second.posed ? &found->second : nullptr;
        auto& human = humans_[key.str()];
        fuhgl::render::MeshData data;
        if (!human.figure.add(placement, float(npc.height)) || !human.figure.pose(0, data)) return nullptr;
        human.body.setMeshData(data, fuhgl::Buffer::Usage::DynamicDraw);
        human.disc.setMeshData(fuhgame::runtime::NpcAgents::marker(npc));
        human.posed = true;
        return &human;
    }
    /// Draws a human figure at `model` (agent frame: feet at the origin, looking along -Z).
    void drawHuman(EditorHuman& human, const math::Mat4& model, std::vector<fuhgl::render::DrawItem>& draws) {
        draws.push_back({&human.disc,nullptr,model});
        draws.push_back({&human.body,nullptr,model*math::rotateY(3.14159265f)*
            math::scale(math::Vec3{1.f,1.f,1.f}*human.figure.scale(0))});
    }
    const fuhgl::render::Mesh& npcMeshFor(const fuhgame::project::GameNpc& npc) {
        std::ostringstream key;
        key << "npc/" << npc.behavior << '/' << npc.radius << '/' << npc.height;
        auto found = bodyMeshes_.find(key.str());
        if (found != bodyMeshes_.end()) return found->second;
        auto& mesh = bodyMeshes_[key.str()];
        mesh.setMeshData(fuhgame::runtime::NpcAgents::mesh(npc));
        return mesh;
    }
    /// Twelve thin bars along the edges of a trigger zone (bars_ is a unit cube).
    void addZoneEdges(const fuhgame::physics::Aabb& b, const fuhgl::render::Mesh& mesh, std::vector<fuhgl::render::DrawItem>& draws,
                      const fuhgame::physics::OrientedBox* oriented = nullptr) const {
        // A rotated zone is drawn in its own frame, so the outline matches what the game tests.
        const math::Mat4 frame = oriented ? math::translate(oriented->center) * math::toMat4(oriented->orientation) : math::Mat4{};
        const math::Vec3 lo = oriented ? -oriented->halfExtents : b.minimum, hi = oriented ? oriented->halfExtents : b.maximum;
        const math::Vec3 size = hi - lo;
        const float t = std::clamp(std::min({size.x, size.y, size.z}) * 0.03f, 0.02f, 0.06f);
        auto bar = [&](math::Vec3 center, math::Vec3 extent) {
            draws.push_back({&mesh,nullptr,frame * math::translate(center) * math::scale(extent)});
        };
        for (float y : {lo.y, hi.y})
            for (float z : {lo.z, hi.z}) bar({(lo.x+hi.x)*0.5f, y, z}, {size.x + t, t, t});
        for (float y : {lo.y, hi.y})
            for (float x : {lo.x, hi.x}) bar({x, y, (lo.z+hi.z)*0.5f}, {t, t, size.z + t});
        for (float x : {lo.x, hi.x})
            for (float z : {lo.z, hi.z}) bar({x, (lo.y+hi.y)*0.5f, z}, {t, size.y, t});
    }
    /// Draw an uncommitted shape from the real gameplay geometry conversion.
    /// Use a single shared bar mesh, so typing arbitrary values never allocates
    /// a stream of GPU meshes. The selected solid body is hidden during a valid preview.
    bool addColliderPreview(fuhgame::project::PlacedGameObject object,std::vector<fuhgl::render::DrawItem>& draws) const {
        const auto draft=colliderDraft();if(!draft) return false;
        const auto asVec=[](const auto& a){return math::Vec3{float(a[0]),float(a[1]),float(a[2])};};
        object.body->shape=draft->shape;object.body->size=asVec(draft->size);object.body->colliderOffset=asVec(draft->offset);
        using fuhgame::runtime::PlayObjects;
        using fuhgame::physics::BodyShape;
        const auto settings=PlayObjects::bodySettings(object);
        if(!settings.valid()) return false;
        const auto center=PlayObjects::bodyCenter(object),half=settings.halfExtents;
        if(settings.shape==BodyShape::Box) {
            addZoneEdges({center-half,center+half},fixedJointMesh_,draws);
            return true;
        }
        const float thickness=std::clamp(half.x*.045f,.018f,.06f);
        const auto line=[&](math::Vec3 a,math::Vec3 b){
            const auto delta=b-a;const float length=math::length(delta);
            if(length<.0001f) return;
            const auto direction=delta/length,axis=math::cross(math::Vec3{0,0,1},direction);
            math::Quat rotation;
            if(math::length(axis)>.0001f) rotation=math::fromAxisAngle(std::acos(std::clamp(direction.z,-1.f,1.f)),axis);
            else if(direction.z<0.f) rotation=math::fromAxisAngle(math::kPi,{0,1,0});
            draws.push_back({&fixedJointMesh_,nullptr,math::translate(center+(a+b)*.5f)*math::toMat4(rotation)*math::scale({thickness,thickness,length+thickness})});
        };
        const float radius=half.x;
        const float stem=settings.shape==BodyShape::Capsule?half.y-radius:settings.shape==BodyShape::Cylinder?half.y:0.f;
        constexpr int segments=24;
        for(float y : {-stem,stem}) {

            for(int i=0;i<segments;++i) {
                const auto point=[&](int n){const float a=2.f*math::kPi*n/segments;return math::Vec3{radius*std::cos(a),y,radius*std::sin(a)};};
                line(point(i),point(i+1));
            }
            if(stem==0.f) break;
        }
        // Two orthogonal meridians, plus cylinder sides or capsule tips.
        for(int plane=0;plane<2;++plane) {
            const auto point=[&](float x,float y){return plane?math::Vec3{0,y,x}:math::Vec3{x,y,0};};
            if(stem>0.f) for(float x:{-radius,radius}) line(point(x,-stem),point(x,stem));
            if(settings.shape==BodyShape::Cylinder) continue;
            for(int i=0;i<segments;++i) {
                // Separate the two hemispheres; do not join diagonally at equators.
                const float a=2.f*math::kPi*i/segments,b=2.f*math::kPi*(i+1)/segments,offset=i<segments/2?stem:-stem;
                line(point(radius*std::cos(a),radius*std::sin(a)+offset),point(radius*std::cos(b),radius*std::sin(b)+offset));
            }
        }
        return true;
    }
    /// Models of the native modules: on their placements in the build view, all that moves while playing.
    struct ModuleModel {
        std::shared_ptr<const fuhgame::project::ModelMesh> source; ///< null: unknown name
        std::vector<std::unique_ptr<fuhgl::render::Mesh>> frames;  ///< uploaded when first shown
        fuhgl::render::MeshData still;                             ///< first frame, for picking and framing
        math::Vec3 low{}, high{};
    };
    std::map<std::string, ModuleModel> moduleModels_;
    std::uint64_t moduleModelStamp_ = 0;
    std::set<std::string> moduleFigures_; ///< NPCs drawn with a model this frame
    fuhgl::render::Mesh towerMesh_, pickDisc_, pickedDisc_, routeMesh_;
    std::size_t routeShown_ = 0; ///< routeVersion() of routeMesh_
    bool routeVisible_ = false;
    std::uint64_t routeTicks_ = 0; ///< a lower tick is another run
    fuhgame::runtime::StrategyCamera strategy_;
    bool strategyStarted_ = false;
    std::string clickedTarget_;
    bool strategic() const { return strategyStarted_ && cameraMode_ == 3 && session_.play().running(); }

    /// The camera a module asks for (StrategyView) starts by itself; C switches to the figure and back.
    void updateStrategyView(float dt) {
        const auto& play = session_.play();
        if (!play.running()) {
            if (!strategyStarted_) return;
            strategyStarted_ = false; clickedTarget_.clear();
            session_.play().setListener({});
            if (cameraMode_ == 3) cameraMode_ = 0;
            updateCameraControls();
            return;
        }
        if (!strategyStarted_) {
            math::Vec3 focus;
            const auto view = play.strategyView(focus);
            if (!view) return;
            strategy_ = {};
            strategy_.start(focus, view->distance);
            strategy_.setAngles(view->tilt, view->turn, view->fov);
            strategyStarted_ = true; cameraMode_ = 3;
            updateCameraControls();
            say("Klicke im Spielfeld. W A S D schiebt, Ziehen dreht, Rad zoomt. C: zur Figur.");
        }
        strategy_.update(dt);
        const math::Vec3 way = strategy_.focus() - strategy_.eye(); // sounds as in the Player: between the place and the camera
        if (strategic()) session_.play().setListener(std::pair{strategy_.focus() - way * 0.3f, normalize(math::Vec3{way.x, 0.f, way.z})});
        else session_.play().setListener({});
        if (shownWorld_) {
            const auto at = strategy_.focus();
            strategy_.setFocusHeight(shownWorld_->heightAt(at.x, at.z));
        }
    }
    const ModuleModel& moduleModel(const std::string& id) {
        const auto& log = session_.history().log();
        const auto stamp = log.empty() ? std::uint64_t(0) : std::uint64_t(log.back().sequence) + 1;
        if (stamp != moduleModelStamp_) { moduleModels_.clear(); moduleModelStamp_ = stamp; } // e.g. mesh_set
        const auto found = moduleModels_.find(id);
        if (found != moduleModels_.end()) return found->second;
        auto& model = moduleModels_[id];
        model.source = session_.meshNamed(id);
        if (!model.source || model.source->frames.empty()) { model.source = nullptr; return model; }
        model.frames.resize(model.source->frames.size());
        model.still = fuhgame::project::wholeFrame(*model.source);
        const auto& vertices = model.still.vertices;
        constexpr auto stride = fuhgl::render::MeshData::kFloatsPerVertex;
        for (std::size_t i = 0; i + stride <= vertices.size(); i += stride) {
            const math::Vec3 p{vertices[i], vertices[i+1], vertices[i+2]};
            if (i == 0) model.low = model.high = p;
            model.low = {std::min(model.low.x,p.x), std::min(model.low.y,p.y), std::min(model.low.z,p.z)};
            model.high = {std::max(model.high.x,p.x), std::max(model.high.y,p.y), std::max(model.high.z,p.z)};
        }
        return model;
    }
    static math::Mat4 visualMatrix(const fuhgame::runtime::ModelVisual& visual) {
        return math::translate(visual.position) * math::rotateY(visual.yaw) * math::rotateX(visual.pitch) * math::scale(visual.scale);
    }
    void addModuleModels(std::vector<fuhgl::render::DrawItem>& draws, std::set<std::string>& drawn) {
        moduleFigures_.clear();
        const auto& play = session_.play();
        const auto* scene = play.running() ? play.moduleScene() : nullptr;
        for (const auto& visual : scene ? scene->visuals() : session_.moduleProps()) {
            auto matrix = visualMatrix(visual);
            if (const auto delta = previewDelta(visual.placement)) matrix = *delta * matrix;
            if (visual.model.empty()) { // an attacker without a model
                if (towerMesh_.vertexCount() == 0) {
                    fuhgame::physics::BodySettings body;
                    body.shape = fuhgame::physics::BodyShape::Cylinder; body.halfExtents = {1.2f, 3.f, 1.2f};
                    towerMesh_.setMeshData(fuhgame::runtime::PlayObjects::bodyMesh(body, {0.55f,0.55f,0.6f}));
                }
                draws.push_back({&towerMesh_,nullptr,matrix * math::translate({0,3.f,0})});
                drawn.insert(visual.placement);
                continue;
            }
            const auto& model = moduleModel(visual.model);
            if (!model.source) continue; // unknown: the box of the placement or the engine's own figure stays
            const auto index = fuhgame::runtime::visualFrame(visual, model.frames.size(), model.source->stride);
            auto& mesh = const_cast<ModuleModel&>(model).frames[index];
            if (!mesh) {
                mesh = std::make_unique<fuhgl::render::Mesh>();
                mesh->setMeshData(fuhgame::project::wholeFrame(*model.source, index));
            }
            draws.push_back({mesh.get(),nullptr,matrix});
            drawn.insert(visual.placement);
            const auto& sockets = model.source->sockets;
            for (const auto& piece : fuhgame::runtime::wornPieces(visual.wears, sockets, [this](const std::string& name) { return moduleModel(name).source != nullptr; })) {
                auto& worn = const_cast<ModuleModel&>(moduleModel(piece.model));
                if (!worn.frames[0]) {
                    worn.frames[0] = std::make_unique<fuhgl::render::Mesh>();
                    worn.frames[0]->setMeshData(fuhgame::project::wholeFrame(*worn.source));
                }
                draws.push_back({worn.frames[0].get(),nullptr,matrix * fuhgame::runtime::wornPlace(sockets[piece.socket], index, worn.source->fit)});
            }
            if (visual.clip == fuhgame::runtime::ModelVisual::Clip::Walk) moduleFigures_.insert(visual.placement);
            if (!scene && visual.placement == session_.selection()) { // orange plate, as for other things
                const auto middle = (model.low + model.high) * 0.5f, half = (model.high - model.low) * 0.5f;
                draws.push_back({&selected_,nullptr,matrix * math::translate({middle.x, 0.02f, middle.z}) *
                    math::scale(math::Vec3{std::max(0.2f,half.x+0.15f)/0.6f, 0.02f/0.6f, std::max(0.2f,half.z+0.15f)/0.6f})});
            }
        }
        if (!scene) { routeShown_ = 0; routeVisible_ = false; routeTicks_ = 0; }
        if (scene) { // the way of the NPCs, arrows on the ground as in the Player
            if (play.ticks() < routeTicks_) { routeShown_ = 0; routeVisible_ = false; }
            routeTicks_ = play.ticks();
            if (scene->routeVersion() != routeShown_) {
                routeShown_ = scene->routeVersion();
                const auto arrows = fuhgame::host::routeArrows(scene->route(), [this](float x, float z) {
                    return shownWorld_ ? shownWorld_->heightAt(x, z) : 0.f; });
                routeVisible_ = !arrows.indices.empty();
                if (routeVisible_) routeMesh_.setMeshData(arrows);
            }
            if (routeVisible_) draws.push_back({&routeMesh_,nullptr,math::Mat4{}});
        }
        if (!strategic()) return;
        for (const auto& target : play.pickTargets()) { // what can be clicked, like in the Player
            const bool chosen = target.id == clickedTarget_;
            if (!target.marked && !chosen) continue;
            auto& disc = chosen ? pickedDisc_ : pickDisc_;
            if (disc.vertexCount() == 0) {
                fuhgame::physics::BodySettings body;
                body.shape = fuhgame::physics::BodyShape::Cylinder; body.halfExtents = {1.f, 0.15f, 1.f};
                disc.setMeshData(fuhgame::runtime::PlayObjects::bodyMesh(body, chosen ? math::Vec3{0.2f,0.6f,0.25f} : math::Vec3{0.5f,0.43f,0.3f}));
            }
            draws.push_back({&disc,nullptr,math::translate(target.center) * math::scale(math::Vec3{target.radius,1.f,target.radius})});
        }
    }
    /// Bodies (falling during play) and trigger zone outlines.
    void addGameObjects(std::vector<fuhgl::render::DrawItem>& draws, std::set<std::string>& drawn) {
        using fuhgame::runtime::PlayObjects;
        const auto& play = session_.play();
        const auto* running = play.running() ? play.objects() : nullptr;
        if (running) {
            for (std::size_t i = 0; i < running->bodies().count(); ++i)
                if (!running->bodies().state(i).lost)
                    draws.push_back({&bodyMeshFor(running->bodies().settings(i)),nullptr,math::translate(running->bodies().state(i).center) * math::toMat4(running->bodies().state(i).orientation)});
            for (const auto index : running->stationaryObjects()) {
                const auto& object = running->objects()[index];
                draws.push_back({&bodyMeshFor(PlayObjects::bodySettings(object),true),nullptr,
                    math::translate(PlayObjects::bodyCenter(object))*math::toMat4(PlayObjects::bodyOrientation(object))});
            }
            for (std::size_t i = 0; i < running->triggers().count(); ++i) {
                const auto& triggers = running->triggers();
                const auto* logic = session_.play().logic();
                if (logic && logic->hidden(running->objects()[running->triggerObject(i)].placement)) continue;
                // Children can see instantly when a zone detects a pawn/ball.
                const auto& outline = triggers.occupied(i) ? triggerOccupied_ : triggers.spent(i) ? triggerSpent_ : triggerBar_;
                addZoneEdges(triggers.zone(i).bounds, outline, draws, triggers.zone(i).oriented ? &*triggers.zone(i).oriented : nullptr);
            }
        }
        // NPCs: where they walk while playing, else at their place (preview while dragging).
        if (const auto* npcs = running ? play.npcs() : nullptr) {
            const auto* logic = play.logic();
            for (std::size_t i = 0; i < npcs->count(); ++i) {
                const auto& agent = npcs->agent(i);
                if (agent.removed || moduleFigures_.count(agent.placement) || (logic && logic->hidden(agent.placement))) continue;
                const auto model = math::translate(agent.feet)*math::rotateY(agent.yaw);
                if (auto* human = humanFor(agent.placement, agent.npc)) {
                    // Walk cycle from the distance moved since the last frame.
                    const auto ticks = play.ticks();
                    const auto moved = agent.feet - human->feet;
                    if (ticks > human->tick && ticks - human->tick <= 8 && math::length(moved) < 2.f)
                        human->figure.advance(0, moved, float(ticks - human->tick) / 60.f);
                    else if (ticks != human->tick) human->figure.settle(0);
                    human->feet = agent.feet; human->tick = ticks;
                    fuhgl::render::MeshData data;
                    if (human->figure.pose(0, data)) human->body.setMeshData(data, fuhgl::Buffer::Usage::DynamicDraw);
                    drawHuman(*human, model, draws);
                } else draws.push_back({&npcMeshFor(agent.npc),nullptr,model});
            }
        }
        for (const auto& npc : session_.npcs()) {
            drawn.insert(npc.placement);
            if (running) continue;
            auto model = math::translate(npc.origin) * math::rotateY(npc.yaw);
            if (auto delta = previewDelta(npc.placement)) model = *delta * model;
            auto* human = humanFor(npc.placement, npc.npc);
            if (human) {
                if (human->tick != 0 || human->figure.locomotion(0).walkWeight > 0.f) { // back to the rest pose after playing
                    human->figure.settle(0); human->tick = 0;
                    fuhgl::render::MeshData data;
                    if (human->figure.pose(0, data)) human->body.setMeshData(data, fuhgl::Buffer::Usage::DynamicDraw);
                }
                drawHuman(*human, model, draws);
            } else draws.push_back({&npcMeshFor(npc.npc),nullptr,model});
            if (npc.placement == session_.selection()) // above the human's disc
                draws.push_back({&selected_,nullptr,model*math::translate({0,human ? 0.06f : 0.02f,0})*
                    math::scale(math::Vec3{float(npc.npc.radius)/0.5f, 0.02f/0.6f, float(npc.npc.radius)/0.5f})});
            if (npc.npc.behavior == "patrol") { // where it walks to: a small post
                const auto target = npc.origin + npc.npc.patrol;
                draws.push_back({&spawnMarker_,nullptr,math::translate(target + math::Vec3{0,0.45f,0})});
            }
        }
        std::map<std::string, math::Vec3> restCenters;
        for (const auto& original : session_.gameObjects()) {
            drawn.insert(original.placement);
            if (running) continue;
            auto object=original;
            if(auto delta=previewDelta(original.placement)) {
                object.model=*delta*object.model;
                object.origin=gizmo::point(object.model,{});
                object.scale={math::length(gizmo::direction(object.model,{1,0,0})),
                              math::length(gizmo::direction(object.model,{0,1,0})),
                              math::length(gizmo::direction(object.model,{0,0,1}))};
            }
            if (object.body) {
                const auto s = PlayObjects::bodySettings(object);
                restCenters[object.placement] = PlayObjects::bodyCenter(object);
                const auto initial=PlayObjects::bodySettings(original);
                const auto ratio=math::Vec3{s.halfExtents.x/std::max(.0001f,initial.halfExtents.x),
                    s.halfExtents.y/std::max(.0001f,initial.halfExtents.y),s.halfExtents.z/std::max(.0001f,initial.halfExtents.z)};
                bool previewed=false;
                if(colliderTab_->visible && object.placement==physicsPlacement_) {
                    const auto* picked=selectedPhysicsBody();
                    if(picked && picked->at("entity").str==object.entity)
                        previewed=addColliderPreview(object,draws);
                }
                // Omit the solid selected body during the draft preview so
                // even a smaller collider inside it is visible.
                if(!previewed) draws.push_back({&bodyMeshFor(initial,object.body->stationary),nullptr,
                    math::translate(PlayObjects::bodyCenter(object))*math::toMat4(PlayObjects::bodyOrientation(object))*math::scale(ratio)});
                if (!object.body->stationary && object.origin.y > 0.05f) // a dashed drop line down to the ground
                    for (float y = object.origin.y - 0.25f; y > 0.f; y -= 0.5f)
                        draws.push_back({&triggerSpent_,nullptr,math::translate({object.origin.x, y, object.origin.z}) *
                            math::scale(math::Vec3{0.04f,0.25f,0.04f})});
            }
            if (object.trigger && !throughScene()) addZoneEdges(PlayObjects::triggerBounds(object), triggerBar_, draws);
            if (object.placement == session_.selection()) { // orange plate under the selected building block
                const float r = object.trigger ? 0.5f*object.trigger->size.x : 0.5f*object.body->size.x;
                draws.push_back({&selected_,nullptr,math::translate({object.origin.x, 0.02f, object.origin.z}) *
                    math::scale(math::Vec3{(r+0.15f)/0.6f, 0.02f/0.6f, (r+0.15f)/0.6f})});
            }
        }
        // Preview the connection, not a physical rod: it follows unsaved
        // transform gestures, and is omitted in play mode.
        const auto geometryPreview=!running && jointGeometryTab_->visible?jointGeometryDraft():std::optional<fuhgame::project::LevelJoint>{};
        if (!running) for (const auto& savedJoint : session_.level().joints) {
            const bool editingJoint=jointGeometryTab_->visible && savedJoint.id==jointGeometryId_;
            const auto& joint=geometryPreview && editingJoint?*geometryPreview:savedJoint;
            const auto a = restCenters.find(joint.a), b = restCenters.find(joint.b);
            if (a == restCenters.end() || b == restCenters.end()) continue;
            const auto pivot = PlayObjects::jointPivot(joint, a->second, b->second);
            const auto* mesh = joint.kind == "fixed" ? &fixedJointMesh_ : joint.kind == "ball" ? &ballJointMesh_ : joint.kind == "spring" ? &springJointMesh_ : (joint.motor || joint.sliderMotor || joint.servo) ? &motorJointMesh_ : joint.kind == "slider" ? &sliderJointMesh_ : &hingeJointMesh_;
            // Two arms lead to the true pivot (including an offset away from
            // the line between the bodies), with a distinct pivot cube.
            for (const auto& center : {a->second,b->second}) {
                const auto delta = pivot-center;
                const float length = math::length(delta);
                if (length <= .0001f) continue;
                const auto direction = delta / length;
                const auto axis = math::cross(math::Vec3{0,0,1}, direction);
                math::Quat rotation;
                if (math::length(axis) > .0001f) rotation = math::fromAxisAngle(std::acos(std::clamp(direction.z,-1.f,1.f)),axis);
                else if (direction.z < 0.f) rotation = math::fromAxisAngle(math::kPi,{0,1,0});
                draws.push_back({mesh,nullptr,math::translate((center+pivot)*.5f)*math::toMat4(rotation)*math::scale({.09f,.09f,length})});
            }
            draws.push_back({joint.kind == "ball" ? &ballPivotMesh_ : mesh,nullptr,math::translate(pivot)*math::scale({.25f,.25f,.25f})});
            if(editingJoint) {
                // A violet arc previews the permitted angular sweep; the
                // straight axis points out of its plane. This is a geometric
                // guide at the assembly pose, not a live solver reading.
                const int axisIndex=joint.axis=="x"?0:joint.axis=="y"?1:2;
                const auto axis=gizmo::axis(axisIndex);
                auto bar=[&](math::Vec3 from,math::Vec3 to,const fuhgl::render::Mesh& color,float thickness){
                    const auto delta=to-from;const float length=math::length(delta);
                    if(length<=.0001f)return;
                    const auto direction=delta/length;
                    const auto rotationAxis=math::cross(math::Vec3{0,0,1},direction);
                    math::Quat rotation;
                    if(math::length(rotationAxis)>.0001f)rotation=math::fromAxisAngle(std::acos(std::clamp(direction.z,-1.f,1.f)),rotationAxis);
                    else if(direction.z<0.f)rotation=math::fromAxisAngle(math::kPi,{0,1,0});
                    draws.push_back({&color,nullptr,math::translate((from+to)*.5f)*math::toMat4(rotation)*math::scale({thickness,thickness,length})});
                };
                if(joint.kind=="hinge") {
                    bar(pivot-axis*1.25f,pivot+axis*1.25f,hingeJointMesh_,.08f);
                    const auto u=gizmo::axis((axisIndex+1)%3),v=math::cross(axis,u);
                    const float limit=math::radians(float(joint.limitDegrees.value_or(180.)));
                    auto arcPoint=[&](float angle){return pivot+(u*std::cos(angle)+v*std::sin(angle))*.9f;};
                    for(int i=0;i<32;++i)bar(arcPoint(-limit+2.f*limit*i/32),arcPoint(-limit+2.f*limit*(i+1)/32),hingeJointMesh_,.055f);
                    if(joint.limitDegrees) {
                        bar(pivot,arcPoint(-limit),hingeJointMesh_,.045f);
                        bar(pivot,arcPoint(limit),hingeJointMesh_,.045f);
                    }
                }
            }
            if (joint.kind == "slider" || (editingJoint && joint.kind=="spring")) {
                // A blue guide along the initial axis shows travel, including
                // asymmetric stops. Unlimited sliders get a short guide only.
                const math::Vec3 axis = joint.axis == "x" ? math::Vec3{1,0,0} :
                    joint.axis == "y" ? math::Vec3{0,1,0} : math::Vec3{0,0,1};
                const float lower = joint.travelMeters ? float((*joint.travelMeters)[0]) : -1.f;
                const float upper = joint.travelMeters ? float((*joint.travelMeters)[1]) : 1.f;
                const float length = upper-lower;
                const math::Vec3 dimensions{.06f+axis.x*length,.06f+axis.y*length,.06f+axis.z*length};
                draws.push_back({&sliderJointMesh_,nullptr,math::translate(pivot+axis*((upper+lower)*.5f))*math::scale(dimensions)});
                if (joint.travelMeters) for (const float stop : {lower,upper})
                    draws.push_back({&sliderJointMesh_,nullptr,math::translate(pivot+axis*stop)*math::scale({.16f,.16f,.16f})});
            }
        }
    }
    /// New trigger messages of the running game go to the message box.
    void showTriggerMessages() {
        const auto* objects = session_.play().running() ? session_.play().objects() : nullptr;
        if (!objects) { messagesShown_ = breaksShown_ = 0; return; }
        for (; messagesShown_ < objects->messages().size(); ++messagesShown_) {
            const auto& message = objects->messages()[messagesShown_];
            say(message.text.empty() ? "Auslöser " + message.placement + " wurde ausgelöst." : message.text);
        }
        for (; breaksShown_ < objects->jointBreakEvents().size(); ++breaksShown_) {
            const auto& broken=objects->jointBreakEvents()[breaksShown_];
            say("Verbindung gebrochen: "+broken.id+" | "+numberText(broken.event.load.forceNewtons)+" N / "+numberText(broken.event.load.torqueNewtonMeters)+" Nm");
        }
    }
    /// Upload the session's baked period props when the document changed.
    void updatePeriodMeshes() {
        const auto& props = session_.periodProps();
        const auto stamp = std::uint64_t(session_.history().log().empty() ? 0 : session_.history().log().back().sequence);
        if (props.data() == periodSource_ && props.size() == periodCount_ && stamp == periodStamp_) return;
        periodSource_ = props.data(); periodCount_ = props.size(); periodStamp_ = stamp;
        periodMeshes_.clear();
        animatedMeshes_.clear();
        for (const auto& prop : props) { periodMeshes_.emplace_back(); periodMeshes_.back().setMeshData(prop.mesh); }
    }
    void buildRoomsTab() {
        auto& g = tabPanel("RÄUME");
        roomsTab_ = &g;
        addLabel(g,{0,0,266,18},"Raum anklicken (Liste oder 3D):",1.f);
        roomList_ = &g.add<ui::ListBox>(); roomList_->rect = {0,20,266,140}; roomList_->itemHeight = 19; roomList_->fontScale = 1.f;
        roomList_->selected.onChanged().connect([this] {
            if (refreshing_) return;
            selectedRoom_ = roomList_->selected.get();
            refreshRoomOverride();
        });
        roomTag_ = &g.add<ui::LineEdit>(); roomTag_->rect = {0,166,86,26}; roomTag_->maxLength = 32;
        roomTag_->placeholder = "Name"; roomTag_->selectAllOnFocus = true; roomTag_->fontScale = 1.f;
        roomTag_->tooltip = "Ein eigener Name für den Raum, z. B. boss oder schatz (kleine Buchstaben, ohne Leerzeichen)";
        roomType_ = &g.add<editor_style::ComboBox>(); roomType_->rect = {90,166,112,26}; roomType_->itemHeight = 20; roomType_->fontScale = 1.f;
        roomType_->items = {"wie erzeugt", "Halle", "Kammer", "Lager", "Schatzkammer", "Werkstatt",
                              "Kapelle", "Kerker", "Küche", "Speisesaal", "Waffenkammer", "Bibliothek", "Grabkammer"};
        roomType_->tooltip = "Was für ein Raum es ist. Möbel und Türen passen sich an. Eingang und Ausgang bleiben.";
        roomEmpty_ = &g.add<ui::Checkbox>(); roomEmpty_->rect = {206,167,60,24}; roomEmpty_->label = "Leer"; roomEmpty_->fontScale = 1.f;
        roomEmpty_->tooltip = "Räumt alle Möbel aus dem Raum (Türen bleiben)";
        roomSet_ = &button(g,{0,198,266,28},"Raum ändern",[this]{ applyRoomOverride(); });
        roomSet_->tooltip = "Übernimmt Name, Art und \"Leer\" für den gewählten Raum";

        addLabel(g,{0,240,266,18},"Was erscheint in den Räumen?",1.f);
        ruleList_ = &g.add<ui::ListBox>(); ruleList_->rect = {0,260,266,96}; ruleList_->itemHeight = 19; ruleList_->fontScale = 1.f;
        ruleList_->tooltip = "Regeln: Welcher Baustein erscheint in welchen Räumen. \"(neue Regel)\" legt eine neue an.";
        ruleList_->selected.onChanged().connect([this] {
            if (refreshing_) return;
            selectedRule_ = ruleList_->selected.get();
            refreshRuleFields();
        });
        ruleMatch_ = &g.add<editor_style::ComboBox>(); ruleMatch_->rect = {0,362,131,26}; ruleMatch_->itemHeight = 20; ruleMatch_->fontScale = 1.f;
        ruleMatch_->tooltip = "Wo: in allen Räumen, in Räumen mit einem Namen oder in einer Raumart";
        rulePrefab_ = &g.add<editor_style::ComboBox>(); rulePrefab_->rect = {135,362,131,26}; rulePrefab_->itemHeight = 20; rulePrefab_->fontScale = 1.f;
        rulePrefab_->tooltip = "Was: der Baustein, der erscheinen soll";
        ruleCount_ = &g.add<ui::LineEdit>(); ruleCount_->rect = {0,394,28,26}; ruleCount_->maxLength = 1; ruleCount_->selectAllOnFocus = true;
        ruleCount_->tooltip = "Wie viele pro Raum (1 bis 4)";
        addLabel(g,{32,400,44,18},"Stück",1.f);
        ruleSet_ = &button(g,{80,394,100,26},"Hinzufügen",[this]{ applyRule(false); });
        ruleSet_->fontScale = 1.f;
        ruleDelete_ = &button(g,{186,394,80,26},"Löschen",[this]{ applyRule(true); });
        ruleDelete_->fontScale = 1.f; ruleDelete_->tooltip = "Löscht die gewählte Regel";
        roomStats_ = &addLabel(g,{0,430,266,18},"",1.f);
    }
    /// Short guide over the 3D view ("Hilfe"); the view is hidden behind it.
    void buildHelp() {
        auto& h = panel({270,68,548,542},"HILFE - SO GEHT'S");
        help_ = &h; h.visible = false;
        const char* steps[] = {
            "1. Bauen: Zieh einen Baustein (links), ein Ding (Reiter \"Dinge\") oder einen Ball, eine Kiste, "
            "eine Halterung oder einen Auslöser (Reiter \"Spiel\") in die 3D-Ansicht. Verbinden: Spiel > Verbindungen.",
            "2. Ansicht: Ziehen dreht, Umschalt+ziehen schiebt, Mausrad zoomt. \"Übersicht\" setzt die Kamera zurück.",
            "3. Ändern: Klick ein Objekt in der 3D-Ansicht an. Wähle Schieben, Drehen oder Größe und ziehe die farbigen Griffe. Esc bricht ab.",
            "4. Dungeon: Im Reiter \"Welt\" stellst du alles ein und drückst \"Erzeugen\". \"Würfeln\" baut einen neuen.",
            "5. Echter Ort: Im Reiter \"Orte\" einen Ortnamen suchen, auf der Karte einen Bereich aufziehen "
            "und \"Importieren\" drücken.",
            "6. Räume: Klick in der 3D-Ansicht auf einen Raum. Im Reiter \"Räume\" gibst du ihm einen Namen, "
            "machst ihn leer oder zur Schatzkammer. Darunter legst du fest, was in den Räumen erscheint.",
            "7. Spielen: \"Spielen\" startet das Level. Laufen mit WASD oder den Pfeilen, springen mit der "
            "Leertaste, Türen mit E. Gegen Bälle und Kisten laufen schiebt sie.",
            "8. Hoppla? \"Rückgängig\" (Strg+Z) hilft immer. \"Speichern\" (Strg+S) nicht vergessen!"};
        float y = 0.f;
        for (const char* step : steps) {
            std::istringstream lines(wrapText(step, 52));
            for (std::string line; std::getline(lines, line); y += 18.f) addLabel(h,{0,y,532,17},line,1.10f);
            y += 7.f;
        }
        button(h,{412,470,120,30},"Schließen",[this]{ setHelp(false); });
    }
    void setHelp(bool show) {
        help_->visible = show; view_->visible = !show;
        updateCameraControls();
        updateTools();
    }
    /// Collects every field into one validated world_set_dungeon call (one undo step).
    void generate(bool nextSeed) {
        auto args = objectJson();
        auto integerField = [&](ui::LineEdit* f, const char* key, const char* name, double lo, double hi) {
            Json v;
            if (!io::parseJson(f->text.get(), v) || !v.isNumber() || std::trunc(v.number) != v.number || v.number < lo || v.number > hi) {
                say(std::string("Bitte bei \"") + name + "\" eine ganze Zahl von " + numberText(lo) + " bis " +
                                       numberText(hi) + " eintragen.");
                return false;
            }
            args.obj[key] = v; return true;
        };
        if (!integerField(seed_,"seed","Zufallszahl",0,4294967295.0) || !integerField(gridWidth_,"gridWidth","Felder B",2,24) ||
            !integerField(gridDepth_,"gridDepth","Felder T",2,24) || !integerField(rooms_,"roomCount","Räume",2,64) ||
            !integerField(loops_,"loops","Rundwege",0,64)) return;
        Json cell;
        if (!io::parseJson(cellSize_->text.get(), cell) || !cell.isNumber()) {
            say("Bitte bei \"Feldgröße\" eine Zahl von 6 bis 20 eintragen."); return;
        }
        args.obj["cellSize"] = cell;
        if (nextSeed) {
            args.obj["seed"].number = std::fmod(args.obj["seed"].number + 1.0, 4294967296.0);
            seed_->text = numberText(args.obj["seed"].number);
        }
        const int era = std::clamp(era_->selected.get(), 0, 2);
        args.obj["era"] = stringJson(eras_[era]);
        auto number = [](double v) { Json n; n.type = Json::Type::Number; n.number = v; return n; };
        auto flag = [](bool v) { Json b; b.type = Json::Type::Bool; b.boolean = v; return b; };
        args.obj["largeRoomChance"] = number(std::round(largeRooms_->value.get()*100.0)/100.0);
        args.obj["doorChance"] = number(std::round(doors_->value.get()*100.0)/100.0);
        args.obj["furnish"] = flag(furnish_->checked.get());
        args.obj["ornate"] = flag(ornate_->checked.get());
        invoke("world_set_dungeon", args);
    }
    /// Fields follow the document (defaults until the level has a dungeon).
    void refreshGenerator() {
        const auto& world = session_.level().world;
        const bool dungeon = world && world->kind == fuhgame::project::LevelWorldKind::Dungeon;
        const bool geo = world && world->kind == fuhgame::project::LevelWorldKind::Geo;
        worldType_->selected = !world ? 0 : dungeon ? 1 : 2;
        fuhgame::project::LevelWorld shown;
        shown.seed = 42;
        if (dungeon) shown = *world;
        const auto& d = shown.dungeon;
        const int era = int(std::find(std::begin(eras_), std::end(eras_), d.era) - std::begin(eras_));
        era_->selected = era < 3 ? era : 0;
        seed_->text = numberText(shown.seed);
        gridWidth_->text = numberText(d.gridWidth); gridDepth_->text = numberText(d.gridDepth);
        rooms_->text = numberText(d.roomCount); loops_->text = numberText(d.loops);
        cellSize_->text = numberText(d.cellSize);
        largeRooms_->setValue(float(d.largeRoomChance)); doors_->setValue(float(d.doorChance));
        furnish_->checked = d.furnish; ornate_->checked = d.ornate;
        const bool editable = !session_.play().running();
        for (ui::Widget* w : std::initializer_list<ui::Widget*>{era_, seed_, gridWidth_, gridDepth_, rooms_, loops_, cellSize_,
                                                                largeRooms_, doors_, furnish_, ornate_, generate_})
            w->enabled = editable;
        reroll_->enabled = editable && dungeon;
        clearWorld_->enabled = editable && world.has_value();
        generate_->text = dungeon ? "Übernehmen" : geo ? "Geo-Welt ersetzen" : "Erzeugen";
        worldNote_->text = !world ? "Noch keine Welt im Level." : dungeon ? "Jede Änderung: Rückgängig möglich."
                                  : geo ? "Echte Landschaft geladen (geo_import)."
                                  : "Echten Ort im Reiter \"Orte\" holen.";
        roomList_->items.clear();
        worldStats_->text = std::string{};
        roomStats_->text = "Erst im Reiter \"Welt\" einen Dungeon erzeugen.";
        if (const auto content = session_.dungeon()) {
            const auto& level = content->level;
            worldStats_->text = std::to_string(level.rooms.size()) + " Räume, " + std::to_string(content->props.size()) + " Möbel";
            roomStats_->text = std::to_string(content->spawns.size()) + " Dinge erscheinen im Dungeon.";
            namespace pg = fuhglgraphics::procedural;
            for (const auto& room : level.rooms) {
                std::string tag = room.id == level.entrance ? "  [Start]" : room.id == level.exit ? "  [Ziel]" : "";
                if (room.id < content->roomTags.size() && !content->roomTags[room.id].empty()) tag += "  <" + content->roomTags[room.id] + ">";
                for (const auto& o : world->dungeon.roomOverrides) if (o.room == room.id && o.clearProps) tag += "  (leer)";
                if (room.type != room.generatedType) tag += std::string("  (war ") + roomTypeGerman(pg::dungeonRoomTypeName(room.generatedType)) + ")";
                roomList_->items.push_back(std::to_string(room.id) + " " + roomTypeGerman(pg::dungeonRoomTypeName(room.type)) + " " +
                    std::to_string(room.cellsX) + "x" + std::to_string(room.cellsZ) + tag);
            }
        }
        if (selectedRoom_ >= int(roomList_->items.size())) selectedRoom_ = -1;
        roomList_->selected = selectedRoom_;
        refreshRoomOverride();
        // Spawn rules: match choices are all rooms, each override tag and each room type.
        matchTags_ = {""}; matchTypes_ = {""}; ruleMatch_->items = {"alle Räume"};
        if (dungeon)
            for (const auto& o : world->dungeon.roomOverrides)
                if (!o.tag.empty() && std::find(matchTags_.begin(), matchTags_.end(), o.tag) == matchTags_.end()) {
                    matchTags_.push_back(o.tag); matchTypes_.push_back(""); ruleMatch_->items.push_back("<" + o.tag + ">");
                }
        if (dungeon)
            for (const auto& rule : world->dungeon.spawnRules) // keep tags whose override is gone selectable
                if (!rule.tag.empty() && std::find(matchTags_.begin(), matchTags_.end(), rule.tag) == matchTags_.end()) {
                    matchTags_.push_back(rule.tag); matchTypes_.push_back(rule.roomType); ruleMatch_->items.push_back("<" + rule.tag + ">");
                }
        for (const char* type : {"entrance", "exit", "hall", "chamber", "storage", "vault", "workshop",
                                "chapel", "prison", "kitchen", "refectory", "armory", "library", "crypt"}) {
            matchTags_.push_back(""); matchTypes_.push_back(type); ruleMatch_->items.push_back(roomTypeGerman(type));
        }
        prefabIds_.clear(); rulePrefab_->items.clear();
        for (const auto& asset : session_.manifest().assets)
            if (!world || (asset.id != world->heightmapAssetId && asset.id != world->featuresAssetId)) {
                prefabIds_.push_back(asset.id); rulePrefab_->items.push_back(asset.id);
            }
        const bool wasRefreshing = refreshing_;
        refreshing_ = true;
        ruleList_->items.clear();
        if (dungeon) for (const auto& rule : world->dungeon.spawnRules) ruleList_->items.push_back(ruleText(rule));
        if (dungeon) ruleList_->items.push_back("(neue Regel)");
        if (selectedRule_ < 0 || selectedRule_ >= int(ruleList_->items.size())) selectedRule_ = int(ruleList_->items.size()) - 1;
        ruleList_->selected = selectedRule_;
        refreshing_ = wasRefreshing;
        refreshRuleFields();
    }
    float worldExtent_ = 0.f;
    ui::ListBox *sceneList_ = nullptr, *entities_ = nullptr;
    DragListBox* assets_ = nullptr;
    editor_camera::ViewportImage* view_ = nullptr;
    editor_camera::OrbitCamera editCamera_, previewCamera_, meshCamera_;
    editor_camera::OrbitCamera& activeViewCamera() {
        return session_.effectPreview().open() ? previewCamera_ : meshStageOpen() ? meshCamera_ : editCamera_;
    }
    ui::Button *zoomOut_ = nullptr, *zoomIn_ = nullptr, *focusView_ = nullptr, *resetView_ = nullptr;

    gizmo::Mode gizmoMode_=gizmo::Mode::Select;
    gizmo::Drag gizmoDrag_,jointPivotDrag_;
    std::array<std::string,3> jointDragText_{};
    std::array<double,3> jointDragOffset_{};
    bool snapGizmo_=true;
    ui::Button* toolButtons_[4]{};
    ui::Button* snapTool_=nullptr;

    const fuhgame::project::LevelPlacement* selectedPlacement() const {
        for(const auto& placement:session_.placements())
            if(placement.id==session_.selection()) return &placement;
        return nullptr;
    }
    bool rotationAllowed() const {
        // Runtime bodies and trigger boxes are axis-aligned in M4. Do not
        // offer a rotation gesture which would appear to rotate collision.
        for(const auto& object:session_.gameObjects())
            if(object.placement==session_.selection()) return false;
        return true;
    }
    bool showGizmos() const {
        return !session_.play().running() && !stageOpen() && view_->visible && (tab_==0 || jointGeometryTab_->visible) && editCamera_.ready();
    }
    std::optional<gizmo::Projection> editProjection() const {
        if(!editCamera_.ready() || view_->abs.w<=0.f || view_->abs.h<=0.f) return {};
        const auto [pixelWidth,pixelHeight]=viewportPixels();
        const float aspect=float(pixelWidth)/pixelHeight;
        auto camera=editCamera_.camera();
        camera.fovY=editor_window::fitVerticalFov(camera.fovY,aspect);
        return gizmo::Projection{camera.viewProj(aspect),view_->abs,camera.fovY};
    }
    gizmo::Layout gizmoLayout() const {
        const auto projection=editProjection();
        if(jointGeometryTab_->visible) {
            const auto draft=jointGeometryDraft();
            if(!draft || !projection) return {};
            const auto pivot=jointRestPivot(*draft);
            if(!pivot) return {};
            gizmo::Transform transform;
            transform.translation={pivot->x,pivot->y,pivot->z};
            return gizmo::layout(*projection,transform,gizmo::Mode::Translate);
        }
        const auto* placement=selectedPlacement();
        if(!placement || !projection || (gizmoMode_==gizmo::Mode::Rotate && !rotationAllowed())) return {};
        return gizmo::layout(*projection,gizmoDrag_.active()?gizmoDrag_.preview:placement->transform,gizmoMode_);
    }
    void updateTools() {
        const bool shown=!session_.play().running() && !stageOpen() && !help_->visible && tab_==0;
        if((!shown && gizmoDrag_.active()) || ((!jointGeometryTab_->visible || session_.play().running() || help_->visible) && jointPivotDrag_.active())) view_->cancelGesture();
        const bool selected=selectedPlacement()!=nullptr;
        if(!selected || (gizmoMode_==gizmo::Mode::Rotate && !rotationAllowed())) gizmoMode_=gizmo::Mode::Select;
        for(int i=0;i<4;++i) {
            toolButtons_[i]->visible=shown;
            toolButtons_[i]->enabled=i==0 || (selected && (i!=2 || rotationAllowed()));
            static_cast<editor_style::Button*>(toolButtons_[i])->active=int(gizmoMode_)==i;
        }
        snapTool_->visible=shown;
        static_cast<editor_style::Button*>(snapTool_)->active=snapGizmo_;
    }
    void setGizmoMode(gizmo::Mode mode) { view_->cancelGesture(); gizmoMode_=mode; updateTools(); }
    void showTransformFields(const gizmo::Transform& value) {
        for(int i=0;i<9;++i) {
            const auto& group=i<3?value.translation:i<6?value.rotationDegrees:value.scale;
            fields_[i]->text=numberText(group[i%3]);
        }
    }
    bool beginGizmo(math::Vec2 mouse) {
        if(!showGizmos()) return false;
        if(jointGeometryTab_->visible) {
            const auto draft=jointGeometryDraft();
            const auto projection=editProjection();
            if(!draft || !projection)return false;
            const auto pivot=jointRestPivot(*draft);
            if(!pivot)return false;
            const auto layout=gizmoLayout();
            const int axis=gizmo::hit(layout,mouse);
            if(axis<0)return false;
            gizmo::Transform transform;transform.translation={pivot->x,pivot->y,pivot->z};
            jointDragOffset_=draft->pivotOffset.value_or(std::array<double,3>{});
            for(int i=0;i<3;++i)jointDragText_[i]=jointGeometryFields_[i]->text.get();
            return jointPivotDrag_.begin(jointGeometryId_,transform,*projection,layout,axis,mouse,jointGeometrySnap_->checked.get());
        }
        if(gizmoMode_==gizmo::Mode::Select) return false;
        const auto* placement=selectedPlacement();
        const auto projection=editProjection();
        if(!placement || !projection || std::abs(gizmo::model(placement->transform).determinant())<1e-12f) return false;
        const auto layout=gizmoLayout();
        const int axis=gizmo::hit(layout,mouse);
        return axis>=0 && gizmoDrag_.begin(placement->id,placement->transform,*projection,layout,axis,mouse,snapGizmo_);
    }
    void moveGizmo(math::Vec2 mouse) {
        if(jointPivotDrag_.active()) {
            jointPivotDrag_.move(mouse);
            const int i=jointPivotDrag_.activeAxis;
            const double delta=jointPivotDrag_.preview.translation[i]-jointPivotDrag_.start.translation[i];
            const double offset=std::clamp(jointDragOffset_[i]+delta,-1000000.,1000000.);
            // Only the dragged coordinate changes. Returning to the start
            // also restores exact text (no rounding of authored precision).
            jointGeometryFields_[i]->text=delta==0.?jointDragText_[i]:numberText(offset);
            return;
        }
        if(!gizmoDrag_.active()) return;
        gizmoDrag_.move(mouse);showTransformFields(gizmoDrag_.preview);
    }
    void cancelGizmo() {
        if(jointPivotDrag_.active()) {
            jointPivotDrag_.cancel();
            for(int i=0;i<3;++i) jointGeometryFields_[i]->text=jointDragText_[i];
            return;
        }
        if(!gizmoDrag_.active()) return;
        gizmoDrag_.cancel();
        if(const auto* placement=selectedPlacement()) showTransformFields(placement->transform);
    }
    void finishGizmo() {
        if(jointPivotDrag_.active()) {
            jointPivotDrag_.cancel(); // release leaves a draft; Apply commits it
            return;
        }
        if(!gizmoDrag_.active()) return;
        const auto* placement=selectedPlacement();
        const auto preview=gizmoDrag_.preview;
        const auto id=gizmoDrag_.placement;
        const bool valid=placement && placement->id==id && !gizmo::changed(placement->transform,gizmoDrag_.start);
        gizmoDrag_.cancel();
        if(!valid || !gizmo::changed(preview,gizmoDrag_.start)) {
            if(placement) showTransformFields(placement->transform);
            return;
        }
        auto args=objectJson();args.obj["id"]=stringJson(id);
        const char* keys[]={"translation","rotation-degrees","scale"};
        for(int i=0;i<3;++i) {
            Json values;values.type=Json::Type::Array;
            for(double value:i==0?preview.translation:i==1?preview.rotationDegrees:preview.scale) {
                Json number;number.type=Json::Type::Number;number.number=value;values.arr.push_back(number);
            }
            args.obj[keys[i]]=std::move(values);
        }
        invoke("level_set_transform",args); // one validated undoable document edit
    }
    std::optional<math::Mat4> previewDelta(const std::string& id) const {
        if(!gizmoDrag_.active() || gizmoDrag_.placement!=id) return {};
        return gizmo::model(gizmoDrag_.preview)*gizmo::model(gizmoDrag_.start).inverse();
    }
    std::optional<std::string> pickPlacement(float x,float y) const {
        const auto projection=editProjection();
        if(!projection || !projection->viewport.contains(x,y)) return {};
        const auto ray=projection->ray({x,y});
        float nearest=editCamera_.camera().farPlane;
        std::optional<std::string> id;
        std::set<std::string> special;
        const auto consider=[&](const std::string& key,std::optional<float> hit) {
            if(hit && *hit<nearest) {nearest=*hit;id=key;}
        };
        for(const auto& prop:session_.periodProps()) {
            special.insert(prop.placement);
            auto bounds=gizmo::aabbHit(ray,prop.bounds.minimum,prop.bounds.maximum);
            if(bounds&&*bounds<nearest) consider(prop.placement,gizmo::meshHit(ray,prop.mesh,prop.model,nearest));
        }
        for(const auto& visual:session_.moduleProps()) {
            const auto known=moduleModels_.find(visual.model); // only what is drawn can be clicked
            if(known==moduleModels_.end() || !known->second.source) continue;
            special.insert(visual.placement);
            consider(visual.placement,gizmo::meshHit(ray,known->second.still,visualMatrix(visual),nearest));
        }
        for(const auto& object:session_.gameObjects()) {
            using fuhgame::runtime::PlayObjects;
            special.insert(object.placement);
            if(object.body) {
                const auto settings=PlayObjects::bodySettings(object);
                const auto centre=PlayObjects::bodyCenter(object);
                if(settings.shape==fuhgame::physics::BodyShape::Ball)
                    consider(object.placement,gizmo::sphereHit(ray,centre,settings.halfExtents.x));
                else consider(object.placement,gizmo::orientedBoxHit(ray,centre,settings.halfExtents,PlayObjects::bodyOrientation(object)));
            }
            if(object.trigger) {
                // A turned zone is picked as the turned box the game tests.
                if(const auto shape=PlayObjects::triggerShape(object))
                    consider(object.placement,gizmo::orientedBoxHit(ray,shape->center,shape->halfExtents,shape->orientation));
                else {
                    const auto bounds=PlayObjects::triggerBounds(object);
                    consider(object.placement,gizmo::aabbHit(ray,bounds.minimum,bounds.maximum));
                }
            }
        }
        for(const auto& placement:session_.placements()) {
            const auto* anchor=session_.anchor(placement.id);
            if(!anchor || special.count(placement.id)) continue;
            const auto visit=[&](const auto& self,const auto& node,const math::Mat4& parent)->void {
                const auto model=parent*node.localMatrix();
                consider(placement.id,gizmo::boxHit(ray,model));
                for(const auto& child:node.children()) self(self,*child,model);
            };
            for(const auto& child:anchor->children()) visit(visit,*child,anchor->localMatrix());
        }
        // Ground and static dungeon walls may obscure an editable placement.
        // Generated decorations are not themselves selectable level placements.
        if(id) {
            if(const auto ground=pick(x,y);ground && math::length(*ground-ray.origin)+.01f<nearest) return {};
            if(shownDungeon_ && (gizmo::meshHit(ray,shownDungeon_->level.walls,math::Mat4{},nearest) ||
                                 gizmo::meshHit(ray,shownDungeon_->level.trim,math::Mat4{},nearest))) return {};
        }
        return id;
    }

    editor_camera::Home overviewCamera() const {
        editor_camera::Home home;
        if (shownDungeon_) {
            const auto& bounds = shownDungeon_->level.bounds;
            const float extent = std::max(1.f, worldExtent_);
            home.target = {(bounds.minimum.x+bounds.maximum.x)*0.5f, 0.f,
                           (bounds.minimum.z+bounds.maximum.z)*0.5f};
            home.position = home.target + math::Vec3{0.45f*extent, 0.85f*extent, 0.6f*extent};
            home.farPlane = extent*4.f;
        } else if (shownWorld_) {
            const float extent = std::max(1.f, worldExtent_);
            home.target = {0, shownWorld_->heightAt(0.f, 0.f), 0};
            home.position = home.target + math::Vec3{0.42f*extent, 0.5f*extent, 0.62f*extent};
            home.nearPlane = std::max(0.1f, extent*0.002f);
            home.farPlane = extent*4.f;
        }
        return home;
    }

    /// Approximate the object's framing from placement scale. Actual mesh
    /// bounds can replace this estimate once imported assets are previewed.
    void focusSelected() {
        for (const auto& placement : session_.placements()) {
            if (placement.id != session_.selection()) continue;
            const auto& transform = placement.transform;
            float radius = std::max({std::abs(float(transform.scale[0])),
                std::abs(float(transform.scale[1])), std::abs(float(transform.scale[2])), 0.25f});
            for (const auto& visual : session_.moduleProps())
                if (const auto& model = moduleModel(visual.model); visual.placement == placement.id && model.source)
                    radius = std::max(radius, math::length(model.high - model.low) * 0.5f);
            editCamera_.focus({float(transform.translation[0]), float(transform.translation[1])+radius*0.5f,
                               float(transform.translation[2])}, radius);
            break;
        }
    }

    void updateCameraControls() {
        const bool enabled = !session_.play().running() && !help_->visible;
        const bool navigable = enabled || (strategic() && !help_->visible);
        if (!navigable) view_->cancelGesture();
        view_->navigationEnabled = navigable;
        for (auto* control : {resetView_, focusView_, zoomIn_, zoomOut_})
            control->visible = enabled && !questPanel_.visible() && (!scenes_.visible() || scenes_.freeCamera);
        focusView_->enabled = !stageOpen() && !session_.selection().empty();
    }
    std::vector<std::string> assetIds_; ///< per asset row; empty = not draggable (world data)
    std::optional<fuhgl::FirstPersonCamera> lastCamera_;
    std::pair<int, int> viewportPixels() const {
        return {std::max(1, int(std::lround(view_->rect.w * uiRoot.scale))),
                std::max(1, int(std::lround(view_->rect.h * uiRoot.scale)))};
    }
    std::optional<math::Vec3> dragPoint_;

    static std::string pointText(const math::Vec3& p) {
        std::ostringstream out; out << std::fixed << std::setprecision(2) << p.x << ", " << p.y << ", " << p.z; return out.str();
    }
    /// Ground point under a UI position in the viewport: the geo heightfield
    /// (ray march plus bisection) or the y = 0 editor floor.
    std::optional<math::Vec3> pick(float x, float y) const {
        if (stageOpen() || !view_ || !view_->effectivelyEnabled() || !view_->abs.contains(x, y) || !lastCamera_) return std::nullopt;
        // Resize events can precede a click in the same poll, before the next
        // 3D render. Reproject the last visible camera using the new aspect.
        const auto [pixelWidth, pixelHeight] = viewportPixels();
        const float aspect = float(pixelWidth) / pixelHeight;
        auto pickingCamera = editCamera_.ready() && !session_.play().running() ? editCamera_.camera() : *lastCamera_;
        pickingCamera.fovY = editor_window::fitVerticalFov(pickingCamera.fovY, aspect);
        const auto viewProj = pickingCamera.viewProj(aspect);
        const float farPlane = pickingCamera.farPlane;
        const auto ray = math::rayFromScreen(viewProj, x - view_->abs.x, y - view_->abs.y, view_->abs.w, view_->abs.h);
        if (!shownWorld_) {
            if (ray.dir.y > -1e-4f) return std::nullopt;
            const float t = -ray.origin.y / ray.dir.y;
            if (t < 0.f || t > farPlane) return std::nullopt;
            return ray.origin + ray.dir * t;
        }
        const auto& world = *shownWorld_;
        const float hx = world.sizeX*0.5f, hz = world.sizeZ*0.5f;
        auto inside = [&](const math::Vec3& p) { return std::abs(p.x) <= hx && std::abs(p.z) <= hz; };
        auto above = [&](float t) { const auto p = ray.origin + ray.dir*t; return p.y - world.heightAt(p.x, p.z); };
        const float step = std::max(0.25f, worldExtent_/1024.f);
        float previous = 0.f;
        for (float t = step; t <= farPlane; t += step) {
            const auto p = ray.origin + ray.dir*t;
            if (!inside(p)) { previous = t; continue; }
            if (above(t) <= 0.f) {
                float lo = previous, hi = t;
                for (int i = 0; i < 24; ++i) { const float mid = 0.5f*(lo+hi); (above(mid) > 0.f ? lo : hi) = mid; }
                auto hit = ray.origin + ray.dir*hi;
                hit.y = world.heightAt(hit.x, hit.z);
                return hit;
            }
            previous = t;
        }
        return std::nullopt;
    }
    ui::LineEdit *consoleInput_ = nullptr, *fields_[9]{};
    bool refreshing_ = false, runningInput_ = false, fromConsole_ = false;

    static void addNodes(const fuhglgraphics::scene::Node& node, const math::Mat4& parent,
                         const fuhgl::render::Mesh* mesh, std::vector<fuhgl::render::DrawItem>& draws) {
        const auto model = parent * node.localMatrix();
        draws.push_back({mesh,nullptr,model});
        for (const auto& child : node.children()) addNodes(*child,model,mesh,draws);
    }
    ui::Panel& panel(ui::Rect rect, const std::string& title) {
        auto& p = uiRoot.root.add<editor_style::Panel>(); p.rect = rect; p.title = title; p.titleBarHeight = 25; p.padding = 8; p.clipContent = true; return p;
    }
    static ui::Label& addLabel(ui::Container& p, ui::Rect rect, const std::string& text, float scale = 1.25f) {
        auto& label = p.add<editor_style::Label>(); label.rect = rect; label.text = text; label.fontScale = scale; return label;
    }
    static ui::Button& button(ui::Container& p, ui::Rect rect, const std::string& text, std::function<void()> callback) {
        auto& b = p.add<editor_style::Button>(); b.rect = rect; b.text = text; b.role = editor_style::roleFor(text); b.clicked.connect(std::move(callback)); return b;
    }
    void report(const std::string& line, bool ok, const Json& result, const std::string& error) {
        const auto name = line.substr(0,line.find(' '));
        std::string detail = ok ? io::writeJson(result,2) : error;
        if (ok && name == "level_set_transform") {
            // Concise confirmation fits the console without losing precision
            // in the actual document or the machine-readable stdout result.
            detail = "Placement: " + result.at("id").str;
            for (const auto* key : {"translation","rotation-degrees","scale"}) {
                const auto& values = result.at(key);
                detail += (std::string(key) == "translation" ? "  |  " : "\n") + std::string(key) + ": " + numberText(values[0].number) + ", " +
                    numberText(values[1].number) + ", " + numberText(values[2].number);
            }
        }
        consoleOutput_->clear();
        if (fromConsole_) consoleOutput_->text = (ok ? "OK > " : "FEHLER > ") + name + "\n" + detail;
        else say(ok ? friendly(name, result) : "Das ging nicht: " + error);
        std::cout << (ok ? "OK " : "ERROR ") << line << ": " << (ok ? io::writeJson(result,0) : error) << '\n';
    }
    /// Plain-language confirmation of a UI action (the console shows raw JSON).
    std::string friendly(const std::string& name, const Json& result) const {
        if (name == "audio_set" || name == "audio_import") return "Klang " + result.at("name").str + " gespeichert. Das gilt ab dem nächsten Spielstart.";
        if (name == "audio_delete") return "Klang " + result.at("name").str + " entfernt. Die Dateien bleiben im Projektordner.";
        if (name == "audio_generate") return "Neuer Klang: " + numberText(result.at("seconds").number) + " Sekunden, gespeichert.";
        if (name == "audio_play") return "Du hörst: " + result.at("file").str + (result.at("output").str == "null" ? " (kein Lautsprecher gefunden)" : "");
        if (name == "audio_stop") return "Stille.";
        if (name == "mesh_set") return "Mesh " + result.at("id").str + " geändert. Das gilt überall im Spiel.";
        if (name == "mesh_reset") return "Mesh " + result.at("id").str + " ist wieder wie am Anfang.";
        if (name == "mesh_remove") return "Mesh " + result.at("id").str + " entfernt. Die Datei bleibt im Projektordner.";
        if (name == "mesh_place") return "Mesh hingestellt: " + result.at("placement").str + ". Im Reiter \"Objekt\" kannst du es verschieben.";
        if (name == "mesh_import") return importText(result);
        if (name == "prop_set_detail") return "Jetzt " + numberText(result.at("triangles").number) + " von " +
            numberText(result.at("fullTriangles").number) + " Dreiecken. Rückgängig holt alle zurück.";
        if (name == "native_set_field") return result.at("value").isNull() ? "Bausteinwert wiederhergestellt." : "Modulwert übernommen. Spiele zum Testen.";
        if (name == "body_set_collider") return result.at("collider").isNull() ? "Bausteinform wiederhergestellt." : "Kollisionsform übernommen. Spiele zum Testen.";
        if (name == "body_set_properties") return result.at("properties").isNull() ? "Bausteinwerte wiederhergestellt." : "Physik geändert - nur für diesen Körper. Drück Spielen und probiere es aus.";
        if (name == "joint_create") return "Verbunden! Drück Spielen und probiere es aus.";
        if (name == "joint_set_servo") return "Ziel und Regeln geändert. Speichern sichert das Level.";
        if (name == "game_joint_servo") return "Ziel im Spiel geändert.";
        if (name == "joint_set_motor" || name == "joint_set_slider_motor") return "Motor geändert! Drück Spielen und probiere es aus.";
        if (name == "game_joint_motor" || name == "game_joint_slider_motor") return "Motor im Spiel geändert.";
        if (name == "joint_delete") return "Verbindung gelöst. Beide Bausteine bleiben da.";
        if (name == "npc_create")
            return gamePlacedName_.empty() ? "Figur angelegt: " + result.at("asset").str + "."
                : gamePlacedName_ + " hingestellt. Unter \"Spielregeln\" sagst du, was beim Berühren passiert.";
        if (name == "body_create" || name == "trigger_create")
            return gamePlacedName_.empty() ? "Baustein angelegt: " + result.at("asset").str + "."
                : gamePlacedName_ + " hingestellt. Drück \"Spielen\" und schau, was passiert!";
        if (name == "prop_create") return thingPlacedName_.empty() ? "Ding angelegt: " + result.at("asset").str + "."
            : thingPlacedName_ + " hingestellt. Im Reiter \"Objekt\" kannst du es verschieben und drehen.";
        if (name == "level_place") return "Baustein gesetzt: " + session_.selection() + ". Rechts kannst du ihn verschieben und drehen.";
        if (name == "level_set_transform") return "Objekt " + result.at("id").str + " geändert.";
        if (name == "level_duplicate") return "Kopie erstellt: " + session_.selection() + ".";
        if (name == "level_delete") return "Objekt gelöscht. \"Rückgängig\" holt es zurück.";
        if (name == "level_snap_to_ground") return "Objekt steht jetzt auf dem Boden.";
        if (name == "level_select") return "Ausgewählt: " + session_.selection() + ".";
        if (name == "world_set_dungeon") {
            const auto dropped = result.contains("overridesDropped") ? result.at("overridesDropped").number : 0.0;
            return dropped > 0 ? "Neuer Dungeon gebaut. Die Raum-Änderungen passten nicht mehr und wurden entfernt."
                               : "Dungeon gebaut. Klick in der 3D-Ansicht auf einen Raum, um ihn zu ändern.";
        }
        if (name == "world_clear") return "Welt entfernt. Deine Objekte sind noch da.";
        if (name == "level_set_camera") return "Start-Kamera gespeichert. Beim nächsten \"Spielen\" startet das Level so.";
        if (name == "dungeon_room_override") return "Raum geändert.";
        if (name == "dungeon_spawn_rules") return "Regeln gespeichert. Die lila Pfosten zeigen, wo etwas erscheint.";
        if (name == "command_undo") return "Rückgängig gemacht.";
        if (name == "command_redo") return "Wiederholt.";
        if (name == "effect_create") return "Vorlage als neues Rezept angelegt. Projekt speichern.";
        if (name == "effect_asset_import") return (result.at("added").asBool() ? "Datei geholt: " : "Die Datei ist schon im Projekt: ") + result.at("asset").str + ".";
        if (name == "effect_open") return "Effekt geöffnet: " + result.at("asset").str;
        if (name == "effect_add_layer" || name == "effect_remove_layer" || name == "effect_move_layer") return "Schichtliste geändert. Effekt speichern, um die Änderung zu behalten.";
        if (name == "quest_create") return "Quest-Vorlage angelegt. Projektregistrierung speichern.";
        if (name == "quest_open") return "Quest geöffnet: " + result.at("asset").str;
        if (name == "quest_batch") return "Quest-Graph geändert. Quest Save speichert den Entwurf.";
        if (name == "quest_validate") return "Quest-Graph gültig: " + result.at("id").str;
        if (name == "cinematic_open") return "Szene geöffnet. Leertaste spielt ab, Ziehen verschiebt, das Mausrad vergrößert die Zeitachse.";
        if (name == "cinematic_edit") return "Szene geändert.";
        if (name == "cinematic_undo") return "Änderung an der Szene rückgängig gemacht.";
        if (name == "cinematic_redo") return "Änderung an der Szene wiederholt.";
        if (name == "cinematic_save") return "Szene gespeichert.";
        if (name == "cinematic_close") return "Szene geschlossen.";
        if (name == "cinematic_create") return "Szene angelegt.";
        if (name == "quest_undo") return "Quest-Änderung rückgängig gemacht.";
        if (name == "quest_redo") return "Quest-Änderung wiederholt.";
        if (name == "quest_save") return "Quest gespeichert.";
        if (name == "quest_close") return "Quest geschlossen.";
        if (name == "effect_set_timeline") return "Dauer und Wiederholung geändert. Zeitfenster bleiben unverändert.";
        if (name == "effect_patch_layer") return "Schicht geändert. Effekt speichern, um die Änderung im Spiel zu sehen.";
        if (name == "effect_undo") return "Effektänderung rückgängig gemacht.";
        if (name == "effect_redo") return "Effektänderung wiederholt.";
        if (name == "effect_save") return "Effekt gespeichert. Starte zum Testen eine neue Play-Sitzung.";
        if (name == "effect_close") return "Effekt geschlossen.";
        if (name == "project_save") return "Gespeichert.";
        if (name == "project_export")
            return "Fertig! Dein Spiel liegt in " + result.at("folder").asString() + ". Gib den ganzen Ordner weiter: "
                   "start.sh (Linux/macOS) oder start.bat (Windows) startet es.";
        if (name == "game_play" || name == "game_step") return "Spiel läuft! Laufen: WASD oder Pfeile, Springen: Leertaste, Tür: E, Kamera: C. Ende mit \"Stopp\".";
        if (name == "game_stop") return "Spiel beendet. Am Level hat sich nichts verändert.";
        if (name == "game_pause") return session_.play().paused() ? "Pause." : "Weiter geht's.";
        return "Erledigt: " + name;
    }
    void say(const std::string& text) { consoleOutput_->text = wrapText(text, 62); }
    bool invoke(const std::string& name, const Json& args) {
        if(gizmoDrag_.active() || jointPivotDrag_.active()) view_->cancelGesture();
        Json result; std::string error;
        const bool ok = session_.call(name,args,result,error);
        report(name,ok,result,error); refresh(); return ok;
    }
    void executeInput() {
        if (runningInput_ || consoleInput_->text.get().empty()) return;
        runningInput_ = true; fromConsole_ = true;
        const auto line = consoleInput_->text.get(); consoleInput_->text = std::string{};
        command(line); runningInput_ = false; fromConsole_ = false;
    }
    void refresh() {
        refreshing_ = true;
        undo_->enabled = session_.canUndo(); redo_->enabled = session_.canRedo();
        play_->text = session_.play().running() ? "Stopp" : "Spielen";
        play_->enabled = session_.play().running() || !session_.level().world || session_.world() || session_.dungeon();
        pause_->enabled = session_.play().running();
        pause_->text = session_.play().paused() ? "Weiter" : "Pause";
        if (levelCamera_) levelCamera_->selected = int(session_.level().camera);
        if (session_.play().running() && !wasPlaying_) cameraMode_ = int(session_.level().camera);
        wasPlaying_ = session_.play().running();
        if (!wasPlaying_) {breaksShown_ = messagesShown_ = 0;debugRay_.reset();}
        apply_->enabled = duplicate_->enabled = delete_->enabled = !session_.selection().empty();
        snap_->enabled = !session_.selection().empty() && (session_.world() || session_.dungeon());
        refreshGenerator();
        refreshJoints();
        refreshJointGeometry();
        refreshServos();
        refreshBreaks();
        refreshPhysics();
        refreshNative();
        refreshDetail();
        if (meshTab_->visible || marksOpen()) refreshMeshTab();
        if (soundTab_->visible) refreshSoundTab();
        if (predicateTab_->visible || factTab_->visible) returnToCondition();
        if (questTab_->visible || conditionTab_->visible || questPanel_.visible()) refreshQuestTab();
        if (overviewTab_->visible) refreshOverview();
        scenes_.refresh(!session_.play().running());
        if (conditionTab_->visible) refreshConditionTab();
        refreshLogic();
        if (effectTab_->visible || effectStructureTab_->visible || effectTimelineTab_->visible || effectCurveTab_->visible || effectBurstTab_->visible || effectRibbonTab_->visible || effectReferenceTab_->visible) refreshEffectTab();
        Json info; std::string error;
        assets_->items.clear(); assetIds_.clear();
        const auto& world = session_.level().world;
        if (session_.call("project_info", objectJson(), info, error))
            for (const auto& asset : info.at("assets").arr) {
                const auto& id = asset.at("id").str;
                const bool worldData = world && (id == world->heightmapAssetId || id == world->featuresAssetId);
                assets_->items.push_back(worldData ? id + " (Welt-Daten)" : asset.at("present").asBool() ? id : id + " (Datei fehlt!)");
                assetIds_.push_back(worldData || !asset.at("present").asBool() ? std::string{} : id);
            }
        headerBase_ = session_.manifest().name + " - Level " + session_.level().id +
            (session_.play().running() ? (session_.play().paused() ? " - PAUSE" : " - SPIEL LÄUFT")
                                       : session_.dirty() ? " - nicht gespeichert" : " - gespeichert");
        header_->text = headerBase_;
        sceneList_->items.clear(); int selectedIndex = -1;
        const fuhgame::project::LevelPlacement* selectedPlacement = nullptr;
        for (const auto& placement : session_.placements()) {
            if (placement.id == session_.selection()) { selectedIndex = static_cast<int>(sceneList_->items.size()); selectedPlacement = &placement; }
            sceneList_->items.push_back(placement.id + (placement.id == placement.prefabAssetId ? "" : "  (" + placement.prefabAssetId + ")"));
        }
        sceneList_->selected = selectedIndex;
        entities_->items = session_.entityIds(session_.selection());
        selectedLabel_->text = selectedPlacement ? selectedPlacement->id : "Nichts ausgewählt";
        selectedLabel_->tooltip = selectedPlacement ? selectedPlacement->id : "";
        prefabLabel_->text = selectedPlacement ? "Baustein: " + selectedPlacement->prefabAssetId : "Wähle links ein Objekt aus.";
        for (int i = 0; i < 9; ++i) {
            fields_[i]->enabled = selectedPlacement != nullptr;
            if (!selectedPlacement) fields_[i]->text = std::string{};
            else {
                const auto& t = selectedPlacement->transform;
                const auto& values = i < 3 ? t.translation : i < 6 ? t.rotationDegrees : t.scale;
                fields_[i]->text = numberText(values[i%3]);
            }
        }
        updateCameraControls();
        updateTools();
        refreshing_ = false;
    }
    void selectionCommand(const char* tool) {
        if (session_.selection().empty()) return;
        auto args = objectJson(); args.obj["id"] = stringJson(session_.selection());
        invoke(tool,args);
    }
    void applyTransform() {
        if (session_.selection().empty()) return;
        auto args = objectJson(); args.obj["id"] = stringJson(session_.selection());
        const char* keys[] = {"translation","rotation-degrees","scale"};
        for (int group = 0; group < 3; ++group) {
            Json vector; vector.type = Json::Type::Array;
            for (int axis = 0; axis < 3; ++axis) {
                Json value; const auto& input = fields_[group*3+axis]->text.get();
                if (!io::parseJson(input,value) || !value.isNumber()) {
                    say("Bitte in alle neun Felder Zahlen eintragen (z. B. 1.5)."); return;
                }
                vector.arr.push_back(value);
            }
            args.obj[keys[group]] = std::move(vector);
        }
        invoke("level_set_transform",args);
    }
};

/// Save the actual rendered composition (bottom-origin GL -> top-origin PPM).
bool capture(const Target& screen, const std::string& path) {
    screen.framebuffer.bind();
    const int width = screen.framebuffer.width(), height = screen.framebuffer.height();
    std::vector<unsigned char> data(std::size_t(width)*height*4);
    gl::readPixels(0,0,width,height,gl::GL_RGBA,gl::GL_UNSIGNED_BYTE,data.data());
    std::ofstream file(path,std::ios::binary);
    file << "P6\n" << width << " " << height << "\n255\n";
    for (int y = height-1; y >= 0; --y)
        for (int x = 0; x < width; ++x) file.write(reinterpret_cast<const char*>(&data[(y*width+x)*4]),3);
    return bool(file);
}

/// First screen without a project argument: create a project from a template
/// or open one found next to the editor (folder and its "examples").
class StartScreen {
public:
    explicit StartScreen(fs::path base) : base_(std::move(base)) {}
    ui::UiRoot uiRoot;
    fs::path chosen; ///< set when a project was created or picked
    bool created = false;
    bool init() {
        if (!uiRoot.create()) return false;
        uiRoot.theme = editor_style::theme();
        uiRoot.root.padding = 0;
        uiRoot.root.background = editor_style::canvas;
        content_ = &uiRoot.root.add<ui::Container>();
        content_->padding = 0;
        title_ = &label(*content_,{40,30,600,30},"FuhGame Editor",2.5f);
        intro_ = &label(*content_,{40,76,900,22},"Willkommen! Lege ein neues Spiel an oder öffne ein vorhandenes.",1.25f);

        auto& create = panel({40,120,500,470},"NEUES PROJEKT"); createPanel_ = &create;
        label(create,{0,0,460,20},"1. Wie soll dein Spiel heißen?",1.25f);
        name_ = &create.add<ui::LineEdit>(); name_->rect = {0,28,460,32}; name_->maxLength = 64;
        name_->text = std::string("Mein Spiel"); name_->selectAllOnFocus = true;
        name_->tooltip = "Der Name steht oben im Editor. Der Ordner bekommt einen passenden Namen.";
        label(create,{0,84,460,20},"2. Womit möchtest du anfangen?",1.25f);
        empty_ = &create.add<ui::Checkbox>(); empty_->rect = {0,114,460,28}; empty_->label = "Leer";
        empty_->tooltip = "Eine flache Fläche. Du stellst alles selbst hin.";
        dungeon_ = &create.add<ui::Checkbox>(); dungeon_->rect = {0,176,460,28}; dungeon_->label = "Dungeon";
        dungeon_->tooltip = "Ein fertiger Dungeon mit Räumen, Türen und Möbeln. Du kannst ihn danach ändern.";
        label(create,{30,144,430,18},"Eine flache Fläche zum Selberbauen.",1.f).color = {0.62f,0.68f,0.75f,1.f};
        label(create,{30,206,430,18},"Räume, Gänge, Türen und Möbel sind schon da.",1.f).color = {0.62f,0.68f,0.75f,1.f};
        empty_->checked = true;
        empty_->toggled.connect([this]{ dungeon_->checked = !empty_->checked.get(); updateFolder(); });
        dungeon_->toggled.connect([this]{ empty_->checked = !dungeon_->checked.get(); updateFolder(); });
        label(create,{0,246,460,20},"3. Hier wird es gespeichert:",1.25f);
        folder_ = &label(create,{0,274,460,40},"",1.f);
        folder_->wrap = true;
        name_->text.onChanged().connect([this]{ updateFolder(); });
        auto& make = button(create,{0,340,460,40},"Anlegen und öffnen",[this]{ createProject(); });
        make.tooltip = "Legt den Ordner mit allem Nötigen an und öffnet den Editor";

        auto& open = panel({580,120,500,470},"PROJEKT ÖFFNEN"); openPanel_ = &open;
        label(open,{0,0,460,20},"Klick ein Projekt an:",1.25f);
        list_ = &open.add<ui::ListBox>(); list_->rect = {0,28,460,320}; list_->itemHeight = 26; list_->fontScale = 1.f;
        for (const auto& folder : {base_, base_ / "examples"})
            for (const auto& project : fuhgame::project::findProjects(folder)) {
                projects_.push_back(project);
                auto relative = project.lexically_relative(base_).generic_string();
                fuhgame::project::Manifest manifest; std::string error;
                list_->items.push_back(fuhgame::project::loadManifest(project, manifest, error)
                    ? manifest.name + "  (" + relative + ")" : relative);
            }
        if (!projects_.empty()) list_->selected = 0;
        auto& go = button(open,{0,360,460,40},"Öffnen",[this]{
            const int index = list_->selected.get();
            if (index >= 0 && index < int(projects_.size())) chosen = projects_[std::size_t(index)];
            else message_->text = std::string("Wähle zuerst ein Projekt in der Liste aus.");
        });
        go.tooltip = "Öffnet das ausgewählte Projekt im Editor";
        go.enabled = !projects_.empty();
        if (projects_.empty()) label(open,{0,60,460,20},"Hier gibt es noch keine Projekte.",1.f);
        message_ = &label(*content_,{40,610,1040,40},"",1.25f);
        message_->color = {0.98f,0.67f,0.23f,1.f};
        editor_style::adaptPanel(create, uiRoot);
        editor_style::adaptPanel(open, uiRoot);
        updateFolder();
        return true;
    }
    bool click(editor_window::Input& input, const std::string& caption) { return clickCaption(uiRoot, input, caption); }
    void setName(const std::string& name) { name_->text = name; }
    void relayout() {
        const float extraWidth = std::clamp(uiRoot.logicalWidth()-width, 0.f, 440.f);
        const float extraHeight = std::clamp(uiRoot.logicalHeight()-height, 0.f, 180.f);
        const float contentWidth = width+extraWidth, contentHeight = height+extraHeight;
        content_->rect = {std::max(0.f, (uiRoot.logicalWidth()-contentWidth)*0.5f),
                          std::max(0.f, (uiRoot.logicalHeight()-contentHeight)*0.5f),
                          contentWidth, contentHeight};
        createPanel_->rect.w = openPanel_->rect.w = 500 + extraWidth*0.5f;
        createPanel_->rect.h = openPanel_->rect.h = 470 + extraHeight;
        openPanel_->rect.x = 580 + extraWidth*0.5f;
        message_->rect = {40,610+extraHeight,1040+extraWidth,40};
        title_->fontScale = editor_style::typography(2.5f, uiRoot.scale);
        intro_->fontScale = message_->fontScale = editor_style::typography(1.25f, uiRoot.scale);
        intro_->rect.w = 900+extraWidth;
        uiRoot.theme.fontScale = editor_style::typography(1.25f, uiRoot.scale);
        createPanel_->fontScale = openPanel_->fontScale = uiRoot.theme.fontScale;
    }
    void frame(const editor_window::Geometry& geometry, const Target* screen, float dt) {
        const int w = geometry.framebufferWidth, h = geometry.framebufferHeight;
        geometry.apply(uiRoot);
        relayout();
        if (screen) screen->framebuffer.bind(); else fuhgl::Framebuffer::unbind();
        gl::viewport(0,0,w,h); gl::clearColor(0.075f,0.09f,0.12f,1);
        gl::clear(gl::ClearBit::Color | gl::ClearBit::Depth);
        uiRoot.update(dt); uiRoot.render();
    }
private:
    fs::path folderFor() const { return base_ / fuhgame::project::projectIdFromName(name_->text.get()); }
    void updateFolder() {
        const auto id = fuhgame::project::projectIdFromName(name_->text.get());
        // Short form "Ordner/projekt" (the full path is in the tooltip).
        const auto base = fs::absolute(base_).lexically_normal();
        const auto shown = base.filename().empty() ? base.parent_path().filename() : base.filename();
        folder_->text = id.empty() ? std::string("(Der Name braucht mindestens einen Buchstaben.)")
                                   : "Ordner: " + (shown / id).generic_string();
        folder_->tooltip = folderFor().string();
    }
    void createProject() {
        const auto id = fuhgame::project::projectIdFromName(name_->text.get());
        if (id.empty()) { message_->text = std::string("Der Name braucht mindestens einen Buchstaben oder eine Zahl."); return; }
        const auto folder = folderFor();
        std::error_code ec;
        if (fs::exists(folder / "project.json", ec)) {
            message_->text = "Ein Projekt \"" + id + "\" gibt es schon. Öffne es rechts oder nimm einen anderen Namen.";
            return;
        }
        std::string error;
        const auto kind = dungeon_->checked.get() ? fuhgame::project::ProjectTemplate::Dungeon : fuhgame::project::ProjectTemplate::Empty;
        if (!fuhgame::project::createProject(folder, name_->text.get(), kind,
                                                 fuhgame::buildInfo().engineVersion, error)) {
            message_->text = "Das ging nicht: " + error; return;
        }
        chosen = folder; created = true;
    }
    ui::Panel& panel(ui::Rect rect, const std::string& title) {
        auto& p = content_->add<editor_style::Panel>(); p.rect = rect; p.title = title; p.titleBarHeight = 25; p.padding = 16; p.clipContent = true; return p;
    }
    static ui::Label& label(ui::Container& p, ui::Rect rect, const std::string& text, float scale) {
        auto& l = p.add<editor_style::Label>(); l.rect = rect; l.text = text; l.fontScale = scale; return l;
    }
    static ui::Button& button(ui::Container& p, ui::Rect rect, const std::string& text, std::function<void()> callback) {
        auto& b = p.add<editor_style::Button>(); b.rect = rect; b.text = text; b.role = editor_style::roleFor(text); b.clicked.connect(std::move(callback)); return b;
    }
    fs::path base_;
    ui::Container* content_ = nullptr;
    ui::Panel *createPanel_ = nullptr, *openPanel_ = nullptr;
    ui::Label *title_ = nullptr, *intro_ = nullptr;
    std::vector<fs::path> projects_;
    ui::LineEdit* name_ = nullptr;
    ui::Checkbox *empty_ = nullptr, *dungeon_ = nullptr;
    ui::Label *folder_ = nullptr, *message_ = nullptr;
    ui::ListBox* list_ = nullptr;
};
} // namespace

int fuhgame::host::runEditor(int argc, char** argv, project::NativeModuleCatalog modules) {
    ed::Session session(std::move(modules)); std::string error;
    session.setGeoFetcher(ed::defaultGeoFetcher());
    session.setGeoResolver(ed::defaultGeoResolver());
    {
        // The player and the licence texts are built next to the editor.
        const auto folder = fuhgame::project::executablePath(argv[0]).parent_path();
#ifdef _WIN32
        session.setExportSettings({folder / "fuhgame_player.exe", folder / "licenses"});
#else
        session.setExportSettings({folder / "fuhgame_player", folder / "licenses"});
#endif
    }
    if (argc >= 2 && std::string(argv[1]) == "--mcp") {
        const bool imported = argc == 4 && std::string(argv[3]) == "--effect-cache";
        if ((argc != 3 && !imported) || !session.open(argv[2],error)) { std::cerr << error << '\n'; return 2; }
        session.play().setUseImportedEffectCache(imported);
        ed::serveMcp(session,std::cin,std::cout); return 0;
    }
    session.play().setAudio(true); // the window plays "audio.source" sounds (MCP stays silent)
    if (argc >= 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        std::cerr << "Usage: fuhgame_editor [PROJECT_DIR] [--new FOLDER [--name NAME] [--template leer|dungeon]] [--projects DIR]\n"
                     "       [--effect-cache] [--size WIDTH HEIGHT] [--screenshot FILE.ppm] [--console 'tool {json}'] [--drag ASSET X Y] [--generator] [--click LABEL]\n"
                     "       [--room N] [--rule N] [--view-click X Y] [--view-orbit DX DY] [--view-pan DX DY] [--view-zoom STEPS]\n"
                     "       [--joint-select first|second|kind|axis|pivot|motor|servo-joint|servo-trigger|servo-phase ROW] [--joint-offset X|Y|Z VALUE] [--servo-value target|speed|effort|rule VALUE] [--spring-value stiffness|damping|equilibrium VALUE] [--break-value force|torque VALUE] [--body-value mass|bounce|friction VALUE]\n"
                     "       [--effect-asset ID] [--effect-layer ID] [--effect-reference ID] [--effect-layer-id ID] [--effect-value intensity|size|rate VALUE] [--effect-time duration|start|end|seek VALUE] [--effect-curve progress|factor|seek VALUE] [--effect-burst seconds|count|seek VALUE] [--effect-ribbon x|y|z|width|seek VALUE] (screenshot only)\n"
                     "       [--scene ID] [--scene-time MS] [--scene-drag PATH MS] [--scene-end PATH MS] [--scene-track NAME] [--scene-field NAME] [--scene-value VALUE] [--scene-name ID] (screenshot only)\n"
                     "       [--object-click ID] [--gizmo-drag X|Y|Z|Alle AMOUNT] [--gizmo-cancel X|Y|Z|Alle AMOUNT]  OR  --mcp PROJECT_DIR [--effect-cache]\n"
                     "       [--resize-from WINDOW_W WINDOW_H FRAMEBUFFER_W FRAMEBUFFER_H] (repeatable, screenshot only)\n"
                     "Without PROJECT_DIR the start screen creates or opens a project.\n";
        return 0;
    }
    std::string screenshot, project, newFolder, newName, templateName = "leer", startName;
    fs::path projectsDir = fs::current_path();
    std::vector<std::string> commands, startClicks;
    struct Drag { std::string asset; float x, y; };
    std::vector<Drag> drags;
    struct Action { int kind; std::string text; float x = 0, y = 0; }; // 0 click, 1 room, 2 viewport, 3 rule, 4 orbit, 5 pan, 6 zoom
    std::vector<Action> clicks;
    bool generator = false, createdProject = false;
    int outputWidth = width, outputHeight = height;
    std::vector<editor_window::Geometry> resizeSequence;
    const auto parseDimension = [](const char* text, int& dimension) {
        char* end = nullptr;
        const long value = std::strtol(text, &end, 10);
        if (end == text || *end != '\0' || value < 1 || value > 8192) return false;
        dimension = int(value);
        return true;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--screenshot" && i+1 < argc) screenshot = argv[++i];
        else if (arg == "--effect-cache") session.play().setUseImportedEffectCache(true);
        else if (arg == "--no-effect-assets") session.play().setEffectAssets(false);
        else if (arg == "--size" && i+2 < argc) {
            if (!parseDimension(argv[i+1], outputWidth) || !parseDimension(argv[i+2], outputHeight)) {
                std::cerr << "--size requires width and height in 1..8192\n"; return 2;
            }
            i += 2;
        }
        else if (arg == "--resize-from" && i+4 < argc) {
            editor_window::Geometry geometry;
            if (!parseDimension(argv[i+1], geometry.windowWidth) ||
                !parseDimension(argv[i+2], geometry.windowHeight) ||
                !parseDimension(argv[i+3], geometry.framebufferWidth) ||
                !parseDimension(argv[i+4], geometry.framebufferHeight)) {
                std::cerr << "--resize-from requires four dimensions in 1..8192\n"; return 2;
            }
            resizeSequence.push_back(geometry);
            i += 4;
        }
        else if (arg == "--console" && i+1 < argc) commands.push_back(argv[++i]);
        else if (arg == "--generator") generator = true;
        else if (arg == "--click" && i+1 < argc) clicks.push_back({0, argv[++i]});
        else if (arg == "--room" && i+1 < argc) clicks.push_back({1, argv[++i]});
        else if (arg == "--rule" && i+1 < argc) clicks.push_back({3, argv[++i]});
        else if (arg == "--view-click" && i+2 < argc) {
            clicks.push_back({2, {}, std::strtof(argv[i+1], nullptr), std::strtof(argv[i+2], nullptr)}); i += 2;
        }
        else if ((arg == "--view-orbit" || arg == "--view-pan") && i+2 < argc) {
            clicks.push_back({arg == "--view-orbit" ? 4 : 5, {}, std::strtof(argv[i+1], nullptr),
                              std::strtof(argv[i+2], nullptr)}); i += 2;
        }
        else if (arg == "--mesh" && i+1 < argc) clicks.push_back({16, argv[++i]});
        else if (arg == "--mesh-value" && i+2 < argc) { clicks.push_back({17, argv[i+1], std::strtof(argv[i+2], nullptr), 0}); i += 2; }
        else if (arg == "--sound-name" && i+1 < argc) clicks.push_back({20, argv[++i]});
        else if (arg == "--mesh-file" && i+1 < argc) clicks.push_back({18, argv[++i]});
        else if (arg == "--drop" && i+1 < argc) clicks.push_back({19, argv[++i]});
        else if ((arg == "--detail" || arg == "--detail-hold") && i+1 < argc) {
            clicks.push_back({arg == "--detail" ? 14 : 15, {}, std::strtof(argv[++i], nullptr), 0});
        }
        else if (arg == "--view-zoom" && i+1 < argc) {
            clicks.push_back({6, {}, std::strtof(argv[++i], nullptr), 0});
        }
        else if ((arg == "--effect-asset" || arg == "--effect-layer") && i+1 < argc)
            clicks.push_back({arg == "--effect-asset" ? 12 : 13,argv[++i]});
        else if (arg == "--effect-reference" && i+1 < argc) clicks.push_back({21,argv[++i]});
        else if ((arg == "--quest-asset" || arg == "--quest-node" || arg == "--quest-edge") && i+1 < argc)
            clicks.push_back({arg == "--quest-asset" ? 22 : arg == "--quest-node" ? 23 : 24,argv[++i]});
        else if ((arg == "--quest-id" || arg == "--quest-value") && i+1 < argc)
            clicks.push_back({11,argv[++i],arg=="--quest-id"?54.f:55.f});
        else if ((arg == "--graph-node" || arg == "--graph-edge" || arg == "--graph-field") && i+1 < argc)
            clicks.push_back({arg == "--graph-node" ? 30 : arg == "--graph-edge" ? 31 : 32,argv[++i]});
        else if ((arg == "--scene" || arg == "--scene-field" || arg == "--scene-value" || arg == "--scene-track" || arg == "--scene-name") && i+1 < argc) {
            const int kind = arg == "--scene" ? 40 : arg == "--scene-field" ? 41 : arg == "--scene-value" ? 42 : arg == "--scene-track" ? 43 : 46;
            clicks.push_back({kind, argv[++i]});
        }
        else if ((arg == "--scene-drag" || arg == "--scene-end") && i+2 < argc) { clicks.push_back({arg == "--scene-drag" ? 44 : 45, argv[i+1], std::strtof(argv[i+2], nullptr), 0}); i += 2; }
        else if (arg == "--scene-time" && i+1 < argc) clicks.push_back({47, {}, std::strtof(argv[++i], nullptr), 0});
        else if (arg == "--graph-value" && i+1 < argc) clicks.push_back({33,argv[++i]});
        else if (arg == "--graph-kind" && i+1 < argc) clicks.push_back({34,argv[++i]});
        else if (arg == "--condition-row" && i+1 < argc) clicks.push_back({25,argv[++i]});
        else if ((arg == "--condition-left" || arg == "--condition-right") && i+1 < argc)
            clicks.push_back({11,argv[++i],arg=="--condition-left"?56.f:57.f});
        else if (arg == "--fact-choice" && i+1 < argc) clicks.push_back({26,argv[++i]});
        else if (arg == "--fact-subject" && i+1 < argc) clicks.push_back({11,argv[++i],66.f});
        else if (arg == "--effect-layer-id" && i+1 < argc) clicks.push_back({11,argv[++i],38.f});
        else if (arg == "--effect-value" && i+2 < argc) {
            const std::array<std::string,3> names{"intensity","size","rate"};
            const auto found = std::find(names.begin(),names.end(),argv[i+1]);
            if (found == names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(35+int(found-names.begin()))}); i+=2;
        }
        else if (arg == "--effect-time" && i+2 < argc) {
            const std::array<std::string,4> names{"duration","start","end","seek"};
            const auto found = std::find(names.begin(),names.end(),argv[i+1]);
            if (found == names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(39+int(found-names.begin()))}); i+=2;
        }
        else if (arg == "--effect-curve" && i+2 < argc) {
            const std::array<std::string,3> names{"progress","factor","seek"};
            const auto found=std::find(names.begin(),names.end(),argv[i+1]);
            if (found==names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(43+int(found-names.begin()))}); i+=2;
        }
        else if (arg == "--effect-burst" && i+2 < argc) {
            const std::array<std::string,3> names{"seconds","count","seek"};
            const auto found=std::find(names.begin(),names.end(),argv[i+1]);
            if (found==names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(46+int(found-names.begin()))}); i+=2;
        }
        else if (arg == "--effect-ribbon" && i+2 < argc) {
            const std::array<std::string,5> names{"x","y","z","width","seek"};
            const auto found=std::find(names.begin(),names.end(),argv[i+1]);
            if (found==names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(49+int(found-names.begin()))}); i+=2;
        }
        else if(arg=="--object-click" && i+1<argc) clicks.push_back({9,argv[++i]});
        else if(arg=="--joint-select" && i+2<argc) {
            const std::string field = argv[i+1];
            char* end = nullptr;
            const long row = std::strtol(argv[i+2],&end,10);
            if (end == argv[i+2] || *end != '\0' || row < 0 || row > (field == "kind" ? 9 : 7) ||
                (field != "first" && field != "second" && field != "kind" && field != "axis" && field != "pivot" && field != "motor" && field != "servo-joint" && field != "servo-trigger" && field != "servo-phase" && field != "collider" && field != "material" && field != "geometry-axis" && field != "condition-type" && field != "condition-op")) return 2;
            clicks.push_back({10,field,float(row)}); i+=2;
        }
        else if(arg=="--debug-ray-value" && i+2<argc) {
            const std::array<std::string,6> names{"start-x","start-y","start-z","end-x","end-y","end-z"};
            const auto found=std::find(names.begin(),names.end(),argv[i+1]);
            if(found==names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(29+int(found-names.begin()))});i+=2;
        }
        else if(arg=="--joint-geometry-value" && i+2<argc) {
            const std::array<std::string,5> names{"x","y","z","minimum","maximum"};
            const auto found=std::find(names.begin(),names.end(),argv[i+1]);
            if(found==names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(24+int(found-names.begin()))});i+=2;
        }
        else if (arg == "--material-value" && i+2 < argc) {
            const std::string field=argv[i+1];
            if(field!="friction" && field!="bounce") return 2;
            clicks.push_back({11,argv[i+2],field=="friction"?21.f:22.f});i+=2;
        }
        else if (arg == "--material-name" && i+1 < argc) clicks.push_back({11,argv[++i],23.f});
        else if (arg == "--collider-value" && i+2 < argc) {
            const std::string field=argv[i+1];
            const std::array<std::string,6> names{"size-x","size-y","size-z","offset-x","offset-y","offset-z"};
            const auto found=std::find(names.begin(),names.end(),field);
            if(found==names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(15+int(found-names.begin()))});i+=2;
        }
        else if (arg == "--body-value" && i+2 < argc) {
            const std::string field=argv[i+1];
            const std::array<std::string,3> names{"mass","bounce","friction"};
            const auto found=std::find(names.begin(),names.end(),field);
            if(found==names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(12+int(found-names.begin()))});i+=2;
        }
        else if (arg == "--break-value" && i+2 < argc) {
            const std::string field=argv[i+1];
            if (field!="force" && field!="torque") return 2;
            clicks.push_back({11,argv[i+2],field=="force" ? 10.f : 11.f}); i+=2;
        }
        else if (arg == "--spring-value" && i+2 < argc) {
            const std::string field=argv[i+1];
            const std::array<std::string,3> names{"stiffness","damping","equilibrium"};
            const auto found=std::find(names.begin(),names.end(),field);
            if (found==names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(7+int(found-names.begin()))}); i+=2;
        }
        else if (arg == "--servo-value" && i+2 < argc) {
            const std::string field=argv[i+1];
            const std::array<std::string,4> names{"target","speed","effort","rule"};
            const auto found=std::find(names.begin(),names.end(),field);
            if (found==names.end()) return 2;
            clicks.push_back({11,argv[i+2],float(3+int(found-names.begin()))}); i+=2;
        }
        else if (arg == "--joint-offset" && i+2 < argc) {
            const std::string axis = argv[i+1];
            if (axis != "X" && axis != "Y" && axis != "Z") return 2;
            clicks.push_back({11,argv[i+2],float(axis[0]-'X')}); i+=2;
        }
        else if((arg=="--gizmo-drag" || arg=="--gizmo-cancel") && i+2<argc) {
            clicks.push_back({arg=="--gizmo-drag"?7:8,argv[i+1],std::strtof(argv[i+2],nullptr),0.f});i+=2;
        }
        else if (arg == "--drag" && i+3 < argc) {
            drags.push_back({argv[i+1], std::strtof(argv[i+2], nullptr), std::strtof(argv[i+3], nullptr)}); i += 3;
        }
        else if (arg == "--new" && i+1 < argc) newFolder = argv[++i];
        else if (arg == "--name" && i+1 < argc) newName = argv[++i];
        else if (arg == "--template" && i+1 < argc) templateName = argv[++i];
        else if (arg == "--projects" && i+1 < argc) projectsDir = argv[++i];
        else if (arg == "--start-name" && i+1 < argc) startName = argv[++i];
        else if (arg == "--start-click" && i+1 < argc) startClicks.push_back(argv[++i]);
        else if (project.empty() && arg.rfind("--", 0) != 0) project = arg;
        else { std::cerr << "Unknown argument: " << arg << " (see --help)\n"; return 2; }
    }
    if ((!drags.empty() || !clicks.empty() || generator || !startClicks.empty() || !resizeSequence.empty()) && screenshot.empty()) {
        std::cerr << "--drag, --click, --start-click, --resize-from and --generator need --screenshot (scripted run)\n"; return 2;
    }
    if (!newFolder.empty()) {
        if (!project.empty()) { std::cerr << "--new and PROJECT_DIR exclude each other\n"; return 2; }
        fuhgame::project::ProjectTemplate kind;
        if (!fuhgame::project::projectTemplateFromName(templateName, kind)) { std::cerr << "--template: leer or dungeon\n"; return 2; }
        const auto name = newName.empty() ? fs::path(newFolder).filename().string() : newName;
        if (!fuhgame::project::createProject(newFolder, name, kind, fuhgame::buildInfo().engineVersion, error)) { std::cerr << error << '\n'; return 1; }
        std::cout << "Created project " << newFolder << " (" << templateName << ")\n";
        project = newFolder; createdProject = true;
    }
    if (!project.empty() && !session.open(project,error)) { std::cerr << error << '\n'; return 1; }
    if (!screenshot.empty()) {
#ifndef _WIN32
        if (!std::getenv("FUHGL_BACKEND")) setenv("FUHGL_BACKEND","surfaceless",0);
#else
        if (!std::getenv("FUHGL_BACKEND")) _putenv_s("FUHGL_BACKEND","surfaceless");
#endif
    }
    const editor_window::Geometry outputGeometry{outputWidth, outputHeight, outputWidth, outputHeight};
    editor_window::Pointer pointer;
    fuhgl::Window window;
    if (!window.create("FuhGame Editor", screenshot.empty() ? outputWidth : 64, screenshot.empty() ? outputHeight : 64) ||
        !gl::version().atLeast(3,3)) { std::cerr << "Editor requires OpenGL 3.3\n"; return 2; }
    if (project.empty()) {
        // Start screen until a project is created or picked.
        StartScreen start(projectsDir);
        if (!start.init()) return 1;
        if (!screenshot.empty()) {
            Target target;
            if (!target.create(outputWidth,outputHeight)) return 1;
            if (!startName.empty()) start.setName(startName);
            editor_window::Input input(start.uiRoot, pointer, [&start]{ start.relayout(); });
            for (const auto& geometry : resizeSequence) {
                Target intermediate;
                if (!intermediate.create(geometry.framebufferWidth, geometry.framebufferHeight)) return 1;
                input.synchronize(geometry);
                start.frame(input.geometry(), &intermediate, 0.f);
            }
            input.synchronize(outputGeometry);
            start.frame(input.geometry(), &target, 1.f/60.f);
            for (const auto& caption : startClicks) if (!start.click(input, caption)) return 1;
            if (start.chosen.empty()) {
                start.frame(input.geometry(), &target, 1.f/60.f);
                if (!capture(target,screenshot)) return 1;
                std::cout << "Captured start screen " << outputWidth << "x" << outputHeight << '\n';
                return 0;
            }
        } else {
            editor_window::Input input(start.uiRoot, pointer, [&start]{ start.relayout(); });
            input.attach(window);
            auto previous = std::chrono::steady_clock::now();
            while (!window.shouldClose() && start.chosen.empty()) {
                window.pollEvents();
                if (window.shouldClose()) break; // no drawing into a closed native drawable
                const bool valid = input.sync();
                input.updateCursor();
                const auto now = std::chrono::steady_clock::now();
                if (valid) {
                    start.frame(input.geometry(),nullptr,std::min(0.1f,std::chrono::duration<float>(now-previous).count()));
                    window.swapBuffers();
                }
                previous = now;
            }
            if (start.chosen.empty()) return 0;
        }
        if (!session.open(start.chosen,error)) { std::cerr << error << '\n'; return 1; }
        createdProject = start.created;
        std::cout << "Opened project " << start.chosen.string() << '\n';
    }
    Shell shell(session);
    if (!shell.init()) return 1;
    window.setDropCallback([&shell](const std::vector<std::string>& paths) { shell.filesDropped(paths); });
    if (createdProject)
        shell.message("Dein neues Projekt \"" + session.manifest().name + "\" ist fertig! Zieh einen Baustein in die 3D-Ansicht "
                      "oder schau unter \"Hilfe\", wie es weitergeht.");
    for (const auto& command : commands) if (!shell.command(command)) return 1;
    if (!screenshot.empty()) {
        Target target;
        if (!target.create(outputWidth,outputHeight)) return 1;
        if (generator) shell.openGenerator();
        editor_window::Input input(shell.uiRoot, pointer, [&shell]{ shell.relayout(); });
        input.setGeometryChanged([&shell]{ shell.cancelViewportGesture(); });
        // Keep the same shell and viewport resources across the entire resize
        // sequence, including point/pixel changes typical of Retina displays.
        for (const auto& geometry : resizeSequence) {
            Target intermediate;
            if (!intermediate.create(geometry.framebufferWidth, geometry.framebufferHeight)) return 1;
            input.synchronize(geometry);
            if (!shell.frame(input.geometry(), &intermediate, 0.f)) return 1;
        }
        input.synchronize(outputGeometry);
        if ((!drags.empty() || !clicks.empty()) && !shell.frame(input.geometry(), &target, 1.f/60.f)) return 1; // camera + layout
        for (const auto& action : clicks)
            if (!(action.kind >= 40 && action.kind <= 47 ? shell.frame(input.geometry(), &target, 0.f) && shell.clickScene(input,action.text,action.kind,action.x) :
                  action.kind >= 30 && action.kind <= 34 ? shell.clickGraph(input,action.text,action.kind) :
                  action.kind == 26 ? shell.clickFactChoice(input,action.text) :
                  action.kind == 25 ? shell.clickConditionRow(input,action.text) :
                  action.kind >= 22 && action.kind <= 24 ? shell.clickQuestRow(input,action.text,action.kind) :
                  action.kind == 16 ? shell.selectMesh(action.text) :
                  action.kind == 17 ? (shell.frame(input.geometry(), &target, 0.f) && shell.simulateMeshSlider(input, action.text, action.x)) :
                  action.kind == 18 ? (shell.setMeshFile(action.text), true) :
                  action.kind == 20 ? shell.setSoundName(action.text) :
                  action.kind == 21 ? shell.clickEffectReferenceRow(input,action.text) :
                  action.kind == 19 ? (shell.filesDropped({action.text}), true) :
                  action.kind >= 14 ? (shell.frame(input.geometry(), &target, 0.f) &&
                                     shell.simulateDetail(input, action.x, action.kind == 14)) :
                  action.kind == 12 || action.kind == 13 ? shell.clickEffectRow(input,action.text,action.kind==13) :
                  action.kind == 11 ? shell.typeJointOffset(input,int(action.x),action.text) :
                  action.kind == 10 ? shell.clickJointCombo(input,action.text,int(action.x)) :
                  action.kind >= 7 ? (shell.frame(input.geometry(),&target,0.f) &&
                                       (action.kind==9?shell.clickPlacement(input,action.text):
                                         shell.simulateGizmo(input,action.text,action.x,action.kind==8))) :
                  action.kind >= 4 ? (shell.frame(input.geometry(), &target, 0.f) &&
                                     shell.navigateViewport(input, action.kind, action.x, action.y)) :
                  action.kind == 2 ? shell.clickViewport(input, action.x, action.y) :
                  action.kind == 1 ? shell.clickRoom(input, std::atoi(action.text.c_str())) :
                  action.kind == 3 ? shell.clickRule(input, std::atoi(action.text.c_str())) : shell.click(input, action.text))) return 1;
        for (const auto& drag : drags)
            if (!shell.simulateDrag(input, drag.asset, drag.x, drag.y)) { std::cerr << "Drag-and-drop of " << drag.asset << " failed\n"; return 1; }
        // Scripted screenshots show the requested final seek position, never
        // a partial replay. The real frame path performs the bounded work.
        for (unsigned frame = 0; session.effectPreview().seeking() && frame < 601; ++frame)
            if (!shell.frame(input.geometry(),&target,0.f)) return 1;
        if (session.effectPreview().seeking()) return 1;
        if (!shell.frame(input.geometry(),&target,1.f/60.f)) return 1;
        if (!capture(target,screenshot)) return 1;
        std::cout << "Captured real editor framebuffer " << outputWidth << "x" << outputHeight << '\n';
        return 0;
    }
    editor_window::Input input(shell.uiRoot, pointer, [&shell]{ shell.relayout(); });
    input.setGeometryChanged([&shell]{ shell.cancelViewportGesture(); });
    input.setUnhandled([&shell](const ui::Event& event) { shell.onUnhandled(event); });
    input.attach(window);
    // Establish the initial camera and rendered layout before accepting a click.
    if (input.sync()) {
        if (!shell.frame(input.geometry(), nullptr, 0.f)) return 1;
        window.swapBuffers();
    }
    auto previous = std::chrono::steady_clock::now();
    while (!window.shouldClose()) {
        window.pollEvents();
        if (window.shouldClose()) break; // GL resources are released before the window
        const bool valid = input.sync();
        input.updateCursor();
        const auto now = std::chrono::steady_clock::now();
        if (valid) {
            if (!shell.frame(input.geometry(), nullptr,
                             std::min(0.1f,std::chrono::duration<float>(now-previous).count()))) return 1;
            window.swapBuffers();
        }
        previous = now;
    }
    return 0;
}
