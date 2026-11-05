#pragma once
#include <glad/glad.h>
#include <imgui.h>
#include <string>
#include <vector>

namespace clo3d {

/// Holds the analysis state fetched from the Python vision pipeline
struct VisionAnalysisResult {
    bool         analysed       = false;
    std::string  garmentType    = "---";
    float        typeConfidence = 0.0f;

    struct ParamEstimate {
        std::string name;
        float       value      = 0.0f;
        float       confidence = 0.0f;
        std::string source;
    };
    std::vector<ParamEstimate> parameters;

    std::string material;
    float       materialConfidence = 0.0f;
    float       matchScore         = 0.0f;

    std::vector<std::string> warnings;
    std::string errorMessage;
};

/// Acceptance decision made by the user
enum class AcceptanceDecision { NONE, ACCEPT, OVERRIDE, CANCEL };

/// ─────────────────────────────────────────────────────────────────────────────
/// VisionAnalysisPanel
///
/// Displays the Image Analysis workspace in a dedicated ImGui window.
/// Shows: image path, segmentation status, detected type/confidence,
///        parameter table with confidence bars, match score, warnings.
/// User can Accept / Edit Parameter / Cancel.
/// ─────────────────────────────────────────────────────────────────────────────
class VisionAnalysisPanel {
public:
    char                 imagePath[512]  = "";
    bool                 analysisRunning = false;
    VisionAnalysisResult result;
    AcceptanceDecision   decision        = AcceptanceDecision::NONE;
    char                 overrideParam[64]  = "body_length";
    char                 overrideValue[16]  = "0.70";

    void render() {
        ImGui::Begin("AI Garment Vision — Image Analysis");

        renderImageInput();
        ImGui::Separator();

        if (!result.analysed && !analysisRunning) {
            ImGui::TextDisabled("Attach an image and click Analyse.");
        } else if (analysisRunning) {
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "  Analysing image...");
            ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(-1.0f, 0.0f), "");
        } else {
            renderAnalysisResults();
        }

        ImGui::End();
    }

private:
    void renderImageInput() {
        ImGui::Text("Image Path:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(360.0f);
        ImGui::InputText("##imgpath", imagePath, sizeof(imagePath));
        ImGui::SameLine();
        if (ImGui::Button("Analyse")) {
            // In the real app this triggers an API call to POST /api/v1/vision/analyze
            // and asynchronously populates `result` via the C++ BackendClient.
            analysisRunning = true;
            result.analysed = false;
            result.errorMessage.clear();
        }
    }

    void renderAnalysisResults() {
        if (!result.errorMessage.empty()) {
            ImGui::TextColored(ImVec4(1, 0.3f, 0.3f, 1), "Error: %s", result.errorMessage.c_str());
            return;
        }

        // ── Classification ────────────────────────────────────────────────────
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4f, 0.9f, 0.6f, 1.0f));
        ImGui::Text("Detected Garment: %s", result.garmentType.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextDisabled("%.0f%% confidence", result.typeConfidence * 100.0f);

        ImGui::Spacing();

        // ── Parameter Table ───────────────────────────────────────────────────
        ImGui::Text("Estimated Parameters:");
        if (ImGui::BeginTable("params_table", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Parameter", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Value (m)",  ImGuiTableColumnFlags_WidthFixed, 80.0f);
            ImGui::TableSetupColumn("Confidence", ImGuiTableColumnFlags_WidthFixed, 140.0f);
            ImGui::TableSetupColumn("Source",     ImGuiTableColumnFlags_WidthFixed, 100.0f);
            ImGui::TableHeadersRow();

            for (const auto& p : result.parameters) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(p.name.c_str());

                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%.3f", p.value);

                ImGui::TableSetColumnIndex(2);
                // Confidence bar — green above 0.7, amber below
                ImVec4 barColor = (p.confidence >= 0.7f)
                    ? ImVec4(0.2f, 0.85f, 0.45f, 1.0f)
                    : ImVec4(1.0f, 0.7f, 0.1f, 1.0f);
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, barColor);
                char overlay[16];
                snprintf(overlay, sizeof(overlay), "%.0f%%", p.confidence * 100.0f);
                ImGui::ProgressBar(p.confidence, ImVec2(-1.0f, 0.0f), overlay);
                ImGui::PopStyleColor();

                ImGui::TableSetColumnIndex(3);
                ImGui::TextDisabled("%s", p.source.c_str());
            }
            ImGui::EndTable();
        }

        ImGui::Spacing();

        // ── Material ──────────────────────────────────────────────────────────
        ImGui::Text("Estimated Material: %s (%.0f%% confidence)",
                    result.material.c_str(), result.materialConfidence * 100.0f);

        // ── Match Score ───────────────────────────────────────────────────────
        if (result.matchScore > 0.0f) {
            ImGui::Spacing();
            ImVec4 scoreColor = (result.matchScore >= 0.7f)
                ? ImVec4(0.2f, 0.9f, 0.4f, 1.0f)
                : ImVec4(1.0f, 0.5f, 0.1f, 1.0f);
            ImGui::TextColored(scoreColor, "Reconstruction Score: %.2f / 1.00",
                               result.matchScore);
        }

        // ── Warnings ──────────────────────────────────────────────────────────
        if (!result.warnings.empty()) {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.1f, 1.0f));
            for (const auto& w : result.warnings)
                ImGui::BulletText("%s", w.c_str());
            ImGui::PopStyleColor();
        }

        ImGui::Separator();

        // ── Parameter Override ────────────────────────────────────────────────
        ImGui::Text("Override Parameter:");
        ImGui::SetNextItemWidth(150.0f);
        ImGui::InputText("##op_name",  overrideParam, sizeof(overrideParam));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        ImGui::InputText("##op_value", overrideValue, sizeof(overrideValue));
        ImGui::SameLine();
        if (ImGui::Button("Apply Override")) {
            // In the real app: POST /api/v1/reconstruction/{job_id}/override
        }

        ImGui::Spacing();

        // ── Accept / Cancel ───────────────────────────────────────────────────
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.65f, 0.25f, 1.0f));
        if (ImGui::Button("Accept & Generate 3D Garment", ImVec2(220.0f, 0.0f))) {
            decision = AcceptanceDecision::ACCEPT;
        }
        ImGui::PopStyleColor();

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.15f, 0.15f, 1.0f));
        if (ImGui::Button("Cancel")) {
            decision = AcceptanceDecision::CANCEL;
            result   = VisionAnalysisResult{};
        }
        ImGui::PopStyleColor();
    }
};

} // namespace clo3d
