#pragma once
#include <glad/glad.h>
#include "PBRMaterial.h"
#include "LightingSystem.h"
#include "ClothRenderer.h"
#include "CharacterShaders.h"
#include "StudioPass.h"
#include <glm/gtc/type_ptr.hpp>
#include <map>
#include <memory>
#include <string>

namespace clo3d {

enum class RenderQualityLevel {
    FAST,
    PREVIEW,
    HIGH,
    FINAL
};

struct RenderSettings {
    RenderQualityLevel quality = RenderQualityLevel::PREVIEW;
    bool enableShadows = true;
    bool enableAO = true;
    bool enableAntiAliasing = true;
    bool enableWireframeOverlay = false;
    bool enableSeamHighlights = true;
    std::string toneMappingMode = "ACES";
    float exposure = 1.0f;
};

enum class SurfaceShadingMode { Cloth = 0, Skin = 1, Normals = 2, Flat = 3, Measure = 4 };

// Studio lighting for the character viewport (directions point TOWARD the light; colours are linear radiance).
struct ViewportLighting {
    Vec3 keyDirection = glm::normalize(Vec3(0.45f, 0.75f, 0.55f));
    Vec3 keyColor = Vec3(2.6f, 2.45f, 2.3f);
    Vec3 fillDirection = glm::normalize(Vec3(-0.6f, 0.25f, 0.35f));
    Vec3 fillColor = Vec3(0.55f, 0.62f, 0.75f);
    Vec3 skyColor = Vec3(0.28f, 0.31f, 0.36f);
    Vec3 groundColor = Vec3(0.10f, 0.09f, 0.08f);
    float rimStrength = 0.6f;
    float transmission = 0.25f;

    static ViewportLighting preset(int index) {
        ViewportLighting l;
        if (index == 1) {          // soft overcast: low contrast, strong ambient
            l.keyColor = Vec3(1.4f, 1.4f, 1.4f);
            l.fillColor = Vec3(0.8f, 0.82f, 0.86f);
            l.skyColor = Vec3(0.45f, 0.47f, 0.50f);
            l.rimStrength = 0.3f;
        } else if (index == 2) {   // back-lit rim: shows transmission and silhouette
            l.keyDirection = glm::normalize(Vec3(-0.3f, 0.5f, -0.8f));
            l.keyColor = Vec3(3.2f, 2.9f, 2.6f);
            l.fillColor = Vec3(0.35f, 0.4f, 0.5f);
            l.rimStrength = 1.0f;
            l.transmission = 0.6f;
        }
        return l;
    }
};

struct RenderFrame {
    int viewportWidth = 1280;
    int viewportHeight = 720;
    LightingSystem lighting;
    FabricRenderMaterial fabricMaterial;
    RenderSettings settings;
    uint32_t simulationRevision = 0;
    uint32_t materialRevision = 0;
    // Camera (world space, metres). Defaults reproduce a front view of a 1.75 m avatar.
    Mat4 view = glm::lookAt(Vec3(0.0f, 1.0f, 3.3f), Vec3(0.0f, 0.95f, 0.0f), Vec3(0.0f, 1.0f, 0.0f));
    Mat4 projection = glm::perspective(glm::radians(35.0f), 16.0f / 9.0f, 0.05f, 50.0f);
    Vec3 cameraPosition{0.0f, 1.0f, 3.3f};
    ViewportLighting viewportLighting;
    int shadingOverride = -1;   // -1: material decides (skin/cloth); otherwise a SurfaceShadingMode
    bool smoothSurface = false; // studio frames: draw this mesh as curved patches (cloth)
};

class RenderPipeline {
public:
    RenderPipeline() = default;
    ~RenderPipeline() { shutdown(); }

    bool initialize(int width, int height) {
        m_width = width;
        m_height = height;
        if (!ShaderManager::instance().registerShader("CharacterSurfaceShader", shaders::kSurfaceVertex, shaders::kSurfaceFragment)) return false;
        if (!ShaderManager::instance().registerShader("FloorShader", shaders::kFloorVertex, shaders::kFloorFragment)) return false;
        createFloor();
        return true;
    }

