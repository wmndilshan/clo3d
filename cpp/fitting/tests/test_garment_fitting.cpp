// Garment construction, fitting and animated body-cloth interaction on the SMPL body (ZD_ECN export).
//
// Prints one machine-readable METRIC line per scenario (used in docs/engineering/ANIMATED_CLOTH_INTERACTION_
// VALIDATION.md) and fails on non-finite state or when penetration / seam / stretch limits are exceeded.
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "fitting/AvatarGarments.h"
#include "fitting/BodyColliderSetup.h"
#include <cstdio>
#include <cstring>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;

namespace {

struct Limits {
    float maxPenetratingFraction = 0.02f;   // of free particles, at any measured frame
    float maxDepth = 0.010f;                // metres
    float maxSeamGap = 0.010f;              // metres
    float maxStretchP95 = 0.15f;
};

void checkConstruction(const AvatarGarment& g, size_t expectedSeams) {
    const SewnGarment& s = g.sewn;
    CLO3D_CHECK(s.warnings.empty());
    CLO3D_CHECK(s.missingBoundarySegments == 0);
    CLO3D_CHECK(s.seamsBuilt == expectedSeams);
    CLO3D_CHECK(!s.sewing.empty());
    CLO3D_CHECK(s.flatMesh.vertices.size() == s.placedMesh.vertices.size());
    // Seam partners have equal sample counts, and flat-pattern edge lengths of each seam pair agree (sewable).
    for (const auto& seam : g.pattern.seams) {
        size_t pa = 0, pb = 0;
        for (size_t i = 0; i < g.pattern.panels.size(); ++i) { if (g.pattern.panels[i].id == seam.panelA) pa = i; if (g.pattern.panels[i].id == seam.panelB) pb = i; }
        const auto& A = s.edgeVertices.at({pa, seam.edgeA.value});
        const auto& B = s.edgeVertices.at({pb, seam.edgeB.value});
        CLO3D_CHECK(A.size() == B.size());
        float la = 0.0f, lb = 0.0f;
        for (size_t k = 1; k < A.size(); ++k) {
            la += glm::length(s.flatMesh.vertices[A[k]] - s.flatMesh.vertices[A[k - 1]]);
            lb += glm::length(s.flatMesh.vertices[B[k]] - s.flatMesh.vertices[B[k - 1]]);
        }
        CLO3D_CHECK(std::abs(la - lb) < 1e-3f * std::max(la, lb) + 1e-5f);
    }
    // Every triangle is non-degenerate in the pattern.
    for (size_t t = 0; t + 2 < s.flatMesh.indices.size(); t += 3) {
        const Vec3 a = s.flatMesh.vertices[s.flatMesh.indices[t]], b = s.flatMesh.vertices[s.flatMesh.indices[t + 1]], c = s.flatMesh.vertices[s.flatMesh.indices[t + 2]];
        CLO3D_CHECK(glm::length(glm::cross(b - a, c - a)) > 1e-6f);
    }
}

void printFit(const char* garment, const FitReport& r) {
    std::printf("METRIC fit garment=%s steps=%d converged=%d finite=%d initial_penetrations=%zu sewing_pairs=%zu "
                "attachments=%zu seam_gap_max_mm=%.3f seam_gap_mean_mm=%.3f stretch_p95=%.4f stretch_max=%.4f "
                "compression_max=%.4f penetrating=%zu/%zu depth_max_mm=%.3f depth_mean_mm=%.3f fit_ms=%.0f\n",
                garment, r.steps, r.converged, r.finite, r.initialPenetrationsResolved, r.sewingPairs, r.attachments,
                r.maxSeamGap * 1000.0f, r.meanSeamGap * 1000.0f, r.strain.p95, r.strain.max, r.strain.maxCompression,
                r.penetration.penetrating, r.penetration.particles, r.penetration.maxDepth * 1000.0f,
                r.penetration.meanDepth * 1000.0f, r.milliseconds);
}

struct ScenarioResult {
    bool finite = true;
    float worstFraction = 0.0f, worstDepth = 0.0f, worstMeanDepth = 0.0f, worstGap = 0.0f, worstP95 = 0.0f, worstMax = 0.0f;
    float maxCorrection = 0.0f, maxAttachmentError = 0.0f, maxSpeed = 0.0f;
    size_t worstPenetrating = 0, particles = 0;
    double meanStepMs = 0.0, meanSkinMs = 0.0;
    std::vector<Vec3> finalPositions;
};

// clips: sequence of (clip index, seconds) played back to back with the controller's crossfade.
ScenarioResult runScenario(const CharacterAsset& body, const GarmentSimulation& fitted,
                           const std::vector<std::pair<int, float>>& clips, int measureEvery = 1) {   // 1: every frame
    ScenarioResult r;
    DeformableBodyCollider collider;
    collider.build(body.renderMesh, body.rig.collisionTriangle);
    GarmentSimulation sim;
    sim.copyStateFrom(fitted, collider);
    MotionController motion;
    motion.initialize(body.renderMesh, body.rig);
    motion.setPoseCorrectives(false);   // regression reference: the plain-LBS body these limits were set for
    GarmentMesh skinned = body.renderMesh;
    const float dt = 1.0f / 60.0f;
    int frame = 0, measured = 0;
    double stepMs = 0.0, skinMs = 0.0;
    for (const auto& [clip, seconds] : clips) {
        motion.setClipIndex(clip);
        motion.setPlaying(true);
        const int frames = static_cast<int>(seconds / dt);
        for (int f = 0; f < frames; ++f, ++frame) {
            const auto s0 = std::chrono::steady_clock::now();
            motion.advance(dt);
            motion.deformMesh(body.renderMesh, skinned);
            collider.update(skinned.vertices);
            skinMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count();
            const bool measure = frame % measureEvery == measureEvery - 1;
            const ClothFrameMetrics m = sim.step(dt, measure);
            stepMs += m.stepMilliseconds;
            r.finite = r.finite && m.finite;
            r.maxCorrection = std::max(r.maxCorrection, m.projection.maxCorrection);
            if (!measure) continue;
            ++measured;
            r.particles = m.penetration.particles;
            r.worstFraction = std::max(r.worstFraction, m.penetration.penetratingFraction());
            r.worstPenetrating = std::max(r.worstPenetrating, m.penetration.penetrating);
            r.worstDepth = std::max(r.worstDepth, m.penetration.maxDepth);
            r.worstMeanDepth = std::max(r.worstMeanDepth, m.penetration.meanDepth);
            r.worstGap = std::max(r.worstGap, m.maxSeamGap);
            r.worstP95 = std::max(r.worstP95, m.strain.p95);
            r.worstMax = std::max(r.worstMax, m.strain.max);
            r.maxAttachmentError = std::max(r.maxAttachmentError, m.maxAttachmentError);
            r.maxSpeed = std::max(r.maxSpeed, m.maxSpeed);
            r.finite = r.finite && m.penetration.finite;
        }
    }
    r.meanStepMs = frame ? stepMs / frame : 0.0;
    r.meanSkinMs = frame ? skinMs / frame : 0.0;
    r.finalPositions = sim.solver().positions;
    return r;
}

void report(const char* garment, const char* scenario, const ScenarioResult& r, const Limits& lim) {
    std::printf("METRIC scenario garment=%s name=%s finite=%d penetrating_worst=%zu/%zu fraction_worst=%.4f "
                "depth_max_mm=%.3f depth_mean_worst_mm=%.3f seam_gap_max_mm=%.3f stretch_p95_worst=%.4f "
                "stretch_max_worst=%.4f correction_max_mm=%.2f attachment_error_max_mm=%.3f speed_max=%.2f "
                "step_ms=%.1f skin_and_refit_ms=%.2f\n",
                garment, scenario, r.finite, r.worstPenetrating, r.particles, r.worstFraction, r.worstDepth * 1000.0f,
                r.worstMeanDepth * 1000.0f, r.worstGap * 1000.0f, r.worstP95, r.worstMax, r.maxCorrection * 1000.0f,
                r.maxAttachmentError * 1000.0f, r.maxSpeed, r.meanStepMs, r.meanSkinMs);
    std::fflush(stdout);
    CLO3D_CHECK(r.finite);
    CLO3D_CHECK(r.worstFraction <= lim.maxPenetratingFraction);
    CLO3D_CHECK(r.worstDepth <= lim.maxDepth);
    CLO3D_CHECK(r.worstGap <= lim.maxSeamGap);
    CLO3D_CHECK(r.worstP95 <= lim.maxStretchP95);
    CLO3D_CHECK(r.maxAttachmentError < 1e-4f);
}

} // namespace

