#pragma once
// Footwear tab of the Character & Garment Studio window. Only edits a working definition and calls FootwearSession: construction happens on the session's
// worker, and appearance edits apply immediately without rebuilding. Product first, then the controls that product has.
#include "EditingContextsUi.h"
#include "FootwearSession.h"
#include "cpp/scene/Camera.h"
#include "ViewportRenderer.h"
#include <imgui.h>

namespace clo3d::ui {

class FootwearPanel {
public:
    void render(FootwearSession& s, MotionController& motion, const GarmentMesh& body, Camera& camera, ViewportOptions& view,
                EditingContexts& contexts, EditingContextsUi& contextsUi) {
        FootwearDefinition& d = s.definition();
        ImGui::TextWrapped("%s", s.status().c_str());
        if (s.busy()) {
            ImGui::ProgressBar(s.progress(), ImVec2(-1.0f, 0.0f), s.phase().c_str());
            if (ImGui::Button("Cancel")) s.cancelBuild();
        }
        contextsUi.contextBar(contexts, EditingContexts::Footwear, fileMessage_);
        ImGui::Separator();
        selection(s, d);
        if (footwearIsHeeled(d.kind)) heel(s, d);
        if (footwearIsRoman(d.kind) || d.kind == FootwearKind::AnkleStrapHeel) straps(d);
        fitting(s, d);
        materials(d);
        preview(s, camera, view);
        display(s);
        simulation(s, motion, body);
        files(contexts);
        measurements(s);
    }

private:
    void selection(FootwearSession& s, FootwearDefinition& d) {
        if (!ImGui::CollapsingHeader("Selection", ImGuiTreeNodeFlags_DefaultOpen)) return;
        int kind = static_cast<int>(d.kind);
        const char* kinds[kFootwearKindCount];
        for (int i = 0; i < kFootwearKindCount; ++i) kinds[i] = footwearKindName(static_cast<FootwearKind>(i));
        const bool kindChanged = ImGui::Combo("Footwear", &kind, kinds, kFootwearKindCount);
        int sock = static_cast<int>(d.sock);
        const char* socks[kSockStyleCount];
        for (int i = 0; i < kSockStyleCount; ++i) socks[i] = sockStyleName(static_cast<SockStyle>(i));
        const bool sockChanged = ImGui::Combo("Socks", &sock, socks, kSockStyleCount);
        if (kindChanged || sockChanged) s.select(static_cast<FootwearKind>(kind), static_cast<SockStyle>(sock));
        if (d.sock != SockStyle::None && !footwearAllowsSocks(d.kind)) ImGui::TextDisabled(footwearIsHeeled(d.kind) ? "Socks are not fitted to a posed heeled foot: the sock is not built." : "A toe post cannot be worn over a sock: the sock is not built.");
        if (d.hasRigid()) {
            ImGui::Text("Class: %s", footwearClassOf(d.kind) == FootwearClass::Hybrid ? "hybrid (rigid sole, collar follows the skin)" : "rigid (bones only)");
            if (ImGui::SliderInt("Size (Paris points from auto fit)", &d.fit.sizeDelta, -3, 6)) dirty_ = true;
        }
        if (d.hasSock()) ImGui::Text("Sock class: soft (cloth simulation)");
    }

