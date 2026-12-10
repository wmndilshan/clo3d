#include "AppShell.h"
#include "cpp/tools/ToolRegistry.h"
#include <algorithm>
#include <chrono>
#include <iostream>

namespace clo3d {
namespace ui {

AppShell::AppShell() {
  chatLog_.push_back(
      "System: Professional Fashion CAD Workstation initialized.");
  chatLog_.push_back(
      "System: Command Palette ready (Press Ctrl+K to search all tools).");
}

void AppShell::initialize(AppState *appState, CommandHistory *cmdHistory,
                          GLFWwindow *window) {
  appState_ = appState;
  cmdHistory_ = cmdHistory;
  Theme::applyDarkTheme();
  registerSystemCommands(window);
}

void AppShell::registerSystemCommands(GLFWwindow *window) {
  auto &reg = CommandRegistry::instance();

  reg.registerCommand({"sys_exit", "Exit Application", "File", "Alt+F4",
                       "Quit fashion CAD workstation",
                       [window]() { glfwSetWindowShouldClose(window, true); }});

  reg.registerCommand({"edit_undo", "Undo Transaction", "Edit", "Ctrl+Z",
                       "Revert last operation", [this]() {
                         if (session_ && session_->canUndoDocument()) {
                           std::string msg;
                           session_->undoDocument(msg);
                           applyFabricLook(*session_);
                           projectMessage_ = msg;
                           chatLog_.push_back("System: Document Undo — " + msg);
                           return;
                         }
                         if (cmdHistory_ && appState_) {
                           cmdHistory_->undo(*appState_);
                           chatLog_.push_back(
                               "System: Undo — reverted last transaction.");
                         }
                       }});

  reg.registerCommand({"edit_redo", "Redo Transaction", "Edit", "Ctrl+Y",
                       "Reapply undone operation", [this]() {
                         if (session_ && session_->canRedoDocument()) {
                           std::string msg;
                           session_->redoDocument(msg);
                           applyFabricLook(*session_);
                           projectMessage_ = msg;
                           chatLog_.push_back("System: Document Redo — " + msg);
                           return;
                         }
                         if (cmdHistory_ && appState_) {
                           cmdHistory_->redo(*appState_);
                           chatLog_.push_back(
                               "System: Redo — reapplied transaction.");
                         }
                       }});

  reg.registerCommand(
      {"view_fullscreen", "Toggle Fullscreen Viewport", "View", "Ctrl+F11",
       "Focus viewport by toggling sidebars", [this]() {
         viewportState_.isFullscreen = !viewportState_.isFullscreen;
         sidebarCollapsed_ = viewportState_.isFullscreen;
         inspectorCollapsed_ = viewportState_.isFullscreen;
         bottomPanelCollapsed_ = viewportState_.isFullscreen;
       }});

  reg.registerCommand({"view_cmd_palette", "Open Command Palette", "View",
                       "Ctrl+K", "Search and execute commands",
                       [this]() { showCommandPalette_ = true; }});

  // Workspaces
  reg.registerCommand({"ws_design", "Switch to 3D Design Workspace",
                       "Workspace", "", "3D Garment + Material Studio",
                       [this]() { activeWorkspace_ = WorkspaceType::DESIGN; }});
  reg.registerCommand({"ws_pattern", "Switch to 2D Pattern CAD Workspace",
                       "Workspace", "", "2D Vector Pattern Drafting", [this]() {
                         activeWorkspace_ = WorkspaceType::PATTERN;
                       }});
  reg.registerCommand(
      {"ws_simulation", "Switch to Cloth Physics Workspace", "Workspace", "",
       "XPBD Cloth Simulation Setup",
       [this]() { activeWorkspace_ = WorkspaceType::SIMULATION; }});
  reg.registerCommand({"ws_avatar", "Switch to Avatar Studio Workspace",
                       "Workspace", "", "Parametric Body & Pose",
                       [this]() { activeWorkspace_ = WorkspaceType::AVATAR; }});
  reg.registerCommand({"ws_material", "Switch to Fabric & Swatches Workspace",
                       "Workspace", "", "PBR Material Properties", [this]() {
                         activeWorkspace_ = WorkspaceType::MATERIAL;
                       }});
  reg.registerCommand({"ws_render", "Switch to PBR Rendering Workspace",
                       "Workspace", "", "Studio Lighting & Camera",
                       [this]() { activeWorkspace_ = WorkspaceType::RENDER; }});
  reg.registerCommand(
      {"ws_production", "Switch to Production & BOM Workspace", "Workspace", "",
       "Grading, Marker & Tech Pack",
       [this]() { activeWorkspace_ = WorkspaceType::PRODUCTION; }});
  reg.registerCommand({"ws_ai", "Switch to AI Copilot Workspace", "Workspace",
                       "", "AI Garment Reconstruction & Assistant", [this]() {
                         activeWorkspace_ = WorkspaceType::AI_COPILOT;
                       }});
  reg.registerCommand({"ws_review", "Switch to Fit Review Workspace",
                       "Workspace", "", "Virtual Try-on Heatmaps & Review",
                       [this]() { activeWorkspace_ = WorkspaceType::REVIEW; }});
  reg.registerCommand(
      {"ws_engineering", "Switch to Engineering Diagnostics", "Workspace", "",
       "GPU Telemetry & SSBO Diagnostics",
       [this]() { activeWorkspace_ = WorkspaceType::ENGINEERING; }});
}

void AppShell::renderFrame(GLFWwindow *window, AppState &appState,
                           CommandHistory &cmdHistory,
                           SimulationSession &simulation, float lastSimStepMs) {
  appState_ = &appState;
  cmdHistory_ = &cmdHistory;
  session_ = &simulation;
  auto &cpuSolver = simulation.cpuSolver();
  auto &gpuSolver = simulation.gpuSolver();
  auto &clothMesh = simulation.clothMesh();
  bool &isSimulating = simulation.isSimulating();
  bool &useGPUBackend = simulation.useGPUBackend();

  // Handle Keyboard Shortcuts
  ImGuiIO &io = ImGui::GetIO();
  if (!io.WantCaptureKeyboard) {
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_K)) {
      showCommandPalette_ = !showCommandPalette_;
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N)) {
      showNewProjectModal_ = true;
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O)) {
      showOpenProjectModal_ = true;
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S)) {
      if (session_ && !session_->documentPath().empty()) {
        session_->saveProjectDocument(session_->documentPath(),
                                      projectMessage_);
      } else {
        showSaveAsModal_ = true;
      }
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) {
      CommandRegistry::instance().execute("edit_undo");
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y)) {
      CommandRegistry::instance().execute("edit_redo");
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F11)) {
      CommandRegistry::instance().execute("view_fullscreen");
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Space)) {
      isSimulating = !isSimulating;
    }
  }

  // Main Master Window setup (No DockSpace!)
  ImGuiViewport *mainViewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(mainViewport->WorkPos);
  ImGui::SetNextWindowSize(mainViewport->WorkSize);
  ImGui::SetNextWindowViewport(mainViewport->ID);

  ImGuiWindowFlags masterFlags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
      ImGuiWindowFlags_MenuBar;

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

  ImGui::Begin("AppMasterWindow", nullptr, masterFlags);
  ImGui::PopStyleVar(3);

  // 1. Top Application Bar
  renderTopAppBar(window);

  // Calculate Application Region Dimensions
  float totalW = mainViewport->WorkSize.x;
  float totalH = mainViewport->WorkSize.y - ImGui::GetFrameHeight() -
                 28.0f; // Subtract menu & status bar

  float curSidebarW = sidebarCollapsed_ ? 40.0f : sidebarWidth_;
  float curInspectorW = inspectorCollapsed_ ? 32.0f : inspectorWidth_;
  float curBottomH = bottomPanelCollapsed_ ? 28.0f : bottomPanelHeight_;

  float viewportW = totalW - curSidebarW - curInspectorW;
  float mainContentH = totalH - curBottomH;

  // 2. Left Tool Sidebar Region
  ImGui::SetCursorPos(ImVec2(0.0f, ImGui::GetFrameHeight()));
  ImGui::BeginChild("Region_Sidebar", ImVec2(curSidebarW, mainContentH), true,
                    ImGuiWindowFlags_NoScrollbar);
  renderToolSidebar();
  ImGui::EndChild();

  // Horizontal Resizable Splitter (Sidebar <-> Viewport)
  ImGui::SetCursorPos(ImVec2(curSidebarW - 4.0f, ImGui::GetFrameHeight()));
  ImGui::Button("##SplitterLeft", ImVec2(8.0f, mainContentH));
  if (ImGui::IsItemActive() && !sidebarCollapsed_) {
    sidebarWidth_ += ImGui::GetIO().MouseDelta.x;
    sidebarWidth_ = std::clamp(sidebarWidth_, 180.0f, 450.0f);
  }

  // 3. Main Central Viewport Region
  ImGui::SetCursorPos(ImVec2(curSidebarW, ImGui::GetFrameHeight()));
  ImGui::BeginChild("Region_Viewport", ImVec2(viewportW, mainContentH), false);
  renderMainViewport(cpuSolver, gpuSolver, clothMesh, useGPUBackend);
  ImGui::EndChild();

  // Horizontal Resizable Splitter (Viewport <-> Inspector)
  ImGui::SetCursorPos(
      ImVec2(curSidebarW + viewportW - 4.0f, ImGui::GetFrameHeight()));
  ImGui::Button("##SplitterRight", ImVec2(8.0f, mainContentH));
  if (ImGui::IsItemActive() && !inspectorCollapsed_) {
    inspectorWidth_ -= ImGui::GetIO().MouseDelta.x;
    inspectorWidth_ = std::clamp(inspectorWidth_, 220.0f, 500.0f);
  }

  // 4. Right Context Inspector Region
  ImGui::SetCursorPos(ImVec2(curSidebarW + viewportW, ImGui::GetFrameHeight()));
  ImGui::BeginChild("Region_Inspector", ImVec2(curInspectorW, mainContentH),
                    true);
  renderContextInspector(cpuSolver, gpuSolver, clothMesh, useGPUBackend,
                         isSimulating);
  ImGui::EndChild();

  // Vertical Resizable Splitter (Content <-> Bottom Panel)
  ImGui::SetCursorPos(
      ImVec2(0.0f, ImGui::GetFrameHeight() + mainContentH - 4.0f));
  ImGui::Button("##SplitterBottom", ImVec2(totalW, 8.0f));
  if (ImGui::IsItemActive() && !bottomPanelCollapsed_) {
    bottomPanelHeight_ -= ImGui::GetIO().MouseDelta.y;
    bottomPanelHeight_ = std::clamp(bottomPanelHeight_, 120.0f, 450.0f);
  }

  // 5. Bottom Context Panel Region
  ImGui::SetCursorPos(ImVec2(0.0f, ImGui::GetFrameHeight() + mainContentH));
  ImGui::BeginChild("Region_BottomPanel", ImVec2(totalW, curBottomH), true);
  renderBottomPanel(cpuSolver, gpuSolver, useGPUBackend, isSimulating,
                    lastSimStepMs);
  ImGui::EndChild();

  // 6. Status Bar Region
  ImGui::SetCursorPos(ImVec2(0.0f, ImGui::GetFrameHeight() + totalH));
  ImGui::BeginChild("Region_StatusBar", ImVec2(totalW, 28.0f), false);
  renderStatusBar(isSimulating, useGPUBackend, gpuSolver);
  ImGui::EndChild();

  ImGui::End();

  // Command Palette Modal
  if (showCommandPalette_) {
    CommandRegistry::instance().renderCommandPalette(&showCommandPalette_);
  }

  // Developer Diagnostics Window (if toggled)
  if (showDeveloperDiagnostics_) {
    renderEngineeringDiagnostics(cpuSolver, gpuSolver, useGPUBackend,
                                 lastSimStepMs);
  }

  renderCharacterStudio(simulation);
  renderProjectModals();
}

