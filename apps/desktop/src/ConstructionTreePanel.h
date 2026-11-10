#pragma once
#include <imgui.h>
#include <string>
#include <vector>
#include "cpp/garment/GarmentOntology.h"

namespace clo3d {

class ConstructionTreePanel {
public:
    ConstructionTreePanel() = default;

    void render(GarmentType currentType, const ConstructionGraph& graph) { render(getGarmentTypeName(currentType), graph); }
    // typeLabel: the garment actually loaded (the simulation session's garment), not a fixed ontology type.
    void render(const std::string& typeLabel, const ConstructionGraph& graph) {
        ImGui::Begin("Garment Construction Tree");

        ImGui::Text("Garment Type: %s", typeLabel.c_str());
        ImGui::Separator();

        if (ImGui::TreeNode("Panels")) {
            for (const auto& panel : graph.panels) {
                ImGui::BulletText("%s", panel.c_str());
            }
            ImGui::TreePop();
        }

        if (ImGui::TreeNode("Semantic Components")) {
            for (const auto& [id, comp] : graph.components) {
                if (ImGui::TreeNode(id.c_str(), "%s (%s)", comp.name.c_str(), getComponentTypeName(comp.type).c_str())) {
                    ImGui::Text("Confidence: %.2f", comp.confidence);
                    if (!comp.parentComponentId.empty()) {
                        ImGui::Text("Parent Component: %s", comp.parentComponentId.c_str());
                    }
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }

        ImGui::End();
    }

private:
    std::string getGarmentTypeName(GarmentType type) const {
        switch (type) {
            case GarmentType::T_SHIRT: return "T-Shirt";
            case GarmentType::SHIRT:   return "Button-Down Shirt";
            case GarmentType::PANTS:   return "Pants";
            case GarmentType::SKIRT:   return "Skirt";
            case GarmentType::DRESS:   return "Dress";
            case GarmentType::HOODIE:  return "Hoodie";
            default: return "Unknown Garment";
        }
    }

    std::string getComponentTypeName(ComponentType type) const {
        switch (type) {
            case ComponentType::SLEEVE:    return "Sleeve";
            case ComponentType::COLLAR:    return "Collar";
            case ComponentType::CUFF:      return "Cuff";
            case ComponentType::POCKET:    return "Pocket";
            case ComponentType::WAISTBAND: return "Waistband";
            case ComponentType::HEM:       return "Hem";
            case ComponentType::PLACKET:   return "Placket";
            case ComponentType::HOOD:      return "Hood";
            default: return "Component";
        }
    }
};

} // namespace clo3d
