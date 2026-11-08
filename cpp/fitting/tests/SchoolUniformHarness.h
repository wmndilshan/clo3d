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
    size_t crossingFrames = 0, frames = 0, finalCrossing = 0;
    size_t crossingBodice = 0, crossingSleeve = 0, crossingSkirt = 0, crossingCollar = 0;   // at the worst crossing frame
    size_t openingBodice = 0, openingSleeve = 0, openingSkirt = 0, openingCollar = 0;       // at the worst opening frame: the edge's panel
    float maxOpeningTime = 0, maxOpeningDistance = 0;                                        // time of that frame, and its largest distance to the edge
    float maxCrossingDepth = 0, maxCrossingTime = 0, maxDriftTime = 0;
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
        // Sewn vertices are interior. So is the whole waist line: it is a closed seam, not an opening a tie could
        // legitimately pass through.
        std::vector<uint32_t> interior;
        for (const auto& sp : s.sewing) if (sp.a < tie0_ && sp.b < tie0_) { interior.push_back(sp.a); interior.push_back(sp.b); }
        using B = BlousePatternGenerator;
        using U = SchoolUniformPatternGenerator;
        const std::pair<size_t, uint64_t> waist[] = {{0, B::kFrontHem}, {1, B::kFrontHem}, {2, B::kHem}, {5, U::kSkirtWaist}, {6, U::kSkirtWaist}, {7, U::kSkirtWaist}};
        for (const auto& e : waist) { const auto it = s.edgeVertices.find(e); if (it != s.edgeVertices.end()) interior.insert(interior.end(), it->second.begin(), it->second.end()); }
        classifier_.markInterior(interior);
        r_ = TieResult{};
        r_.present = tie0_ < nv_;
        if (!r_.present) return;
        std::vector<char> att(nv_, 0);
        for (const auto& a : s.clothAttachments) att[a.particle] = 1;
        knot_.clear(); blade_.clear();
        tip_ = tie0_;
        for (size_t i = tie0_; i < nv_; ++i) {
            (att[i] ? knot_ : blade_).push_back(i);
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
    // Per frame. `J`: current joints (torso axis for the swing angle).
    void frame(const GarmentSimulation& sim, const DeformableBodyCollider& collider, const std::array<Vec3, kSmplJointCount>& J, float t) {
        if (!r_.present) return;
        const auto& P = sim.solver().positions;
        const auto& V = sim.solver().velocities;
        for (size_t i = tie0_; i < nv_; ++i) {
            if (!std::isfinite(P[i].x) || !std::isfinite(P[i].y) || !std::isfinite(P[i].z)) { r_.finite = false; return; }
            r_.maxSpeed = std::max(r_.maxSpeed, glm::length(V[i]));
        }
        // Rotation-invariant: change of the knot-centre to anchor distance (a world-space offset difference would
        // count a rigid torso turn as drift).
        const float drift = std::abs(glm::length(knotCentre(P) - P[anchor_]) - glm::length(restOffset_));
        if (drift > r_.maxKnotDrift) { r_.maxKnotDrift = drift; r_.maxDriftTime = t; }
        size_t crossing = 0, opening = 0, ambiguous = 0, inside = 0;
        size_t byPanel[4] = {0, 0, 0, 0};   // bodice, sleeve, skirt, collar
        size_t openPanel[4] = {0, 0, 0, 0};
        float openDistance = 0.0f;
        const auto outward = [&](const Vec3& q) { const BodyContact c = collider.closest(q); return c.found ? c.normal : Vec3(0.0f); };
        for (size_t i : blade_) {
            const BodyContact ct = collider.closest(P[i]);
            if (ct.found && ct.signedDistance < 0.0f) ++inside;
            const LayerClassification lc = classifier_.classify(P[i], P, outward);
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
        r_.maxAmbiguous = std::max(r_.maxAmbiguous, ambiguous);
        r_.maxInsideBody = std::max(r_.maxInsideBody, inside);
        // Swing: angle between knot -> blade tip and the torso's downward axis (neck -> pelvis).
        const Vec3 down = glm::normalize(J[kPelvis] - J[kNeck]);
        const Vec3 v = P[tip_] - knotCentre(P);
        if (glm::length(v) > 1e-4f) r_.maxSwingDeg = std::max(r_.maxSwingDeg, glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(v), down), -1.0f, 1.0f))));
    }
    const TieResult& result() const { return r_; }
    size_t tieBegin() const { return tie0_; }
    const std::vector<size_t>& blade() const { return blade_; }
    const std::vector<size_t>& knot() const { return knot_; }

private:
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
    TieResult r_;
};

inline void printTie(const char* tag, const std::string& clip, const TieResult& t, bool within) {
    std::printf("METRIC tie tag=%s clip=\"%s\" knot=%zu blade=%zu finite=%d knot_drift_mm=%.2f@%.2fs crossing=%zu(%.1f%%)@%.2fs crossing_frames=%zu/%zu final_crossing=%zu depth_mm=%.1f "
                "bodice=%zu sleeve=%zu skirt=%zu collar=%zu opening=%zu open_at=%.2f open_bodice=%zu open_sleeve=%zu open_skirt=%zu open_collar=%zu open_dist_mm=%.1f ambiguous=%zu inside_body=%zu max_speed=%.2f swing_deg=%.1f within_tie_limits=%d\n",
                tag, clip.c_str(), t.knot, t.blade, t.finite, t.maxKnotDrift * 1000.0f, t.maxDriftTime, t.maxCrossing, 100.0f * t.maxCrossingFraction,
                t.maxCrossingTime, t.crossingFrames, t.frames, t.finalCrossing, t.maxCrossingDepth * 1000.0f, t.crossingBodice, t.crossingSleeve, t.crossingSkirt, t.crossingCollar, t.maxOpening, t.maxOpeningTime, t.openingBodice, t.openingSleeve, t.openingSkirt, t.openingCollar, t.maxOpeningDistance * 1000.0f,
                t.maxAmbiguous, t.maxInsideBody, t.maxSpeed, t.maxSwingDeg, within);
}

} // namespace clo3d::test
