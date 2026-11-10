#pragma once
// School uniform measurements shared by the uniform tests (SCHOOL_UNIFORM_MOTION_VALIDATION.md): seam gaps by seam
// group, and the tie checks. The tie limits are defined here, before any motion run, from the existing limits:
//   knot drift      <= Limits::seamGap (15 mm): the knot is stitched to the collar / placket, so its slide relative
//                      to the frock is judged as a seam opening;
//   tie crossing    <= Limits::fraction (2%) of the blade particles in any frame: LayerPenetrationClassifier relation
//                      Crossing against the frock surface (exact closest surface point, interior, face normal agreeing
//                      with the body normal, on the body side). Opening and ambiguous are reported, not gated.
//   finite tie particles. The tie particles are also inside every general metric (stretch, penetration, gaps).
// Reported, not gated: tie max speed, blade swing angle from the torso axis, tie particles inside the body.
#include "MotionClothHarness.h"
#include "fitting/SchoolUniformGarments.h"
#include "physics/LayerPenetrationClassifier.h"
#include "geometry/TriangleIntersection.h"

namespace clo3d::test {

struct TieLimits { float knotDrift = 0.015f; float crossingFraction = 0.02f; };

struct UniformFrame {
    float waistGap = 0, sleeveGap = 0, collarGap = 0, otherGap = 0;
};

struct TieResult {
    bool present = false, finite = true;
    size_t knot = 0, blade = 0;
    float maxKnotDrift = 0, maxCrossingFraction = 0, maxSpeed = 0, maxSwingDeg = 0;
    size_t maxCrossing = 0, maxOpening = 0, maxAmbiguous = 0, maxInsideBody = 0;
    size_t maxCrossingUnconfirmed = 0;   // classifier crossings before layer-parity confirmation, worst frame (reported, not gated)
    size_t maxCrossingUncovered = 0;     // of those, nothing between them and the body but not covered by the frock, worst frame
    size_t crossingFrames = 0, frames = 0, finalCrossing = 0;
    size_t crossingBodice = 0, crossingSleeve = 0, crossingSkirt = 0, crossingCollar = 0;   // at the worst crossing frame
    size_t openingBodice = 0, openingSleeve = 0, openingSkirt = 0, openingCollar = 0;       // at the worst opening frame: the edge's panel
    float maxOpeningTime = 0, maxOpeningDistance = 0;                                        // time of that frame, and its largest distance to the edge
    float maxCrossingDepth = 0, maxCrossingTime = 0, maxDriftTime = 0;
    // Head and neck (SCHOOL_UNIFORM_TIE_HEAD_COLLISION.md; reported, not gated). Measured only after setHead().
    bool headMeasured = false;
    size_t maxHeadPairs = 0;          // tie triangle x head/neck triangle intersections (exact), worst frame
    size_t maxInsideHead = 0;         // tie particles inside the body whose nearest surface is head/neck, worst frame
    float maxHeadDepth = 0;           // their largest depth
    size_t framesAboveNeck = 0;       // frames with any blade particle above the neck joint (along the torso axis)
    float minHeadClearance = 1e9f;    // closest approach of a blade particle to the head/neck surface (signed)
    float maxHeadPairsTime = 0;
    size_t maxHeadPairsByKind[4] = {0, 0, 0, 0};   // worst frame each: blade x head (face), blade x neck, knot x head, knot x neck
    bool within(const TieLimits& l) const { return !present || (finite && maxKnotDrift <= l.knotDrift && maxCrossingFraction <= l.crossingFraction); }
};

// Seam groups by Garment::seams index (BlousePatternGenerator 0-10, SchoolUniformPatternGenerator 11-21).
inline UniformFrame uniformSeamGroups(const GarmentSimulation& sim) {
    UniformFrame f;
    const auto g = sim.seamGaps();
    for (size_t s = 0; s < g.size(); ++s) {
        float& slot = (s >= 11 && s <= 13) ? f.waistGap : (s >= 4 && s <= 9) ? f.sleeveGap : (s >= 17 && s <= 21) ? f.collarGap : f.otherGap;
        slot = std::max(slot, g[s].gap);
    }
    return f;
}

class TieMonitor {
public:
    // `fitted`: the fitted simulation (rest state of the knot relative to the frock).
    void init(const SewnGarment& s, const GarmentSimulation& fitted) {
        tie0_ = SchoolUniformGarments::tieVertexBegin(s);
        nv_ = s.flatMesh.vertices.size();
        panel_ = s.vertexPanel;
        frockTris_.clear();
        for (size_t t = 0; t + 2 < s.flatMesh.indices.size(); t += 3)
            if (s.flatMesh.indices[t] < tie0_) frockTris_.push_back({s.flatMesh.indices[t], s.flatMesh.indices[t + 1], s.flatMesh.indices[t + 2]});
        classifier_.setup(frockTris_);
        classifier_.pseudoNormals = pseudoNormals;
        // Sewn vertices are interior. So is the whole waist line: it is a closed seam, not an opening a tie could
        // legitimately pass through.
        std::vector<uint32_t> interior;
        for (const auto& sp : s.sewing) if (sp.a < tie0_ && sp.b < tie0_) { interior.push_back(sp.a); interior.push_back(sp.b); }
        using B = BlousePatternGenerator;
        using U = SchoolUniformPatternGenerator;
        const std::pair<size_t, uint64_t> waist[] = {{0, B::kFrontHem}, {1, B::kFrontHem}, {2, B::kHem}, {5, U::kSkirtWaist}, {6, U::kSkirtWaist}, {7, U::kSkirtWaist}};
        for (const auto& e : waist) { const auto it = s.edgeVertices.find(e); if (it != s.edgeVertices.end()) interior.insert(interior.end(), it->second.begin(), it->second.end()); }
        classifier_.markInterior(interior);
        legacy_ = classifier_;
        legacy_.pseudoNormals = !pseudoNormals;
        r_ = TieResult{};
        r_.present = tie0_ < nv_;
        if (!r_.present) return;
        std::vector<char> att(nv_, 0);
        for (const auto& a : s.clothAttachments) att[a.particle] = 1;
        knot_.clear(); blade_.clear();
        tip_ = tie0_;
        for (size_t i = tie0_; i < nv_; ++i) {
            // Knot: the attached rows at the top. Attached particles further down (an optional tie clip) stay in the blade,
            // so the blade count and knot drift keep their meaning.
            (att[i] && s.flatMesh.vertices[i].y >= -knotLength - 1e-5f ? knot_ : blade_).push_back(i);
            if (s.flatMesh.vertices[i].y < s.flatMesh.vertices[tip_].y) tip_ = i;   // pointed tip (lowest in the pattern)
        }
        r_.knot = knot_.size();
        r_.blade = blade_.size();
        const auto& P = fitted.solver().positions;
        const Vec3 c = knotCentre(P);
        float best = 1e9f;
        for (size_t i = 0; i < tie0_; ++i) { const float d = glm::length(P[i] - c); if (d < best) { best = d; anchor_ = i; } }
        restOffset_ = c - P[anchor_];
    }
    // Optional: measure the tie against the head and neck. `vertexSegment`: SMPL segment per render vertex; `s`: the garment.
    void setHead(const DeformableBodyCollider& collider, const std::vector<int8_t>& vertexSegment, const SewnGarment& s) {
        headTris_.clear(); headTri_.assign(collider.triangleCount(), 0);
        for (uint32_t t = 0; t < collider.triangleCount(); ++t) {
            const int seg = vertexSegment[collider.triangleRenderVertex(t, 0)];
            if (seg == kHead || seg == kNeck) { headTris_.push_back(t); headTri_[t] = seg == kHead ? 2 : 1; }
        }
        tieTris_.clear();
        for (size_t t = 0; t + 2 < s.flatMesh.indices.size(); t += 3)
            if (s.flatMesh.indices[t] >= tie0_ && s.flatMesh.indices[t + 1] >= tie0_ && s.flatMesh.indices[t + 2] >= tie0_)
                tieTris_.push_back({s.flatMesh.indices[t], s.flatMesh.indices[t + 1], s.flatMesh.indices[t + 2]});
        isKnot_.assign(nv_, 0);
        for (size_t i : knot_) isKnot_[i] = 1;
        r_.headMeasured = !headTris_.empty();
    }
    // Per frame. `J`: current joints (torso axis for the swing angle).
    void frame(const GarmentSimulation& sim, const DeformableBodyCollider& collider, const std::array<Vec3, kSmplJointCount>& J, float t) {
        if (!r_.present) return;
        const auto& P = sim.solver().positions;
        if (r_.headMeasured) measureHead(P, collider, J, t);
        const auto& V = sim.solver().velocities;
        for (size_t i = tie0_; i < nv_; ++i) {
            if (!std::isfinite(P[i].x) || !std::isfinite(P[i].y) || !std::isfinite(P[i].z)) { r_.finite = false; return; }
            r_.maxSpeed = std::max(r_.maxSpeed, glm::length(V[i]));
        }
        // Rotation-invariant: change of the knot-centre to anchor distance (a world-space offset difference would
        // count a rigid torso turn as drift).
        const float drift = std::abs(glm::length(knotCentre(P) - P[anchor_]) - glm::length(restOffset_));
        if (drift > r_.maxKnotDrift) { r_.maxKnotDrift = drift; r_.maxDriftTime = t; }
        size_t crossing = 0, opening = 0, ambiguous = 0, inside = 0, classifierCrossing = 0, uncovered = 0;
        size_t byPanel[4] = {0, 0, 0, 0};   // bodice, sleeve, skirt, collar
        size_t openPanel[4] = {0, 0, 0, 0};
        float openDistance = 0.0f;
        const auto outward = [&](const Vec3& q) { const BodyContact c = collider.closest(q); return c.found ? c.normal : Vec3(0.0f); };
        // Frock orientation for the winding number, once, from the first measured frame (the fitted state at the clip start).
        if (!classifier_.oriented()) classifier_.orientComponents(P, outward);
        for (size_t i : blade_) {
            const BodyContact ct = collider.closest(P[i]);
            if (ct.found && ct.signedDistance < 0.0f) ++inside;
            const LayerClassification lc = classifier_.classify(P[i], P, outward);
            if (trace) {
                // Audit of both side definitions against an independent test: frock surfaces crossed by the segment from
                // the particle to its nearest body point (behind the frock, a real crossing: 0; in front: odd).
                const LayerClassification alt = legacy_.classify(P[i], P, outward);
                if (lc.relation == LayerRelation::Crossing || alt.relation == LayerRelation::Crossing) {
                    const BodyContact bp = collider.closest(P[i]);
                    int layers = 0;
                    for (const auto& ft : frockTris_)
                        if (clothcollision::segmentTriangle(P[i], bp.point, P[ft[0]], P[ft[1]], P[ft[2]]) >= 0.0f) ++layers;
                    std::printf("TIECMP t=%.3f i=%zu gating=%s other=%s region=%d layers_to_body=%d gating_sd_mm=%.2f other_sd_mm=%.2f dist_mm=%.2f\n", t, i,
                                layerRelationName(lc.relation), layerRelationName(alt.relation), lc.region, layers, lc.signedDistance * 1000.0f,
                                alt.signedDistance * 1000.0f, lc.distance * 1000.0f);
                }
            }
            if (lc.relation == LayerRelation::Opening) {
                ++opening;
                openDistance = std::max(openDistance, lc.distance);
                if (lc.triangle >= 0) {
                    const uint32_t pan = panel_[frockTris_[lc.triangle][0]];
                    ++openPanel[pan <= 2 ? 0 : pan <= 4 ? 1 : pan <= 7 ? 2 : 3];
                }
            }
            else if (lc.relation == LayerRelation::Ambiguous) ++ambiguous;
            else if (lc.relation == LayerRelation::Crossing) {
                // Confirmation by layer parity (SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md): the classifier's side comes from
                // one triangle's normal and is wrong beside sharp gather folds. A particle behind the frock has no frock
                // surface (or an even number, through a fold) between it and its nearest body point; one in front has an
                // odd number. Only confirmed crossings count; the classifier's own count is kept as crossingUnconfirmed.
                // Covered: a particle behind the frock also has the frock outside it, an odd number of frock surfaces on
                // the ray from its nearest body point through it and on (0.5 m). One beside or in front of the garment
                // (a blade swinging out, or up in front of the collar) has none, though nothing lies between it and the
                // body either (test_layer_penetration_classifier "covered vs beside"; SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md).
                // Covered, by the frock's generalized winding number (2026-11-10, SCHOOL_UNIFORM_RELIABILITY_FINAL.md): > 0.5
                // inside the garment shell, < 0.5 beside it, in front of it or beyond an opening. It replaces the outward
                // ray parity of the previous phase (Cover::OutwardRay, kept for comparison), which an open boundary can
                // flip: a ray entering a flared skirt and leaving through the hem (test_layer_penetration_classifier "open
                // hem ray artifact").
                const BodyContact bp = collider.closest(P[i]);
                const int layers = confirmByLayers && bp.found ? classifier_.layersBetween(P[i], bp.point, P) : 0;
                const int out = bp.found ? classifier_.layersAlongRay(P[i], P[i] - bp.point, 0.5f, P) : 1;
                const double w = classifier_.windingNumber(P[i], P);
                const bool covered = cover == Cover::None ? true : cover == Cover::OutwardRay ? (out % 2 == 1) : (w > 0.5);
                ++classifierCrossing;
                if (trace) {
                    const Vec3 prev = i - tie0_ < lastTie_.size() ? lastTie_[i - tie0_] : P[i];
                    const BodyContact bq = collider.closest(lc.closest);
                    const auto& ft = frockTris_[lc.triangle];
                    const Vec3 vq = (V[ft[0]] + V[ft[1]] + V[ft[2]]) / 3.0f;   // local frock velocity at the closest triangle
                    // Identity of the frock layers crossed toward the body: panel of each triangle hit.
                    std::string inPanels;
                    if (bp.found)
                        for (const auto& f : frockTris_)
                            if (clothcollision::segmentTriangle(P[i], bp.point, P[f[0]], P[f[1]], P[f[2]]) >= 0.0f) inPanels += std::to_string(panel_[f[0]]) + ",";
                    std::printf("TIECROSS t=%.3f i=%zu p=(%.4f %.4f %.4f) prev=(%.4f %.4f %.4f) tri=%d region=%d panel=%u q=(%.4f %.4f %.4f) n=(%.3f %.3f %.3f) "
                                "sd_mm=%.2f agree=%.2f dist_mm=%.2f body_sd_p_mm=%.2f body_sd_q_mm=%.2f layers_out=%d layers_to_body=%d winding=%.3f "
                                "v_tie=(%.2f %.2f %.2f) v_frock=(%.2f %.2f %.2f) in_layer_contact=%d body_layers=[%s] confirmed=%d\n",
                                t, i, P[i].x, P[i].y, P[i].z, prev.x, prev.y, prev.z, lc.triangle, lc.region, panel_[frockTris_[lc.triangle][0]], lc.closest.x, lc.closest.y,
                                lc.closest.z, lc.normal.x, lc.normal.y, lc.normal.z, lc.signedDistance * 1000.0f, lc.normalAgreement, lc.distance * 1000.0f,
                                bp.signedDistance * 1000.0f, bq.signedDistance * 1000.0f, out, layers, w, V[i].x, V[i].y, V[i].z, vq.x, vq.y, vq.z,
                                lc.distance < kTieLayerThickness ? 1 : 0, inPanels.c_str(), (layers % 2 == 0 && covered) ? 1 : 0);
                }
                if (layers % 2 == 1) continue;   // in front of the frock: not a crossing
                if (!covered) { ++uncovered; continue; }   // not covered by the frock: beside it, not behind it
                ++crossing;
                r_.maxCrossingDepth = std::max(r_.maxCrossingDepth, -lc.signedDistance);
                const uint32_t pan = panel_[frockTris_[lc.triangle][0]];
                ++byPanel[pan <= 2 ? 0 : pan <= 4 ? 1 : pan <= 7 ? 2 : 3];
            }
        }
        ++r_.frames;
        r_.crossingFrames += crossing > 0;
        r_.finalCrossing = crossing;
        if (crossing > r_.maxCrossing) {
            r_.maxCrossing = crossing; r_.maxCrossingTime = t;
            r_.crossingBodice = byPanel[0]; r_.crossingSleeve = byPanel[1]; r_.crossingSkirt = byPanel[2]; r_.crossingCollar = byPanel[3];
        }
        r_.maxCrossingFraction = std::max(r_.maxCrossingFraction, blade_.empty() ? 0.0f : static_cast<float>(crossing) / blade_.size());
        if (opening > r_.maxOpening) {
            r_.maxOpening = opening; r_.maxOpeningTime = t; r_.maxOpeningDistance = openDistance;
            r_.openingBodice = openPanel[0]; r_.openingSleeve = openPanel[1]; r_.openingSkirt = openPanel[2]; r_.openingCollar = openPanel[3];
        }
        if (trace) lastTie_.assign(P.begin() + tie0_, P.begin() + nv_);
        r_.maxAmbiguous = std::max(r_.maxAmbiguous, ambiguous);
        r_.maxCrossingUnconfirmed = std::max(r_.maxCrossingUnconfirmed, classifierCrossing);
        r_.maxCrossingUncovered = std::max(r_.maxCrossingUncovered, uncovered);
        r_.maxInsideBody = std::max(r_.maxInsideBody, inside);
        // Swing: angle between knot -> blade tip and the torso's downward axis (neck -> pelvis).
        const Vec3 down = glm::normalize(J[kPelvis] - J[kNeck]);
        const Vec3 v = P[tip_] - knotCentre(P);
        if (glm::length(v) > 1e-4f) r_.maxSwingDeg = std::max(r_.maxSwingDeg, glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(v), down), -1.0f, 1.0f))));
    }
    const TieResult& result() const { return r_; }
    bool trace = false;   // diagnostic: print every crossing particle per frame (TIECROSS lines); off by default
    bool confirmByLayers = true;  // crossings confirmed by layer parity (false: the classifier alone, the original definition)
    // And by the frock covering the particle. Winding (default): generalized winding number > 0.5; OutwardRay: the
    // 2026-11-09 definition (outward ray parity, fooled by the open hem); None: the 2026-11-08 definition.
    enum class Cover { None = 0, OutwardRay = 1, Winding = 2 };
    Cover cover = Cover::Winding;
    float knotLength = 0.045f;    // SchoolUniformConfig::tieKnotLength; set before init()
    static constexpr float kTieLayerThickness = 0.004f;   // tie/frock layer contact distance (SchoolUniformGarments layerPairs)
    bool pseudoNormals = false;   // classifier side at edges/vertices (LayerPenetrationClassifier::pseudoNormals); set before init()
    size_t tieBegin() const { return tie0_; }
    const std::vector<size_t>& blade() const { return blade_; }
    const std::vector<size_t>& knot() const { return knot_; }

