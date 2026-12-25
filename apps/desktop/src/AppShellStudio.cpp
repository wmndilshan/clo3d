// Studio layout of the desktop app (CLO-style): menu bar with a mode switcher, a strip of side tabs
// (Library / History / Assistant), the 3D garment window and the 2D pattern window side by side, and the
// Object Browser above the docked Character & Garment Studio. The design assistant is a chat that plans through
// the governed backend agent; changes to the design always wait for the user's approval.
#include "AppShell.h"
#include "cpp/tools/ToolRegistry.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>

namespace clo3d {
namespace ui {

namespace fs = std::filesystem;
using namespace studio;

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool matches(const std::string& text, const char* query) {
    if (!query || !*query) return true;
    return lower(text).find(lower(query)) != std::string::npos;
}

// "modify_sleeve_length" -> "Modify sleeve length".
std::string humanizeTool(const std::string& tool) {
    std::string s = tool;
    for (char& c : s)
        if (c == '_' || c == '.') c = ' ';
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s.empty() ? std::string("A step") : s;
}

// Plain-language reason for a typed error code from the agent.
std::string friendlyReason(const std::string& code) {
    if (code == "APPROVAL_REQUIRED") return "waiting for your OK";
    if (code == "MISSING_SAVE_PATH") return "the project needs to be saved first";
    if (code == "DOCUMENT_NOT_FOUND") return "there's no open project for me to work on yet";
    if (code == "REVISION_CONFLICT" || code == "DOCUMENT_CHANGED") return "the design changed while I was working on it";
    if (code == "UNSAVED_CHANGES") return "the current project has unsaved changes; save it first, or tell me to discard them";
    if (code == "VALIDATION_ERROR" || code == "INVALID_PARAMS" || code == "INVALID_ARGUMENTS") return "some of the values didn't look right";
    if (code == "PERMISSION_DENIED" || code == "FORBIDDEN") return "that action isn't allowed here";
    if (code == "UNSUPPORTED_GARMENT") return "I can make tops, dresses, skirts, trousers or shorts, and jumpsuits, but not that yet";
    if (code == "NO_PROPOSAL") return "there are no fit changes to apply yet; ask me to improve the fit first";
    if (code == "FILE_EXISTS") return "a file with that name already exists";
    if (code == "HAND_EDITS") return "you edited this pattern by hand, and redrafting it would lose that";
    if (code == "BACKEND_UNAVAILABLE") return "the engine isn't available right now";
    if (code == "TOOL_EXECUTION_ERROR") return "something went wrong while running it";
    if (code.empty()) return "it didn't go through";
    std::string s = lower(code);
    for (char& c : s)
        if (c == '_') c = ' ';
    return s;
}

ImVec4 toVec4(const Vec3& c, float a = 1.0f) { return ImVec4(c.x, c.y, c.z, a); }

std::string fileName(const std::string& path) {
    if (path.empty()) return path;
    return fs::path(path).filename().string();
}

const char* kLightingNames[] = {"Studio key + fill", "Soft overcast", "Back-lit rim"};

const GarmentKind kLibraryGarments[] = {
    GarmentKind::SetInSleeveTee, GarmentKind::FittedTee, GarmentKind::Blouse, GarmentKind::SareeBlouse,
    GarmentKind::SareeOutfit, GarmentKind::Jeans, GarmentKind::DenimShorts, GarmentKind::BoxerShorts,
    GarmentKind::Briefs, GarmentKind::BoxerBriefs, GarmentKind::RevisedSkirt, GarmentKind::Skirt,
    GarmentKind::SchoolUniform, GarmentKind::LegacyShell};

} // namespace

// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// Frame
// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

void AppShell::renderFrame(GLFWwindow* window, AppState& appState, CommandHistory& cmdHistory,
                           SimulationSession& simulation, float lastSimStepMs) {
    appState_ = &appState;
    cmdHistory_ = &cmdHistory;
    session_ = &simulation;
    auto& cpuSolver = simulation.cpuSolver();
    auto& gpuSolver = simulation.gpuSolver();
    bool& isSimulating = simulation.isSimulating();
    bool& useGPUBackend = simulation.useGPUBackend();
    (void)cpuSolver;

    ImGuiIO& io = ImGui::GetIO();
    if (!io.WantCaptureKeyboard) {
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_K)) showCommandPalette_ = !showCommandPalette_;
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N)) showNewProjectModal_ = true;
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O)) showOpenProjectModal_ = true;
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S)) {
            if (!session_->documentPath().empty()) session_->saveProjectDocument(session_->documentPath(), projectMessage_);
            else showSaveAsModal_ = true;
        }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) CommandRegistry::instance().execute("edit_undo");
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y)) CommandRegistry::instance().execute("edit_redo");
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F11)) CommandRegistry::instance().execute("view_fullscreen");
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_J)) {
            leftTab_ = LeftTab::Assistant;
            leftPanelOpen_ = true;
            chatFocusInput_ = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Space)) isSimulating = !isSimulating;
    }

    pollAssistant();
    updateWornLook(simulation);

    ImGuiViewport* vp = ImGui::GetMainViewport();
    static bool firstFrame = true;
    if (firstFrame) {
        // Small windows (automation runs are 1400 px wide) start with the library folded into its side tab so the
        // 3D and 2D windows keep their room; a maximised window shows it.
        if (!forcedSidePanel_) leftPanelOpen_ = vp->WorkSize.x >= 1600.0f;
        firstFrame = false;
    }
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);
    const ImGuiWindowFlags masterFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
                                         ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoScrollbar |
                                         ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, Palette::panelDark());
    ImGui::Begin("AppMasterWindow", nullptr, masterFlags);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    renderTopAppBar(window);

    const float menuH = ImGui::GetFrameHeight();
    const float statusH = ImGui::GetFrameHeight() + 6.0f;
    const float totalW = vp->WorkSize.x;
    const float bodyH = std::max(100.0f, vp->WorkSize.y - menuH - statusH);
    const bool automation = showOutfitTab_ || showAccessoriesTab_ || showFootwearTab_;
    const bool focus = viewportState_.isFullscreen;
    const float gap = 5.0f;

    rightWidth_ = std::clamp(rightWidth_, 300.0f, std::max(300.0f, std::min(560.0f, totalW * 0.42f)));
    objectBrowserHeight_ = automation ? ImGui::GetFontSize() + 12.0f
                                      : std::clamp(objectBrowserHeight_, 120.0f, std::max(120.0f, bodyH - 180.0f));
    const float tabsW = 30.0f;
    const float leftW = (!focus && leftPanelOpen_) ? std::clamp(leftWidth_, 220.0f, std::max(220.0f, totalW * 0.35f)) : 0.0f;

    // Side tabs.
    ImGui::SetCursorPos(ImVec2(0.0f, menuH));
    ImGui::BeginChild("SideTabs", ImVec2(tabsW, bodyH), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    renderSideTabs(bodyH);
    ImGui::EndChild();
    float x = tabsW;

    // Library / History / Assistant.
    if (leftW > 0.0f) {
        ImGui::SetCursorPos(ImVec2(x, menuH));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::panel());
        ImGui::BeginChild("LeftPanel", ImVec2(leftW, bodyH), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleColor();
        renderLeftPanel();
        ImGui::EndChild();
        x += leftW;
        ImGui::SetCursorPos(ImVec2(x, menuH));
        splitter("##split_left", true, gap, bodyH, &leftWidth_, 220.0f, totalW * 0.45f, 1.0f);
        x += gap;
    }

    // Right column (Object Browser; the studio window is docked below it).
    const float rightX = totalW - rightWidth_;
    ImGui::SetCursorPos(ImVec2(rightX - gap, menuH));
    splitter("##split_right", true, gap, bodyH, &rightWidth_, 300.0f, totalW * 0.45f, -1.0f);
    ImGui::SetCursorPos(ImVec2(rightX, menuH));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::panel());
    ImGui::BeginChild("ObjectBrowser", ImVec2(rightWidth_, objectBrowserHeight_), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    renderObjectBrowser();
    ImGui::EndChild();

    // Centre: 3D garment window and 2D pattern window.
    const float centreW = std::max(200.0f, rightX - gap - x);
    sceneOverlayValid_ = false;
    ImGui::SetCursorPos(ImVec2(x, menuH));
    if (activeWorkspace_ == WorkspaceType::AI_COPILOT) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::panel());
        ImGui::BeginChild("AssistantPage", ImVec2(centreW, bodyH), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleColor();
        renderAssistant(true);
        ImGui::EndChild();
    } else if (viewportState_.mode == ViewportState::Mode::VIEW_3D) {
        render3DWindow(ImVec2(centreW, bodyH), useGPUBackend);
    } else if (viewportState_.mode == ViewportState::Mode::VIEW_2D) {
        render2DWindow(ImVec2(centreW, bodyH));
    } else {
        float w3 = std::round((centreW - gap) * std::clamp(splitRatio_, 0.2f, 0.8f));
        // A pattern project's 2D window carries its tool column as well as the drawing canvas: give it room for both
        // (about 640 px) while the 3D window keeps at least 35%.
        if (session_->isCustomPattern() && !splitDragged_) {
            const float maxW3 = std::max((centreW - gap) * 0.35f, centreW - gap - 640.0f);
            w3 = std::min(w3, std::round(maxW3));
        }
        render3DWindow(ImVec2(w3, bodyH), useGPUBackend);
        ImGui::SetCursorPos(ImVec2(x + w3, menuH));
        if (splitter("##split_centre", true, gap, bodyH, &w3, (centreW - gap) * 0.2f, (centreW - gap) * 0.8f, 1.0f))
        {
            splitRatio_ = w3 / std::max(1.0f, centreW - gap);
            splitDragged_ = true;
        }
        ImGui::SetCursorPos(ImVec2(x + w3 + gap, menuH));
        render2DWindow(ImVec2(centreW - gap - w3, bodyH));
    }

    // Status bar.
    ImGui::SetCursorPos(ImVec2(0.0f, menuH + bodyH));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::titleBar());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 3.0f));
    ImGui::BeginChild("StatusBar", ImVec2(totalW, statusH), ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    renderStatusBar(isSimulating, useGPUBackend, gpuSolver);
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    ImGui::End();

    if (showCommandPalette_) CommandRegistry::instance().renderCommandPalette(&showCommandPalette_);
    if (showDeveloperDiagnostics_) renderEngineeringDiagnostics(cpuSolver, gpuSolver, useGPUBackend, lastSimStepMs);
    renderCharacterStudio(simulation);
    renderProjectModals();
}

bool AppShell::splitter(const char* id, bool vertical, float thickness, float length, float* value, float minValue,
                        float maxValue, float direction) {
    ImGui::InvisibleButton(id, vertical ? ImVec2(thickness, length) : ImVec2(length, thickness));
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    if (hovered || active) ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, u32(Palette::panelDark()));
    if (hovered || active) dl->AddRectFilled(a, b, u32(active ? Palette::accent() : Palette::accentSoft()));
    if (!active) return false;
    const ImGuiIO& io = ImGui::GetIO();
    const float d = (vertical ? io.MouseDelta.x : io.MouseDelta.y) * direction;
    if (d == 0.0f) return false;
    *value = std::clamp(*value + d, minValue, std::max(minValue, maxValue));
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// Menu bar
// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