    void heel(FootwearSession& s, FootwearDefinition& d) {
        if (!ImGui::CollapsingHeader("Heel", ImGuiTreeNodeFlags_DefaultOpen)) return;
        (void)s;
        auto mm = [&](const char* label, float& v, float lo, float hi) {
            float x = v * 1000.0f;
            if (ImGui::SliderFloat(label, &x, lo, hi, "%.1f mm")) { v = x * 0.001f; dirty_ = true; }
        };
        mm("Heel height (ground to seat)", d.heel.heelHeight, 25.0f, 110.0f);
        if (d.kind != FootwearKind::WedgeHeel) {
            mm("Heel width at the seat", d.heel.topWidth, 12.0f, 60.0f);
            mm("Heel width at the ground", d.heel.tipWidth, 6.0f, 55.0f);
        } else if (ImGui::SliderFloat("Arch undercut", &d.heel.wedgeUndercut, 0.0f, 1.0f, "%.2f")) dirty_ = true;
        if (d.kind == FootwearKind::PlatformHeel) mm("Platform height", d.heel.platformHeight, 0.0f, 50.0f);
        mm("Forefoot sole thickness", d.heel.forefootThickness, 3.0f, 15.0f);
        if (d.kind != FootwearKind::AnkleStrapHeel) {
            float vamp = d.heel.vampFront * 100.0f;
            if (ImGui::SliderFloat("Vamp line (% of the foot)", &vamp, 52.0f, 76.0f, "%.0f %%")) { d.heel.vampFront = vamp * 0.01f; dirty_ = true; }
        }
        if (ImGui::Checkbox("Pose the foot for the heel", &d.poseFoot)) dirty_ = true;
        ImGui::TextDisabled("Off shows the flat foot in the same shoe: the mismatch is real.");
        ImGui::TextDisabled("A geometric posture from the existing joints, not an anatomical fit.");
    }

    void straps(FootwearDefinition& d) {
        if (!ImGui::CollapsingHeader("Straps", ImGuiTreeNodeFlags_DefaultOpen)) return;
        StrapDesign& t = d.straps;
        if (ImGui::SliderInt("Forefoot straps", &t.forefootStraps, 0, 4)) dirty_ = true;
        if (ImGui::SliderInt("Crossed instep pairs", &t.crossPairs, 0, 5)) dirty_ = true;
        if (ImGui::SliderInt("Ankle rings", &t.ankleWraps, 0, 3)) dirty_ = true;
        if (ImGui::SliderInt("Calf rings", &t.calfWraps, 0, 6)) dirty_ = true;
        float w = t.width * 1000.0f, spacing = t.wrapSpacing * 1000.0f;
        if (ImGui::SliderFloat("Strap width", &w, 5.0f, 25.0f, "%.1f mm")) { t.width = w * 0.001f; dirty_ = true; }
        if (ImGui::SliderFloat("Ring spacing", &spacing, 25.0f, 70.0f, "%.0f mm")) { t.wrapSpacing = spacing * 0.001f; dirty_ = true; }
        if (ImGui::Checkbox("Heel strap", &t.heelStrap)) dirty_ = true;
        ImGui::SameLine();
        if (ImGui::Checkbox("Back stay", &t.backStay)) dirty_ = true;
        ImGui::SameLine();
        if (ImGui::Checkbox("Toe loop", &t.toeLoop)) dirty_ = true;
        if (ImGui::Checkbox("Front lacing", &t.frontLacing)) dirty_ = true;
        ImGui::SameLine();
        if (ImGui::Checkbox("Buckle", &t.buckle)) dirty_ = true;
    }

