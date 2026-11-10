#pragma once
// Saree outfit motion runs with saree-specific metrics, measured EVERY frame (SAREE_OUTFIT_VALIDATION.md).
//
// The unstitched saree has no seams, so the garment seam metric applies to the blouse only. Saree metrics:
//   stretch p95 / max over the saree's distance constraints (continuous fabric must not overstretch);
//   tuck stretch: 95th percentile of the stretch of constraints touching the tuck vertices (fabric tearing away from
//   the tuck; the max is reported too, it is dominated by single constraints at fold lines);
//   body penetration of saree particles (fraction, max / mean depth);
//   saree under blouse: saree particles within 3 cm of a blouse particle and more than 5 mm beneath it along that
//   blouse particle's outward body normal (and closer to the body), i.e. on the skin side of the blouse;
//   pallu retention: distance from the pallu-at-shoulder centroid to the shoulder joint (pallu slipping off);
//   pleat spread: lateral (pelvis-frame) spread of the pleat particles at mid-height, relative to the fitted state;
//   instability: particles faster than 5 m/s (self-collision blow-ups), max speed, non-finite particles.
#include "MotionClothHarness.h"
#include "fitting/SareeOutfit.h"
#include "physics/LayerPenetrationClassifier.h"
#include <map>
#include <unordered_map>

