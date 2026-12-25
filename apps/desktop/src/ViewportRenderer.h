#pragma once

#include <imgui.h>
#include <glad/glad.h>
#include "cpp/rendering/RenderPipeline.h"
#include "cpp/rendering/FabricTextureCache.h"
#include "cpp/scene/Camera.h"
#include "SimulationSession.h"
#include "FootwearSession.h"
#include "AccessoriesSession.h"
#include "cpp/rendering/AccessoriesRenderer.h"

namespace clo3d::ui {

// Viewport display options edited by the AppShell panels.
struct ViewportOptions {
    bool showAvatar = true;
    bool showGarment = true;
    bool showFloor = true;
    bool skinShading = true;      // false: avatar drawn with the plain cloth/diffuse model (for comparison)
    bool wireframe = false;
    bool normalView = false;      // visualise world-space normals (debug)
    int lightingPreset = 0;       // ViewportLighting::preset
    float exposure = 1.0f;
    Vec3 skinColor{0.80f, 0.60f, 0.49f};      // sRGB
    Vec3 garmentColor{0.16f, 0.30f, 0.62f};   // sRGB
    float garmentRoughness = 0.85f;
    // Look of the garment on the avatar: the two values above, except while another garment or fabric is still being fitted (AppShell).
    Vec3 wornColor{0.16f, 0.30f, 0.62f};
    float wornRoughness = 0.85f;
    bool showDetails = true;      // render-only stitching / pockets / hardware (not simulated)
    bool showAttachments = false; // saree tuck / pallu pin markers
    bool patternInspection = false; // saree laid out flat (construction and pattern inspection)
    bool showPetticoat = true;    // layer inspection: hide the saree to see the petticoat (and the tuck on it)
    bool showSaree = true;
    bool collisionDiagnostics = false;
    Vec3 background{0.075f, 0.085f, 0.105f};   // scene background (document scene settings when a pattern project is open)
    static constexpr float kStudioExposure = 0.6f;
    bool studio = true;             // shadows, smooth cloth, anti-aliasing (StudioPass.h); false: the classic look, simulated triangles as they are
    bool stretchView = false;       // the garment coloured by how far its cloth is stretched (kStretchFull = red)
    static constexpr float kStretchFull = 0.15f;
    bool foldShading = true;        // white-fabric fold cavity shading (school uniform frock)   // under-blouse classification overlay (off in ordinary rendering)
};

struct SceneOverlayBounds {
    bool valid = false;
    float originX = 0.0f;
    float originY = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    const Camera* camera = nullptr;
    const ViewportOptions* options = nullptr;
};

// Owns the OpenGL render pipeline and translates a simulation snapshot into render passes. It does not advance
// solvers or build ImGui panels.
class ViewportRenderer {
public:
    bool initialize(int width = 1280, int height = 720) {
        return pipeline_.initialize(width, height);
    }

    // Optional footwear drawn after the garment; its ground plane replaces y = 0 for the floor (null: no footwear).
    void setFootwear(const FootwearSession* footwear) { footwear_ = footwear; }
    void setAccessories(const AccessoriesSession* accessories) { accessories_ = accessories; }

