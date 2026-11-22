#pragma once
#include <glad/glad.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <string>
#include <vector>
#include <future>

#include "UITheme.h"
#include "SelectionContext.h"
#include "UICommand.h"
#include "cpp/core/AppState.h"
#include "cpp/commands/Command.h"
#include "cpp/editor/PatternEditor.h"
#include "cpp/editor/VisionAnalysisPanel.h"
#include "cpp/network/BackendClient.h"
#include "ViewportRenderer.h"
#include "ConstructionTreePanel.h"
#include "ReconstructionWorkspacePanel.h"
#include "FootwearPanel.h"
#include "AccessoriesPanel.h"

namespace clo3d {
namespace ui {

enum class WorkspaceType {
    DESIGN,
    PATTERN,
    SIMULATION,
    AVATAR,
    MATERIAL,
    RENDER,
    PRODUCTION,
    AI_COPILOT,
    REVIEW,
    ENGINEERING
};

struct ViewportState {
    enum class Mode { VIEW_2D, VIEW_3D, SPLIT_2D_3D } mode = Mode::SPLIT_2D_3D;
    bool showWireframe = false;
    bool showGrid = true;
    bool showAvatar = true;
    bool showSeamAllowance = true;
    bool isFullscreen = false;
    int activeCameraPreset = 0; // 0=Perspective, 1=Front, 2=Back, 3=Left, 4=Right
};

class AppShell {
public:
    AppShell();
    ~AppShell() = default;

    void initialize(AppState* appState, CommandHistory* cmdHistory, GLFWwindow* window);

    void renderFrame(
        GLFWwindow* window,
        AppState& appState,
        CommandHistory& cmdHistory,
        SimulationSession& simulation,
        float lastSimStepMs
    );

    SceneOverlayBounds sceneOverlayBounds() const;

    WorkspaceType getActiveWorkspace() const { return activeWorkspace_; }
    void setWorkspace(WorkspaceType ws) { activeWorkspace_ = ws; }

private:
    bool collapseStudioAtStart_ = false;
    AppState* appState_ = nullptr;
    CommandHistory* cmdHistory_ = nullptr;

    WorkspaceType activeWorkspace_ = WorkspaceType::DESIGN;
    SelectionContext selectionContext_;
    ViewportState viewportState_;

    // Panel Resizable Dimensions
    float sidebarWidth_ = 260.0f;
    float inspectorWidth_ = 320.0f;
    float bottomPanelHeight_ = 200.0f;

    bool sidebarCollapsed_ = false;
    bool inspectorCollapsed_ = false;
    bool bottomPanelCollapsed_ = false;
    bool showCommandPalette_ = false;
    bool showDeveloperDiagnostics_ = false;

    // Sub-editors & panels
    PatternEditor patternEditor_;
    VisionAnalysisPanel visionPanel_;
    ConstructionTreePanel constructionTree_;
    ReconstructionWorkspacePanel reconstructionPanel_;

    std::vector<std::string> chatLog_;
    std::vector<std::string> toolTrace_;
    char aiPrompt_[256] = "Create an oversized T-shirt with 3cm longer sleeves";
    std::future<BackendCallResult> agentRequest_;
    bool agentRequestActive_ = false;
    std::string agentStatus_ = "Backend idle";
    std::string agentRequestId_;
    uint64_t agentRevision_ = 1;
    bool sceneOverlayValid_ = false;
    ImVec2 sceneOverlayOrigin_ = ImVec2(0.0f, 0.0f);
    ImVec2 sceneOverlaySize_ = ImVec2(0.0f, 0.0f);

    void renderTopAppBar(GLFWwindow* window);
    void renderToolSidebar();
    void renderMainViewport(
        XPBDClothSolver& cpuSolver,
        GPUXPBDClothSolver& gpuSolver,
        GarmentMesh& clothMesh,
        bool useGPUBackend
    );
    void renderAICopilot();
    void renderContextInspector(
        XPBDClothSolver& cpuSolver,
        GPUXPBDClothSolver& gpuSolver,
        GarmentMesh& clothMesh,
        bool& useGPUBackend,
        bool& isSimulating
    );
    void renderBottomPanel(
        XPBDClothSolver& cpuSolver,
        GPUXPBDClothSolver& gpuSolver,
        bool& useGPUBackend,
        bool& isSimulating,
        float lastSimStepMs
    );
    void renderStatusBar(
        bool isSimulating,
        bool useGPUBackend,
        GPUXPBDClothSolver& gpuSolver
    );

    void renderEngineeringDiagnostics(
        XPBDClothSolver& cpuSolver,
        GPUXPBDClothSolver& gpuSolver,
        bool useGPUBackend,
        float lastSimStepMs
    );
    // Character & garment studio window (avatar, animation, garment fitting, rendering controls).
    void renderCharacterStudio(SimulationSession& session);
public:
    void showOutfitTab(bool on) { showOutfitTab_ = on; }   // automation: keep the studio window on the Outfit tab
    void setFootwear(FootwearSession* footwear) { footwear_ = footwear; }
    void showFootwearTab(bool on) { showFootwearTab_ = on; }   // automation: keep the studio window on the Footwear tab
    void setAccessories(AccessoriesSession* accessories) { accessories_ = accessories; }
    void showAccessoriesTab(bool on) { showAccessoriesTab_ = on; }   // automation: keep the studio window on the Accessories tab
private:
    bool showOutfitTab_ = false;
    FootwearSession* footwear_ = nullptr;
    FootwearPanel footwearPanel_;
    bool showFootwearTab_ = false;
    AccessoriesSession* accessories_ = nullptr;
    AccessoriesPanel accessoriesPanel_;
    bool showAccessoriesTab_ = false;
    // Outfit tab: saree blouse, saree draping, saree design, fabric, simulation, inspection, save / load.
    void renderOutfitTab(SimulationSession& session);
    std::string outfitMessage_;
    // Orbit (LMB drag), pan (RMB/MMB drag) and zoom (wheel) over the 3D canvas that is currently being laid out.
    void handleViewportCameraInput();

public:
    Camera& camera() { return camera_; }
    ViewportOptions& viewportOptions() { return viewOptions_; }
    void setViewportMode3D() { viewportState_.mode = ViewportState::Mode::VIEW_3D; }
    void setStudioCollapsedAtStart(bool c) { collapseStudioAtStart_ = c; }   // launch option, for unobstructed captures
    // Colour and roughness from the current garment's fabric preset (called when the garment or preset changes).
    void applyFabricLook(const SimulationSession& session) {
        if (session.garmentKind() == GarmentKind::LegacyShell) return;
        viewOptions_.garmentColor = session.fabric().baseColor;
        viewOptions_.garmentRoughness = session.fabric().roughness;
    }

private:
    Camera camera_;
    ViewportOptions viewOptions_;
    SimulationSession* session_ = nullptr;
    char bvhPath_[260] = "";
    float bvhScale_ = 0.01f;
    std::string bvhMessage_;

    void registerSystemCommands(GLFWwindow* window);
};

} // namespace ui
} // namespace clo3d