namespace clo3d::test {

struct SareeLimits {
    float penetrationFraction = 0.02f, depth = 0.015f;   // body penetration (as every garment)
    float blouseSeamGap = 0.015f;                         // blouse seams (as every garment)
    float sareeStretchP95 = 0.20f;                        // continuous fabric (as every garment's stretch limit)
    float underBlouseFraction = 0.02f;                    // saree particles under the blouse
    float palluRetention = 0.15f;                         // pallu stays within 15 cm of the shoulder joint
    float tuckStretch = 0.30f;                            // fabric next to the tuck (p95)
};

struct SareeMotionResult {
    bool finite = true;
    size_t nonFinite = 0, sareeParticles = 0, fastParticlesWorst = 0;
    float blouseGap = 0, blouseGapT = 0, blouseP95 = 0;
    float sareeP95 = 0, sareeP95T = 0, sareeMax = 0;
    float tuckStretch = 0, tuckStretchT = 0, tuckStretchMax = 0;
    size_t penetrating = 0; float penetratingT = 0, depth = 0, depthT = 0, meanDepth = 0;
    size_t underBlouse = 0, underBlouseAtOpening = 0; float underBlouseT = 0;
    // Supplemental (reported, not gated): classification of the original metric's particles at its worst frame, and the
    // largest number of true crossings (body side of an interior blouse face / edge) over the clip.
    size_t ubCrossingAtWorst = 0, ubBoundaryAtWorst = 0, ubOutsideAtWorst = 0, ubBridgingAtWorst = 0, ubCrossingMax = 0; float ubCrossingMaxT = 0;
    size_t ubAmbiguousAtWorst = 0, ubBoundaryMax = 0, ubOutsideMax = 0; float ubBoundaryMaxT = 0, ubOutsideMaxT = 0;
    float ubCrossingDepth = 0, ubCrossingDepthT = 0;   // deepest genuine crossing (m) over the clip
    std::vector<std::pair<uint32_t, LayerClassification>> ubRecords;   // per particle, at the original metric's worst frame
    float palluDistance = 0, palluDistanceT = 0, palluInitial = 0;
    float pleatSpreadInitial = 0, pleatSpreadMax = 0;
    float maxSpeed = 0;
    float petticoatGap = 0, petticoatP95 = 0;   // reported (layered outfits)
    double stepMs = 0;
    int frames = 0;
    std::vector<Vec3> finalPositions;
    bool within(const SareeLimits& l) const {
        const float frac = sareeParticles ? static_cast<float>(penetrating) / static_cast<float>(sareeParticles) : 0.0f;
        const float under = sareeParticles ? static_cast<float>(underBlouse) / static_cast<float>(sareeParticles) : 0.0f;
        return finite && nonFinite == 0 && frac <= l.penetrationFraction && depth <= l.depth && blouseGap <= l.blouseSeamGap &&
               sareeP95 <= l.sareeStretchP95 && under <= l.underBlouseFraction && palluDistance <= l.palluRetention && tuckStretch <= l.tuckStretch;
    }
};

class SareeMetrics {
public:
    SareeMetrics(const OutfitBuild& ob, const XPBDClothSolver& s) : ob_(ob) {
        const uint32_t nb = static_cast<uint32_t>(ob.sareeBase()), nbl = static_cast<uint32_t>(ob.blouseVertices);
        std::vector<uint8_t> isTuck(s.positions.size(), 0);
        for (uint32_t t : ob.drape.tuck) isTuck[nb + t] = 1;
        for (size_t k = 0; k < s.distanceConstraints.size(); ++k) {
            const auto& c = s.distanceConstraints[k];
            const bool saree = c.p1 >= nb && c.p2 >= nb;
            if (saree) sareeC_.push_back(k);
            else if (c.p1 < nbl && c.p2 < nbl) blouseC_.push_back(k);
            else petticoatC_.push_back(k);
            if (saree && (isTuck[c.p1] != isTuck[c.p2])) tuckC_.push_back(k);
        }
        // Blouse boundary vertices (edges used by one triangle): under-blouse particles next to them came around an
        // opening (neckline, armhole, hem) rather than through the blouse surface (reported split).
        {
            std::map<uint64_t, int> ec;
            const auto& I = ob.garment.sewn.flatMesh.indices;
            for (size_t t = 0; t + 2 < I.size(); t += 3) {
                if (I[t] >= nbl) continue;
                for (int k = 0; k < 3; ++k) { uint32_t a = I[t + k], b = I[t + (k + 1) % 3]; if (a > b) std::swap(a, b); ec[(uint64_t(a) << 32) | b]++; }
            }
            blouseBoundary_.assign(nbl, 0);
            for (const auto& [key, n] : ec) if (n == 1) { blouseBoundary_[key >> 32] = 1; blouseBoundary_[key & 0xffffffffu] = 1; }
            // Sewn seam vertices are interior (their edge counts are per panel).
            for (const auto& sp : ob.garment.sewn.sewing) if (sp.a < nbl && sp.b < nbl) { blouseBoundary_[sp.a] = 0; blouseBoundary_[sp.b] = 0; }
            for (size_t t = 0; t + 2 < I.size(); t += 3) if (I[t] < nbl) blouseTris_.push_back({I[t], I[t + 1], I[t + 2]});
            classifier_.setup(blouseTris_);
            std::vector<uint32_t> seam;
            for (const auto& sp : ob.garment.sewn.sewing) if (sp.a < nbl && sp.b < nbl) { seam.push_back(sp.a); seam.push_back(sp.b); }
            classifier_.markInterior(seam);
        }
        // Pallu at the shoulder: the band columns nearest the shoulder u; pleat particles at mid-height.
        const SareeFabricPanel& p = ob.drape.panel;
        for (size_t ci = 0; ci < p.columns(); ++ci) {
            if (std::abs(p.us[ci] - ob.drape.shoulderU) < 0.06f) for (size_t r = 0; r < p.rows(); ++r) shoulder_.push_back(nb + p.index(ci, r));
            for (size_t r = 0; r < p.rows(); ++r)
                if (ob.drape.region[p.index(ci, r)] == static_cast<uint8_t>(SareeRegion::Pleats) && std::abs(p.vs[r] - 0.5f * p.width) < 0.03f)
                    pleat_.push_back(nb + p.index(ci, r));
        }
    }

    static float stretchP95(const XPBDClothSolver& s, const std::vector<size_t>& cs, float& mx) {
        std::vector<float> st;
        st.reserve(cs.size());
        mx = 0.0f;
        for (size_t k : cs) {
            const auto& c = s.distanceConstraints[k];
            const float e = std::max(0.0f, glm::length(s.positions[c.p1] - s.positions[c.p2]) / c.restLength - 1.0f);
            st.push_back(e);
            mx = std::max(mx, e);
        }
        if (st.empty()) return 0.0f;
        const size_t i = static_cast<size_t>(0.95 * (st.size() - 1));
        std::nth_element(st.begin(), st.begin() + i, st.end());
        return st[i];
    }

