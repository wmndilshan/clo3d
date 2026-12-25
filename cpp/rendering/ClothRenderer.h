#pragma once
#include <glad/glad.h>
#include "../geometry/Math.h"
#include "PBRMaterial.h"
#include "ShaderManager.h"
#include "PipelineStateCache.h"
#include <vector>
#include <algorithm>

namespace clo3d {

struct AABB {
    Vec3 minCorner = Vec3(1e6f, 1e6f, 1e6f);
    Vec3 maxCorner = Vec3(-1e6f, -1e6f, -1e6f);

    void expand(const Vec3& p) {
        minCorner.x = std::min(minCorner.x, p.x);
        minCorner.y = std::min(minCorner.y, p.y);
        minCorner.z = std::min(minCorner.z, p.z);

        maxCorner.x = std::max(maxCorner.x, p.x);
        maxCorner.y = std::max(maxCorner.y, p.y);
        maxCorner.z = std::max(maxCorner.z, p.z);
    }
};

class ClothRenderer {
public:
    ClothRenderer() = default;
    ~ClothRenderer() { cleanup(); }

    void initialize(size_t maxVertices, size_t maxIndices) {
        m_maxVertices = maxVertices;
        m_maxIndices = maxIndices;

        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vboPos);
        glGenBuffers(1, &m_vboNorm);
        glGenBuffers(1, &m_vboUV);
        glGenBuffers(1, &m_ebo);

        glBindVertexArray(m_vao);

        // Position Attribute (Loc 0)
        glBindBuffer(GL_ARRAY_BUFFER, m_vboPos);
        glBufferData(GL_ARRAY_BUFFER, maxVertices * sizeof(Vec3), nullptr, GL_DYNAMIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), (void*)0);
        glEnableVertexAttribArray(0);