void AppShell::renderTopAppBar(GLFWwindow* window) {
    if (!ImGui::BeginMenuBar()) return;
    // Brand mark.
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float h = ImGui::GetFrameHeight();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(p.x + 2.0f, p.y + 3.0f), ImVec2(p.x + h - 2.0f, p.y + h - 3.0f), u32(Palette::accent()), 5.0f);
        ImGui::PushFont(fonts().strong, 0.0f);
        const ImVec2 ts = ImGui::CalcTextSize("A");
        dl->AddText(ImVec2(p.x + (h - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), u32(rgb(255, 255, 255)), "A");
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(h + 2.0f, h));
    }
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Project...", "Ctrl+N")) showNewProjectModal_ = true;
        if (ImGui::MenuItem("Open Project...", "Ctrl+O")) showOpenProjectModal_ = true;
        if (ImGui::MenuItem("Save Project", "Ctrl+S", false, session_ && session_->hasActiveDocument())) {
            if (!session_->documentPath().empty()) session_->saveProjectDocument(session_->documentPath(), projectMessage_);
            else showSaveAsModal_ = true;
        }
        if (ImGui::MenuItem("Save Project As...", nullptr, false, session_ && session_->hasActiveDocument()))
            showSaveAsModal_ = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Save 3D snapshot (PNG)")) {
            std::error_code ec;
            fs::create_directories("renders", ec);
            char stamp[32];
            const std::time_t now = std::time(nullptr);
            std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", std::localtime(&now));
            snapshotPath_ = std::string("renders/snapshot_") + stamp + "_" + std::to_string(++snapshotCount_) + ".png";
            snapshotRequested_ = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Exit", "Alt+F4")) glfwSetWindowShouldClose(window, true);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z")) CommandRegistry::instance().execute("edit_undo");
        if (ImGui::MenuItem("Redo", "Ctrl+Y")) CommandRegistry::instance().execute("edit_redo");
        ImGui::Separator();
        if (ImGui::MenuItem("Search commands...", "Ctrl+K")) showCommandPalette_ = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("3D Garment")) {
        bool& sim = session_->isSimulating();
        if (ImGui::MenuItem(sim ? "Pause simulation" : "Simulate", "Space")) sim = !sim;
        if (ImGui::MenuItem("Re-fit garment")) session_->resetGarment();
        if (ImGui::MenuItem("Cancel fit", nullptr, false, session_->garmentWorkPending())) session_->cancelGarmentWork();
        bool accurate = session_->accurateCloth();
        if (ImGui::MenuItem("Accurate cloth (8 substeps)", nullptr, &accurate))
            session_->setAccurateCloth(accurate);
        ImGui::Separator();
        ImGui::MenuItem("Show avatar", nullptr, &viewOptions_.showAvatar);
        ImGui::MenuItem("Show garment", nullptr, &viewOptions_.showGarment);
        ImGui::MenuItem("Wireframe", nullptr, &viewOptions_.wireframe);
        ImGui::MenuItem("Stitching and trims", nullptr, &viewOptions_.showDetails);
        ImGui::MenuItem("Floor", nullptr, &viewOptions_.showFloor);
        ImGui::Separator();
        if (ImGui::MenuItem("Front view")) camera_.applyPreset(Camera::Preset::Front);
        if (ImGui::MenuItem("Back view")) camera_.applyPreset(Camera::Preset::Back);
        if (ImGui::MenuItem("Left view")) camera_.applyPreset(Camera::Preset::Left);
        if (ImGui::MenuItem("Right view")) camera_.applyPreset(Camera::Preset::Right);
        if (ImGui::MenuItem("Frame the avatar")) camera_.reset();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("2D Pattern")) {
        const char* tools[] = {"Select / move", "Add panel", "Add dart", "Add pleat", "Add notch"};
        for (int i = 0; i < 5; ++i)
            if (ImGui::MenuItem(tools[i], nullptr, patternEditor_.currentToolMode == i)) patternEditor_.currentToolMode = i;
        ImGui::Separator();
        ImGui::MenuItem("Grid", nullptr, &patternEditor_.showGrid);
        ImGui::MenuItem("Seam allowance", nullptr, &patternEditor_.showSeamAllowance);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Avatar")) {
        ImGui::MenuItem("Show avatar", nullptr, &viewOptions_.showAvatar);
        ImGui::MenuItem("Skin shading", nullptr, &viewOptions_.skinShading);
        MotionController& motion = session_->motion();
        if (ImGui::BeginMenu("Motion")) {
            for (size_t i = 0; i < motion.clipCount(); ++i)
                if (ImGui::MenuItem(motion.clipName(i).c_str(), nullptr, static_cast<int>(i) == motion.clipIndex()))
                    motion.setClipIndex(static_cast<int>(i));
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem(motion.playing() ? "Pause motion" : "Play motion"))
            motion.setPlaying(!motion.playing());
        if (ImGui::MenuItem("Rest pose")) motion.resetToRestPose();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Assistant")) {
        if (ImGui::MenuItem("Chat in the side panel", "Ctrl+J")) {
            leftTab_ = LeftTab::Assistant;
            leftPanelOpen_ = true;
            if (activeWorkspace_ == WorkspaceType::AI_COPILOT) activeWorkspace_ = WorkspaceType::DESIGN;
            chatFocusInput_ = true;
        }
        if (ImGui::MenuItem("Full-page chat", nullptr, activeWorkspace_ == WorkspaceType::AI_COPILOT))
            activeWorkspace_ = activeWorkspace_ == WorkspaceType::AI_COPILOT ? WorkspaceType::DESIGN : WorkspaceType::AI_COPILOT;
        if (ImGui::MenuItem("Start a new conversation")) {
            chat_.clear();
            chat_.push_back({ChatMessage::Role::Assistant, "Fresh start! What would you like to work on?", {}, {}, false});
            pendingApprovalPrompt_.clear();
            toolTrace_.clear();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Window")) {
        if (ImGui::MenuItem("Library", nullptr, leftPanelOpen_ && leftTab_ == LeftTab::Library)) {
            leftTab_ = LeftTab::Library;
            leftPanelOpen_ = true;
        }
        if (ImGui::MenuItem("History", nullptr, leftPanelOpen_ && leftTab_ == LeftTab::History)) {
            leftTab_ = LeftTab::History;
            leftPanelOpen_ = true;
        }
        if (ImGui::MenuItem("Assistant", nullptr, leftPanelOpen_ && leftTab_ == LeftTab::Assistant)) {
            leftTab_ = LeftTab::Assistant;
            leftPanelOpen_ = true;
        }
        if (ImGui::MenuItem("Hide side panel", nullptr, false, leftPanelOpen_)) leftPanelOpen_ = false;
        ImGui::Separator();
        if (ImGui::MenuItem("3D + 2D side by side", nullptr, viewportState_.mode == ViewportState::Mode::SPLIT_2D_3D))
            viewportState_.mode = ViewportState::Mode::SPLIT_2D_3D;
        if (ImGui::MenuItem("3D only", nullptr, viewportState_.mode == ViewportState::Mode::VIEW_3D))
            viewportState_.mode = ViewportState::Mode::VIEW_3D;
        if (ImGui::MenuItem("2D only", nullptr, viewportState_.mode == ViewportState::Mode::VIEW_2D))
            viewportState_.mode = ViewportState::Mode::VIEW_2D;
        if (ImGui::MenuItem("Focus mode", "Ctrl+F11", viewportState_.isFullscreen))
            CommandRegistry::instance().execute("view_fullscreen");
        ImGui::Separator();
        ImGui::MenuItem("Engineering diagnostics", nullptr, &showDeveloperDiagnostics_);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        ImGui::TextDisabled("Mouse in the 3D window");
        ImGui::BulletText("Left-drag: orbit   Right-drag: pan   Wheel: zoom");
        ImGui::TextDisabled("Keyboard");
        ImGui::BulletText("Space: simulate / pause");
        ImGui::BulletText("Ctrl+Z / Ctrl+Y: undo / redo");
        ImGui::BulletText("Ctrl+S: save   Ctrl+O: open   Ctrl+N: new");
        ImGui::BulletText("Ctrl+J: chat with the assistant");
        ImGui::BulletText("Ctrl+K: search every command");
        ImGui::Separator();
        ImGui::TextDisabled("Fabric physics are estimated unless a fabric carries a lab record.");
        ImGui::EndMenu();
    }
    renderModeSwitcher();
    ImGui::EndMenuBar();
}

void AppShell::renderModeSwitcher() {
    struct Mode {
        const char* name;
        const char* icon;
        const char* hint;
    };
    static const Mode modes[] = {{"SIMULATION", icon::Layers, "3D garment and 2D pattern side by side"},
                                 {"3D GARMENT", icon::Person, "Just the 3D window"},
                                 {"2D PATTERN", icon::Pen, "Just the pattern window"},
                                 {"ASSISTANT", icon::Robot, "Full-page chat with the design assistant"}};
    int current = 0;
    if (activeWorkspace_ == WorkspaceType::AI_COPILOT) current = 3;
    else if (viewportState_.mode == ViewportState::Mode::VIEW_3D) current = 1;
    else if (viewportState_.mode == ViewportState::Mode::VIEW_2D) current = 2;

    const std::string hello = userName_.empty() ? std::string("Hello!") : "Hello, " + userName_;
    const std::string label = std::string(glyph(modes[current].icon, "")) + "  " + modes[current].name + "  " +
                              glyph(icon::ChevronDown, "v");
    ImGui::PushFont(fonts().strong, 0.0f);
    const float modeW = ImGui::CalcTextSize(label.c_str()).x + 24.0f;
    ImGui::PopFont();
    const float helloW = ImGui::CalcTextSize(hello.c_str()).x;
    const float right = ImGui::GetWindowWidth() - 8.0f;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 12.0f, right - modeW - helloW - 22.0f));
    ImGui::TextDisabled("%s", hello.c_str());
    ImGui::SameLine(0.0f, 14.0f);

    const float h = ImGui::GetFrameHeight();
    if (ImGui::InvisibleButton("##mode_switch", ImVec2(modeW, h))) ImGui::OpenPopup("##modes");
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, u32(ImGui::IsItemHovered() ? rgb(48, 50, 56) : rgb(38, 40, 45)), 4.0f);
    ImGui::PushFont(fonts().strong, 0.0f);
    const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
    dl->AddText(ImVec2(a.x + 12.0f, a.y + (h - ts.y) * 0.5f), u32(Palette::accent()), label.c_str());
    ImGui::PopFont();
    tooltip("Switch the workspace layout");
    if (ImGui::BeginPopup("##modes")) {
        for (int i = 0; i < 4; ++i) {
            ImGui::PushID(i);
            const std::string item = std::string(glyph(modes[i].icon, "")) + "  " + modes[i].name;
            if (ImGui::Selectable(item.c_str(), i == current, 0, ImVec2(280.0f, 0.0f))) {
                if (i == 3) {
                    activeWorkspace_ = WorkspaceType::AI_COPILOT;
                } else {
                    if (activeWorkspace_ == WorkspaceType::AI_COPILOT) activeWorkspace_ = WorkspaceType::DESIGN;
                    viewportState_.mode = i == 0 ? ViewportState::Mode::SPLIT_2D_3D
                                         : i == 1 ? ViewportState::Mode::VIEW_3D
                                                  : ViewportState::Mode::VIEW_2D;
                }
            }
            ImGui::TextDisabled("      %s", modes[i].hint);
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }
}

// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// Side tabs and the left panel
// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

void AppShell::renderSideTabs(float height) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetWindowPos();
    dl->AddRectFilled(p, ImVec2(p.x + ImGui::GetWindowWidth(), p.y + height), u32(Palette::titleBar()));
    ImGui::SetCursorPos(ImVec2(0.0f, 6.0f));
    struct Tab {
        LeftTab tab;
        const char* id;
        const char* text;
        const char* icon;
    };
    const Tab tabs[] = {{LeftTab::Library, "##tab_library", "LIBRARY", icon::Library},
                        {LeftTab::History, "##tab_history", "HISTORY", icon::History},
                        {LeftTab::Assistant, "##tab_assistant", "ASSISTANT", icon::Robot}};
    for (const Tab& t : tabs) {
        const bool active = leftPanelOpen_ && leftTab_ == t.tab;
        if (verticalTab(t.id, t.text, t.icon, active, ImGui::GetWindowWidth())) {
            if (active) {
                leftPanelOpen_ = false;
            } else {
                leftTab_ = t.tab;
                leftPanelOpen_ = true;
                if (t.tab == LeftTab::Assistant) chatFocusInput_ = true;
            }
            if (viewportState_.isFullscreen) CommandRegistry::instance().execute("view_fullscreen");
        }
        tooltip(active ? "Hide this panel" : "Show this panel");
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
    }
    // Command search at the bottom of the strip.
    const float s = ImGui::GetWindowWidth();
    ImGui::SetCursorPos(ImVec2(0.0f, height - s - 6.0f));
    if (iconButton("##tab_search", icon::Search, "?", "Search every command (Ctrl+K)", false, true, s))
        showCommandPalette_ = true;
}

