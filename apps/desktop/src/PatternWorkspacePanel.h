#pragma once
// Pattern workspace for editable pattern documents (garmentKind "pattern"; UNIFIED_PATTERN_DESIGN_ARCHITECTURE.md).
//
// Every edit is a design command executed by SimulationSession::applyDesignCommand -> doc::applyDesignCommand
// (cpp/fitting/PatternCommands.h): the same validated operation the engine CLI and the AI agent tools run. This panel
// holds no design rules of its own; it only turns mouse and form input into commands and draws the document.
//
// Canvas: right-drag or middle-drag pans, the wheel zooms, F fits the view.
//   Select tool: drag a vertex (move_vertex on release), drag inside a piece (translate_piece on release), click an
//   edge to select it. Sew tool: click one edge, then its partner (add_seam). Geometry edits mark the 3D garment stale;
//   "Build & Fit" rebuilds it through doc::buildGarment -> SewnGarmentBuilder -> fit, exactly as the engine does.
#include "SimulationSession.h"
#include "GarmentWorkUi.h"
#include "DesignForm.h"
#include "cpp/rendering/FabricTextureCache.h"
#include <imgui.h>
#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace clo3d::ui {

class PatternWorkspacePanel {
public:
    // Set when the user asked for a render of the 3D scene (AppShell turns it into a capture).
    bool renderRequested = false;
    bool sceneApplyRequested = false;   // AppShell applies the document scene (camera, background, light) to the viewport
    std::string renderPath = "pattern_render.png";

    void render(SimulationSession& s, std::string& status) {
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        ImGui::BeginChild("PatternTools", ImVec2(330.0f, avail.y), true);
        tools(s, status);
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("PatternCanvas", ImVec2(0.0f, avail.y), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        canvas(s, status);
        ImGui::EndChild();
    }

private:
    enum class Tool { Select = 0, Sew = 1 };
    Tool tool_ = Tool::Select;
    float zoom_ = 420.0f;          // pixels per metre
    ImVec2 pan_{0.0f, 0.0f};
    bool fitPending_ = true;
    uint64_t selPiece_ = 0, selEdge_ = 0, selVertex_ = 0;
    uint64_t sewPiece_ = 0, sewEdge_ = 0;
    bool dragVertex_ = false, dragPiece_ = false;
    // 2D fabric texture preview (phase 13; visual only, never part of the document or the simulation).
    bool texturePreview_ = true;
    FabricTextureCache previewTextures_;   // GL thread (the panel renders on it)
    int texturedPieces_ = 0;
    std::array<float, 4> texturedRect_{};
    // The Dear ImGui OpenGL backend binds its own sampler object (clamp to edge), which overrides the texture's
    // GL_REPEAT: one repeat was drawn and its border smeared over the rest of the piece. Unbinding it for the textured
    // triangles makes the texture's own wrap mode apply; endRepeatSampling restores the backend's sampler.
    static void beginRepeatSampling(const ImDrawList*, const ImDrawCmd*) {
#if defined(_WIN32)
        using BindSamplerFn = void(__stdcall*)(unsigned int, unsigned int);
#else
        using BindSamplerFn = void (*)(unsigned int, unsigned int);
#endif
        static const auto bind = reinterpret_cast<BindSamplerFn>(glfwGetProcAddress("glBindSampler"));
        if (bind) bind(0, 0);
    }
    static void endRepeatSampling(ImDrawList* dl) {
        dl->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear ? ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear
                                                                            : ImDrawCallback_ResetRenderState, nullptr);
    }
    std::vector<std::string> textureProblems_;
    char texRef_[260] = "";              // texture form of the selected fabric (phase 14)
    float texScale_ = 0.10f, texRot_ = 0.0f;
    std::string texFor_;
    uint64_t texRev_ = 0;
public:
    // For the UI-script harness (phase 14): what the 2D canvas showed in the last frame.
    bool texturePreviewEnabled() const { return texturePreview_; }
    int texturedPieces() const { return texturedPieces_; }
    // Screen rectangle {x0, y0, x1, y1} of the last textured piece drawn (UI script pixel checks).
    const std::array<float, 4>& texturedRect() const { return texturedRect_; }
    std::string textureProblems() const {
        std::string all;
        for (const auto& p : textureProblems_) all += (all.empty() ? "" : ", ") + p;
        return all;
    }
private:
    ImVec2 dragStart_{0, 0};
    float newW_ = 0.30f, newH_ = 0.40f;
    char newName_[64] = "Panel";
    float seamMm_ = 10.0f;
    bool snap_ = true;
    // placement form
    float plAngle_ = 0.0f, plRadius_ = 0.18f, plFlare_ = 0.0f, plY_ = 0.0f;
    // fabric forms
    char fabName_[64] = "New fabric";
    int fabPreset_ = 0;
    float fabColor_[3] = {0.25f, 0.35f, 0.6f};
    std::string selFabric_;
    float editColor_[3] = {0.5f, 0.5f, 0.5f};
    float editRough_ = 0.85f;
    int editPreset_ = 0;
    // scene form
    int camera_ = 0;
    float bg_[3] = {0.16f, 0.17f, 0.19f};
    float light_ = 1.0f;