    // Lateral spread (pelvis frame x) of the pleat particles.
    float pleatSpread(const XPBDClothSolver& s, const std::array<Vec3, kSmplJointCount>& J) const {
        if (pleat_.empty()) return 0.0f;
        const Vec3 side = glm::normalize(J[kLeftHip] - J[kRightHip]);
        float lo = 1e9f, hi = -1e9f;
        for (uint32_t i : pleat_) { const float x = glm::dot(s.positions[i] - J[kPelvis], side); lo = std::min(lo, x); hi = std::max(hi, x); }
        return hi - lo;
    }
    float palluDistance(const XPBDClothSolver& s, const std::array<Vec3, kSmplJointCount>& J, int shoulderSide) const {
        if (shoulder_.empty()) return 0.0f;
        Vec3 c(0.0f);
        for (uint32_t i : shoulder_) c += s.positions[i];
        c /= static_cast<float>(shoulder_.size());
        return glm::length(c - J[shoulderSide > 0 ? kLeftShoulder : kRightShoulder]);
    }

    void measure(const GarmentSimulation& sim, const DeformableBodyCollider& collider, const std::array<Vec3, kSmplJointCount>& J, int shoulderSide,
                 float t, SareeMotionResult& r) {
        const XPBDClothSolver& s = sim.solver();
        const uint32_t nb = static_cast<uint32_t>(ob_.sareeBase()), nbl = static_cast<uint32_t>(ob_.blouseVertices);
        const uint32_t ne = static_cast<uint32_t>(ob_.accessoryBase());   // saree vertices [nb, ne)
        // blouse seams (sewing pairs within the blouse) and petticoat seams (reported)
        float gap = 0.0f, pgap = 0.0f;
        for (const auto& c : s.sewingConstraints) {
            const float g = glm::length(s.positions[c.p1] - s.positions[c.p2]);
            if (c.p1 < nbl) gap = std::max(gap, g); else pgap = std::max(pgap, g);
        }
        if (gap > r.blouseGap) { r.blouseGap = gap; r.blouseGapT = t; }
        r.petticoatGap = std::max(r.petticoatGap, pgap);
        if (!petticoatC_.empty()) { float pm = 0.0f; r.petticoatP95 = std::max(r.petticoatP95, stretchP95(s, petticoatC_, pm)); }
        float mx = 0.0f;
        r.blouseP95 = std::max(r.blouseP95, stretchP95(s, blouseC_, mx));
        const float p95 = stretchP95(s, sareeC_, mx);
        if (p95 > r.sareeP95) { r.sareeP95 = p95; r.sareeP95T = t; }
        r.sareeMax = std::max(r.sareeMax, mx);
        float tmx = 0.0f;
        const float tp95 = stretchP95(s, tuckC_, tmx);
        if (tp95 > r.tuckStretch) { r.tuckStretch = tp95; r.tuckStretchT = t; }
        r.tuckStretchMax = std::max(r.tuckStretchMax, tmx);
        // penetration, speed, finiteness; body distance per particle (for the under-blouse test)
        std::vector<float> dist(s.positions.size(), 1e9f);
        std::vector<Vec3> normal(s.positions.size(), Vec3(0.0f));
        size_t inside = 0, fast = 0;
        float depth = 0.0f; double sumDepth = 0.0;
        for (size_t i = 0; i < s.positions.size(); ++i) {
            const Vec3& p = s.positions[i];
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) { r.finite = false; ++r.nonFinite; continue; }
            const float sp = glm::length(s.velocities[i]);
            r.maxSpeed = std::max(r.maxSpeed, sp);
            if (i >= nb && i < ne && sp > 5.0f) ++fast;
            const BodyContact c = collider.closest(p);
            if (!c.found) continue;
            dist[i] = c.signedDistance;
            normal[i] = c.normal;
            if (i < nb || i >= ne || s.invMass[i] <= 0.0f || c.signedDistance >= 0.0f) continue;
            ++inside;
            depth = std::max(depth, -c.signedDistance);
            sumDepth -= c.signedDistance;
        }
        r.sareeParticles = ne - nb;
        r.fastParticlesWorst = std::max(r.fastParticlesWorst, fast);
        if (inside > r.penetrating) { r.penetrating = inside; r.penetratingT = t; }
        if (depth > r.depth) { r.depth = depth; r.depthT = t; }
        if (inside) r.meanDepth = std::max(r.meanDepth, static_cast<float>(sumDepth / inside));
        // saree under blouse: hash the blouse particles in 3 cm cells
        std::unordered_map<int64_t, std::vector<uint32_t>> grid;
        const float h = 0.03f;
        auto key = [&](const Vec3& p, int dx, int dy, int dz) {
            const int64_t x = static_cast<int64_t>(std::floor(p.x / h)) + dx, y = static_cast<int64_t>(std::floor(p.y / h)) + dy, z = static_cast<int64_t>(std::floor(p.z / h)) + dz;
            return (x * 73856093) ^ (y * 19349663) ^ (z * 83492791);
        };
        for (uint32_t i = 0; i < nbl; ++i) grid[key(s.positions[i], 0, 0, 0)].push_back(i);
        size_t under = 0, underAtOpening = 0, ubCrossing = 0, ubBoundary = 0, ubOutside = 0, ubBridging = 0, ubAmbiguous = 0;
        float ubDepth = 0.0f;
        std::vector<std::pair<uint32_t, LayerClassification>> frameRecords;
        for (uint32_t i = nb; i < ne; ++i) {
            const Vec3& p = s.positions[i];
            bool bad = false, opening = false;
            for (int dx = -1; dx <= 1 && !bad; ++dx) for (int dy = -1; dy <= 1 && !bad; ++dy) for (int dz = -1; dz <= 1 && !bad; ++dz) {
                const auto it = grid.find(key(p, dx, dy, dz));
                if (it == grid.end()) continue;
                for (uint32_t b : it->second)
                    if (glm::length(s.positions[b] - p) < h && glm::dot(p - s.positions[b], normal[b]) < -0.005f && dist[i] < dist[b]) {
                        bad = true;
                        opening = blouseBoundary_[b] != 0;
                        break;
                    }
            }
            if (bad) {
                ++under; if (opening) ++underAtOpening;
                // Supplemental classification (LayerPenetrationClassifier; UNDER_BLOUSE_CLASSIFICATION_ANALYSIS.md).
                const LayerClassification lc = classifier_.classify(p, s.positions, [&](const Vec3& q) {
                    const BodyContact bq = collider.closest(q);
                    return bq.found ? bq.normal : Vec3(0.0f);
                });
                switch (lc.relation) {
                    case LayerRelation::Crossing: ++ubCrossing; ubDepth = std::max(ubDepth, -lc.signedDistance); break;
                    case LayerRelation::Opening: ++ubBoundary; break;
                    case LayerRelation::Outside: ++ubOutside; break;
                    default: ++ubAmbiguous; break;
                }
                if (lc.triangle >= 0) { const BodyContact bq = collider.closest(lc.closest); if (bq.found && bq.signedDistance > 0.02f) ++ubBridging; }
                frameRecords.push_back({i, lc});
            }
        }
        if (under > r.underBlouse) {
            r.underBlouse = under; r.underBlouseT = t; r.underBlouseAtOpening = underAtOpening;
            r.ubCrossingAtWorst = ubCrossing; r.ubBoundaryAtWorst = ubBoundary; r.ubOutsideAtWorst = ubOutside; r.ubBridgingAtWorst = ubBridging;
            r.ubAmbiguousAtWorst = ubAmbiguous;
            r.ubRecords = frameRecords;
        }
        if (ubCrossing > r.ubCrossingMax) { r.ubCrossingMax = ubCrossing; r.ubCrossingMaxT = t; }
        if (ubBoundary > r.ubBoundaryMax) { r.ubBoundaryMax = ubBoundary; r.ubBoundaryMaxT = t; }
        if (ubOutside > r.ubOutsideMax) { r.ubOutsideMax = ubOutside; r.ubOutsideMaxT = t; }
        if (ubDepth > r.ubCrossingDepth) { r.ubCrossingDepth = ubDepth; r.ubCrossingDepthT = t; }
        const float pd = palluDistance(s, J, shoulderSide);
        if (pd > r.palluDistance) { r.palluDistance = pd; r.palluDistanceT = t; }
        r.pleatSpreadMax = std::max(r.pleatSpreadMax, pleatSpread(s, J));
    }

private:
    const OutfitBuild& ob_;
    std::vector<size_t> sareeC_, blouseC_, petticoatC_, tuckC_;
    std::vector<uint8_t> blouseBoundary_;
    std::vector<std::array<uint32_t, 3>> blouseTris_;
    LayerPenetrationClassifier classifier_;
    std::vector<uint32_t> shoulder_, pleat_;
};

