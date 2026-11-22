// Jeans and denim shorts: pattern geometry (panel winding, seam-length compatibility, measured ease), sewn
// topology (13 seams, 1:1 sewing), invalid-input handling, and the bind-pose fit on the SMPL body.
#include "MotionClothHarness.h"
#include "fitting/TrouserGarments.h"

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

static float polyLength(const SewnGarment& s, const std::vector<uint32_t>& v) {
    float len = 0.0f;
    for (size_t k = 1; k < v.size(); ++k) len += glm::length(s.flatMesh.vertices[v[k]] - s.flatMesh.vertices[v[k - 1]]);
    return len;
}

static float signedArea(const Panel& p) {
    float a = 0.0f;
    const auto& pts = p.boundary.points;
    for (size_t i = 0; i < pts.size(); ++i) {
        const Vec2& u = pts[i];
        const Vec2& w = pts[(i + 1) % pts.size()];
        a += u.x * w.y - w.x * u.y;
    }
    return 0.5f * a;
}

// Fingerprint of a built garment (FNV-1a over flat and placed vertices, placed normals, indices, sewing pairs): identical across
// refactors of the construction code that must not change the trousers (2026-11-11, TrouserGarments::arrangements).
static uint64_t fingerprint(const SewnGarment& s) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) { const auto* c = static_cast<const unsigned char*>(p); for (size_t i = 0; i < n; ++i) { h ^= c[i]; h *= 1099511628211ull; } };
    for (const auto* m : {&s.flatMesh, &s.placedMesh}) { mix(m->vertices.data(), m->vertices.size() * sizeof(Vec3)); mix(m->indices.data(), m->indices.size() * sizeof(uint32_t)); }
    mix(s.placedMesh.normals.data(), s.placedMesh.normals.size() * sizeof(Vec3));
    for (const auto& sp : s.sewing) { mix(&sp.a, sizeof(sp.a)); mix(&sp.b, sizeof(sp.b)); mix(&sp.seam, sizeof(sp.seam)); }
    return h;
}