    void fitting(FootwearSession& s, FootwearDefinition& d) {
        if (dirty_) {   // A geometry edit is pending wherever it was made.
            ImGui::BeginDisabled(s.busy());
            if (ImGui::Button("Apply / rebuild", ImVec2(-1.0f, 0.0f))) {
                std::string why;
                if (FootwearSerializer::validate(d, why)) { s.apply(d); dirty_ = false; message_.clear(); } else message_ = why;
            }
            ImGui::EndDisabled();
            if (!message_.empty()) ImGui::TextWrapped("%s", message_.c_str());
        }
        if (!ImGui::CollapsingHeader("Fitting")) return;
        if (d.hasRigid()) {
            FootwearFit& f = d.fit;
            auto mm = [&](const char* label, float& v, float lo, float hi) {
                float x = v * 1000.0f;
                if (ImGui::SliderFloat(label, &x, lo, hi, "%.1f mm")) { v = x * 0.001f; dirty_ = true; }
            };
            mm("Length adjust", f.lengthAdjust, -10.0f, 20.0f);
            mm("Width adjust", f.widthAdjust, -6.0f, 16.0f);
            mm("Heel clearance", f.heelClearance, 1.0f, 20.0f);
            mm("Toe clearance", f.toeClearance, 2.0f, 30.0f);
            mm("Instep clearance", f.instepClearance, 1.0f, 15.0f);
            mm("Ankle clearance", f.ankleClearance, 2.0f, 25.0f);
            if (!footwearIsHeeled(d.kind)) mm("Sole thickness", f.soleThickness, 6.0f, 45.0f);
            float bevel = d.design.heelBevelDeg, spring = d.design.toeSpring * 1000.0f;
            if (ImGui::SliderFloat("Heel bevel", &bevel, 0.0f, 18.0f, "%.0f deg")) { d.design.heelBevelDeg = bevel; dirty_ = true; }
            if (ImGui::SliderFloat("Toe spring", &spring, 0.0f, 15.0f, "%.1f mm")) { d.design.toeSpring = spring * 0.001f; dirty_ = true; }
            float offset[3] = {f.positionOffset.x * 1000.0f, f.positionOffset.y * 1000.0f, f.positionOffset.z * 1000.0f};
            if (ImGui::SliderFloat3("Position offset (mm)", offset, -10.0f, 10.0f, "%.1f")) { f.positionOffset = Vec3(offset[0], offset[1], offset[2]) * 0.001f; dirty_ = true; }
            bool independent = d.rightFit.has_value();
            if (ImGui::Checkbox("Right foot uses a copy of this fit (independent)", &independent)) {
                if (independent) d.rightFit = f; else d.rightFit.reset();
                dirty_ = true;
            }
        }
        if (d.hasSock()) {
            float height = d.sockFit.cuffHeightOffset * 1000.0f, ease = d.sockFit.ease * 100.0f, cuff = d.sockFit.cuffEase * 100.0f;
            if (ImGui::SliderFloat("Cuff height offset", &height, -30.0f, 30.0f, "%.0f mm")) { d.sockFit.cuffHeightOffset = height * 0.001f; dirty_ = true; }
            if (ImGui::SliderFloat("Knit ease", &ease, -8.0f, 4.0f, "%.1f %%")) { d.sockFit.ease = ease * 0.01f; dirty_ = true; }
            if (ImGui::SliderFloat("Cuff ease", &cuff, -12.0f, 0.0f, "%.1f %%")) { d.sockFit.cuffEase = cuff * 0.01f; dirty_ = true; }
        }
    }

