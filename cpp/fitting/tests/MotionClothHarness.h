#pragma once
// Shared harness for the motion x cloth validation tests: plays one clip from a fitted garment state against the
// skinned SMPL body and collects worst-case collision / seam / stretch metrics.
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include "fitting/AvatarGarments.h"
#include "fitting/BodyColliderSetup.h"
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace clo3d::test {

struct Limits { float fraction = 0.02f; float depth = 0.015f; float seamGap = 0.015f; float stretchP95 = 0.20f; };

struct MotionClothResult {
    bool finite = true;
    size_t worstPenetrating = 0, particles = 0;
    float worstFraction = 0, worstDepth = 0, worstGap = 0, worstP95 = 0, worstMax = 0, maxSpeed = 0, maxCorrection = 0;
    float worstGapTime = 0, worstP95Time = 0, worstDepthTime = 0, worstPenetratingTime = 0;   // seconds into the run
    size_t nonFiniteParticles = 0;
    int frames = 0;
    std::vector<Vec3> finalPositions;
    float worstRmsDepth = 0;                       // RMS depth over penetrating particles, worst measured frame
    size_t worstShoulderPenetrating = 0;           // particles inside the body at the shoulder/armpit region
    float worstShoulderDepth = 0;
    float worstMeanDepth = 0;                      // mean depth over penetrating particles, worst measured frame
    float worstMaxTime = 0;                        // time of the largest single-constraint stretch
    double worstStepMs = 0;                        // slowest frame
    // Stretch relative to the FITTED state (2026-11-10, GARMENT_LIBRARY_UNDERWEAR.md), reported and never gated: edge
    // elongation over its length at the start of the run, p95 per frame, worst frame. worstP95 (the gated metric) measures
    // elongation over the flat-pattern rest length, which includes the tension a fitted garment holds at rest; this one
    // isolates what the motion adds (a close-fitting garment is pre-tensioned by design).
    float worstFitP95 = 0;
    // State of the last frame of the run.
    float finalGap = 0, finalP95 = 0, finalDepth = 0;
    size_t finalPenetrating = 0;
    double stepMs = 0;
    bool within(const Limits& l) const {
        return worstFraction <= l.fraction && worstDepth <= l.depth && worstGap <= l.seamGap && worstP95 <= l.stretchP95;
    }
};

struct RunOptions {
    bool overlapCulling = false;   // production collider (outer hull) vs plain full-mesh proxy
    int fitPoseClip = -1;          // -1: garment fitted in the bind (T-)pose; else the clip index held during fitting
    int substeps = 8;
    bool poseCorrectives = true;   // SMPL pose blend shapes (false reproduces the pre-corrective plain-LBS body)
    // Optional garment-specific per-frame measurement, called after every step (empty: no effect on the run).
    std::function<void(const GarmentSimulation&, const DeformableBodyCollider&, const MotionController&, float)> onFrame;
};

// Fitted-state stretch (MotionClothResult::worstFitP95): 95th percentile over the distance constraints of
// max(0, (|x1 - x2| - L0) / L0), where L0 is the constraint's length in the reference (fitted) state, not its flat-pattern
// rest length. Compression counts as 0, as in GarmentSimulation::strain(). The index is floor(0.95 (n - 1)) of the sorted
// values, the same order statistic strain() uses. Exposed for test_motion_metrics.
inline float fitStateStretchP95(const std::vector<Vec3>& X, const std::vector<XPBDDistanceConstraintData>& C,
                                const std::vector<float>& referenceLength, std::vector<float>& scratch) {
    scratch.clear();
    for (size_t k = 0; k < C.size() && k < referenceLength.size(); ++k)
        scratch.push_back(std::max(0.0f, (glm::length(X[C[k].p1] - X[C[k].p2]) - referenceLength[k]) / std::max(referenceLength[k], 1e-9f)));
    if (scratch.empty()) return 0.0f;
    const size_t q = static_cast<size_t>(0.95 * (scratch.size() - 1));
    std::nth_element(scratch.begin(), scratch.begin() + q, scratch.end());
    return scratch[q];
}

inline std::vector<NamedClip> loadZdecnClips(const CharacterAsset& body) {
    std::vector<NamedClip> clips;
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), body.rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        clips.push_back(std::move(loaded.clip));
    }
    return clips;
}

// Body collider placed in the given held clip pose (or the bind pose).
inline void poseCollider(const CharacterAsset& body, DeformableBodyCollider& collider, int holdClip) {
    if (holdClip < 0) return;
    MotionController m;
    m.initialize(body.renderMesh, body.rig);
    m.holdClipPose(holdClip);
    GarmentMesh posed;
    m.deformMesh(body.renderMesh, posed);
    collider.update(posed.vertices);
    collider.snapToCurrent();
}

