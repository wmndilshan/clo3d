#pragma once
// What the user is told about garment work in the background (phase 16; docs/engineering/ASYNC_FINAL_FIT.md): which garment is being prepared or fitted
// and how far it is, which one the avatar wears meanwhile, and one control to stop. Shared by the 3D window, the studio tabs and the workspace panels.
#include "SimulationSession.h"
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <string>

namespace clo3d::ui {

struct GarmentWork {
    bool active = false;
    std::string text;      // "Fitting 'Tee': closing the seams, step 84 of at most 420"
    std::string worn;      // which garment the avatar wears, when that is not the one the text or the document is about
    float progress = 0.0f; // of the present stage, measured: steps done / most steps, or the builder's own fraction
    const char* cancel = "Cancel fit";
};

inline GarmentWork garmentWork(const SimulationSession& s) {
    GarmentWork w;
    char buf[320];
    if (s.fitJob().busy()) {
        const auto& live = s.fitJob().live();
        const int step = live.step, most = live.maxSteps;
        w.active = true;
        w.progress = s.fitProgress();
        const bool outdated = !s.fitMatchesDocument();
        if (s.fitJob().cancelRequested()) std::snprintf(buf, sizeof buf, "Stopping the fit of '%s'", s.fitTargetName().c_str());
        else if (most <= 0) std::snprintf(buf, sizeof buf, "Fitting '%s': %s", s.fitTargetName().c_str(), s.fitJob().phase().c_str());
        else std::snprintf(buf, sizeof buf, "Fitting '%s': %s, step %d of at most %d%s", s.fitTargetName().c_str(), s.fitJob().phase().c_str(), step, most,
                           outdated ? " (outdated: the garment was edited)" : "");
        w.text = buf;
    } else if (s.documentOutfitJob().busy() || s.outfitJob().busy()) {
        const bool doc = s.documentOutfitJob().busy();
        w.active = true;
        w.cancel = "Cancel build";
        w.progress = doc ? s.documentOutfitJob().progress() : s.outfitJob().progress();
        std::snprintf(buf, sizeof buf, "Preparing '%s': %s (%.0f s)", s.documentLabel().c_str(), (doc ? s.documentOutfitJob().phase() : s.outfitJob().phase()).c_str(),
                      doc ? s.documentOutfitJob().seconds() : s.outfitJob().seconds());
        w.text = buf;
    }
    if (s.garmentInstalled() && (!s.installedForDocument() || s.patternBuildStale() || w.active)) {
        if (!s.installedForDocument()) w.worn = "On the avatar: '" + s.installedName() + "' (previous garment)";
        else if (s.fitJob().busy() && s.fitSettles()) w.worn = "On the avatar: '" + s.installedName() + "' as it was";
        else w.worn = "On the avatar: '" + s.installedName() + "' before the last change";
    } else if (!s.garmentInstalled() && !w.active) w.worn = "The avatar wears nothing: fit the garment";
    return w;
}

// Progress bar, cancel button and the line about the worn garment. Draws nothing when there is nothing to say.
inline void garmentWorkBar(SimulationSession& s) {
    const GarmentWork w = garmentWork(s);
    if (w.active) {
        ImGui::ProgressBar(w.progress, ImVec2(-1, ImGui::GetTextLineHeight()), "");
        ImGui::TextWrapped("%s", w.text.c_str());
        if (ImGui::Button(w.cancel)) s.cancelGarmentWork();
    }
    if (!w.active && !s.buildError().empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.45f, 0.35f, 1.0f));
        ImGui::TextWrapped("This garment could not be built: %s", s.buildError().c_str());
        ImGui::PopStyleColor();
    }
    if (!w.worn.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", w.worn.c_str());
        ImGui::PopTextWrapPos();
    }
}

// The same above rows that can be clicked (phase 21). Work ends when it ends: the rows below must not move under the pointer, or a value goes into
// the wrong field. When the block grows or shrinks, the scroll position changes with it. What cannot be scrolled away stays as empty room
// until the pointer has left the panel.
inline void steadyGarmentWorkBar(SimulationSession& s) {
    const float top = ImGui::GetCursorPosY(), scroll = ImGui::GetScrollY();
    garmentWorkBar(s);
    const float height = ImGui::GetCursorPosY() - top;
    float& room = *ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("garment work room"), height);
    const float drawn = room;   // a new scroll position counts from the next frame: this one keeps the old room
    if (height > room) {
        if (scroll > 0.0f) ImGui::SetScrollY(scroll + height - room);
        room = height;
        if (scroll <= 0.0f) return;   // at the top the block is what the user should see
    } else if (height < room) {
        const float give = std::min(scroll, room - height);
        if (give > 0.0f) ImGui::SetScrollY(scroll - give);
        room -= give;
        if (!ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem | ImGuiHoveredFlags_AllowWhenBlockedByPopup)) room = height;
    }
    ImGui::SetCursorPosY(top + drawn);
}

