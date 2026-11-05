#pragma once
#include <glad/glad.h>
#include <imgui.h>
#include "../geometry/Math.h"
#include "../garment/Garment.h"
#include <vector>

namespace clo3d {

class PatternEditor {
public:
    Vec2 panOffset{0.0f, 0.0f};
    float zoomLevel = 1.0f;
    int selectedPanelIdx = -1;
    int selectedControlPtIdx = -1;
    bool showGrid = true;
    bool showSeamAllowance = true;

    int currentToolMode = 0; // 0=SELECT, 1=ADD_PANEL, 2=ADD_DART, 3=ADD_PLEAT, 4=ADD_NOTCH

    void render(Garment& activeGarment) {
        ImGui::Begin("2D Pattern View");
        ImGui::Text("Pan: Drag Right Mouse | Zoom: Scroll");
        ImGui::Checkbox("Show Grid", &showGrid);
        ImGui::SameLine();
        ImGui::Checkbox("Seam Allowance", &showSeamAllowance);

        ImGui::Separator();
        ImGui::Text("CAD Tools:");
        ImGui::RadioButton("Select / Move", &currentToolMode, 0); ImGui::SameLine();
        ImGui::RadioButton("+ Panel", &currentToolMode, 1); ImGui::SameLine();
        ImGui::RadioButton("+ Dart", &currentToolMode, 2); ImGui::SameLine();
        ImGui::RadioButton("+ Pleat", &currentToolMode, 3); ImGui::SameLine();
        ImGui::RadioButton("+ Notch", &currentToolMode, 4);

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImVec2 canvasPos = ImGui::GetCursorScreenPos();
        ImVec2 canvasSize = ImGui::GetContentRegionAvail();

        // Canvas Background & Grid
        drawList->AddRectFilled(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y), IM_COL32(25, 28, 35, 255));
        if (showGrid) {
            float gridSpacing = 50.0f * zoomLevel;
            for (float x = fmodf(panOffset.x, gridSpacing); x < canvasSize.x; x += gridSpacing) {
                drawList->AddLine(ImVec2(canvasPos.x + x, canvasPos.y), ImVec2(canvasPos.x + x, canvasPos.y + canvasSize.y), IM_COL32(40, 45, 55, 255));
            }
            for (float y = fmodf(panOffset.y, gridSpacing); y < canvasSize.y; y += gridSpacing) {
                drawList->AddLine(ImVec2(canvasPos.x, canvasPos.y + y), ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + y), IM_COL32(40, 45, 55, 255));
            }
        }

        // Handle Canvas Dragging / Panning
        if (ImGui::IsWindowHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
            ImVec2 delta = ImGui::GetIO().MouseDelta;
            panOffset.x += delta.x;
            panOffset.y += delta.y;
        }

        // Render 2D Panels
        ImVec2 center(canvasPos.x + canvasSize.x * 0.5f + panOffset.x, canvasPos.y + canvasSize.y * 0.5f + panOffset.y);

        for (size_t pIdx = 0; pIdx < activeGarment.panels.size(); ++pIdx) {
            auto& panel = activeGarment.panels[pIdx];
            bool isSelected = (static_cast<int>(pIdx) == selectedPanelIdx);
            ImU32 col = isSelected ? IM_COL32(255, 180, 50, 255) : IM_COL32(100, 180, 240, 255);

            std::vector<ImVec2> screenPts;
            for (const auto& pt : panel.boundary.points) {
                screenPts.push_back(ImVec2(center.x + pt.x * 300.0f * zoomLevel, center.y - pt.y * 300.0f * zoomLevel));
            }

            for (size_t i = 0; i < screenPts.size(); ++i) {
                size_t next = (i + 1) % screenPts.size();
                drawList->AddLine(screenPts[i], screenPts[next], col, isSelected ? 3.0f : 1.5f);
                drawList->AddCircleFilled(screenPts[i], 4.0f, IM_COL32(240, 240, 240, 255));
            }

            // Click to select panel
            if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !screenPts.empty()) {
                ImVec2 mousePos = ImGui::GetMousePos();
                if (mousePos.x >= screenPts[0].x - 40.0f && mousePos.x <= screenPts[0].x + 40.0f &&
                    mousePos.y >= screenPts[0].y - 40.0f && mousePos.y <= screenPts[0].y + 40.0f) {
                    selectedPanelIdx = static_cast<int>(pIdx);
                }
            }
        }

        ImGui::End();
    }
};

} // namespace clo3d
