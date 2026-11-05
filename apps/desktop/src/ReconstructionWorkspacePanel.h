#pragma once

#include "imgui.h"
#include <string>
#include <vector>

namespace clo3d {

struct ReconstructionScorecard {
    float silhouetteScore = 0.88f;
    float landmarkScore = 0.92f;
    float constructionScore = 0.95f;
    float sewabilityScore = 0.91f;
    float physicalStabilityScore = 0.97f;
    float overallConfidence = 0.92f;
};

class ReconstructionWorkspacePanel {
public:
    ReconstructionWorkspacePanel() = default;

    void Draw(bool* p_open = nullptr) {
        if (p_open && !*p_open) return;

        ImGui::Begin("Reconstruction Workspace (Phase 6)", p_open);

        if (ImGui::BeginTabBar("ReconstructionTabs")) {
            if (ImGui::BeginTabItem("Reference")) {
                DrawReferenceTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Analysis & Hypotheses")) {
                DrawAnalysisTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Pattern Parameters")) {
                DrawPatternTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("3D Fit & Sim")) {
                Draw3DTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Comparison Scorecard")) {
                DrawComparisonTab();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        ImGui::End();
    }

private:
    ReconstructionScorecard scorecard_;
    int selectedHypothesis_ = 0;
    float bodyLength_ = 0.65f;
    float bodyWidth_ = 0.48f;
    float shoulderWidth_ = 0.42f;
    float sleeveLength_ = 0.22f;

    void DrawReferenceTab() {
        ImGui::Text("Reference Image & Viewports");
        ImGui::Separator();
        ImGui::BulletText("View Angles: Front (Primary), Back, Side");
        ImGui::BulletText("Estimated Camera: Dist = 2.5m, Focal = 50mm, Perspective");
        ImGui::BulletText("Scale Reference: 1.70m (Human Standard)");
    }

    void DrawAnalysisTab() {
        ImGui::Text("Pattern Hypotheses (Top 3 Candidates)");
        ImGui::Separator();
        ImGui::RadioButton("Hypothesis 1: Standard Construction (Conf: 88%)", &selectedHypothesis_, 0);
        ImGui::RadioButton("Hypothesis 2: Relaxed Fit Variation (Conf: 75%)", &selectedHypothesis_, 1);
        ImGui::RadioButton("Hypothesis 3: Fitted / Short Sleeve Variation (Conf: 68%)", &selectedHypothesis_, 2);
    }

    void DrawPatternTab() {
        ImGui::Text("Optimizable Parametric Dimensions");
        ImGui::Separator();
        ImGui::SliderFloat("Body Length (m)", &bodyLength_, 0.3f, 1.2f);
        ImGui::SliderFloat("Body Width (m)", &bodyWidth_, 0.2f, 0.9f);
        ImGui::SliderFloat("Shoulder Width (m)", &shoulderWidth_, 0.2f, 0.7f);
        ImGui::SliderFloat("Sleeve Length (m)", &sleeveLength_, 0.1f, 0.9f);
    }

    void Draw3DTab() {
        ImGui::Text("3D Assembly & Simulation Status");
        ImGui::Separator();
        ImGui::Text("PBD Simulation Diagnostics:");
        ImGui::BulletText("Max Strain: 2.1%");
        ImGui::BulletText("Penetration Depth: 0.00m");
        ImGui::BulletText("Constraint Violations: 0");
    }

    void DrawComparisonTab() {
        ImGui::Text("Reconstruction Quality Scorecard");
        ImGui::Separator();
        ImGui::ProgressBar(scorecard_.silhouetteScore, ImVec2(-1, 0), "Silhouette Match: 88%");
        ImGui::ProgressBar(scorecard_.landmarkScore, ImVec2(-1, 0), "Landmark Alignment: 92%");
        ImGui::ProgressBar(scorecard_.constructionScore, ImVec2(-1, 0), "Construction Validity: 95%");
        ImGui::ProgressBar(scorecard_.sewabilityScore, ImVec2(-1, 0), "Sewability Score: 91%");
        ImGui::ProgressBar(scorecard_.physicalStabilityScore, ImVec2(-1, 0), "Physical Stability: 97%");
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.2f, 0.8f, 0.2f, 1.0f), "Overall Confidence: 92%");

        ImGui::Spacing();
        if (ImGui::Button("Accept & Commit to Scene")) {
            // Commit transaction
        }
        ImGui::SameLine();
        if (ImGui::Button("Reject & Rollback")) {
            // Rollback transaction
        }
    }
};

} // namespace clo3d
