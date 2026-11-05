#pragma once
#include <string>
#include <algorithm>
#include <cmath>

namespace clo3d {

enum class ClothLODLevel {
    LOD0_ULTRA    = 0,
    LOD1_HIGH     = 1,
    LOD2_STANDARD = 2,
    LOD3_PREVIEW  = 3
};

struct ClothLODConfig {
    ClothLODLevel currentLevel = ClothLODLevel::LOD1_HIGH;
    bool enableDistanceLOD = true;
    float lod0DistanceCutoff = 1.5f;
    float lod1DistanceCutoff = 3.0f;
    float lod2DistanceCutoff = 5.0f;
    bool isUserInteracting = false;
    ClothLODLevel activeQualityOverride = ClothLODLevel::LOD1_HIGH;
};

class ClothLODManager {
public:
    static ClothLODManager& instance() {
        static ClothLODManager inst;
        return inst;
    }

    ClothLODLevel evaluateLOD(float cameraDistanceMeters, bool isInteracting) {
        if (isInteracting) {
            // Interactive editing downgrade rule (LOD3/PREVIEW)
            return ClothLODLevel::LOD3_PREVIEW;
        }

        if (!m_config.enableDistanceLOD) {
            return m_config.activeQualityOverride;
        }

        if (cameraDistanceMeters < m_config.lod0DistanceCutoff) {
            return ClothLODLevel::LOD0_ULTRA;
        } else if (cameraDistanceMeters < m_config.lod1DistanceCutoff) {
            return ClothLODLevel::LOD1_HIGH;
        } else if (cameraDistanceMeters < m_config.lod2DistanceCutoff) {
            return ClothLODLevel::LOD2_STANDARD;
        } else {
            return ClothLODLevel::LOD3_PREVIEW;
        }
    }

    void setConfig(const ClothLODConfig& config) { m_config = config; }
    ClothLODConfig& getConfig() { return m_config; }

private:
    ClothLODManager() = default;
    ClothLODConfig m_config;
};

class DynamicResolutionScaler {
public:
    DynamicResolutionScaler(float targetFrameTimeMs = 16.66f)
        : m_targetFrameTimeMs(targetFrameTimeMs) {}

    float update(float currentFrameTimeMs) {
        if (!m_enabled) return 1.0f;

        if (currentFrameTimeMs > m_targetFrameTimeMs * 1.15f) {
            // Overloaded: reduce resolution scale gradually
            m_currentScale = std::max(m_minScale, m_currentScale - 0.05f);
        } else if (currentFrameTimeMs < m_targetFrameTimeMs * 0.85f) {
            // Headroom available: restore scale gradually
            m_currentScale = std::min(m_maxScale, m_currentScale + 0.02f);
        }
        return m_currentScale;
    }

    void setEnabled(bool enable) { m_enabled = enable; }
    bool isEnabled() const { return m_enabled; }
    float getCurrentScale() const { return m_currentScale; }

private:
    float m_targetFrameTimeMs = 16.66f;
    float m_minScale = 0.75f;
    float m_maxScale = 1.0f;
    float m_currentScale = 1.0f;
    bool m_enabled = true;
};

} // namespace clo3d
