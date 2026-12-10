#pragma once
// Supplementary geometric clearance report for the motion harness (2026-11-23, phase 9;
// docs/engineering/BODY_CLOTH_CONTACT_AND_EXTERIOR_HULL_VALIDATION.md section C).
//
// REPORTING ONLY. It reads the cloth and the body; it never writes either, and it never feeds a gate. The gated particle
// metrics of MotionClothHarness.h (penetration fraction, depth, seam gap, stretch) are unchanged: their numerator,
// denominator, filtering and aggregation do not see this report. test_motion_clearance_report checks that a run with the
// report on is bit-identical to a run with it off.
//
// Off by default. Level (RunOptions::clearanceReport, or the environment variable CLO3D_CLEARANCE_REPORT when that is -1):
//   0  off (the default);
//   1  discrete, every frame (fitting/SurfaceClearance.h discreteClearance): exact cloth-edge x body-triangle and
//      body-edge x cloth-triangle intersection (certified orient3d; uncertain cases INDETERMINATE, never counted as clear),
//      plus point samples (vertices, edge midpoints, centroids, interior points) with the closest-point sign;
//   2  level 1 plus swept tests every substep (vertex/face, face/vertex, edge/edge between consecutive substep states; the
//      body moves exactly linearly within a frame, the cloth path is taken as straight). Wraps XPBDClothSolver::substepHook
//      AFTER the simulation's own hook (read-only observer);
//   3  level 2 plus one CLEARANCE_FRAME line per frame.
// Cost (measured, boxer briefs, 1143 particles): level 1 about 90-110 ms per frame, level 2 adds 11-13 ms per substep.
//
// Kinds of result, kept apart:
//   exact intersection   tris_x / edges_x (discrete, end-of-frame state) and swept_* (between substeps);
//   hidden               an exact intersection whose cloth vertices all have signed distance >= 0, i.e. invisible to the
//                        particle penetration metric;
//   proximity            *_within_offset: samples closer than the motion offset (no intersection implied);
//   indeterminate        the predicate could not certify the sign (reported, never treated as passing);
//   not_found            samples with no closest body point (an unsupported query; reported).
// Clearances: min_vertex_sd_mm is exact at the cloth vertices; min_edge_mid_sd_mm and min_tri_sampled_mm are SAMPLED
// (edge midpoints; seven points per triangle), not exact surface-to-surface distances.
// Surface: the runtime collider the cloth and the gated metric use (overlap-culled hull, or the exterior hull where the
// garment enables it).
#include "fitting/SurfaceClearance.h"
#include "avatar/CharacterAsset.h"
#include "fitting/GarmentSimulation.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace clo3d::test {

struct ClearanceSummary {
    bool measured = false;
    int level = 0, frames = 0;
    float fitOffset = 0.0f, motionOffset = 0.0f;
    // Discrete, worst frame (count) and its frame number / time.
    size_t trisIntersectingWorst = 0, trisHiddenWorst = 0, edgesCrossWorst = 0, edgesHiddenWorst = 0, bodyEdgesCrossWorst = 0;
    int trisIntersectingFrame = -1, trisHiddenFrame = -1;
    float trisIntersectingTime = -1.0f, trisHiddenTime = -1.0f;
    size_t indeterminateWorst = 0;         // cloth triangles only indeterminate + cloth edges indeterminate, worst frame
    size_t degenerateTrisWorst = 0;        // cloth triangles of (near) zero area, worst frame
    size_t notFoundWorst = 0;              // samples without a closest body point, worst frame
    size_t vertexInsideWorst = 0, sampleInsideTrisWorst = 0, interiorOnlyTrisWorst = 0, vertexWithinOffsetWorst = 0;
    size_t framesWithIntersection = 0, framesWithHidden = 0;
    float minVertexSd = 1e9f, minEdgeMidSd = 1e9f, minTriSampled = 1e9f;   // metres
    // Worst element and region: the first hidden (else any) intersection record of the worst intersecting frame, and the
    // body segment holding the most intersection records over the clip.
    int worstClothTriangle = -1, worstBodyTriangle = -1, worstSegment = -1;
    std::map<int, size_t> recordsBySegment;
    // Swept (totals over the clip).
    size_t substeps = 0, sweptVf = 0, sweptFv = 0, sweptEe = 0, sweptIndeterminate = 0, tunnellingVertices = 0, sweptDegenerate = 0;
    size_t substepsWithCrossing = 0;
    double discreteMs = 0.0, sweptMs = 0.0;   // totals
    size_t sweptCrossings() const { return sweptVf + sweptFv + sweptEe; }
};

