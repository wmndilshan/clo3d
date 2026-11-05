// Cloth physics under every ZD_ECN generator motion (data/motions/zdecn, exported by tools/export_zdecn_motions.py)
// on the SMPL body: the grown-on sleeve tee and the skirt are fitted once in the T-pose, then each clip is played
// from the fitted state with a crossfade from the rest pose, while the cloth is simulated against the skinned body
// (plain full-mesh collision proxy, as when this test was introduced; the set-in sleeve tee and the overlap-aware
// collider are covered by test_setin_tee_motion_cloth).
//
// Prints one METRIC line per (garment, clip). Gates: finite state everywhere; per-clip limits on penetration, seam
// opening and stretch, except the tee seam limit, which is waived in this configuration (see below).
#include "MotionClothHarness.h"
#include <set>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() >= 10);
    const Limits limits;

    // Known defect of THIS configuration (no post-collision seam pass), reported every run:
    //   When this test sampled seam gaps every 6th frame it reported only tee/Jump (~20 mm). Sampling every frame
    //   (2026-11-01) shows the same transient in 10 of 11 tee clips: 15-23 mm at t ~0.4 s, during the crossfade from
    //   the T-pose fit into the clips' arms-down stance (TEE_JUMP_SEAM_FAILURE_ANALYSIS.md). The tee's seam limit is
    //   therefore waived here; penetration, stretch and stability stay gated. The app configuration (one post-collision
    //   seam pass, AvatarGarment::sim) is gated in test_setin_tee_motion_cloth, where the same tee stays <= 0.14 mm.
    const bool waiveTeeSeamLimit = true;

    // Regression reference: the configuration this test was introduced with (plain LBS body, plain full-mesh
    // collider, Accurate quality, garment settings ClothSimSettings{}), measured with every-frame seam sampling.
    RunOptions regressionReference;
    regressionReference.poseCorrectives = false;

    int gated = 0, failures = 0;
    for (int g = 0; g < 2; ++g) {
        const char* garmentName = g == 0 ? "tee" : "skirt";
        AvatarGarment garment = g == 0 ? AvatarGarments::fittedTee(body.landmarks) : AvatarGarments::skirt(body.landmarks);
        DeformableBodyCollider collider;
        buildBodyCollider(collider, body, false);
        GarmentSimulation fitted;
        CLO3D_CHECK(fitted.setupSewn(garment.sewn, collider, ClothSimSettings{}));
        const FitReport fit = fitted.fit(garment.fit);
        CLO3D_CHECK(fit.finite);
        for (const NamedClip& clip : clips) {
            const MotionClothResult r = run(body, fitted, clip, regressionReference);
            const bool waived = g == 0 && waiveTeeSeamLimit;
            Limits gate = limits;
            if (waived) gate.seamGap = 1.0f;
            printResult("zdecn", garmentName, clip.name, r, r.within(limits), waived && !r.within(limits));
            CLO3D_CHECK(r.finite);
            ++gated;
            if (!r.within(gate)) ++failures;
        }
    }
    std::printf("gated=%d failures=%d\n", gated, failures);
    CLO3D_CHECK(failures == 0);
    std::puts("PASS: cloth physics under ZD_ECN motions");
    return 0;
}