    void materials(FootwearDefinition& d) {
        if (!ImGui::CollapsingHeader("Materials")) return;
        ImGui::TextDisabled("Estimated visual presets, not measured.");
        // Appearance is render-only and applies to the built footwear through FootwearSession's working definition.
        const char* names[kFootwearMaterialCount];
        for (int i = 0; i < kFootwearMaterialCount; ++i) names[i] = FootwearMaterials::get(static_cast<FootwearMaterialId>(i)).name;
        static const FootwearRegion regions[] = {FootwearRegion::Outsole, FootwearRegion::Midsole, FootwearRegion::Platform, FootwearRegion::Footbed, FootwearRegion::Heel, FootwearRegion::HeelTip, FootwearRegion::Strap, FootwearRegion::Upper,
                                                 FootwearRegion::ToeCap, FootwearRegion::HeelCounter, FootwearRegion::Collar, FootwearRegion::Tongue, FootwearRegion::Lace, FootwearRegion::Buckle};
        for (FootwearRegion r : regions) {
            FootwearMaterialSlot& slot = d.slot(r);
            ImGui::PushID(static_cast<int>(r));
            if (ImGui::TreeNode(footwearRegionName(r))) {
                int m = static_cast<int>(slot.material);
                if (ImGui::Combo("Material", &m, names, kFootwearMaterialCount)) slot.material = static_cast<FootwearMaterialId>(m);
                ImGui::Checkbox("Custom colour", &slot.overrideColor);
                if (slot.overrideColor) ImGui::ColorEdit3("Colour", &slot.color.x);
                ImGui::SliderFloat("Roughness offset", &slot.roughnessOffset, -0.5f, 0.5f, "%.2f");
                ImGui::SliderFloat("Texture scale", &slot.textureScale, 0.25f, 4.0f, "%.2f");
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        if (d.hasSock() && ImGui::TreeNode("Sock")) {
            int m = static_cast<int>(d.sockDesign.material) - static_cast<int>(FootwearMaterialId::CottonKnit);
            const char* knits[] = {names[0], names[1], names[2]};
            if (ImGui::Combo("Knit", &m, knits, 3)) { d.sockDesign.material = static_cast<FootwearMaterialId>(m); dirty_ = true; }
            ImGui::ColorEdit3("Colour", &d.sockDesign.color.x);
            ImGui::ColorEdit3("Heel and toe", &d.sockDesign.heelToeColor.x);
            ImGui::ColorEdit3("Stripes", &d.sockDesign.stripeColor.x);
            if (ImGui::SliderInt("Stripe count", &d.sockDesign.stripeCount, 0, 5)) dirty_ = true;
            ImGui::SliderFloat("Texture scale", &d.sockDesign.textureScale, 0.25f, 4.0f, "%.2f");
            ImGui::TreePop();
        }
    }

    // Close-up views of the footwear in the main viewport, with the avatar and garment optionally hidden to see the material alone.
    void preview(FootwearSession& s, Camera& camera, ViewportOptions& view) {
        if (!ImGui::CollapsingHeader("Appearance preview")) return;
        const FootMeasurements& m = s.measuredFoot(FootSide::Left);
        const Vec3 c = m.frame.origin + m.frame.axisZ * (0.5f * m.length);
        auto look = [&](float yaw, float pitch, float y, float distance, const Vec3& at) {
            camera.yaw = yaw; camera.pitch = pitch;
            camera.target.x = at.x; camera.target.z = at.z;
            camera.setFraming(y, distance);
        };
        if (ImGui::Button("Whole shoe")) look(55.0f, 18.0f, 0.04f, 0.65f, c);
        ImGui::SameLine();
        if (ImGui::Button("Toe")) look(25.0f, 30.0f, 0.03f, 0.42f, m.frame.origin + m.frame.axisZ * (0.85f * m.length));
        ImGui::SameLine();
        if (ImGui::Button("Heel")) look(145.0f, 15.0f, 0.03f, 0.42f, m.frame.origin);
        ImGui::SameLine();
        if (ImGui::Button("Sole")) { view.showFloor = false; look(20.0f, -55.0f, 0.02f, 0.6f, c); }
        ImGui::Checkbox("Show avatar", &view.showAvatar);
        ImGui::SameLine();
        ImGui::Checkbox("Show garment", &view.showGarment);
        ImGui::SameLine();
        ImGui::Checkbox("Show floor", &view.showFloor);
    }

    void display(FootwearSession& s) {
        if (!ImGui::CollapsingHeader("Display")) return;
        FootwearSession::Display& v = s.display();
        ImGui::Checkbox("Left", &v.showLeft); ImGui::SameLine();
        ImGui::Checkbox("Right", &v.showRight); ImGui::SameLine();
        ImGui::Checkbox("Sole", &v.showSole);
        ImGui::Checkbox("Wireframe", &v.wireframe);
        ImGui::Checkbox("Collision markers", &v.showCollision);
        ImGui::Checkbox("Measurement markers", &v.showMeasurements);
        ImGui::Checkbox("Garments collide with footwear", &s.collideGarments());
    }

    void simulation(FootwearSession& s, MotionController& motion, const GarmentMesh& body) {
        if (!ImGui::CollapsingHeader("Simulation")) return;
        if (!s.hasSock()) {
            ImGui::TextDisabled("Rigid and hybrid footwear follows the pose: nothing to simulate.");
            return;
        }
        if (ImGui::Button("Initialize fit")) s.refit();
        ImGui::SameLine();
        if (ImGui::Button("Reset")) s.resetSock(motion);
        ImGui::SameLine();
        if (s.simulating()) { if (ImGui::Button("Pause")) s.pause(); }
        else if (ImGui::Button("Simulate / Resume")) s.simulate(motion, body);
        bool accurate = s.accurate();
        if (ImGui::Checkbox("Accurate (8 substeps; Interactive: 4)", &accurate)) s.setAccurate(accurate);
        const ClothFrameMetrics& m = s.lastClothMetrics();
        ImGui::Text("Step %.1f ms; inside body %zu/%zu, depth %.1f mm; stretch p95 %.1f %%", s.lastStepMs(), m.penetration.penetrating, m.penetration.particles,
                    m.penetration.maxDepth * 1000.0f, m.strain.p95 * 100.0f);
    }

    void files(EditingContexts& contexts) {
        if (!ImGui::CollapsingHeader("Save / load")) return;
        ImGui::InputText("File", path_, sizeof path_);
        if (ImGui::Button("Save")) contexts.saveOwn(EditingContexts::Footwear, path_, fileMessage_);
        ImGui::SameLine();
        if (ImGui::Button("Load")) contexts.loadOwn(EditingContexts::Footwear, path_, fileMessage_);
        ImGui::SameLine();
        if (ImGui::Button("Add to outfit file")) contexts.saveIntoOutfit(EditingContexts::Footwear, path_, fileMessage_);
        ImGui::TextDisabled("The Outfit tab's Save and Load include footwear.");
        if (!fileMessage_.empty()) ImGui::TextWrapped("%s", fileMessage_.c_str());
    }

    void measurements(FootwearSession& s) {
        if (!ImGui::CollapsingHeader("Measurements")) return;
        ImGui::TextDisabled("From the avatar's coarse mesh: not anatomical measurements.");
        if (ImGui::BeginTable("foot", 3, ImGuiTableFlags_Borders)) {
            const FootMeasurements& L = s.measuredFoot(FootSide::Left), &R = s.measuredFoot(FootSide::Right);
            auto row = [](const char* n, float a, float b) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(n);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", a * 1000.0f);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", b * 1000.0f);
            };
            ImGui::TableSetupColumn("mm"); ImGui::TableSetupColumn("Left"); ImGui::TableSetupColumn("Right");
            ImGui::TableHeadersRow();
            row("Length", L.length, R.length);
            row("Max width", L.maxWidth, R.maxWidth);
            row("Ball width", L.ballWidth, R.ballWidth);
            row("Heel width", L.heelWidth, R.heelWidth);
            row("Instep height", L.instepHeight, R.instepHeight);
            row("Ankle height", L.ankleHeight, R.ankleHeight);
            row("Ankle girth", L.ankleCircumference, R.ankleCircumference);
            ImGui::EndTable();
        }
        const FootwearFootMetrics& a = s.liveMetrics(FootSide::Left), &b = s.liveMetrics(FootSide::Right);
        if (s.display().showCollision)
            ImGui::Text("Live: shell in leg L %zu / R %zu; foot through sole L %zu / R %zu; foot outside shell L %zu / R %zu",
                        a.shellInsideFoot, b.shellInsideFoot, a.footThroughSole, b.footThroughSole, a.footOutsideShell, b.footOutsideShell);
    }

    bool dirty_ = false;
    char path_[260] = "footwear.json";
    std::string message_, fileMessage_;
};

} // namespace clo3d::ui
