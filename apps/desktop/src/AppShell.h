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
#include "PatternWorkspacePanel.h"
#include "OutfitWorkspacePanel.h"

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
    // Render capture requested from the UI ("Render image"): the main loop reads the 3D scene region after rendering
    // and writes the PNG, then reports back with reportCapture.
    bool consumeCaptureRequest(std::string& path) {
        if (outfitWorkspace_.renderRequested) {   // Outfit Builder "Render image" (phase 13)
            outfitWorkspace_.renderRequested = false;
            path = outfitWorkspace_.renderPath();
            captureFromOutfit_ = true;
            return true;
        }
        if (!patternWorkspace_.renderRequested) return false;
        patternWorkspace_.renderRequested = false;
        path = patternWorkspace_.renderPath;
        captureFromOutfit_ = false;
        return true;
    }
    void reportCapture(bool ok, const std::string& path) {
        projectMessage_ = ok ? "Rendered " + path : "Render failed: " + path;
        if (captureFromOutfit_) outfitWorkspace_.renderDone(ok, path);
    }
    OutfitWorkspacePanel& outfitWorkspace() { return outfitWorkspace_; }
    const PatternWorkspacePanel& patternWorkspace() const { return patternWorkspace_; }
    const std::string& projectMessage() const { return projectMessage_; }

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
    bool showNewProjectModal_ = false;
    bool showOpenProjectModal_ = false;
    bool showSaveAsModal_ = false;
    char projectPath_[260] = "projects/active_garment.clo3d.json";
    char projectName_[128] = "Atelier Project";
    int newDocKindIndex_ = 4;
    std::string projectMessage_;
    std::string lastSubmittedPrompt_;
    std::string pendingApprovalPrompt_;
    std::string lastAgentDocumentPath_;

    // Sub-editors & panels
    PatternEditor patternEditor_;
    PatternWorkspacePanel patternWorkspace_;   // editable pattern documents (design commands)
    OutfitWorkspacePanel outfitWorkspace_;     // multi-garment outfit documents (Phase 12; design commands)
    bool captureFromOutfit_ = false;
    VisionAnalysisPanel visionPanel_;
    ConstructionTreePanel constructionTree_;
    ReconstructionWorkspacePanel reconstructionPanel_;

    std::vector<std::string> chatLog_;
    std::vector<std::string> toolTrace_;
    char aiPrompt_[256] = "Create an oversized T-shirt with 3cm longer sleeves";
    std::future<BackendCallResult> agentRequest_;
    bool agentRequestActive_ = false;
    // Long-running agent jobs (e.g. engine garment analysis): followed until terminal, polled one at a time
    // (GET /api/v1/jobs/{id}); the engine's report is shown when the job completes.
    struct AgentJob {
        std::string id, tool, status = "RUNNING", report, error;
        double progress = 0.0;
    };
    std::vector<AgentJob> agentJobs_;
    std::future<BackendCallResult> jobPoll_;
    bool jobPollActive_ = false;
    size_t jobPollIndex_ = 0;
    double lastJobPoll_ = 0.0;
    std::future<BackendCallResult> jobCancel_;
    bool jobCancelActive_ = false;
    void pollAgentJobs();
    std::string agentStatus_ = "Backend idle";
    std::string agentRequestId_;
    uint64_t agentRevision_ = 0;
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
    void renderProjectModals();
    // Phase 14: Save / Discard / Cancel for a pending document replacement (SimulationSession::replaceDocument).
    void renderUnsavedChangesDialog();
    bool unsavedDialogOpen_ = false;
    char unsavedSavePath_[260] = "";
    std::string unsavedDialogMessage_;
    void submitAgentRequest(const std::string& prompt, bool approved);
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
        if (session.hasActiveDocument() && session.garmentDocument().appearance.customColor) {
            const auto& app = session.garmentDocument().appearance;
            viewOptions_.garmentColor = app.color;
            viewOptions_.garmentRoughness = app.roughness;
            viewOptions_.showDetails = app.showDetails;
            return;
        }
        viewOptions_.garmentColor = session.fabric().baseColor;
        viewOptions_.garmentRoughness = session.fabric().roughness;
        if (session.isDocumentGarment()) applySceneSettings(session, true);
    }

    // Document scene settings (render-only): background, light (exposure), avatar visibility, and with `camera` the
    // camera preset (three_quarter = the front preset orbited 35 degrees).
    void applySceneSettings(const SimulationSession& session, bool camera) {
        const auto& sc = session.garmentDocument().scene;
        viewOptions_.background = sc.background;
        viewOptions_.exposure = sc.lightIntensity;
        viewOptions_.showAvatar = sc.showAvatar;
        if (!camera) return;
        if (sc.camera == "back") camera_.applyPreset(Camera::Preset::Back);
        else if (sc.camera == "left") camera_.applyPreset(Camera::Preset::Left);
        else if (sc.camera == "right") camera_.applyPreset(Camera::Preset::Right);
        else camera_.applyPreset(Camera::Preset::Front);
        if (sc.camera == "three_quarter") { camera_.yaw += 35.0f; camera_.setFraming(camera_.target.y, camera_.distance); }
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
