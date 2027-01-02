#pragma once

/// @file scene_media.hpp
/// @brief Pictures and films of the running cutscene: read on threads of their own a moment before they are seen, then handed to the HUD.

#include <fuhgame/project/media.hpp>
#include <fuhgame/runtime/cinematic.hpp>
#include <fuhgame/runtime/hud_renderer.hpp>

#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <string>

namespace fuhgame::host {

class SceneMedia {
public:
    /// Milliseconds before its start a picture is opened.
    static constexpr double lead = 2000.0;
    SceneMedia(std::filesystem::path root, const project::Manifest& manifest, project::MediaFormats formats) : root_(std::move(root)), manifest_(&manifest), formats_(std::move(formats)) {}
    /// Once per picture. `wait`: every picture at its own moment, for tests and recordings.
    void show(const runtime::CinematicHost& host, double ms, runtime::HudRenderer& hud, bool wait) {
        const auto* scene = host.playing() ? &host.clock().cinematic() : nullptr;
        if (const std::string now = scene ? host.current() : std::string(); now != scene_) end(hud), scene_ = now;
        if (!scene) return;
        for (const auto& one : scene->pictures) {
            const bool near = ms >= one.start - lead && ms < one.end;
            const auto found = open_.find(one.id);
            if (!near) { if (found != open_.end()) hud.dropScenePicture(one.id), open_.erase(found); continue; }
            auto& player = found != open_.end() ? found->second : open_[one.id];
            if (found == open_.end()) {
                std::string why;
                const auto asset = std::find_if(manifest_->assets.begin(), manifest_->assets.end(), [&](const auto& a) { return a.id == one.picture; });
                auto reader = asset == manifest_->assets.end() ? nullptr : formats_.open(root_, asset->path, why);
                if (reader) player.film = project::isFilmPath(asset->path) || !still(asset->path), player.media = std::make_unique<project::MediaPlayer>(std::move(reader));
                else complain(one.id, why.empty() ? "unknown asset " + one.picture : why);
            }
            if (!player.media) continue;
            project::MediaPicture picture;
            const double at = std::max(0.0, ms - one.start);
            if (player.media->take(at, picture, wait && ms >= one.start) && !hud.setScenePicture(one.id, picture.width, picture.height, picture.rgba.data(), !player.film)) complain(one.id, "no texture");
            if (const auto why = player.media->error(); !why.empty()) complain(one.id, why);
        }
    }
    void end(runtime::HudRenderer& hud) {
        for (const auto& [id, player] : open_) {
            if (player.media && player.media->leftOut() > 0) std::cout << "Film " << id << ": " << player.media->leftOut() << " pictures came too late\n";
            hud.dropScenePicture(id);
        }
        open_.clear();
        complained_.clear();
    }
private:
    static bool still(const std::string& path) { const auto dot = path.rfind('.'); const auto end = path.substr(dot == std::string::npos ? path.size() : dot); return end == ".png" || end == ".jpg" || end == ".jpeg" || end == ".PNG" || end == ".JPG"; }
    void complain(const std::string& id, const std::string& why) { if (complained_.insert(id).second) std::cerr << "Cinematic picture " << id << ": " << why << ", left out\n"; }
    struct Open { std::unique_ptr<project::MediaPlayer> media; bool film = false; };
    std::filesystem::path root_;
    const project::Manifest* manifest_;
    project::MediaFormats formats_;
    std::string scene_;
    std::map<std::string, Open> open_;
    std::set<std::string> complained_;
};

} // namespace fuhgame::host