inline MotionClothResult run(const CharacterAsset& body, const GarmentSimulation& fitted, const NamedClip& clip, const RunOptions& opt) {
    MotionClothResult r;
    DeformableBodyCollider collider;
    buildBodyCollider(collider, body, opt.overlapCulling);
    MotionController motion;
    motion.initialize(body.renderMesh, body.rig);
    motion.setPoseCorrectives(opt.poseCorrectives);
    if (opt.fitPoseClip >= 0) motion.holdClipPose(opt.fitPoseClip);
    GarmentMesh skinned = body.renderMesh;
    motion.deformMesh(body.renderMesh, skinned);
    collider.update(skinned.vertices);
    collider.snapToCurrent();
    GarmentSimulation sim;
    sim.copyStateFrom(fitted, collider);
    sim.setSubsteps(opt.substeps);
    std::vector<float> fitLength;   // edge lengths of the fitted state (worstFitP95)
    fitLength.reserve(sim.solver().distanceConstraints.size());
    for (const auto& c : sim.solver().distanceConstraints) fitLength.push_back(glm::length(sim.solver().positions[c.p1] - sim.solver().positions[c.p2]));
    std::vector<float> fitStretch;
    const int index = motion.addClip(clip);
    motion.setCrossfadeSeconds(0.5f);
    motion.setClipIndex(index);                    // crossfade from the fitting pose
    motion.setPlaying(true);
    const float dt = 1.0f / 60.0f;
    const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
    double ms = 0;
    for (int f = 0; f < frames; ++f) {
        motion.advance(dt);
        motion.deformMesh(body.renderMesh, skinned);
        collider.update(skinned.vertices);
        // EVERY frame: seam gaps, stretch, penetration (unbounded nearest-surface query per particle against the
        // collider the cloth uses), region breakdown and finiteness. Earlier versions sampled every 6th frame and
        // missed transient seam openings.
        const ClothFrameMetrics m = sim.step(dt, false);
        ms += m.stepMilliseconds;
        const float t = (f + 1) * dt;
        r.finite = r.finite && m.finite;
        r.maxCorrection = std::max(r.maxCorrection, m.projection.maxCorrection);
        const float gapNow = sim.maxSeamGap();
        if (gapNow > r.worstGap) { r.worstGap = gapNow; r.worstGapTime = t; }
        const StrainStats st = sim.strain();
        if (st.p95 > r.worstP95) { r.worstP95 = st.p95; r.worstP95Time = t; }
        if (st.max > r.worstMax) { r.worstMax = st.max; r.worstMaxTime = t; }
        if (!fitLength.empty())
            r.worstFitP95 = std::max(r.worstFitP95, fitStateStretchP95(sim.solver().positions, sim.solver().distanceConstraints, fitLength, fitStretch));
        r.worstStepMs = std::max(r.worstStepMs, static_cast<double>(m.stepMilliseconds));
        r.finalGap = gapNow;
        r.finalP95 = st.p95;
        for (const auto& v : sim.solver().velocities) r.maxSpeed = std::max(r.maxSpeed, glm::length(v));
        const auto& J = motion.evaluation().jointPositions;
        const auto& P = sim.solver().positions;
        const auto& w = sim.solver().invMass;
        size_t inside = 0, shoulder = 0, counted = 0;
        double sumSq = 0.0, sumDepth = 0.0;
        float depth = 0.0f, shoulderDepth = 0.0f;
        for (size_t i = 0; i < P.size(); ++i) {
            if (w[i] <= 0.0f) continue;
            if (!std::isfinite(P[i].x) || !std::isfinite(P[i].y) || !std::isfinite(P[i].z)) { r.finite = false; ++r.nonFiniteParticles; continue; }
            ++counted;
            const BodyContact c = collider.closest(P[i]);
            if (!c.found || c.signedDistance >= 0.0f) continue;
            ++inside;
            depth = std::max(depth, -c.signedDistance);
            sumSq += double(c.signedDistance) * c.signedDistance;
            sumDepth -= double(c.signedDistance);
            const int segment = body.rig.vertexSegment[collider.triangleRenderVertex(c.triangle, 0)];
            if (shoulderArmpitRegion(body.rig, segment, c.point, J[kLeftShoulder], J[kRightShoulder]) == 1) {
                ++shoulder;
                shoulderDepth = std::max(shoulderDepth, -c.signedDistance);
            }
        }
        r.particles = counted;
        if (inside > r.worstPenetrating) { r.worstPenetrating = inside; r.worstPenetratingTime = t; }
        if (counted) r.worstFraction = std::max(r.worstFraction, static_cast<float>(inside) / static_cast<float>(counted));
        if (depth > r.worstDepth) { r.worstDepth = depth; r.worstDepthTime = t; }
        if (inside) r.worstRmsDepth = std::max(r.worstRmsDepth, static_cast<float>(std::sqrt(sumSq / inside)));
        if (inside) r.worstMeanDepth = std::max(r.worstMeanDepth, static_cast<float>(sumDepth / inside));
        r.finalPenetrating = inside;
        r.finalDepth = depth;
        r.worstShoulderPenetrating = std::max(r.worstShoulderPenetrating, shoulder);
        r.worstShoulderDepth = std::max(r.worstShoulderDepth, shoulderDepth);
        r.frames = f + 1;
        if (opt.onFrame) opt.onFrame(sim, collider, motion, t);
    }
    r.finalPositions = sim.solver().positions;
    r.stepMs = ms / std::max(frames, 1);
    return r;
}

inline void printResult(const char* tag, const char* garment, const std::string& clip, const MotionClothResult& r,
                        bool within, bool known) {
    std::printf("METRIC %s garment=%s clip=%s finite=%d within_limits=%d known_limitation=%d "
                "penetrating_worst=%zu/%zu depth_max_mm=%.2f seam_gap_max_mm=%.2f seam_gap_time_s=%.2f "
                "stretch_p95_worst=%.3f stretch_max_worst=%.2f speed_max=%.2f correction_max_mm=%.1f "
                "rms_depth_worst_mm=%.2f shoulder_armpit_penetrating_worst=%zu shoulder_armpit_depth_max_mm=%.2f step_ms=%.1f stretch_fit_p95_worst=%.3f\n",
                tag, garment, clip.c_str(), r.finite, within, known, r.worstPenetrating, r.particles, r.worstDepth * 1000.0f,
                r.worstGap * 1000.0f, r.worstGapTime, r.worstP95, r.worstMax, r.maxSpeed, r.maxCorrection * 1000.0f,
                r.worstRmsDepth * 1000.0f, r.worstShoulderPenetrating, r.worstShoulderDepth * 1000.0f, r.stepMs, r.worstFitP95);
    std::fflush(stdout);
}

} // namespace clo3d::test
