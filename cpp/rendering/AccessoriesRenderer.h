#pragma once
// Draws worn accessories through the existing RenderPipeline (ACCESSORIES_ARCHITECTURE.md).
// It adds no new shader: parts use the footwear surface shader (FootwearShaders.h) via surface shader override,
// allowing finishes like metal, acetate, leather, and twill.
// Slots 200..289 are reserved for accessory parts; 295 for trackers.
#include "../accessories/AccessoryFactory.h"
#include "FootwearShaders.h"
#include "RenderPipeline.h"

namespace clo3d {

struct AccessoryDrawState {
    const std::vector<WornAccessory>* worn = nullptr;
    bool wireframe = false;
    bool showCollision = false;
    bool showTrackers = false;
    bool showTransparent = false; // draw transparent parts (e.g. lenses, gemstone) which render opaque
};

class AccessoriesRenderer {
public:
    void draw(RenderPipeline& pipeline, RenderFrame frame, const AccessoryDrawState& s) {
        if (!s.worn || s.worn->empty()) return;
        if (!shaderTried_) {
            shaderTried_ = true;
            shaderReady_ = ShaderManager::instance().registerShader("FootwearSurfaceShader", shaders::kSurfaceVertex, shaders::kFootwearFragment);
        }
        if (shaderReady_) pipeline.setSurfaceShaderOverride("FootwearSurfaceShader");
        drawAll(pipeline, frame, s);
        pipeline.setSurfaceShaderOverride(nullptr);
    }

    bool shaderReady() const { return shaderReady_; }

private:
    void setFinish(const AccessoryMaterial& m) {
        if (!shaderReady_) return;
        auto shader = ShaderManager::instance().getShader("FootwearSurfaceShader");
        if (!shader) return;
        PipelineStateCache::instance().setProgram(shader->getID());
        shader->setUniform1i("u_Finish", m.finish);
        shader->setUniform1f("u_BumpStrength", 0.0f);
        shader->setUniform1f("u_BumpScale", 1.0f);
    }

    void drawAll(RenderPipeline& pipeline, RenderFrame frame, const AccessoryDrawState& s) {
        int slot = kAccessorySlot;
        for (const WornAccessory& w : *s.worn) {
            if (!w.definition.visible || !w.assembly.ok) continue;
            for (const AccessoryPart& p : w.assembly.parts) {
                if (p.posed.indices.empty()) continue;
                const AccessoryMaterialSlot& mslot = p.material;
                const AccessoryMaterial& mat = AccessoryMaterials::get(mslot.material);
                // Unsupported transparent parts (lenses, crystals, gemstones) must remain safely hidden
                // from drawing: the current forward renderer lacks OIT/refraction and must not silently draw them opaque.
                if (!p.renderable || mat.transparent) continue;
                const Vec3 color = mslot.resolvedColor();

                FabricRenderMaterial m = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
                m.name = p.name.c_str();
                m.baseColor = color;
                m.roughness = mat.roughness;
                m.sheen = (mat.finish == 3) ? 0.35f : 0.0f;
                m.weaveType = 0;
                m.weaveScale = 1.0f;
                m.weaveStrength = 0.0f;
                m.metallic = mat.metallic;
                m.skinShading = false;
                m.enableTwoSided = true;

                frame.fabricMaterial = m;
                setFinish(mat);

                pipeline.drawMesh(slot++, frame, p.posed.vertices, p.posed.uvs, p.posed.indices, &p.posed.normals, s.wireframe);
                if (slot >= kAccessorySlotMax) slot = kAccessorySlot;
            }

            if (s.showTrackers && !w.assembly.trackers.empty()) {
                drawTrackerPoints(pipeline, frame, w.assembly.trackers, w.assembly.posedFrame);
            }
        }
    }

    void drawTrackerPoints(RenderPipeline& pipeline, RenderFrame frame, const std::vector<SurfaceTracker>& trackers, const Mat4& posedFrame) {
        trackerMesh_.vertices.clear();
        trackerMesh_.indices.clear();
        trackerMesh_.uvs.clear();
        trackerMesh_.normals.clear();
        const float radius = 0.0025f;
        for (const SurfaceTracker& t : trackers) {
            const Vec3 p = Vec3(posedFrame * Vec4(t.accessoryBind, 1.0f));
            const uint32_t b = static_cast<uint32_t>(trackerMesh_.vertices.size());
            const Vec3 d[6] = {{radius, 0, 0}, {-radius, 0, 0}, {0, radius, 0}, {0, -radius, 0}, {0, 0, radius}, {0, 0, -radius}};
            for (const Vec3& o : d) {
                trackerMesh_.vertices.push_back(p + o);
                trackerMesh_.normals.push_back(glm::normalize(o));
                trackerMesh_.uvs.push_back(Vec2(0.0f));
            }
            for (const auto& tri : {std::array<uint32_t, 3>{0, 2, 4}, {2, 1, 4}, {1, 3, 4}, {3, 0, 4}, {2, 0, 5}, {1, 2, 5}, {3, 1, 5}, {0, 3, 5}})
                trackerMesh_.indices.insert(trackerMesh_.indices.end(), {b + tri[0], b + tri[1], b + tri[2]});
        }
        FabricRenderMaterial mat = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
        mat.baseColor = Vec3(0.1f, 0.95f, 0.2f);
        mat.roughness = 0.5f;
        mat.skinShading = false;
        mat.enableTwoSided = true;
        frame.fabricMaterial = mat;
        AccessoryMaterial dummy{"tracker", "Tracker", mat.baseColor, 0.5f, 0.0f, 0, false};
        setFinish(dummy);
        pipeline.drawMesh(kTrackerSlot, frame, trackerMesh_.vertices, trackerMesh_.uvs, trackerMesh_.indices, &trackerMesh_.normals, false);
    }

    static constexpr int kAccessorySlot = 200;    // 200 .. 289: accessory part meshes
    static constexpr int kAccessorySlotMax = 290;
    static constexpr int kTrackerSlot = 295;

    bool shaderTried_ = false, shaderReady_ = false;
    GarmentMesh trackerMesh_;
};

} // namespace clo3d
