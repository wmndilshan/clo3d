#pragma once
#include <glad/glad.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <functional>
#include <string>
#include <vector>
#include <future>

#include "UITheme.h"
#include "StudioUI.h"
#include "SelectionContext.h"
#include "UICommand.h"
#include "cpp/core/AppState.h"
#include "cpp/commands/Command.h"
#include "cpp/editor/PatternEditor.h"
#include "cpp/editor/VisionAnalysisPanel.h"
#include "cpp/network/BackendClient.h"
#include "ViewportRenderer.h"
#include "GarmentWorkUi.h"
#include "ConstructionTreePanel.h"
#include "ReconstructionWorkspacePanel.h"
#include "EditingContextsUi.h"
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
        captureFromSnapshot_ = false;
        if (outfitWorkspace_.renderRequested) {   // Outfit Builder "Render image" (phase 13)
            outfitWorkspace_.renderRequested = false;
            path = outfitWorkspace_.renderPath();
            captureFromOutfit_ = true;
            return true;
        }
        if (snapshotRequested_) {                 // 3D toolbar "Snapshot"
            snapshotRequested_ = false;
            path = snapshotPath_;
            captureFromOutfit_ = false;
            captureFromSnapshot_ = true;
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
        if (captureFromSnapshot_)
            addNote(ok ? "Snapshot saved to " + path : "I couldn't save the snapshot to " + path + ".");
    }
    // The 3D scene is drawn from a draw callback in the 3D window's draw list, so later UI (menus, dialogs,
    // tooltips) correctly draws on top of it. `draw` renders the scene into sceneOverlayBounds().
    void setSceneDraw(std::function<void()> draw) { sceneDraw_ = std::move(draw); }
    // Automated captures (--render / --screenshot): no status pills drawn over the 3D scene.
    void setQuietScene(bool quiet) { quietScene_ = quiet; }
    // Launch option: start with a side panel open ("library", "history" or "assistant").
    void openSidePanel(const std::string& name) {
        forcedSidePanel_ = true;
        leftPanelOpen_ = true;
        leftTab_ = name == "history" ? LeftTab::History : name == "assistant" ? LeftTab::Assistant : LeftTab::Library;
    }
    // Closing the application ends the open document, so it takes the same guard as New / Open. Every way to close
    // (File > Exit, Alt+F4, the title bar, the command palette) only sets GLFW's close flag; the main loop turns that
    // flag into this request. Returns true when the application may close now; otherwise the "Unsaved changes" question
    // is open and closeApproved() becomes true if the user answers Save and continue / Discard changes.
    bool requestClose();
    bool closeApproved() const { return closeApproved_; }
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

    std::vector<std::string> chatLog_;     // activity log (shown in the History tab)
    std::vector<std::string> toolTrace_;
    // Assistant conversation (friendly chat; the backend's own text is kept as "details").
    struct ChatStep {
        enum class State { Done, Waiting, Blocked, Started } state = State::Done;
        std::string text;
    };
    struct ChatMessage {
        enum class Role { User, Assistant, Note } role = Role::Assistant;
        std::string text;
        std::vector<ChatStep> steps;
        std::string details;          // the agent's raw summary / error, shown on request
        bool askApproval = false;     // shows "Yes, apply it" / "Not now" while it is the latest question
    };
    std::vector<ChatMessage> chat_;
    char chatInput_[1024] = "";
    bool chatScrollToBottom_ = true;
    bool chatFocusInput_ = false;
    void addNote(const std::string& text) {
        chat_.push_back({ChatMessage::Role::Note, text, {}, {}, false});
        chatScrollToBottom_ = true;
        chatLog_.push_back(text);
    }
    void sendChat(const std::string& text);
    void pollAgentResponse();
    // An answer from the assistant service that cannot be read (wrong types, broken text) must not end the application.
    void pollAssistant();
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
    std::string agentStatus_ = "Ready when you are";
    std::string agentRequestId_;
    uint64_t agentRevision_ = 0;
    bool sceneOverlayValid_ = false;
    ImVec2 sceneOverlayOrigin_ = ImVec2(0.0f, 0.0f);
    ImVec2 sceneOverlaySize_ = ImVec2(0.0f, 0.0f);

    void renderTopAppBar(GLFWwindow* window);
    // Studio layout (CLO-style): side tabs | Library / History / Assistant | 3D window | 2D pattern window |
    // Object Browser over the Character & Garment Studio. Implemented in AppShellStudio.cpp.
    enum class LeftTab { Library, History, Assistant };
    LeftTab leftTab_ = LeftTab::Library;
    bool leftPanelOpen_ = true;
    bool forcedSidePanel_ = false;
    float leftWidth_ = 270.0f;
    float rightWidth_ = 350.0f;
    float splitRatio_ = 0.55f;          // 3D window share of the centre area
    bool splitDragged_ = false;         // the user moved the 3D|2D splitter (then their ratio always wins)
    float objectBrowserHeight_ = 300.0f;
    void renderSideTabs(float height);
    void renderLeftPanel();
    void renderLibrary();
    void renderHistory();
    void renderAssistant(bool fullPage);
    void render3DWindow(const ImVec2& size, bool useGPUBackend);
    void render2DWindow(const ImVec2& size);
    // Read-only 2D view of the garment on the avatar (registered garments): pieces laid out side by side.
    void renderGarmentPatternCanvas();
    ImVec2 pattern2DPan_ = ImVec2(0.0f, 0.0f);
    float pattern2DZoom_ = 1.0f;
    int pattern2DSelected_ = -1;
    bool pattern2DFit_ = true;
    void renderObjectBrowser();
    void renderModeSwitcher();
    void renderStatusBar(
        bool isSimulating,
        bool useGPUBackend,
        GPUXPBDClothSolver& gpuSolver
    );
    bool splitter(const char* id, bool vertical, float thickness, float length, float* value, float minValue,
                  float maxValue, float direction);
    // Library
    int libCategory_ = 0;
    char libSearch_[96] = "";
    std::string libSelected_;
    std::vector<std::string> projectFiles_;
    double projectScanTime_ = -100.0;
    void scanProjectFiles();
    void openProjectFromLibrary(const std::string& path);
    // Object Browser
    int objectTab_ = 0;
    std::string selectedFabric_;
    std::string selectedInstance_;
    MeasuredFabricSection measuredFabric_;
    float fabricColorEdit_[3] = {0.5f, 0.5f, 0.5f};
    float fabricRoughEdit_ = 0.85f;
    std::string fabricEditFor_;
    bool runDesignCommand(const nlohmann::json& cmd);
    // 3D view
    bool studioBackground_ = false;
    Vec3 savedBackground_{0.075f, 0.085f, 0.105f};
    bool snapshotRequested_ = false;
    bool captureFromSnapshot_ = false;
    std::string snapshotPath_;
    int snapshotCount_ = 0;
    std::function<void()> sceneDraw_;
    bool quietScene_ = false;
    bool wornLookHeld_ = false;
    uint64_t wornInstalls_ = 0;
    static void sceneDrawCallback(const ImDrawList* list, const ImDrawCmd* cmd);
    std::string userName_;

    void renderEngineeringDiagnostics(
        XPBDClothSolver& cpuSolver,
        GPUXPBDClothSolver& gpuSolver,
        bool useGPUBackend,
        float lastSimStepMs
    );
    void renderProjectModals();
    // Phase 14: Save / Discard / Cancel for a pending document replacement (SimulationSession::replaceDocument).
    void renderUnsavedChangesDialog();
    bool closeApproved_ = false;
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
    // Phase 15: edit state of the saree / footwear / accessory settings, and recovered work.
    void setEditingContexts(EditingContexts* contexts, RecoverySession* recovery) { contexts_ = contexts; recovery_ = recovery; }
    void showAccessoriesTab(bool on) { showAccessoriesTab_ = on; }   // automation: keep the studio window on the Accessories tab