private:
    void measureHead(const std::vector<Vec3>& P, const DeformableBodyCollider& collider, const std::array<Vec3, kSmplJointCount>& J, float t) {
        // Tie triangle x head/neck triangle: exact intersection, box prefilter.
        size_t pairs = 0, byKind[4] = {0, 0, 0, 0};   // blade x head, blade x neck, knot x head, knot x neck
        for (const auto& tt : tieTris_) {
            const bool knotTri = isKnot_[tt[0]] || isKnot_[tt[1]] || isKnot_[tt[2]];
            const Vec3 a = P[tt[0]], b = P[tt[1]], c = P[tt[2]];
            if (!std::isfinite(a.x) || !std::isfinite(b.x) || !std::isfinite(c.x)) continue;
            const Vec3 lo = glm::min(glm::min(a, b), c), hi = glm::max(glm::max(a, b), c);
            for (uint32_t h : headTris_) {
                const Vec3 d = collider.triangleQueryVertex(h, 0), e = collider.triangleQueryVertex(h, 1), f = collider.triangleQueryVertex(h, 2);
                if (glm::any(glm::lessThan(hi, glm::min(glm::min(d, e), f))) || glm::any(glm::greaterThan(lo, glm::max(glm::max(d, e), f)))) continue;
                if (trianglesIntersect(a, b, c, d, e, f)) { ++pairs; ++byKind[(knotTri ? 2 : 0) + (headTri_[h] == 2 ? 0 : 1)]; }
            }
        }
        if (pairs > r_.maxHeadPairs) { r_.maxHeadPairs = pairs; r_.maxHeadPairsTime = t; }
        if (trace) {
            // Knot geometry against the neck, per frame: knot particle clearance to the body (min, and the deepest inside),
            // and the neck vertices nearest the knot plane (how far the neck surface pushes through the knot).
            float minKnot = 1e9f;
            for (size_t i : knot_) { const BodyContact c = collider.closest(P[i]); if (c.found) minKnot = std::min(minKnot, c.signedDistance); }
            float neckThrough = 0.0f;   // largest distance of a neck vertex in front of a knot triangle it intersects
            for (const auto& tt : tieTris_) {
                if (!(isKnot_[tt[0]] || isKnot_[tt[1]] || isKnot_[tt[2]])) continue;
                const Vec3 a = P[tt[0]], b = P[tt[1]], c = P[tt[2]];
                Vec3 nk = glm::cross(b - a, c - a);
                const float nl = glm::length(nk);
                if (nl < 1e-12f) continue;
                nk /= nl;
                const Vec3 lo = glm::min(glm::min(a, b), c), hi = glm::max(glm::max(a, b), c);
                for (uint32_t h : headTris_) {
                    if (headTri_[h] != 1) continue;
                    const Vec3 d = collider.triangleQueryVertex(h, 0), e = collider.triangleQueryVertex(h, 1), f = collider.triangleQueryVertex(h, 2);
                    if (glm::any(glm::lessThan(hi, glm::min(glm::min(d, e), f))) || glm::any(glm::greaterThan(lo, glm::max(glm::max(d, e), f)))) continue;
                    if (!trianglesIntersect(a, b, c, d, e, f)) continue;
                    // Orient the knot normal away from the body (towards the knot's own clearance side).
                    const BodyContact kc = collider.closest((a + b + c) / 3.0f);
                    const Vec3 out = kc.found && glm::dot(nk, kc.normal) < 0.0f ? -nk : nk;
                    for (const Vec3& q : {d, e, f}) neckThrough = std::max(neckThrough, glm::dot(q - a, out));
                }
            }
            std::printf("TIEHEAD t=%.3f knot_neck=%zu knot_face=%zu blade_face=%zu knot_min_body_clearance_mm=%.2f neck_vertex_through_knot_mm=%.2f\n", t, byKind[3], byKind[2],
                        byKind[0], minKnot * 1000.0f, neckThrough * 1000.0f);
        }
        for (int k = 0; k < 4; ++k) r_.maxHeadPairsByKind[k] = std::max(r_.maxHeadPairsByKind[k], byKind[k]);
        // Tie particles inside the body at the head/neck, and the blade's clearance to it.
        size_t inside = 0;
        const Vec3 up = glm::normalize(J[kNeck] - J[kPelvis]);
        bool above = false;
        for (size_t i = tie0_; i < nv_; ++i) {
            const BodyContact c = collider.closest(P[i]);
            if (!c.found || !headTri_[c.triangle]) continue;
            if (c.signedDistance < 0.0f) { ++inside; r_.maxHeadDepth = std::max(r_.maxHeadDepth, -c.signedDistance); }
            r_.minHeadClearance = std::min(r_.minHeadClearance, c.signedDistance);
        }
        for (size_t i : blade_) above = above || glm::dot(P[i] - J[kNeck], up) > 0.0f;
        r_.framesAboveNeck += above;
        r_.maxInsideHead = std::max(r_.maxInsideHead, inside);
    }
    std::vector<Vec3> lastTie_;       // trace: tie positions of the previous frame
    std::vector<uint32_t> headTris_;
    std::vector<char> headTri_;       // 1 neck, 2 head
    std::vector<char> isKnot_;        // per particle: kinematic knot
    std::vector<std::array<uint32_t, 3>> tieTris_;

    Vec3 knotCentre(const std::vector<Vec3>& P) const {
        Vec3 c(0.0f);
        for (size_t i : knot_) c += P[i];
        return knot_.empty() ? c : c / static_cast<float>(knot_.size());
    }
    size_t tie0_ = 0, nv_ = 0, anchor_ = 0, tip_ = 0;
    Vec3 restOffset_{0.0f};
    std::vector<size_t> knot_, blade_;
    std::vector<uint32_t> panel_;
    std::vector<LayerPenetrationClassifier::Tri> frockTris_;
    LayerPenetrationClassifier classifier_;
    LayerPenetrationClassifier legacy_;   // the other side definition, for the trace
    TieResult r_;
};

