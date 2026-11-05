#ifndef CLO3D_GRADIENT_BUFFER_H
#define CLO3D_GRADIENT_BUFFER_H

#include <vector>
#include <string>
#include <unordered_map>
#include <cmath>

namespace clo3d {
namespace differentiable {

struct ParameterGradient {
    std::string parameterName;
    float value;
    float gradient;
    float accumulatedGradient;
};

class GradientBuffer {
public:
    void setGradient(const std::string& name, float val, float grad) {
        m_buffer[name] = { name, val, grad, grad };
    }

    void accumulateGradient(const std::string& name, float grad) {
        if (m_buffer.find(name) != m_buffer.end()) {
            m_buffer[name].accumulatedGradient += grad;
        }
    }

    void clear() {
        m_buffer.clear();
    }

    float getGradient(const std::string& name) const {
        auto it = m_buffer.find(name);
        if (it != m_buffer.end()) {
            return it->second.accumulatedGradient;
        }
        return 0.0f;
    }

    size_t size() const {
        return m_buffer.size();
    }

private:
    std::unordered_map<std::string, ParameterGradient> m_buffer;
};

} // namespace differentiable
} // namespace clo3d

#endif // CLO3D_GRADIENT_BUFFER_H
