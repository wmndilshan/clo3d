#pragma once
// Accessories tab of the Character & Garment Studio window (ACCESSORIES_ARCHITECTURE.md).
// Provides an interactive interface for configuring, inspecting, fitting, and persisting
// wearable accessories (Spectacles, Wristwatch, Ring, Necklace, Baseball Cap, Bangle).
#include "AccessoriesSession.h"
#include "EditingContextsUi.h"
#include "ViewportRenderer.h"
#include "cpp/scene/Camera.h"
#include <imgui.h>

namespace clo3d::ui {

class AccessoriesPanel {
public:
    void render(AccessoriesSession& s, MotionController& motion, const GarmentMesh& body, Camera& camera, ViewportOptions& view,
                EditingContexts& contexts, EditingContextsUi& contextsUi) {
        (void)motion; (void)body;
        ImGui::TextWrapped("%s", s.status().c_str());
        contextsUi.contextBar(contexts, EditingContexts::Accessories, fileMessage_);
        ImGui::Separator();

        outfitInventory(s);
        productEditor(s);
        materials(s);
        preview(s, camera, view);
        display(s);
        measurements(s);
        files(contexts);
    }

private:
    void outfitInventory(AccessoriesSession& s) {
        if (!ImGui::CollapsingHeader("Outfit Accessories", ImGuiTreeNodeFlags_DefaultOpen)) return;

        const auto& items = s.definitions();
        if (items.empty()) {
            ImGui::TextDisabled("No accessories currently in outfit.");
        } else {
            if (ImGui::BeginTable("AccessoryOutfitTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Select", ImGuiTableColumnFlags_WidthFixed, 30.0f);
                ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("Side", ImGuiTableColumnFlags_WidthFixed, 50.0f);
                ImGui::TableSetupColumn("Visible", ImGuiTableColumnFlags_WidthFixed, 50.0f);
                ImGui::TableHeadersRow();

                for (size_t i = 0; i < items.size(); ++i) {
                    ImGui::PushID(static_cast<int>(i));
                    ImGui::TableNextRow();

                    ImGui::TableNextColumn();
                    bool isSelected = (s.selectedIndex() == static_cast<int>(i));
                    char radioBuf[16];
                    std::snprintf(radioBuf, sizeof(radioBuf), "##sel%zu", i);
                    if (ImGui::RadioButton(radioBuf, isSelected)) {
                        s.setSelectedIndex(static_cast<int>(i));
                    }

                    ImGui::TableNextColumn();
                    const std::string label = items[i].name + " (" + accessoryKindName(items[i].kind) + ")";
                    if (ImGui::Selectable(label.c_str(), isSelected, ImGuiSelectableFlags_SpanAllColumns)) {
                        s.setSelectedIndex(static_cast<int>(i));
                    }

                    ImGui::TableNextColumn();
                    const bool hasSide = (items[i].kind == AccessoryKind::Wristwatch ||
                                          items[i].kind == AccessoryKind::Ring ||
                                          items[i].kind == AccessoryKind::Bangle);
                    ImGui::TextUnformatted(hasSide ? accessorySideKey(items[i].side) : "-");

                    ImGui::TableNextColumn();
                    bool vis = items[i].visible;
                    char visBuf[16];
                    std::snprintf(visBuf, sizeof(visBuf), "##vis%zu", i);
                    if (ImGui::Checkbox(visBuf, &vis)) {
                        auto defs = s.definitions();
                        defs[i].visible = vis;
                        s.apply(defs);
                    }

                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
        }

        if (s.selectedIndex() >= 0) {
            if (ImGui::Button("Remove Selected")) {
                s.removeSelectedItem();
            }
            ImGui::SameLine();
        }
        if (!items.empty()) {
            if (ImGui::Button("Clear Outfit")) {
                s.clear();
            }
        }
    }

    void productEditor(AccessoriesSession& s) {
        if (!ImGui::CollapsingHeader("Accessory Configuration", ImGuiTreeNodeFlags_DefaultOpen)) return;

        AccessoryDefinition& d = s.workingDefinition();

        int kindIdx = static_cast<int>(d.kind);
        const char* kinds[kAccessoryKindCount];
        for (int i = 0; i < kAccessoryKindCount; ++i) kinds[i] = accessoryKindName(static_cast<AccessoryKind>(i));
        if (ImGui::Combo("Kind", &kindIdx, kinds, kAccessoryKindCount)) {
            d = AccessoryDefinition::make(static_cast<AccessoryKind>(kindIdx), d.side);
            dirty_ = true;
        }

        const bool hasSide = (d.kind == AccessoryKind::Wristwatch ||
                              d.kind == AccessoryKind::Ring ||
                              d.kind == AccessoryKind::Bangle);
        if (hasSide) {
            int sideIdx = static_cast<int>(d.side);
            const char* sides[] = {"Left", "Right"};
            if (ImGui::Combo("Side", &sideIdx, sides, 2)) {
                d.side = static_cast<AccessorySide>(sideIdx);
                dirty_ = true;
            }
        }

        ImGui::Separator();

        auto mm = [&](const char* label, float& v, float lo, float hi) {
            float x = v * 1000.0f;
            if (ImGui::SliderFloat(label, &x, lo, hi, "%.1f mm")) {
                v = x * 0.001f;
                dirty_ = true;
            }
        };

        switch (d.kind) {
            case AccessoryKind::Spectacles: {
                SpectaclesParams& sp = d.spectacles;
                mm("Lens width", sp.lensWidth, 35.0f, 65.0f);
                mm("Lens height", sp.lensHeight, 20.0f, 60.0f);
                mm("Bridge width", sp.bridgeWidth, 12.0f, 26.0f);
                mm("Temple length", sp.templeLength, 115.0f, 165.0f);
                if (ImGui::SliderFloat("Lens shape exponent", &sp.lensShape, 2.0f, 8.0f, "%.1f")) dirty_ = true;
                if (ImGui::SliderFloat("Pantoscopic tilt", &sp.pantoscopicTiltDeg, -5.0f, 25.0f, "%.1f deg")) dirty_ = true;
                if (ImGui::SliderFloat("Face form angle", &sp.faceFormDeg, 0.0f, 15.0f, "%.1f deg")) dirty_ = true;
                mm("Vertical offset", sp.verticalOffset, -10.0f, 10.0f);
                mm("Depth offset", sp.depthOffset, -5.0f, 15.0f);
                if (ImGui::Checkbox("Render lenses", &sp.lenses)) dirty_ = true;
                if (ImGui::Checkbox("Temple head hug", &sp.templeHug)) dirty_ = true;
                break;
            }
            case AccessoryKind::Wristwatch: {
                WristwatchParams& wp = d.watch;
                int shape = static_cast<int>(wp.caseShape);
                const char* shapes[] = {"Round", "Square"};
                if (ImGui::Combo("Case shape", &shape, shapes, 2)) { wp.caseShape = static_cast<WatchCaseShape>(shape); dirty_ = true; }
                mm("Case diameter", wp.caseDiameter, 24.0f, 50.0f);
                mm("Case thickness", wp.caseThickness, 5.0f, 18.0f);
                mm("Bezel width", wp.bezelWidth, 0.8f, 6.0f);
                mm("Strap width", wp.strapWidth, 10.0f, 26.0f);
                mm("Strap thickness", wp.strapThickness, 1.2f, 5.0f);
                mm("Wrist offset", wp.wristOffset, 0.0f, 60.0f);
                if (ImGui::SliderFloat("Rotation around wrist", &wp.rotationDeg, -60.0f, 60.0f, "%.1f deg")) dirty_ = true;
                if (ImGui::Checkbox("Strap smoothing", &wp.strapSmoothing)) dirty_ = true;
                break;
            }
            case AccessoryKind::Ring: {
                RingParams& rp = d.ring;
                int style = static_cast<int>(rp.style);
                const char* styles[] = {"Plain band", "Signet", "Stone set"};
                if (ImGui::Combo("Ring style", &style, styles, 3)) { rp.style = static_cast<RingStyle>(style); dirty_ = true; }
                mm("Band width", rp.bandWidth, 1.5f, 12.0f);
                mm("Band thickness", rp.bandThickness, 0.8f, 4.0f);
                mm("Clearance", rp.clearance, 0.0f, 2.0f);
                mm("Position along finger", rp.positionAlongFinger, 26.0f, 60.0f);
                if (rp.style != RingStyle::Plain) mm("Setting size", rp.settingSize, 3.0f, 14.0f);
                break;
            }
            case AccessoryKind::Necklace: {
                NecklaceParams& np = d.necklace;
                int style = static_cast<int>(np.style);
                const char* styles[] = {"Chain link", "Beaded"};
                if (ImGui::Combo("Necklace style", &style, styles, 2)) { np.style = static_cast<NecklaceStyle>(style); dirty_ = true; }
                float lenCm = np.length * 100.0f;
                if (ImGui::SliderFloat("Chain length", &lenCm, 38.0f, 90.0f, "%.1f cm")) { np.length = lenCm * 0.01f; dirty_ = true; }
                mm("Link pitch", np.linkPitch, 3.0f, 15.0f);
                mm("Wire radius", np.wireRadius, 0.2f, 2.5f);
                if (ImGui::Checkbox("Pendant", &np.pendant)) dirty_ = true;
                if (np.pendant) {
                    mm("Pendant size", np.pendantSize, 4.0f, 40.0f);
                    mm("Bail length", np.bailLength, 2.0f, 20.0f);
                }
                break;
            }
            case AccessoryKind::Cap: {
                CapParams& cp = d.cap;
                mm("Band height above brow", cp.bandHeightAboveBrow, -10.0f, 50.0f);
                if (ImGui::SliderFloat("Band tilt", &cp.bandTiltDeg, -5.0f, 30.0f, "%.1f deg")) dirty_ = true;
                mm("Band ease", cp.bandEase, 0.0f, 10.0f);
                mm("Crown ease", cp.crownEase, 0.0f, 40.0f);
                mm("Brim length", cp.brimLength, 0.0f, 120.0f);
                if (ImGui::SliderFloat("Brim angle", &cp.brimHalfAngleDeg, 30.0f, 90.0f, "%.1f deg")) dirty_ = true;
                mm("Brim curve", cp.brimCurve, 0.0f, 50.0f);
                if (ImGui::SliderFloat("Brim tilt", &cp.brimTiltDeg, -10.0f, 30.0f, "%.1f deg")) dirty_ = true;
                if (ImGui::Checkbox("Top button", &cp.button)) dirty_ = true;
                break;
            }
            case AccessoryKind::Bangle: {
                BangleParams& bp = d.bangle;
                mm("Band width", bp.bandWidth, 2.0f, 30.0f);
                mm("Band thickness", bp.bandThickness, 1.0f, 8.0f);
                mm("Clearance", bp.clearance, 0.0f, 5.0f);
                mm("Wrist offset", bp.wristOffset, -10.0f, 50.0f);
                if (ImGui::SliderFloat("Crown / doming", &bp.crown, 0.0f, 1.0f, "%.2f")) dirty_ = true;
                break;
            }
            default: break;
        }

        // Placement for rigid kinds
        if (d.kind == AccessoryKind::Spectacles || d.kind == AccessoryKind::Ring ||
            d.kind == AccessoryKind::Cap || d.kind == AccessoryKind::Bangle) {
            if (ImGui::TreeNode("Fine Adjustment (Placement)")) {
                float off[3] = {d.placement.offset.x * 1000.0f, d.placement.offset.y * 1000.0f, d.placement.offset.z * 1000.0f};
                if (ImGui::SliderFloat3("Offset (mm)", off, -25.0f, 25.0f, "%.1f")) {
                    d.placement.offset = Vec3(off[0], off[1], off[2]) * 0.001f;
                    dirty_ = true;
                }
                float rot[3] = {d.placement.rotationDeg.x, d.placement.rotationDeg.y, d.placement.rotationDeg.z};
                if (ImGui::SliderFloat3("Rotation (deg)", rot, -25.0f, 25.0f, "%.1f")) {
                    d.placement.rotationDeg = Vec3(rot[0], rot[1], rot[2]);
                    dirty_ = true;
                }
                if (ImGui::Button("Reset Placement")) {
                    d.placement.offset = Vec3(0.0f);
                    d.placement.rotationDeg = Vec3(0.0f);
                    dirty_ = true;
                }
                ImGui::TreePop();
            }
        }

        ImGui::Separator();
        if (ImGui::Button("Add to Outfit", ImVec2(140, 0))) {
            s.addWorkingItem();
            dirty_ = false;
        }
        ImGui::SameLine();
        if (s.selectedIndex() >= 0) {
            if (ImGui::Button("Update Selected", ImVec2(140, 0))) {
                s.updateSelectedItem();
                dirty_ = false;
            }
        }
    }

    void materials(AccessoriesSession& s) {
        if (!ImGui::CollapsingHeader("Materials & Finishes")) return;
        AccessoryDefinition& d = s.workingDefinition();

        const char* matNames[kAccessoryMaterialCount];
        for (int i = 0; i < kAccessoryMaterialCount; ++i) {
            matNames[i] = AccessoryMaterials::get(static_cast<AccessoryMaterialId>(i)).name;
        }

        auto editSlot = [&](const char* name, AccessoryMaterialSlot& slot) {
            ImGui::PushID(name);
            if (ImGui::TreeNode(name)) {
                int m = static_cast<int>(slot.material);
                if (ImGui::Combo("Material Preset", &m, matNames, kAccessoryMaterialCount)) {
                    slot.material = static_cast<AccessoryMaterialId>(m);
                    s.syncAppearance();
                }
                const auto& matInfo = AccessoryMaterials::get(slot.material);
                if (matInfo.transparent) {
                    ImGui::TextColored(ImVec4(0.95f, 0.70f, 0.20f, 1.0f),
                                       "[!] Deferred: Transparent material requires OIT (omitted from opaque render)");
                }
                if (ImGui::Checkbox("Override Color", &slot.overrideColor)) {
                    s.syncAppearance();
                }
                if (slot.overrideColor) {
                    if (ImGui::ColorEdit3("Base Color", &slot.color.x)) {
                        s.syncAppearance();
                    }
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        };

        editSlot("Primary (Body / Frame / Chain)", d.primary);
        if (d.kind == AccessoryKind::Spectacles || d.kind == AccessoryKind::Wristwatch ||
            d.kind == AccessoryKind::Ring || d.kind == AccessoryKind::Cap || d.kind == AccessoryKind::Necklace) {
            editSlot("Secondary (Lens / Strap / Accent / Pendant)", d.secondary);
        }
        if (d.kind == AccessoryKind::Wristwatch) {
            editSlot("Tertiary (Watch Dial)", d.tertiary);
        }
    }

    void preview(AccessoriesSession& s, Camera& camera, ViewportOptions& view) {
        if (!ImGui::CollapsingHeader("Framing & Camera")) return;
        (void)s;
        auto look = [&](float yaw, float pitch, float y, float distance, const Vec3& target) {
            camera.yaw = yaw;
            camera.pitch = pitch;
            camera.target.x = target.x;
            camera.target.z = target.z;
            camera.setFraming(y, distance);
        };

        if (ImGui::Button("Head")) look(15.0f, 10.0f, 1.55f, 0.70f, Vec3(0.0f, 1.55f, 0.0f));
        ImGui::SameLine();
        if (ImGui::Button("Chest")) look(20.0f, 8.0f, 1.30f, 0.85f, Vec3(0.0f, 1.30f, 0.0f));
        ImGui::SameLine();
        if (ImGui::Button("Left Wrist")) look(45.0f, 20.0f, 0.95f, 0.55f, Vec3(0.28f, 0.95f, 0.0f));
        ImGui::SameLine();
        if (ImGui::Button("Right Wrist")) look(-45.0f, 20.0f, 0.95f, 0.55f, Vec3(-0.28f, 0.95f, 0.0f));
        ImGui::SameLine();
        if (ImGui::Button("Hand")) look(35.0f, 30.0f, 0.80f, 0.45f, Vec3(0.35f, 0.80f, 0.0f));

        ImGui::Checkbox("Show avatar", &view.showAvatar);
        ImGui::SameLine();
        ImGui::Checkbox("Show garment", &view.showGarment);
        ImGui::SameLine();
        ImGui::Checkbox("Show floor", &view.showFloor);
    }

    void display(AccessoriesSession& s) {
        if (!ImGui::CollapsingHeader("Display Options")) return;
        AccessoriesSession::Display& v = s.display();
        ImGui::Checkbox("Wireframe", &v.wireframe);
        ImGui::SameLine();
        ImGui::Checkbox("Surface Trackers", &v.showTrackers);
        ImGui::BeginDisabled(true);
        bool transDeferred = false;
        ImGui::Checkbox("Transparent Parts (Deferred — No OIT)", &transDeferred);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("Transparent materials (lenses, gemstones) are deferred to prevent rendering them as opaque surfaces.");
        }
        ImGui::SameLine();
        ImGui::Checkbox("Collision Markers", &v.showCollision);

        ImGui::Text("Pose time: %.2f ms", s.poseMs());
    }

    void measurements(AccessoriesSession& s) {
        if (!ImGui::CollapsingHeader("Fit Measurements & Diagnostics")) return;

        const auto& worn = s.worn();
        int idx = s.selectedIndex();
        if (idx < 0 || idx >= static_cast<int>(worn.size())) {
            ImGui::TextDisabled("Select an accessory from the outfit to view its fit report.");
            return;
        }

        const auto& item = worn[idx];
        if (!item.ok()) {
            ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Build Error: %s", item.assembly.error.c_str());
            return;
        }

        ImGui::Text("Item: %s (%zu parts, %zu vertices)", item.definition.name.c_str(), item.assembly.parts.size(), item.assembly.vertexCount());
        if (!item.assembly.fit.empty()) {
            if (ImGui::BeginTable("AccessoryFitTable", 3, ImGuiTableFlags_Borders)) {
                ImGui::TableSetupColumn("Parameter");
                ImGui::TableSetupColumn("Value");
                ImGui::TableSetupColumn("Unit");
                ImGui::TableHeadersRow();

                for (const auto& f : item.assembly.fit) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(f.name.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.2f", f.value);
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(f.unit.c_str());
                }
                ImGui::EndTable();
            }
        }
    }

    void files(EditingContexts& contexts) {
        if (!ImGui::CollapsingHeader("Save / Load")) return;
        ImGui::InputText("Path", path_, sizeof(path_));
        if (ImGui::Button("Save Accessories")) {
            contexts.saveOwn(EditingContexts::Accessories, path_, fileMessage_);
        }
        ImGui::SameLine();
        if (ImGui::Button("Load Accessories")) {
            contexts.loadOwn(EditingContexts::Accessories, path_, fileMessage_);
        }
        ImGui::SameLine();
        if (ImGui::Button("Add to Outfit File")) {
            contexts.saveIntoOutfit(EditingContexts::Accessories, path_, fileMessage_);
        }
        if (!fileMessage_.empty()) {
            ImGui::TextWrapped("%s", fileMessage_.c_str());
        }
    }

    bool dirty_ = false;
    char path_[260] = "accessories.json";
    std::string fileMessage_;
};

} // namespace clo3d::ui