    void renderScene(const SimulationSession& session,
                     const SceneOverlayBounds& overlay,
                     int framebufferWidth,
                     int framebufferHeight) {
        if (!overlay.valid || overlay.width <= 0.0f || overlay.height <= 0.0f) return;
        const ViewportOptions defaults;
        const ViewportOptions& opt = overlay.options ? *overlay.options : defaults;
        const Camera fallbackCamera;
        const Camera& camera = overlay.camera ? *overlay.camera : fallbackCamera;

        ImGuiIO& io = ImGui::GetIO();
        const float sx = io.DisplayFramebufferScale.x > 0.0f ? io.DisplayFramebufferScale.x : 1.0f;
        const float sy = io.DisplayFramebufferScale.y > 0.0f ? io.DisplayFramebufferScale.y : 1.0f;
        const int x = static_cast<int>(overlay.originX * sx);
        const int y = static_cast<int>(overlay.originY * sy);
        const int w = static_cast<int>(overlay.width * sx);
        const int h = static_cast<int>(overlay.height * sy);

        PipelineStateCache::instance().invalidate();
        glEnable(GL_SCISSOR_TEST);
        glScissor(x, framebufferHeight - y - h, w, h);
        glViewport(x, framebufferHeight - y - h, w, h);
        glClearColor(opt.background.x, opt.background.y, opt.background.z, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        if (glDepthFunc) glDepthFunc(GL_LESS);
        if (glDepthMask) glDepthMask(GL_TRUE);

        RenderFrame frame;
        frame.viewportWidth = w;
        frame.viewportHeight = h;
        frame.view = camera.getViewMatrix();
        frame.projection = camera.getProjectionMatrix(static_cast<float>(w) / static_cast<float>(std::max(h, 1)));
        frame.cameraPosition = camera.position;
        frame.viewportLighting = ViewportLighting::preset(opt.lightingPreset);
        frame.settings.exposure = opt.exposure;
        if (opt.normalView) frame.shadingOverride = static_cast<int>(SurfaceShadingMode::Normals);

        const bool studio = opt.studio && !session.gpuPathActive() && pipeline_.beginStudio(x, framebufferHeight - y - h, w, h, opt.background);
        // The light presets are bright enough to clip skin and to lift fabric colours well above the chosen ones; the
        // classic look keeps them as they are.
        if (studio) frame.settings.exposure *= ViewportOptions::kStudioExposure;

        if (opt.showFloor) {
            const Vec3 pelvis = session.motion().evaluation().jointPositions[kPelvis];
            const float lift = std::clamp(pelvis.y - session.character().rig.restJoints[kPelvis].y, -0.5f, 0.5f);
            RenderFrame floorFrame = frame;
            if (footwear_) floorFrame.view = frame.view * glm::translate(Mat4(1.0f), Vec3(0.0f, footwear_->groundY(), 0.0f));
            pipeline_.drawFloor(floorFrame, Vec2(pelvis.x, pelvis.z), 0.45f + 0.2f * std::abs(lift), kBackground);
        }

        if (opt.patternInspection && session.hasSaree()) {
            drawInspection(session, frame);
            pipeline_.endStudio();
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, framebufferWidth, framebufferHeight);
            return;
        }

        if (opt.showAvatar) {
            frame.fabricMaterial = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
            frame.fabricMaterial.name = "Avatar skin";
            frame.fabricMaterial.baseColor = opt.skinColor;
            frame.fabricMaterial.roughness = 0.52f;
            frame.fabricMaterial.sheen = 0.0f;
            frame.fabricMaterial.skinShading = opt.skinShading;
            frame.fabricMaterial.enableTwoSided = true;
            const GarmentMesh& body = session.bodyMesh();
            pipeline_.drawMesh(kBodySlot, frame, body.vertices, body.uvs, body.indices, &body.normals, opt.wireframe);
        }
        frame.smoothSurface = studio;
        // Normals of sewn cloth points averaged across the seam, so that light runs over a closed seam; an open one stays visible.
        const std::vector<Vec3>* clothNormals = nullptr;
        if (opt.showGarment && !session.fitPreview() && session.garmentInstalled() && !session.gpuPathActive()) {
            const GarmentMesh& cloth = session.clothRenderMesh();
            clothNormals = &cloth.normals;
            if (studio) { weldSeamNormals(cloth, session.sewnGarment().sewing); clothNormals = &seamNormals_; }
        }

        if (const GarmentMesh* preview = opt.showGarment ? session.fitPreview() : nullptr) {
            // The first garment, while it is being fitted.
            frame.fabricMaterial = FabricPresets::renderMaterial(session.fabric(), opt.garmentColor, opt.garmentRoughness);
            pipeline_.drawMesh(kGarmentSlot, frame, preview->vertices, preview->uvs, preview->indices, &preview->normals, opt.wireframe);
        } else if (opt.showGarment && opt.stretchView && session.garmentInstalled() && !session.gpuPathActive()) {
            // Largest stretch of the cloth edges at each point, on the simulated triangles as they are.
            const GarmentMesh& cloth = session.clothRenderMesh();
            measure_.assign(cloth.vertices.size(), Vec2(0.0f));
            const XPBDClothSolver& solver = session.garmentSimulation().solver();
            for (const auto& c : solver.distanceConstraints) {
                if (c.p1 >= measure_.size() || c.p2 >= measure_.size()) continue;
                const float e = (glm::length(solver.positions[c.p1] - solver.positions[c.p2]) - c.restLength) / std::max(c.restLength, 1e-9f) / ViewportOptions::kStretchFull;
                measure_[c.p1].x = std::max(measure_[c.p1].x, e);
                measure_[c.p2].x = std::max(measure_[c.p2].x, e);
            }
            RenderFrame mf = frame;
            mf.fabricMaterial = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
            mf.fabricMaterial.skinShading = false;
            mf.fabricMaterial.enableTwoSided = true;
            mf.shadingOverride = static_cast<int>(SurfaceShadingMode::Measure);
            pipeline_.drawMesh(kMeasureSlot, mf, cloth.vertices, measure_, cloth.indices, clothNormals, opt.wireframe);
        } else if (opt.showGarment && session.garmentInstalled()) {
            // Fabric material from the garment preset (estimated): weave pattern and sheen; colour and roughness
            // from the UI. The legacy shell keeps the original cotton look.
            if (session.installedKind() == GarmentKind::LegacyShell) {
                frame.fabricMaterial = FabricRenderMaterial::getPreset(FabricVisualPreset::COTTON);
                frame.fabricMaterial.baseColor = opt.wornColor;
                frame.fabricMaterial.roughness = opt.wornRoughness;
                frame.fabricMaterial.sheen = 0.35f;
                frame.fabricMaterial.skinShading = false;
            } else {
                frame.fabricMaterial = FabricPresets::renderMaterial(session.fabric(), opt.wornColor, opt.wornRoughness);
            }
            if (session.gpuPathActive()) {
                const GarmentMesh& cloth = session.clothRenderMesh();
                pipeline_.executePassesGPUZeroCopy(frame, session.gpuSolver().getPositionSSBO(),
                                                   session.gpuSolver().getNormalSSBO(), cloth.indices.size(), cloth.uvs, cloth.indices);
            } else {
                const GarmentMesh& cloth = session.clothRenderMesh();
                if (session.hasSaree() || session.hasAccessory()) {
                    // Outfit: every layer with its own material (same cloth state): the blouse with its fabric preset
                    // (colour from the UI), the petticoat with its preset, the saree and the accessory with their
                    // UV-anchored designs over their own fabric presets (PER_GARMENT_MATERIALS.md).
                    const OutfitDefinition& od = session.outfit();
                    RenderFrame blouseFrame = frame;
                    blouseFrame.fabricMaterial = FabricPresets::renderMaterial(FabricPresets::get(od.blouseFabric), opt.wornColor, opt.wornRoughness);
                    pipeline_.drawMesh(kGarmentSlot, blouseFrame, cloth.vertices, cloth.uvs, session.blouseIndices(), clothNormals, opt.wireframe);
                    if (session.hasPetticoat() && opt.showPetticoat) {
                        const FabricPreset& pp = FabricPresets::get(od.petticoat.fabric);
                        RenderFrame pf = frame;
                        pf.fabricMaterial = FabricPresets::renderMaterial(pp, pp.baseColor, pp.roughness);
                        pipeline_.drawMesh(kPetticoatSlot, pf, cloth.vertices, cloth.uvs, session.petticoatIndices(), clothNormals, opt.wireframe);
                    }
                    if (session.hasSaree() && opt.showSaree) {
                        const FabricPreset& sp = FabricPresets::get(od.fabric);
                        RenderFrame sareeFrame = frame;
                        sareeFrame.fabricMaterial = FabricPresets::renderMaterial(sp, opt.wornColor, sp.roughness);
                        sareeFrame.fabricMaterial.saree = &session.sareeDesignView();
                        pipeline_.drawMesh(kSareeSlot, sareeFrame, cloth.vertices, cloth.uvs, session.sareeIndices(), clothNormals, opt.wireframe);
                    }
                    if (session.hasAccessory()) {
                        const FabricPreset& ap = FabricPresets::get(DrapedTextileDefinition::of(od.accessory).preset);
                        RenderFrame af = frame;
                        af.fabricMaterial = FabricPresets::renderMaterial(ap, ap.baseColor, ap.roughness);
                        af.fabricMaterial.saree = &session.accessoryDesignView();
                        pipeline_.drawMesh(kAccessorySlot, af, cloth.vertices, cloth.uvs, session.accessoryIndices(), clothNormals, opt.wireframe);
                    }
                    if (opt.showAttachments) drawMarkers(session, frame, cloth);
                    if (opt.collisionDiagnostics) drawCollisionDiagnostic(session, frame, cloth);
                } else if (!session.patternRenderGroups().empty()) {
                    // Document garment (pattern, outfit, library style): each (garment, fabric) group with its fabric's
                    // VISUAL material and optional texture (render-only; slots 40..99).
                    int slot = kPatternSlot0;
                    for (const auto& g : session.patternRenderGroups()) {
                        if (slot >= kPatternSlotEnd) break;
                        RenderFrame pf = frame;
                        pf.fabricMaterial = g.material;
                        pf.fabricMaterial.textureId = 0;
                        if (!g.texturePath.empty()) {
                            const FabricTextureCache::Entry& te = textures_.get(g.texturePath);
                            if (te.ok) pf.fabricMaterial.textureId = te.id;
                        }
                        pipeline_.drawMesh(slot++, pf, cloth.vertices, cloth.uvs, g.indices, clothNormals, opt.wireframe);
                    }
                } else if (session.installedKind() == GarmentKind::SchoolUniform) {
                    // White frock: estimated cotton, colour / roughness / weave scale from the uniform style, fold cavity
                    // shading on (WHITE_FABRIC_RENDERING.md); tie: its own colour, roughness and stripe / check pattern.
                    const SchoolUniformRenderStyle& us = session.uniformStyleView();
                    RenderFrame ff = frame;
                    ff.fabricMaterial = SchoolUniformGarments::frockRenderMaterial(session.uniformConfigView(), us, opt.foldShading);
                    pipeline_.drawMesh(kGarmentSlot, ff, cloth.vertices, cloth.uvs, session.frockIndices(), clothNormals, opt.wireframe);
                    if (!session.tieIndices().empty()) {
                        RenderFrame tf = frame;
                        tf.fabricMaterial = SchoolUniformGarments::tieRenderMaterial(session.uniformConfigView(), us);
                        pipeline_.drawMesh(kTieSlot, tf, cloth.vertices, cloth.uvs, session.tieIndices(), clothNormals, opt.wireframe);
                    }
                } else {
                    pipeline_.drawMesh(kGarmentSlot, frame, cloth.vertices, cloth.uvs, cloth.indices, clothNormals, opt.wireframe);
                }
                if (opt.showDetails && !session.details().empty()) drawDetails(session, frame, opt);
            }
        }

        frame.smoothSurface = false;
        if (footwear_) footwearRenderer_.draw(pipeline_, frame, footwear_->drawState());
        if (accessories_) accessoriesRenderer_.draw(pipeline_, frame, accessories_->drawState());
        pipeline_.endStudio();

        glDisable(GL_DEPTH_TEST);
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, framebufferWidth, framebufferHeight);
    }