inline int clearanceReportLevel(int requested) {
    if (requested >= 0) return requested;
    const char* e = std::getenv("CLO3D_CLEARANCE_REPORT");
    return e ? std::max(0, std::atoi(e)) : 0;
}

class ClearanceMonitor {
public:
    // Call once before the frame loop, after the simulation is set up and before its first step.
    void begin(const CharacterAsset& body, GarmentSimulation& sim, const DeformableBodyCollider& collider, int level,
               float fitOffset, const std::string& clip) {
        level_ = level;
        if (level_ <= 0) return;
        body_ = &body;
        col_ = &collider;
        clip_ = clip;
        s_ = {};
        s_.measured = true;
        s_.level = level_;
        s_.fitOffset = fitOffset;
        s_.motionOffset = sim.settings().thickness;
        cloth_ = clearance::clothTopology(sim.garment().flatMesh.indices);
        bodyTopo_ = clearance::bodyTopology(collider);
        dopt_.offset = s_.motionOffset;
        dopt_.winding = false;
        if (level_ < 2) return;
        const auto& X = sim.solver().positions;
        bodyPrev_.resize(collider.vertexCount());
        bodyNow_.resize(collider.vertexCount());
        for (size_t v = 0; v < bodyPrev_.size(); ++v) bodyPrev_[v] = collider.queryVertexPosition(static_cast<uint32_t>(v));
        clothPrev_ = X;
        sdPrev_.assign(X.size(), 1.0f);
        sdNow_.assign(X.size(), 1.0f);
        for (size_t i = 0; i < X.size(); ++i) { const BodyContact c = collider.closest(X[i]); sdPrev_[i] = c.found ? c.signedDistance : -1.0f; }
        // Observer after the simulation's own substep hook (which ends the substep's collision work): reads only.
        auto base = sim.solver().substepHook;
        GarmentSimulation* sp = &sim;
        sim.solver().substepHook = [this, base, sp](int s, int n) {
            if (base) base(s, n);
            observeSubstep(*sp);
        };
    }