// What the inspection found on the fitted garment, most serious first. Returns the piece whose entry was clicked ("" = none).
inline std::string fitFindings(const SimulationSession& s) {
    std::string clicked;
    if (!s.hasFitReport()) { ImGui::TextDisabled("Fit the garment to inspect it."); return clicked; }
    const inspect::Report& r = s.inspection();
    if (r.findings.empty()) { ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.5f, 1.0f), "No problems found"); return clicked; }
    ImGui::Text("%zu serious, %zu minor", r.major(), r.findings.size() - r.major());
    int id = 0;
    for (const auto& f : r.findings) {
        ImGui::PushID(id++);
        ImGui::PushStyleColor(ImGuiCol_Text, f.severity == "major" ? ImVec4(0.95f, 0.45f, 0.35f, 1.0f) : ImVec4(0.92f, 0.80f, 0.45f, 1.0f));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextWrapped("%s", f.message.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::IsItemClicked()) clicked = f.piece;
        ImGui::PopStyleColor();
        const nlohmann::json& design = s.garmentDocument().pattern.design;   // only a jumpsuit has a torso length of its own
        const bool useful = f.property != "torso_ease" || (design.is_object() && design.value("type", std::string()) == "jumpsuit");
        if (!f.choice.empty()) ImGui::TextDisabled("  try: %s: %s", [&] { std::string p = f.property; std::replace(p.begin(), p.end(), '_', ' '); return p; }().c_str(), f.choice.c_str());
        else if (!f.property.empty() && useful) ImGui::TextDisabled("  try: %s %s", f.direction > 0 ? "more" : "less", [&] { std::string p = f.property; std::replace(p.begin(), p.end(), '_', ' '); return p; }().c_str());
        ImGui::PopID();
    }
    ImGui::TextDisabled("Simulated on this avatar with estimated fabrics.");
    return clicked;
}

// How the cloth of the document is sewn and how it moves on the body. Shared by the pattern and the outfit panel.
inline void clothSettings(SimulationSession& s, std::string& status) {
    if (ImGui::CollapsingHeader("Seams and friction")) {
        const doc::GarmentDocument& d = s.garmentDocument();
        std::string m;
        bool pressed = d.simulation.pressedSeams, friction = d.simulation.contactFriction;
        if (ImGui::Checkbox("Pressed seams", &pressed)) { s.applyDocumentParameter("pressedSeams", pressed, m); status = m; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Seams resist folding like two layers of the cloth instead of turning like a hinge.");
        if (ImGui::Checkbox("Contact friction", &friction)) { s.applyDocumentParameter("contactFriction", friction, m); status = m; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Cloth slides on the skin as far as its pressure lets it. The friction value of each cloth is an estimate.");
        if (d.garmentKind == "outfit") {   // a single garment has this one beside its mesh
            bool self = d.simulation.selfCollision;
            if (ImGui::Checkbox("Folds do not pass through each other", &self)) { s.applyDocumentParameter("selfCollision", self, m); status = m; }
        }
        bool joined = d.simulation.joinedSeams, moving = d.simulation.movingFit;
        if (ImGui::Checkbox("Joined seams", &joined)) { s.applyDocumentParameter("joinedSeams", joined, m); status = m; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("The two sides of a seam meet the body as one point, so seams neither open nor strain the cloth beside them.");
        if (ImGui::Checkbox("Moves on the body", &moving)) { s.applyDocumentParameter("movingFit", moving, m); status = m; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Cloth slips where it is pulled harder than friction can hold it, and a waist can slide down and tilt. Grip and contact pressure are estimates.");
        bool guard = d.simulation.crossingGuard, threads = d.simulation.threadStretch;
        if (ImGui::Checkbox("Cloth stays on its side", &guard)) { s.applyDocumentParameter("crossingGuard", guard, m); status = m; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("While the avatar moves, garments worn over each other and folds are stopped before they pass through each other. Takes longer to simulate.");
        if (ImGui::Checkbox("Stretch along the threads", &threads)) { s.applyDocumentParameter("threadStretch", threads, m); status = m; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Warp, weft and shear act as separate properties of the cloth, whichever way the mesh lies. A measured shear value then has its full effect.");
    }
}

}   // namespace clo3d::ui
