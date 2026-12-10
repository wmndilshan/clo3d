// The supplementary clearance report of the motion harness is read-only (2026-11-23, phase 9;
// BODY_CLOTH_CONTACT_AND_EXTERIOR_HULL_VALIDATION.md section C, MotionClearanceReport.h).
//
// One garment (briefs, the registered construction and fit), one clip (Jump), 4 substeps, played three times through
// test::run():
//   A  report off (clearanceReport = 0);
//   B  report level 2 (discrete every frame + swept every substep);
//   C  report level 2 again.
// Checks:
//   1. A and B are bit-identical: every particle position at the end and every gated metric (the report never changes the
//      trajectory or the gate);
//   2. B and C give the identical report (deterministic for an identical build and input; timings excluded);
//   3. the report covers the run: one discrete scan per frame, one swept test per substep;
//   4. A carries no report (off by default), and the gated within() outcome is the same with and without it.
#include "MotionClothHarness.h"
#include "fitting/BriefsGarments.h"
#include <cstring>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

namespace {

bool sameSummary(const ClearanceSummary& a, const ClearanceSummary& b) {
    return a.measured == b.measured && a.level == b.level && a.frames == b.frames && a.fitOffset == b.fitOffset && a.motionOffset == b.motionOffset &&
           a.trisIntersectingWorst == b.trisIntersectingWorst && a.trisHiddenWorst == b.trisHiddenWorst && a.edgesCrossWorst == b.edgesCrossWorst &&
           a.edgesHiddenWorst == b.edgesHiddenWorst && a.bodyEdgesCrossWorst == b.bodyEdgesCrossWorst && a.trisIntersectingFrame == b.trisIntersectingFrame &&
           a.trisHiddenFrame == b.trisHiddenFrame && a.indeterminateWorst == b.indeterminateWorst && a.degenerateTrisWorst == b.degenerateTrisWorst &&
           a.notFoundWorst == b.notFoundWorst && a.vertexInsideWorst == b.vertexInsideWorst && a.sampleInsideTrisWorst == b.sampleInsideTrisWorst &&
           a.interiorOnlyTrisWorst == b.interiorOnlyTrisWorst && a.vertexWithinOffsetWorst == b.vertexWithinOffsetWorst &&
           a.framesWithIntersection == b.framesWithIntersection && a.framesWithHidden == b.framesWithHidden && a.minVertexSd == b.minVertexSd &&
           a.minEdgeMidSd == b.minEdgeMidSd && a.minTriSampled == b.minTriSampled && a.worstClothTriangle == b.worstClothTriangle &&
           a.worstBodyTriangle == b.worstBodyTriangle && a.worstSegment == b.worstSegment && a.recordsBySegment == b.recordsBySegment &&
           a.substeps == b.substeps && a.sweptVf == b.sweptVf && a.sweptFv == b.sweptFv && a.sweptEe == b.sweptEe &&
           a.sweptIndeterminate == b.sweptIndeterminate && a.tunnellingVertices == b.tunnellingVertices && a.sweptDegenerate == b.sweptDegenerate &&
           a.substepsWithCrossing == b.substepsWithCrossing;
}

bool sameGated(const MotionClothResult& a, const MotionClothResult& b) {
    return a.finite == b.finite && a.worstPenetrating == b.worstPenetrating && a.particles == b.particles && a.worstFraction == b.worstFraction &&
           a.worstDepth == b.worstDepth && a.worstGap == b.worstGap && a.worstP95 == b.worstP95 && a.worstMax == b.worstMax && a.maxSpeed == b.maxSpeed &&
           a.maxCorrection == b.maxCorrection && a.worstFitP95 == b.worstFitP95 && a.worstRmsDepth == b.worstRmsDepth && a.worstMeanDepth == b.worstMeanDepth &&
           a.worstGapTime == b.worstGapTime && a.worstP95Time == b.worstP95Time && a.worstDepthTime == b.worstDepthTime &&
           a.worstPenetratingTime == b.worstPenetratingTime && a.frames == b.frames && a.finalGap == b.finalGap && a.finalP95 == b.finalP95 &&
           a.finalDepth == b.finalDepth && a.finalPenetrating == b.finalPenetrating && a.worstP95Panel == b.worstP95Panel &&
           a.worstPenetratingSegment == b.worstPenetratingSegment && a.nonFiniteParticles == b.nonFiniteParticles;
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    const NamedClip* jump = nullptr;
    for (const auto& c : clips) if (c.name == "Jump") jump = &c;
    CLO3D_CHECK(jump != nullptr);

    const AvatarGarment g = BriefsGarments::build(body.landmarks, BriefsStyle::briefs());
    CLO3D_CHECK(g.sewn.warnings.empty() && g.sewn.missingBoundarySegments == 0);
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, g.fitPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    CLO3D_CHECK(fit.finite);

    RunOptions opt;
    opt.overlapCulling = true;
    opt.substeps = 4;
    opt.fitPoseClip = g.fitPoseClip;
    opt.clearanceReport = 0;
    const MotionClothResult a = run(body, fitted, *jump, opt);
    opt.clearanceReport = 2;
    const MotionClothResult b = run(body, fitted, *jump, opt);
    const MotionClothResult c = run(body, fitted, *jump, opt);

    printResult("clearance_report_off", "briefs", jump->name, a, a.within(Limits{}), false);
    printResult("clearance_report_on", "briefs", jump->name, b, b.within(Limits{}), false);

    // 1. Read-only: bit-identical trajectory and gated metrics.
    CLO3D_CHECK(a.finalPositions.size() == b.finalPositions.size() && !a.finalPositions.empty());
    CLO3D_CHECK(std::memcmp(a.finalPositions.data(), b.finalPositions.data(), a.finalPositions.size() * sizeof(Vec3)) == 0);
    CLO3D_CHECK(sameGated(a, b));
    CLO3D_CHECK(a.within(Limits{}) == b.within(Limits{}));
    // 2. Deterministic report.
    CLO3D_CHECK(std::memcmp(b.finalPositions.data(), c.finalPositions.data(), b.finalPositions.size() * sizeof(Vec3)) == 0);
    CLO3D_CHECK(sameSummary(b.clearance, c.clearance));
    // 3. Coverage.
    CLO3D_CHECK(b.clearance.measured && b.clearance.level == 2);
    CLO3D_CHECK(b.clearance.frames == b.frames);
    CLO3D_CHECK(b.clearance.substeps == static_cast<size_t>(b.frames) * static_cast<size_t>(opt.substeps));
    CLO3D_CHECK(b.clearance.motionOffset == g.sim.thickness && b.clearance.fitOffset == g.sim.thickness);
    // 4. Off by default / when 0.
    CLO3D_CHECK(!a.clearance.measured);
    std::printf("METRIC clearance_report_readonly positions_identical=1 gated_identical=1 report_deterministic=1 frames=%d substeps=%zu "
                "tris_x_worst=%zu tris_hidden_worst=%zu swept_crossings=%zu tunnelling=%zu indeterminate_worst=%zu swept_indeterminate=%zu\n",
                b.frames, b.clearance.substeps, b.clearance.trisIntersectingWorst, b.clearance.trisHiddenWorst, b.clearance.sweptCrossings(),
                b.clearance.tunnellingVertices, b.clearance.indeterminateWorst, b.clearance.sweptIndeterminate);
    std::printf("test_motion_clearance_report passed\n");
    return 0;
}