    // Call after every frame's step and gated measurement. `f` is the 0-based frame index.
    void frame(const GarmentSimulation& sim, int f, float t) {
        if (level_ <= 0) return;
        using namespace clearance;
        const auto& P = sim.solver().positions;
        const DiscreteResult d = discreteClearance(*col_, bodyTopo_, P, sim.solver().invMass, cloth_, dopt_);
        s_.frames = f + 1;
        s_.discreteMs += d.milliseconds;
        if (d.clothTrisIntersecting > s_.trisIntersectingWorst) {
            s_.trisIntersectingWorst = d.clothTrisIntersecting; s_.trisIntersectingFrame = f + 1; s_.trisIntersectingTime = t;
            if (!d.records.empty()) { s_.worstClothTriangle = static_cast<int>(d.records.front().clothTri); s_.worstBodyTriangle = static_cast<int>(d.records.front().bodyTri); }
        }
        if (d.clothTrisIntersectingHidden > s_.trisHiddenWorst) { s_.trisHiddenWorst = d.clothTrisIntersectingHidden; s_.trisHiddenFrame = f + 1; s_.trisHiddenTime = t; }
        s_.edgesCrossWorst = std::max(s_.edgesCrossWorst, d.clothEdgesCross);
        s_.edgesHiddenWorst = std::max(s_.edgesHiddenWorst, d.clothEdgesCrossHidden);
        s_.bodyEdgesCrossWorst = std::max(s_.bodyEdgesCrossWorst, d.bodyEdgesCross);
        s_.indeterminateWorst = std::max(s_.indeterminateWorst, d.clothTrisIndeterminateOnly + d.clothEdgesIndeterminate);
        size_t notFound = 0;
        for (const auto& k : d.sample) notFound += k.notFound;
        s_.notFoundWorst = std::max(s_.notFoundWorst, notFound);
        s_.vertexInsideWorst = std::max(s_.vertexInsideWorst, d.sample[kVertex].inside);
        s_.vertexWithinOffsetWorst = std::max(s_.vertexWithinOffsetWorst, d.sample[kVertex].withinOffset);
        s_.sampleInsideTrisWorst = std::max(s_.sampleInsideTrisWorst, d.trianglesSampleInside);
        s_.interiorOnlyTrisWorst = std::max(s_.interiorOnlyTrisWorst, d.trianglesInteriorOnlyInside);
        if (d.clothTrisIntersecting) ++s_.framesWithIntersection;
        if (d.clothTrisIntersectingHidden) ++s_.framesWithHidden;
        s_.minVertexSd = std::min(s_.minVertexSd, d.sample[kVertex].minSigned);
        s_.minEdgeMidSd = std::min(s_.minEdgeMidSd, d.sample[kEdgeMid].minSigned);
        float triMin = 1e9f;
        for (float v : d.triangleMinSampled) triMin = std::min(triMin, v);
        s_.minTriSampled = std::min(s_.minTriSampled, triMin);
        size_t degen = 0;
        for (const auto& T : cloth_.tris) if (glm::length(glm::cross(P[T[1]] - P[T[0]], P[T[2]] - P[T[0]])) < 1e-10f) ++degen;
        s_.degenerateTrisWorst = std::max(s_.degenerateTrisWorst, degen);
        for (const IntersectionRecord& rc : d.records) {
            const uint32_t rv = col_->triangleRenderVertex(rc.bodyTri, 0);
            ++s_.recordsBySegment[rv < body_->rig.vertexSegment.size() ? body_->rig.vertexSegment[rv] : -1];
        }
        if (level_ >= 3)
            std::printf("CLEARANCE_FRAME clip=\"%s\" frame=%d t=%.4f tris_x=%zu tris_hidden=%zu edges_x=%zu edges_hidden=%zu indeterminate=%zu degenerate=%zu "
                        "vertex_inside=%zu min_vertex_sd_mm=%.3f min_tri_sampled_mm=%.3f swept_vf=%zu swept_fv=%zu swept_ee=%zu tunnelling=%zu\n",
                        clip_.c_str(), f + 1, t, d.clothTrisIntersecting, d.clothTrisIntersectingHidden, d.clothEdgesCross, d.clothEdgesCrossHidden,
                        d.clothTrisIndeterminateOnly + d.clothEdgesIndeterminate, degen, d.sample[kVertex].inside, d.sample[kVertex].minSigned * 1000.0f,
                        triMin * 1000.0f, frameVf_, frameFv_, frameEe_, frameTunnel_);
        frameVf_ = frameFv_ = frameEe_ = frameTunnel_ = 0;
    }

    ClearanceSummary finish() {
        if (level_ <= 0) return {};
        size_t best = 0;
        for (const auto& [seg, n] : s_.recordsBySegment) if (n > best) { best = n; s_.worstSegment = seg; }
        return s_;
    }

private:
    void observeSubstep(const GarmentSimulation& sim) {
        using namespace clearance;
        const auto& X = sim.solver().positions;
        for (size_t v = 0; v < bodyNow_.size(); ++v) bodyNow_[v] = col_->queryVertexPosition(static_cast<uint32_t>(v));
        for (size_t i = 0; i < X.size(); ++i) { const BodyContact c = col_->closest(X[i]); sdNow_[i] = c.found ? c.signedDistance : -1.0f; }
        active_.assign(bodyTopo_.tris.size(), 0);
        for (uint32_t t = 0; t < active_.size(); ++t) active_[t] = col_->triangleCulled(t) ? 0 : 1;
        const SweptResult sw = sweptClearance(bodyTopo_, active_, bodyPrev_, bodyNow_, cloth_, clothPrev_, X, &sdPrev_, &sdNow_, sopt_);
        ++s_.substeps;
        s_.sweptVf += sw.vfCross; s_.sweptFv += sw.fvCross; s_.sweptEe += sw.eeCross;
        s_.sweptIndeterminate += sw.vfIndeterminate + sw.fvIndeterminate + sw.eeIndeterminate;
        s_.tunnellingVertices += sw.clothVerticesTunnelling;
        s_.sweptDegenerate += sw.degenerate;
        s_.substepsWithCrossing += (sw.vfCross + sw.fvCross + sw.eeCross) > 0;
        s_.sweptMs += sw.milliseconds;
        frameVf_ += sw.vfCross; frameFv_ += sw.fvCross; frameEe_ += sw.eeCross; frameTunnel_ += sw.clothVerticesTunnelling;
        bodyPrev_.swap(bodyNow_);
        clothPrev_ = X;
        sdPrev_.swap(sdNow_);
    }

