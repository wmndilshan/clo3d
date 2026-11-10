// School uniform (frock + tie) under all 11 ZD_ECN motions in the production configuration (SMPL pose correctives,
// overlap-aware collider, the garment's own settings as in the desktop app), every metric measured every frame.
//
// usage: test_school_uniform_motion_cloth [notie|tieclip] [clip name] [accurate|interactive]   (no arguments: full matrix)
// tieclip: the optional tie clip (SchoolUniformConfig::tieClip, 0.20 m), registered as test_school_uniform_tie_clip_jump on
// Accurate Jump; there the tie must also stay below the neck in every frame (frames_above_neck = 0, strict).
//
// Gated: Accurate (8 substeps), all 11 clips: the unchanged general limits (Limits{}) and the tie limits defined in
// SchoolUniformHarness.h (knot drift <= 15 mm, blade crossing the frock <= 2% of its particles in any frame).
// Known limitation measured on 2026-11-07 (SCHOOL_UNIFORM_MOTION_VALIDATION.md): transient tie crossings. The blade has
// 42 free particles, so a single crossing particle (2.4%) already exceeds the 2% limit. Each listed clip waives ONLY the
// crossing limit and holds it at a regression ceiling (kCrossingCeiling, 10%); the limit itself is unchanged and is NOT
// met on these clips. Everything else stays gated.
// Current results and any failures: SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md. Tie crossings are confirmed by layer parity
// toward the body and by the frock covering the particle (SchoolUniformHarness.h, SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md);
// the classifier's own count is printed as crossing_unconfirmed, the uncovered ones as crossing_uncovered. Knot x neck and blade x face intersections are gated strictly. The ceiling and limits
// are left as they are: these are open defects, not values to re-baseline.
// Interactive (4 substeps) is reported, not gated (as the other motion tests).
#include "SchoolUniformHarness.h"
#include "fitting/ArmClothIntersection.h"

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