inline void printTie(const char* tag, const std::string& clip, const TieResult& t, bool within) {
    std::printf("METRIC tie tag=%s clip=\"%s\" knot=%zu blade=%zu finite=%d knot_drift_mm=%.2f@%.2fs crossing=%zu(%.1f%%)@%.2fs crossing_frames=%zu/%zu final_crossing=%zu depth_mm=%.1f "
                "bodice=%zu sleeve=%zu skirt=%zu collar=%zu opening=%zu open_at=%.2f open_bodice=%zu open_sleeve=%zu open_skirt=%zu open_collar=%zu open_dist_mm=%.1f ambiguous=%zu inside_body=%zu max_speed=%.2f swing_deg=%.1f within_tie_limits=%d crossing_unconfirmed=%zu crossing_uncovered=%zu\n",
                tag, clip.c_str(), t.knot, t.blade, t.finite, t.maxKnotDrift * 1000.0f, t.maxDriftTime, t.maxCrossing, 100.0f * t.maxCrossingFraction,
                t.maxCrossingTime, t.crossingFrames, t.frames, t.finalCrossing, t.maxCrossingDepth * 1000.0f, t.crossingBodice, t.crossingSleeve, t.crossingSkirt, t.crossingCollar, t.maxOpening, t.maxOpeningTime, t.openingBodice, t.openingSleeve, t.openingSkirt, t.openingCollar, t.maxOpeningDistance * 1000.0f,
                t.maxAmbiguous, t.maxInsideBody, t.maxSpeed, t.maxSwingDeg, within, t.maxCrossingUnconfirmed, t.maxCrossingUncovered);
    if (t.headMeasured)
        std::printf("METRIC tie_head tag=%s clip=\"%s\" head_pairs=%zu@%.2fs inside_head=%zu head_depth_mm=%.1f frames_above_neck=%zu/%zu min_head_clearance_mm=%.1f blade_face=%zu blade_neck=%zu knot_face=%zu knot_neck=%zu\n", tag, clip.c_str(),
                    t.maxHeadPairs, t.maxHeadPairsTime, t.maxInsideHead, t.maxHeadDepth * 1000.0f, t.framesAboveNeck, t.frames, t.minHeadClearance * 1000.0f,
                    t.maxHeadPairsByKind[0], t.maxHeadPairsByKind[1], t.maxHeadPairsByKind[2], t.maxHeadPairsByKind[3]);
}

} // namespace clo3d::test
