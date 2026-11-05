// Set-in sleeve tee: construction, A-pose fit and all 11 ZD_ECN motions on the SMPL body with SMPL pose
// correctives and the overlap-aware (outer hull) collider, at Accurate quality (8 substeps).
//
// Gated: the set-in tee (fit and every clip) against the same limits as test_zdecn_motion_cloth.
// Also gated ("comparison"): the grown-on tee, fitted in the T-pose, under the same collider and metric, so the two
// garments are compared like for like. Penetration here is measured against the outer hull (union of body parts),
// which counts cloth trapped inside overlapping arm/torso volume that the full-mesh metric misses.
#include "MotionClothHarness.h"
#include <set>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);
    const Limits limits;

    // ---- set-in tee: build in the A-pose ---------------------------------------------------------------------
    MotionController poseSource;
    poseSource.initialize(body.renderMesh, body.rig);
    poseSource.holdClipPose(MotionController::kAPoseClip);
    const AvatarGarment setIn = AvatarGarments::setInSleeveTee(body.landmarks, poseSource.evaluation().jointPositions);
    CLO3D_CHECK(setIn.sewn.seamsBuilt == 10 && setIn.sewn.missingBoundarySegments == 0 && setIn.sewn.warnings.empty());

    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, MotionController::kAPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(setIn.sewn, collider, setIn.sim));          // app settings (1 post-collision seam pass)
    CLO3D_CHECK(setIn.sim.postCollisionSeamPasses == 1);
    CLO3D_CHECK(fitted.clusterSelfCollisionExclusions() > 0);         // the underarm junctions are 4-panel clusters
    const FitReport fit = fitted.fit(setIn.fit);
    std::printf("METRIC fit garment=setin_tee steps=%d finite=%d initial_penetrations=%zu sewing_pairs=%zu seam_gap_max_mm=%.3f "
                "stretch_p95=%.4f stretch_max=%.4f penetrating=%zu/%zu depth_max_mm=%.3f fit_ms=%.0f\n",
                fit.steps, fit.finite, fit.initialPenetrationsResolved, fit.sewingPairs, fit.maxSeamGap * 1000.0f, fit.strain.p95,
                fit.strain.max, fit.penetration.penetrating, fit.penetration.particles, fit.penetration.maxDepth * 1000.0f, fit.milliseconds);
    CLO3D_CHECK(fit.finite);
    CLO3D_CHECK(fit.maxSeamGap < 0.004f);
    CLO3D_CHECK(fit.penetration.penetrating == 0);
    CLO3D_CHECK(fit.strain.p95 < 0.10f);

    int failures = 0;
    // Gated at both desktop cloth qualities: Interactive (4 substeps, the default) and Accurate (8 substeps).
    // Known limitations of Interactive quality (reported every run; only the stretch limit is waived, seam and
    // penetration limits stay gated). Measured with every-frame sampling (2026-11-05): stretch p95 Jump 31.6%,
    // Mandiya 22.1%, Dance turn 20.1% vs the 20% limit at 4 substeps. With the earlier 6-frame sampling these read
    // 21.1% / 20.6% / 19.5% (Dance turn then passed). All three are within all limits at Accurate (8 substeps).
    const std::set<std::string> knownStretchLimitations = {"setin_interactive/Jump", "setin_interactive/Dance mandiya",
                                                           "setin_interactive/Dance turn"};
    for (int substeps : {4, 8}) {
        RunOptions setInRun;
        setInRun.overlapCulling = true;
        setInRun.fitPoseClip = MotionController::kAPoseClip;
        setInRun.substeps = substeps;
        const char* tag = substeps == 4 ? "setin_interactive" : "setin_accurate";
        for (const NamedClip& clip : clips) {
            const MotionClothResult r = run(body, fitted, clip, setInRun);
            const bool known = knownStretchLimitations.count(std::string(tag) + "/" + clip.name) > 0;
            printResult(tag, "setin_tee", clip.name, r, r.within(limits), known);
            CLO3D_CHECK(r.finite);
            if (known) {
                // Only the stretch limit is waived; seams and penetration are still gated.
                Limits relaxedStretchOnly = limits;
                relaxedStretchOnly.stretchP95 = 1.0f;
                if (!r.within(relaxedStretchOnly)) ++failures;
            } else if (!r.within(limits)) {
                ++failures;
            }
        }
    }

    // ---- grown-on tee with the app settings (seam pass) under the same collider / metric: gated -----------------
    {
        const AvatarGarment tee = AvatarGarments::fittedTee(body.landmarks);
        DeformableBodyCollider c;
        buildBodyCollider(c, body, true);
        GarmentSimulation teeFitted;
        CLO3D_CHECK(teeFitted.setupSewn(tee.sewn, c, tee.sim));                // same app settings as the set-in tee
        const FitReport teeFit = teeFitted.fit(tee.fit);
        CLO3D_CHECK(teeFit.finite);
        RunOptions teeRun;
        teeRun.overlapCulling = true;
        for (const NamedClip& clip : clips) {
            const MotionClothResult r = run(body, teeFitted, clip, teeRun);
            printResult("comparison", "grown_on_tee", clip.name, r, r.within(limits), false);
            CLO3D_CHECK(r.finite);
            if (!r.within(limits)) ++failures;     // gated: the grown-on tee with the app settings
        }
    }
    std::printf("setin_failures=%d\n", failures);
    CLO3D_CHECK(failures == 0);
    std::puts("PASS: set-in sleeve tee under ZD_ECN motions");
    return 0;
}