private:
    bool showOutfitTab_ = false;
    FootwearSession* footwear_ = nullptr;
    FootwearPanel footwearPanel_;
    bool showFootwearTab_ = false;
    AccessoriesSession* accessories_ = nullptr;
    AccessoriesPanel accessoriesPanel_;
    bool showAccessoriesTab_ = false;
    EditingContexts* contexts_ = nullptr;
    RecoverySession* recovery_ = nullptr;
    EditingContextsUi contextsUi_;
    // Outfit tab: saree blouse, saree draping, saree design, fabric, simulation, inspection, save / load.
    void renderOutfitTab(SimulationSession& session);
    std::string outfitMessage_;
    char uniformPath_[260] = "school_uniform.json";
    std::string uniformMessage_;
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
        // The avatar still wears another garment or fabric: that one keeps its look until the new one is installed.
        wornLookHeld_ = session.garmentInstalled() && session.garmentWorkPending();
        if (session.hasActiveDocument() && session.garmentDocument().appearance.customColor) {
            const auto& app = session.garmentDocument().appearance;
            viewOptions_.garmentColor = app.color;
            viewOptions_.garmentRoughness = app.roughness;
            viewOptions_.showDetails = app.showDetails;
            return;
        }
        const FabricPreset& selected = FabricPresets::get(session.fabricPreset());
        viewOptions_.garmentColor = selected.baseColor;
        viewOptions_.garmentRoughness = selected.roughness;
        if (session.isDocumentGarment()) applySceneSettings(session, true);
    }

    // Every frame: the look the garment on the avatar is drawn with.
    void updateWornLook(const SimulationSession& session) {
        if (session.garmentInstalls() != wornInstalls_) { wornInstalls_ = session.garmentInstalls(); wornLookHeld_ = false; }
        if (wornLookHeld_) return;
        viewOptions_.wornColor = viewOptions_.garmentColor;
        viewOptions_.wornRoughness = viewOptions_.garmentRoughness;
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