// Fitted outfit -> motion run (crossfade from the A-pose), every frame measured.
inline SareeMotionResult runSaree(const CharacterAsset& body, const OutfitBuild& ob, const GarmentSimulation& fitted, const NamedClip& clip,
                                  int substeps, int shoulderSide) {
    SareeMotionResult r;
    DeformableBodyCollider collider;
    buildBodyCollider(collider, body, true);
    MotionController motion;
    motion.initialize(body.renderMesh, body.rig);
    motion.holdClipPose(MotionController::kAPoseClip);
    GarmentMesh skinned = body.renderMesh;
    motion.deformMesh(body.renderMesh, skinned);
    collider.update(skinned.vertices);
    collider.snapToCurrent();
    GarmentSimulation sim;
    sim.copyStateFrom(fitted, collider);
    sim.setSubsteps(substeps);
    SareeMetrics metrics(ob, sim.solver());
    r.palluInitial = metrics.palluDistance(sim.solver(), motion.evaluation().jointPositions, shoulderSide);
    r.pleatSpreadInitial = metrics.pleatSpread(sim.solver(), motion.evaluation().jointPositions);
    const int index = motion.addClip(clip);
    motion.setCrossfadeSeconds(0.5f);
    motion.setClipIndex(index);
    motion.setPlaying(true);
    const float dt = 1.0f / 60.0f;
    const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
    double ms = 0.0;
    for (int f = 0; f < frames; ++f) {
        motion.advance(dt);
        motion.deformMesh(body.renderMesh, skinned);
        collider.update(skinned.vertices);
        const ClothFrameMetrics m = sim.step(dt, false);
        ms += m.stepMilliseconds;
        metrics.measure(sim, collider, motion.evaluation().jointPositions, shoulderSide, (f + 1) * dt, r);
        r.frames = f + 1;
    }
    r.stepMs = ms / std::max(1, frames);
    r.finalPositions = sim.solver().positions;
    return r;
}

