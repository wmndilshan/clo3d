#pragma once
#include "IRenderBackend.h"
#include <glad/glad.h>
#include <iostream>

namespace clo3d {

class OpenGLBackend : public IRenderBackend {
public:
    bool initialize(int width, int height) override {
        m_width = width;
        m_height = height;
        if (!gladLoadGL()) {
            std::cerr << "[OpenGLBackend] Failed to initialize GLAD." << std::endl;
            return false;
        }

        glViewport(0, 0, width, height);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        return true;
    }

    void resizeViewport(int width, int height) override {
        m_width = width;
        m_height = height;
        glViewport(0, 0, width, height);
    }

    void clear(float r, float g, float b, float a) override {
        glClearColor(r, g, b, a);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    RenderBackendType getBackendType() const override {
        return RenderBackendType::OPENGL;
    }

    std::string getGPUInfo() const override {
        const char* vendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
        const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        std::string info = std::string(vendor ? vendor : "Unknown") + " - " +
                           std::string(renderer ? renderer : "Unknown") + " (OpenGL " +
                           std::string(version ? version : "Unknown") + ")";
        return info;
    }

    void shutdown() override {
        // Cleanup GL state if necessary
    }

private:
    int m_width = 1280;
    int m_height = 720;
};

} // namespace clo3d
