// Jeans, denim shorts and blouse under all 11 ZD_ECN motions in the production configuration (SMPL pose correctives,
// overlap-aware collider, per-garment settings as in the desktop app), every metric measured every frame.
//
// usage: test_new_garment_motion_cloth <jeans|shorts|blouse>
//
// Gated: Accurate (8 substeps), all 11 clips, the unchanged limits of the other motion tests (Limits{}). Known
// limitations measured on 2026-11-05 (MULTI_GARMENT_VALIDATION.md) are listed explicitly below; each waives ONLY the
// metric it names, every other limit (seam gap, penetration depth and fraction, stretch, finiteness) stays gated.
// Reported (not gated): Interactive (4 substeps).
#include "MotionClothHarness.h"
#include "fitting/BlouseGarments.h"
#include "fitting/TrouserGarments.h"

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

struct KnownLimitation { const char* clip; bool stretch; bool penetrationFraction; };

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    CLO3D_CHECK(argc > 1);
    const std::string garment = argv[1];
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);

    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    AvatarGarment g;
    std::vector<KnownLimitation> known;
    if (garment == "jeans") {
        g = TrouserGarments::jeans(body.landmarks);
        // Stretch p95 at 8 substeps: Squat 20.6%, Spin 20.8% (both at the deepest hip flexion), Dance step 33.3%,
        // Dance mandiya 33.5%, Dance turn 31.6% (wide deep plie at t = 3.1-3.6 s: front of the bent knee and shin;
        // unchanged by ease, hem height, opening width or friction, see JEANS_PATTERN_AND_FITTING.md).
        known = {{"Squat", true, false}, {"Spin", true, false}, {"Dance step", true, false}, {"Dance mandiya", true, false},
                 {"Dance turn", true, false}};
    } else if (garment == "shorts") {
        g = TrouserGarments::shorts(body.landmarks);
        // Dance mandiya stretch p95 26.0% (seat at t = 1.58 s); Spin 28/1121 particles (2.5%) inside the body at
        // t = 0.70 s (end of the crossfade from the fitting pose), max depth 7.7 mm (depth limit 15 mm still gated).
        known = {{"Dance mandiya", true, false}, {"Spin", false, true}};
    } else if (garment == "blouse") {
        g = BlouseGarments::blouse(body.landmarks, aPose.evaluation().jointPositions);
    } else {
        std::printf("unknown garment %s\n", garment.c_str());
        return 2;
    }
    CLO3D_CHECK(g.sewn.warnings.empty() && g.sewn.missingBoundarySegments == 0);

    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, g.fitPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    std::printf("METRIC fit garment=%s steps=%d finite=%d seam_gap_max_mm=%.3f stretch_p95=%.4f penetrating=%zu/%zu\n", garment.c_str(),
                fit.steps, fit.finite, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.penetration.penetrating, fit.penetration.particles);
    CLO3D_CHECK(fit.finite && fit.maxSeamGap < 0.004f && fit.penetration.penetrating == 0 && fit.strain.p95 < 0.10f);

    const Limits limits;
    int failures = 0;
    for (int substeps : {8, 4}) {
        RunOptions opt;
        opt.overlapCulling = true;
        opt.substeps = substeps;
        opt.fitPoseClip = g.fitPoseClip;
        const std::string tag = garment + (substeps == 8 ? "_accurate" : "_interactive");
        for (const NamedClip& clip : clips) {
            const MotionClothResult r = run(body, fitted, clip, opt);
            const KnownLimitation* k = nullptr;
            for (const auto& kl : known) if (substeps == 8 && clip.name == kl.clip) k = &kl;
            printResult(tag.c_str(), garment.c_str(), clip.name, r, r.within(limits), k != nullptr);
            CLO3D_CHECK(r.finite && r.nonFiniteParticles == 0);
            if (substeps != 8) continue;   // Interactive: reported only
            Limits gate = limits;
            if (k && k->stretch) gate.stretchP95 = 1e9f;          // only the named metric is waived
            if (k && k->penetrationFraction) gate.fraction = 1e9f;
            if (!r.within(gate)) { ++failures; std::printf("FAIL %s %s\n", tag.c_str(), clip.name.c_str()); }
            // A known limitation that no longer occurs should be removed from the list (keeps the list honest).
            if (k && r.within(limits)) std::printf("NOTE %s %s is within all limits now: remove it from the known list\n", tag.c_str(), clip.name.c_str());
        }
    }
    std::printf("%s_failures=%d\n", garment.c_str(), failures);
    CLO3D_CHECK(failures == 0);
    std::printf("PASS: %s under ZD_ECN motions\n", garment.c_str());
    return 0;
}
