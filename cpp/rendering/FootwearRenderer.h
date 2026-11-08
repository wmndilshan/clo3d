#pragma once
// Draws footwear through the existing RenderPipeline (FOOTWEAR_MATERIALS_AND_RENDERING.md). It adds no shader and changes no
// existing one: every region is a mesh in its own renderer slot with its own material for the cloth shading model. The skin
// shader is not used. Slots 100 and up are reserved for footwear; ViewportRenderer uses 0..22.
#include "../footwear/FootwearBuildJob.h"
#include "FootwearShaders.h"
#include "RenderPipeline.h"

namespace clo3d {

struct FootwearDrawState {
    const FootwearAssembly* assembly = nullptr;
    const FootwearDefinition* definition = nullptr;
    const SockBuild* sock = nullptr;
    const GarmentMesh* sockCloth = nullptr;       // current cloth surface
    bool showLeft = true, showRight = true, wireframe = false;
    bool showSole = true;
    const std::vector<Vec3>* collisionMarkers = nullptr;   // positions flagged by FootwearCollision (drawn red)
    const std::vector<Vec3>* measureMarkers = nullptr;     // measurement landmarks (drawn green)
};

class FootwearRenderer {
public:
    void draw(RenderPipeline& pipeline, RenderFrame frame, const FootwearDrawState& s) {
        if (!s.definition) return;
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
    void setFinish(const FootwearRenderMaterial& m) {
        if (!shaderReady_) return;
        auto shader = ShaderManager::instance().getShader("FootwearSurfaceShader");
        if (!shader) return;
        PipelineStateCache::instance().setProgram(shader->getID());
        shader->setUniform1i("u_Finish", static_cast<int>(m.finish));
        shader->setUniform1f("u_BumpStrength", m.bumpStrength);
        shader->setUniform1f("u_BumpScale", m.bumpScaleMm);
    }

    void drawAll(RenderPipeline& pipeline, RenderFrame frame, const FootwearDrawState& s) {
        if (s.sock && s.sockCloth && !s.sockCloth->vertices.empty()) drawSock(pipeline, frame, s);
        if (s.assembly && s.assembly->ok) {
            for (FootSide side : kFootSides) {
                if (side == FootSide::Left ? !s.showLeft : !s.showRight) continue;
                const FootwearFootBuild& f = s.assembly->foot(side);
                for (const FootwearPart& p : f.parts) {
                    if (p.posed.indices.empty()) continue;
                    if (!s.showSole && footwearRegionIsSole(p.region)) continue;
                    const FootwearRenderMaterial mat = s.definition->slot(p.region).resolve();
                    frame.fabricMaterial = toFabricRenderMaterial(mat, footwearRegionName(p.region));
                    setFinish(mat);
                    const int slot = kFootSlot + static_cast<int>(side) * kFootwearRegionCount + static_cast<int>(p.region);
                    pipeline.drawMesh(slot, frame, p.posed.vertices, p.posed.uvs, p.posed.indices, &p.posed.normals, s.wireframe && !p.renderOnly());
                }
            }
        }
        drawMarkers(pipeline, frame, s.collisionMarkers, Vec3(0.95f, 0.10f, 0.08f), kMarkerSlot, 0.0026f);
        drawMarkers(pipeline, frame, s.measureMarkers, Vec3(0.10f, 0.95f, 0.45f), kMarkerSlot + 1, 0.0035f);
    }

    static constexpr int kFootSlot = 100;     // 100 .. 131: per side and region
    static constexpr int kSockSlot = 140;     // 140 .. 149: per side and sock region
    static constexpr int kSockDetailSlot = 150;
    static constexpr int kMarkerSlot = 155;
    static constexpr float kSockDisplayLift = 0.0030f;

    void drawSock(RenderPipeline& pipeline, RenderFrame frame, const FootwearDrawState& s) {
        const SockDesign& d = s.definition->sockDesign;
        // Display copy with the sewn pairs welded: each panel has its own normal at a seam, so lifting them separately opens the seam and shows skin.
        display_ = *s.sockCloth;
        for (int pass = 0; pass < 2; ++pass)
            for (const SewingPair& p : s.sock->sewn.sewing) {
                if (p.a >= display_.vertices.size() || p.b >= display_.vertices.size()) continue;
                const Vec3 m = 0.5f * (display_.vertices[p.a] + display_.vertices[p.b]);
                display_.vertices[p.a] = display_.vertices[p.b] = m;
                const Vec3 n = display_.normals[p.a] + display_.normals[p.b];
                display_.normals[p.a] = display_.normals[p.b] = n;
            }
        for (Vec3& n : display_.normals) { const float l = glm::length(n); n = l > 1e-6f ? n / l : Vec3(0.0f, 1.0f, 0.0f); }
        const GarmentMesh& cloth = display_;
        for (FootSide side : kFootSides) {
            if (side == FootSide::Left ? !s.showLeft : !s.showRight) continue;
            for (int r = 0; r < kSockRegionCount; ++r) {
                const SockRenderRegion& rr = s.sock->renderRegions[static_cast<size_t>(side)][r];
                if (rr.empty()) continue;
                FootwearRenderMaterial m = FootwearMaterials::get(d.material).render;
                m.roughness = std::clamp(m.roughness + d.roughnessOffset, 0.05f, 1.0f);
                m.weaveScaleMm *= d.textureScale;
                m.color = d.color;
                switch (static_cast<SockRegion>(r)) {
                    case SockRegion::Cuff:   // ribbing: a coarser, stronger wale pattern on the firmer band
                        m.weaveScaleMm *= 2.6f;
                        m.weaveStrength = std::min(1.0f, m.weaveStrength * 3.2f);
                        break;
                    case SockRegion::Heel: case SockRegion::Toe:
                        m.color = d.heelToeColor;
                        m.weaveStrength *= 1.3f;
                        break;
                    case SockRegion::Stripe:
                        m.color = d.stripeColor;
                        break;
                    default: break;
                }
                frame.fabricMaterial = toFabricRenderMaterial(m, "Sock");
                setFinish(m);
                // Display positions: on the cloth, lifted along its normal. The sock's physical offset (about its thickness) is smaller than
                // the avatar's coarse facets, so an unlifted surface shows skin through it. Render state only: the solver never sees this.
                regionMesh_.vertices.resize(rr.vertices.size());
                regionMesh_.normals.resize(rr.vertices.size());
                regionMesh_.uvs.resize(rr.vertices.size());
                for (size_t i = 0; i < rr.vertices.size(); ++i) {
                    const SockRenderRegion::Vertex& v = rr.vertices[i];
                    const Vec3 n = glm::normalize(cloth.normals[v.a] + (cloth.normals[v.b] - cloth.normals[v.a]) * v.t + Vec3(1e-6f));
                    regionMesh_.normals[i] = n;
                    regionMesh_.vertices[i] = cloth.vertices[v.a] + (cloth.vertices[v.b] - cloth.vertices[v.a]) * v.t + n * kSockDisplayLift;
                    regionMesh_.uvs[i] = cloth.uvs[v.a] + (cloth.uvs[v.b] - cloth.uvs[v.a]) * v.t;
                }
                pipeline.drawMesh(kSockSlot + static_cast<int>(side) * kSockRegionCount + r, frame, regionMesh_.vertices, regionMesh_.uvs, rr.indices, &regionMesh_.normals, s.wireframe);
            }
        }
        if (!s.sock->details.empty()) {
            s.sock->details.build(cloth.vertices, cloth.normals, detail_);
            FootwearRenderMaterial seam;
            seam.color = d.heelToeColor * 0.72f;
            seam.roughness = 0.9f;
            frame.fabricMaterial = toFabricRenderMaterial(seam, "Sock seam");
            setFinish(seam);
            for (int k = 0; k < 4; ++k) {
                const GarmentMesh& mesh = detail_.byMaterial[k];
                if (!mesh.indices.empty()) pipeline.drawMesh(kSockDetailSlot + k, frame, mesh.vertices, mesh.uvs, mesh.indices, &mesh.normals, false);
            }
        }
    }

    void drawMarkers(RenderPipeline& pipeline, RenderFrame frame, const std::vector<Vec3>* points, const Vec3& color, int slot, float radius) {
        if (!points || points->empty()) return;
        GarmentMesh& m = markers_;
        m.vertices.clear(); m.indices.clear(); m.uvs.clear(); m.normals.clear();
        for (const Vec3& p : *points) {
            const uint32_t b = static_cast<uint32_t>(m.vertices.size());
            const Vec3 d[6] = {{radius, 0, 0}, {-radius, 0, 0}, {0, radius, 0}, {0, -radius, 0}, {0, 0, radius}, {0, 0, -radius}};
            for (const Vec3& o : d) { m.vertices.push_back(p + o); m.normals.push_back(glm::normalize(o)); m.uvs.push_back(Vec2(0.0f)); }
            for (const auto& t : {std::array<uint32_t, 3>{0, 2, 4}, {2, 1, 4}, {1, 3, 4}, {3, 0, 4}, {2, 0, 5}, {1, 2, 5}, {3, 1, 5}, {0, 3, 5}})
                m.indices.insert(m.indices.end(), {b + t[0], b + t[1], b + t[2]});
        }
        FootwearRenderMaterial mat;
        mat.color = color;
        mat.roughness = 0.6f;
        frame.fabricMaterial = toFabricRenderMaterial(mat, "Footwear marker");
        setFinish(mat);
        pipeline.drawMesh(slot, frame, m.vertices, m.uvs, m.indices, &m.normals, false);
    }

    GarmentDetails::Meshes detail_;
    GarmentMesh regionMesh_, display_;
    bool shaderTried_ = false, shaderReady_ = false;
    GarmentMesh markers_;
};

} // namespace clo3d