    static const char* const* presetIds() {
        static const char* ids[] = {"cotton_jersey", "denim", "woven_blouse", "silk_like", "cotton_saree", "synthetic_saree",
                                    "cotton_petticoat", "zari_border", "school_cotton", "tie_woven"};
        return ids;
    }
    static constexpr int kPresetCount = 10;
    static const char* const* cameras() { static const char* c[] = {"front", "back", "left", "right", "three_quarter"}; return c; }

    bool run(SimulationSession& s, const nlohmann::json& cmd, std::string& status, bool rebuild = false) {
        std::string msg;
        const bool ok = s.applyDesignCommand(cmd, msg, rebuild);
        status = ok ? msg : ("Rejected: " + msg);
        return ok;
    }

    const pat::Piece* piece(const SimulationSession& s, uint64_t id) const { return pat::findPiece(s.garmentDocument().pattern, id); }

    // A garment from a few choices and the avatar's measurements: the same compose_garment command the agent uses. Its result
    // is an ordinary pattern to edit below.
    DesignForm design_;
    std::string designLoaded_;
    void designForm(SimulationSession& s, std::string& status) {
        const nlohmann::json& current = s.garmentDocument().pattern.design;
        const bool designed = s.isCustomPattern() && current.is_object();
        if (designed) {   // shows the open garment's design (after undo, an agent's change or another document too)
            const std::string key = s.garmentDocument().documentId + current.dump();
            if (key != designLoaded_) { designLoaded_ = key; design_.load(current); }
        }
        if (!ImGui::CollapsingHeader("Design a garment", designed ? ImGuiTreeNodeFlags_DefaultOpen : 0)) return;
        design_.fields();
        if (ImGui::Button("Create garment")) { std::string m; if (s.newDesignedDocument(design_.json(), "", m)) { fitPending_ = true; clearSel(); } status = m; }
        if (designed) {
            const bool edited = current.value("edited", false);
            ImGui::SameLine();
            if (ImGui::Button(edited ? "Redraft (drops hand edits)" : "Update garment")) {
                nlohmann::json design = design_.json();
                if (current.value("type", "") == design["type"]) {   // what the form does not show (e.g. neck depth from the agent) stays
                    nlohmann::json merged = current;
                    merged.erase("edited");
                    merged.update(design);
                    design = std::move(merged);
                }
                nlohmann::json cmd = {{"op", "compose_garment"}, {"design", design}};
                if (edited) cmd["replace_edits"] = true;
                if (run(s, cmd, status, true)) { fitPending_ = true; clearSel(); }
            }
        }
    }

