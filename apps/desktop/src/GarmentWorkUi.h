#pragma once
// What the user is told about garment work in the background (phase 16; docs/engineering/ASYNC_FINAL_FIT.md): which garment is being prepared or fitted
// and how far it is, which one the avatar wears meanwhile, and one control to stop. Shared by the 3D window, the studio tabs and the workspace panels.
#include "SimulationSession.h"
#include <imgui.h>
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
        if (!f.property.empty() && useful) ImGui::TextDisabled("  try: %s %s", f.direction > 0 ? "more" : "less", [&] { std::string p = f.property; std::replace(p.begin(), p.end(), '_', ' '); return p; }().c_str());
        ImGui::PopID();
    }
    ImGui::TextDisabled("Simulated on this avatar with estimated fabrics.");
    return clicked;
}

}   // namespace clo3d::ui
