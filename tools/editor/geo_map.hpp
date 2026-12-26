// Interactive OpenStreetMap preview map for the "Orte" tab: a textured quad
// (stitched slippy-map tiles from map_preview.py) with a drag-to-select rectangle.
// Coordinates are global Web-Mercator pixels at the sidecar's zoom; pixel (0,0) of the
// image is global pixel (originX, originY). Pure UI widget: render() only queues into
// Batch2D, all data lives here.
#pragma once

#include <fuhglgraphics/ui/widget.hpp>
#include <fuhglgraphics/io/json.hpp>
#include <fuhglgraphics/io/image.hpp>
#include <fuhgl/gl/texture.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace editor_geo {
namespace ui = fuhglgraphics::ui;
namespace io = fuhglgraphics::io;
namespace fs = std::filesystem;

class GeoMapView : public ui::Widget {
public:
    /// Loads <png> into a texture and the map_preview.py sidecar <json> (webmercator
    /// georeference). Needs a current GL context. Clears any selection.
    bool load(const fs::path& pngPath, const fs::path& jsonPath, std::string& error) {
        std::ifstream png(pngPath, std::ios::binary);
        if (!png) { error = "Karte nicht gefunden: " + pngPath.filename().string(); return false; }
        const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(png), std::istreambuf_iterator<char>()};
        io::ImageData image;
        if (!io::decodeImage(bytes, image, &error) || !image.valid()) {
            if (error.empty()) error = "Karte kann nicht dekodiert werden";
            return false;
        }
        std::ifstream jsonFile(jsonPath);
        if (!jsonFile) { error = "Karten-Info nicht gefunden: " + jsonPath.filename().string(); return false; }
        const std::string text{std::istreambuf_iterator<char>(jsonFile), std::istreambuf_iterator<char>()};
        io::Json meta;
        if (!io::parseJson(text, meta, &error)) { error = "Karten-Info ist kein JSON: " + error; return false; }
        if (meta.at("projection").asString() != "webmercator") { error = "Karten-Info ohne Web-Mercator-Projektion"; return false; }
        zoom_ = meta.at("zoom").asInt(0);
        const auto& origin = meta.at("pixelOrigin");
        if (zoom_ <= 0 || !origin.isArray() || origin.size() != 2) { error = "Karten-Info ohne zoom/pixelOrigin"; return false; }
        originX_ = origin[0].asNumber();
        originY_ = origin[1].asNumber();
        width_ = image.width;
        height_ = image.height;
        if (!texture_.create(fuhgl::Texture::Target::Tex2D)) { error = "Textur kann nicht erzeugt werden"; return false; }
        texture_.bind();
        texture_.setImage2D(0, fuhgl::gl::GL_RGBA, width_, height_, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, image.rgba.data());
        texture_.setParameteri(fuhgl::gl::GL_TEXTURE_MIN_FILTER, fuhgl::gl::GL_LINEAR);
        texture_.setParameteri(fuhgl::gl::GL_TEXTURE_MAG_FILTER, fuhgl::gl::GL_LINEAR);
        texture_.setParameteri(fuhgl::gl::GL_TEXTURE_WRAP_S, fuhgl::gl::GL_CLAMP_TO_EDGE);
        texture_.setParameteri(fuhgl::gl::GL_TEXTURE_WRAP_T, fuhgl::gl::GL_CLAMP_TO_EDGE);
        textureLoaded_ = true;
        hasSelection_ = false;
        dragging_ = false;
        return true;
    }

    void clear() { textureLoaded_ = false; hasSelection_ = false; dragging_ = false; }
    bool hasImage() const { return textureLoaded_; }
    int imageWidth() const { return width_; }
    int imageHeight() const { return height_; }

    /// Center of the image as lon/lat.
    void centerLonLat(double& lon, double& lat) const {
        pixelToLonLat(originX_ + width_ / 2.0, originY_ + height_ / 2.0, zoom_, lon, lat);
    }

    /// The dragged rectangle as WGS84 bbox [lonMin, latMin, lonMax, latMax].
    /// Without a selection the whole image is used. False when no image is loaded.
    bool selectionBBox(double bbox[4]) const {
        if (!textureLoaded_) return false;
        float x0 = 0.f, y0 = 0.f, x1 = float(width_), y1 = float(height_);
        if (hasSelection_) { x0 = sel_[0]; y0 = sel_[1]; x1 = sel_[2]; y1 = sel_[3]; }
        double lonA, latA, lonB, latB;
        pixelToLonLat(originX_ + std::min(x0, x1), originY_ + std::min(y0, y1), zoom_, lonA, latB);
        pixelToLonLat(originX_ + std::max(x0, x1), originY_ + std::max(y0, y1), zoom_, lonB, latA);
        bbox[0] = lonA; bbox[1] = latA; bbox[2] = lonB; bbox[3] = latB;
        return true;
    }

    /// Preselects a WGS84 bbox (e.g. from geocoding) in image pixels; clipped to the image.
    void setSelectionBBox(const double bbox[4]) {
        if (!textureLoaded_) return;
        double px0, py0, px1, py1;
        lonLatToPixel(bbox[0], bbox[3], zoom_, px0, py0); // north-west
        lonLatToPixel(bbox[2], bbox[1], zoom_, px1, py1); // south-east
        sel_[0] = float(std::clamp(px0 - originX_, 0.0, double(width_)));
        sel_[1] = float(std::clamp(py0 - originY_, 0.0, double(height_)));
        sel_[2] = float(std::clamp(px1 - originX_, 0.0, double(width_)));
        sel_[3] = float(std::clamp(py1 - originY_, 0.0, double(height_)));
        hasSelection_ = sel_[2] > sel_[0] && sel_[3] > sel_[1];
    }

    /// Where the picture lies in the widget: as large as fits, never stretched.
    ui::Rect pictureRect() const {
        if (!textureLoaded_ || width_ <= 0 || height_ <= 0) return {abs.x, abs.y, abs.w, abs.h};
        const float scale = std::min(abs.w / float(width_), abs.h / float(height_)), w = scale * float(width_), h = scale * float(height_);
        return {abs.x + 0.5f * (abs.w - w), abs.y + 0.5f * (abs.h - h), w, h};
    }

    bool onEvent(const ui::Event& e) override {
        if (!textureLoaded_) return false;
        // The selection is kept in pixels of the picture, whatever size the map has on screen.
        const ui::Rect r = pictureRect();
        const float px = std::clamp((e.x - r.x) / r.w, 0.f, 1.f) * float(width_), py = std::clamp((e.y - r.y) / r.h, 0.f, 1.f) * float(height_);
        if (e.type == ui::EventType::MouseButton && e.button == ui::MouseButton::Left) {
            if (e.down && abs.contains(e.x, e.y)) {
                dragging_ = true;
                dragStart_[0] = dragNow_[0] = px;
                dragStart_[1] = dragNow_[1] = py;
                hasSelection_ = false;
                return true;
            }
            if (!e.down && dragging_) { dragging_ = false; return true; }
        } else if (e.type == ui::EventType::MouseMove && dragging_) {
            dragNow_[0] = px;
            dragNow_[1] = py;
            sel_[0] = std::min(dragStart_[0], dragNow_[0]);
            sel_[1] = std::min(dragStart_[1], dragNow_[1]);
            sel_[2] = std::max(dragStart_[0], dragNow_[0]);
            sel_[3] = std::max(dragStart_[1], dragNow_[1]);
            hasSelection_ = sel_[2] > sel_[0] && sel_[3] > sel_[1];
            return true;
        }
        return false;
    }

    ui::CursorKind cursorKind() const override { return ui::CursorKind::Hand; }

    void render(ui::Batch2D& b, const ui::Theme& th, float ox, float oy) const override {
        const ui::Rect r{abs.x, abs.y, abs.w, abs.h};
        const fuhgl::math::Vec4 background{0.13f, 0.14f, 0.16f, 1.f};
        b.fillRect(r, background);
        if (textureLoaded_) {
            const ui::Rect p = pictureRect();
            b.fillRect(p, {1.f, 1.f, 1.f, 1.f}, &texture_);
            if (hasSelection_) {
                const float sx = p.w / float(width_), sy = p.h / float(height_);
                const ui::Rect s{p.x + sel_[0] * sx, p.y + sel_[1] * sy, (sel_[2] - sel_[0]) * sx, (sel_[3] - sel_[1]) * sy};
                b.fillRect(s, {0.35f, 0.65f, 1.f, 0.25f});
                b.outlineRect(s, {0.35f, 0.65f, 1.f, 1.f}, 1.5f);
            }
        } else {
            const float s = th.fontScale;
            b.text(ui::Font{s}, "Noch keine Karte geladen.", abs.x + 8.f, abs.y + 8.f, {0.7f, 0.75f, 0.8f, 1.f});
            b.text(ui::Font{s}, "Ort suchen oder Karte laden.", abs.x + 8.f, abs.y + 8.f + 12.f * s, {0.7f, 0.75f, 0.8f, 1.f});
        }
        b.outlineRect(r, {0.25f, 0.27f, 0.3f, 1.f}, 1.f);
        (void)ox; (void)oy;
    }

    static void pixelToLonLat(double px, double py, int zoom, double& lon, double& lat) {
        const double n = 256.0 * std::pow(2.0, zoom);
        lon = px / n * 360.0 - 180.0;
        lat = std::atan(std::sinh(3.14159265358979323846 * (1.0 - 2.0 * py / n))) * 180.0 / 3.14159265358979323846;
    }

    static void lonLatToPixel(double lon, double lat, int zoom, double& px, double& py) {
        const double n = 256.0 * std::pow(2.0, zoom);
        px = (lon + 180.0) / 360.0 * n;
        const double lr = lat * 3.14159265358979323846 / 180.0;
        py = (1.0 - std::log(std::tan(lr) + 1.0 / std::cos(lr)) / 3.14159265358979323846) / 2.0 * n;
    }

private:
    fuhgl::Texture texture_;
    bool textureLoaded_ = false;
    int width_ = 0, height_ = 0, zoom_ = 0;
    double originX_ = 0.0, originY_ = 0.0;
    bool dragging_ = false, hasSelection_ = false;
    float dragStart_[2] = {0.f, 0.f}, dragNow_[2] = {0.f, 0.f};
    float sel_[4] = {0.f, 0.f, 0.f, 0.f};
};

} // namespace editor_geo