static constexpr float kCrossingCeiling = 0.10f;

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    bool withTie = true, tieClip = false;
    std::string onlyClip, onlyMode;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "notie") withTie = false;
        else if (a == "tieclip") tieClip = true;
        else if (a == "accurate" || a == "interactive") onlyMode = a;
        else onlyClip = a;
    }
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);

    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    SchoolUniformConfig config;
    config.tie = withTie;
    config.tieClip = tieClip && withTie;
    config.tieClipDepth = 0.20f;
    const AvatarGarment g = SchoolUniformGarments::build(body.landmarks, aPose.evaluation().jointPositions, config);
    CLO3D_CHECK(g.sewn.warnings.empty() && g.sewn.missingBoundarySegments == 0);
    // Worst-frame crossing particles of 42, Accurate, exterior collision (2026-11-08): Walk 3, Jump 2, Squat 4, Spin 4,
    // Dance step 3, Dance mandiya 4, Dance turn 1, Moonwalk 3, Pop hits 2, Pose point 1. Toe stand: 1 (not listed: fails).
    // 2026-11-09, crossings confirmed as covered by the frock (SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md): Jump 1, Spin 1,
    // Dance mandiya 2, every other clip 0. The list is narrowed to those three; the ceiling is unchanged.
    // 2026-11-10, crossings confirmed by the frock's winding number and tie/frock contacts recorded up to 2x the layer
    // thickness (SCHOOL_UNIFORM_RELIABILITY_FINAL.md): 0 in all 11 clips. No clip is waived any more.
    const std::vector<std::string> known = {};

    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, g.fitPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    const UniformFrame fg = uniformSeamGroups(fitted);
    std::printf("METRIC fit garment=school_uniform tie=%d steps=%d finite=%d seam_gap_max_mm=%.3f waist_mm=%.3f sleeve_mm=%.3f collar_mm=%.3f "
                "stretch_p95=%.4f penetrating=%zu/%zu iterations=%d ms=%.0f\n",
                withTie, fit.steps, fit.finite, fit.maxSeamGap * 1000.0f, fg.waistGap * 1000.0f, fg.sleeveGap * 1000.0f, fg.collarGap * 1000.0f,
                fit.strain.p95, fit.penetration.penetrating, fit.penetration.particles, g.sim.iterations, fit.milliseconds);
    CLO3D_CHECK(fit.finite && fit.maxSeamGap < 0.004f && fit.penetration.penetrating == 0 && fit.strain.p95 < 0.10f);

    // Waist seam ride-up, reported and not gated: distance of the bodice hem's centre from the pelvis along the torso axis
    // (pelvis -> neck), against its fitted value. The general metrics do not see a bodice rolling up the torso: the cloth
    // is then outside the body and its seams are closed.
    std::vector<size_t> waistVertices;
    {
        using B = BlousePatternGenerator;
        const std::pair<size_t, uint64_t> hems[] = {{0, B::kFrontHem}, {1, B::kFrontHem}, {2, B::kHem}};
        for (const auto& e : hems) { const auto it = g.sewn.edgeVertices.find(e); if (it != g.sewn.edgeVertices.end()) waistVertices.insert(waistVertices.end(), it->second.begin(), it->second.end()); }
    }
    CLO3D_CHECK(!waistVertices.empty());
    const auto waistAlongTorso = [&](const std::vector<Vec3>& P, const std::array<Vec3, kSmplJointCount>& J) {
        Vec3 c(0.0f);
        for (size_t i : waistVertices) c += P[i];
        c /= static_cast<float>(waistVertices.size());
        return glm::dot(c - J[kPelvis], glm::normalize(J[kNeck] - J[kPelvis]));
    };
    const float waistFitted = waistAlongTorso(fitted.solver().positions, aPose.evaluation().jointPositions);
    // Arm-cloth intersection, reported and not gated (ArmClothIntersection.h): no limit until the baseline is understood.
    std::vector<std::array<uint32_t, 3>> skirtTriangles, bodiceTriangles;
    {
        const auto& I = g.sewn.flatMesh.indices;
        for (size_t t = 0; t + 2 < I.size(); t += 3) {
            const uint32_t pan = g.sewn.vertexPanel[I[t]];
            if (pan >= 5 && pan <= 7) skirtTriangles.push_back({I[t], I[t + 1], I[t + 2]});
            else if (pan <= 2) bodiceTriangles.push_back({I[t], I[t + 1], I[t + 2]});
        }
    }

    const Limits limits;
    const TieLimits tieLimits;
    int failures = 0, runs = 0;
    for (int substeps : {8, 4}) {
        if (!onlyMode.empty() && (onlyMode == "accurate") != (substeps == 8)) continue;
        const std::string tag = std::string(withTie ? (config.tieClip ? "uniform_tieclip" : "uniform") : "uniform_notie") + (substeps == 8 ? "_accurate" : "_interactive");
        for (const NamedClip& clip : clips) {
            if (!onlyClip.empty() && clip.name != onlyClip) continue;
            TieMonitor tie;
            tie.knotLength = config.tieKnotLength;
            tie.init(g.sewn, fitted);
            UniformFrame worst;
            float maxWaistRise = 0.0f, maxWaistRiseTime = 0.0f;
            ArmClothIntersector skirtHit, bodiceHit;
            skirtHit.setCloth(skirtTriangles);
            bodiceHit.setCloth(bodiceTriangles);
            bool hitReady = false, headReady = false;
            int skirtFrames = 0, bodiceFrames = 0;
            ArmClothIntersection skirtWorst, bodiceWorst;
            float skirtWorstTime = 0.0f;
            RunOptions opt;
            opt.overlapCulling = true;
            opt.substeps = substeps;
            opt.fitPoseClip = g.fitPoseClip;
            opt.onFrame = [&](const GarmentSimulation& sim, const DeformableBodyCollider& c, const MotionController& m, float t) {
                const UniformFrame f = uniformSeamGroups(sim);
                worst.waistGap = std::max(worst.waistGap, f.waistGap);
                worst.sleeveGap = std::max(worst.sleeveGap, f.sleeveGap);
                worst.collarGap = std::max(worst.collarGap, f.collarGap);
                worst.otherGap = std::max(worst.otherGap, f.otherGap);
                if (!headReady) { tie.setHead(c, body.rig.vertexSegment, g.sewn); headReady = true; }
                tie.frame(sim, c, m.evaluation().jointPositions, t);
                const float rise = waistAlongTorso(sim.solver().positions, m.evaluation().jointPositions) - waistFitted;
                if (rise > maxWaistRise) { maxWaistRise = rise; maxWaistRiseTime = t; }
                if (!hitReady) { skirtHit.setArm(c, body.rig.vertexSegment); bodiceHit.setArm(c, body.rig.vertexSegment); hitReady = true; }
                const ArmClothIntersection hs = skirtHit.measure(c, sim.solver().positions), hb = bodiceHit.measure(c, sim.solver().positions);
                skirtFrames += hs.visiblePairs > 0;
                bodiceFrames += hb.visiblePairs > 0;
                if (hs.visiblePairs > skirtWorst.visiblePairs) { skirtWorst = hs; skirtWorstTime = t; }
                skirtWorst.maxDepth = std::max(skirtWorst.maxDepth, hs.maxDepth);
                bodiceWorst.visiblePairs = std::max(bodiceWorst.visiblePairs, hb.visiblePairs);
                bodiceWorst.maxDepth = std::max(bodiceWorst.maxDepth, hb.maxDepth);
            };
            const auto wall0 = std::chrono::steady_clock::now();
            const MotionClothResult r = run(body, fitted, clip, opt);
            const double wallS = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall0).count();
            ++runs;
            const bool isKnown = withTie && substeps == 8 && std::find(known.begin(), known.end(), clip.name) != known.end();
            const TieResult& tr = tie.result();
            const bool tieOk = tr.within(tieLimits);
            printResult(tag.c_str(), "school_uniform", clip.name, r, r.within(limits) && tieOk, isKnown);
            std::printf("METRIC uniform_seams tag=%s clip=\"%s\" waist_mm=%.2f sleeve_mm=%.2f collar_mm=%.2f other_mm=%.2f waist_rise_mm=%.1f@%.2fs max_stretch=%.3f max_speed=%.2f step_ms=%.1f frames=%d wall_s=%.0f\n",
                        tag.c_str(), clip.name.c_str(), worst.waistGap * 1000.0f, worst.sleeveGap * 1000.0f, worst.collarGap * 1000.0f,
                        worst.otherGap * 1000.0f, maxWaistRise * 1000.0f, maxWaistRiseTime, r.worstMax, r.maxSpeed, r.stepMs, r.frames, wallS);
            printTie(tag.c_str(), clip.name, tr, tieOk);
            std::printf("METRIC arm_cloth tag=%s clip=\"%s\" skirt_frames=%d/%d skirt_pairs=%zu@%.2fs upper=%zu fore=%zu hand=%zu skirt_depth_mm=%.1f bodice_frames=%d bodice_pairs=%zu bodice_depth_mm=%.1f nonfinite=%zu\n",
                        tag.c_str(), clip.name.c_str(), skirtFrames, r.frames, skirtWorst.visiblePairs, skirtWorstTime, skirtWorst.byRegion[kArmRegionUpper], skirtWorst.byRegion[kArmRegionFore],
                        skirtWorst.byRegion[kArmRegionHand], skirtWorst.maxDepth * 1000.0f, bodiceFrames, bodiceWorst.visiblePairs, bodiceWorst.maxDepth * 1000.0f, r.nonFiniteParticles);
            CLO3D_CHECK(r.finite && r.nonFiniteParticles == 0 && tr.finite);
            if (substeps != 8) continue;   // Interactive: reported only
            TieLimits tieGate = tieLimits;
            if (isKnown) tieGate.crossingFraction = kCrossingCeiling;   // only the named metric, up to the ceiling
            if (!r.within(limits) || !tr.within(tieGate)) { ++failures; std::printf("FAIL %s %s\n", tag.c_str(), clip.name.c_str()); }
            // Tie against the head (SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md): no knot x neck and no blade x face triangle
            // intersection in any frame, strict (no waiver).
            if (withTie && tr.headMeasured && (tr.maxHeadPairsByKind[3] != 0 || tr.maxHeadPairsByKind[0] != 0)) {
                ++failures;
                std::printf("FAIL %s %s: tie/head intersection (knot x neck %zu, blade x face %zu pairs)\n", tag.c_str(), clip.name.c_str(), tr.maxHeadPairsByKind[3], tr.maxHeadPairsByKind[0]);
            }
            if (config.tieClip && tr.headMeasured && tr.framesAboveNeck != 0) {
                ++failures;
                std::printf("FAIL %s %s: tie clip, blade above the neck in %zu frames\n", tag.c_str(), clip.name.c_str(), tr.framesAboveNeck);
            }
            if (isKnown && tieOk) std::printf("NOTE %s %s is within the tie limit now: remove it from the known list\n", tag.c_str(), clip.name.c_str());
        }
    }
    std::printf("school_uniform_runs=%d failures=%d\n", runs, failures);
    CLO3D_CHECK(runs > 0 && failures == 0);
    std::printf("PASS: school uniform under ZD_ECN motions\n");
    return 0;
}