    int level_ = 0;
    const CharacterAsset* body_ = nullptr;
    const DeformableBodyCollider* col_ = nullptr;
    std::string clip_;
    ClearanceSummary s_;
    clearance::EdgeTopology cloth_, bodyTopo_;
    clearance::DiscreteOptions dopt_;
    clearance::SweptOptions sopt_;
    std::vector<Vec3> bodyPrev_, bodyNow_, clothPrev_;
    std::vector<float> sdPrev_, sdNow_;
    std::vector<char> active_;
    size_t frameVf_ = 0, frameFv_ = 0, frameEe_ = 0, frameTunnel_ = 0;
};

// One CLEARANCE line, printed after the run's METRIC line (same tag / garment / clip). The particle fields repeat the
// gated values for side-by-side reading; they are copied from the result, not recomputed.
inline void printClearance(const char* tag, const char* garment, const std::string& clip, size_t penetrating, size_t eligible,
                           float fraction, const ClearanceSummary& s) {
    const char* const* segmentNames = kSmplJointNames.data();
    const size_t segmentCount = kSmplJointNames.size();
    if (!s.measured) return;
    std::string regions;
    std::vector<std::pair<size_t, int>> bySeg;
    for (const auto& [seg, n] : s.recordsBySegment) bySeg.push_back({n, seg});
    std::sort(bySeg.begin(), bySeg.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    for (size_t k = 0; k < bySeg.size() && k < 5; ++k) {
        const int seg = bySeg[k].second;
        regions += (k ? "|" : "") + std::string(seg >= 0 && static_cast<size_t>(seg) < segmentCount ? segmentNames[seg] : "none") + ":" + std::to_string(bySeg[k].first);
    }
    const int ws = s.worstSegment;
    std::printf("CLEARANCE %s garment=%s clip=%s level=%d frames=%d fit_offset_mm=%.1f motion_offset_mm=%.1f "
                "particle_penetrating_worst=%zu/%zu particle_penetration_pct=%.3f "
                "tris_x_worst=%zu@f%d/%.2fs tris_hidden_worst=%zu@f%d/%.2fs edges_x_worst=%zu edges_hidden_worst=%zu body_edges_x_worst=%zu "
                "frames_with_intersection=%zu frames_with_hidden=%zu swept_crossings=%zu swept_vf=%zu swept_fv=%zu swept_ee=%zu tunnelling_vertices=%zu "
                "min_vertex_sd_mm=%.2f min_edge_mid_sd_mm=%.2f min_tri_sampled_mm=%.2f vertex_within_offset_worst=%zu "
                "indeterminate_worst=%zu swept_indeterminate=%zu degenerate_tris_worst=%zu swept_degenerate=%zu not_found_worst=%zu "
                "worst_region=%s worst_cloth_tri=%d worst_body_tri=%d regions=%s discrete_ms_frame=%.1f swept_ms_substep=%.2f\n",
                tag, garment, clip.c_str(), s.level, s.frames, s.fitOffset * 1000.0f, s.motionOffset * 1000.0f, penetrating, eligible, fraction * 100.0f,
                s.trisIntersectingWorst, s.trisIntersectingFrame, s.trisIntersectingTime, s.trisHiddenWorst, s.trisHiddenFrame, s.trisHiddenTime,
                s.edgesCrossWorst, s.edgesHiddenWorst, s.bodyEdgesCrossWorst, s.framesWithIntersection, s.framesWithHidden, s.sweptCrossings(), s.sweptVf,
                s.sweptFv, s.sweptEe, s.tunnellingVertices, s.minVertexSd * 1000.0f, s.minEdgeMidSd * 1000.0f, s.minTriSampled * 1000.0f,
                s.vertexWithinOffsetWorst, s.indeterminateWorst, s.sweptIndeterminate, s.degenerateTrisWorst, s.sweptDegenerate, s.notFoundWorst,
                ws >= 0 && static_cast<size_t>(ws) < segmentCount ? segmentNames[ws] : "none", s.worstClothTriangle, s.worstBodyTriangle,
                regions.empty() ? "none" : regions.c_str(), s.frames ? s.discreteMs / s.frames : 0.0, s.substeps ? s.sweptMs / s.substeps : 0.0);
    std::fflush(stdout);
}

} // namespace clo3d::test