inline void printSaree(const char* tag, const std::string& clip, const SareeMotionResult& r, bool within, bool known) {
    std::string name = clip;
    for (char& c : name) if (c == ' ') c = '_';
    std::printf("SAREE %s clip=%s within=%d known=%d finite=%d nonfinite=%zu saree_p95=%.3f@%.2fs saree_max=%.2f tuck_p95=%.2f@%.2fs tuck_max=%.2f "
                "penetrating=%zu/%zu@%.2fs depth_mm=%.2f@%.2fs mean_depth_mm=%.2f under_blouse=%zu@%.2fs(at_opening %zu) ub_class=crossing:%zu,boundary:%zu,outside:%zu,ambiguous:%zu,blouse_off_body:%zu ub_crossing_max=%zu@%.2fs ub_crossing_depth_mm=%.1f@%.2fs ub_boundary_max=%zu@%.2fs ub_outside_max=%zu@%.2fs pallu_m=%.3f(init %.3f)@%.2fs "
                "pleat_spread_m=%.3f(init %.3f) blouse_gap_mm=%.2f@%.2fs blouse_p95=%.3f petticoat_gap_mm=%.2f petticoat_p95=%.3f fast=%zu speed_max=%.2f step_ms=%.1f\n",
                tag, name.c_str(), within, known, r.finite, r.nonFinite, r.sareeP95, r.sareeP95T, r.sareeMax, r.tuckStretch, r.tuckStretchT, r.tuckStretchMax,
                r.penetrating, r.sareeParticles, r.penetratingT, r.depth * 1000.0f, r.depthT, r.meanDepth * 1000.0f, r.underBlouse, r.underBlouseT, r.underBlouseAtOpening, r.ubCrossingAtWorst, r.ubBoundaryAtWorst, r.ubOutsideAtWorst,
                r.ubAmbiguousAtWorst, r.ubBridgingAtWorst, r.ubCrossingMax, r.ubCrossingMaxT, r.ubCrossingDepth * 1000.0f, r.ubCrossingDepthT,
                r.ubBoundaryMax, r.ubBoundaryMaxT, r.ubOutsideMax, r.ubOutsideMaxT,
                r.palluDistance, r.palluInitial, r.palluDistanceT, r.pleatSpreadMax, r.pleatSpreadInitial, r.blouseGap * 1000.0f, r.blouseGapT,
                r.blouseP95, r.petticoatGap * 1000.0f, r.petticoatP95, r.fastParticlesWorst, r.maxSpeed, r.stepMs);
    std::fflush(stdout);
}

} // namespace clo3d::test