    // ---------------------------------------------------------------------------------------------------------------
    void tools(SimulationSession& s, std::string& status) {
        const doc::GarmentDocument& d = s.garmentDocument();
        ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.4f, 1.0f), "PATTERN DESIGN");
        if (!s.isCustomPattern()) {
            ImGui::TextWrapped("The open document is a parametric '%s' garment: edit it with the parameters in the Garment tab. "
                               "Free-form pattern editing works on pattern documents:", d.garmentKind.c_str());
        }
        // Phase 14: guarded by the session (unsaved changes -> "Unsaved changes" question; nothing replaced until answered).
        if (ImGui::Button("New A-line skirt pattern")) { std::string m; if (s.newPatternDocument("aline_skirt", "", m)) { fitPending_ = true; clearSel(); } status = m; }
        ImGui::SameLine();
        if (ImGui::Button("New blank")) { std::string m; if (s.newPatternDocument("blank", "", m)) { fitPending_ = true; clearSel(); } status = m; }
        designForm(s, status);
        if (!s.isCustomPattern()) return;

        ImGui::Text("%s  rev %llu  %s", d.name.c_str(), static_cast<unsigned long long>(d.revision), s.documentDirty() ? "(unsaved)" : "");
        if (ImGui::Button("Undo") && s.canUndoDocument()) { std::string m; s.undoDocument(m); status = m; }
        ImGui::SameLine();
        if (ImGui::Button("Redo") && s.canRedoDocument()) { std::string m; s.redoDocument(m); status = m; }
        ImGui::SameLine();
        if (s.patternBuildStale()) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.45f, 0.1f, 1.0f));
        const bool stale = s.patternBuildStale();
        if (ImGui::Button(stale ? "Build & Fit (3D out of date)" : "Build & Fit")) { std::string m; s.buildPatternNow(m); status = m; }
        if (stale) ImGui::PopStyleColor();
        garmentWorkBar(s);
        if (ImGui::CollapsingHeader("Fit check", ImGuiTreeNodeFlags_DefaultOpen)) {
            const std::string clicked = fitFindings(s);
            if (!clicked.empty()) for (const auto& q : d.pattern.pieces) if (q.name == clicked) { selPiece_ = q.id; selEdge_ = selVertex_ = 0; }
            bool contact = d.simulation.surfaceContact, self = d.simulation.selfCollision;
            std::string m;
            if (ImGui::Checkbox("Folds do not pass through each other", &self)) { s.applyDocumentParameter("selfCollision", self, m); status = m; }
            if (ImGui::Checkbox("Full contact with the skin", &contact)) { s.applyDocumentParameter("surfaceContact", contact, m); status = m; }
        }

        ImGui::Separator();
        ImGui::RadioButton("Select / move", reinterpret_cast<int*>(&tool_), 0);
        ImGui::SameLine();
        ImGui::RadioButton("Sew edges", reinterpret_cast<int*>(&tool_), 1);
        ImGui::Checkbox("Snap to 5 mm", &snap_);
        ImGui::SameLine();
        if (ImGui::Button("Fit view (F)")) fitPending_ = true;
        ImGui::Checkbox("Fabric texture preview (2D, visual only)", &texturePreview_);

        if (ImGui::CollapsingHeader("New piece", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::InputText("Name", newName_, sizeof(newName_));
            ImGui::DragFloat("Width (m)", &newW_, 0.005f, 0.02f, 2.5f, "%.3f");
            ImGui::DragFloat("Height (m)", &newH_, 0.005f, 0.02f, 2.5f, "%.3f");
            if (ImGui::Button("Add rectangle")) {
                run(s, {{"op", "add_piece"}, {"name", std::string(newName_)}, {"width", newW_}, {"height", newH_}}, status);
                if (s.lastCreated().contains("piece")) selPiece_ = s.lastCreated()["piece"].get<uint64_t>();
                fitPending_ = true;
            }
        }

        const pat::Piece* p = piece(s, selPiece_);
        if (p && ImGui::CollapsingHeader("Selected piece", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("%s: %zu vertices, area %.4f m^2", p->name.c_str(), p->vertices.size(), std::fabs(pat::signedArea(pat::outline(*p))));
            if (ImGui::Button("Duplicate")) run(s, {{"op", "duplicate_piece"}, {"piece", selPiece_}, {"offset", nlohmann::json::array({0.1, 0.0})}}, status);
            ImGui::SameLine();
            if (ImGui::Button("Mirror")) run(s, {{"op", "mirror_piece"}, {"piece", selPiece_}, {"axis", "x"}}, status);
            ImGui::SameLine();
            if (ImGui::Button("Rot -15")) run(s, {{"op", "rotate_piece"}, {"piece", selPiece_}, {"degrees", -15.0}}, status);
            ImGui::SameLine();
            if (ImGui::Button("Rot +15")) run(s, {{"op", "rotate_piece"}, {"piece", selPiece_}, {"degrees", 15.0}}, status);
            if (ImGui::Button("Delete piece")) { run(s, {{"op", "delete_piece"}, {"piece", selPiece_}}, status); clearSel(); return; }
            // Fabric assignment
            const std::string cur = p->fabricId.empty() ? "(default)" : p->fabricId;
            if (ImGui::BeginCombo("Fabric", cur.c_str())) {
                for (const auto& f : d.fabrics)
                    if (ImGui::Selectable((f.name + " [" + f.id + "]").c_str(), f.id == p->fabricId))
                        run(s, {{"op", "assign_fabric"}, {"piece", selPiece_}, {"fabric", f.id}}, status);
                ImGui::EndCombo();
            }
            ImGui::TextDisabled("Placement around the avatar (cone)");
            ImGui::DragFloat("Angle (deg)", &plAngle_, 1.0f, -360.0f, 360.0f, "%.0f");
            ImGui::DragFloat("Radius (m)", &plRadius_, 0.002f, 0.03f, 1.0f, "%.3f");
            ImGui::DragFloat("Flare", &plFlare_, 0.01f, 0.0f, 3.0f, "%.2f");
            ImGui::DragFloat("Height offset (m)", &plY_, 0.005f, -1.5f, 1.5f, "%.3f");
            if (ImGui::Button("Load")) { plAngle_ = p->placement.angleDeg; plRadius_ = p->placement.radius; plFlare_ = p->placement.flare; plY_ = p->placement.yOffset; }
            ImGui::SameLine();
            if (ImGui::Button("Apply placement"))
                run(s, {{"op", "set_placement"}, {"piece", selPiece_}, {"mode", "cone"}, {"angleDeg", plAngle_}, {"radius", plRadius_}, {"flare", plFlare_}, {"yOffset", plY_}}, status);
        }

        const int ek = p ? pat::edgeIndex(*p, selEdge_) : -1;
        if (p && ek >= 0 && ImGui::CollapsingHeader("Selected edge", ImGuiTreeNodeFlags_DefaultOpen)) {
            const auto& e = p->edges[ek];
            uint64_t seamId = 0;
            for (const auto& sm : d.pattern.seams)
                if ((sm.a.piece == p->id && sm.a.edge == e.id) || (sm.b.piece == p->id && sm.b.edge == e.id)) seamId = sm.id;
            ImGui::Text("%s: %.3f m %s%s", e.name.c_str(), pat::edgeLength(*p, ek), e.curved ? "curved " : "", e.band ? "band" : "");
            ImGui::Text("%s", seamId ? ("sewn (seam " + std::to_string(seamId) + ")").c_str() : "open");
            if (ImGui::Button("Split at middle")) run(s, {{"op", "insert_vertex"}, {"piece", selPiece_}, {"edge", selEdge_}, {"t", 0.5}}, status);
            ImGui::SameLine();
            if (!e.curved && ImGui::Button("Curve")) {
                // Controls at 1/3 and 2/3, 3 cm outward (left of the CCW edge direction is inside, so outward = right).
                const Vec2 a = p->vertices[ek].p, b = p->vertices[(ek + 1) % p->vertices.size()].p;
                const Vec2 dir = glm::normalize(b - a), out(dir.y, -dir.x);
                const Vec2 c1 = a + (b - a) / 3.0f + out * 0.03f, c2 = a + (b - a) * (2.0f / 3.0f) + out * 0.03f;
                run(s, {{"op", "set_edge_curve"}, {"piece", selPiece_}, {"edge", selEdge_}, {"controls", {pat::v2j(c1), pat::v2j(c2)}}}, status);
            }
            if (e.curved && ImGui::Button("Straighten")) run(s, {{"op", "set_edge_curve"}, {"piece", selPiece_}, {"edge", selEdge_}, {"controls", nullptr}}, status);
            ImGui::SameLine();
            if (ImGui::Button(e.band ? "Unset band" : "Set as band")) run(s, {{"op", "set_band_edge"}, {"piece", selPiece_}, {"edge", selEdge_}, {"band", !e.band}}, status);
            if (ImGui::Button("Notch at middle")) run(s, {{"op", "add_notch"}, {"piece", selPiece_}, {"edge", selEdge_}, {"t", 0.5}}, status);
            ImGui::SameLine();
            if (seamId && ImGui::Button("Remove seam")) run(s, {{"op", "remove_seam"}, {"seam", seamId}}, status);
            ImGui::DragFloat("Seam allowance (mm)", &seamMm_, 0.5f, 0.0f, 50.0f, "%.1f");
            ImGui::SameLine();
            if (ImGui::Button("Set")) run(s, {{"op", "set_seam_allowance"}, {"piece", selPiece_}, {"edge", selEdge_}, {"mm", seamMm_}}, status);
        }
        if (p && pat::vertexIndex(*p, selVertex_) >= 0 && ImGui::Button("Remove selected vertex (join edges)")) {
            run(s, {{"op", "remove_vertex"}, {"piece", selPiece_}, {"vertex", selVertex_}}, status);
            selVertex_ = 0;
        }

        if (ImGui::CollapsingHeader("Fit pose")) {
            static const char* poses[] = {"bind", "a_pose", "trouser_fit", "a_pose+trouser_fit"};
            int cur = d.pattern.fitPose == "a_pose" ? 1 : d.pattern.fitPose == "trouser_fit" ? 2 : d.pattern.fitPose == "a_pose+trouser_fit" ? 3 : 0;
            if (ImGui::Combo("Pose", &cur, poses, 4)) run(s, {{"op", "set_fit_pose"}, {"pose", poses[cur]}}, status);
        }

        if (ImGui::CollapsingHeader("Fabric library", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::TextDisabled("Appearance is render-only; the physical preset is an ESTIMATE (not calibrated).");
            for (const auto& f : d.fabrics) {
                ImGui::ColorButton(("##sw" + f.id).c_str(), ImVec4(f.visual.color.x, f.visual.color.y, f.visual.color.z, 1.0f), 0, ImVec2(16, 16));
                ImGui::SameLine();
                if (ImGui::Selectable((f.name + "  [" + f.physical.presetId + ", " + doc::provenanceToString(f.physical.provenanceStatus) + "]").c_str(), selFabric_ == f.id)) {
                    selFabric_ = f.id;
                    editColor_[0] = f.visual.color.x; editColor_[1] = f.visual.color.y; editColor_[2] = f.visual.color.z;
                    editRough_ = f.visual.roughness;
                    for (int k = 0; k < kPresetCount; ++k) if (f.physical.presetId == presetIds()[k]) editPreset_ = k;
                }
            }
            if (!selFabric_.empty()) {
                ImGui::ColorEdit3("Colour", editColor_);
                ImGui::SliderFloat("Roughness", &editRough_, 0.0f, 1.0f);
                if (ImGui::Button("Apply appearance"))
                    run(s, {{"op", "update_fabric_visual"}, {"fabric", selFabric_}, {"color", {editColor_[0], editColor_[1], editColor_[2]}}, {"roughness", editRough_}}, status);
                ImGui::Combo("Physical preset", &editPreset_, presetIds(), kPresetCount);
                if (ImGui::Button("Apply physical preset")) run(s, {{"op", "update_fabric_physical"}, {"fabric", selFabric_}, {"physicalPreset", presetIds()[editPreset_]}}, status);
                ImGui::SameLine();
                if (ImGui::Button("Assign to all pieces")) run(s, {{"op", "assign_fabric"}, {"fabric", selFabric_}}, status);
                // Texture reference (phase 14): the same render-only update_fabric_visual command as the Outfit Builder;
                // shown on the 2D canvas (preview) and in 3D. Relative paths resolve against the project file's folder.
                const doc::FabricEntry* sf = nullptr;
                for (const auto& f : d.fabrics) if (f.id == selFabric_) sf = &f;
                if (sf && (texFor_ != sf->id || texRev_ != d.revision)) {
                    std::snprintf(texRef_, sizeof texRef_, "%s", sf->visual.textureAsset.c_str());
                    texScale_ = sf->visual.textureScaleM;
                    texRot_ = sf->visual.textureRotationDeg;
                    texFor_ = sf->id;
                    texRev_ = d.revision;
                }
                ImGui::InputText("Texture file (2D preview)", texRef_, sizeof texRef_);
                ImGui::SliderFloat("Texture repeat (m)", &texScale_, 0.005f, 2.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
                ImGui::SliderFloat("Texture rotation (deg)", &texRot_, -180.0f, 180.0f, "%.1f");
                if (ImGui::Button("Apply fabric texture")) {
                    nlohmann::json cmd = {{"op", "update_fabric_visual"}, {"fabric", selFabric_}, {"textureScaleM", texScale_}, {"textureRotationDeg", texRot_}};
                    cmd["textureAsset"] = std::string(texRef_).empty() ? nlohmann::json() : nlohmann::json(std::string(texRef_));
                    run(s, cmd, status);
                }
                ImGui::SameLine();
                if (ImGui::Button("Remove fabric texture")) run(s, {{"op", "update_fabric_visual"}, {"fabric", selFabric_}, {"textureAsset", nullptr}}, status);
                if (!textureProblems_.empty()) {
                    std::string all;
                    for (const auto& p : textureProblems_) all += (all.empty() ? "" : ", ") + p;
                    ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.3f, 1.0f), "Texture not shown (plain colour): %s", all.c_str());
                }
            }
            ImGui::Separator();
            ImGui::InputText("New fabric", fabName_, sizeof(fabName_));
            ImGui::Combo("Preset##new", &fabPreset_, presetIds(), kPresetCount);
            ImGui::ColorEdit3("Colour##new", fabColor_);
            if (ImGui::Button("Create fabric"))
                run(s, {{"op", "create_fabric"}, {"name", std::string(fabName_)}, {"physicalPreset", presetIds()[fabPreset_]}, {"color", {fabColor_[0], fabColor_[1], fabColor_[2]}}}, status);
        }

        if (ImGui::CollapsingHeader("Seams and friction")) {
            std::string m;
            bool pressed = d.simulation.pressedSeams, friction = d.simulation.contactFriction;
            if (ImGui::Checkbox("Pressed seams", &pressed)) { s.applyDocumentParameter("pressedSeams", pressed, m); status = m; }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Seams resist folding like two layers of the cloth instead of turning like a hinge.");
            if (ImGui::Checkbox("Contact friction", &friction)) { s.applyDocumentParameter("contactFriction", friction, m); status = m; }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Cloth slides on the skin as far as its pressure lets it. The friction value of each cloth is an estimate.");
        }
        if (ImGui::CollapsingHeader("Scene and render")) {
            for (int k = 0; k < 5; ++k) if (d.scene.camera == cameras()[k]) camera_ = k;
            ImGui::Combo("Camera", &camera_, cameras(), 5);
            ImGui::ColorEdit3("Background", bg_);
            ImGui::SliderFloat("Light", &light_, 0.2f, 3.0f);
            if (ImGui::Button("Apply scene") &&
                run(s, {{"op", "set_scene"}, {"camera", cameras()[camera_]}, {"background", {bg_[0], bg_[1], bg_[2]}}, {"lightIntensity", light_}}, status))
                sceneApplyRequested = true;
            ImGui::SameLine();
            if (ImGui::Button("Render image")) renderRequested = true;
        }

        if (ImGui::CollapsingHeader("Validation", ImGuiTreeNodeFlags_DefaultOpen)) {
            const auto issues = doc::patternIssues(d);
            if (issues.empty()) ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1.0f), "No issues");
            for (const auto& i : issues)
                ImGui::TextColored(i.severity == "error" ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.95f, 0.8f, 0.3f, 1.0f), "%s %s: %s",
                                   i.severity.c_str(), i.code.c_str(), i.message.c_str());
            for (const auto& i : s.lastCommandIssues())
                if (i.severity == "error") ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "last rejected edit: %s", i.message.c_str());
        }
    }

    void clearSel() { selPiece_ = selEdge_ = selVertex_ = sewPiece_ = sewEdge_ = 0; dragVertex_ = dragPiece_ = false; }

    // ---------------------------------------------------------------------------------------------------------------
    void canvas(SimulationSession& s, std::string& status) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 o = ImGui::GetCursorScreenPos();
        const ImVec2 size = ImGui::GetContentRegionAvail();
        ImGui::InvisibleButton("pattern_canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        const bool hovered = ImGui::IsItemHovered();
        dl->AddRectFilled(o, ImVec2(o.x + size.x, o.y + size.y), IM_COL32(26, 28, 32, 255));
        if (!s.isCustomPattern()) return;
        const doc::GarmentDocument& d = s.garmentDocument();
        texturedPieces_ = 0;
        textureProblems_.clear();
        if (fitPending_ || (hovered && ImGui::IsKeyPressed(ImGuiKey_F))) { fitView(d, size); fitPending_ = false; }
        const ImVec2 centre(o.x + size.x * 0.5f + pan_.x, o.y + size.y * 0.5f + pan_.y);
        auto toScreen = [&](const Vec2& q) { return ImVec2(centre.x + q.x * zoom_, centre.y - q.y * zoom_); };
        auto toPattern = [&](const ImVec2& sp) { return Vec2((sp.x - centre.x) / zoom_, -(sp.y - centre.y) / zoom_); };
        // Grid: 5 cm.
        for (float gx = -2.0f; gx <= 2.0f + 1e-4f; gx += 0.05f) {
            const ImU32 c = std::fabs(std::fmod(std::fabs(gx) + 1e-4f, 0.5f)) < 2e-3f ? IM_COL32(60, 64, 72, 255) : IM_COL32(38, 41, 47, 255);
            dl->AddLine(toScreen(Vec2(gx, -2.0f)), toScreen(Vec2(gx, 2.0f)), c);
            dl->AddLine(toScreen(Vec2(-2.0f, gx)), toScreen(Vec2(2.0f, gx)), c);
        }
        // Pan / zoom.
        if (hovered) {
            const ImGuiIO& io = ImGui::GetIO();
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) { pan_.x += io.MouseDelta.x; pan_.y += io.MouseDelta.y; }
            if (io.MouseWheel != 0.0f) {
                const Vec2 before = toPattern(io.MousePos);
                zoom_ = std::clamp(zoom_ * (io.MouseWheel > 0 ? 1.15f : 1.0f / 1.15f), 40.0f, 6000.0f);
                const ImVec2 after = ImVec2(centre.x + before.x * zoom_, centre.y - before.y * zoom_);
                pan_.x += io.MousePos.x - after.x;
                pan_.y += io.MousePos.y - after.y;
            }
        }
        // Seams: dashed links between edge midpoints.
        for (const auto& sm : d.pattern.seams) {
            const pat::Piece* pa = pat::findPiece(d.pattern, sm.a.piece);
            const pat::Piece* pb = pat::findPiece(d.pattern, sm.b.piece);
            const int ea = pa ? pat::edgeIndex(*pa, sm.a.edge) : -1, eb = pb ? pat::edgeIndex(*pb, sm.b.edge) : -1;
            if (ea < 0 || eb < 0) continue;
            const ImVec2 A = toScreen(pat::edgePoint(*pa, ea, 0.5f)), B = toScreen(pat::edgePoint(*pb, eb, 0.5f));
            for (int k = 0; k < 20; k += 2)
                dl->AddLine(ImVec2(A.x + (B.x - A.x) * k / 20.0f, A.y + (B.y - A.y) * k / 20.0f),
                            ImVec2(A.x + (B.x - A.x) * (k + 1) / 20.0f, A.y + (B.y - A.y) * (k + 1) / 20.0f), IM_COL32(110, 200, 120, 160), 1.0f);
        }
        std::set<std::pair<uint64_t, uint64_t>> sewn;
        for (const auto& sm : d.pattern.seams) { sewn.insert({sm.a.piece, sm.a.edge}); sewn.insert({sm.b.piece, sm.b.edge}); }
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        // Pieces.
        uint64_t hoverPiece = 0, hoverEdge = 0, hoverVertex = 0;
        float bestEdge = 7.0f, bestVertex = 8.0f;
        for (const auto& p : d.pattern.pieces) {
            const std::vector<Vec2> ol = pat::outline(p);
            Vec3 col(0.6f);
            const std::string fid = p.fabricId.empty() && !d.fabrics.empty() ? d.fabrics.front().id : p.fabricId;
            for (const auto& f : d.fabrics) if (f.id == fid) col = f.visual.color;
            std::vector<ImVec2> pts;
            for (const Vec2& q : ol) pts.push_back(toScreen(q));
            // Fill (triangle fan from the centroid: pieces are simple polygons; concave ones fill approximately).
            const ImVec2 cc = toScreen(pat::bboxCenter(p));
            const doc::FabricEntry* fab = nullptr;
            for (const auto& f : d.fabrics) if (f.id == fid) fab = &f;
            const FabricTextureCache::Entry* tex = nullptr;
            if (texturePreview_ && fab && !fab->visual.textureAsset.empty()) {
                // Phase 13: 2D fabric texture preview, visual only (the 3D renderer's mapping: pattern metres rotated,
                // one repeat per textureScaleM). Missing / unreadable files fall back to the plain colour and are listed.
                const std::string dir = s.documentPath().empty() ? std::string() : std::filesystem::path(s.documentPath()).parent_path().string();
                const FabricTextureCache::Entry& e = previewTextures_.get(texture::resolveReference(fab->visual.textureAsset, dir).generic_string());
                if (e.ok) tex = &e;
                else if (std::find(textureProblems_.begin(), textureProblems_.end(), fab->id + ": " + e.code) == textureProblems_.end())
                    textureProblems_.push_back(fab->id + ": " + e.code);
            }
            if (tex) {
                const float ct = std::cos(glm::radians(fab->visual.textureRotationDeg)), st = std::sin(glm::radians(fab->visual.textureRotationDeg));
                const float inv = 1.0f / std::max(fab->visual.textureScaleM, 1e-3f);
                const Vec2 qc = pat::bboxCenter(p);
                auto uv = [&](const Vec2& q) { return ImVec2((ct * q.x - st * q.y) * inv, (st * q.x + ct * q.y) * inv); };
                const ImU32 tint = IM_COL32(int(col.x * 255), int(col.y * 255), int(col.z * 255), p.id == selPiece_ ? 235 : 200);
                texturedRect_ = {pts[0].x, pts[0].y, pts[0].x, pts[0].y};
                for (const ImVec2& q : pts)
                    texturedRect_ = {std::min(texturedRect_[0], q.x), std::min(texturedRect_[1], q.y), std::max(texturedRect_[2], q.x), std::max(texturedRect_[3], q.y)};
                dl->AddCallback(beginRepeatSampling, nullptr);
                dl->PushTextureID((ImTextureID)(intptr_t)tex->id);
                dl->PrimReserve(static_cast<int>(3 * ol.size()), static_cast<int>(3 * ol.size()));
                for (size_t k = 0; k < ol.size(); ++k) {
                    const size_t k1 = (k + 1) % ol.size();
                    dl->PrimVtx(cc, uv(qc), tint);
                    dl->PrimVtx(pts[k], uv(ol[k]), tint);
                    dl->PrimVtx(pts[k1], uv(ol[k1]), tint);
                }
                dl->PopTextureID();
                endRepeatSampling(dl);
                ++texturedPieces_;
            } else {
                for (size_t k = 0; k < pts.size(); ++k)
                    dl->AddTriangleFilled(cc, pts[k], pts[(k + 1) % pts.size()], IM_COL32(int(col.x * 255), int(col.y * 255), int(col.z * 255), p.id == selPiece_ ? 110 : 70));
            }
            if (sewn_detail::pointInPolygon(toPattern(mouse), ol)) hoverPiece = p.id;
            for (size_t k = 0; k < p.edges.size(); ++k) {
                const auto& e = p.edges[k];
                const bool isSewn = sewn.count({p.id, e.id}) > 0;
                ImU32 c = e.band ? IM_COL32(90, 160, 255, 255) : isSewn ? IM_COL32(110, 220, 130, 255) : IM_COL32(200, 200, 205, 255);
                if (p.id == selPiece_ && e.id == selEdge_) c = IM_COL32(255, 200, 60, 255);
                if (p.id == sewPiece_ && e.id == sewEdge_) c = IM_COL32(255, 120, 220, 255);
                const auto curve = pat::edgeCurve(p, k);
                const int n = e.curved ? 24 : 1;
                ImVec2 prev = toScreen(curve->evaluate(0.0f));
                for (int i = 1; i <= n; ++i) {
                    const ImVec2 cur = toScreen(curve->evaluate(static_cast<float>(i) / n));
                    dl->AddLine(prev, cur, c, 2.0f);
                    const float dist = segmentDistance(mouse, prev, cur);
                    if (dist < bestEdge) { bestEdge = dist; hoverEdge = e.id; hoverPiece = p.id; }
                    prev = cur;
                }
                for (float t : e.notches) {
                    const Vec2 q = pat::edgePoint(p, k, t), q2 = pat::edgePoint(p, k, std::min(1.0f, t + 0.01f));
                    const Vec2 dir = glm::length(q2 - q) > 1e-6f ? glm::normalize(q2 - q) : Vec2(1, 0);
                    dl->AddLine(toScreen(q), toScreen(q + Vec2(-dir.y, dir.x) * 0.015f), IM_COL32(255, 230, 120, 255), 2.0f);
                }
            }
            for (const auto& l : p.lines)
                for (size_t k = 0; k + 1 < l.points.size(); ++k)
                    dl->AddLine(toScreen(l.points[k]), toScreen(l.points[k + 1]), IM_COL32(230, 150, 80, 220), 1.5f);
            dl->AddLine(toScreen(p.grainStart), toScreen(p.grainEnd), IM_COL32(150, 150, 160, 200), 1.0f);
            for (const auto& v : p.vertices) {
                const ImVec2 sp = toScreen(v.p);
                const float dist = std::hypot(mouse.x - sp.x, mouse.y - sp.y);
                if (dist < bestVertex) { bestVertex = dist; hoverVertex = v.id; hoverPiece = p.id; }
                dl->AddCircleFilled(sp, v.id == selVertex_ ? 5.5f : 3.5f, v.id == selVertex_ ? IM_COL32(255, 200, 60, 255) : IM_COL32(235, 235, 240, 255));
            }
            dl->AddText(cc, IM_COL32(240, 240, 245, 255), p.name.c_str());
        }
        // Texture preview state (missing / unreadable files: plain colour, reason shown; nothing blocks editing).
        {
            float ty = o.y + 6.0f;
            if (texturedPieces_) {
                const std::string t = std::to_string(texturedPieces_) + " piece(s) with fabric texture preview";
                dl->AddText(ImVec2(o.x + 8.0f, ty), IM_COL32(150, 220, 150, 255), t.c_str());
                ty += 16.0f;
            }
            for (const auto& m : textureProblems_) {
                const std::string t = "texture unavailable (" + m + "): plain colour shown";
                dl->AddText(ImVec2(o.x + 8.0f, ty), IM_COL32(255, 170, 90, 255), t.c_str());
                ty += 16.0f;
            }
        }
        // Interaction.
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            dragStart_ = mouse;
            if (tool_ == Tool::Sew) {
                if (hoverEdge) {
                    if (!sewEdge_) { sewPiece_ = hoverPiece; sewEdge_ = hoverEdge; status = "Sew: now click the partner edge"; }
                    else {
                        run(s, {{"op", "add_seam"}, {"a", {{"piece", sewPiece_}, {"edge", sewEdge_}}}, {"b", {{"piece", hoverPiece}, {"edge", hoverEdge}}}}, status);
                        sewPiece_ = sewEdge_ = 0;
                    }
                }
            } else if (hoverVertex && bestVertex < 8.0f) {
                selPiece_ = hoverPiece; selVertex_ = hoverVertex; selEdge_ = 0; dragVertex_ = true;
            } else if (hoverEdge) {
                selPiece_ = hoverPiece; selEdge_ = hoverEdge; selVertex_ = 0;
            } else if (hoverPiece) {
                selPiece_ = hoverPiece; selEdge_ = selVertex_ = 0; dragPiece_ = true;
            } else clearSel();
        }
        if (dragVertex_ || dragPiece_) {
            const ImVec2 delta(mouse.x - dragStart_.x, mouse.y - dragStart_.y);
            Vec2 off(delta.x / zoom_, -delta.y / zoom_);
            if (snap_) off = glm::round(off / 0.005f) * 0.005f;
            if (dragVertex_) {
                if (const pat::Piece* p = piece(s, selPiece_)) {
                    const int vi = pat::vertexIndex(*p, selVertex_);
                    if (vi >= 0) {
                        Vec2 to = p->vertices[vi].p + off;
                        dl->AddCircle(toScreen(to), 6.0f, IM_COL32(255, 200, 60, 255), 12, 2.0f);
                        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                            if (glm::length(off) > 1e-5f) run(s, {{"op", "move_vertex"}, {"piece", selPiece_}, {"vertex", selVertex_}, {"to", pat::v2j(to)}}, status);
                            dragVertex_ = false;
                        }
                    }
                }
            } else if (dragPiece_) {
                if (const pat::Piece* p = piece(s, selPiece_)) {
                    const std::vector<Vec2> ol = pat::outline(*p);
                    for (size_t k = 0; k < ol.size(); ++k) dl->AddLine(toScreen(ol[k] + off), toScreen(ol[(k + 1) % ol.size()] + off), IM_COL32(255, 200, 60, 160), 1.0f);
                    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                        if (glm::length(off) > 1e-5f) run(s, {{"op", "translate_piece"}, {"piece", selPiece_}, {"offset", pat::v2j(off)}}, status);
                        dragPiece_ = false;
                    }
                }
            }
        }
        dl->AddText(ImVec2(o.x + 8, o.y + size.y - 20), IM_COL32(170, 170, 180, 255),
                    tool_ == Tool::Sew ? "Sew: click an edge, then its partner   |   right-drag pan, wheel zoom, F fit"
                                       : "Drag vertices or pieces; click edges   |   right-drag pan, wheel zoom, F fit");
    }

    static float segmentDistance(const ImVec2& p, const ImVec2& a, const ImVec2& b) {
        const float vx = b.x - a.x, vy = b.y - a.y, l2 = vx * vx + vy * vy;
        const float t = l2 > 0 ? std::clamp(((p.x - a.x) * vx + (p.y - a.y) * vy) / l2, 0.0f, 1.0f) : 0.0f;
        return std::hypot(p.x - (a.x + t * vx), p.y - (a.y + t * vy));
    }

    void fitView(const doc::GarmentDocument& d, const ImVec2& size) {
        Vec2 lo(1e9f), hi(-1e9f);
        for (const auto& p : d.pattern.pieces) for (const Vec2& q : pat::outline(p)) { lo = glm::min(lo, q); hi = glm::max(hi, q); }
        if (lo.x > hi.x) { zoom_ = 420.0f; pan_ = ImVec2(0, 0); return; }
        const Vec2 span = glm::max(hi - lo, Vec2(0.1f));
        zoom_ = std::clamp(0.85f * std::min(size.x / span.x, size.y / span.y), 40.0f, 6000.0f);
        const Vec2 c = 0.5f * (lo + hi);
        pan_ = ImVec2(-c.x * zoom_, c.y * zoom_);
    }
};

} // namespace clo3d::ui