        // Normal Attribute (Loc 1)
        glBindBuffer(GL_ARRAY_BUFFER, m_vboNorm);
        glBufferData(GL_ARRAY_BUFFER, maxVertices * sizeof(Vec3), nullptr, GL_DYNAMIC_DRAW);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), (void*)0);
        glEnableVertexAttribArray(1);

        // UV Attribute (Loc 2)
        glBindBuffer(GL_ARRAY_BUFFER, m_vboUV);
        glBufferData(GL_ARRAY_BUFFER, maxVertices * sizeof(Vec2), nullptr, GL_STATIC_DRAW);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vec2), (void*)0);
        glEnableVertexAttribArray(2);

        // EBO
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, maxIndices * sizeof(uint32_t), nullptr, GL_STATIC_DRAW);

        glBindVertexArray(0);
        m_initialized = true;
    }

    // Direct Zero-Copy stream from GPU simulation & normal SSBOs
    void bindZeroCopySimulationBuffers(GLuint posSSBO, GLuint normSSBO, size_t numIndices,
                                       const std::vector<Vec2>& uvs = {},
                                       const std::vector<uint32_t>& indices = {}) {
        if (!m_initialized) return;
        m_numIndices = numIndices;
        m_zeroCopyBound = true;
        m_cachedIndices.clear();

        glBindVertexArray(m_vao);

        // Position Attribute (Loc 0) -> SSBO Binding 0 (stride = 16 bytes Vec4)
        glBindBuffer(GL_ARRAY_BUFFER, posSSBO);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vec4), (void*)0);
        glEnableVertexAttribArray(0);

        // Normal Attribute (Loc 1) -> SSBO Binding 10 (stride = 16 bytes Vec4)
        glBindBuffer(GL_ARRAY_BUFFER, normSSBO);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vec4), (void*)0);
        glEnableVertexAttribArray(1);

        if (!uvs.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, m_vboUV);
            glBufferSubData(GL_ARRAY_BUFFER, 0, uvs.size() * sizeof(Vec2), uvs.data());
        }

        if (!indices.empty()) {
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
            glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, indices.size() * sizeof(uint32_t), indices.data());
        }

        glBindVertexArray(0);
    }

    void updateMeshData(const std::vector<Vec3>& positions, const std::vector<Vec2>& uvs, const std::vector<uint32_t>& indices,
                        const std::vector<Vec3>* normals = nullptr) {
        if (!m_initialized) return;
        if (positions.size() > m_maxVertices || indices.size() > m_maxIndices) return;   // never overrun the buffers
        // A GPU zero-copy bind may have re-pointed attributes 0/1 at simulation SSBOs; restore this renderer's VBOs.
        if (m_zeroCopyBound) restoreOwnedAttributes();
        m_numIndices = indices.size();
        m_numVertices = positions.size();

        // Calculate bounding box for frustum/cloth culling
        m_bounds = AABB();
        for (const auto& p : positions) {
            m_bounds.expand(p);
        }

        // Buffer orphaning for zero-stall dynamic updates
        glBindBuffer(GL_ARRAY_BUFFER, m_vboPos);
        glBufferData(GL_ARRAY_BUFFER, m_maxVertices * sizeof(Vec3), nullptr, GL_DYNAMIC_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, positions.size() * sizeof(Vec3), positions.data());

        // Topology and UVs are static for both the avatar and garments: upload only when they change.
        if (uvs != m_cachedUVs && uvs.size() <= m_maxVertices) {
            glBindBuffer(GL_ARRAY_BUFFER, m_vboUV);
            glBufferSubData(GL_ARRAY_BUFFER, 0, uvs.size() * sizeof(Vec2), uvs.data());
            m_cachedUVs = uvs;
        }
        if (indices != m_cachedIndices) {
            glBindVertexArray(m_vao);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
            glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, indices.size() * sizeof(uint32_t), indices.data());
            glBindVertexArray(0);
            m_cachedIndices = indices;
        }

        if (normals && normals->size() == positions.size()) {
            glBindBuffer(GL_ARRAY_BUFFER, m_vboNorm);
            glBufferSubData(GL_ARRAY_BUFFER, 0, normals->size() * sizeof(Vec3), normals->data());
        } else {
            computeNormals(positions, indices);
        }
    }

    bool isVisibleInViewport() const {
        // Basic Viewport AABB check
        return m_bounds.maxCorner.x >= -10.0f && m_bounds.minCorner.x <= 10.0f;
    }

    // shadingMode: value for the u_Mode uniform (-1: derive skin/cloth from the material).
    // patches: the shader has tessellation stages (three control points per triangle).
    void draw(const FabricRenderMaterial& mat, ShaderProgram& shader, int shadingMode = -1, bool patches = false) {
        if (!m_initialized || m_numIndices == 0 || !isVisibleInViewport()) return;

        PipelineStateCache::instance().setProgram(shader.getID());
        shader.setUniform3f("u_BaseColor", mat.baseColor.x, mat.baseColor.y, mat.baseColor.z);
        shader.setUniform1f("u_Roughness", mat.roughness);
        shader.setUniform1f("u_Metallic", mat.metallic);
        shader.setUniform1f("u_Sheen", mat.sheen);
        shader.setUniform1f("u_WeaveScale", mat.weaveScale);
        shader.setUniform1f("u_WeaveStrength", mat.weaveStrength);
        shader.setUniform1i("u_WeaveType", mat.weaveType);
        shader.setUniform1i("u_SareeMode", mat.saree ? 1 : 0);
        shader.setUniform1i("u_ClothPattern", mat.clothPattern);
        shader.setUniform3f("u_ClothPatternColor", mat.clothPatternColor.x, mat.clothPatternColor.y, mat.clothPatternColor.z);
        shader.setUniform3f("u_ClothPatternParams", mat.clothPatternParams.x, mat.clothPatternParams.y, mat.clothPatternParams.z);
        shader.setUniform1f("u_FoldShading", mat.foldShading);
        shader.setUniform1i("u_HasTexture", mat.textureId != 0 ? 1 : 0);
        if (mat.textureId != 0) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, mat.textureId);
            shader.setUniform1i("u_FabricTexture", 0);
            shader.setUniform2f("u_TextureXform", mat.textureScaleM, mat.textureRotationRad);
        }
        if (mat.saree) {
            const SareeDesign& d = *mat.saree;
            shader.setUniform1i("u_SareeFamily", static_cast<int>(d.family));
            shader.setUniform4f("u_SareeLayout", d.length, d.width, d.palluStart, d.tuckedTopUntil);
            shader.setUniform3f("u_SareeBody", d.bodyColor.x, d.bodyColor.y, d.bodyColor.z);
            shader.setUniform3f("u_SareeSecondary", d.secondaryColor.x, d.secondaryColor.y, d.secondaryColor.z);
            shader.setUniform3f("u_SareeBorder", d.borderColor.x, d.borderColor.y, d.borderColor.z);
            shader.setUniform3f("u_SareePallu", d.palluColor.x, d.palluColor.y, d.palluColor.z);
            shader.setUniform3f("u_SareeZari", d.zariColor.x, d.zariColor.y, d.zariColor.z);
            shader.setUniform4f("u_SareeWidths", d.borderWidth, d.innerBorderWidth, d.innerBorderGap, d.palluEndBorder);
            shader.setUniform4f("u_SareeMotif", d.motifScale, d.motifSpacing, d.zari, static_cast<float>(d.seed % 997u));
            shader.setUniform4f("u_SareeOptions", static_cast<float>(d.pallu), static_cast<float>(d.symmetry), d.showBorders ? 1.0f : 0.0f, d.showMotifs ? 1.0f : 0.0f);
        }
        shader.setUniform1f("u_SkinMode", mat.skinShading ? 1.0f : 0.0f);
        shader.setUniform1i("u_Mode", shadingMode >= 0 ? shadingMode : (mat.skinShading ? 1 : 0));

        PipelineStateCache::instance().setCullFace(!mat.enableTwoSided);

        glMemoryBarrier(GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT | GL_ELEMENT_ARRAY_BARRIER_BIT);

        drawGeometry(patches);
    }

    // The triangles alone, with whatever program is bound (depth passes).
    void drawGeometry(bool patches) const {
        if (!m_initialized || m_numIndices == 0) return;
        glBindVertexArray(m_vao);
        if (patches) glPatchParameteri(GL_PATCH_VERTICES, 3);
        glDrawElements(patches ? GL_PATCHES : GL_TRIANGLES, static_cast<GLsizei>(m_numIndices), GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
    }
    size_t indexCount() const { return m_numIndices; }

    const AABB& getBounds() const { return m_bounds; }

    void cleanup() {
        if (m_vao) glDeleteVertexArrays(1, &m_vao);
        if (m_vboPos) glDeleteBuffers(1, &m_vboPos);
        if (m_vboNorm) glDeleteBuffers(1, &m_vboNorm);
        if (m_vboUV) glDeleteBuffers(1, &m_vboUV);
        if (m_ebo) glDeleteBuffers(1, &m_ebo);
        m_initialized = false;
    }

private:
    GLuint m_vao = 0;
    GLuint m_vboPos = 0;
    GLuint m_vboNorm = 0;
    GLuint m_vboUV = 0;
    GLuint m_ebo = 0;
    size_t m_maxVertices = 0;
    size_t m_maxIndices = 0;
    size_t m_numVertices = 0;
    size_t m_numIndices = 0;
    bool m_initialized = false;
    bool m_zeroCopyBound = false;
    AABB m_bounds;
    std::vector<uint32_t> m_cachedIndices;
    std::vector<Vec2> m_cachedUVs;

    void restoreOwnedAttributes() {
        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vboPos);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), (void*)0);
        glBindBuffer(GL_ARRAY_BUFFER, m_vboNorm);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), (void*)0);
        glBindVertexArray(0);
        m_zeroCopyBound = false;
    }

    void computeNormals(const std::vector<Vec3>& positions, const std::vector<uint32_t>& indices) {
        std::vector<Vec3> normals(positions.size(), Vec3(0.0f, 0.0f, 0.0f));
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            uint32_t i0 = indices[i];
            uint32_t i1 = indices[i + 1];
            uint32_t i2 = indices[i + 2];
            Vec3 v0 = positions[i0];
            Vec3 v1 = positions[i1];
            Vec3 v2 = positions[i2];

            Vec3 e1 = v1 - v0;
            Vec3 e2 = v2 - v0;
            Vec3 n = glm::cross(e1, e2);

            normals[i0] += n;
            normals[i1] += n;
            normals[i2] += n;
        }

        for (auto& n : normals) {
            if (glm::length(n) > 1e-6f) n = glm::normalize(n);
        }

        glBindBuffer(GL_ARRAY_BUFFER, m_vboNorm);
        glBufferSubData(GL_ARRAY_BUFFER, 0, normals.size() * sizeof(Vec3), normals.data());
    }
};

} // namespace clo3d