int main(int argc, char** argv) {
    const bool quick = argc > 1 && std::strcmp(argv[1], "--quick") == 0;
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.landmarks.valid);
    const Limits limits;
    enum { Idle = 0, Walk = 1, Squat = 2, ArmsUp = 3 };

    // ---- Set-in sleeve tee: construction (fit and motion are covered by test_setin_tee_motion_cloth) -----------
    {
        CLO3D_CHECK(body.landmarks.chestCircumference > 0.8f && body.landmarks.chestCircumference < 1.3f);
        MotionController pose;
        pose.initialize(body.renderMesh, body.rig);
        pose.holdClipPose(MotionController::kAPoseClip);
        GarmentMesh posed;
        pose.deformMesh(body.renderMesh, posed);
        const AvatarGarment g = AvatarGarments::setInSleeveTee(body.landmarks, pose.evaluation().jointPositions);
        const SewnGarment& s = g.sewn;
        CLO3D_CHECK(g.pattern.panels.size() == 4 && g.pattern.seams.size() == 10);
        CLO3D_CHECK(s.seamsBuilt == 10 && s.warnings.empty() && s.missingBoundarySegments == 0);
        // Seam length compatibility: armscye <-> sleeve cap halves carry the designed 4% cap ease; all other seams 1:1.
        for (const auto& seam : g.pattern.seams) {
            size_t pa = 0, pb = 0;
            for (size_t i = 0; i < g.pattern.panels.size(); ++i) { if (g.pattern.panels[i].id == seam.panelA) pa = i; if (g.pattern.panels[i].id == seam.panelB) pb = i; }
            const auto& A = s.edgeVertices.at({pa, seam.edgeA.value});
            const auto& B = s.edgeVertices.at({pb, seam.edgeB.value});
            CLO3D_CHECK(A.size() == B.size() && A.size() >= 3);
            float la = 0.0f, lb = 0.0f;
            for (size_t k = 1; k < A.size(); ++k) {
                la += glm::length(s.flatMesh.vertices[A[k]] - s.flatMesh.vertices[A[k - 1]]);
                lb += glm::length(s.flatMesh.vertices[B[k]] - s.flatMesh.vertices[B[k - 1]]);
            }
            const bool cap = s.edgeNames.at({pb, seam.edgeB.value}).rfind("Cap", 0) == 0;
            const float ratio = lb / la;
            std::printf("set-in seam %llu %s/%s: %.3f vs %.3f m (ratio %.3f)\n", (unsigned long long)seam.id.value,
                        s.edgeNames.at({pa, seam.edgeA.value}).c_str(), s.edgeNames.at({pb, seam.edgeB.value}).c_str(), la, lb, ratio);
            if (cap) CLO3D_CHECK(ratio > 1.02f && ratio < 1.06f);
            else CLO3D_CHECK(std::abs(ratio - 1.0f) < 1e-3f);
        }
        // Left/right consistency: mirrored panels have equal areas and mirrored placement.
        auto panelArea = [&](uint32_t panel) {
            float area = 0.0f;
            for (size_t t = 0; t + 2 < s.flatMesh.indices.size(); t += 3) {
                if (s.vertexPanel[s.flatMesh.indices[t]] != panel) continue;
                const Vec3 a = s.flatMesh.vertices[s.flatMesh.indices[t]], b = s.flatMesh.vertices[s.flatMesh.indices[t + 1]], c = s.flatMesh.vertices[s.flatMesh.indices[t + 2]];
                area += 0.5f * glm::length(glm::cross(b - a, c - a));
            }
            return area;
        };
        CLO3D_CHECK(std::abs(panelArea(2) - panelArea(3)) < 1e-3f * panelArea(2));
        // Initial clearance in the A-pose: arranged vertices closer to the body than 2x thickness are rare.
        DeformableBodyCollider collider;
        buildBodyCollider(collider, body, true);
        collider.update(posed.vertices);
        collider.snapToCurrent();
        size_t close = 0;
        for (const Vec3& p : s.placedMesh.vertices) if (collider.closest(p).signedDistance < 2.0f * ClothSimSettings{}.thickness) ++close;
        std::printf("set-in tee: %zu particles, %zu sewing pairs, %zu arranged vertices within 2x thickness of the body\n",
                    s.flatMesh.vertices.size(), s.sewing.size(), close);
        CLO3D_CHECK(close * 50 < s.placedMesh.vertices.size());
        // Sewing constraints and junction self-collision exclusions are created.
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(s, collider, ClothSimSettings{}));
        CLO3D_CHECK(sim.solver().sewingConstraints.size() == s.sewing.size());
        // Two underarm 4-way junctions: 6 pairs each, 4 already sewn directly -> 2 added each. The shoulder-point
        // 3-way junctions (front/back shoulder end, cap top) are fully sewn already.
        CLO3D_CHECK(sim.clusterSelfCollisionExclusions() == 4);
        std::puts("PASS: set-in sleeve tee construction");
    }

    // ---- T-shirt: 2 panels, 8 seams --------------------------------------------------------------------------
    {
        AvatarGarment tee = AvatarGarments::fittedTee(body.landmarks);
        checkConstruction(tee, 8);
        DeformableBodyCollider collider;
        collider.build(body.renderMesh, body.rig.collisionTriangle);
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(tee.sewn, collider, ClothSimSettings{}));
        const FitReport fit = sim.fit(tee.fit);
        printFit("tee", fit);
        CLO3D_CHECK(fit.finite);
        CLO3D_CHECK(fit.maxSeamGap < 0.004f);
        CLO3D_CHECK(fit.penetration.penetrating == 0);
        CLO3D_CHECK(fit.strain.p95 < 0.10f);
        // The garment hangs on the body: its highest point is near the shoulders, not on the floor.
        float top = -1.0f;
        for (const Vec3& p : sim.solver().positions) top = std::max(top, p.y);
        CLO3D_CHECK(top > body.rig.restJoints[kLeftShoulder].y);

        report("tee", "idle", runScenario(body, sim, {{Idle, quick ? 1.0f : 2.0f}}), limits);
        report("tee", "walk_3_loops", runScenario(body, sim, {{Walk, quick ? 1.1f : 3.3f}}), limits);
        report("tee", "squat", runScenario(body, sim, {{Squat, quick ? 1.5f : 3.0f}}), limits);
        report("tee", "arms_up", runScenario(body, sim, {{ArmsUp, quick ? 1.5f : 3.0f}}), limits);
        const ScenarioResult a = runScenario(body, sim, {{Walk, 1.1f}, {Squat, quick ? 1.0f : 2.0f}});
        report("tee", "walk_to_squat", a, limits);
        if (!quick) {
            // Reproducibility: the same scenario from the same fit gives bit-identical cloth.
            const ScenarioResult b = runScenario(body, sim, {{Walk, 1.1f}, {Squat, 2.0f}});
            float diff = 0.0f;
            for (size_t i = 0; i < a.finalPositions.size(); ++i) diff = std::max(diff, glm::length(a.finalPositions[i] - b.finalPositions[i]));
            std::printf("METRIC repeat garment=tee name=walk_to_squat max_position_difference=%.3g\n", diff);
            CLO3D_CHECK(diff == 0.0f);
        }
    }

    // ---- A-line skirt: 2 panels, 2 seams, elastic waistband bound to the body -----------------------------------
    {
        AvatarGarment skirt = AvatarGarments::skirt(body.landmarks);
        checkConstruction(skirt, 2);
        DeformableBodyCollider collider;
        collider.build(body.renderMesh, body.rig.collisionTriangle);
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(skirt.sewn, collider, ClothSimSettings{}));
        const FitReport fit = sim.fit(skirt.fit);
        printFit("skirt", fit);
        CLO3D_CHECK(fit.finite);
        CLO3D_CHECK(fit.attachments > 0);
        CLO3D_CHECK(fit.maxSeamGap < 0.010f);
        CLO3D_CHECK(fit.penetration.penetratingFraction() <= limits.maxPenetratingFraction);
        float waistY = 0.0f; size_t n = 0;
        for (const auto& att : sim.attachments()) { waistY += sim.solver().positions[att.particle].y; ++n; }
        waistY /= static_cast<float>(std::max<size_t>(n, 1));
        CLO3D_CHECK(waistY > body.rig.restJoints[kLeftHip].y);              // waistband stayed above the hips
        report("skirt", "walk_2_loops", runScenario(body, sim, {{Walk, quick ? 1.1f : 2.2f}}), limits);
        report("skirt", "squat", runScenario(body, sim, {{Squat, quick ? 1.5f : 3.0f}}), limits);
    }
    std::puts("PASS: garment construction, fitting and animated body-cloth interaction");
    return 0;
}
