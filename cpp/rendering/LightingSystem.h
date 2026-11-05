#pragma once
#include "../geometry/Math.h"
#include <string>

namespace clo3d {

enum class LightPreset {
    NEUTRAL_STUDIO,
    SOFT_STUDIO,
    DRAMATIC,
    PRODUCT_PREVIEW,
    REFERENCE_MATCHING
};

struct DirectionalLight {
    Vec3 direction = {-0.5f, -1.0f, -0.3f};
    Vec3 color = {1.0f, 0.98f, 0.95f};
    float intensity = 1.2f;
    bool castShadows = true;
};

struct LightingSystem {
    DirectionalLight keyLight;
    DirectionalLight fillLight;
    DirectionalLight rimLight;
    Vec3 ambientColor = {0.15f, 0.15f, 0.18f};
    float exposure = 1.0f;
    LightPreset currentPreset = LightPreset::NEUTRAL_STUDIO;

    void applyPreset(LightPreset preset) {
        currentPreset = preset;
        switch (preset) {
            case LightPreset::NEUTRAL_STUDIO:
                keyLight.direction = {-0.5f, -1.0f, -0.3f};
                keyLight.intensity = 1.2f;
                fillLight.direction = {0.5f, -0.5f, 0.5f};
                fillLight.intensity = 0.4f;
                rimLight.direction = {0.0f, 0.5f, -1.0f};
                rimLight.intensity = 0.3f;
                ambientColor = {0.15f, 0.15f, 0.18f};
                break;
            case LightPreset::SOFT_STUDIO:
                keyLight.direction = {0.0f, -1.0f, -0.5f};
                keyLight.intensity = 0.9f;
                fillLight.direction = {-0.8f, -0.2f, 0.2f};
                fillLight.intensity = 0.6f;
                ambientColor = {0.25f, 0.25f, 0.28f};
                break;
            case LightPreset::DRAMATIC:
                keyLight.direction = {-0.8f, -0.8f, 0.0f};
                keyLight.intensity = 2.0f;
                fillLight.intensity = 0.1f;
                rimLight.intensity = 0.8f;
                ambientColor = {0.05f, 0.05f, 0.08f};
                break;
            default:
                break;
        }
    }
};

} // namespace clo3d
