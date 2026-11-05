// Multi-garment validation matrix (MULTI_GARMENT_VALIDATION.md): every garment the desktop app offers, fitted as the
// app fits it (same factory, fitting pose, collider and per-garment ClothSimSettings), run through ZD_ECN clips at a
// given quality with SMPL pose correctives and the overlap-aware collider. Every metric is measured every frame by
// MotionClothHarness::run. Limits are the unchanged motion-test limits (Limits{}); nothing is relaxed here.
//
// usage: multi_garment_validation <setin|tee|skirt|aline|jeans|shorts|blouse> <substeps: 4|8> [clip index]
// output: one "MATRIX ..." line per clip, plus a "FIT ..." line.
#include "MotionClothHarness.h"
#include "fitting/BlouseGarments.h"
#include "fitting/TrouserGarments.h"
#include <cstring>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) { std::puts("usage: multi_garment_validation <garment> <substeps> [clip]"); return 2; }
    const std::string garment = argv[1];
    const int substeps = std::atoi(argv[2]);
    const int only = argc > 3 ? std::atoi(argv[3]) : -1;
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const BodyLandmarks& L = body.landmarks;
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);

    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const auto& aJoints = aPose.evaluation().jointPositions;
    AvatarGarment g;
    if (garment == "setin") g = AvatarGarments::setInSleeveTee(L, aJoints);
    else if (garment == "tee") g = AvatarGarments::fittedTee(L);
    else if (garment == "skirt") g = AvatarGarments::circleSkirt(L, 0.5f);
    else if (garment == "aline") g = AvatarGarments::skirt(L);
    else if (garment == "jeans") g = TrouserGarments::jeans(L);
    else if (garment == "shorts") g = TrouserGarments::shorts(L);
    else if (garment == "blouse") g = BlouseGarments::blouse(L, aJoints);
    else { std::printf("unknown garment %s\n", garment.c_str()); return 2; }
    CLO3D_CHECK(g.sewn.warnings.empty());

    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, g.fitPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    std::printf("FIT garment=%s particles=%zu seams=%zu steps=%d finite=%d seam_gap_max_mm=%.3f stretch_p95=%.4f stretch_max=%.4f "
                "penetrating=%zu fit_ms=%.0f density=%.2f friction=%.2f seam_passes=%d\n", garment.c_str(), g.sewn.flatMesh.vertices.size(),
                g.sewn.seamsBuilt, fit.steps, fit.finite, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.strain.max, fit.penetration.penetrating,
                fit.milliseconds, g.sim.density, g.sim.friction, g.sim.postCollisionSeamPasses);

    RunOptions opt;
    opt.overlapCulling = true;
    opt.substeps = substeps;
    opt.fitPoseClip = g.fitPoseClip;
    const Limits limits;
    for (size_t c = 0; c < clips.size(); ++c) {
        if (only >= 0 && static_cast<int>(c) != only) continue;
        const MotionClothResult r = run(body, fitted, clips[c], opt);
        std::string name = clips[c].name;
        for (char& ch : name) if (ch == ' ') ch = '_';
        std::printf("MATRIX garment=%s quality=%s clip=%s within=%d finite=%d nonfinite=%zu frames=%d "
                    "stretch_p95=%.3f@%.2fs stretch_max=%.2f@%.2fs seam_gap_mm=%.2f@%.2fs "
                    "depth_max_mm=%.2f@%.2fs depth_mean_mm=%.2f depth_rms_mm=%.2f penetrating=%zu/%zu@%.2fs speed_max=%.2f "
                    "step_ms=%.1f step_ms_max=%.1f final_gap_mm=%.2f final_p95=%.3f final_penetrating=%zu final_depth_mm=%.2f\n",
                    garment.c_str(), substeps == 8 ? "accurate" : substeps == 4 ? "interactive" : "custom", name.c_str(), r.within(limits),
                    r.finite, r.nonFiniteParticles, r.frames, r.worstP95, r.worstP95Time, r.worstMax, r.worstMaxTime, r.worstGap * 1000.0f,
                    r.worstGapTime, r.worstDepth * 1000.0f, r.worstDepthTime, r.worstMeanDepth * 1000.0f, r.worstRmsDepth * 1000.0f,
                    r.worstPenetrating, r.particles, r.worstPenetratingTime, r.maxSpeed, r.stepMs, r.worstStepMs, r.finalGap * 1000.0f,
                    r.finalP95, r.finalPenetrating, r.finalDepth * 1000.0f);
    }
    return 0;
}
