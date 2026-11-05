#pragma once
#include <string>

namespace clo3d {
namespace ui {

enum class SelectionType {
    NONE,
    GARMENT,
    PATTERN_PANEL,
    PATTERN_EDGE,
    PATTERN_POINT,
    SEAM,
    DART,
    AVATAR,
    MATERIAL,
    SIMULATION_SOLVER,
    PRODUCTION_ITEM,
    AI_STEP
};

struct SelectionContext {
    SelectionType type = SelectionType::NONE;
    int primaryIndex = -1;
    int secondaryIndex = -1;
    std::string entityId;
    std::string name;

    void clear() {
        type = SelectionType::NONE;
        primaryIndex = -1;
        secondaryIndex = -1;
        entityId.clear();
        name.clear();
    }

    void selectPanel(int panelIdx, const std::string& panelName) {
        type = SelectionType::PATTERN_PANEL;
        primaryIndex = panelIdx;
        secondaryIndex = -1;
        entityId = "panel_" + std::to_string(panelIdx);
        name = panelName;
    }

    void selectSeam(int seamIdx, const std::string& seamName) {
        type = SelectionType::SEAM;
        primaryIndex = seamIdx;
        secondaryIndex = -1;
        entityId = "seam_" + std::to_string(seamIdx);
        name = seamName;
    }

    void selectAvatar(const std::string& avatarName) {
        type = SelectionType::AVATAR;
        primaryIndex = 0;
        entityId = "avatar_001";
        name = avatarName;
    }

    void selectMaterial(const std::string& matName) {
        type = SelectionType::MATERIAL;
        primaryIndex = 0;
        entityId = "mat_001";
        name = matName;
    }

    void selectSimulation() {
        type = SelectionType::SIMULATION_SOLVER;
        primaryIndex = 0;
        entityId = "xpbd_solver";
        name = "XPBD Physics Solver";
    }
};

} // namespace ui
} // namespace clo3d
