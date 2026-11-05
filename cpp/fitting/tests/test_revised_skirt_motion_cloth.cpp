// Revised skirt (half-circle cut sized from SMPL measurements, SKIRT_SMPL_FITTING_ANALYSIS.md): construction, fit and
// all 11 ZD_ECN motions in the production configuration (SMPL pose correctives, overlap-aware collider), every metric
// measured every frame.
//
// Gated:   revised skirt, Accurate (8 substeps), all 11 clips, the unchanged limits of the other motion tests.
// Reported (not gated): revised skirt at Interactive (4 substeps); the old A-line skirt in the same configuration
//          (the regression reference that exceeded the stretch limit with pose correctives).
// Also gated: bitwise repeatability of one representative run.
#include "MotionClothHarness.h"
#include <cstring>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const BodyLandmarks& L = body.landmarks;
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);
    const Limits limits;

    // ---- construction -----------------------------------------------------------------------------------------
    const AvatarGarment skirt = AvatarGarments::circleSkirt(L, 0.5f);
    const SewnGarment& s = skirt.sewn;
    CLO3D_CHECK(s.seamsBuilt == 2 && s.warnings.empty() && s.missingBoundarySegments == 0);
    // Waist: the bound waistband edges measure the body's waistband girth + 5% ease (pattern, both panels).
    float waist = 0.0f;
    for (auto& [key, name] : s.edgeNames) {
        if (name != "Waist") continue;
        const auto& v = s.edgeVertices.at(key);
        for (size_t k = 1; k < v.size(); ++k) waist += glm::length(s.flatMesh.vertices[v[k]] - s.flatMesh.vertices[v[k - 1]]);
    }
    std::printf("revised skirt: body waistband girth %.3f m, hip girth %.3f m, pattern waist %.3f m, particles %zu\n",
                L.waistGirth, L.hipGirth, waist, s.flatMesh.vertices.size());
    CLO3D_CHECK(std::abs(waist - 1.05f * L.waistGirth) < 0.01f * L.waistGirth);   // polyline vs arc: < 1%
    // Side seams pair 1:1 and have equal length.
    for (const auto& seam : skirt.pattern.seams) {
        const auto& A = s.edgeVertices.at({0, seam.edgeA.value});
        const auto& B = s.edgeVertices.at({1, seam.edgeB.value});
        CLO3D_CHECK(A.size() == B.size());
    }

    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(s, collider, skirt.sim));
    const FitReport fit = fitted.fit(skirt.fit);
    std::printf("METRIC fit garment=revised_skirt steps=%d finite=%d initial_penetrations=%zu attachments=%zu seam_gap_max_mm=%.3f "
                "stretch_p95=%.4f stretch_max=%.4f penetrating=%zu/%zu fit_ms=%.0f\n", fit.steps, fit.finite, fit.initialPenetrationsResolved,
                fit.attachments, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.strain.max, fit.penetration.penetrating, fit.penetration.particles, fit.milliseconds);
    CLO3D_CHECK(fit.finite && fit.attachments > 0 && fit.maxSeamGap < 0.004f && fit.penetration.penetrating == 0 && fit.strain.p95 < 0.10f);
    // The bound waistband stays above the hip joints.
    float waistY = 0.0f;
    for (const auto& a : fitted.attachments()) waistY += fitted.solver().positions[a.particle].y;
    waistY /= static_cast<float>(fitted.attachments().size());
    CLO3D_CHECK(waistY > body.rig.restJoints[kLeftHip].y);

    // ---- motions ----------------------------------------------------------------------------------------------
    int failures = 0;
    RunOptions accurate; accurate.overlapCulling = true; accurate.substeps = 8;
    RunOptions interactive = accurate; interactive.substeps = 4;
    std::vector<Vec3> mandiyaFinal;
    for (const NamedClip& clip : clips) {
        const MotionClothResult r = run(body, fitted, clip, accurate);
        printResult("revised_skirt_accurate", "revised_skirt", clip.name, r, r.within(limits), false);
        CLO3D_CHECK(r.finite && r.nonFiniteParticles == 0);
        if (!r.within(limits)) ++failures;
        if (clip.name == "Dance mandiya") mandiyaFinal = r.finalPositions;
    }
    for (const NamedClip& clip : clips) {
        const MotionClothResult r = run(body, fitted, clip, interactive);
        printResult("revised_skirt_interactive", "revised_skirt", clip.name, r, r.within(limits), false);
        CLO3D_CHECK(r.finite);
    }

    // ---- repeatability: the same run again must be bitwise identical -------------------------------------------
    {
        const NamedClip* mandiya = nullptr;
        for (const auto& c : clips) if (c.name == "Dance mandiya") mandiya = &c;
        const MotionClothResult again = run(body, fitted, *mandiya, accurate);
        size_t differing = 0;
        for (size_t i = 0; i < again.finalPositions.size(); ++i)
            if (std::memcmp(&again.finalPositions[i], &mandiyaFinal[i], sizeof(Vec3)) != 0) ++differing;
        std::printf("METRIC repeat garment=revised_skirt clip=Dance_mandiya particles_differing_bitwise=%zu of %zu\n", differing, again.finalPositions.size());
        CLO3D_CHECK(differing == 0);
    }

    // ---- comparison: old A-line skirt, same production configuration (not gated) ------------------------------
    {
        const AvatarGarment old = AvatarGarments::skirt(L);
        DeformableBodyCollider c;
        buildBodyCollider(c, body, true);
        GarmentSimulation oldFitted;
        CLO3D_CHECK(oldFitted.setupSewn(old.sewn, c, old.sim));
        CLO3D_CHECK(oldFitted.fit(old.fit).finite);
        for (const NamedClip& clip : clips) {
            const MotionClothResult r = run(body, oldFitted, clip, accurate);
            printResult("old_skirt_accurate", "old_aline_skirt", clip.name, r, r.within(limits), false);
            CLO3D_CHECK(r.finite);
        }
    }
    std::printf("revised_skirt_failures=%d\n", failures);
    CLO3D_CHECK(failures == 0);
    std::puts("PASS: revised skirt under ZD_ECN motions");
    return 0;
}
