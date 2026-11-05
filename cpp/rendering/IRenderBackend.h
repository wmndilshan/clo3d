#pragma once
#include <string>

namespace clo3d {

enum class RenderBackendType {
    OPENGL,
    VULKAN_STUB,
    METAL_STUB
};

class IRenderBackend {
public:
    virtual ~IRenderBackend() = default;
    virtual bool initialize(int width, int height) = 0;
    virtual void resizeViewport(int width, int height) = 0;
    virtual void clear(float r, float g, float b, float a) = 0;
    virtual RenderBackendType getBackendType() const = 0;
    virtual std::string getGPUInfo() const = 0;
    virtual void shutdown() = 0;
};

} // namespace clo3d
