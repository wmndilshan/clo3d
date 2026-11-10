// School uniform fitting on SMPL in the A-pose (SCHOOL_UNIFORM_FITTING.md): sewn construction, the fit criteria of
// the other garments (finite, max seam gap < 4 mm, no particle inside the body, stretch p95 < 10%), seam gaps per
// group (waist, sleeve, collar), skirt hem height, the tie in front of the frock and outside the body, sizing from
// the body measurements, and the no-tie variant.
#include "SchoolUniformHarness.h"

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    MotionController a;
    a.initialize(body.renderMesh, body.rig);
    a.holdClipPose(MotionController::kAPoseClip);
    const auto& J = a.evaluation().jointPositions;
    const BodyLandmarks& L = body.landmarks;
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, MotionController::kAPoseClip);

    // Sizing from the body: bodice hem at the natural waist (+ offset), hem width = waist girth with ease, skirt to
    // 5 cm below the knee joint, chest from the chest circumference with ease.
    {
        const SchoolUniformConfig c;
        const SchoolUniformParameters p = SchoolUniformGarments::parameters(L, J, c);
        const SetInSleeveTeeParameters& b = p.bodice.base;
        const float allowance = 2.0f * 3.14159265f * SchoolUniformGarments::kCollision;
        std::printf("METRIC sizing hemY=%.4f naturalWaistY=%.4f hem_girth=%.4f waist_girth=%.4f armpit_girth=%.4f chest=%.4f skirt=%.4f knee=%.4f\n",
                    b.hemY, L.naturalWaistY, 4.0f * b.hemX, L.naturalWaistGirth, 4.0f * b.armpitX, L.chestCircumference, p.skirtLength, J[kLeftKnee].y);
        CLO3D_CHECK(std::abs(b.hemY - (L.naturalWaistY + c.waistOffset)) < 1e-5f);
        CLO3D_CHECK(std::abs(4.0f * b.hemX - (L.naturalWaistGirth * (1.0f + c.waistEase) + allowance)) < 1e-4f);
        CLO3D_CHECK(std::abs(4.0f * b.armpitX - (L.chestCircumference * (1.0f + c.chestEase) + allowance)) < 1e-4f);
        CLO3D_CHECK(std::abs((b.hemY - p.skirtLength) - (J[kLeftKnee].y - 0.05f)) < 1e-4f);
    }

    for (bool tie : {true, false}) {
        SchoolUniformConfig c;
        c.tie = tie;
        const AvatarGarment g = SchoolUniformGarments::build(L, J, c);
        CLO3D_CHECK(g.sewn.warnings.empty() && g.sewn.missingBoundarySegments == 0);
        CLO3D_CHECK(g.pattern.panels.size() == (tie ? 12u : 11u) && g.sewn.seamsBuilt == 22);
        CLO3D_CHECK(g.fitPoseClip == MotionController::kAPoseClip && g.sim.iterations == SchoolUniformGarments::kIterations);
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(g.sewn, collider, g.sim));
        const FitReport r = sim.fit(g.fit);
        const UniformFrame f = uniformSeamGroups(sim);
        float lowest = 1e9f;
        for (size_t i = 0; i < SchoolUniformGarments::tieVertexBegin(g.sewn); ++i) lowest = std::min(lowest, sim.solver().positions[i].y);
        std::printf("METRIC fit tie=%d steps=%d finite=%d seam_gap_max_mm=%.3f waist_mm=%.3f sleeve_mm=%.3f collar_mm=%.3f other_mm=%.3f "
                    "stretch_p95=%.4f stretch_max=%.3f penetrating=%zu/%zu skirt_lowest_y=%.3f knee_y=%.3f ms=%.0f\n",
                    tie, r.steps, r.finite, r.maxSeamGap * 1000.0f, f.waistGap * 1000.0f, f.sleeveGap * 1000.0f, f.collarGap * 1000.0f, f.otherGap * 1000.0f,
                    r.strain.p95, r.strain.max, r.penetration.penetrating, r.penetration.particles, lowest, J[kLeftKnee].y, r.milliseconds);
        CLO3D_CHECK(r.finite && r.maxSeamGap < 0.004f && r.penetration.penetrating == 0 && r.strain.p95 < 0.10f);
        CLO3D_CHECK(f.waistGap < 0.004f && f.sleeveGap < 0.004f && f.collarGap < 0.004f);
        // The skirt hangs to about the configured hem (5 cm below the knee joint), not on the floor or above the knee.
        CLO3D_CHECK(lowest > J[kLeftKnee].y - 0.12f && lowest < J[kLeftKnee].y);
        if (!tie) continue;
        // Tie at rest: in front of the frock, outside the body, knot at the collar.
        TieMonitor m;
        m.init(g.sewn, sim);
        m.frame(sim, collider, J, 0.0f);
        const TieResult& t = m.result();
        printTie("fit", "A-pose", t, t.within(TieLimits{}));
        CLO3D_CHECK(t.finite && t.maxCrossing == 0 && t.maxInsideBody == 0 && t.maxKnotDrift < 1e-6f);
        CLO3D_CHECK(t.maxSwingDeg < 20.0f);   // hangs down the centre front
        // Knot height: on the fitted placket, within 5 cm below the fitted centre-front neck point (the bodice
        // vertex at the front-left neckline / centre-front corner), not above it (no tie-through-collar).
        const float cfNeck = BlousePatternGenerator::centreFrontNeckY(SchoolUniformGarments::parameters(L, J, c).bodice);
        size_t cfv = 0;
        float bestD = 1e9f;
        for (size_t i = 0; i < g.sewn.flatMesh.vertices.size(); ++i) {
            if (g.sewn.vertexPanel[i] != 0) continue;
            const float d = glm::length(Vec2(g.sewn.flatMesh.vertices[i]) - Vec2(0.0f, cfNeck));
            if (d < bestD) { bestD = d; cfv = i; }
        }
        float knotY = 0.0f;
        for (size_t i : m.knot()) knotY += sim.solver().positions[i].y / static_cast<float>(m.knot().size());
        const float neckY = sim.solver().positions[cfv].y;
        std::printf("METRIC tie_knot knot_y=%.4f fitted_centre_front_neck_y=%.4f pattern_centre_front_neck_y=%.4f\n", knotY, neckY, cfNeck);
        CLO3D_CHECK(bestD < 0.005f && knotY < neckY + 0.005f && knotY > neckY - 0.05f);
    }
    std::printf("PASS: school uniform fitting\n");
    return 0;
}