static void checkConstruction(const char* tag, const BodyLandmarks& L, const TrouserStyle& st, const AvatarGarment& g) {
    const TrouserBlock b = TrouserGarments::block(L, st);
    CLO3D_CHECK(g.pattern.panels.size() == 5 && g.pattern.seams.size() == 13);
    for (const Panel& p : g.pattern.panels) {
        const float area = signedArea(p);
        std::printf("%s panel %-12s area %.4f m^2 edges %zu\n", tag, p.name.c_str(), area, p.semanticEdges.size());
        CLO3D_CHECK(area > 0.0f);   // counter-clockwise, non-degenerate
        // Edges chain end to start.
        for (size_t e = 0; e < p.semanticEdges.size(); ++e) {
            const auto& c0 = *p.semanticEdges[e].curve;
            const auto& c1 = *p.semanticEdges[(e + 1) % p.semanticEdges.size()].curve;
            CLO3D_CHECK(glm::length(c0.evaluate(1.0f) - c1.evaluate(0.0f)) < 1e-5f);
        }
    }
    const SewnGarment& s = g.sewn;
    CLO3D_CHECK(s.seamsBuilt == 13);
    CLO3D_CHECK(s.missingBoundarySegments == 0);
    for (const auto& w : s.warnings) std::printf("%s warning: %s\n", tag, w.c_str());
    CLO3D_CHECK(s.warnings.empty());
    // Every seam: equal sample counts and equal edge lengths (< 1 mm).
    auto panelIndex = [&](PanelId id) { for (size_t i = 0; i < g.pattern.panels.size(); ++i) if (g.pattern.panels[i].id == id) return i; return size_t(99); };
    for (const Seam& seam : g.pattern.seams) {
        const auto& A = s.edgeVertices.at({panelIndex(seam.panelA), seam.edgeA.value});
        const auto& B = s.edgeVertices.at({panelIndex(seam.panelB), seam.edgeB.value});
        const float la = polyLength(s, A), lb = polyLength(s, B);
        std::printf("%s seam %2llu %-14s <-> %-16s %zu/%zu samples, %.4f / %.4f m\n", tag, (unsigned long long)seam.id.value,
                    s.edgeNames.at({panelIndex(seam.panelA), seam.edgeA.value}).c_str(),
                    s.edgeNames.at({panelIndex(seam.panelB), seam.edgeB.value}).c_str(), A.size(), B.size(), la, lb);
        CLO3D_CHECK(A.size() == B.size());
        CLO3D_CHECK(std::abs(la - lb) < 0.001f);
    }
    // Initial placement: sewing partners already close (the fit closes the rest).
    float gap0 = 0.0f;
    for (const auto& sp : s.sewing) gap0 = std::max(gap0, glm::length(s.placedMesh.vertices[sp.a] - s.placedMesh.vertices[sp.b]));
    std::printf("%s particles %zu triangles %zu sewing pairs %zu initial max seam gap %.1f mm\n", tag, s.flatMesh.vertices.size(),
                s.flatMesh.indices.size() / 3, s.sewing.size(), gap0 * 1000.0f);
    // Measured ease: pattern waist girth vs body girth at the pattern waist; hip and thigh likewise.
    const float waistY = L.waistBandY - st.waistDrop;
    const float bodyWaist = L.trunk.girthAt(waistY);
    std::printf("%s rise %.3f m length %.3f m waist body %.3f pattern %.3f (+%.1f%%); hip body %.3f pattern %.3f; thigh body %.3f pattern %.3f; "
                "hem girth %.3f\n", tag, b.riseDepth, b.length, bodyWaist, b.waistGirth(), 100.0f * (b.waistGirth() / bodyWaist - 1.0f),
                L.hipGirth, 2.0f * (b.upperWidth(true, 0.15f) + b.upperWidth(false, 0.15f)), L.leftLeg.girthAt(L.crotchY - 0.02f),
                b.legWidth(true, b.riseDepth + 0.02f) + b.legWidth(false, b.riseDepth + 0.02f),
                b.legWidth(true, b.length) + b.legWidth(false, b.length));
    // Pattern waist = body girth x (1 + wearing ease) + collision allowance (2 pi x cloth offset).
    const float allowance = 2.0f * 3.14159265f * st.collisionOffset;
    CLO3D_CHECK(std::abs(b.waistGirth() - (bodyWaist * (1.0f + st.waistEase) + allowance)) < 0.005f);
    // The garment girth covers the body with positive ease at every depth.
    // The garment girth covers the body plus the collision allowance at every depth (positive wearing ease).
    for (float d = 0.0f; d < b.riseDepth - 0.10f; d += 0.01f)
        CLO3D_CHECK(2.0f * (b.upperWidth(true, d) + b.upperWidth(false, d)) > L.trunk.girthAt(waistY - d) + allowance);
    for (float d = b.riseDepth; d < b.length; d += 0.01f)
        CLO3D_CHECK(b.legWidth(true, d) + b.legWidth(false, d) > L.leftLeg.girthAt(waistY - d) + allowance);
    // Back crotch extension exceeds the front one (seat room).
    const float extF = b.legWidth(true, b.riseDepth) - b.upperWidth(true, b.riseDepth - b.crotchCurveHeightFront);
    const float extB = b.legWidth(false, b.riseDepth) - b.upperWidth(false, b.riseDepth - b.crotchCurveHeightBack);
    std::printf("%s crotch extension front %.3f back %.3f, centre-back raise %.3f\n", tag, extF, extB, b.centreBackRaise);
    CLO3D_CHECK(extB > extF && extF > 0.0f);
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const BodyLandmarks& L = body.landmarks;
    std::printf("body: crotchY %.3f waistBandY %.3f hip girth %.3f\n", L.crotchY, L.waistBandY, L.hipGirth);

    // Invalid geometry: an empty width profile yields zero-width panels, which the generator must not hide.
    {
        TrouserBlock bad;
        const Garment g = TrouserPatternGenerator::generate(bad);
        CLO3D_CHECK(g.panels.size() == 5);
        CLO3D_CHECK(std::abs(signedArea(g.panels[0])) < 1e-6f);   // degenerate: detectable, not silently fixed
    }

    struct Case { const char* tag; TrouserStyle style; };
    for (const Case& c : {Case{"jeans", TrouserStyle::jeans()}, Case{"shorts", TrouserStyle::shorts()}, Case{"boxer_shorts", TrouserStyle::boxerShorts()}})
        std::printf("METRIC trouser_fingerprint garment=%s fnv1a=%016llx\n", c.tag, static_cast<unsigned long long>(fingerprint(TrouserGarments::build(L, c.style).sewn)));
    for (const Case& c : {Case{"jeans", TrouserStyle::jeans()}, Case{"shorts", TrouserStyle::shorts()}}) {
        const AvatarGarment g = TrouserGarments::build(L, c.style);
        checkConstruction(c.tag, L, c.style, g);

        DeformableBodyCollider collider;
        CLO3D_CHECK(buildBodyCollider(collider, body, true));
        CLO3D_CHECK(g.fitPoseClip == MotionController::kTrouserFitClip);
        poseCollider(body, collider, g.fitPoseClip);   // fitted with the legs slightly apart (thigh contact in the bind pose)
        GarmentSimulation fitted;
        CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
        const FitReport fit = fitted.fit(g.fit);
        std::printf("METRIC fit garment=%s steps=%d converged=%d finite=%d initial_penetrations=%zu attachments=%zu seam_gap_max_mm=%.3f "
                    "stretch_p95=%.4f stretch_max=%.4f penetrating=%zu/%zu max_depth_mm=%.2f fit_ms=%.0f\n", c.tag, fit.steps, fit.converged,
                    fit.finite, fit.initialPenetrationsResolved, fit.attachments, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.strain.max,
                    fit.penetration.penetrating, fit.penetration.particles, fit.penetration.maxDepth * 1000.0f, fit.milliseconds);
        CLO3D_CHECK(fit.finite && fit.attachments > 0);
        CLO3D_CHECK(fit.maxSeamGap < 0.004f);
        CLO3D_CHECK(fit.penetration.penetrating == 0);
        CLO3D_CHECK(fit.strain.p95 < 0.10f);
        // Waistband stays at the waist; hem hangs at the intended height.
        float bandY = 0.0f;
        for (const auto& a : fitted.attachments()) bandY += fitted.solver().positions[a.particle].y;
        bandY /= static_cast<float>(fitted.attachments().size());
        float hemY = 0.0f; size_t hemN = 0;
        for (uint32_t v : g.sewn.verticesOfEdgeNamed("Hem")) { hemY += fitted.solver().positions[v].y; ++hemN; }
        hemY /= static_cast<float>(std::max<size_t>(1, hemN));
        std::printf("%s fitted waistband y %.3f (body waistband %.3f), mean hem y %.3f\n", c.tag, bandY, L.waistBandY, hemY);
        CLO3D_CHECK(bandY > body.rig.restJoints[kLeftHip].y + 0.05f);

        // Render-only details: every anchor resolves inside its panel, the meshes are finite and lie on the cloth
        // (within lift + detail height + 2 mm), and they add nothing to the simulation (particle count unchanged).
        const GarmentDetails& D = g.details;
        CLO3D_CHECK(!D.empty());
        std::printf("%s details: %zu strokes, %zu discs, %zu strips, anchors %zu requested, %zu missed\n", c.tag, D.strokes.size(),
                    D.discs.size(), D.strips.size(), D.anchorsRequested, D.anchorsMissed);
        CLO3D_CHECK(D.anchorsMissed == 0);
        CLO3D_CHECK(fitted.solver().positions.size() == g.sewn.flatMesh.vertices.size());
        GarmentDetails::Meshes dm;
        const GarmentMesh& rm = fitted.renderMesh();
        D.build(rm.vertices, rm.normals, dm);
        size_t tris = 0;
        float worst = 0.0f;
        for (const GarmentMesh& m : dm.byMaterial) {
            tris += m.indices.size() / 3;
            for (const Vec3& p : m.vertices) {
                CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
                float best = 1e9f;
                for (const Vec3& q : rm.vertices) best = std::min(best, glm::length(p - q));
                worst = std::max(worst, best);
            }
        }
        std::printf("%s detail triangles %zu (thread %zu, seam %zu, hardware %zu, loops %zu), farthest detail vertex from a cloth vertex %.1f mm\n",
                    c.tag, tris, dm.byMaterial[0].indices.size() / 3, dm.byMaterial[1].indices.size() / 3, dm.byMaterial[2].indices.size() / 3,
                    dm.byMaterial[3].indices.size() / 3, worst * 1000.0f);
        CLO3D_CHECK(tris > 0 && dm.byMaterial[2].indices.size() > 0);
        CLO3D_CHECK(worst < 0.025f);   // < half the mesh spacing plus lift and height: details sit on the cloth surface
    }
    std::puts("PASS: trouser garments");
    return 0;
}