    static constexpr Vec3 kBackground{0.075f, 0.085f, 0.105f};

private:
    void weldSeamNormals(const GarmentMesh& cloth, const std::vector<SewingPair>& sewing) {
        seamNormals_ = cloth.normals;
        seamRoot_.resize(cloth.vertices.size());
        for (uint32_t i = 0; i < seamRoot_.size(); ++i) seamRoot_[i] = i;
        auto find = [&](uint32_t v) { while (seamRoot_[v] != v) v = seamRoot_[v] = seamRoot_[seamRoot_[v]]; return v; };
        std::vector<uint32_t> touched;
        for (const SewingPair& p : sewing) {
            if (p.a >= seamRoot_.size() || p.b >= seamRoot_.size()) continue;
            if (glm::length(cloth.vertices[p.a] - cloth.vertices[p.b]) > 0.002f || glm::dot(cloth.normals[p.a], cloth.normals[p.b]) < 0.3f) continue;
            seamRoot_[find(p.a)] = find(p.b);
            touched.push_back(p.a); touched.push_back(p.b);
        }
        std::sort(touched.begin(), touched.end());
        touched.erase(std::unique(touched.begin(), touched.end()), touched.end());
        for (uint32_t v : touched) if (find(v) != v) seamNormals_[find(v)] += cloth.normals[v];
        for (uint32_t v : touched) if (find(v) == v) { const float l = glm::length(seamNormals_[v]); seamNormals_[v] = l > 1e-6f ? seamNormals_[v] / l : cloth.normals[v]; }
        for (uint32_t v : touched) seamNormals_[v] = seamNormals_[find(v)];
    }
    std::vector<Vec3> seamNormals_;
    std::vector<uint32_t> seamRoot_;

