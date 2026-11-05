#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>

namespace clo3d {

struct ParameterBounds {
    float minVal = 0.5f;
    float maxVal = 2.5f;
    float defaultVal = 1.75f;
    std::string unit = "m";
};

class AvatarParameterRegistry {
public:
    static AvatarParameterRegistry& instance() {
        static AvatarParameterRegistry inst;
        return inst;
    }

    const ParameterBounds* getBounds(const std::string& paramName) const {
        auto it = m_registry.find(paramName);
        return it != m_registry.end() ? &it->second : nullptr;
    }

    float clampValue(const std::string& paramName, float val) const {
        const auto* b = getBounds(paramName);
        if (!b) return val;
        return std::max(b->minVal, std::min(b->maxVal, val));
    }

private:
    AvatarParameterRegistry() {
        m_registry["height"] = { 1.40f, 2.10f, 1.75f, "m" };
        m_registry["shoulder_width"] = { 0.30f, 0.65f, 0.45f, "m" };
        m_registry["chest"] = { 0.70f, 1.40f, 0.95f, "m" };
        m_registry["waist"] = { 0.55f, 1.30f, 0.78f, "m" };
        m_registry["hip"] = { 0.75f, 1.45f, 0.98f, "m" };
        m_registry["arm_length"] = { 0.45f, 0.85f, 0.62f, "m" };
        m_registry["leg_length"] = { 0.65f, 1.20f, 0.88f, "m" };
    }

    std::unordered_map<std::string, ParameterBounds> m_registry;
};

} // namespace clo3d
