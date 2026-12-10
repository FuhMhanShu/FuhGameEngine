#pragma once

#include <fuhgl/cam/first_person.hpp>
#include <array>

namespace hello_world {

/// Physical bindings live at the edge of the demo. Opposing held actions cancel;
/// releasing one immediately restores the other. The camera moves on fixed ticks.
class CameraActions {
public:
    enum Movement { Forward, Backward, Left, Right, Rise, Descend, Count };

    void key(fuhgl::Key key, fuhgl::Action event) {
        constexpr std::array<fuhgl::Key, Count> bindings = {fuhgl::Key::W, fuhgl::Key::S,
            fuhgl::Key::A, fuhgl::Key::D, fuhgl::Key::Space, fuhgl::Key::LeftControl};
        for (std::size_t index = 0; index < bindings.size(); ++index) {
            if (bindings[index] == key) held_[index] = event != fuhgl::Action::Release;
        }
    }
    void update(fuhgl::FirstPersonCamera& camera, double seconds) const {
        using namespace fuhgl::math;
        const Vec3 direction = camera.forward() * float(held_[Forward] - held_[Backward])
                             + camera.right() * float(held_[Right] - held_[Left])
                             + Vec3{0.f, float(held_[Rise] - held_[Descend]), 0.f};
        if (lengthSq(direction) > 0.f) {
            camera.position += normalize(direction) * (camera.moveSpeed * static_cast<float>(seconds));
        }
    }
private:
    std::array<bool, Count> held_{};
};

} // namespace hello_world