void AppShell::handleViewportCameraInput() {
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  if (avail.x < 8.0f || avail.y < 8.0f)
    return;
  ImGui::InvisibleButton("##ViewportCamera", avail,
                         ImGuiButtonFlags_MouseButtonLeft |
                             ImGuiButtonFlags_MouseButtonRight |
                             ImGuiButtonFlags_MouseButtonMiddle);
  ImGuiIO &io = ImGui::GetIO();
  const ImVec2 size = sceneOverlaySize_;
  if (ImGui::IsItemActive()) {
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f))
      camera_.orbit(-io.MouseDelta.x * 0.4f, io.MouseDelta.y * 0.3f);
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f) ||
        ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f))
      camera_.pan(io.MouseDelta.x / std::max(size.y, 1.0f),
                  io.MouseDelta.y / std::max(size.y, 1.0f));
  }
  if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f)
    camera_.zoom(io.MouseWheel);
}

void AppShell::renderCharacterStudio(SimulationSession &session) {
  // First use: dock-like placement over the right inspector column so the 3D
  // viewport stays unobstructed.
  const ImGuiViewport *vp = ImGui::GetMainViewport();
  const ImGuiCond cond = (showOutfitTab_ || showAccessoriesTab_)
                             ? ImGuiCond_Always
                             : ImGuiCond_FirstUseEver;
  ImGui::SetNextWindowPos(
      ImVec2(vp->WorkPos.x + vp->WorkSize.x - inspectorWidth_ + 4.0f,
             vp->WorkPos.y + 60.0f),
      cond);
  ImGui::SetNextWindowSize(
      ImVec2(inspectorWidth_ - 8.0f,
             (showOutfitTab_ || showAccessoriesTab_) ? 700.0f : 560.0f),
      cond);
  if (showOutfitTab_ || showAccessoriesTab_)
    ImGui::SetNextWindowCollapsed(false, ImGuiCond_Always);
  else if (collapseStudioAtStart_)
    ImGui::SetNextWindowCollapsed(true, ImGuiCond_Always);
  ImGui::Begin("Character & Garment Studio");
  MotionController &motion = session.motion();
  const CharacterAsset &character = session.character();
  if (ImGui::BeginTabBar("StudioTabs")) {
    if (ImGui::BeginTabItem("Avatar")) {
      ImGui::Text("Avatar: %s", character.name.c_str());
      ImGui::Text("Render mesh: %zu vertices, %zu triangles",
                  character.renderMesh.vertices.size(),
                  character.renderMesh.indices.size() / 3);
      ImGui::Text("Collision proxy: %zu vertices, %zu triangles",
                  session.collider().vertexCount(),
                  session.collider().triangleCount());
      ImGui::Text(
          "Mesh: %s, %s", character.topology.closed() ? "closed" : "open",
          character.topology.consistentlyOriented() ? "consistently oriented"
                                                    : "inconsistent winding");
      const auto source = character.rig.source;
      ImGui::TextWrapped("Skeleton: SMPL-24, joints from %s",
                         source == CharacterRig::Source::AuthoredSkin
                             ? "SMPL joint regressor"
                         : source == CharacterRig::Source::SegmentedAsset
                             ? "authored body-part boundaries"
                             : "proportional fallback");
      ImGui::TextWrapped("Skin weights: %s",
                         source == CharacterRig::Source::AuthoredSkin
                             ? "authored SMPL LBS weights (top 4 influences)"
                         : source == CharacterRig::Source::SegmentedAsset
                             ? "segment-rigid + boundary falloff (derived)"
                             : "nearest-joint fallback");
      ImGui::Separator();
      ImGui::Checkbox("Show avatar", &viewOptions_.showAvatar);
      ImGui::Checkbox("Skin shading", &viewOptions_.skinShading);
      if (session.motion().poseCorrectivesAvailable()) {
        bool correctives = session.poseCorrectives();
        if (ImGui::Checkbox("SMPL pose correctives (posedirs)", &correctives))
          session.setPoseCorrectives(correctives);
      } else {
        ImGui::TextDisabled(
            "SMPL pose correctives: not available for this asset");
      }
      ImGui::ColorEdit3("Skin tone", &viewOptions_.skinColor.x);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Animation")) {
      int selected = motion.clipIndex();
      if (ImGui::BeginCombo(
              "Clip", motion.clipName(static_cast<size_t>(selected)).c_str())) {
        for (size_t i = 0; i < motion.clipCount(); ++i)
          if (ImGui::Selectable(motion.clipName(i).c_str(),
                                static_cast<int>(i) == selected))
            motion.setClipIndex(static_cast<int>(i));
        ImGui::EndCombo();
      }
      const bool fitting = session.fitting();
      if (fitting)
        ImGui::TextColored(
            ImVec4(1.0f, 0.8f, 0.3f, 1.0f),
            "Animation is paused while the garment is being fitted.");
      if (ImGui::Button(motion.playing() ? "Pause" : "Play", ImVec2(80, 0)) &&
          !fitting)
        motion.setPlaying(!motion.playing());
      ImGui::SameLine();
      if (ImGui::Button("Stop", ImVec2(80, 0)))
        motion.stop();
      ImGui::SameLine();
      if (ImGui::Button("Rest pose", ImVec2(90, 0)))
        motion.resetToRestPose();
      bool loop = motion.looping();
      if (ImGui::Checkbox("Loop", &loop))
        motion.setLooping(loop);
      float speed = motion.playbackSpeed();
      if (ImGui::SliderFloat("Speed", &speed, 0.0f, 2.0f, "%.2fx"))
        motion.setPlaybackSpeed(speed);
      float fade = motion.crossfadeSeconds();
      if (ImGui::SliderFloat("Crossfade", &fade, 0.0f, 1.0f, "%.2f s"))
        motion.setCrossfadeSeconds(fade);
      float t = motion.timeSeconds();
      if (ImGui::SliderFloat("Time", &t, 0.0f,
                             std::max(motion.clipDuration(), 0.01f), "%.2f s"))
        motion.seek(t);
      ImGui::Text("%s", motion.inRestPose() ? "Showing bind (T-)pose"
                                            : "Playing clip pose");
      ImGui::Separator();
      ImGui::TextDisabled("Import BVH motion (retargeted to SMPL-24)");
      ImGui::InputText("BVH path", bvhPath_, sizeof(bvhPath_));
      ImGui::InputFloat("Unit scale (file->m)", &bvhScale_, 0.0f, 0.0f, "%.4f");
      if (ImGui::Button("Import BVH", ImVec2(-1, 0))) {
        const int index = session.importBvh(bvhPath_, bvhScale_, bvhMessage_);
        if (index >= 0)
          motion.setClipIndex(index);
      }
      if (!bvhMessage_.empty())
        ImGui::TextWrapped("%s", bvhMessage_.c_str());
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Garment")) {
      const GarmentKind kinds[] = {
          GarmentKind::SetInSleeveTee, GarmentKind::FittedTee,
          GarmentKind::Blouse,         GarmentKind::SareeBlouse,
          GarmentKind::SareeOutfit,    GarmentKind::Jeans,
          GarmentKind::DenimShorts,    GarmentKind::BoxerShorts,
          GarmentKind::Briefs,         GarmentKind::BoxerBriefs,
          GarmentKind::RevisedSkirt,   GarmentKind::Skirt,
          GarmentKind::SchoolUniform,  GarmentKind::LegacyShell};
      for (GarmentKind k : kinds) {
        if (ImGui::RadioButton(garmentKindName(k),
                               session.garmentKind() == k)) {
          // Phase 14: refused while the open document has unsaved changes
          // (the "Unsaved changes" question opens instead).
          if (session.selectGarment(k, true))
            applyFabricLook(session);
          else
            projectMessage_ = session.status();
        }
      }
      bool hull = session.overlapCulling();
      if (ImGui::Checkbox("Overlap-aware body collision (outer hull)", &hull))
        session.setOverlapCulling(hull);
      ImGui::SameLine();
      ImGui::TextDisabled("(%zu buried triangles culled)",
                          session.culledBodyTriangles());
      ImGui::Separator();
      if (session.fitting()) {
        ImGui::ProgressBar(session.fitProgress(), ImVec2(-1, 0), "Fitting...");
      } else {
        if (ImGui::Button("Re-fit garment (fitting pose)", ImVec2(-1, 0)))
          session.resetGarment();
        bool &simulating = session.isSimulating();
        if (ImGui::Button(simulating ? "Pause cloth simulation"
                                     : "Simulate cloth with motion",
                          ImVec2(-1, 0)))
          simulating = !simulating;
        int quality = session.accurateCloth() ? 1 : 0;
        const char *qualities[] = {"Interactive (4 substeps)",
                                   "Accurate (8 substeps, ~2x cost)"};
        if (ImGui::Combo("Cloth quality", &quality, qualities,
                         IM_ARRAYSIZE(qualities)))
          session.setAccurateCloth(quality == 1);
      }
      ImGui::TextWrapped("%s", session.status().c_str());
      if (session.isSchoolUniform() &&
          ImGui::CollapsingHeader("Sri Lankan-style school uniform",
                                  ImGuiTreeNodeFlags_DefaultOpen)) {
        // A configurable Sri Lankan-style design (not an official uniform of
        // any school); colours vary by school.
        SchoolUniformConfig &u = session.uniformConfig();
        SchoolUniformRenderStyle &us = session.uniformStyle();
        ImGui::TextDisabled("Garment (applies on Re-build)");
        ImGui::SliderFloat("Sleeve length (underarm, m)", &u.sleeveLength,
                           0.04f, 0.25f, "%.3f");
        ImGui::SliderFloat("Skirt length (0: below the knee, m)",
                           &u.skirtLength, 0.0f, 0.75f, "%.3f");
        ImGui::SliderFloat("Skirt fullness (waist gathering ratio)", &u.gather,
                           1.0f, 3.0f, "%.2f");
        ImGui::SliderFloat("Chest ease", &u.chestEase, 0.04f, 0.20f, "%.2f");
        ImGui::SliderFloat("Waist ease", &u.waistEase, 0.04f, 0.20f, "%.2f");
        ImGui::SliderFloat("Collar height (m)", &u.collarHeight, 0.02f, 0.05f,
                           "%.3f");
        ImGui::SliderFloat("Front neck depth (m)", &u.frontNeckDepth, 0.05f,
                           0.12f, "%.3f");
        ImGui::SliderInt("Buttons", &u.buttons, 3, 8);
        ImGui::Checkbox("Closed placket (off: sewn at the buttons only)",
                        &u.closedPlacket);
        {
          int mode = static_cast<int>(u.collision);
          const char *names[] = {"Legacy hull",
                                 "Arm-side rule (old workaround)",
                                 "Exterior hull (default)"};
          if (ImGui::Combo("Body collision", &mode, names, 3))
            u.collision =
                static_cast<clo3d::SchoolUniformConfig::Collision>(mode);
          if (u.collision == clo3d::SchoolUniformConfig::Collision::Exterior) {
            ImGui::Checkbox("Tie / head triangle contacts", &u.tieHeadContacts);
            ImGui::Checkbox(
                "Hand / skirt triangle contacts (slow, experimental)",
                &u.handContacts);
          }
        }
        ImGui::Checkbox("School tie", &u.tie);
        if (u.tie) {
          ImGui::SliderFloat("Tie length (m)", &u.tieLength, 0.30f, 0.50f,
                             "%.3f");
          ImGui::SliderFloat("Tie width (m)", &u.tieWidth, 0.05f, 0.10f,
                             "%.3f");
          ImGui::SliderFloat("Knot width (m)", &u.tieKnotWidth, 0.025f, 0.050f,
                             "%.3f");
          ImGui::SliderFloat("Knot length (m)", &u.tieKnotLength, 0.030f,
                             0.060f, "%.3f");
          ImGui::SliderFloat("Tie angle (deg, placed)", &u.tieAngleDeg, -30.0f,
                             30.0f, "%.0f");
          if (ImGui::BeginCombo("Tie fabric",
                                FabricPresets::get(u.tieFabric).name)) {
            for (size_t i = 0; i < kFabricPresetCount; ++i) {
              const FabricPresetId id = static_cast<FabricPresetId>(i);
              if (ImGui::Selectable(FabricPresets::get(id).name,
                                    id == u.tieFabric))
                u.tieFabric = id;
            }
            ImGui::EndCombo();
          }
        }
        if (ImGui::Button("Re-build uniform", ImVec2(-1, 0)) &&
            !session.fitting()) {
          session.selectGarment(GarmentKind::SchoolUniform, true);
          applyFabricLook(session);
        }
        ImGui::TextDisabled("Appearance (live, render only)");
        ImGui::ColorEdit3("Frock white shade", &us.frockColor.x);
        ImGui::SliderFloat("Frock roughness", &us.frockRoughness, 0.5f, 1.0f,
                           "%.2f");
        ImGui::SliderFloat("Weave scale (mm)", &us.weaveScaleMm, 0.2f, 2.0f,
                           "%.2f");
        ImGui::Checkbox("Fold shading (white fabric)",
                        &viewOptions_.foldShading);
        ImGui::ColorEdit3("Tie colour", &us.tieColor.x);
        const char *pats[] = {"Plain", "Diagonal stripes", "Small check"};
        ImGui::Combo("Tie pattern", &us.tiePattern, pats, 3);
        if (us.tiePattern > 0) {
          ImGui::ColorEdit3("Stripe colour", &us.tieStripeColor.x);
          ImGui::SliderFloat("Stripe width (m)", &us.tieStripeWidth, 0.002f,
                             0.02f, "%.3f");
          ImGui::SliderFloat("Stripe period (m)", &us.tieStripePeriod, 0.01f,
                             0.06f, "%.3f");
        }
        ImGui::SliderFloat("Tie roughness", &us.tieRoughness, 0.2f, 1.0f,
                           "%.2f");
        if (session.uniformBuildMs() > 0.0)
          ImGui::Text("Pattern + mesh build %.0f ms", session.uniformBuildMs());
      }
      const SewnGarment &sewn = session.sewnGarment();
      if (session.garmentKind() != GarmentKind::LegacyShell) {
        const Garment &p = session.pattern();
        if (ImGui::TreeNode("Pattern")) {
          for (const auto &panel : p.panels)
            ImGui::BulletText("%s: %zu edges", panel.name.c_str(),
                              panel.semanticEdges.size());
          ImGui::Text("Seams: %zu, sewing pairs: %zu", sewn.seamsBuilt,
                      sewn.sewing.size());
          ImGui::Text("Cloth mesh: %zu particles, %zu triangles",
                      sewn.flatMesh.vertices.size(),
                      sewn.flatMesh.indices.size() / 3);
          ImGui::TreePop();
        }
      }
      if (session.hasFitReport()) {
        const FitReport &r = session.fitReport();
        if (ImGui::TreeNodeEx("Fit report", ImGuiTreeNodeFlags_DefaultOpen)) {
          ImGui::Text("Steps %d (%s), %.1f s", r.steps,
                      r.converged ? "converged" : "step limit",
                      r.milliseconds / 1000.0);
          ImGui::Text("Seam gap max %.2f mm, mean %.2f mm",
                      r.maxSeamGap * 1000.0f, r.meanSeamGap * 1000.0f);
          ImGui::Text("Stretch p95 %.1f%%, max %.1f%%", r.strain.p95 * 100.0f,
                      r.strain.max * 100.0f);
          ImGui::Text("Inside body: %zu / %zu (max %.1f mm)",
                      r.penetration.penetrating, r.penetration.particles,
                      r.penetration.maxDepth * 1000.0f);
          ImGui::Text("Surface attachments: %zu", r.attachments);
          if (session.hasPreviousFitReport()) {
            const FitReport &prev = session.previousFitReport();
            ImGui::Separator();
            ImGui::TextDisabled("Delta vs previous fit:");
            ImGui::Text(
                "  Seam gap: %+.2f mm | Stretch p95: %+.2f%% | Inside: %+lld",
                (r.maxSeamGap - prev.maxSeamGap) * 1000.0f,
                (r.strain.p95 - prev.strain.p95) * 100.0f,
                static_cast<long long>(r.penetration.penetrating) -
                    static_cast<long long>(prev.penetration.penetrating));
          }
          ImGui::TreePop();
        }
      }
      if (session.hasActiveDocument() &&
          ImGui::CollapsingHeader("Persistent Garment Project & Parameters",
                                  ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto &doc = session.garmentDocument();
        ImGui::Text("Project: %s%s", doc.name.c_str(),
                    session.documentDirty() ? " *" : "");
        ImGui::TextDisabled("ID: %s | Rev %llu", doc.documentId.c_str(),
                            (unsigned long long)doc.revision);
        ImGui::TextDisabled("Fingerprint: %s |Kind: %s",
                            doc.construction.fingerprintHex.c_str(),
                            doc.garmentKind.c_str());
        if (!session.documentPath().empty())
          ImGui::TextWrapped("File: %s", session.documentPath().c_str());
        else
          ImGui::TextDisabled("File: (unsaved project)");
        ImGui::InputText("Project path", projectPath_, sizeof(projectPath_));
        if (ImGui::Button("New..."))
          showNewProjectModal_ = true;
        ImGui::SameLine();
        if (ImGui::Button("Open")) {
          if (session.openProjectDocument(projectPath_, projectMessage_, true))
            applyFabricLook(session);
        }
        ImGui::SameLine();
        if (ImGui::Button("Save"))
          session.saveProjectDocument(projectPath_, projectMessage_);
        ImGui::SameLine();
        if (!session.canUndoDocument())
          ImGui::BeginDisabled();
        if (ImGui::Button("Undo")) {
          if (session.undoDocument(projectMessage_))
            applyFabricLook(session);
        }
        if (!session.canUndoDocument())
          ImGui::EndDisabled();
        ImGui::SameLine();
        if (!session.canRedoDocument())
          ImGui::BeginDisabled();
        if (ImGui::Button("Redo")) {
          if (session.redoDocument(projectMessage_))
            applyFabricLook(session);
        }
        if (!session.canRedoDocument())
          ImGui::EndDisabled();
        if (!projectMessage_.empty())
          ImGui::TextWrapped("%s", projectMessage_.c_str());

        if (!session.fitting() &&
            ImGui::TreeNode("Parametric Design Controls")) {
          const auto specs = clo3d::doc::listParameters(doc);
          for (const auto &sp : specs) {
            if (sp.readOnly) {
              ImGui::TextDisabled("%s: %.4f %s (locked)", sp.label.c_str(),
                                  sp.currentValue.get<double>(),
                                  sp.unit.c_str());
              continue;
            }
            if (sp.kind == "float") {
              float val = sp.currentValue.get<float>();
              ImGui::SliderFloat(sp.label.c_str(), &val,
                                 static_cast<float>(sp.minVal),
                                 static_cast<float>(sp.maxVal), "%.3f");
              if (ImGui::IsItemDeactivatedAfterEdit()) {
                session.applyDocumentParameter(sp.name, val, projectMessage_);
              }
            } else if (sp.kind == "int") {
              int val = sp.currentValue.get<int>();
              ImGui::SliderInt(sp.label.c_str(), &val,
                               static_cast<int>(sp.minVal),
                               static_cast<int>(sp.maxVal));
              if (ImGui::IsItemDeactivatedAfterEdit()) {
                session.applyDocumentParameter(sp.name, val, projectMessage_);
              }
            } else if (sp.kind == "bool") {
              bool val = sp.currentValue.get<bool>();
              if (ImGui::Checkbox(sp.label.c_str(), &val)) {
                session.applyDocumentParameter(sp.name, val, projectMessage_);
              }
            }
          }
          ImGui::TextDisabled("Geometry authority: parametric C++ generator + "
                              "SewnGarmentBuilder. 2D PatternEditor curves "
                              "remain disconnected until M5.");
          ImGui::TreePop();
        }

        if (ImGui::TreeNode("Revisions & Diff vs Saved Baseline")) {
          const auto diffs = session.documentDiffFromBaseline();
          if (diffs.empty())
            ImGui::TextDisabled(
                "No parameter changes relative to saved/initial baseline.");
          else {
            for (const auto &d : diffs) {
              ImGui::BulletText("%s: %s -> %s", d.param.c_str(),
                                d.before.dump().c_str(),
                                d.after.dump().c_str());
            }
          }
          ImGui::Separator();
          const size_t n = doc.revisionHistory.size();
          const size_t start = n > 6 ? n - 6 : 0;
          for (size_t idx = n; idx > start; --idx) {
            const auto &r = doc.revisionHistory[idx - 1];
            ImGui::TextWrapped("rev %llu (%s/%s): %s [%s]",
                               (unsigned long long)r.revision, r.actor.c_str(),
                               r.source.c_str(), r.summary.c_str(),
                               r.fingerprintHex.c_str());
          }
          ImGui::TreePop();
        }
      }
      const ClothFrameMetrics &m = session.lastMeasuredFrame();
      if (session.isSimulating() &&
          ImGui::TreeNode("Live diagnostics (sampled every 15 frames)")) {
        ImGui::Text("Garment: %s", garmentKindName(session.garmentKind()));
        if (session.garmentKind() != GarmentKind::LegacyShell)
          ImGui::Text("Fabric: %s (%.2f kg/m^2)", session.fabric().name,
                      session.clothSettings().density);
        ImGui::Text("Status: %s",
                    !m.finite ? "NON-FINITE STATE" : "simulating");
        ImGui::Text("Quality: %s | cloth step %.1f ms",
                    session.accurateCloth() ? "Accurate (8 substeps)"
                                            : "Interactive (4 substeps)",
                    session.lastStepMs());
        ImGui::Text("Inside body: %zu / %zu (max %.1f mm)",
                    m.penetration.penetrating, m.penetration.particles,
                    m.penetration.maxDepth * 1000.0f);
        ImGui::Text("Max seam gap %.2f mm | corrections/frame %zu",
                    m.maxSeamGap * 1000.0f, m.projection.corrected);
        ImGui::Text("Stretch p95 %.1f%%, max %.1f%%", m.strain.p95 * 100.0f,
                    m.strain.max * 100.0f);
        ImGui::TreePop();
      }
      ImGui::Checkbox("Show garment", &viewOptions_.showGarment);
      if (session.garmentKind() != GarmentKind::LegacyShell &&
          ImGui::TreeNodeEx("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
        int preset = static_cast<int>(session.fabricPreset());
        const auto &presets = FabricPresets::all();
        const char *names[kFabricPresetCount];
        for (size_t i = 0; i < kFabricPresetCount; ++i)
          names[i] = presets[i].name;
        if (!session.fitting() &&
            ImGui::Combo("Fabric preset", &preset, names,
                         static_cast<int>(kFabricPresetCount))) {
          session.setFabricPreset(static_cast<FabricPresetId>(
              preset)); // new simulation parameters: re-fit
          applyFabricLook(session);
        }
        ImGui::TextDisabled(
            "Provenance: %s (simulated preset, NOT calibrated)",
            session.hasActiveDocument()
                ? clo3d::doc::provenanceToString(
                      session.garmentDocument().material.provenanceStatus)
                : "ESTIMATED");
        if (ImGui::ColorEdit3("Fabric colour", &viewOptions_.garmentColor.x) ||
            ImGui::SliderFloat("Roughness", &viewOptions_.garmentRoughness,
                               0.2f, 1.0f, "%.2f") ||
            ImGui::Checkbox(
                "Show render-only details (stitching, pockets, buttons)",
                &viewOptions_.showDetails)) {
          session.syncDocumentAppearance(true, viewOptions_.garmentColor,
                                         viewOptions_.garmentRoughness,
                                         viewOptions_.showDetails);
        }
        ImGui::TreePop();
      } else if (session.garmentKind() == GarmentKind::LegacyShell) {
        ImGui::ColorEdit3("Fabric colour", &viewOptions_.garmentColor.x);
      }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Outfit", nullptr,
                            showOutfitTab_ ? ImGuiTabItemFlags_SetSelected
                                           : 0)) {
      renderOutfitTab(session);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Outfit Builder")) {
      // Multi-garment outfit documents (schema v4): library garments, layers,
      // placement, fabrics / textures; same design commands as the agent.
      outfitWorkspace_.render(session, projectMessage_);
      ImGui::EndTabItem();
    }
    if (footwear_ &&
        ImGui::BeginTabItem("Footwear", nullptr,
                            showFootwearTab_ ? ImGuiTabItemFlags_SetSelected
                                             : 0)) {
      footwearPanel_.render(*footwear_, session.motion(), session.bodyMesh(),
                            camera_, viewOptions_);
      ImGui::EndTabItem();
    }
    if (accessories_ &&
        ImGui::BeginTabItem("Accessories", nullptr,
                            showAccessoriesTab_ ? ImGuiTabItemFlags_SetSelected
                                                : 0)) {
      accessoriesPanel_.render(*accessories_, session.motion(),
                               session.bodyMesh(), camera_, viewOptions_);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Rendering")) {
      const char *lights[] = {"Studio key + fill", "Soft overcast",
                              "Back-lit rim"};
      ImGui::Combo("Lighting", &viewOptions_.lightingPreset, lights,
                   IM_ARRAYSIZE(lights));
      ImGui::SliderFloat("Exposure", &viewOptions_.exposure, 0.3f, 2.5f,
                         "%.2f");
      ImGui::Checkbox("Wireframe overlay", &viewOptions_.wireframe);
      ImGui::Checkbox("Normal visualisation", &viewOptions_.normalView);
      ImGui::Checkbox("Floor", &viewOptions_.showFloor);
      ImGui::Separator();
      ImGui::TextDisabled("Camera: LMB orbit, RMB/MMB pan, wheel zoom");
      if (ImGui::Button("Reset"))
        camera_.reset();
      ImGui::SameLine();
      if (ImGui::Button("Front"))
        camera_.applyPreset(Camera::Preset::Front);
      ImGui::SameLine();
      if (ImGui::Button("Back"))
        camera_.applyPreset(Camera::Preset::Back);
      ImGui::SameLine();
      if (ImGui::Button("Left"))
        camera_.applyPreset(Camera::Preset::Left);
      ImGui::SameLine();
      if (ImGui::Button("Right"))
        camera_.applyPreset(Camera::Preset::Right);
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  ImGui::End();
}

void AppShell::renderTopAppBar(GLFWwindow *window) {
  if (ImGui::BeginMenuBar()) {
    if (ImGui::BeginMenu("File")) {
      if (ImGui::MenuItem("New Project...", "Ctrl+N")) {
        showNewProjectModal_ = true;
      }
      if (ImGui::MenuItem("Open Project...", "Ctrl+O")) {
        showOpenProjectModal_ = true;
      }
      if (ImGui::MenuItem("Save Project", "Ctrl+S", false,
                          session_ && session_->hasActiveDocument())) {
        if (session_ && !session_->documentPath().empty()) {
          session_->saveProjectDocument(session_->documentPath(),
                                        projectMessage_);
        } else {
          showSaveAsModal_ = true;
        }
      }
      if (ImGui::MenuItem("Save Project As...", nullptr, false,
                          session_ && session_->hasActiveDocument())) {
        showSaveAsModal_ = true;
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Export CAD (DXF/SVG)...")) {
      }
      if (ImGui::MenuItem("Export Tech Pack (PDF)...")) {
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Exit", "Alt+F4")) {
        glfwSetWindowShouldClose(window, true);
      }
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
      if (ImGui::MenuItem("Undo", "Ctrl+Z")) {
        CommandRegistry::instance().execute("edit_undo");
      }
      if (ImGui::MenuItem("Redo", "Ctrl+Y")) {
        CommandRegistry::instance().execute("edit_redo");
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Select All", "Ctrl+A")) {
      }
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Workspace")) {
      if (ImGui::MenuItem("3D Design Studio", nullptr,
                          activeWorkspace_ == WorkspaceType::DESIGN))
        activeWorkspace_ = WorkspaceType::DESIGN;
      if (ImGui::MenuItem("2D Pattern CAD", nullptr,
                          activeWorkspace_ == WorkspaceType::PATTERN))
        activeWorkspace_ = WorkspaceType::PATTERN;
      if (ImGui::MenuItem("Cloth Physics", nullptr,
                          activeWorkspace_ == WorkspaceType::SIMULATION))
        activeWorkspace_ = WorkspaceType::SIMULATION;
      if (ImGui::MenuItem("Avatar Studio", nullptr,
                          activeWorkspace_ == WorkspaceType::AVATAR))
        activeWorkspace_ = WorkspaceType::AVATAR;
      if (ImGui::MenuItem("Materials & Swatches", nullptr,
                          activeWorkspace_ == WorkspaceType::MATERIAL))
        activeWorkspace_ = WorkspaceType::MATERIAL;
      if (ImGui::MenuItem("PBR Rendering", nullptr,
                          activeWorkspace_ == WorkspaceType::RENDER))
        activeWorkspace_ = WorkspaceType::RENDER;
      if (ImGui::MenuItem("Production & BOM", nullptr,
                          activeWorkspace_ == WorkspaceType::PRODUCTION))
        activeWorkspace_ = WorkspaceType::PRODUCTION;
      if (ImGui::MenuItem("AI Fashion Copilot", nullptr,
                          activeWorkspace_ == WorkspaceType::AI_COPILOT))
        activeWorkspace_ = WorkspaceType::AI_COPILOT;
      if (ImGui::MenuItem("Fit & Try-on Review", nullptr,
                          activeWorkspace_ == WorkspaceType::REVIEW))
        activeWorkspace_ = WorkspaceType::REVIEW;
      if (ImGui::MenuItem("Engineering Diagnostics", nullptr,
                          activeWorkspace_ == WorkspaceType::ENGINEERING))
        activeWorkspace_ = WorkspaceType::ENGINEERING;
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Tools")) {
      if (ImGui::MenuItem("Command Palette", "Ctrl+K")) {
        showCommandPalette_ = true;
      }
      if (ImGui::MenuItem("Developer Diagnostics HUD", nullptr,
                          &showDeveloperDiagnostics_)) {
      }
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
      if (ImGui::MenuItem("Documentation")) {
      }
      if (ImGui::MenuItem("Keyboard Shortcuts")) {
      }
      if (ImGui::MenuItem("About CLO3D Platform")) {
      }
      ImGui::EndMenu();
    }

    // Workspace Quick Switcher Tabs in Menu Bar
    ImGui::SameLine(ImGui::GetWindowWidth() - 760.0f);
    const char *wsNames[] = {
        "Design", "Pattern",    "Simulation", "Avatar", "Material",
        "Render", "Production", "AI Copilot", "Review", "Engineering"};
    for (int i = 0; i <= (int)WorkspaceType::ENGINEERING; ++i) {
      WorkspaceType ws = (WorkspaceType)i;
      bool selected = (activeWorkspace_ == ws);
      if (selected)
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImVec4(0.23f, 0.51f, 0.96f, 1.0f));
      if (ImGui::Button(wsNames[i])) {
        activeWorkspace_ = ws;
      }
      if (selected)
        ImGui::PopStyleColor();
      ImGui::SameLine();
    }

    ImGui::EndMenuBar();
  }
}

void AppShell::renderToolSidebar() {
  if (sidebarCollapsed_) {
    if (ImGui::Button(">>", ImVec2(32, 32)))
      sidebarCollapsed_ = false;
    return;
  }

  ImGui::TextDisabled("TOOLS");
  ImGui::SameLine(ImGui::GetWindowWidth() - 36.0f);
  if (ImGui::Button("<<", ImVec2(24, 20)))
    sidebarCollapsed_ = true;
  ImGui::Separator();

  if (activeWorkspace_ == WorkspaceType::PATTERN) {
    ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "CAD Drafting Tools:");
    ImGui::RadioButton("Select / Move (S)", &patternEditor_.currentToolMode, 0);
    ImGui::RadioButton("+ Add Panel (P)", &patternEditor_.currentToolMode, 1);
    ImGui::RadioButton("+ Add Dart (D)", &patternEditor_.currentToolMode, 2);
    ImGui::RadioButton("+ Add Pleat (L)", &patternEditor_.currentToolMode, 3);
    ImGui::RadioButton("+ Add Notch (N)", &patternEditor_.currentToolMode, 4);
    ImGui::Separator();
    ImGui::Checkbox("Show Grid", &patternEditor_.showGrid);
    ImGui::Checkbox("Seam Allowance", &patternEditor_.showSeamAllowance);
  } else if (activeWorkspace_ == WorkspaceType::SIMULATION) {
    ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Cloth Physics Tools:");
    if (ImGui::Button("Pin Selected Vertices", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Unpin All Vertices", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Apply Gravity Pull", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Reset Initial Pose", ImVec2(-1, 28))) {
    }
  } else if (activeWorkspace_ == WorkspaceType::AI_COPILOT) {
    ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "AI Vision Tools:");
    if (ImGui::Button("Load Reference Image", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Run Segmentation", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Extract Keypoints", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Reconstruct Pattern", ImVec2(-1, 28))) {
    }
  } else {
    ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "3D Scene Tools:");
    if (ImGui::Button("Select Object", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Move / Translate", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Rotate Camera", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Scale Garment", ImVec2(-1, 28))) {
    }
    if (ImGui::Button("Measure Distance", ImVec2(-1, 28))) {
    }
  }

  ImGui::Separator();
  ImGui::TextDisabled("VIEWPORT MODE");
  if (ImGui::RadioButton("Split 2D/3D", viewportState_.mode ==
                                            ViewportState::Mode::SPLIT_2D_3D))
    viewportState_.mode = ViewportState::Mode::SPLIT_2D_3D;
  if (ImGui::RadioButton("3D OpenGL View",
                         viewportState_.mode == ViewportState::Mode::VIEW_3D))
    viewportState_.mode = ViewportState::Mode::VIEW_3D;
  if (ImGui::RadioButton("2D Pattern View",
                         viewportState_.mode == ViewportState::Mode::VIEW_2D))
    viewportState_.mode = ViewportState::Mode::VIEW_2D;
}

void AppShell::renderMainViewport(XPBDClothSolver &cpuSolver,
                                  GPUXPBDClothSolver &gpuSolver,
                                  GarmentMesh &clothMesh, bool useGPUBackend) {
  ImVec2 vSize = ImGui::GetContentRegionAvail();
  sceneOverlayValid_ = false;

  if (activeWorkspace_ == WorkspaceType::AI_COPILOT) {
    renderAICopilot();
    return;
  }

  // Viewport Top Context Bar
  ImGui::BeginChild("ViewportHeader", ImVec2(vSize.x, 32.0f), false);
  ImGui::Text("Active Viewport: %s",
              viewportState_.mode == ViewportState::Mode::SPLIT_2D_3D
                  ? "Split 2D Pattern / 3D Garment Studio"
                  : (viewportState_.mode == ViewportState::Mode::VIEW_3D
                         ? "3D PBR OpenGL View"
                         : "2D Vector CAD Canvas"));
  ImGui::SameLine(ImGui::GetWindowWidth() - 240.0f);
  if (ImGui::Button(viewportState_.isFullscreen
                        ? "Exit Fullscreen (Esc)"
                        : "Focus Viewport (Ctrl+F11)")) {
    CommandRegistry::instance().execute("view_fullscreen");
  }
  ImGui::EndChild();

  float drawH = vSize.y - 36.0f;

  if (viewportState_.mode == ViewportState::Mode::VIEW_2D) {
    // Editable pattern documents use the command-driven pattern workspace; other documents keep the CAD view.
    if (session_ && (session_->isCustomPattern() || activeWorkspace_ == WorkspaceType::PATTERN)) {
      ImGui::BeginChild("PatternWorkspace2D", ImVec2(vSize.x, drawH), false);
      patternWorkspace_.render(*session_, projectMessage_);
      ImGui::EndChild();
      if (patternWorkspace_.sceneApplyRequested) { patternWorkspace_.sceneApplyRequested = false; applySceneSettings(*session_, true); }
    } else
      patternEditor_.render(appState_->activeGarment);
  } else if (viewportState_.mode == ViewportState::Mode::VIEW_3D) {
    ImGui::BeginChild("OpenGL3DCanvas", ImVec2(vSize.x, drawH), true);
    sceneOverlayOrigin_ = ImGui::GetWindowPos();
    sceneOverlaySize_ = ImGui::GetWindowSize();
    sceneOverlayValid_ = true;
    ImGui::Text("Scene Revision: %llu | Active Garment: %s",
                appState_->sceneRevision,
                appState_->activeGarment.name.empty()
                    ? "T-Shirt Standard"
                    : appState_->activeGarment.name.c_str());

    {
      RenderFrame rFrame;
      rFrame.viewportWidth = (uint32_t)vSize.x;
      rFrame.viewportHeight = (uint32_t)drawH;
    }
    handleViewportCameraInput();
    ImGui::EndChild();
  } else { // SPLIT_2D_3D
    float halfW = (vSize.x - 8.0f) * 0.5f;

    // Left 2D Pattern Canvas
    ImGui::BeginChild("Split2D", ImVec2(halfW, drawH), true);
    if (session_ && (session_->isCustomPattern() || activeWorkspace_ == WorkspaceType::PATTERN))
      patternWorkspace_.render(*session_, projectMessage_);
    else
      patternEditor_.render(appState_->activeGarment);
    ImGui::EndChild();

    ImGui::SameLine();

    // Right 3D Viewport
    ImGui::BeginChild("Split3D", ImVec2(halfW, drawH), true);
    sceneOverlayOrigin_ = ImGui::GetWindowPos();
    sceneOverlaySize_ = ImGui::GetWindowSize();
    sceneOverlayValid_ = true;
    ImGui::Text("3D Garment Viewport");
    {
      RenderFrame rFrame;
      rFrame.viewportWidth = (uint32_t)halfW;
      rFrame.viewportHeight = (uint32_t)drawH;
    }
    handleViewportCameraInput();
    ImGui::EndChild();
  }
}

SceneOverlayBounds AppShell::sceneOverlayBounds() const {
  return SceneOverlayBounds{
      sceneOverlayValid_,  sceneOverlayOrigin_.x, sceneOverlayOrigin_.y,
      sceneOverlaySize_.x, sceneOverlaySize_.y,   &camera_,
      &viewOptions_,
  };
}

void AppShell::submitAgentRequest(const std::string &prompt, bool approved) {
  nlohmann::json snap = {{"scene_revision", agentRevision_},
                         {"garment", session_ ? std::string(garmentKindName(
                                                    session_->garmentKind()))
                                              : std::string("active")}};
  if (session_ && session_->hasActiveDocument()) {
    const auto &d = session_->garmentDocument();
    snap["document_id"] = d.documentId;
    snap["garment_kind"] = d.garmentKind;
    snap["document_revision"] = d.revision;
    snap["construction_fingerprint"] = d.construction.fingerprintHex;
    if (!session_->documentPath().empty())
      snap["document_path"] = session_->documentPath();
  }
  nlohmann::json request = {{"prompt", prompt},
                            {"session_id", "desktop_atelier"},
                            {"user_id", "user_admin"},
                            {"workspace_id", "ws_default"},
                            {"expected_revision", agentRevision_},
                            {"approved", approved},
                            {"scene_snapshot", snap}};
  lastSubmittedPrompt_ = prompt;
  if (approved)
    pendingApprovalPrompt_.clear();
  agentStatus_ =
      approved ? "Applying approved plan…" : "Planning and executing…";
  agentRequestActive_ = true;
  agentRequest_ = BackendClient::instance().agentRequestAsync(request);
  chatLog_.push_back(std::string(approved ? "You [APPROVED]: " : "You: ") +
                     prompt);
}

void AppShell::renderAICopilot() {
  ImVec2 available = ImGui::GetContentRegionAvail();
  ImGui::BeginChild("AICopilotWorkspace", available, false);

  if (agentRequestActive_ && agentRequest_.valid()) {
    if (agentRequest_.wait_for(std::chrono::seconds(0)) ==
        std::future_status::ready) {
      BackendCallResult response = agentRequest_.get();
      agentRequestActive_ = false;
      if (response.ok) {
        agentRevision_ =
            response.result.value("current_revision", agentRevision_);
        agentRequestId_ =
            response.result.value("request_id", response.requestId);
        agentStatus_ = "Completed · revision " + std::to_string(agentRevision_);
        chatLog_.push_back(
            "Agent: " +
            response.result.value("final_response", "Request completed."));
        toolTrace_.clear();
        bool needsApproval = false;
        if (response.result.contains("plan") &&
            response.result["plan"].is_array()) {
          for (const auto &step : response.result["plan"]) {
            toolTrace_.push_back("Plan · " +
                                 step.value("tool", "unknown tool"));
          }
        }
        if (response.result.contains("tool_results") &&
            response.result["tool_results"].is_array()) {
          for (const auto &result : response.result["tool_results"]) {
            const bool job = result.value("dispatched_to_job", false) &&
                             result.contains("job_id") &&
                             result["job_id"].is_string();
            const std::string ec = result.value("error_code", std::string());
            if (ec == "APPROVAL_REQUIRED")
              needsApproval = true;
            if (result.contains("data") && result["data"].is_object()) {
              const auto &d = result["data"];
              if (d.contains("document_path") &&
                  d["document_path"].is_string()) {
                lastAgentDocumentPath_ = d["document_path"].get<std::string>();
              } else if (d.contains("path") && d["path"].is_string()) {
                lastAgentDocumentPath_ = d["path"].get<std::string>();
              }
            }
            toolTrace_.push_back(
                std::string(job                              ? "Job started · "
                            : result.value("success", false) ? "Done · "
                                                             : "Blocked · ") +
                result.value("tool", "tool") +
                (result.value("success", false)
                     ? ""
                     : " (" + (ec.empty() ? std::string("error") : ec) + ")"));
            if (job)
              agentJobs_.push_back({result["job_id"].get<std::string>(),
                                    result.value("tool", "tool")});
          }
        }
        if (needsApproval && !lastSubmittedPrompt_.empty()) {
          pendingApprovalPrompt_ = lastSubmittedPrompt_;
          agentStatus_ = "Approval required before design mutation";
        }
      } else {
        agentStatus_ = "Backend unavailable · " + response.errorMessage;
        chatLog_.push_back("Agent error: " + response.errorMessage);
      }
    }
  }

  ImGui::TextColored(ImVec4(0.45f, 0.80f, 1.0f, 1.0f), "AI FASHION COPILOT");
  ImGui::SameLine();
  ImGui::TextDisabled(
      "governed planning · typed tools · human approval boundary");
  if (session_ && session_->hasActiveDocument()) {
    const auto &doc = session_->garmentDocument();
    ImGui::TextDisabled(
        "Active project: %s (%s) · rev %llu · fp %s%s", doc.name.c_str(),
        doc.garmentKind.c_str(), (unsigned long long)doc.revision,
        doc.construction.fingerprintHex.c_str(),
        session_->documentPath().empty() ? " [save project to sync file path]"
                                         : "");
  }
  ImGui::Separator();
  ImGui::TextWrapped(
      "Describe a garment change, simulation task, or production check. The "
      "copilot plans typed operations, executes them through the backend, and "
      "returns an auditable trace.");
  ImGui::Spacing();

  ImGui::TextDisabled("REQUEST");
  ImGui::InputTextMultiline("##AgentPrompt", aiPrompt_, sizeof(aiPrompt_),
                            ImVec2(-1.0f, 86.0f));
  bool canRun = !agentRequestActive_ && aiPrompt_[0] != '\0';
  if (!canRun)
    ImGui::BeginDisabled();
  if (ImGui::Button("Run governed agent", ImVec2(190.0f, 32.0f))) {
    submitAgentRequest(std::string(aiPrompt_), false);
  }
  if (!canRun)
    ImGui::EndDisabled();
  if (!pendingApprovalPrompt_.empty() && !agentRequestActive_) {
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.52f, 0.12f, 1.0f));
    if (ImGui::Button("Approve & Apply", ImVec2(150.0f, 32.0f))) {
      submitAgentRequest(pendingApprovalPrompt_, true);
    }
    ImGui::PopStyleColor();
  }
  if (session_ && !lastAgentDocumentPath_.empty()) {
    ImGui::SameLine();
    if (ImGui::Button("Reload Updated Project", ImVec2(175.0f, 32.0f))) {
      if (session_->openProjectDocument(lastAgentDocumentPath_, projectMessage_,
                                        true)) {
        applyFabricLook(*session_);
        std::snprintf(projectPath_, sizeof(projectPath_), "%s",
                      lastAgentDocumentPath_.c_str());
      }
    }
  }
  ImGui::SameLine();
  ImGui::TextDisabled("%s", agentStatus_.c_str());

  ImGui::Spacing();
  ImGui::BeginChild("AgentTrace", ImVec2(-1.0f, available.y - 210.0f), true);
  ImGui::TextDisabled("ACTIVITY TRACE");
  if (!toolTrace_.empty()) {
    for (const auto &trace : toolTrace_)
      ImGui::BulletText("%s", trace.c_str());
  } else {
    ImGui::TextDisabled("No plan has been returned yet.");
  }
  ImGui::Separator();
  for (const auto &message : chatLog_)
    ImGui::TextWrapped("%s", message.c_str());
  pollAgentJobs();
  if (!agentJobs_.empty()) {
    ImGui::Separator();
    ImGui::TextDisabled("JOBS");
    for (size_t i = 0; i < agentJobs_.size(); ++i) {
      AgentJob &j = agentJobs_[i];
      ImGui::PushID(static_cast<int>(i));
      ImGui::Text("%s · %s · %s", j.tool.c_str(), j.id.c_str(),
                  j.status.c_str());
      const bool running = j.status == "RUNNING" || j.status == "QUEUED";
      if (running) {
        // Progress is the engine's own work units; 0 until the first unit
        // completes (never estimated).
        ImGui::ProgressBar(static_cast<float>(j.progress),
                           ImVec2(220.0f, 0.0f));
        ImGui::SameLine();
        if (jobCancelActive_)
          ImGui::BeginDisabled();
        if (ImGui::Button("Cancel")) {
          jobCancelActive_ = true;
          // Jobs are workspace-scoped: the API rejects a status/cancel call
          // without the job's workspace.
          const std::string path =
              "/api/v1/jobs/" + j.id + "/cancel?workspace_id=ws_default";
          jobCancel_ = std::async(std::launch::async, [path]() {
            return BackendClient::instance().postSync(path,
                                                      nlohmann::json::object());
          });
          j.status = "CANCELLING";
        }
        if (jobCancelActive_)
          ImGui::EndDisabled();
      }
      if (!j.error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s",
                           j.error.c_str());
      if (!j.report.empty())
        ImGui::TextWrapped("%s", j.report.c_str());
      ImGui::PopID();
    }
  }
  ImGui::EndChild();
  ImGui::EndChild();
}

