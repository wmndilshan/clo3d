#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>

namespace clo3d {

enum class GarmentFamily {
    UPPER_BODY,
    LOWER_BODY,
    FULL_BODY
};

enum class GarmentType {
    T_SHIRT,
    SHIRT,
    BLOUSE,
    HOODIE,
    SWEATER,
    JACKET,
    COAT,
    TOP,
    PANTS,
    SHORTS,
    SKIRT,
    DRESS,
    JUMPSUIT,
    OVERALL,
    UNKNOWN
};

enum class SemanticEdgeType {
    SHOULDER,
    ARMHOLE,
    SIDE,
    HEM,
    NECKLINE,
    SLEEVE_CAP,
    SLEEVE_SEAM,
    WAIST,
    INSEAM,
    OUTSEAM,
    RISE,
    CUFF,
    COLLAR,
    PLACKET,
    POCKET,
    HOOD,
    INTERNAL,
    UNKNOWN
};

enum class ComponentType {
    SLEEVE,
    COLLAR,
    CUFF,
    POCKET,
    WAISTBAND,
    HEM,
    PLACKET,
    HOOD,
    CLOSURE,
    DART,
    PLEAT,
    YOKE
};

struct ComponentSpecification {
    std::string id;
    ComponentType type;
    std::string name;
    float confidence{1.0f};
    std::vector<std::string> panelReferences;
    std::vector<std::string> edgeReferences;
    std::string parentComponentId;
};

struct ConstructionGraph {
    std::vector<std::string> panels;
    std::unordered_map<std::string, ComponentSpecification> components;
    std::unordered_map<std::string, std::vector<std::string>> dependencies;

    void addComponent(const ComponentSpecification& comp, const std::string& parentId = "") {
        components[comp.id] = comp;
        if (!parentId.empty()) {
            components[comp.id].parentComponentId = parentId;
            dependencies[parentId].push_back(comp.id);
        }
    }
};

} // namespace clo3d