    // Render-only garment details: thread (preset topstitch colour), seam lines (darkened fabric), hardware
    // (buttons/rivets), and fabric-coloured belt loops; drawn as separate meshes, never simulated.
    void drawDetails(const SimulationSession& session, RenderFrame frame, const ViewportOptions& opt) {
        const GarmentDetails::Meshes& m = session.detailMeshes();
        const GarmentDetails& d = session.details();
        const FabricRenderMaterial fabric = frame.fabricMaterial;
        // A document garment has a colour per piece: its seam lines and its thread follow the cloth they lie on.
        const bool perPiece = d.keepInOutfit && !session.patternRenderGroups().empty();
        if (perPiece) drawPieceStitching(session, frame);
        for (int k = perPiece ? 2 : 0; k < 4; ++k) {
            const GarmentMesh& mesh = m.byMaterial[k];
            if (mesh.indices.empty()) continue;
            FabricRenderMaterial mat = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
            mat.skinShading = false;
            mat.enableTwoSided = true;
            frame.smoothSurface = false;
            if (k == 0) { mat.baseColor = session.fabric().threadColor; mat.roughness = 0.6f; mat.sheen = 0.25f; }
            else if (k == 1) { mat.baseColor = opt.wornColor * 0.55f; mat.roughness = 0.9f; mat.sheen = 0.0f; }
            else if (k == 2) { mat.baseColor = d.hardwareColor; mat.roughness = d.hardwareRoughness; mat.sheen = 0.5f; }
            else { mat = fabric; }
            frame.fabricMaterial = mat;
            pipeline_.drawMesh(kDetailSlot + k, frame, mesh.vertices, mesh.uvs, mesh.indices, &mesh.normals, false);
        }
    }
    void drawPieceStitching(const SimulationSession& session, RenderFrame frame) {
        const GarmentMesh& cloth = session.clothRenderMesh();
        const auto& strokes = session.details().strokes;
        const auto& groups = session.patternRenderGroups();
        std::vector<int> groupOf(cloth.vertices.size(), -1);
        for (size_t g = 0; g < groups.size(); ++g) for (uint32_t v : groups[g].indices) if (v < groupOf.size()) groupOf[v] = static_cast<int>(g);
        frame.smoothSurface = false;
        for (size_t g = 0; g < groups.size() && g < kStitchGroups; ++g) {
            GarmentDetails own;
            for (const DetailStroke& s : strokes)
                if (s.material < 2 && !s.points.empty() && s.points.front().v[0] < groupOf.size() && groupOf[s.points.front().v[0]] == static_cast<int>(g)) own.strokes.push_back(s);
            if (own.empty()) continue;
            GarmentDetails::Meshes m;
            own.build(cloth.vertices, cloth.normals, m);
            for (int k = 0; k < 2; ++k) {
                const GarmentMesh& mesh = m.byMaterial[static_cast<size_t>(k)];
                if (mesh.indices.empty()) continue;
                FabricRenderMaterial mat = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
                mat.skinShading = false;
                mat.enableTwoSided = true;
                const Vec3 c = groups[g].material.baseColor;
                const float light = (c.x + c.y + c.z) / 3.0f;
                mat.baseColor = k == 1 ? c * 0.55f : light > 0.5f ? c * 0.78f : glm::mix(c, Vec3(1.0f), 0.22f);   // thread: matching, a shade apart
                mat.roughness = k == 1 ? 0.9f : 0.6f;
                mat.sheen = 0.0f;
                frame.fabricMaterial = mat;
                pipeline_.drawMesh(kStitchSlot + 2 * static_cast<int>(g) + k, frame, mesh.vertices, mesh.uvs, mesh.indices, &mesh.normals, false);
            }
        }
    }
    static constexpr size_t kStitchGroups = 40;
    static constexpr int kStitchSlot = 100;   // 100..179: seam lines and thread of a document garment, two per fabric group
    static constexpr int kDetailSlot = 10;
    static constexpr int kMeasureSlot = 7;
    std::vector<Vec2> measure_;
    static constexpr int kSareeSlot = 3;
    static constexpr int kPetticoatSlot = 4;
    static constexpr int kAccessorySlot = 5;
    static constexpr int kTieSlot = 6;
    static constexpr int kPatternSlot0 = 40;   // 40..99: document garment (pattern / outfit) fabric groups
    static constexpr int kPatternSlotEnd = 100;
    static constexpr int kMarkerSlot = 20;
    static constexpr int kDiagSlot = 30;   // 30..33: collision diagnostic overlay
    static constexpr int kInspectSlot = 21;
    static constexpr int kInspectLineSlot = 22;