    // Draws a CPU mesh into the renderer slot `slot` (each slot keeps its own GPU buffers, so static index/UV data
    // is uploaded only when it changes). If normals are supplied they are used as-is; otherwise smooth area-weighted
    // normals are computed from the positions.
    void drawMesh(int slot, const RenderFrame& frame, const std::vector<Vec3>& positions, const std::vector<Vec2>& uvs,
                  const std::vector<uint32_t>& indices, const std::vector<Vec3>* normals = nullptr, bool wireframe = false) {
        ClothRenderer& r = renderer(slot);
        if (collecting_) {   // a slot's buffers are used again within the frame: what it holds has to be drawn first
            for (const Item& i : items_) if (i.renderer == &r) { flushStudio(); break; }
        }
        r.updateMeshData(positions, uvs, indices, normals);
        if (collecting_) items_.push_back({&r, frame, wireframe, m_surfaceShaderOverride});
        else drawWithFrame(r, frame, wireframe);
    }

    // Studio frames (StudioPass.h): between begin and end, drawMesh and drawFloor only collect what is drawn; the end
    // renders the shadow maps and then the frame, anti-aliased, into the viewport rectangle (window pixels, origin at the
    // bottom left). False: not available here, and drawing goes on directly as always.
    bool beginStudio(int x, int y, int width, int height, const Vec3& background) {
        if (width < 1 || height < 1 || !studio_.initialize()) return false;
        studioX_ = x; studioY_ = y; m_width = width; m_height = height;
        background_ = background;
        items_.clear();
        floor_ = false;
        targetOpen_ = false;
        collecting_ = true;
        return true;
    }
    void endStudio() {
        if (!collecting_) return;
        flushStudio();
        collecting_ = false;
        if (multisampled_) studio_.resolve(studioX_, studioY_);
        PipelineStateCache::instance().invalidate();
    }
    bool studioTessellates() const { return studio_.tessellation(); }

    // Legacy entry points (single slot) kept for existing callers.
    void executePasses(const RenderFrame& frame, const std::vector<Vec3>& positions, const std::vector<Vec2>& uvs, const std::vector<uint32_t>& indices) {
        drawMesh(0, frame, positions, uvs, indices);
    }

    void executePassesGPUZeroCopy(const RenderFrame& frame, GLuint posSSBO, GLuint normSSBO, size_t numIndices,
                                   const std::vector<Vec2>& uvs = {}, const std::vector<uint32_t>& indices = {}) {
        ClothRenderer& r = renderer(kGpuSlot);
        r.bindZeroCopySimulationBuffers(posSSBO, normSSBO, numIndices, uvs, indices);
        drawWithFrame(r, frame, false);
    }

    void drawFloor(const RenderFrame& frame, const Vec2& shadowCenter, float shadowRadius, const Vec3& backgroundSrgb) {
        if (collecting_) {
            floor_ = true;
            floorFrame_ = frame; floorCenter_ = shadowCenter; floorRadius_ = shadowRadius; floorBackground_ = backgroundSrgb;
            return;
        }
        auto shader = ShaderManager::instance().getShader("FloorShader");
        if (!shader || !m_floorVao) return;
        const Mat4 viewProj = frame.projection * frame.view;
        PipelineStateCache::instance().setProgram(shader->getID());
        shader->setUniformMatrix4("u_ViewProj", glm::value_ptr(viewProj));
        shader->setUniform2f("u_ShadowCenter", shadowCenter.x, shadowCenter.y);
        shader->setUniform1f("u_ShadowRadius", shadowRadius);
        shader->setUniform3f("u_Background", backgroundSrgb.x, backgroundSrgb.y, backgroundSrgb.z);
        shader->setUniform2f("u_Focus", shadowCenter.x, shadowCenter.y);
        studio_.apply(*shader, studioShading_);
        PipelineStateCache::instance().setCullFace(false);
        glBindVertexArray(m_floorVao);
        if (glDrawArrays) glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);
    }

