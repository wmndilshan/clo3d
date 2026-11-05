#pragma once
#include <glad/glad.h>
#include "../geometry/Math.h"
#include "../geometry/Mesh.h"
#include "XPBDConstraints.h"
#include "BodyBVH.h"
#include <vector>
#include <string>
#include <iostream>

namespace clo3d {

class GPUClothSolver {
public:
    bool initialize(size_t numParticles) {
        m_numParticles = numParticles;
        if (!gladLoadGL()) return false;

        // Check OpenGL Compute Shader support (OpenGL 4.3+)
        GLint computeSupported = 0;
        glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_COUNT[0], &computeSupported);
        if (computeSupported <= 0) {
            std::cout << "[GPUClothSolver] OpenGL Compute Shaders not supported. Falling back to CPU." << std::endl;
            m_gpuAvailable = false;
            return false;
        }

        // Generate SSBO Buffers
        glGenBuffers(1, &m_ssboPositions);
        glGenBuffers(1, &m_ssboPrevPositions);
        glGenBuffers(1, &m_ssboVelocities);
        glGenBuffers(1, &m_ssboInvMasses);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPositions);
        glBufferData(GL_SHADER_STORAGE_BUFFER, numParticles * sizeof(Vec3), nullptr, GL_DYNAMIC_DRAW);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPrevPositions);
        glBufferData(GL_SHADER_STORAGE_BUFFER, numParticles * sizeof(Vec3), nullptr, GL_DYNAMIC_DRAW);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboVelocities);
        glBufferData(GL_SHADER_STORAGE_BUFFER, numParticles * sizeof(Vec3), nullptr, GL_DYNAMIC_DRAW);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboInvMasses);
        glBufferData(GL_SHADER_STORAGE_BUFFER, numParticles * sizeof(float), nullptr, GL_STATIC_DRAW);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        m_gpuAvailable = true;
        return true;
    }

    void uploadData(const std::vector<Vec3>& pos, const std::vector<float>& invMass) {
        if (!m_gpuAvailable) return;
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPositions);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, pos.size() * sizeof(Vec3), pos.data());

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPrevPositions);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, pos.size() * sizeof(Vec3), pos.data());

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboInvMasses);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, invMass.size() * sizeof(float), invMass.data());

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    }

    void downloadPositions(std::vector<Vec3>& outPositions) {
        if (!m_gpuAvailable) return;
        outPositions.resize(m_numParticles);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPositions);
        glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, m_numParticles * sizeof(Vec3), outPositions.data());
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    }

    bool isGPUAvailable() const { return m_gpuAvailable; }

    void shutdown() {
        if (m_ssboPositions) glDeleteBuffers(1, &m_ssboPositions);
        if (m_ssboPrevPositions) glDeleteBuffers(1, &m_ssboPrevPositions);
        if (m_ssboVelocities) glDeleteBuffers(1, &m_ssboVelocities);
        if (m_ssboInvMasses) glDeleteBuffers(1, &m_ssboInvMasses);
        m_gpuAvailable = false;
    }

private:
    size_t m_numParticles = 0;
    bool m_gpuAvailable = false;
    GLuint m_ssboPositions = 0;
    GLuint m_ssboPrevPositions = 0;
    GLuint m_ssboVelocities = 0;
    GLuint m_ssboInvMasses = 0;
};

} // namespace clo3d
