#pragma once
// Shared harness for the motion x cloth validation tests: plays one clip from a fitted garment state against the
// skinned SMPL body and collects worst-case collision / seam / stretch metrics.
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include "fitting/AvatarGarments.h"
#include "fitting/BodyColliderSetup.h"
#include "GateMargins.h"
#include "MotionClearanceReport.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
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
    // Diagnostics (reporting only): where the gated worst values occurred. worstP95Panel: the pattern panel with the
    // highest panel stretch p95 at the worst stretch-p95 frame; worstPenetratingSegment: the body segment holding most
    // penetrating particles at the worst penetrating-count frame. -1 if not applicable.
    int worstP95Panel = -1;
    int worstPenetratingSegment = -1;
    // Supplementary geometric clearance (MotionClearanceReport.h), reporting only: measured only when requested, never
    // part of within() or of any gate.
    ClearanceSummary clearance;
    bool within(const Limits& l) const {
        return worstFraction <= l.fraction && worstDepth <= l.depth && worstGap <= l.seamGap && worstP95 <= l.stretchP95;
    }
};

struct RunOptions {
    bool overlapCulling = false;   // production collider (outer hull) vs plain full-mesh proxy
    int fitPoseClip = -1;          // -1: garment fitted in the bind (T-)pose; else the clip index held during fitting
    const NamedClip* fitPose = nullptr;   // diagnostic: a custom fitting pose held instead of fitPoseClip (legsApartPose)
    float crossfadeSeconds = 0.5f;        // crossfade from the fitting pose into the clip (registered: 0.5 s; other values diagnostic)
    int substeps = 8;
    bool poseCorrectives = true;   // SMPL pose blend shapes (false reproduces the pre-corrective plain-LBS body)
    // Optional garment-specific per-frame measurement, called after every step (empty: no effect on the run).
    std::function<void(const GarmentSimulation&, const DeformableBodyCollider&, const MotionController&, float)> onFrame;
    // Supplementary clearance report level (MotionClearanceReport.h): -1 = the CLO3D_CLEARANCE_REPORT environment variable
    // (unset: off), 0 = off, 1 = discrete per frame, 2 = + swept per substep, 3 = + per-frame lines. Reporting only.
    int clearanceReport = -1;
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

// Diagnostic fitting pose (2026-11-12 boxer briefs motion investigation): both hips abducted by `abduction` radians from
// the bind pose, arms as in the bind pose; the trouser fitting pose is the same with ProceduralClipLibrary::kTrouserFitAbduction
// (0.25). Not a registered fitting pose.
inline NamedClip legsApartPose(const CharacterAsset& body, float abduction) {
    return {"Legs apart (diagnostic fit)", ProceduralClipLibrary::bake(body.rig.restJoints, 1.0f, 2.0f, [abduction](float) {
                SkeletonPose p;
                p.local[kLeftHip] = rotZ(abduction);
                p.local[kRightHip] = rotZ(-abduction);
                return p;
            }, false), true};
}

// Holds the custom pose if given, else the clip index (negative: the bind pose).
inline void holdFitPose(MotionController& m, int holdClip, const NamedClip* fitPose) {
    if (fitPose) m.holdClipPose(m.addClip(*fitPose));
    else if (holdClip >= 0) m.holdClipPose(holdClip);
}

// Body collider placed in the given held clip pose (or the bind pose), or in a custom fitting pose.
inline void poseCollider(const CharacterAsset& body, DeformableBodyCollider& collider, int holdClip, const NamedClip* fitPose = nullptr) {
    if (holdClip < 0 && !fitPose) return;
    MotionController m;
    m.initialize(body.renderMesh, body.rig);
    holdFitPose(m, holdClip, fitPose);
    GarmentMesh posed;
    m.deformMesh(body.renderMesh, posed);
    collider.update(posed.vertices);
    collider.snapToCurrent();
}

// Pattern panel with the highest stretch p95 (same per-edge stretch and order statistic as GarmentSimulation::strain(),
// edges assigned to the panel of their first particle). Diagnostic only; -1 without panel data.
inline int worstStretchPanel(const GarmentSimulation& sim) {
    const auto& panel = sim.garment().vertexPanel;
    const auto& C = sim.solver().distanceConstraints;
    const auto& X = sim.solver().positions;
    if (panel.empty()) return -1;
    std::map<uint32_t, std::vector<float>> byPanel;
    for (const auto& c : C) {
        if (c.p1 >= panel.size()) continue;
        byPanel[panel[c.p1]].push_back(std::max(0.0f, (glm::length(X[c.p1] - X[c.p2]) - c.restLength) / std::max(c.restLength, 1e-9f)));
    }
    int best = -1;
    float bestP95 = -1.0f;
    for (auto& [pn, v] : byPanel) {
        const size_t q = static_cast<size_t>(0.95 * (v.size() - 1));
        std::nth_element(v.begin(), v.begin() + q, v.end());
        if (v[q] > bestP95) { bestP95 = v[q]; best = static_cast<int>(pn); }
    }
    return best;
}

inline MotionClothResult run(const CharacterAsset& body, const GarmentSimulation& fitted, const NamedClip& clip, const RunOptions& opt) {
    MotionClothResult r;
    DeformableBodyCollider collider;
    buildBodyCollider(collider, body, opt.overlapCulling);
    MotionController motion;
    motion.initialize(body.renderMesh, body.rig);
    motion.setPoseCorrectives(opt.poseCorrectives);
    holdFitPose(motion, opt.fitPoseClip, opt.fitPose);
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
    motion.setCrossfadeSeconds(opt.crossfadeSeconds);
    motion.setClipIndex(index);                    // crossfade from the fitting pose
    motion.setPlaying(true);
    const float dt = 1.0f / 60.0f;
    const int frames = static_cast<int>((clip.clip.durationSeconds() + opt.crossfadeSeconds) / dt);
    const bool penetrationTrace = std::getenv("CLO3D_PENETRATION_TRACE") != nullptr;
    size_t traceCountedMin = static_cast<size_t>(-1), traceCountedMax = 0, traceNotFoundMax = 0;
    // Supplementary clearance report (off unless requested; read-only observer, MotionClearanceReport.h).
    ClearanceMonitor clearanceMonitor;
    clearanceMonitor.begin(body, sim, collider, clearanceReportLevel(opt.clearanceReport), fitted.settings().thickness, clip.name);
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
        if (st.p95 > r.worstP95) {
            r.worstP95 = st.p95; r.worstP95Time = t;
            r.worstP95Panel = worstStretchPanel(sim);
        }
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
        std::map<int, int> insideBySegment;
        size_t traceNotFound = 0, tracePinned = 0;   // penetration trace only (CLO3D_PENETRATION_TRACE)
        std::vector<std::pair<size_t, float>> traceInside;
        for (size_t i = 0; i < P.size(); ++i) {
            if (w[i] <= 0.0f) { ++tracePinned; continue; }
            if (!std::isfinite(P[i].x) || !std::isfinite(P[i].y) || !std::isfinite(P[i].z)) { r.finite = false; ++r.nonFiniteParticles; continue; }
            ++counted;
            const BodyContact c = collider.closest(P[i]);
            if (!c.found) ++traceNotFound;
            if (!c.found || c.signedDistance >= 0.0f) continue;
            ++inside;
            if (penetrationTrace) traceInside.emplace_back(i, -c.signedDistance);
            depth = std::max(depth, -c.signedDistance);
            sumSq += double(c.signedDistance) * c.signedDistance;
            sumDepth -= double(c.signedDistance);
            const int segment = body.rig.vertexSegment[collider.triangleRenderVertex(c.triangle, 0)];
            ++insideBySegment[segment];
            if (shoulderArmpitRegion(body.rig, segment, c.point, J[kLeftShoulder], J[kRightShoulder]) == 1) {
                ++shoulder;
                shoulderDepth = std::max(shoulderDepth, -c.signedDistance);
            }
        }
        r.particles = counted;
        if (penetrationTrace) {
            // Diagnostic only (environment variable CLO3D_PENETRATION_TRACE set): verifies the penetration fraction's
            // population every frame and lists the penetrating particle ids at each new worst frame. No effect on the run.
            traceCountedMin = std::min(traceCountedMin, counted);
            traceCountedMax = std::max(traceCountedMax, counted);
            traceNotFoundMax = std::max(traceNotFoundMax, traceNotFound);
            const float frac = counted ? static_cast<float>(inside) / static_cast<float>(counted) : 0.0f;
            if (inside > r.worstPenetrating || frac > r.worstFraction) {
                std::printf("PENTRACE clip=\"%s\" frame=%d t=%.4f total=%zu pinned=%zu counted=%zu not_found=%zu inside=%zu fraction=%.6f ids=",
                            clip.name.c_str(), f, t, P.size(), tracePinned, counted, traceNotFound, inside, frac);
                for (size_t k = 0; k < traceInside.size(); ++k) {   // id:depth_mm@x_mm/y_mm/z_mm
                    const Vec3& q = P[traceInside[k].first];
                    std::printf("%s%zu:%.2f@%.3f/%.3f/%.3f", k ? "," : "", traceInside[k].first, traceInside[k].second * 1000.0f,
                                q.x * 1000.0f, q.y * 1000.0f, q.z * 1000.0f);
                }
                std::printf("\n");
            }
        }
        if (inside > r.worstPenetrating) {
            r.worstPenetrating = inside; r.worstPenetratingTime = t;
            int best = 0;
            for (const auto& [seg, n] : insideBySegment) if (n > best) { best = n; r.worstPenetratingSegment = seg; }
        }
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
        clearanceMonitor.frame(sim, f, t);
    }
    r.clearance = clearanceMonitor.finish();
    if (penetrationTrace)
        std::printf("PENTRACE_SUMMARY clip=\"%s\" frames=%d counted_min=%zu counted_max=%zu not_found_max=%zu worst_inside=%zu worst_fraction=%.6f worst_t=%.4f\n",
                    clip.name.c_str(), frames, traceCountedMin, traceCountedMax, traceNotFoundMax, r.worstPenetrating, r.worstFraction, r.worstPenetratingTime);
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
    printClearance(tag, garment, clip, r.worstPenetrating, r.particles, r.worstFraction, r.clearance);   // only when measured
}