void AppShell::pollAgentJobs() {
  if (jobCancelActive_ && jobCancel_.valid() &&
      jobCancel_.wait_for(std::chrono::seconds(0)) ==
          std::future_status::ready) {
    jobCancel_.get();
    jobCancelActive_ = false;
  }
  if (jobPollActive_) {
    if (!jobPoll_.valid() ||
        jobPoll_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
      return;
    const BackendCallResult r = jobPoll_.get();
    jobPollActive_ = false;
    if (jobPollIndex_ < agentJobs_.size()) {
      AgentJob &j = agentJobs_[jobPollIndex_];
      if (!r.ok) {
        j.error = "status unavailable: " + r.errorMessage;
      } else {
        j.error.clear();
        j.status = r.result.value("status", j.status);
        if (r.result.contains("progress") && r.result["progress"].is_number())
          j.progress = r.result["progress"].get<double>();
        if (r.result.contains("error") && r.result["error"].is_string())
          j.error = r.result["error"].get<std::string>();
        if (r.result.contains("result") && r.result["result"].is_object()) {
          const auto &res = r.result["result"];
          if (res.contains("report_markdown") &&
              res["report_markdown"].is_string())
            j.report = res["report_markdown"].get<std::string>();
          else if (res.contains("reason") && res["reason"].is_string())
            j.report = res["reason"].get<std::string>();
        }
      }
    }
  }
  const double now = ImGui::GetTime();
  if (now - lastJobPoll_ < 1.0)
    return;
  for (size_t k = 0; k < agentJobs_.size(); ++k) {
    const size_t i = (jobPollIndex_ + 1 + k) % agentJobs_.size();
    const std::string &s = agentJobs_[i].status;
    if (s == "COMPLETED" || s == "FAILED" || s == "CANCELLED")
      continue;
    jobPollIndex_ = i;
    lastJobPoll_ = now;
    jobPollActive_ = true;
    const std::string path =
        "/api/v1/jobs/" + agentJobs_[i].id +
        "?workspace_id=ws_default"; // the agent request's workspace
    jobPoll_ = std::async(std::launch::async, [path]() {
      return BackendClient::instance().getSync(path);
    });
    return;
  }
}

void AppShell::renderContextInspector(XPBDClothSolver &cpuSolver,
                                      GPUXPBDClothSolver &gpuSolver,
                                      GarmentMesh &clothMesh,
                                      bool &useGPUBackend, bool &isSimulating) {
  if (inspectorCollapsed_) {
    if (ImGui::Button("<< Inspector", ImVec2(-1, 32)))
      inspectorCollapsed_ = false;
    return;
  }

  ImGui::TextDisabled("INSPECTOR");
  ImGui::SameLine(ImGui::GetWindowWidth() - 32.0f);
  if (ImGui::Button(">>", ImVec2(24, 20)))
    inspectorCollapsed_ = true;
  ImGui::Separator();

  if (activeWorkspace_ == WorkspaceType::PATTERN) {
    ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.4f, 1.0f),
                       "Pattern Geometry Inspector:");
    for (size_t i = 0; i < appState_->activeGarment.panels.size(); ++i) {
      const auto &p = appState_->activeGarment.panels[i];
      if (ImGui::TreeNode((void *)(uintptr_t)i, "Panel: %s", p.name.c_str())) {
        ImGui::Text("Vertices: %d", (int)p.boundary.points.size());
        ImGui::Text("Semantic Edges: %d", (int)p.semanticEdges.size());
        ImGui::Text("3D Pos: (%.2f, %.2f, %.2f)", p.offset3D.x, p.offset3D.y,
                    p.offset3D.z);
        if (ImGui::Button("Select Panel")) {
          selectionContext_.selectPanel((int)i, p.name);
        }
        ImGui::TreePop();
      }
    }
    ImGui::Separator();
    ImGui::Text("Seams (%d):", (int)appState_->activeGarment.seams.size());
    for (size_t i = 0; i < appState_->activeGarment.seams.size(); ++i) {
      const auto &s = appState_->activeGarment.seams[i];
      ImGui::BulletText("Seam #%d: Panel %llu -> Panel %llu", (int)i,
                        (unsigned long long)s.panelA.value,
                        (unsigned long long)s.panelB.value);
    }
  } else if (activeWorkspace_ == WorkspaceType::SIMULATION) {
    ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.4f, 1.0f),
                       "Physics Solver Controls:");
    if (ImGui::Button(isSimulating ? "Pause Simulation (Space)"
                                   : "Play Simulation (Space)",
                      ImVec2(-1, 32))) {
      isSimulating = !isSimulating;
    }
    if (ImGui::Button("Reset Garment (re-fit)", ImVec2(-1, 28)) && session_) {
      session_->resetGarment();
    }

    ImGui::Separator();
    ImGui::Text("Backend Execution:");
    if (ImGui::RadioButton("CPU XPBD Solver", !useGPUBackend))
      useGPUBackend = false;
    if (gpuSolver.isGPUAvailable()) {
      if (ImGui::RadioButton("GPU XPBD (Compute Shader)", useGPUBackend))
        useGPUBackend = true;
    } else {
      ImGui::TextDisabled("GPU XPBD (Unavailable)");
    }

    ImGui::Separator();
    ImGui::Text("Fabric Parameters:");
    static float stiffness = 100.0f;
    static float damping = 0.05f;
    static float massDensity = 0.25f;
    ImGui::SliderFloat("Stiffness", &stiffness, 10.0f, 500.0f);
    ImGui::SliderFloat("Damping", &damping, 0.01f, 0.20f);
    ImGui::SliderFloat("Density (kg/m2)", &massDensity, 0.10f, 1.00f);
  } else if (activeWorkspace_ == WorkspaceType::MATERIAL) {
    ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.4f, 1.0f),
                       "PBR Material Inspector:");
    static float baseColor[3] = {0.85f, 0.82f, 0.78f};
    static float roughness = 0.75f;
    static float sheen = 0.05f;
    static float weaveScale = 1.2f;

    ImGui::ColorEdit3("Base Color", baseColor);
    ImGui::SliderFloat("Roughness", &roughness, 0.0f, 1.0f);
    ImGui::SliderFloat("Fabric Sheen", &sheen, 0.0f, 1.0f);
    ImGui::SliderFloat("Weave Scale (mm)", &weaveScale, 0.1f, 5.0f);
  } else if (activeWorkspace_ == WorkspaceType::PRODUCTION) {
    ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.4f, 1.0f), "Production Inspector:");
    ImGui::Text("Base Size: M | Range: XS - XXL");
    ImGui::Text("Fabric Width: 150 cm");
    ImGui::Text("Efficiency: 84.5%% | Waste: 0.32 m2");
    if (ImGui::Button("Generate Tech Pack", ImVec2(-1, 32))) {
    }
  } else { // DESIGN & Default
    ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.4f, 1.0f), "Selection Context:");
    if (selectionContext_.type == SelectionType::NONE) {
      ImGui::TextDisabled(
          "No item selected. Click a panel in 2D View or Garment in 3D View.");
    } else {
      ImGui::Text("Selected: %s", selectionContext_.name.c_str());
      ImGui::Text("ID: %s", selectionContext_.entityId.c_str());
    }

    ImGui::Separator();
    // The garment actually simulated (a fixed T-shirt label was shown for every
    // garment before).
    if (session_)
      constructionTree_.render(
          std::string(garmentKindName(session_->garmentKind())),
          ConstructionGraph{});
    else
      constructionTree_.render(GarmentType::T_SHIRT, ConstructionGraph{});
  }
}

