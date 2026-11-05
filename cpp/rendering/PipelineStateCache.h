#pragma once
#include <glad/glad.h>
#include <unordered_map>
#include <string>

namespace clo3d {

struct DirtyStateFlags {
    bool patternDirty = false;
    bool sewingDirty = false;
    bool meshDirty = false;
    bool simulationDirty = false;
    bool materialDirty = false;
    bool lightingDirty = false;
    bool renderDirty = false;

    void reset() {
        patternDirty = false;
        sewingDirty = false;
        meshDirty = false;
        simulationDirty = false;
        materialDirty = false;
        lightingDirty = false;
        renderDirty = false;
    }
};

class PipelineStateCache {
public:
    static PipelineStateCache& instance() {
        static PipelineStateCache inst;
        return inst;
    }

    void setProgram(GLuint program) {
        if (m_currentProgram != program) {
            glUseProgram(program);
            m_currentProgram = program;
        }
    }

    void setDepthTest(bool enable) {
        if (m_depthTestEnabled != enable) {
            if (enable) glEnable(GL_DEPTH_TEST);
            else glDisable(GL_DEPTH_TEST);
            m_depthTestEnabled = enable;
        }
    }

    void setCullFace(bool enable) {
        if (m_cullFaceEnabled != enable) {
            if (enable) glEnable(GL_CULL_FACE);
            else glDisable(GL_CULL_FACE);
            m_cullFaceEnabled = enable;
        }
    }

    void setViewport(int x, int y, int w, int h) {
        if (m_vpX != x || m_vpY != y || m_vpW != w || m_vpH != h) {
            glViewport(x, y, w, h);
            m_vpX = x; m_vpY = y; m_vpW = w; m_vpH = h;
        }
    }

    // Forget cached GL state; call after other code (e.g. the UI renderer) may have changed it.
    void invalidate() {
        m_currentProgram = 0;
        glUseProgram(0);
        glDisable(GL_CULL_FACE);
        m_cullFaceEnabled = false;
        m_depthTestEnabled = false;
        m_vpX = m_vpY = m_vpW = m_vpH = -1;
    }

    DirtyStateFlags& getDirtyFlags() { return m_dirtyFlags; }

private:
    PipelineStateCache() = default;
    GLuint m_currentProgram = 0;
    bool m_depthTestEnabled = false;
    bool m_cullFaceEnabled = false;
    int m_vpX = -1, m_vpY = -1, m_vpW = -1, m_vpH = -1;
    DirtyStateFlags m_dirtyFlags;
};

} // namespace clo3d