    // Draws use this registered shader instead of the character surface shader until cleared (null). Same uniforms and vertex layout required.
    void setSurfaceShaderOverride(const char* name) { m_surfaceShaderOverride = name; }

    void shutdown() {
        for (auto& [slot, r] : m_renderers) if (r) r->cleanup();
        m_renderers.clear();
        studio_.release();
        if (m_floorVbo) { glDeleteBuffers(1, &m_floorVbo); m_floorVbo = 0; }
        if (m_floorVao) { glDeleteVertexArrays(1, &m_floorVao); m_floorVao = 0; }
    }

private:
    static constexpr int kGpuSlot = 1000;

    ClothRenderer& renderer(int slot) {
        auto& r = m_renderers[slot];
        if (!r) {
            r = std::make_unique<ClothRenderer>();
            // Capacity covers the imported avatar (~10k vertices / 58k indices) or a simulated garment.
            r->initialize(20000, 120000);
        }
        return *r;
    }

    struct Item { ClothRenderer* renderer; RenderFrame frame; bool wireframe; const char* shader; };

    // Draws what was collected. The maps hold the geometry of this batch only, so a frame is one batch unless a slot is reused.
    void flushStudio() {
        if (!targetOpen_) {
            multisampled_ = studio_.beginTarget(m_width, m_height);
            targetOpen_ = true;
            const int x = multisampled_ ? 0 : studioX_, y = multisampled_ ? 0 : studioY_;
            if (multisampled_) glDisable(0x0C11 /* GL_SCISSOR_TEST */);
            glViewport(x, y, m_width, m_height);
            glClearColor(background_.x, background_.y, background_.z, 1.0f);
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }
        if (items_.empty() && !floor_) return;
        Vec3 lo(1e9f), hi(-1e9f), key(0, 1, 0);
        for (const Item& i : items_) {
            if (i.renderer->indexCount() == 0) continue;
            lo = glm::min(lo, i.renderer->getBounds().minCorner);
            hi = glm::max(hi, i.renderer->getBounds().maxCorner);
            key = i.frame.viewportLighting.keyDirection;
        }
        if (lo.x > hi.x) { lo = Vec3(-1.0f); hi = Vec3(1.0f); }
        studio_.aim(lo, hi, key);
        studio_.renderMaps([&] { for (const Item& i : items_) i.renderer->drawGeometry(false); });
        const int x = multisampled_ ? 0 : studioX_, y = multisampled_ ? 0 : studioY_;
        glViewport(x, y, m_width, m_height);
        collecting_ = false;
        studioShading_ = true;
        if (floor_) { drawFloor(floorFrame_, floorCenter_, floorRadius_, floorBackground_); floor_ = false; }
        const char* active = m_surfaceShaderOverride;
        size_t smooth = 0;
        for (const Item& i : items_) if (i.frame.smoothSurface) smooth += i.renderer->indexCount() / 3;
        tessLevel_ = smooth > 24000 ? 2.0f : smooth > 9000 ? 3.0f : 4.0f;
        for (const Item& i : items_) {
            m_surfaceShaderOverride = i.shader;
            drawWithFrame(*i.renderer, i.frame, i.wireframe);
        }
        m_surfaceShaderOverride = active;
        studioShading_ = false;
        collecting_ = true;
        items_.clear();
    }

