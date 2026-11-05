// Blouse: pattern geometry (winding, waist shaping, seam-length compatibility incl. sleeve-cap ease), front opening
// held only at the button positions, render-only details, and the A-pose fit on the SMPL body.
#include "MotionClothHarness.h"
#include "fitting/BlouseGarments.h"

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

static float signedArea(const Panel& p) {
    float a = 0.0f;
    const auto& pts = p.boundary.points;
    for (size_t i = 0; i < pts.size(); ++i) a += pts[i].x * pts[(i + 1) % pts.size()].y - pts[(i + 1) % pts.size()].x * pts[i].y;
    return 0.5f * a;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const BodyLandmarks& L = body.landmarks;
    MotionController poseSource;
    poseSource.initialize(body.renderMesh, body.rig);
    poseSource.holdClipPose(MotionController::kAPoseClip);
    const BlouseStyle st;
    const AvatarGarment g = BlouseGarments::blouse(L, poseSource.evaluation().jointPositions, st);
    const BlouseParameters p = BlouseGarments::parameters(L, st);

    // ---- pattern ----------------------------------------------------------------------------------------------
    CLO3D_CHECK(g.pattern.panels.size() == 5 && g.pattern.seams.size() == 11);
    for (const Panel& panel : g.pattern.panels) {
        std::printf("panel %-12s area %.4f m^2\n", panel.name.c_str(), signedArea(panel));
        CLO3D_CHECK(signedArea(panel) > 0.0f);
        for (size_t e = 0; e < panel.semanticEdges.size(); ++e)
            CLO3D_CHECK(glm::length(panel.semanticEdges[e].curve->evaluate(1.0f) -
                                    panel.semanticEdges[(e + 1) % panel.semanticEdges.size()].curve->evaluate(0.0f)) < 1e-5f);
    }
    // Waist shaping by pattern geometry: the side seam is narrowest at the natural waist.
    const float allowance = 2.0f * 3.14159265f * st.collisionOffset;
    std::printf("half-widths: armpit %.3f waist %.3f (y %.3f) hem %.3f; pattern waist girth %.3f vs body %.3f\n", p.base.armpitX, p.waistX,
                p.waistY, p.base.hemX, 4.0f * p.waistX, L.naturalWaistGirth);
    CLO3D_CHECK(p.waistX < p.base.armpitX && p.waistX < p.base.hemX);
    CLO3D_CHECK(std::abs(4.0f * p.waistX - (L.naturalWaistGirth * (1.0f + st.waistEase) + allowance)) < 1e-4f);
    for (const Vec2& q : BlousePatternGenerator::sideSeam(p, 1.0f)) CLO3D_CHECK(q.x >= p.waistX - 1e-5f);
    // Seam lengths: armscye/cap pairs differ by the cap ease, every other pair is equal (< 1 mm).
    const SewnGarment& s = g.sewn;
    CLO3D_CHECK(s.seamsBuilt == 11 && s.warnings.empty() && s.missingBoundarySegments == 0);
    for (size_t k = 0; k < g.pattern.seams.size(); ++k) {
        const Seam& seam = g.pattern.seams[k];
        auto length = [&](PanelId pid, EdgeId eid) {
            for (const Panel& panel : g.pattern.panels) if (panel.id == pid)
                for (const Edge& e : panel.semanticEdges) if (e.id == eid) return e.curve->length();
            return -1.0f;
        };
        const float la = length(seam.panelA, seam.edgeA), lb = length(seam.panelB, seam.edgeB);
        const bool cap = seam.edgeB.value == SetInSleeveTeePatternGenerator::kCapFront || seam.edgeB.value == SetInSleeveTeePatternGenerator::kCapBack;
        std::printf("seam %zu: %.4f / %.4f m%s\n", k, la, lb, cap ? " (cap ease)" : "");
        if (cap) CLO3D_CHECK(std::abs(lb / la - (1.0f + p.base.capEase)) < 0.01f);
        else CLO3D_CHECK(std::abs(la - lb) < 0.001f);
    }
    // Front opening sewn only at the buttons.
    size_t opening = 0;
    for (const auto& sp : s.sewing) if (sp.seam == BlousePatternGenerator::kFrontOpeningSeam) ++opening;
    std::printf("front opening sewing pairs %zu (buttons %d); total sewing pairs %zu\n", opening, st.buttons, s.sewing.size());
    CLO3D_CHECK(opening == static_cast<size_t>(st.buttons));
    // Elbow-length sleeve: cap + underarm reach past the elbow joint.
    const float sleeveReach = BlouseGarments::capHeight(g.pattern) + p.base.sleeveLength;
    std::printf("sleeve reach %.3f m, shoulder-elbow %.3f m\n", sleeveReach, glm::length(L.leftElbow - L.leftShoulder));
    CLO3D_CHECK(sleeveReach > glm::length(L.leftElbow - L.leftShoulder));
    // Estimated woven preset applied (not calibrated).
    CLO3D_CHECK(g.sim.density == FabricPresets::get(FabricPresetId::WovenBlouse).density);

    // ---- fit (A-pose, production collider) ----------------------------------------------------------------------
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    CLO3D_CHECK(g.fitPoseClip == MotionController::kAPoseClip);
    poseCollider(body, collider, g.fitPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    std::printf("METRIC fit garment=blouse steps=%d converged=%d finite=%d initial_penetrations=%zu sewing_pairs=%zu seam_gap_max_mm=%.3f "
                "stretch_p95=%.4f stretch_max=%.4f penetrating=%zu/%zu depth_max_mm=%.3f fit_ms=%.0f\n", fit.steps, fit.converged, fit.finite,
                fit.initialPenetrationsResolved, fit.sewingPairs, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.strain.max,
                fit.penetration.penetrating, fit.penetration.particles, fit.penetration.maxDepth * 1000.0f, fit.milliseconds);
    CLO3D_CHECK(fit.finite);
    CLO3D_CHECK(fit.maxSeamGap < 0.004f);
    CLO3D_CHECK(fit.penetration.penetrating == 0);
    CLO3D_CHECK(fit.strain.p95 < 0.10f);
    // Opening: the button pairs are closed; between buttons the edges may part (gaping), reported.
    float edgeGap = 0.0f;
    {
        std::vector<uint32_t> fl, fr;
        for (auto& [key, name] : s.edgeNames) if (name == "Front Edge") (key.first == 0 ? fl : fr) = s.edgeVertices.at(key);
        for (uint32_t a : fl) {
            float best = 1e9f;
            for (uint32_t b : fr) best = std::min(best, glm::length(fitted.solver().positions[a] - fitted.solver().positions[b]));
            edgeGap = std::max(edgeGap, best);
        }
    }
    std::printf("front opening: max distance between the front edges after the fit %.1f mm (unsewn between buttons)\n", edgeGap * 1000.0f);

    // ---- render-only details -------------------------------------------------------------------------------------
    const GarmentDetails& D = g.details;
    std::printf("details: %zu strokes, %zu discs, anchors %zu requested, %zu missed\n", D.strokes.size(), D.discs.size(),
                D.anchorsRequested, D.anchorsMissed);
    CLO3D_CHECK(D.anchorsMissed == 0 && D.discs.size() == static_cast<size_t>(st.buttons));
    CLO3D_CHECK(fitted.solver().positions.size() == s.flatMesh.vertices.size());   // details add no particles
    std::puts("PASS: blouse garment");
    return 0;
}
