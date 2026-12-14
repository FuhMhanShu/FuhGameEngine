// Native Cocoa regression: verify the real default framebuffer, not an FBO
// whose dimensions are independent of the platform drawable.
#include <fuhgl/window.hpp>
#include <fuhgl/gl/state.hpp>

#import <Cocoa/Cocoa.h>
#include <array>
#include <cmath>
#include <iostream>

namespace gl = fuhgl::gl;

static bool verifyDrawable(const fuhgl::Window& window, NSOpenGLView* view) {
    const NSRect logical = view.bounds;
    const NSRect backing = [view convertRectToBacking:logical];
    const int width = window.framebufferWidth(), height = window.framebufferHeight();
    if (window.width() != std::lround(logical.size.width) ||
        window.height() != std::lround(logical.size.height) ||
        width != std::lround(backing.size.width) || height != std::lround(backing.size.height) ||
        width < 8 || height < 8) {
        std::cerr << "Window and backing dimensions disagree\n";
        return false;
    }
    gl::viewport(0, 0, width, height);
    gl::disable(gl::Cap::ScissorTest);
    gl::clearColor(0, 0, 0, 1);
    gl::clear(gl::ClearBit::Color);
    gl::enable(gl::Cap::ScissorTest);
    // Write distinct colors near the outermost drawable pixels. A stale
    // smaller surface leaves the upper/right reads unwritten or incorrect.
    const std::array<std::array<int, 2>, 4> corners{{
        {{0, 0}}, {{width - 4, 0}}, {{0, height - 4}}, {{width - 4, height - 4}}
    }};
    const std::array<std::array<unsigned char, 3>, 4> colors{{
        {{255, 0, 0}}, {{0, 255, 0}}, {{0, 0, 255}}, {{255, 255, 0}}
    }};
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const auto& position = corners[i];
        const auto& color = colors[i];
        gl::scissor(position[0], position[1], 4, 4);
        gl::clearColor(color[0] / 255.f, color[1] / 255.f, color[2] / 255.f, 1);
        gl::clear(gl::ClearBit::Color);
    }
    gl::disable(gl::Cap::ScissorTest);
    gl::readBuffer(gl::GL_BACK);
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const auto& position = corners[i];
        const auto& color = colors[i];
        std::array<unsigned char, 4> pixel{17, 17, 17, 17};
        gl::readPixels(position[0]+1, position[1]+1, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, pixel.data());
        if (pixel[0] != color[0] || pixel[1] != color[1] || pixel[2] != color[2]) {
            std::cerr << "Drawable clipped at " << position[0] << ',' << position[1]
                      << " (reported " << width << 'x' << height << ")\n";
            return false;
        }
    }
    std::cout << "Native drawable " << window.width() << 'x' << window.height()
              << " points / " << width << 'x' << height << " pixels: all corners passed\n";
    return true;
}

int main() {
    @autoreleasepool {
        fuhgl::Window window;
        if (!window.create("FuhGame native resize regression", 320, 240)) {
            std::cerr << "Cannot create native Cocoa OpenGL window\n"; return 1;
        }
        NSOpenGLContext* context = [NSOpenGLContext currentContext];
        NSView* nativeView = context.view;
        if (![nativeView isKindOfClass:[NSOpenGLView class]]) return 1;
        NSOpenGLView* view = (NSOpenGLView*)nativeView;
        if (view.openGLContext != context || !view.wantsBestResolutionOpenGLSurface) {
            std::cerr << "View is not using the actual high-resolution rendering context\n"; return 1;
        }
        window.pollEvents();
        if (!verifyDrawable(window, view)) return 1;
        int notifications = 0;
        bool callbackConsistent = true;
        window.setResizeCallback([&](int width, int height) {
            ++notifications;
            callbackConsistent &= width == window.width() && height == window.height();
        });
        const std::array<NSSize, 3> sizes{{NSMakeSize(640, 400), NSMakeSize(800, 500), NSMakeSize(360, 260)}};
        for (const NSSize size : sizes) {
            const int previousNotifications = notifications;
            [view.window setContentSize:size];
            window.pollEvents();
            window.makeCurrent();
            if (window.width() != size.width || window.height() != size.height ||
                notifications <= previousNotifications || !callbackConsistent ||
                !verifyDrawable(window, view)) return 1;
            window.swapBuffers();
        }
        // A user close must only request shutdown. The window remains owned
        // until clients release their GL resources and explicitly destroy it.
        int closes = 0;
        window.setCloseCallback([&] { ++closes; });
        [view.window close];
        window.pollEvents();
        if (!window.shouldClose() || closes != 1) return 1;
        window.destroy();
        window.destroy(); // idempotent; no observer re-entry or over-release
        if (window.isOpen() || closes != 1) return 1;
    }
    return 0;
}