    void drawWithFrame(ClothRenderer& r, const RenderFrame& frame, bool wireframe) {
        // Curved patches only for shaded cloth: the wireframe and the normal view show the simulated triangles.
        const bool patches = studioShading_ && frame.smoothSurface && !wireframe && frame.shadingOverride < 0 && !m_surfaceShaderOverride && studio_.tessellation();
        auto shader = ShaderManager::instance().getShader(m_surfaceShaderOverride ? m_surfaceShaderOverride : patches ? "StudioSurface" : "CharacterSurfaceShader");
        if (!shader) return;
        const Mat4 model(1.0f);
        const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));
        const Mat4 viewProj = frame.projection * frame.view;
        const ViewportLighting& L = frame.viewportLighting;
        PipelineStateCache::instance().setProgram(shader->getID());
        shader->setUniformMatrix4("u_Model", glm::value_ptr(model));
        shader->setUniformMatrix4("u_ViewProj", glm::value_ptr(viewProj));
        shader->setUniformMatrix3("u_NormalMatrix", glm::value_ptr(normalMatrix));
        shader->setUniform3f("u_CameraPos", frame.cameraPosition.x, frame.cameraPosition.y, frame.cameraPosition.z);
        shader->setUniform3f("u_KeyDir", L.keyDirection.x, L.keyDirection.y, L.keyDirection.z);
        shader->setUniform3f("u_KeyColor", L.keyColor.x, L.keyColor.y, L.keyColor.z);
        shader->setUniform3f("u_FillDir", L.fillDirection.x, L.fillDirection.y, L.fillDirection.z);
        shader->setUniform3f("u_FillColor", L.fillColor.x, L.fillColor.y, L.fillColor.z);
        shader->setUniform3f("u_SkyColor", L.skyColor.x, L.skyColor.y, L.skyColor.z);
        shader->setUniform3f("u_GroundColor", L.groundColor.x, L.groundColor.y, L.groundColor.z);
        shader->setUniform1f("u_RimStrength", L.rimStrength);
        shader->setUniform1f("u_Transmission", L.transmission);
        shader->setUniform1f("u_Exposure", frame.settings.exposure);
        const int mode = frame.shadingOverride >= 0 ? frame.shadingOverride
                       : (frame.fabricMaterial.skinShading ? static_cast<int>(SurfaceShadingMode::Skin) : static_cast<int>(SurfaceShadingMode::Cloth));
        studio_.apply(*shader, studioShading_);
        if (patches) shader->setUniform1f("u_TessLevel", tessLevel_);
        r.draw(frame.fabricMaterial, *shader, mode, patches);
        if (wireframe && glPolygonMode && glPolygonOffset) {
            // Overlay: lines drawn slightly in front of the shaded surface.
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            FabricRenderMaterial wire = frame.fabricMaterial;
            wire.baseColor = Vec3(0.05f, 0.05f, 0.06f);
            wire.enableTwoSided = true;
            if (glDepthFunc) glDepthFunc(GL_LEQUAL);
            r.draw(wire, *shader, static_cast<int>(SurfaceShadingMode::Flat));
            if (glDepthFunc) glDepthFunc(GL_LESS);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        }
    }

    void createFloor() {
        const float s = 20.0f;
        const float verts[] = {-s, 0, -s, -s, 0, s, s, 0, s, -s, 0, -s, s, 0, s, s, 0, -s};
        glGenVertexArrays(1, &m_floorVao);
        glGenBuffers(1, &m_floorVbo);
        glBindVertexArray(m_floorVao);
        glBindBuffer(GL_ARRAY_BUFFER, m_floorVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glBindVertexArray(0);
    }

    int m_width = 1280;
    int m_height = 720;
    std::map<int, std::unique_ptr<ClothRenderer>> m_renderers;
    GLuint m_floorVao = 0;
    GLuint m_floorVbo = 0;
    const char* m_surfaceShaderOverride = nullptr;
    StudioPass studio_;
    std::vector<Item> items_;
    bool collecting_ = false, studioShading_ = false, targetOpen_ = false, multisampled_ = false, floor_ = false;
    int studioX_ = 0, studioY_ = 0;
    float tessLevel_ = 4.0f;
    Vec3 background_{0.0f}, floorBackground_{0.0f};
    RenderFrame floorFrame_;
    Vec2 floorCenter_{0.0f};
    float floorRadius_ = 0.0f;
};

} // namespace clo3d
