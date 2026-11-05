#pragma once
#include "Types.h"
#include "../garment/Garment.h"
#include <vector>
#include <string>
#include <cstdint>

namespace clo3d {

struct SceneState {
    std::vector<EntityId> entities;
};

struct SelectionState {
    EntityId selectedEntity;
    PanelId selectedPanel;
};

struct UIState {
    bool wireframeMode = false;
    bool showGrid = true;
    bool showAxes = true;
};

struct JobState {
    int activeJobs = 0;
};

struct AppState {
    uint64_t sceneRevision = 1;
    Garment activeGarment;
    SceneState scene;
    SelectionState selection;
    UIState ui;
    JobState jobs;

    void incrementRevision() {
        sceneRevision++;
    }
};

} // namespace clo3d
