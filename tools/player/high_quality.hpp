#pragma once

#include <fuhglgraphics/render/deferred_renderer.hpp>
#include <fuhgl/render/scene.hpp>
#include <fuhgl/gl/framebuffer.hpp>

#include <string>

namespace fuhgame::host {

/// The "high" picture of the player: deferred renderer with cascaded and contact
/// shadows, ambient occlusion, bloom, TAA and a physical atmosphere. No screen
/// space reflections: the level materials carry no roughness, grass would mirror.
/// Needs OpenGL 3.3; create() fails below, the caller then stays on "standard".
class HighQuality {
public:
    /// `comic`: cel colour steps and ink outlines as the last pass.
    bool create(int width, int height, bool comic, std::string& error);
    /// Instanced plants drawn with the next pictures (null = none); they must outlive render().
    void setPlants(const std::vector<fuhglgraphics::render::InstanceBatch*>* batches) { renderer_.setInstanceBatches(batches); }
    /// Rivers and lakes of the next pictures (null = none); they must outlive render().
    void setWater(const std::vector<fuhglgraphics::water::FlowWaterItem>* items) { renderer_.setFlowWater(items); }
    /// Daylight of the next pictures: 1 = noon .. 0 = night. Dims the sky, which otherwise takes the
    /// moon for the sun, and colours the rim light of the comic look.
    void setDaylight(float brightness, fuhgl::math::Vec3 rim) { daylight_ = brightness; renderer_.comicRimColor = rim; }
    /// Wind that bends the plants: m/s and the direction it blows toward (radians, 0 = +Z).
    void setWind(float speed, float direction) { renderer_.vegetationWind.speed = speed; renderer_.vegetationWind.direction = direction; }
    /// Renders `view` and copies the picture into `target` (null = the window).
    void render(fuhgl::render::SceneView& view, fuhgl::Framebuffer* target);

private:
    fuhglgraphics::render::DeferredRenderer renderer_;
    int width_ = 0, height_ = 0;
    float daylight_ = 1.f;
};

} // namespace fuhgame::host
