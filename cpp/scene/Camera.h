#pragma once
#include "../geometry/Math.h"
#include <algorithm>
#include <cmath>

namespace clo3d {

// Orbit camera for the 3D viewport: spherical coordinates (yaw, pitch, distance) around a target point, with
// pan, multiplicative zoom, presets and a perspective projection. Yaw 0 looks at the avatar's front (the avatar
// faces +Z, so the camera sits on +Z).
class Camera {
public:
    enum class Preset { Perspective, Front, Back, Left, Right };

    Vec3 position{0.0f, 1.0f, 3.0f};
    Vec3 target{0.0f, 1.0f, 0.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    float yaw = 0.0f;            // degrees around +Y; 0 = in front of the avatar (+Z)
    float pitch = 0.0f;          // degrees; positive looks down from above
    float distance = 3.0f;
    float fovYDegrees = 35.0f;
    float nearPlane = 0.05f;
    float farPlane = 50.0f;

    Camera() { reset(); }

    void reset() { applyPreset(Preset::Perspective); }

    void applyPreset(Preset p) {
        target = Vec3(0.0f, 0.95f, 0.0f);
        distance = 3.3f;
        pitch = 6.0f;
        switch (p) {
            case Preset::Perspective: yaw = 28.0f; pitch = 10.0f; break;
            case Preset::Front: yaw = 0.0f; break;
            case Preset::Back: yaw = 180.0f; break;
            case Preset::Left: yaw = 90.0f; break;    // the avatar's left side (+X)
            case Preset::Right: yaw = -90.0f; break;
        }
        updatePosition();
    }

    // Close-up framing: look at height targetY from `dist` metres (keeps the preset yaw and pitch).
    void setFraming(float targetY, float dist) { target.y = targetY; distance = std::clamp(dist, 0.4f, 15.0f); updatePosition(); }

    Mat4 getViewMatrix() const { return glm::lookAt(position, target, up); }

    Mat4 getProjectionMatrix(float aspect) const {
        return glm::perspective(glm::radians(fovYDegrees), std::max(aspect, 1e-3f), nearPlane, farPlane);
    }

    void orbit(float dYaw, float dPitch) {
        yaw = std::fmod(yaw + dYaw, 360.0f);
        pitch = std::clamp(pitch + dPitch, -85.0f, 85.0f);
        updatePosition();
    }

    // delta > 0 zooms in; multiplicative so the speed feels the same near and far.
    void zoom(float delta) {
        distance = std::clamp(distance * std::exp(-0.12f * delta), 0.4f, 15.0f);
        updatePosition();
    }

    // Moves the target in the view plane; dx/dy are fractions of the viewport size.
    void pan(float dx, float dy) {
        const Vec3 forward = glm::normalize(target - position);
        const Vec3 right = glm::normalize(glm::cross(forward, up));
        const Vec3 camUp = glm::cross(right, forward);
        const float scale = 2.0f * distance * std::tan(glm::radians(fovYDegrees) * 0.5f);
        target += (-dx * right + dy * camUp) * scale;
        updatePosition();
    }

private:
    void updatePosition() {
        const float y = glm::radians(yaw), p = glm::radians(pitch);
        position = target + distance * Vec3(std::cos(p) * std::sin(y), std::sin(p), std::cos(p) * std::cos(y));
    }
};

} // namespace clo3d