// Threshold-distance diagnostics (GateMargins.h) for a Limits{} row. `waiveStretch` / `waiveFraction`: the row's
// documented known limitation. Reporting only.
inline void printMotionGateMargins(const char* tag, const std::string& clip, const MotionClothResult& r, const Limits& limits,
                                   bool waiveStretch, bool waiveFraction, bool gated, bool outcome) {
    const std::string panel = r.worstP95Panel >= 0 ? "panel" + std::to_string(r.worstP95Panel) : "";
    const std::string segment = r.worstPenetratingSegment >= 0 ? "body_segment" + std::to_string(r.worstPenetratingSegment) : "";
    const float fracTime = r.worstPenetrating > 0 ? r.worstPenetratingTime : -1.0f;
    printGateMargins(tag, clip,
                     {{"stretch_p95", r.worstP95, limits.stretchP95, waiveStretch, r.worstP95Time, SensitivityBand::stretchP95, panel},
                      {"penetration_fraction", r.worstFraction, limits.fraction, waiveFraction, fracTime, SensitivityBand::penetrationFraction, segment},
                      {"penetration_depth_m", r.worstDepth, limits.depth, false, r.worstDepth > 0.0f ? r.worstDepthTime : -1.0f, SensitivityBand::depth, ""},
                      {"seam_gap_m", r.worstGap, limits.seamGap, false, r.worstGapTime, SensitivityBand::seamGap, ""}},
                     gated, outcome);
}

} // namespace clo3d::test