void AppShell::renderLeftPanel() {
    switch (leftTab_) {
        case LeftTab::Library: renderLibrary(); break;
        case LeftTab::History: renderHistory(); break;
        case LeftTab::Assistant: renderAssistant(false); break;
    }
}

void AppShell::scanProjectFiles() {
    const double now = ImGui::GetTime();
    if (now - projectScanTime_ < 3.0) return;
    projectScanTime_ = now;
    projectFiles_.clear();
    for (const char* dir : {"projects", ".", "ui_fixtures"}) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) continue;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string name = it->path().filename().string();
            if (name.size() > 11 && name.compare(name.size() - 11, 11, ".clo3d.json") == 0)
                projectFiles_.push_back(it->path().generic_string());
            if (projectFiles_.size() >= 300) break;
        }
    }
    if (session_ && !session_->documentPath().empty()) projectFiles_.push_back(session_->documentPath());
    std::sort(projectFiles_.begin(), projectFiles_.end());
    projectFiles_.erase(std::unique(projectFiles_.begin(), projectFiles_.end()), projectFiles_.end());
}

void AppShell::openProjectFromLibrary(const std::string& path) {
    if (session_->openProjectDocument(path, projectMessage_, true)) {
        applyFabricLook(*session_);
        std::snprintf(projectPath_, sizeof(projectPath_), "%s", path.c_str());
        chatLog_.push_back("Opened " + fileName(path));
    } else if (!session_->replacementPending()) {
        addNote("I couldn't open " + fileName(path) + ": " + projectMessage_);
    }
}

void AppShell::renderLibrary() {
    titleBar("Library");
    ImGui::Dummy(ImVec2(0.0f, 2.0f));
    ImGui::Indent(8.0f);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 8.0f);
    ImGui::InputTextWithHint("##libsearch", "Search the library", libSearch_, sizeof(libSearch_));
    ImGui::Unindent(8.0f);

    struct Category {
        const char* name;
        const char* icon;
        ImVec4 tint;
    };
    const Category cats[] = {{"Garments", icon::Layers, rgb(70, 130, 200)},
                             {"Outfits", icon::People, rgb(150, 110, 200)},
                             {"Avatar & motion", icon::Walk, rgb(80, 170, 140)},
                             {"Fabrics", icon::Palette, rgb(210, 140, 70)},
                             {"Projects", icon::Folder, rgb(120, 125, 135)}};
    ImGui::Spacing();
    ImGui::Indent(4.0f);
    caption("  Favorites");
    for (int i = 0; i < 5; ++i) {
        ImGui::PushID(i);
        if (listRow("##libcat", cats[i].icon, cats[i].tint, cats[i].name, nullptr, libCategory_ == i).clicked) {
            libCategory_ = i;
            libSelected_.clear();
        }
        ImGui::PopID();
    }
    ImGui::Unindent(4.0f);
    ImGui::Spacing();
    titleBar(cats[libCategory_].name, nullptr, ImGui::GetFontSize() + 6.0f);

    const float footer = ImGui::GetTextLineHeightWithSpacing() * 2.0f + 6.0f;
    ImGui::BeginChild("LibraryItems", ImVec2(0.0f, std::max(80.0f, ImGui::GetContentRegionAvail().y - footer)));
    std::string hint = "Double-click an item to use it.";
    switch (libCategory_) {
        case 0: {   // ready-made garments
            if (matches("New garment project", libSearch_)) {
                const RowResult r = listRow("##newproj", icon::Add, rgb(46, 163, 242), "New garment project...",
                                            "Start a saved, editable project", false);
                if (r.clicked) showNewProjectModal_ = true;
            }
            for (GarmentKind k : kLibraryGarments) {
                const std::string name = garmentKindName(k);
                if (!matches(name, libSearch_)) continue;
                ImGui::PushID(static_cast<int>(k));
                const bool current = session_->garmentKind() == k;
                const RowResult r = listRow("##garment", icon::Layers, rgb(62, 92, 140), name.c_str(),
                                            current ? "On the avatar now" : "Ready-made pattern", libSelected_ == name, current);
                if (r.clicked) libSelected_ = name;
                if (r.doubleClicked) {
                    if (session_->selectGarment(k, true)) {
                        applyFabricLook(*session_);
                        chatLog_.push_back("Dressed the avatar in " + name);
                    } else {
                        projectMessage_ = session_->status();
                    }
                }
                ImGui::PopID();
            }
            hint = "Double-click a garment to dress the avatar.";
            break;
        }
        case 1: {   // outfit starters (same documents as the Outfit Builder)
            struct Starter {
                const char* name;
                const char* sub;
                nlohmann::json garments;
                bool build;
            };
            const Starter starters[] = {
                {"Tee + jeans", "Fitted tee over jeans",
                 nlohmann::json::array({{{"style", "jeans"}, {"layer", 0}}, {{"style", "fitted_tee"}, {"layer", 1}}}), true},
                {"Skirt + tee", "A-line skirt under a fitted tee",
                 nlohmann::json::array({{{"style", "aline_skirt"}, {"layer", 0}}, {{"style", "fitted_tee"}, {"layer", 1}}}), true},
                {"Empty outfit", "Start from nothing and add garments", nlohmann::json::array(), false}};
            for (int i = 0; i < 3; ++i) {
                if (!matches(starters[i].name, libSearch_)) continue;
                ImGui::PushID(i);
                const RowResult r = listRow("##outfit", icon::People, rgb(110, 80, 160), starters[i].name, starters[i].sub,
                                            libSelected_ == starters[i].name);
                if (r.clicked) libSelected_ = starters[i].name;
                if (r.doubleClicked) {
                    std::string m;
                    if (session_->newOutfitDocument(starters[i].name, starters[i].garments, m, starters[i].build)) {
                        applyFabricLook(*session_);
                        chatLog_.push_back(std::string("Started outfit: ") + starters[i].name);
                    }
                    projectMessage_ = m;
                }
                ImGui::PopID();
            }
            hint = "Double-click to start an outfit. Unsaved work is never dropped silently.";
            break;
        }
        case 2: {   // motion clips
            MotionController& motion = session_->motion();
            for (size_t i = 0; i < motion.clipCount(); ++i) {
                const std::string& name = motion.clipName(i);
                if (!matches(name, libSearch_)) continue;
                ImGui::PushID(static_cast<int>(i));
                const bool current = static_cast<int>(i) == motion.clipIndex();
                const RowResult r = listRow("##clip", icon::Walk, rgb(50, 130, 110), name.c_str(),
                                            current ? (motion.playing() ? "Playing" : "Selected") : "Motion clip",
                                            libSelected_ == name, current);
                if (r.clicked) libSelected_ = name;
                if (r.doubleClicked) {
                    motion.setClipIndex(static_cast<int>(i));
                    motion.setPlaying(true);
                }
                ImGui::PopID();
            }
            hint = !session_->garmentInstalled() && session_->garmentWorkPending() ? "The motion starts when the first garment has been fitted."
                                       : "Double-click a clip to play it on the avatar.";
            break;
        }
        case 3: {   // fabric presets
            const bool library = session_->isCustomPattern() || session_->isOutfit();
            const auto& presets = FabricPresets::all();
            for (size_t i = 0; i < kFabricPresetCount; ++i) {
                const FabricPreset& fp = presets[i];
                if (!matches(fp.name, libSearch_)) continue;
                ImGui::PushID(static_cast<int>(i));
                const bool current = !library && session_->fabricPreset() == fp.id;
                const RowResult r = listRow("##fabricpreset", nullptr, toVec4(fp.baseColor), fp.name,
                                            "Estimated preset", libSelected_ == fp.name, current);
                if (r.clicked) libSelected_ = fp.name;
                if (r.doubleClicked) {
                    if (library) {
                        if (runDesignCommand({{"op", "create_fabric"},
                                              {"name", fp.name},
                                              {"physicalPreset", doc::fabricPresetIdToString(fp.id)},
                                              {"color", {fp.baseColor.x, fp.baseColor.y, fp.baseColor.z}}}))
                            chatLog_.push_back(std::string("Added fabric ") + fp.name);
                    } else if (session_->garmentKind() != GarmentKind::LegacyShell) {
                        session_->setFabricPreset(fp.id);
                        applyFabricLook(*session_);
                        chatLog_.push_back(std::string("Fabric changed to ") + fp.name);
                    }
                }
                ImGui::PopID();
            }
            hint = library ? "Double-click to add the fabric to this project's fabric list."
                           : "Double-click to use the fabric (the garment is re-fitted).";
            break;
        }
        default: {   // project files
            scanProjectFiles();
            int shown = 0;
            for (size_t i = 0; i < projectFiles_.size(); ++i) {
                const std::string& path = projectFiles_[i];
                const std::string name = fileName(path);
                if (!matches(name, libSearch_)) continue;
                ImGui::PushID(static_cast<int>(i));
                const bool current = path == session_->documentPath();
                const RowResult r = listRow("##project", icon::Document, rgb(90, 95, 105), name.c_str(), path.c_str(),
                                            libSelected_ == path, current);
                if (r.clicked) libSelected_ = path;
                if (r.doubleClicked) openProjectFromLibrary(path);
                ImGui::PopID();
                ++shown;
            }
            if (shown == 0) ImGui::TextDisabled("  No .clo3d.json projects found yet.");
            hint = "Projects saved in the projects folder appear here.";
            break;
        }
    }
    ImGui::EndChild();
    ImGui::Indent(8.0f);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", hint.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Unindent(8.0f);
}

void AppShell::renderHistory() {
    titleBar("History");
    ImGui::Dummy(ImVec2(0.0f, 2.0f));
    ImGui::Indent(8.0f);
    const bool canUndo = session_->canUndoDocument() || (cmdHistory_ != nullptr);
    if (iconButton("##hist_undo", icon::Undo, "Undo", "Undo (Ctrl+Z)", false, canUndo))
        CommandRegistry::instance().execute("edit_undo");
    ImGui::SameLine(0.0f, 2.0f);
    if (iconButton("##hist_redo", icon::Redo, "Redo", "Redo (Ctrl+Y)", false, session_->canRedoDocument() || cmdHistory_ != nullptr))
        CommandRegistry::instance().execute("edit_redo");
    ImGui::SameLine(0.0f, 10.0f);
    ImGui::AlignTextToFramePadding();
    if (session_->hasActiveDocument())
        ImGui::TextDisabled("%s", session_->documentDirty() ? "You have unsaved changes" : "Everything is saved");
    ImGui::Unindent(8.0f);
    ImGui::BeginChild("HistoryList", ImVec2(0.0f, 0.0f));
    if (session_->hasActiveDocument()) {
        const auto& d = session_->garmentDocument();
        caption("  Design revisions");
        const size_t n = d.revisionHistory.size();
        for (size_t k = 0; k < n && k < 60; ++k) {
            const auto& r = d.revisionHistory[n - 1 - k];
            ImGui::PushID(static_cast<int>(k));
            const std::string title = "Revision " + std::to_string(r.revision) + (r.summary.empty() ? "" : ": " + r.summary);
            const std::string sub = r.actor + " via " + r.source + (r.timestampIso.empty() ? "" : "  " + r.timestampIso);
            listRow("##rev", icon::History, k == 0 ? Palette::accent() : rgb(70, 74, 82), title.c_str(), sub.c_str(), false);
            tooltip(title.c_str());
            ImGui::PopID();
        }
        if (n == 0) ImGui::TextDisabled("  No revisions yet.");
    } else {
        ImGui::TextDisabled("  Open or create a project to see its revisions.");
    }
    ImGui::Spacing();
    caption("  Activity");
    ImGui::Indent(10.0f);
    ImGui::PushTextWrapPos(0.0f);
    const size_t m = chatLog_.size();
    for (size_t k = 0; k < m && k < 80; ++k) ImGui::TextDisabled("%s", chatLog_[m - 1 - k].c_str());
    ImGui::PopTextWrapPos();
    ImGui::Unindent(10.0f);
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Reconstruction quality")) reconstructionPanel_.Draw();
    ImGui::EndChild();
}

// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// Assistant
// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

void AppShell::sendChat(const std::string& raw) {
    std::string text = raw;
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
    size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) ++start;
    text = text.substr(start);
    if (text.empty() || agentRequestActive_) return;
    chat_.push_back({ChatMessage::Role::User, text, {}, {}, false});
    submitAgentRequest(text, false);
    chatInput_[0] = '\0';
    chatScrollToBottom_ = true;
}

void AppShell::submitAgentRequest(const std::string& prompt, bool approved) {
    nlohmann::json snap = {{"scene_revision", agentRevision_},
                           {"garment", session_ ? std::string(garmentKindName(session_->garmentKind())) : std::string("active")}};
    if (session_ && session_->hasActiveDocument()) {
        const auto& d = session_->garmentDocument();
        snap["document_id"] = d.documentId;
        snap["garment_kind"] = d.garmentKind;
        snap["document_revision"] = d.revision;
        snap["construction_fingerprint"] = d.construction.fingerprintHex;
        snap["dirty"] = session_->documentDirty();
        if (d.garmentKind == "pattern" && d.pattern.design.is_object()) snap["design"] = d.pattern.design;
        for (const auto& i : d.instances)   // an outfit: its designed garments by id
            if (i.garment.garmentKind == "pattern" && i.garment.pattern.design.is_object()) snap["designs"][i.instanceId] = i.garment.pattern.design;
        if (!session_->documentPath().empty()) snap["document_path"] = session_->documentPath();
    }
    nlohmann::json request = {{"prompt", prompt},
                              {"session_id", "desktop_atelier"},
                              {"user_id", "user_admin"},
                              {"workspace_id", "ws_default"},
                              {"expected_revision", agentRevision_},
                              {"approved", approved},
                              {"scene_snapshot", snap}};
    lastSubmittedPrompt_ = prompt;
    if (approved) pendingApprovalPrompt_.clear();
    agentStatus_ = approved ? "Applying your changes..." : "Thinking it through...";
    agentRequestActive_ = true;
    agentRequest_ = BackendClient::instance().agentRequestAsync(request);
    chatLog_.push_back(std::string(approved ? "You approved: " : "You asked: ") + prompt);
    chatScrollToBottom_ = true;
}

// A field of a service answer; the fallback when it is absent, null or of another type (json::value() throws for null).
static std::string jsonText(const nlohmann::json& j, const char* key, const std::string& fallback) {
    const auto it = j.is_object() ? j.find(key) : j.end();
    return it != j.end() && it->is_string() ? it->get<std::string>() : fallback;
}
static bool jsonFlag(const nlohmann::json& j, const char* key) {
    const auto it = j.is_object() ? j.find(key) : j.end();
    return it != j.end() && it->is_boolean() && it->get<bool>();
}

void AppShell::pollAgentResponse() {
    if (!agentRequestActive_ || !agentRequest_.valid()) return;
    if (agentRequest_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    BackendCallResult response = agentRequest_.get();
    agentRequestActive_ = false;
    ChatMessage reply;
    reply.role = ChatMessage::Role::Assistant;
    if (!response.ok) {
        agentStatus_ = "Can't reach the assistant service";
        reply.text = "Sorry, I can't reach the assistant service right now. Make sure the backend is running "
                     "(it listens on 127.0.0.1:8000), then send your message again. Everything else in the studio "
                     "keeps working without me.";
        reply.details = response.errorMessage;
        chatLog_.push_back("Assistant unavailable: " + response.errorMessage);
        chat_.push_back(reply);
        chatScrollToBottom_ = true;
        return;
    }

    const nlohmann::json& res = response.result;
    if (res.contains("current_revision") && res["current_revision"].is_number_integer()) agentRevision_ = res["current_revision"].get<uint64_t>();
    agentRequestId_ = jsonText(res, "request_id", response.requestId);
    toolTrace_.clear();
    bool needsApproval = false, updatedDocument = false;
    int done = 0, blocked = 0, started = 0, waiting = 0;
    size_t planned = 0;
    if (res.contains("plan") && res["plan"].is_array()) {
        planned = res["plan"].size();
        for (const auto& step : res["plan"]) toolTrace_.push_back("Plan: " + jsonText(step, "tool", "step"));
    }
    if (res.contains("tool_results") && res["tool_results"].is_array()) {
        for (const auto& result : res["tool_results"]) {
            const std::string tool = jsonText(result, "tool", "tool");
            const bool job = jsonFlag(result, "dispatched_to_job") && result.contains("job_id") && result["job_id"].is_string();
            const bool success = jsonFlag(result, "success");
            const std::string ec = jsonText(result, "error_code", "");
            ChatStep step;
            step.text = humanizeTool(tool);
            if (ec == "APPROVAL_REQUIRED") {
                needsApproval = true;
                step.state = ChatStep::State::Waiting;
                ++waiting;
            } else if (job) {
                step.state = ChatStep::State::Started;
                step.text += " (running in the background)";
                ++started;
            } else if (success) {
                step.state = ChatStep::State::Done;
                ++done;
            } else {
                step.state = ChatStep::State::Blocked;
                step.text += ": " + friendlyReason(ec);
                ++blocked;
            }
            reply.steps.push_back(step);
            if (result.contains("data") && result["data"].is_object()) {
                const auto& d = result["data"];
                if (d.contains("document_path") && d["document_path"].is_string()) {
                    lastAgentDocumentPath_ = d["document_path"].get<std::string>();
                    updatedDocument = true;
                } else if (d.contains("path") && d["path"].is_string()) {
                    lastAgentDocumentPath_ = d["path"].get<std::string>();
                    updatedDocument = true;
                }
            }
            toolTrace_.push_back(std::string(job ? "Job started: " : success ? "Done: " : "Blocked: ") + tool +
                                 (success || job ? "" : " (" + (ec.empty() ? std::string("error") : ec) + ")"));
            if (job) agentJobs_.push_back({result["job_id"].get<std::string>(), tool});
        }
    }
    const std::string status = jsonText(res, "status", "completed");
    reply.details = jsonText(res, "final_response", "");
    if (needsApproval && !lastSubmittedPrompt_.empty()) pendingApprovalPrompt_ = lastSubmittedPrompt_;

    if (status != "completed") {
        reply.text = "I couldn't finish that one" +
                     std::string(res.contains("error_code") && res["error_code"].is_string()
                                     ? ": " + friendlyReason(res["error_code"].get<std::string>()) + "."
                                     : ".") +
                     " Could you rephrase it, or tell me which part of the garment you mean?";
        agentStatus_ = "Ready when you are";
    } else if (reply.steps.empty() && planned == 0) {
        reply.text = "Hmm, I didn't find anything I could do for that. Could you tell me a bit more? For example, "
                     "which garment, measurement or fabric you mean.";
        agentStatus_ = "Ready when you are";
    } else if (needsApproval) {
        reply.text = waiting == 1 ? "Here's my plan. It changes your design, so I'll wait for your OK before applying it:"
                                  : "Here's my plan. Some steps change your design, so I'll wait for your OK first:";
        reply.askApproval = true;
        agentStatus_ = "Waiting for your OK";
    } else if (blocked > 0 && done == 0 && started == 0) {
        reply.text = "I ran into a problem and couldn't make those changes:";
        agentStatus_ = "Ready when you are";
    } else if (blocked > 0) {
        reply.text = "I did most of it, but a few steps didn't go through:";
        agentStatus_ = "Ready when you are";
    } else if (started > 0) {
        reply.text = "On it! The longer work is running in the background; you'll see its progress below.";
        agentStatus_ = "Working in the background";
    } else {
        reply.text = done <= 1 ? "Done! Here's what I changed:" : "All done! Here's what I did:";
        agentStatus_ = "Ready when you are";
    }
    if (updatedDocument && done > 0 && !needsApproval)
        reply.text += "\nYour project file was updated. Use \"Open updated project\" below to load it here.";
    chatLog_.push_back("Assistant: " + (reply.details.empty() ? reply.text : reply.details));
    chat_.push_back(reply);
    chatScrollToBottom_ = true;
}

void AppShell::renderAssistant(bool fullPage) {
    const char* statusText = agentStatus_.c_str();
    titleBar(fullPage ? "Design Assistant" : "Assistant");
    // Status line.
    ImGui::Dummy(ImVec2(0.0f, 1.0f));
    ImGui::Indent(10.0f);
    const ImVec4 dot = agentRequestActive_ ? Palette::accent()
                       : !pendingApprovalPrompt_.empty() ? Palette::warning()
                       : agentStatus_.rfind("Can't", 0) == 0 ? Palette::danger()
                                                             : Palette::success();
    statusDot(dot);
    ImGui::TextDisabled("%s", statusText);
    ImGui::Unindent(10.0f);

    const float inputH = ImGui::GetTextLineHeight() * 3.0f + 14.0f;
    const bool showChips = chatInput_[0] == '\0' && !agentRequestActive_;
    const float chipsH = showChips ? (ImGui::GetFrameHeight() + 6.0f) * (fullPage ? 1.0f : 2.0f) : 0.0f;
    const float footerH = inputH + chipsH + ImGui::GetTextLineHeightWithSpacing() + 18.0f;

    const float pageW = ImGui::GetContentRegionAvail().x;
    const float colW = fullPage ? std::min(820.0f, pageW - 40.0f) : pageW;
    const float colX = fullPage ? (pageW - colW) * 0.5f : 0.0f;

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + colX);
    ImGui::BeginChild("ChatScroll", ImVec2(colW, std::max(80.0f, ImGui::GetContentRegionAvail().y - footerH)),
                      ImGuiChildFlags_AlwaysUseWindowPadding);
    // Last assistant message that asks for approval (only that one shows the buttons).
    int approvalIndex = -1;
    if (!pendingApprovalPrompt_.empty() && !agentRequestActive_)
        for (int i = static_cast<int>(chat_.size()) - 1; i >= 0; --i)
            if (chat_[static_cast<size_t>(i)].askApproval) {
                approvalIndex = i;
                break;
            }
    for (size_t i = 0; i < chat_.size(); ++i) {
        const ChatMessage& m = chat_[i];
        ImGui::PushID(static_cast<int>(i));
        if (m.role == ChatMessage::Role::User) {
            chatBubble("##msg", true, m.text, Palette::userBubble(), "");
        } else if (m.role == ChatMessage::Role::Note) {
            ImGui::Indent(34.0f);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s  %s", glyph(icon::Info, "i"), m.text.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Unindent(34.0f);
            ImGui::Spacing();
        } else {
            chatBubble("##msg", false, m.text, Palette::assistantBubble(), glyph(icon::Robot, "AI"));
            if (!m.steps.empty() || !m.details.empty() || static_cast<int>(i) == approvalIndex) {
                ImGui::Indent(40.0f);
                for (const ChatStep& s : m.steps) {
                    const char* ic = s.state == ChatStep::State::Done      ? glyph(icon::Check, "+")
                                     : s.state == ChatStep::State::Waiting ? glyph(icon::Pause, "~")
                                     : s.state == ChatStep::State::Started ? glyph(icon::Sync, ">")
                                                                           : glyph(icon::Warning, "!");
                    const ImVec4 c = s.state == ChatStep::State::Done      ? Palette::success()
                                     : s.state == ChatStep::State::Waiting ? Palette::warning()
                                     : s.state == ChatStep::State::Started ? Palette::accent()
                                                                           : Palette::danger();
                    ImGui::TextColored(c, "%s", ic);
                    ImGui::SameLine();
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextUnformatted(s.text.c_str());
                    ImGui::PopTextWrapPos();
                }
                if (static_cast<int>(i) == approvalIndex) {
                    ImGui::Spacing();
                    if (pillButton("##approve", "Yes, apply it", Palette::accent())) {
                        chat_.push_back({ChatMessage::Role::User, "Yes, go ahead.", {}, {}, false});
                        submitAgentRequest(pendingApprovalPrompt_, true);
                    }
                    ImGui::SameLine();
                    if (pillButton("##decline", "Not now", rgb(70, 73, 80))) {
                        pendingApprovalPrompt_.clear();
                        agentStatus_ = "Ready when you are";
                        chat_.push_back({ChatMessage::Role::Assistant,
                                         "No problem, I left your design as it is. Tell me if you'd like to try something else.",
                                         {}, {}, false});
                        chatScrollToBottom_ = true;
                    }
                }
                if (!m.details.empty() && ImGui::TreeNodeEx("##details", ImGuiTreeNodeFlags_SpanAvailWidth, "Details")) {
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextDisabled("%s", m.details.c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::TreePop();
                }
                ImGui::Unindent(40.0f);
                ImGui::Spacing();
            }
        }
        ImGui::PopID();
    }
    if (agentRequestActive_) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        avatarBadge(ImVec2(p.x + 13.0f, p.y + 13.0f), 13.0f, Palette::accent(), glyph(icon::Robot, "AI"));
        ImGui::SetCursorScreenPos(ImVec2(p.x + 42.0f, p.y + 6.0f));
        typingDots(rgb(220, 222, 226));
        ImGui::SameLine();
        ImGui::TextDisabled("%s", agentStatus_.c_str());
        ImGui::Spacing();
    }
    // Background jobs started by the assistant.
    for (size_t i = 0; i < agentJobs_.size(); ++i) {
        AgentJob& j = agentJobs_[i];
        ImGui::PushID(static_cast<int>(1000 + i));
        ImGui::Indent(40.0f);
        const bool running = j.status == "RUNNING" || j.status == "QUEUED";
        const ImVec4 c = running ? Palette::accent() : j.status == "COMPLETED" ? Palette::success() : Palette::danger();
        statusDot(c);
        ImGui::Text("%s", humanizeTool(j.tool).c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", running ? "working..." : lower(j.status).c_str());
        if (running) {
            // Progress is the engine's own work units (never estimated).
            ImGui::ProgressBar(static_cast<float>(j.progress), ImVec2(std::min(220.0f, ImGui::GetContentRegionAvail().x - 70.0f), 0.0f));
            ImGui::SameLine();
            if (pillButton("##stopjob", "Stop", rgb(70, 73, 80), !jobCancelActive_)) {
                jobCancelActive_ = true;
                const std::string path = "/api/v1/jobs/" + j.id + "/cancel?workspace_id=ws_default";
                jobCancel_ = std::async(std::launch::async, [path]() {
                    return BackendClient::instance().postSync(path, nlohmann::json::object());
                });
                j.status = "CANCELLING";
            }
        }
        ImGui::PushTextWrapPos(0.0f);
        if (!j.error.empty()) ImGui::TextColored(Palette::danger(), "%s", j.error.c_str());
        if (!j.report.empty()) ImGui::TextWrapped("%s", j.report.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Unindent(40.0f);
        ImGui::PopID();
    }
    if (!lastAgentDocumentPath_.empty()) {
        ImGui::Indent(40.0f);
        if (pillButton("##reloadproj", "Open updated project", rgb(60, 130, 90))) {
            // Guarded like every replacement: unsaved edits bring up the "Unsaved changes" question.
            if (session_->openProjectDocument(lastAgentDocumentPath_, projectMessage_, true)) {
                applyFabricLook(*session_);
                std::snprintf(projectPath_, sizeof(projectPath_), "%s", lastAgentDocumentPath_.c_str());
                addNote("Opened the updated project " + fileName(lastAgentDocumentPath_) + ".");
            }
        }
        tooltip(lastAgentDocumentPath_.c_str());
        ImGui::Unindent(40.0f);
    }
    if (chatScrollToBottom_) {
        ImGui::SetScrollHereY(1.0f);
        chatScrollToBottom_ = false;
    }
    ImGui::EndChild();

    // Suggestions.
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + colX + 8.0f);
    if (showChips) {
        const bool hasDoc = session_->hasActiveDocument();
        const char* withDoc[] = {"Improve the fit", "Make it 5 cm longer", "Check how it fits",
                                 "Render a front view"};
        const char* noDoc[] = {"Design a red one-shoulder playsuit", "What can you do?", "Make a tee + jeans outfit",
                               "Suggest a summer fabric"};
        const char* const* chips = hasDoc ? withDoc : noDoc;
        const float right = ImGui::GetWindowPos().x + colX + colW - 8.0f;
        const float left = ImGui::GetCursorScreenPos().x;
        int rows = 1;
        for (int i = 0; i < 4; ++i) {
            const float w = ImGui::CalcTextSize(chips[i]).x + 20.0f;
            if (i > 0) {
                const float nextX = ImGui::GetItemRectMax().x + 6.0f;
                if (nextX + w > right) {
                    if (rows >= (fullPage ? 1 : 2)) break;   // no SameLine here: the message box starts on a fresh line
                    ImGui::SetCursorScreenPos(ImVec2(left, ImGui::GetCursorScreenPos().y));
                    ++rows;
                } else {
                    ImGui::SameLine(0.0f, 6.0f);
                }
            }
            ImGui::PushID(i);
            if (chip("##chip", chips[i])) sendChat(chips[i]);
            ImGui::PopID();
        }
    }

    // Message box.
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + colX + 8.0f);
    const float sendW = ImGui::GetFrameHeight() + 18.0f;
    const float boxW = colW - sendW - 22.0f;
    if (chatFocusInput_) {
        ImGui::SetKeyboardFocusHere();
        chatFocusInput_ = false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 7.0f));
    const bool submitted = ImGui::InputTextMultiline("##chatinput", chatInput_, sizeof(chatInput_), ImVec2(boxW, inputH),
                                                     ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CtrlEnterForNewLine);
    ImGui::PopStyleVar(2);
    const bool inputActive = ImGui::IsItemActive();
    if (chatInput_[0] == '\0' && !inputActive) {
        const ImVec2 a = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddText(ImVec2(a.x + 11.0f, a.y + 7.0f), u32(rgb(140, 143, 150)),
                                            "Message your design assistant...");
    }
    if (submitted) {
        sendChat(chatInput_);
        chatFocusInput_ = true;
    }
    ImGui::SameLine(0.0f, 6.0f);
    const bool canSend = chatInput_[0] != '\0' && !agentRequestActive_;
    const ImVec2 sendPos = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(sendPos.x, sendPos.y + inputH - ImGui::GetFrameHeight() - 2.0f));
    if (pillButton("##send", glyph(icon::Send, ">"), Palette::accent(), canSend, sendW)) sendChat(chatInput_);
    tooltip("Send (Enter). Ctrl+Enter adds a new line.");
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + colX + 10.0f);
    ImGui::TextDisabled("Changes to your design always wait for your OK.");
}

// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// 3D garment window
// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

void AppShell::sceneDrawCallback(const ImDrawList*, const ImDrawCmd* cmd) {
    auto* shell = static_cast<AppShell*>(cmd->UserCallbackData);
    if (shell && shell->sceneDraw_) shell->sceneDraw_();
}

void AppShell::render3DWindow(const ImVec2& size, bool useGPUBackend) {
    (void)useGPUBackend;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::panel());
    ImGui::BeginChild("Window3D", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();

    std::string title;
    if (session_->hasActiveDocument()) {
        const std::string file = fileName(session_->documentPath());
        title = file.empty() ? session_->garmentDocument().name : file;
    } else {
        title = garmentKindName(session_->garmentKind());
    }
    if (session_->documentDirty()) title += "  *";
    titleBar(title.c_str(), "3D");

    // Toolbar.
    ImGui::SetCursorPos(ImVec2(6.0f, ImGui::GetCursorPosY() + 2.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 2.0f));
    const float btn = ImGui::GetFrameHeight() + 4.0f;
    bool& sim = session_->isSimulating();
    const GarmentWork work = garmentWork(*session_);
    if (iconButton("##3d_sim", sim ? icon::Pause : icon::Play, sim ? "||" : ">",
                   sim ? "Pause the simulation (Space)" : "Simulate the cloth with the motion (Space)", sim))
        sim = !sim;
    toolbarNext(btn);
    if (iconButton("##3d_refit", icon::Refresh, "Fit", work.active ? "Start the fit again" : "Re-fit the garment on the avatar")) session_->resetGarment();
    toolbarNext(btn);
    if (iconButton("##3d_cancel_fit", icon::Close, "X", work.active ? "Stop: the avatar keeps what it wears" : "No fit is running", false, work.active))
        session_->cancelGarmentWork();
    toolbarNext(btn);
    const bool accurate = session_->accurateCloth();
    if (iconButton("##3d_quality", icon::Sparkle, "HQ",
                   accurate ? "Accurate cloth is on (8 substeps). Click for interactive speed."
                            : "Accurate cloth: 8 substeps, about 2x slower",
                   accurate))
        session_->setAccurateCloth(!accurate);
    toolbarSeparator();
    struct View {
        const char* id;
        const char* text;
        Camera::Preset preset;
        float yaw;
    };
    const View views[] = {{"##3d_front", "Front", Camera::Preset::Front, 0.0f},
                          {"##3d_back", "Back", Camera::Preset::Back, 0.0f},
                          {"##3d_left", "Left", Camera::Preset::Left, 0.0f},
                          {"##3d_right", "Right", Camera::Preset::Right, 0.0f},
                          {"##3d_tq", "3/4", Camera::Preset::Front, 35.0f}};
    for (int i = 0; i < 5; ++i) {
        if (i > 0) toolbarNext(ImGui::CalcTextSize(views[i].text).x + 16.0f);
        if (textButton(views[i].id, views[i].text, "Camera view")) {
            camera_.applyPreset(views[i].preset);
            if (views[i].yaw != 0.0f) {
                camera_.yaw += views[i].yaw;
                camera_.setFraming(camera_.target.y, camera_.distance);
            }
        }
    }
    toolbarNext(btn);
    if (iconButton("##3d_frame", icon::Zoom, "Fit", "Frame the avatar")) camera_.reset();
    toolbarSeparator();
    if (iconButton("##3d_bg", icon::Contrast, "BG", studioBackground_ ? "Back to the dark background" : "Light studio background",
                   studioBackground_)) {
        studioBackground_ = !studioBackground_;
        if (studioBackground_) {
            savedBackground_ = viewOptions_.background;
            viewOptions_.background = Vec3(0.58f, 0.59f, 0.62f);
        } else {
            viewOptions_.background = savedBackground_;
        }
    }
    toolbarNext(btn);
    const int light = std::clamp(viewOptions_.lightingPreset, 0, 2);
    const std::string lightTip = std::string("Lighting: ") + kLightingNames[light] + " (click to change)";
    if (iconButton("##3d_light", icon::Sun, "Light", lightTip.c_str())) viewOptions_.lightingPreset = (light + 1) % 3;
    toolbarNext(btn);
    if (iconButton("##3d_snap", icon::Camera, "Shot", "Save a snapshot of the 3D view (PNG in the renders folder)")) {
        std::error_code ec;
        fs::create_directories("renders", ec);
        char stamp[32];
        const std::time_t now = std::time(nullptr);
        std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", std::localtime(&now));
        snapshotPath_ = std::string("renders/snapshot_") + stamp + "_" + std::to_string(++snapshotCount_) + ".png";
        snapshotRequested_ = true;
    }
    toolbarSeparator();
    if (iconButton("##3d_undo", icon::Undo, "Undo", "Undo (Ctrl+Z)", false, session_->canUndoDocument()))
        CommandRegistry::instance().execute("edit_undo");
    toolbarNext(btn);
    if (iconButton("##3d_redo", icon::Redo, "Redo", "Redo (Ctrl+Y)", false, session_->canRedoDocument()))
        CommandRegistry::instance().execute("edit_redo");
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0.0f, 2.0f));

    // Body: vertical display strip + scene.
    const float stripW = btn + 8.0f;
    const ImVec2 body = ImGui::GetContentRegionAvail();
    ImGui::SetCursorPosX(0.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::panelDark());
    ImGui::BeginChild("3DDisplayStrip", ImVec2(stripW, body.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleColor();
    ImGui::SetCursorPos(ImVec2(4.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 3.0f));
    struct Toggle {
        const char* id;
        const char* icon;
        const char* fallback;
        const char* tip;
        bool* value;
    };
    const Toggle toggles[] = {{"##v_avatar", icon::Person, "Av", "Show the avatar", &viewOptions_.showAvatar},
                              {"##v_garment", icon::Layers, "Gm", "Show the garment", &viewOptions_.showGarment},
                              {"##v_wire", icon::Grid, "Wf", "Wireframe", &viewOptions_.wireframe},
                              {"##v_details", icon::Scissors, "St", "Stitching, pockets and buttons (render only)", &viewOptions_.showDetails},
                              {"##v_skin", icon::Smile, "Sk", "Skin shading", &viewOptions_.skinShading},
                              {"##v_fold", icon::Sliders, "Fd", "Fold shading on white fabric", &viewOptions_.foldShading},
                              {"##v_normals", icon::Pulse, "N", "Show surface normals", &viewOptions_.normalView},
                              {"##v_floor", icon::Frame, "Fl", "Floor", &viewOptions_.showFloor}};
    for (const Toggle& t : toggles) {
        ImGui::SetCursorPosX(4.0f);
        if (iconButton(t.id, t.icon, t.fallback, t.tip, *t.value)) *t.value = !*t.value;
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::SameLine(0.0f, 0.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::BeginChild("OpenGL3DCanvas", ImVec2(0.0f, body.y), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    sceneOverlayOrigin_ = ImGui::GetWindowPos();
    sceneOverlaySize_ = ImGui::GetWindowSize();
    sceneOverlayValid_ = true;
    if (sceneDraw_) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddCallback(&AppShell::sceneDrawCallback, this);
        dl->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
    }
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    handleViewportCameraInput();
    const bool hovered = ImGui::IsItemHovered();
    if (!quietScene_ && sceneDraw_) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        // What is being fitted and how far it is; which garment is shown, whenever that is not the open document as it is now.
        if (work.active || !work.worn.empty()) {
            const std::string first = work.active ? work.text : work.worn;
            const std::string second = work.active ? work.worn : std::string();
            const float wrap = std::max(80.0f, sceneOverlaySize_.x - 60.0f);
            const ImVec2 t1 = ImGui::CalcTextSize(first.c_str(), nullptr, false, wrap);
            const ImVec2 t2 = second.empty() ? ImVec2(0.0f, 0.0f) : ImGui::CalcTextSize(second.c_str(), nullptr, false, wrap);
            const float tw = std::max(t1.x, t2.x), bar = work.active ? 7.0f : 0.0f;
            const ImVec2 a(canvasPos.x + (sceneOverlaySize_.x - tw) * 0.5f - 14.0f, canvasPos.y + 14.0f);
            const ImVec2 b(a.x + tw + 28.0f, a.y + t1.y + t2.y + bar + 12.0f);
            dl->AddRectFilled(a, b, u32(rgb(20, 22, 26, 0.82f)), 8.0f);
            dl->AddText(nullptr, 0.0f, ImVec2(a.x + 14.0f, a.y + 6.0f), u32(rgb(235, 237, 240)), first.c_str(), nullptr, wrap);
            if (!second.empty()) dl->AddText(nullptr, 0.0f, ImVec2(a.x + 14.0f, a.y + 6.0f + t1.y), u32(rgb(176, 180, 188)), second.c_str(), nullptr, wrap);
            if (work.active) {
                const ImVec2 p(a.x + 14.0f, b.y - 9.0f);
                dl->AddRectFilled(p, ImVec2(p.x + tw, p.y + 3.0f), u32(rgb(255, 255, 255, 0.16f)), 1.5f);
                dl->AddRectFilled(p, ImVec2(p.x + tw * std::clamp(work.progress, 0.0f, 1.0f), p.y + 3.0f), u32(Palette::accent()), 1.5f);
            }
        }
        if (hovered && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
            const char* hint = "Drag to orbit  -  Right-drag to pan  -  Scroll to zoom";
            const ImVec2 ts = ImGui::CalcTextSize(hint);
            dl->AddText(ImVec2(canvasPos.x + sceneOverlaySize_.x - ts.x - 12.0f, canvasPos.y + sceneOverlaySize_.y - ts.y - 10.0f),
                        u32(rgb(230, 232, 236, 0.55f)), hint);
        }
    }
    ImGui::EndChild();
    ImGui::EndChild();
}

// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// 2D pattern window
// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

void AppShell::render2DWindow(const ImVec2& size) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::panel());
    ImGui::BeginChild("Window2D", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    const bool documentPattern = session_->isCustomPattern() || activeWorkspace_ == WorkspaceType::PATTERN;
    titleBar("2D Pattern Window", documentPattern ? "pattern project" : "view only");
    if (!documentPattern) {
        ImGui::SetCursorPos(ImVec2(6.0f, ImGui::GetCursorPosY() + 2.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 2.0f));
        const float btn = ImGui::GetFrameHeight() + 4.0f;
        if (iconButton("##2d_fit", icon::Zoom, "Fit", "Fit all pieces in the window")) pattern2DFit_ = true;
        toolbarNext(btn);
        if (iconButton("##2d_grid", icon::Grid, "Grid", "Grid", patternEditor_.showGrid)) patternEditor_.showGrid = !patternEditor_.showGrid;
        toolbarNext(btn);
        if (iconButton("##2d_sa", icon::Ruler, "SA", "Show the seam allowance", patternEditor_.showSeamAllowance))
            patternEditor_.showSeamAllowance = !patternEditor_.showSeamAllowance;
        toolbarSeparator();
        if (textButton("##2d_newpattern", "Edit as pattern project...",
                       "The pieces of a ready-made garment are shown read-only. Start a pattern project to draw and edit pieces."))
            showNewProjectModal_ = true;
        ImGui::PopStyleVar();
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
    }
    ImGui::SetCursorPosX(0.0f);
    ImGui::BeginChild("PatternCanvas2D", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
                      documentPattern ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    if (documentPattern) {
        patternWorkspace_.render(*session_, projectMessage_);
        if (patternWorkspace_.sceneApplyRequested) {
            patternWorkspace_.sceneApplyRequested = false;
            applySceneSettings(*session_, true);
        }
    } else {
        renderGarmentPatternCanvas();
    }
    ImGui::EndChild();
    ImGui::EndChild();
}

void AppShell::renderGarmentPatternCanvas() {
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 20.0f || size.y < 20.0f) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    dl->AddRectFilled(origin, end, u32(rgb(214, 215, 218)));   // light drafting paper, like the CLO 2D window

    // Pieces of the garment on the avatar, each in its own frame, packed in rows (metres).
    struct Piece {
        std::string name;
        std::vector<Vec2> pts;
        float minX, minY, maxX, maxY;
        Vec2 offset;
        float seamMm;
    };
    std::vector<Piece> pieces;
    if (session_->garmentKind() != GarmentKind::LegacyShell) {
        const Garment& g = session_->pattern();
        for (const auto& panel : g.panels) {
            Piece p;
            p.name = panel.name;
            p.seamMm = panel.seamAllowanceMM;
            p.pts = panel.boundary.points;
            if (p.pts.size() < 3) {
                p.pts.clear();
                for (const auto& e : panel.semanticEdges)
                    if (e.curve) {
                        const auto s = e.curve->sample(10);
                        if (!s.empty()) p.pts.insert(p.pts.end(), s.begin(), s.end() - 1);
                    }
            }
            if (p.pts.size() < 3) continue;
            p.minX = p.maxX = p.pts[0].x;
            p.minY = p.maxY = p.pts[0].y;
            for (const Vec2& v : p.pts) {
                p.minX = std::min(p.minX, v.x);
                p.maxX = std::max(p.maxX, v.x);
                p.minY = std::min(p.minY, v.y);
                p.maxY = std::max(p.maxY, v.y);
            }
            pieces.push_back(std::move(p));
        }
    }
    if (pieces.empty()) {
        const char* msg = session_->garmentWorkPending() ? "Preparing the pattern..." : "This garment has no 2D pattern to show.";
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        dl->AddText(ImVec2(origin.x + (size.x - ts.x) * 0.5f, origin.y + (size.y - ts.y) * 0.5f), u32(rgb(90, 92, 98)), msg);
        ImGui::Dummy(size);
        return;
    }
    const float gapM = 0.08f;
    float totalArea = 0.0f;
    for (const Piece& p : pieces) totalArea += (p.maxX - p.minX + gapM) * (p.maxY - p.minY + gapM);
    const float rowWidth = std::max(0.6f, std::sqrt(totalArea * size.x / std::max(size.y, 1.0f)));
    float x = 0.0f, y = 0.0f, rowH = 0.0f, layoutW = 0.0f;
    for (Piece& p : pieces) {
        const float w = p.maxX - p.minX, h = p.maxY - p.minY;
        if (x > 0.0f && x + w > rowWidth) {
            x = 0.0f;
            y += rowH + gapM;
            rowH = 0.0f;
        }
        p.offset = Vec2(x - p.minX, -y - p.maxY);   // rows go downwards (pattern y is up)
        x += w + gapM;
        rowH = std::max(rowH, h);
        layoutW = std::max(layoutW, x - gapM);
    }
    const float layoutH = y + rowH;

    // View: fit, then wheel zoom about the cursor and right/middle-drag pan.
    ImGui::InvisibleButton("##pattern2d", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                                                    ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiIO& io = ImGui::GetIO();
    const float baseScale = 0.88f * std::min(size.x / std::max(layoutW, 0.05f), size.y / std::max(layoutH, 0.05f));
    if (pattern2DFit_) {
        pattern2DZoom_ = 1.0f;
        pattern2DPan_ = ImVec2(0.0f, 0.0f);
        pattern2DFit_ = false;
    }
    const float scale = baseScale * pattern2DZoom_;
    const ImVec2 centre(origin.x + size.x * 0.5f + pattern2DPan_.x, origin.y + size.y * 0.5f + pattern2DPan_.y);
    auto toScreen = [&](const Vec2& v) {
        return ImVec2(centre.x + (v.x - layoutW * 0.5f) * scale, centre.y + (-v.y - layoutH * 0.5f) * scale);
    };
    if (hovered && io.MouseWheel != 0.0f) {
        const float factor = io.MouseWheel > 0.0f ? 1.15f : 1.0f / 1.15f;
        const float nz = std::clamp(pattern2DZoom_ * factor, 0.2f, 12.0f);
        const float f = nz / pattern2DZoom_;
        const ImVec2 m = io.MousePos;
        pattern2DPan_.x = (pattern2DPan_.x + origin.x + size.x * 0.5f - m.x) * f + m.x - origin.x - size.x * 0.5f;
        pattern2DPan_.y = (pattern2DPan_.y + origin.y + size.y * 0.5f - m.y) * f + m.y - origin.y - size.y * 0.5f;
        pattern2DZoom_ = nz;
    }
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f))) {
        pattern2DPan_.x += io.MouseDelta.x;
        pattern2DPan_.y += io.MouseDelta.y;
    }

    dl->PushClipRect(origin, end, true);
    if (patternEditor_.showGrid) {
        const float step = 0.1f * scale;   // 10 cm
        if (step > 6.0f) {
            const ImVec2 o = toScreen(Vec2(0.0f, 0.0f));
            const float startX = o.x - std::floor((o.x - origin.x) / step) * step;
            const float startY = o.y - std::floor((o.y - origin.y) / step) * step;
            for (float gx = startX; gx < end.x; gx += step) dl->AddLine(ImVec2(gx, origin.y), ImVec2(gx, end.y), u32(rgb(196, 198, 202)));
            for (float gy = startY; gy < end.y; gy += step) dl->AddLine(ImVec2(origin.x, gy), ImVec2(end.x, gy), u32(rgb(196, 198, 202)));
        }
    }
    const ImVec4 fabric = toVec4(viewOptions_.garmentColor);
    const ImVec4 fill(0.72f + 0.28f * fabric.x * 0.6f, 0.72f + 0.28f * fabric.y * 0.6f, 0.72f + 0.28f * fabric.z * 0.6f, 1.0f);
    int clicked = -2;
    for (size_t i = 0; i < pieces.size(); ++i) {
        const Piece& p = pieces[i];
        std::vector<ImVec2> sp;
        sp.reserve(p.pts.size());
        for (const Vec2& v : p.pts) sp.push_back(toScreen(Vec2(v.x + p.offset.x, v.y + p.offset.y)));
        const bool selected = static_cast<int>(i) == pattern2DSelected_;
        // Fill with a fan from the centroid (pattern pieces are close to star-shaped; the outline is exact).
        ImVec2 c(0.0f, 0.0f);
        for (const ImVec2& q : sp) {
            c.x += q.x;
            c.y += q.y;
        }
        c.x /= static_cast<float>(sp.size());
        c.y /= static_cast<float>(sp.size());
        const ImU32 fillCol = u32(selected ? ImVec4(fill.x * 0.92f, fill.y * 0.96f, 1.0f, 1.0f) : fill);
        for (size_t k = 0; k < sp.size(); ++k) dl->AddTriangleFilled(c, sp[k], sp[(k + 1) % sp.size()], fillCol);
        if (patternEditor_.showSeamAllowance && p.seamMm > 0.0f) {
            // Seam allowance: the outline pushed out by the allowance (vertex normals; display only).
            const float off = p.seamMm * 0.001f * scale;
            std::vector<ImVec2> outer(sp.size());
            const float orient = [&] {
                float a = 0.0f;
                for (size_t k = 0; k < sp.size(); ++k) a += sp[k].x * sp[(k + 1) % sp.size()].y - sp[(k + 1) % sp.size()].x * sp[k].y;
                return a >= 0.0f ? 1.0f : -1.0f;
            }();
            for (size_t k = 0; k < sp.size(); ++k) {
                const ImVec2& prev = sp[(k + sp.size() - 1) % sp.size()];
                const ImVec2& next = sp[(k + 1) % sp.size()];
                ImVec2 t(next.x - prev.x, next.y - prev.y);
                const float len = std::max(1e-4f, std::sqrt(t.x * t.x + t.y * t.y));
                outer[k] = ImVec2(sp[k].x - orient * t.y / len * off, sp[k].y + orient * t.x / len * off);
            }
            dl->AddPolyline(outer.data(), static_cast<int>(outer.size()), u32(rgb(120, 124, 132, 0.8f)), ImDrawFlags_Closed, 1.0f);
        }
        dl->AddPolyline(sp.data(), static_cast<int>(sp.size()), u32(selected ? Palette::accent() : rgb(40, 42, 48)), ImDrawFlags_Closed,
                        selected ? 2.5f : 1.6f);
        const ImVec2 ts = ImGui::CalcTextSize(p.name.c_str());
        if (ts.x < (p.maxX - p.minX) * scale)
            dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), u32(rgb(60, 62, 68)), p.name.c_str());
        if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            // Point in polygon (even-odd).
            const ImVec2 m = io.MousePos;
            bool inside = false;
            for (size_t k = 0, j = sp.size() - 1; k < sp.size(); j = k++)
                if (((sp[k].y > m.y) != (sp[j].y > m.y)) && (m.x < (sp[j].x - sp[k].x) * (m.y - sp[k].y) / (sp[j].y - sp[k].y) + sp[k].x))
                    inside = !inside;
            if (inside) clicked = static_cast<int>(i);
            else if (clicked == -2) clicked = -1;
        }
    }
    if (clicked != -2) pattern2DSelected_ = clicked;
    // Caption and selection info.
    char info[160];
    if (pattern2DSelected_ >= 0 && pattern2DSelected_ < static_cast<int>(pieces.size())) {
        const Piece& p = pieces[static_cast<size_t>(pattern2DSelected_)];
        std::snprintf(info, sizeof(info), "%s  -  %.1f x %.1f cm  -  seam allowance %.0f mm", p.name.c_str(), (p.maxX - p.minX) * 100.0f,
                      (p.maxY - p.minY) * 100.0f, p.seamMm);
    } else {
        std::snprintf(info, sizeof(info), "%zu pieces  -  click a piece to measure it  -  scroll to zoom, right-drag to pan", pieces.size());
    }
    dl->AddText(ImVec2(origin.x + 10.0f, end.y - ImGui::GetTextLineHeight() - 8.0f), u32(rgb(80, 82, 88)), info);
    dl->PopClipRect();
}

// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// Object Browser
// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

bool AppShell::runDesignCommand(const nlohmann::json& cmd) {
    std::string msg;
    const bool ok = session_->applyDesignCommand(cmd, msg);
    projectMessage_ = ok ? msg : "That didn't work: " + msg;
    return ok;
}

void AppShell::renderObjectBrowser() {
    titleBar("Object Browser");
    if (showOutfitTab_ || showAccessoriesTab_ || showFootwearTab_) return;   // automation: room for the studio

    ImGui::SetCursorPos(ImVec2(6.0f, ImGui::GetCursorPosY() + 2.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 2.0f));
    struct Tab {
        const char* id;
        const char* icon;
        const char* fallback;
        const char* tip;
    };
    const Tab tabs[] = {{"##ob_fabrics", icon::Palette, "Fab", "Fabrics"},
                        {"##ob_garments", icon::Layers, "Gar", "Garments and pattern pieces"},
                        {"##ob_avatar", icon::Person, "Ava", "Avatar"},
                        {"##ob_scene", icon::Sun, "Scn", "Scene and lighting"}};
    for (int i = 0; i < 4; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, 2.0f);
        if (iconButton(tabs[i].id, tabs[i].icon, tabs[i].fallback, tabs[i].tip, objectTab_ == i)) objectTab_ = i;
    }
    ImGui::PopStyleVar();
    {   // underline
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + ImGui::GetWindowWidth(), p.y), u32(rgb(0, 0, 0, 0.5f)));
        ImGui::Dummy(ImVec2(0.0f, 3.0f));
    }

    const float bottomGrip = 6.0f;
    ImGui::BeginChild("ObjectList", ImVec2(0.0f, ImGui::GetContentRegionAvail().y - bottomGrip),
                      ImGuiChildFlags_AlwaysUseWindowPadding);
    const auto& d = session_->garmentDocument();
    const bool hasDoc = session_->hasActiveDocument();
    const bool patternDoc = session_->isCustomPattern();
    const bool outfitDoc = session_->isOutfit();
    if (objectTab_ == 0) {
        const bool library = hasDoc && (patternDoc || outfitDoc);
        if (library) {
            const doc::FabricEntry* sel = nullptr;
            for (const auto& f : d.fabrics)
                if (f.id == selectedFabric_) sel = &f;
            if (textButton("##ob_add", "+ Add", "Add a new fabric to this project")) {
                const std::string name = "Fabric " + std::to_string(d.fabrics.size() + 1);
                if (runDesignCommand({{"op", "create_fabric"}, {"name", name}, {"physicalPreset", "cotton_jersey"},
                                      {"color", {0.82f, 0.80f, 0.78f}}}) &&
                    session_->lastCreated().contains("fabric") && session_->lastCreated()["fabric"].is_string())
                    selectedFabric_ = session_->lastCreated()["fabric"].get<std::string>();
            }
            ImGui::SameLine(0.0f, 2.0f);
            if (textButton("##ob_copy", "Copy", "Duplicate the selected fabric", false, sel != nullptr) && sel) {
                const doc::FabricEntry f = *sel;
                runDesignCommand({{"op", "create_fabric"}, {"name", f.name + " copy"}, {"physicalPreset", f.physical.presetId},
                                  {"color", {f.visual.color.x, f.visual.color.y, f.visual.color.z}}});
            }
            ImGui::SameLine(0.0f, 2.0f);
            const bool canAssign = sel && (patternDoc || (outfitDoc && !selectedInstance_.empty()));
            if (textButton("##ob_assign", "Assign", patternDoc ? "Use this fabric on every pattern piece"
                                                               : "Use this fabric on the garment selected in the Garments tab",
                           false, canAssign) && sel) {
                const std::string id = sel->id;
                if (patternDoc) runDesignCommand({{"op", "assign_fabric"}, {"fabric", id}});
                else runDesignCommand({{"op", "assign_garment_fabric"}, {"instance", selectedInstance_}, {"fabric", id}});
            }
            ImGui::Spacing();
            for (size_t i = 0; i < d.fabrics.size(); ++i) {
                const auto& f = d.fabrics[i];
                int uses = 0;
                for (const auto& p : d.pattern.pieces)
                    if (p.fabricId == f.id || (p.fabricId.empty() && i == 0)) ++uses;   // no own fabric: the default one
                for (const auto& inst : d.instances)
                    if (inst.fabricId == f.id) ++uses;
                const std::string sub = f.physical.presetId + (f.physical.measurement.is_object() ? "  -  " + fabricOrigin(f.physical) : "") + (uses ? "  -  used " + std::to_string(uses) + "x" : "  -  not used yet") +
                                        (f.visual.textureAsset.empty() ? "" : "  -  textured");
                ImGui::PushID(static_cast<int>(i));
                const RowResult r = listRow("##fabric", nullptr, toVec4(f.visual.color), f.name.c_str(), sub.c_str(),
                                            selectedFabric_ == f.id, uses > 0);
                if (r.clicked) selectedFabric_ = f.id;
                ImGui::PopID();
            }
            if (d.fabrics.empty()) ImGui::TextDisabled("No fabrics yet. Click + Add, or double-click one in the Library.");
            if (sel) {
                if (fabricEditFor_ != sel->id) {
                    fabricEditFor_ = sel->id;
                    fabricColorEdit_[0] = sel->visual.color.x;
                    fabricColorEdit_[1] = sel->visual.color.y;
                    fabricColorEdit_[2] = sel->visual.color.z;
                    fabricRoughEdit_ = sel->visual.roughness;
                }
                ImGui::Spacing();
                caption("PROPERTIES");
                const std::string id = sel->id;
                const float labelW = 90.0f;
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Colour");
                ImGui::SameLine(labelW);
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::ColorEdit3("##ob_fabcolor", fabricColorEdit_, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
                if (ImGui::IsItemDeactivatedAfterEdit())
                    runDesignCommand({{"op", "update_fabric_visual"}, {"fabric", id},
                                      {"color", {fabricColorEdit_[0], fabricColorEdit_[1], fabricColorEdit_[2]}}});
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Roughness");
                ImGui::SameLine(labelW);
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::SliderFloat("##ob_fabrough", &fabricRoughEdit_, 0.2f, 1.0f, "%.2f");
                if (ImGui::IsItemDeactivatedAfterEdit())
                    runDesignCommand({{"op", "update_fabric_visual"}, {"fabric", id}, {"roughness", fabricRoughEdit_}});
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Physics");
                ImGui::SameLine(labelW);
                ImGui::SetNextItemWidth(-1.0f);
                if (ImGui::BeginCombo("##ob_fabpreset", sel->physical.presetId.c_str())) {
                    for (size_t k = 0; k < kFabricPresetCount; ++k) {
                        const FabricPreset& fp = FabricPresets::all()[k];
                        const std::string pid = doc::fabricPresetIdToString(fp.id);
                        if (ImGui::Selectable(fp.name, pid == sel->physical.presetId))
                            runDesignCommand({{"op", "update_fabric_physical"}, {"fabric", id}, {"physicalPreset", pid}});
                    }
                    ImGui::EndCombo();
                }
                ImGui::Spacing();
                caption("MEASURED PROPERTIES");
                measuredFabric_.render(*sel, [&](const nlohmann::json& cmd) { runDesignCommand(cmd); });
            }
        } else {
            caption("Fabric of the selected garment");
            const auto& presets = FabricPresets::all();
            const bool canChange = session_->garmentKind() != GarmentKind::LegacyShell;
            for (size_t i = 0; i < kFabricPresetCount; ++i) {
                const FabricPreset& fp = presets[i];
                ImGui::PushID(static_cast<int>(i));
                const bool current = session_->fabricPreset() == fp.id;
                const RowResult r = listRow("##preset", nullptr, toVec4(fp.baseColor), fp.name,
                                            current ? "In use (estimated preset)" : "Double-click to use", current, current);
                if (r.doubleClicked && canChange && !current) {
                    session_->setFabricPreset(fp.id);
                    applyFabricLook(*session_);
                    chatLog_.push_back(std::string("Fabric changed to ") + fp.name);
                }
                ImGui::PopID();
            }
        }
    } else if (objectTab_ == 1) {
        if (outfitDoc) {
            for (size_t i = 0; i < d.instances.size(); ++i) {
                const auto& inst = d.instances[i];
                const doc::FabricEntry* fab = nullptr;
                for (const auto& f : d.fabrics)
                    if (f.id == inst.fabricId) fab = &f;
                const std::string sub = inst.garment.garmentKind + "  -  layer " + std::to_string(inst.layer) +
                                        (fab ? "  -  " + fab->name : "") + (inst.visible ? "" : "  -  hidden");
                ImGui::PushID(static_cast<int>(i));
                const RowResult r = listRow("##inst", icon::Layers, fab ? toVec4(fab->visual.color) : rgb(62, 92, 140),
                                            inst.garment.name.c_str(), sub.c_str(), selectedInstance_ == inst.instanceId,
                                            inst.visible);
                if (r.clicked) selectedInstance_ = inst.instanceId;
                ImGui::PopID();
            }
            if (d.instances.empty()) ImGui::TextDisabled("This outfit is empty. Add garments in the Outfit Builder tab.");
            for (const auto& inst : d.instances) {
                if (inst.instanceId != selectedInstance_) continue;
                ImGui::Spacing();
                caption("PROPERTIES");
                bool visible = inst.visible;
                if (ImGui::Checkbox("Visible##ob_instvis", &visible))
                    runDesignCommand({{"op", "set_garment_visibility"}, {"instance", inst.instanceId}, {"visible", visible}});
                ImGui::TextDisabled("Placement, layer and fabric are in the Outfit Builder tab below.");
            }
        } else if (patternDoc) {
            for (size_t i = 0; i < d.pattern.pieces.size(); ++i) {
                const auto& p = d.pattern.pieces[i];
                const doc::FabricEntry* fab = nullptr;
                for (const auto& f : d.fabrics)
                    if (f.id == p.fabricId) fab = &f;
                const std::string sub = std::to_string(p.vertices.size()) + " points" + (fab ? "  -  " + fab->name : "");
                ImGui::PushID(static_cast<int>(i));
                listRow("##piece", icon::Pen, fab ? toVec4(fab->visual.color) : rgb(90, 95, 105), p.name.c_str(), sub.c_str(), false);
                ImGui::PopID();
            }
            ImGui::TextDisabled("Edit pieces in the 2D pattern window.");
        } else {
            const std::string name = garmentKindName(session_->garmentKind());
            listRow("##current", icon::Layers, toVec4(viewOptions_.garmentColor), name.c_str(),
                    session_->garmentWorkPending() ? "Being fitted" : session_->installedForDocument() ? "On the avatar" : "Not fitted yet", true, true);
            if (session_->garmentKind() != GarmentKind::LegacyShell) {
                caption("Pattern panels");
                const Garment& g = session_->pattern();
                for (size_t i = 0; i < g.panels.size(); ++i) {
                    ImGui::PushID(static_cast<int>(i));
                    const std::string sub = std::to_string(g.panels[i].semanticEdges.size()) + " edges";
                    listRow("##panel", icon::Pen, rgb(70, 74, 82), g.panels[i].name.c_str(), sub.c_str(), false);
                    ImGui::PopID();
                }
            }
        }
    } else if (objectTab_ == 2) {
        const CharacterAsset& c = session_->character();
        listRow("##avatar", icon::Person, toVec4(viewOptions_.skinColor), c.name.c_str(),
                (std::to_string(c.renderMesh.vertices.size()) + " vertices, SMPL-24 skeleton").c_str(), true, viewOptions_.showAvatar);
        ImGui::Spacing();
        ImGui::Checkbox("Show avatar##ob", &viewOptions_.showAvatar);
        ImGui::Checkbox("Skin shading##ob", &viewOptions_.skinShading);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Skin tone");
        ImGui::SameLine(90.0f);
        ImGui::ColorEdit3("##ob_skin", &viewOptions_.skinColor.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        MotionController& motion = session_->motion();
        ImGui::Spacing();
        caption("Motion");
        ImGui::SetNextItemWidth(-1.0f);
        const int clip = motion.clipIndex();
        {   // BeginCombo does not report itself to the UI test hooks
            const ImVec2 p = ImGui::GetCursorScreenPos();
            uitest::noteItem("##ob_clip", p, ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y + ImGui::GetFrameHeight()));
        }
        if (ImGui::BeginCombo("##ob_clip", clip >= 0 && static_cast<size_t>(clip) < motion.clipCount()
                                               ? motion.clipName(static_cast<size_t>(clip)).c_str()
                                               : "")) {
            for (size_t i = 0; i < motion.clipCount(); ++i)
                if (ImGui::Selectable(motion.clipName(i).c_str(), static_cast<int>(i) == clip)) motion.setClipIndex(static_cast<int>(i));
            ImGui::EndCombo();
        }
        if (pillButton("##ob_play", motion.playing() ? "Pause" : "Play", Palette::accent(), true, 80.0f))
            motion.setPlaying(!motion.playing());
        ImGui::SameLine();
        if (pillButton("##ob_rest", "Rest pose", rgb(70, 73, 80), true, 90.0f)) motion.resetToRestPose();
    } else {
        const float labelW = 90.0f;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Lighting");
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::Combo("##ob_light", &viewOptions_.lightingPreset, kLightingNames, 3);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Exposure");
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::SliderFloat("##ob_exposure", &viewOptions_.exposure, 0.3f, 2.5f, "%.2f");
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Background");
        ImGui::SameLine(labelW);
        ImGui::ColorEdit3("##ob_bg", &viewOptions_.background.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        ImGui::Checkbox("Floor##ob", &viewOptions_.showFloor);
        ImGui::Checkbox("Wireframe##ob", &viewOptions_.wireframe);
        ImGui::Checkbox("Studio rendering##ob", &viewOptions_.studio);
        ImGui::Checkbox("Show cloth stretch##ob", &viewOptions_.stretchView);
        if (viewOptions_.stretchView) ImGui::TextDisabled("grey 0%%, yellow 7.5%%, red 15%% or more");
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("These are view settings only; they never change the garment or the simulation.");
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
    // Drag the bottom edge to give the studio below more or less room.
    splitter("##split_ob", false, bottomGrip, ImGui::GetWindowWidth(), &objectBrowserHeight_, 120.0f, 800.0f, 1.0f);
}

// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// Status bar
// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

void AppShell::renderStatusBar(bool isSimulating, bool useGPUBackend, GPUXPBDClothSolver& gpuSolver) {
    ImGui::AlignTextToFramePadding();
    if (session_->hasActiveDocument()) {
        statusDot(session_->documentDirty() ? Palette::warning() : Palette::success());
        ImGui::Text("%s", session_->garmentDocument().name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", session_->documentDirty() ? "unsaved changes" : "saved");
    } else {
        statusDot(rgb(120, 124, 132));
        ImGui::TextDisabled("%s  -  not a saved project yet", garmentKindName(session_->garmentKind()));
    }
    ImGui::SameLine(0.0f, 18.0f);
    if (const GarmentWork work = garmentWork(*session_); work.active) {
        ImGui::ProgressBar(work.progress, ImVec2(140.0f, ImGui::GetTextLineHeight()), session_->fitting() ? "Fitting" : "Preparing");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", work.text.c_str());
    } else if (isSimulating) {
        statusDot(Palette::accent());
        ImGui::Text("Simulating  %.1f ms/step", session_->lastStepMs());
    } else {
        ImGui::TextDisabled("Ready");
    }
    if (!projectMessage_.empty()) {
        ImGui::SameLine(0.0f, 18.0f);
        const float maxW = std::max(60.0f, ImGui::GetWindowWidth() - ImGui::GetCursorPosX() - 300.0f);
        ImGui::PushClipRect(ImGui::GetCursorScreenPos(),
                            ImVec2(ImGui::GetCursorScreenPos().x + maxW, ImGui::GetCursorScreenPos().y + ImGui::GetFrameHeight()), true);
        ImGui::TextDisabled("%s", projectMessage_.c_str());
        ImGui::PopClipRect();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", projectMessage_.c_str());
    }
    // Right side: layout buttons, backend, FPS.
    const float right = ImGui::GetWindowWidth() - 10.0f;
    const float btn = ImGui::GetFrameHeight();
    char info[64];
    std::snprintf(info, sizeof(info), "%s  -  %.0f fps", useGPUBackend && gpuSolver.isGPUAvailable() ? "GPU" : "CPU",
                  ImGui::GetIO().Framerate);
    const float infoW = ImGui::CalcTextSize(info).x;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 10.0f, right - infoW - 3.0f * (btn + 22.0f) - 20.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 0.0f));
    const struct {
        const char* id;
        const char* text;
        const char* tip;
        ViewportState::Mode mode;
    } layouts[] = {{"##lay_split", "3D|2D", "3D and 2D side by side", ViewportState::Mode::SPLIT_2D_3D},
                   {"##lay_3d", "3D", "3D window only", ViewportState::Mode::VIEW_3D},
                   {"##lay_2d", "2D", "2D window only", ViewportState::Mode::VIEW_2D}};
    for (const auto& l : layouts) {
        const bool active = activeWorkspace_ != WorkspaceType::AI_COPILOT && viewportState_.mode == l.mode;
        if (textButton(l.id, l.text, l.tip, active)) {
            viewportState_.mode = l.mode;
            if (activeWorkspace_ == WorkspaceType::AI_COPILOT) activeWorkspace_ = WorkspaceType::DESIGN;
        }
        ImGui::SameLine();
    }
    ImGui::PopStyleVar();
    ImGui::SameLine(0.0f, 12.0f);
    ImGui::TextDisabled("%s", info);
}

} // namespace ui
} // namespace clo3d