void AppShell::renderBottomPanel(XPBDClothSolver &cpuSolver,
                                 GPUXPBDClothSolver &gpuSolver,
                                 bool &useGPUBackend, bool &isSimulating,
                                 float lastSimStepMs) {
  if (bottomPanelCollapsed_) {
    if (ImGui::Button("^ Open Bottom Panel (Timeline / Simulation / Activity)",
                      ImVec2(-1, 24)))
      bottomPanelCollapsed_ = false;
    return;
  }

  if (ImGui::BeginTabBar("BottomPanelTabs")) {
    if (ImGui::BeginTabItem("Timeline & Simulation Status")) {
      ImGui::Text("Simulation State: %s", isSimulating ? "RUNNING" : "PAUSED");
      ImGui::SameLine(ImGui::GetWindowWidth() - 200.0f);
      if (ImGui::Button("Collapse Panel v"))
        bottomPanelCollapsed_ = true;

      ImGui::Text("Active Backend: %s",
                  useGPUBackend && gpuSolver.isGPUAvailable()
                      ? "GPU XPBD (OpenGL 4.3 Compute)"
                      : "CPU XPBD");
      ImGui::Text(
          "Particles: %d  |  Dispatches: %llu  |  Last Step Time: %.3f ms",
          useGPUBackend ? gpuSolver.diagnostics.particleCount
                        : cpuSolver.diagnostics.particleCount,
          (unsigned long long)(useGPUBackend
                                   ? gpuSolver.diagnostics.computeDispatchCount
                                   : 0),
          lastSimStepMs);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("AI Copilot Log & Tools")) {
      ImGui::Text("AI Conversation & Tool Activity:");
      for (const auto &msg : chatLog_) {
        ImGui::TextUnformatted(msg.c_str());
      }
      ImGui::Separator();
      for (const auto &t : toolTrace_) {
        ImGui::BulletText("%s", t.c_str());
      }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Validation & Quality")) {
      reconstructionPanel_.Draw();
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
}

void AppShell::renderStatusBar(bool isSimulating, bool useGPUBackend,
                               GPUXPBDClothSolver &gpuSolver) {
  if (session_ && session_->hasActiveDocument()) {
    ImGui::Text("Project: %s (rev %llu%s)",
                session_->garmentDocument().name.c_str(),
                (unsigned long long)session_->garmentDocument().revision,
                session_->documentDirty() ? "*" : "");
  } else {
    ImGui::Text("Project: CLO3D Atelier");
  }
  ImGui::SameLine();
  ImGui::Text("  |  Workspace: %s",
              activeWorkspace_ == WorkspaceType::DESIGN
                  ? "3D Design Studio"
                  : (activeWorkspace_ == WorkspaceType::PATTERN
                         ? "2D Pattern CAD"
                         : (activeWorkspace_ == WorkspaceType::SIMULATION
                                ? "Cloth Physics"
                                : "Production / AI")));

  ImGui::SameLine();
  ImGui::Text("  |  Solver: %s", isSimulating ? "RUNNING" : "PAUSED");

  ImGui::SameLine();
  ImGui::Text("  |  Backend: %s", useGPUBackend && gpuSolver.isGPUAvailable()
                                    ? "GPU XPBD Zero-Copy"
                                    : "CPU XPBD");

  ImGui::SameLine(ImGui::GetWindowWidth() - 160.0f);
  ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
}

void AppShell::renderProjectModals() {
  if (showNewProjectModal_) {
    ImGui::OpenPopup("New Garment Project");
    showNewProjectModal_ = false;
  }
  if (showOpenProjectModal_) {
    ImGui::OpenPopup("Open Garment Project");
    showOpenProjectModal_ = false;
  }
  if (showSaveAsModal_) {
    ImGui::OpenPopup("Save Garment Project As");
    showSaveAsModal_ = false;
  }

  if (ImGui::BeginPopupModal("New Garment Project", nullptr,
                             ImGuiWindowFlags_AlwaysAutoResize)) {
    const auto &kinds = clo3d::doc::supportedGarmentKinds();
    if (newDocKindIndex_ < 0 ||
        newDocKindIndex_ >= static_cast<int>(kinds.size()))
      newDocKindIndex_ = 0;
    if (ImGui::BeginCombo(
            "Garment Kind",
            kinds[static_cast<size_t>(newDocKindIndex_)].c_str())) {
      for (int i = 0; i < static_cast<int>(kinds.size()); ++i) {
        if (ImGui::Selectable(kinds[static_cast<size_t>(i)].c_str(),
                              i == newDocKindIndex_))
          newDocKindIndex_ = i;
      }
      ImGui::EndCombo();
    }
    ImGui::InputText("Project Name", projectName_, sizeof(projectName_));
    if (ImGui::Button("Create & Fit", ImVec2(120, 0)) && session_) {
      if (session_->newProjectDocument(
              kinds[static_cast<size_t>(newDocKindIndex_)], projectName_,
              projectMessage_)) {
        applyFabricLook(*session_);
      }
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(90, 0)))
      ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }

  if (ImGui::BeginPopupModal("Open Garment Project", nullptr,
                             ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::InputText("Document Path (.json/.clo3d)", projectPath_,
                     sizeof(projectPath_));
    if (ImGui::Button("Load", ImVec2(110, 0)) && session_) {
      if (session_->openProjectDocument(projectPath_, projectMessage_, true))
        applyFabricLook(*session_);
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(90, 0)))
      ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }

  if (ImGui::BeginPopupModal("Save Garment Project As", nullptr,
                             ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::InputText("Save Path (.clo3d.json)", projectPath_,
                     sizeof(projectPath_));
    if (ImGui::Button("Save", ImVec2(110, 0)) && session_) {
      session_->saveProjectDocument(projectPath_, projectMessage_);
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(90, 0)))
      ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  renderUnsavedChangesDialog();
}

// Phase 14: the one question that protects unsaved edits from every document
// replacement (New, Open, garment switch, agent reload). Shown while the session
// holds a pending replacement; it stays open until answered (Save and continue /
// Discard changes / Cancel). Answers given after the document changed are
// refused by the session as stale.
void AppShell::renderUnsavedChangesDialog() {
  if (!session_ || !session_->replacementPending()) {
    unsavedDialogOpen_ = false;
    return;
  }
  const auto *p = session_->pendingReplacement();
  const auto &d = session_->garmentDocument();
  if (!unsavedDialogOpen_) {
    unsavedDialogOpen_ = true;
    unsavedDialogMessage_.clear();
    const std::string def = session_->documentPath().empty()
                                ? std::string(projectPath_)
                                : session_->documentPath();
    std::snprintf(unsavedSavePath_, sizeof(unsavedSavePath_), "%s", def.c_str());
    ImGui::SetNextWindowFocus();
  }
  ImGuiViewport *vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f,
                                 vp->WorkPos.y + vp->WorkSize.y * 0.35f),
                          ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::Begin("Unsaved changes", nullptr,
               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse);
  ImGui::Text("'%s' (rev %llu) has unsaved changes.", d.name.c_str(),
              static_cast<unsigned long long>(d.revision));
  ImGui::TextWrapped("Requested: %s", p ? p->action.c_str() : "");
  if (session_->pendingReplacementStale())
    ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f),
                       "The document changed after this question was asked: "
                       "Save / Discard will be refused. Cancel and repeat the "
                       "action.");
  ImGui::InputText("Save to", unsavedSavePath_, sizeof(unsavedSavePath_));
  std::string m;
  bool answered = false, ok = false;
  using clo3d::doc::lifecycle::Choice;
  if (ImGui::Button("Save and continue")) {
    ok = session_->resolvePendingReplacement(Choice::Save, m, unsavedSavePath_);
    answered = true;
  }
  ImGui::SameLine();
  if (ImGui::Button("Discard changes")) {
    ok = session_->resolvePendingReplacement(Choice::Discard, m);
    answered = true;
  }
  ImGui::SameLine();
  if (ImGui::Button("Cancel")) {
    session_->resolvePendingReplacement(Choice::Cancel, m);
    answered = true;
  }
  if (answered) {
    projectMessage_ = m;
    if (ok) applyFabricLook(*session_);
  }
  if (!unsavedDialogMessage_.empty() || answered) {
    if (answered) unsavedDialogMessage_ = session_->replacementPending() ? m : "";
    if (!unsavedDialogMessage_.empty())
      ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s",
                         unsavedDialogMessage_.c_str());
  }
  ImGui::End();
}