    // Collision diagnostic overlay: genuine crossings red, opening events yellow, outside-surface proximity (and
    // ambiguous) blue, blouse open-boundary vertices white.
    void drawCollisionDiagnostic(const SimulationSession& session, RenderFrame frame, const GarmentMesh& cloth) {
        const auto& d = session.collisionDiagnostic();
        auto draw = [&](const GarmentDetails& det, Vec3 color, int slot) {
            GarmentDetails::Meshes m;
            det.build(cloth.vertices, cloth.normals, m);
            FabricRenderMaterial mat = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
            mat.baseColor = color; mat.roughness = 0.5f; mat.skinShading = false;
            frame.fabricMaterial = mat;
            const GarmentMesh& mesh = m.byMaterial[0];
            if (!mesh.indices.empty()) pipeline_.drawMesh(slot, frame, mesh.vertices, mesh.uvs, mesh.indices, &mesh.normals, false);
        };
        draw(d.crossingMarkers, Vec3(0.95f, 0.08f, 0.08f), kDiagSlot);
        draw(d.openingMarkers, Vec3(0.98f, 0.85f, 0.10f), kDiagSlot + 1);
        draw(d.outsideMarkers, Vec3(0.15f, 0.45f, 0.98f), kDiagSlot + 2);
        draw(d.boundaryMarkers, Vec3(0.95f, 0.95f, 0.95f), kDiagSlot + 3);
    }

