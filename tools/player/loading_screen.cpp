#include "loading_screen.hpp"

#include <fuhgame/runtime/texts.hpp>

#include <fuhgl/gl/framebuffer.hpp>
#include <fuhgl/gl/renderbuffer.hpp>
#include <fuhgl/gl/state.hpp>

#include <fstream>
#include <iostream>
#include <vector>

namespace fuhgame::host {
using Clock = std::chrono::steady_clock;

LoadingScreen::LoadingScreen(fuhgl::Window& window, bool silent, std::string shot, int width, int height)
    : window_(window), silent_(silent), shot_(std::move(shot)), width_(width), height_(height) {}

void LoadingScreen::begin(const hud::HudLoading& view, const hud::HudFont& font, bool built, const std::optional<std::array<float, 3>>& curtain) {
    curtain_ = curtain;
    // Whoever listened belongs to the level that was just left.
    window_.setKeyCallback([](fuhgl::Key, fuhgl::Action) {});
    window_.setMouseButtonCallback([](fuhgl::MouseButton, fuhgl::Action) {});
    window_.setCursorPosCallback([](double, double) {});
    window_.setScrollCallback([](double, double) {});
    // Measured, in seconds: the first level also builds and uploads what all levels share.
    progress_.start({{runtime::text("engine.loading.land"), built ? 0.f : 3.f}, {runtime::text("engine.loading.houses"), .5f}, {runtime::text("engine.loading.ways"), 2.7f}, {runtime::text("engine.loading.people"), 1.f}, {runtime::text("engine.loading.figures"), first_ ? 5.f : .6f}, {runtime::text("engine.loading.light"), first_ ? 3.5f : .1f}});
    first_ = false;
    for (double& seconds : seconds_) seconds = 0.0;
    current_ = 0;
    stepped_ = Clock::now();
    running_ = true;
    view_ = view;
    renderer_.reset();
    if (view_.quiet || (silent_ && shot_.empty())) return;
    auto renderer = std::make_unique<runtime::HudRenderer>();
    std::vector<hud::HudPicture> pictures;
    if (view_.image) pictures.push_back(*view_.image);
    if (renderer->create(pictures, font)) renderer_ = std::move(renderer);
    view_.image.reset(); // the graphics card has it now
    draw(true);
}

void LoadingScreen::step(Step step) {
    if (!running_) return;
    const auto now = Clock::now();
    seconds_[current_] += std::chrono::duration<double>(now - stepped_).count();
    stepped_ = now;
    current_ = step;
    progress_.step(std::size_t(step));
    draw(true);
}

void LoadingScreen::part(std::size_t done, std::size_t count) {
    if (!running_) return;
    progress_.part(done, count);
    draw(false);
}

void LoadingScreen::finish(const std::string& level) {
    if (!running_) return;
    step(Count);
    running_ = false;
    std::cout << "Loading " << level << ":";
    const char* names[Count] = {"world", "things", "town", "people", "models", "start"};
    for (int i = 0; i < Count; ++i) std::cout << ' ' << names[i] << ' ' << int(seconds_[i] * 1000.0) << " ms";
    std::cout << '\n';
    renderer_.reset();
}

void LoadingScreen::draw(bool now) {
    if (!renderer_) {
        if (view_.quiet && !silent_) window_.pollEvents();
        return;
    }
    const auto time = Clock::now();
    if (!now && time - drawn_ < std::chrono::milliseconds(33)) return;
    drawn_ = time;
    if (!shot_.empty() && progress_.share() >= 0.45f) save();
    if (silent_) return;
    window_.pollEvents(); // the system must not think the game hangs; closing works afterwards
    const int width = window_.framebufferWidth(), height = window_.framebufferHeight();
    if (!window_.isOpen() || width <= 0 || height <= 0) return;
    fuhgl::Framebuffer::unbind();
    fuhgl::gl::viewport(0, 0, width, height);
    paint(width, height);
    window_.swapBuffers();
}

void LoadingScreen::paint(int width, int height) {
    if (!curtain_) return renderer_->drawLoading(view_, progress_.share(), progress_.text(), width, height);
    runtime::CinematicFrame closed;
    closed.cover = {(*curtain_)[0], (*curtain_)[1], (*curtain_)[2], 1.f};
    renderer_->drawCinematic(closed, "", view_.style, width, height);
}

void LoadingScreen::save() {
    fuhgl::Renderbuffer colour;
    fuhgl::Framebuffer target;
    const std::string file = std::move(shot_);
    shot_.clear();
    if (!colour.create() || !target.create()) return;
    colour.bind();
    colour.storage(fuhgl::gl::GL_RGBA8, width_, height_);
    target.bind();
    target.attachRenderbuffer(fuhgl::Framebuffer::Attachment::Color0, colour);
    fuhgl::gl::viewport(0, 0, width_, height_);
    paint(width_, height_);
    std::vector<unsigned char> data(std::size_t(width_) * std::size_t(height_) * 4);
    fuhgl::gl::readPixels(0, 0, width_, height_, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, data.data());
    fuhgl::Framebuffer::unbind();
    std::ofstream out(file, std::ios::binary);
    out << "P6\n" << width_ << ' ' << height_ << "\n255\n";
    for (int y = height_ - 1; y >= 0; --y)
        for (int x = 0; x < width_; ++x) out.write(reinterpret_cast<const char*>(&data[(std::size_t(y) * std::size_t(width_) + std::size_t(x)) * 4]), 3);
}

} // namespace fuhgame::host