void AppShell::renderEngineeringDiagnostics(XPBDClothSolver &cpuSolver,
                                            GPUXPBDClothSolver &gpuSolver,
                                            bool useGPUBackend,
                                            float lastSimStepMs) {
  ImGui::Begin("Developer Diagnostics (Engineering HUD)",
               &showDeveloperDiagnostics_);
  ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f),
                     "REAL MEASURED GPU / CPU TELEMETRY:");
  ImGui::Separator();

  if (useGPUBackend && gpuSolver.isGPUAvailable()) {
    ImGui::Text("GPU Device: %s", gpuSolver.diagnostics.gpuDeviceName.c_str());
    ImGui::Text("GL Compute Version: %s",
                gpuSolver.diagnostics.gpuComputeVersion.c_str());
    ImGui::Text("Compute Dispatches: %llu",
                (unsigned long long)gpuSolver.diagnostics.computeDispatchCount);
    ImGui::Text("Particles: %d  |  Distance C: %d  |  Bending C: %d",
                gpuSolver.diagnostics.particleCount,
                gpuSolver.diagnostics.distanceConstraintCount,
                gpuSolver.diagnostics.bendingConstraintCount);
    ImGui::Text("Step Wall Time: %.3f ms", lastSimStepMs);
    ImGui::TextColored(
        ImVec4(0.4f, 1.0f, 0.4f, 1.0f),
        "Normal Frame PCIe Readback: %llu Bytes (ZERO-COPY)",
        (unsigned long long)gpuSolver.getReadbackBytesThisFrame());

    if (ImGui::Button("Inspect GPU State (Force Diagnostic Readback)")) {
      gpuSolver.readback();
    }
  } else {
    ImGui::Text("Active Backend: CPU XPBD");
    ImGui::Text("Particles: %d  |  Distance C: %d",
                cpuSolver.diagnostics.particleCount,
                cpuSolver.diagnostics.distanceConstraintCount);
    ImGui::Text("Step Wall Time: %.3f ms", lastSimStepMs);
  }
  ImGui::End();
}

} // namespace ui
} // namespace clo3d