    void drawMarkers(const SimulationSession& session, RenderFrame frame, const GarmentMesh& cloth) {
        GarmentDetails::Meshes m;
        session.outfitBuild().attachmentMarkers.build(cloth.vertices, cloth.normals, m);
        FabricRenderMaterial mat = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
        mat.baseColor = Vec3(0.1f, 0.85f, 0.35f);
        mat.roughness = 0.5f;
        mat.skinShading = false;
        frame.fabricMaterial = mat;
        const GarmentMesh& mesh = m.byMaterial[2];
        if (!mesh.indices.empty()) pipeline_.drawMesh(kMarkerSlot, frame, mesh.vertices, mesh.uvs, mesh.indices, &mesh.normals, false);
    }

    // Pattern inspection: the continuous saree fabric laid out flat as a wall (u to the right, v up), with the same
    // design, plus guide lines at the drape phase boundaries (pleats, outer wrap, pallu rise, shoulder) and the
    // decorative pallu start, and markers on the tuck / pin vertices.
    void drawInspection(const SimulationSession& session, RenderFrame frame) {
        const OutfitBuild& ob = session.outfitBuild();
        const SareeFabricPanel& panel = ob.drape.panel;
        const float L = panel.length;
        std::vector<Vec3> pos(panel.flat.vertices.size()), nrm(pos.size(), Vec3(0, 0, 1));
        for (size_t i = 0; i < pos.size(); ++i) pos[i] = Vec3(panel.flat.vertices[i].x - 0.5f * L, 0.25f + panel.flat.vertices[i].y, 0.0f);
        FabricRenderMaterial mat = FabricPresets::renderMaterial(session.fabric(), Vec3(0.8f), 0.6f);
        mat.saree = &session.sareeDesignView();
        frame.fabricMaterial = mat;
        pipeline_.drawMesh(kInspectSlot, frame, pos, panel.flat.uvs, panel.flat.indices, &nrm, false);
        // Guide lines (thin quads slightly in front of the fabric).
        GarmentMesh lines;
        auto quad = [&](float u0, float u1, float v0, float v1) {
            const uint32_t b = static_cast<uint32_t>(lines.vertices.size());
            for (const Vec3& q : {Vec3(u0 - 0.5f * L, 0.25f + v0, 0.004f), Vec3(u1 - 0.5f * L, 0.25f + v0, 0.004f),
                                  Vec3(u1 - 0.5f * L, 0.25f + v1, 0.004f), Vec3(u0 - 0.5f * L, 0.25f + v1, 0.004f)}) {
                lines.vertices.push_back(q); lines.normals.push_back(Vec3(0, 0, 1)); lines.uvs.push_back(Vec2(0.0f));
            }
            lines.indices.insert(lines.indices.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
        };
        for (float u : ob.drape.phaseStartU) quad(u - 0.006f, u + 0.006f, -0.05f, panel.width + 0.05f);
        quad(ob.drape.palluStartU - 0.003f, ob.drape.palluStartU + 0.003f, -0.08f, panel.width + 0.08f);
        for (uint32_t v : ob.drape.tuck) { const Vec3 q = panel.flat.vertices[v]; quad(q.x - 0.01f, q.x + 0.01f, q.y - 0.01f, q.y + 0.01f); }
        for (uint32_t v : ob.drape.pin) { const Vec3 q = panel.flat.vertices[v]; quad(q.x - 0.008f, q.x + 0.008f, q.y - 0.008f, q.y + 0.008f); }
        FabricRenderMaterial lm = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
        lm.baseColor = Vec3(0.1f, 0.9f, 0.4f);
        lm.skinShading = false;
        frame.fabricMaterial = lm;
        pipeline_.drawMesh(kInspectLineSlot, frame, lines.vertices, lines.uvs, lines.indices, &lines.normals, false);
    }
    static constexpr int kBodySlot = 1;
    static constexpr int kGarmentSlot = 2;
    RenderPipeline pipeline_;
    FabricTextureCache textures_;   // fabric textures by resolved path (GL thread)
public:
    // Load status of the fabric textures drawn so far (for the UI: missing / invalid files are shown, never fatal).
    const FabricTextureCache& fabricTextures() const { return textures_; }
private:
    FootwearRenderer footwearRenderer_;
    const FootwearSession* footwear_ = nullptr;
    AccessoriesRenderer accessoriesRenderer_;
    const AccessoriesSession* accessories_ = nullptr;
};

} // namespace clo3d::ui