// ── Outfit: saree blouse + saree design workflow
// ─────────────────────────────────────────────────────────────────
namespace clo3d::ui {
void AppShell::renderOutfitTab(SimulationSession &session) {
  OutfitDefinition &o = session.outfit();
  const bool outfitActive = session.garmentKind() == GarmentKind::SareeOutfit ||
                            session.garmentKind() == GarmentKind::SareeBlouse;
  ImGui::TextWrapped("Blouse and saree are built from the definition below. "
                     "Blouse and drape changes are applied with "
                     "'Initialise drape' (rebuild + fit); design changes are "
                     "live (render only).");
  if (session.outfitJob().busy()) {
    // Background build (OutfitBuildJob): the UI, camera and panels stay
    // interactive.
    const std::string phase = session.outfitJob().phase();
    char label[128];
    std::snprintf(label, sizeof label, "Preparing outfit: %s (%.0f s)",
                  phase.c_str(), session.outfitJob().seconds());
    ImGui::ProgressBar(session.outfitJob().progress(), ImVec2(-1, 0), label);
    if (ImGui::Button("Cancel outfit build", ImVec2(-1, 0)))
      session.cancelOutfitBuild();
  }
  if (session.fitting())
    ImGui::ProgressBar(session.fitProgress(), ImVec2(-1, 0),
                       "Fitting / settling...");
  ImGui::TextWrapped("%s", session.status().c_str());

  if (ImGui::CollapsingHeader("Blouse", ImGuiTreeNodeFlags_DefaultOpen)) {
    SareeBlouseConfig &b = o.blouse;
    int style = static_cast<int>(b.style);
    const char *styles[] = {"Classic short sleeve", "Elbow sleeve",
                            "Sleeveless", "Princess seam"};
    if (ImGui::Combo("Blouse style", &style, styles, 4))
      b.style = static_cast<SareeBlouseStyle>(style);
    int closure = static_cast<int>(b.closure);
    const char *closures[] = {"Back (hooks)", "Front (hooks)"};
    if (ImGui::Combo("Closure", &closure, closures, 2))
      b.closure = static_cast<BlouseClosure>(closure);
    int fn = static_cast<int>(b.frontNeck), bn = static_cast<int>(b.backNeck),
        fit = static_cast<int>(b.fit);
    const char *fns[] = {"Round", "U", "V"};
    const char *bns[] = {"Round", "U", "Deep U"};
    const char *fits[] = {"Fitted", "Regular", "Relaxed"};
    if (ImGui::Combo("Front neckline", &fn, fns, 3))
      b.frontNeck = static_cast<FrontNeckline>(fn);
    if (ImGui::Combo("Back neckline", &bn, bns, 3))
      b.backNeck = static_cast<BackNeckline>(bn);
    if (ImGui::Combo("Fit", &fit, fits, 3))
      b.fit = static_cast<BlouseFit>(fit);
    if (ImGui::TreeNode("Blouse measurements (advanced)")) {
      ImGui::SliderFloat("Chest ease (<0: fit type)", &b.chestEase, -0.01f,
                         0.25f, "%.2f");
      ImGui::SliderFloat("Waist ease (<0: chest)", &b.waistEase, -0.01f, 0.25f,
                         "%.2f");
      ImGui::SliderFloat("Shoulder width delta (m)", &b.shoulderWidthDelta,
                         -0.04f, 0.03f, "%.3f");
      ImGui::SliderFloat("Hem vs natural waist (m)", &b.lengthBelowWaist,
                         -0.08f, 0.05f, "%.3f");
      ImGui::SliderFloat("Sleeve length (0: style)", &b.sleeveLength, 0.0f,
                         0.40f, "%.3f");
      ImGui::SliderFloat("Sleeve ease (<0: style)", &b.sleeveEase, -0.01f, 0.5f,
                         "%.2f");
      ImGui::SliderFloat("Front neck depth (0: style)", &b.frontNeckDepth, 0.0f,
                         0.20f, "%.3f");
      ImGui::SliderFloat("Back neck depth (0: style)", &b.backNeckDepth, 0.0f,
                         0.25f, "%.3f");
      ImGui::SliderInt("Hooks", &b.hooks, 2, 8);
      ImGui::TreePop();
    }
    if (ImGui::Button("Fit blouse only", ImVec2(-1, 0)) && !session.fitting()) {
      session.rebuildOutfit(false);
      applyFabricLook(session);
    }
  }

  if (ImGui::CollapsingHeader("Saree draping",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    SareeDrapeConfiguration &d = o.drape;
    int style = static_cast<int>(d.style);
    const char *styles[] = {"Nivi", "Kandyan / Osariya-inspired", "Custom"};
    if (ImGui::Combo("Draping style", &style, styles, 3)) {
      const SareeDefinition keep = d.fabric;
      d = style == 1 ? SareeDrapeConfiguration::kandyan()
                     : SareeDrapeConfiguration::nivi();
      d.style = static_cast<SareeDrapeStyle>(style);
      if (style == 2)
        d.fabric = keep;
    }
    ImGui::SliderFloat("Saree length (m)", &d.fabric.length, 3.5f, 6.5f,
                       "%.2f");
    ImGui::SliderFloat("Saree width (m)", &d.fabric.width, 0.70f, 1.00f,
                       "%.2f");
    ImGui::SliderFloat("Pallu (decorated) length (m)", &d.fabric.palluLength,
                       0.3f, 1.5f, "%.2f");
    if (d.style != SareeDrapeStyle::Kandyan &&
        ImGui::TreeNode("Front pleats")) {
      ImGui::SliderInt("Pleat count", &d.pleats.count, 2, 8);
      ImGui::SliderFloat("Pleat width (m)", &d.pleats.width, 0.06f, 0.16f,
                         "%.3f");
      ImGui::SliderFloat("Fan spread per layer (m)", &d.pleats.fanSpread, 0.0f,
                         0.02f, "%.3f");
      ImGui::SliderInt("Pleat direction (+1 left / -1 right)",
                       &d.pleats.direction, -1, 1);
      ImGui::SliderFloat("Pleat position (m)", &d.pleats.offsetX, -0.08f, 0.08f,
                         "%.3f");
      ImGui::TreePop();
    }
    if (ImGui::TreeNode("Waist tuck")) {
      ImGui::SliderFloat("Tuck height offset (m)", &d.tuck.heightOffset, -0.06f,
                         0.06f, "%.3f");
      ImGui::SliderInt("Tuck rows (depth)", &d.tuck.rows, 1, 4);
      ImGui::Checkbox("Tuck the outer wrap", &d.tuck.tuckOuterWrap);
      ImGui::SliderFloat("Drape tightness: clearance (m)", &d.clearance, 0.018f,
                         0.05f, "%.3f");
      ImGui::TreePop();
    }
    if (ImGui::TreeNode("Pallu")) {
      int sh = d.pallu.shoulder > 0 ? 0 : 1;
      const char *shs[] = {"Left shoulder", "Right shoulder"};
      if (ImGui::Combo("Pallu shoulder", &sh, shs, 2))
        d.pallu.shoulder = sh == 0 ? 1 : -1;
      ImGui::SliderInt("Pallu folds", &d.pallu.folds, 1, 6);
      ImGui::Checkbox("Shoulder pin", &d.pallu.pin);
      if (d.style == SareeDrapeStyle::Kandyan) {
        ImGui::SliderFloat("Frill depth (m)", &d.frillDepth, 0.08f, 0.30f,
                           "%.2f");
        ImGui::SliderFloat("Gather ratio", &d.gather, 1.2f, 2.2f, "%.2f");
      }
      ImGui::TreePop();
    }
  }

  if (ImGui::CollapsingHeader("Layers and attachments")) {
    int engine = static_cast<int>(o.engine);
    const char *engines[] = {
        "Legacy (format v1: single material, face-only layer test)",
        "Layered (petticoat, triangle collision, per-panel materials)"};
    if (ImGui::Combo("Outfit engine", &engine, engines, 2))
      o.engine = static_cast<OutfitEngine>(engine);
    if (o.engine == OutfitEngine::Layered) {
      ImGui::Checkbox("Petticoat (underlayer)", &o.includePetticoat);
      int anchor = static_cast<int>(o.tuckAnchor),
          pin = static_cast<int>(o.pinAnchor);
      const char *anchors[] = {"Petticoat waistband", "Body (framed)"};
      if (o.includePetticoat &&
          ImGui::Combo("Tuck anchor", &anchor, anchors, 2))
        o.tuckAnchor = static_cast<TuckAnchor>(anchor);
      const char *pins[] = {"Blouse", "Body (framed)"};
      if (ImGui::Combo("Pallu pin anchor", &pin, pins, 2))
        o.pinAnchor = static_cast<TuckAnchor>(pin);
      if (o.includePetticoat && ImGui::TreeNode("Petticoat")) {
        ImGui::SliderFloat("Clearance from the body column (m)",
                           &o.petticoat.clearance, 0.004f, 0.016f, "%.3f");
        ImGui::SliderFloat("Waistband height (m)", &o.petticoat.bandHeight,
                           0.02f, 0.06f, "%.3f");
        ImGui::SliderFloat("Hem above the saree hem (m)",
                           &o.petticoat.hemAboveSareeHem, 0.0f, 0.15f, "%.3f");
        ImGui::TreePop();
      }
      ImGui::Checkbox("Saree self-collision (triangle)", &o.sareeSelfCollision);
      int acc = static_cast<int>(o.accessory);
      const char *accs[] = {"None", "Dupatta (over both shoulders)",
                            "Shawl (around the back and arms)"};
      if (ImGui::Combo("Accessory", &acc, accs, 3))
        o.accessory = static_cast<TextileKind>(acc);
    }
    ImGui::Checkbox("Build in the background", &session.asyncOutfit());
    ImGui::TextDisabled("Applies on 'Initialise drape'");
  }

  if (ImGui::CollapsingHeader("Saree design")) {
    SareeDesign &g = session.sareeDesign();
    int fam = static_cast<int>(g.family);
    const char *fams[] = {"Traditional zari border", "Floral", "Geometric",
                          "Plain with contrast border", "Contemporary"};
    if (ImGui::Combo("Pattern family", &fam, fams, 5)) {
      const SareeDesign keep = g;
      g = SareeDesign::preset(static_cast<SareePatternFamily>(fam));
      g.seed = keep.seed;
      g.showBorders = keep.showBorders;
      g.showMotifs = keep.showMotifs;
      SareeOutfit::syncDesign(o);
    }
    ImGui::ColorEdit3("Body colour", &g.bodyColor.x);
    ImGui::ColorEdit3("Secondary / motif colour", &g.secondaryColor.x);
    ImGui::ColorEdit3("Border colour", &g.borderColor.x);
    ImGui::ColorEdit3("Pallu colour", &g.palluColor.x);
    ImGui::ColorEdit3("Zari colour", &g.zariColor.x);
    int pd = static_cast<int>(g.pallu), sym = static_cast<int>(g.symmetry);
    const char *pds[] = {"Motifs", "Stripes", "Lattice"};
    const char *syms[] = {"None", "Mirror", "Half drop"};
    if (ImGui::Combo("Pallu design", &pd, pds, 3))
      g.pallu = static_cast<SareePalluDesign>(pd);
    if (ImGui::Combo("Motif symmetry", &sym, syms, 3))
      g.symmetry = static_cast<MotifSymmetry>(sym);
    ImGui::SliderFloat("Border width (m)", &g.borderWidth, 0.0f, 0.20f, "%.3f");
    ImGui::SliderFloat("Inner border width (m)", &g.innerBorderWidth, 0.0f,
                       0.03f, "%.3f");
    ImGui::SliderFloat("Motif scale (m)", &g.motifScale, 0.01f, 0.12f, "%.3f");
    ImGui::SliderFloat("Motif spacing (m)", &g.motifSpacing, 0.04f, 0.30f,
                       "%.3f");
    ImGui::SliderFloat("Zari (metallic)", &g.zari, 0.0f, 1.0f, "%.2f");
    int seed = static_cast<int>(g.seed);
    if (ImGui::InputInt("Pattern seed", &seed))
      g.seed = static_cast<uint32_t>(std::max(0, seed));
  }

  if (ImGui::CollapsingHeader("Fabric material")) {
    int preset = static_cast<int>(o.fabric);
    const auto &presets = FabricPresets::all();
    const char *names[kFabricPresetCount];
    for (size_t i = 0; i < kFabricPresetCount; ++i)
      names[i] = presets[i].name;
    if (ImGui::Combo("Saree body fabric", &preset, names,
                     static_cast<int>(kFabricPresetCount)))
      o.fabric = static_cast<FabricPresetId>(preset);
    if (o.engine == OutfitEngine::Layered) {
      // Per-garment / per-panel physical materials (PER_GARMENT_MATERIALS.md).
      int b = static_cast<int>(o.blouseFabric),
          bo = static_cast<int>(o.borderFabric),
          pa = static_cast<int>(o.palluFabric),
          pc = static_cast<int>(o.petticoat.fabric);
      if (ImGui::Combo("Blouse fabric", &b, names,
                       static_cast<int>(kFabricPresetCount)))
        o.blouseFabric = static_cast<FabricPresetId>(b);
      if (ImGui::Combo("Saree border fabric", &bo, names,
                       static_cast<int>(kFabricPresetCount)))
        o.borderFabric = static_cast<FabricPresetId>(bo);
      if (ImGui::Combo("Saree pallu fabric", &pa, names,
                       static_cast<int>(kFabricPresetCount)))
        o.palluFabric = static_cast<FabricPresetId>(pa);
      if (ImGui::Combo("Petticoat fabric", &pc, names,
                       static_cast<int>(kFabricPresetCount)))
        o.petticoat.fabric = static_cast<FabricPresetId>(pc);
    }
    ImGui::TextDisabled("Estimated simulation presets - not calibrated (apply "
                        "on the next drape)");
    ImGui::ColorEdit3("Blouse colour", &viewOptions_.garmentColor.x);
    ImGui::SliderFloat("Roughness", &viewOptions_.garmentRoughness, 0.2f, 1.0f,
                       "%.2f");
  }

  if (ImGui::CollapsingHeader("Simulation", ImGuiTreeNodeFlags_DefaultOpen)) {
    if (ImGui::Button("Initialise drape (rebuild + settle)", ImVec2(-1, 0)) &&
        !session.fitting()) {
      session.rebuildOutfit(true);
      applyFabricLook(session);
    }
    if (outfitActive && !session.fitting()) {
      bool &simulating = session.isSimulating();
      if (ImGui::Button(simulating ? "Pause" : "Start simulation",
                        ImVec2(120, 0)))
        simulating = !simulating;
      ImGui::SameLine();
      if (ImGui::Button("Settle again", ImVec2(120, 0)))
        session.startFit();
      ImGui::SameLine();
      if (ImGui::Button("Reset", ImVec2(80, 0)))
        session.resetGarment();
      int quality = session.accurateCloth() ? 1 : 0;
      const char *qualities[] = {"Interactive (4 substeps)",
                                 "Accurate (8 substeps)"};
      if (ImGui::Combo("Quality", &quality, qualities, 2))
        session.setAccurateCloth(quality == 1);
    }
    if (session.hasSaree() || session.hasAccessory()) {
      const OutfitBuild &ob = session.outfitBuild();
      ImGui::Text(
          "Particles: blouse %zu, petticoat %zu, saree %zu, accessory %zu",
          ob.blouseVertices, ob.petticoatVertices, ob.sareeVertices,
          ob.accessoryVertices);
      ImGui::Text("Tuck %zu, pin %zu vertices; cloth attachments %zu",
                  ob.drape.tuck.size(), ob.drape.pin.size(),
                  ob.clothAttachments);
      if (session.lastOutfitBuildMs() > 0.0)
        ImGui::Text("Last background build %.1f s, simulation setup %.0f ms",
                    session.lastOutfitBuildMs() / 1000.0,
                    session.lastOutfitSetupMs());
    }
  }

  if (ImGui::CollapsingHeader("Inspection")) {
    if (ImGui::Button("Front"))
      camera_.applyPreset(Camera::Preset::Front);
    ImGui::SameLine();
    if (ImGui::Button("Back"))
      camera_.applyPreset(Camera::Preset::Back);
    ImGui::SameLine();
    if (ImGui::Button("Side"))
      camera_.applyPreset(Camera::Preset::Left);
    ImGui::SameLine();
    if (ImGui::Button("Orbit view"))
      camera_.applyPreset(Camera::Preset::Perspective);
    if (ImGui::Checkbox("Pattern inspection (flat fabric)",
                        &viewOptions_.patternInspection) &&
        viewOptions_.patternInspection) {
      camera_.applyPreset(Camera::Preset::Front);
      camera_.setFraming(0.75f, 7.5f);
    }
    SareeDesign &g = session.sareeDesign();
    ImGui::Checkbox("Show borders", &g.showBorders);
    ImGui::Checkbox("Show motifs", &g.showMotifs);
    ImGui::Checkbox("Show seams / details", &viewOptions_.showDetails);
    ImGui::Checkbox("Show tuck / pin attachments",
                    &viewOptions_.showAttachments);
    ImGui::Checkbox("Show saree (off: petticoat layer inspection)",
                    &viewOptions_.showSaree);
    ImGui::Checkbox("Show petticoat", &viewOptions_.showPetticoat);
    if (ImGui::Checkbox("Collision diagnostics (saree / blouse)",
                        &viewOptions_.collisionDiagnostics)) {
      session.collisionDiagnostics() = viewOptions_.collisionDiagnostics;
      if (viewOptions_.collisionDiagnostics)
        session.refreshCollisionDiagnostic();
    }
    if (viewOptions_.collisionDiagnostics) {
      const auto &d = session.collisionDiagnostic();
      ImGui::TextWrapped(
          "Original under-blouse metric: %zu particles (limit 2%%). Of these: "
          "%zu genuine crossings (red, deepest %.1f mm), "
          "%zu at openings (yellow), %zu outside the blouse surface (blue), "
          "%zu ambiguous. White: %zu blouse open-boundary vertices.",
          d.original, d.crossing, d.deepestCrossingMm, d.opening, d.outside,
          d.ambiguous, d.boundaryVertices);
    }
  }

  if (ImGui::CollapsingHeader("Save / load outfit")) {
    static char path[260] = "saree_outfit.json";
    ImGui::InputText("File", path, sizeof(path));
    if (ImGui::Button("Save", ImVec2(100, 0))) {
      const bool saved = session.saveOutfit(path, outfitMessage_);
      // The outfit format writes only its own keys, so footwear and accessories
      // are added afterwards.
      if (saved && footwear_) {
        std::string footwearMessage;
        if (!footwear_->embedInOutfit(path, footwearMessage))
          outfitMessage_ += "; " + footwearMessage;
      }
      if (saved && accessories_) {
        std::string accessoriesMessage;
        if (!accessories_->embedInOutfit(path, accessoriesMessage))
          outfitMessage_ += "; " + accessoriesMessage;
      }
    }
    ImGui::SameLine();
    if (ImGui::Button("Load", ImVec2(100, 0)) && !session.fitting()) {
      const bool loaded = session.loadOutfit(path, outfitMessage_);
      applyFabricLook(session);
      if (loaded && footwear_) {
        std::string footwearMessage;
        if (!footwear_->applyFromOutfit(path, footwearMessage))
          outfitMessage_ += "; " + footwearMessage;
        else if (!footwearMessage.empty())
          outfitMessage_ += "; " + footwearMessage;
      }
      if (loaded && accessories_) {
        std::string accessoriesMessage;
        if (!accessories_->applyFromOutfit(path, accessoriesMessage))
          outfitMessage_ += "; " + accessoriesMessage;
        else if (!accessoriesMessage.empty())
          outfitMessage_ += "; " + accessoriesMessage;
      }
    }
    if (!outfitMessage_.empty())
      ImGui::TextWrapped("%s", outfitMessage_.c_str());
  }
}
} // namespace clo3d::ui
