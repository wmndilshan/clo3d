#pragma once
// Outfit engineering analysis (phase 13; docs/engineering/PHASE_13_IMPLEMENTATION_REPORT.md). Reporting only.
//
// Read-only measurements of a fitted outfit (OutfitBuilder.h Result + the GarmentSimulation that fitted it):
//   * per garment: the full stretch distribution (quantiles of the positive edge strain, the same order statistic as
//     GarmentSimulation's p95), per-panel p95 / max, and the K most stretched edges with their location (panel,
//     particles, rest and current length, body clearance, nearest joint, whether an end is a sewing endpoint);
//   * per garment: body clearance distribution (signed distance of every particle to the body surface);
//   * the outfit report: per-garment and combined-system measurements kept apart, plus what is not measured,
//     warnings and verified failures. No acceptance gate is defined for outfits and none is applied here: registered
//     garment gates do not transfer to combinations, and there is no measured basis for a new one.
// Nothing here changes the simulation; the functions only read positions and topology.
#include "OutfitBuilder.h"
#include <cmath>
#include <limits>
#include <map>

namespace clo3d::outfit::analysis {

struct Distribution {
    size_t count = 0;
    float mean = 0.0f, p50 = 0.0f, p90 = 0.0f, p95 = 0.0f, p99 = 0.0f, p999 = 0.0f, max = 0.0f, min = 0.0f;
};

// Order statistic v[floor(q (n - 1))], as GarmentSimulation::strain() and outfit::measure() compute p95.
inline Distribution distribution(std::vector<float> v) {
    Distribution d;
    d.count = v.size();
    if (v.empty()) return d;
    std::sort(v.begin(), v.end());
    double sum = 0.0;
    for (float x : v) sum += x;
    auto q = [&](double p) { return v[static_cast<size_t>(p * static_cast<double>(v.size() - 1))]; };
    d.mean = static_cast<float>(sum / static_cast<double>(v.size()));
    d.min = v.front();
    d.p50 = q(0.50); d.p90 = q(0.90); d.p95 = q(0.95); d.p99 = q(0.99); d.p999 = q(0.999);
    d.max = v.back();
    return d;
}

inline nlohmann::json toJson(const Distribution& d, double scale = 1.0) {
    return {{"count", d.count}, {"mean", d.mean * scale}, {"min", d.min * scale}, {"p50", d.p50 * scale}, {"p90", d.p90 * scale},
            {"p95", d.p95 * scale}, {"p99", d.p99 * scale}, {"p999", d.p999 * scale}, {"max", d.max * scale}};
}

struct Hotspot {
    uint32_t a = 0, b = 0;            // particles in the combined garment
    uint32_t localA = 0, localB = 0;  // the same particles in the garment's own mesh
    int panel = -1;                   // the garment's own panel index (of particle a)
    std::string panelName;
    float strain = 0.0f, restMm = 0.0f, lengthMm = 0.0f;
    Vec3 midpoint{0.0f};
    float bodySignedDistanceMm = std::numeric_limits<float>::quiet_NaN();
    std::string nearestJoint;
    float nearestJointMm = 0.0f;
    bool sewingEndpoint = false;      // a or b is an endpoint of a sewing pair (a seam line)
    bool crossPanel = false;          // a and b lie in different panels (only seams join panels; edges normally do not)
};

struct PanelStretch {
    int panel = -1;
    std::string name;
    size_t edges = 0;
    float p95 = 0.0f, max = 0.0f;
};

struct GarmentStretch {
    std::string instanceId, name, kind;
    Distribution strain;               // positive edge strain (dimensionless)
    std::vector<PanelStretch> panels;
    std::vector<Hotspot> top;          // descending strain
    Distribution clearanceM;           // signed distance particle -> body surface (metres; < 0 inside)
};

namespace detail {
inline int owner(const Result& r, uint32_t v) {
    for (size_t k = 0; k < r.parts.size(); ++k)
        if (v >= r.parts[k].vertexBegin && v < r.parts[k].vertexEnd) return static_cast<int>(k);
    return -1;
}
}

// Per-garment stretch and clearance. `joints` (posed joint positions of the fitting pose) is optional; without it the
// nearest joint is not reported. `collider` is optional; without it clearance is not reported.
inline std::vector<GarmentStretch> stretchAnalysis(const Result& r, const GarmentSimulation& sim, const DeformableBodyCollider* collider,
                                                   const std::array<Vec3, kSmplJointCount>* joints, size_t topK = 5) {
    const auto& P = sim.solver().positions;
    const auto& C = sim.solver().distanceConstraints;
    const SewnGarment& g = sim.garment();
    std::vector<int> own(P.size(), -1);
    for (size_t k = 0; k < r.parts.size(); ++k)
        for (size_t v = r.parts[k].vertexBegin; v < r.parts[k].vertexEnd && v < P.size(); ++v) own[v] = static_cast<int>(k);
    std::vector<char> sewn(P.size(), 0);
    for (const SewingPair& sp : g.sewing) {
        if (sp.a < sewn.size()) sewn[sp.a] = 1;
        if (sp.b < sewn.size()) sewn[sp.b] = 1;
    }
    std::vector<GarmentStretch> out(r.parts.size());
    std::vector<std::vector<float>> all(r.parts.size());
    std::vector<std::map<int, std::vector<float>>> byPanel(r.parts.size());
    std::vector<std::vector<std::pair<float, size_t>>> ranked(r.parts.size());
    for (size_t ci = 0; ci < C.size(); ++ci) {
        const auto& c = C[ci];
        if (c.p1 >= P.size() || c.p2 >= P.size() || own[c.p1] < 0) continue;
        const size_t k = static_cast<size_t>(own[c.p1]);
        const float e = std::max(0.0f, (glm::length(P[c.p1] - P[c.p2]) - c.restLength) / std::max(c.restLength, 1e-9f));
        all[k].push_back(e);
        const int panel = c.p1 < g.vertexPanel.size() ? static_cast<int>(g.vertexPanel[c.p1]) - static_cast<int>(r.parts[k].panelBegin) : -1;
        byPanel[k][panel].push_back(e);
        ranked[k].push_back({e, ci});
    }
    for (size_t k = 0; k < r.parts.size(); ++k) {
        const InstancePart& part = r.parts[k];
        GarmentStretch& gs = out[k];
        gs.instanceId = part.instanceId; gs.name = part.name; gs.kind = part.kind;
        gs.strain = distribution(all[k]);
        for (auto& [panel, v] : byPanel[k]) {
            PanelStretch ps;
            ps.panel = panel;
            ps.name = panel >= 0 && static_cast<size_t>(panel) < part.panelNames.size() ? part.panelNames[static_cast<size_t>(panel)] : "";
            const Distribution d = distribution(v);
            ps.edges = d.count; ps.p95 = d.p95; ps.max = d.max;
            gs.panels.push_back(ps);
        }
        auto& rk = ranked[k];
        const size_t n = std::min(topK, rk.size());
        std::partial_sort(rk.begin(), rk.begin() + static_cast<std::ptrdiff_t>(n), rk.end(),
                          [](const auto& x, const auto& y) { return x.first > y.first || (x.first == y.first && x.second < y.second); });
        for (size_t t = 0; t < n; ++t) {
            const auto& c = C[rk[t].second];
            Hotspot h;
            h.a = c.p1; h.b = c.p2;
            h.localA = c.p1 - static_cast<uint32_t>(part.vertexBegin);
            h.localB = c.p2 - static_cast<uint32_t>(part.vertexBegin);
            h.strain = rk[t].first;
            h.restMm = 1000.0f * c.restLength;
            h.lengthMm = 1000.0f * glm::length(P[c.p1] - P[c.p2]);
            h.midpoint = 0.5f * (P[c.p1] + P[c.p2]);
            if (c.p1 < g.vertexPanel.size()) {
                h.panel = static_cast<int>(g.vertexPanel[c.p1]) - static_cast<int>(part.panelBegin);
                if (h.panel >= 0 && static_cast<size_t>(h.panel) < part.panelNames.size()) h.panelName = part.panelNames[static_cast<size_t>(h.panel)];
                h.crossPanel = c.p2 < g.vertexPanel.size() && g.vertexPanel[c.p1] != g.vertexPanel[c.p2];
            }
            h.sewingEndpoint = sewn[c.p1] || sewn[c.p2];
            if (collider) {
                const BodyContact bc = collider->closest(h.midpoint);
                if (bc.found) h.bodySignedDistanceMm = 1000.0f * bc.signedDistance;
            }
            if (joints) {
                float best = std::numeric_limits<float>::infinity();
                for (int j = 0; j < kSmplJointCount; ++j) {
                    const float dj = glm::length((*joints)[j] - h.midpoint);
                    if (dj < best) { best = dj; h.nearestJoint = kSmplJointNames[j]; }
                }
                h.nearestJointMm = 1000.0f * best;
            }
            gs.top.push_back(h);
        }
        if (collider) {
            std::vector<float> cl;
            cl.reserve(part.vertexEnd - part.vertexBegin);
            for (size_t v = part.vertexBegin; v < part.vertexEnd && v < P.size(); ++v) {
                const BodyContact bc = collider->closest(P[v]);
                if (bc.found) cl.push_back(bc.signedDistance);
            }
            gs.clearanceM = distribution(cl);
        }
    }
    return out;
}

inline nlohmann::json hotspotToJson(const Hotspot& h) {
    nlohmann::json j = {{"strain", h.strain}, {"panel", h.panel}, {"panel_name", h.panelName}, {"particles", {h.localA, h.localB}},
                        {"rest_mm", h.restMm}, {"length_mm", h.lengthMm}, {"position_m", {h.midpoint.x, h.midpoint.y, h.midpoint.z}},
                        {"sewing_endpoint", h.sewingEndpoint}, {"cross_panel", h.crossPanel}};
    j["body_signed_distance_mm"] = std::isfinite(h.bodySignedDistanceMm) ? nlohmann::json(h.bodySignedDistanceMm) : nlohmann::json();
    if (!h.nearestJoint.empty()) { j["nearest_joint"] = h.nearestJoint; j["nearest_joint_mm"] = h.nearestJointMm; }
    return j;
}

inline nlohmann::json stretchToJson(const GarmentStretch& gs) {
    nlohmann::json panels = nlohmann::json::array();
    for (const auto& p : gs.panels) panels.push_back({{"panel", p.panel}, {"name", p.name}, {"edges", p.edges}, {"p95", p.p95}, {"max", p.max}});
    nlohmann::json top = nlohmann::json::array();
    for (const auto& h : gs.top) top.push_back(hotspotToJson(h));
    nlohmann::json j = {{"strain", toJson(gs.strain)}, {"panels", panels}, {"most_stretched_edges", top}};
    if (gs.clearanceM.count) j["body_clearance_mm"] = toJson(gs.clearanceM, 1000.0);
    return j;
}

// The outfit engineering report: what each garment measures, what the combined system measures, what is not measured,
// warnings, verified failures and observations, kept in separate sections. Pooled stretch or seam gap over all
// garments is deliberately not reported (it would mix unrelated garments; GarmentSimulation's FitReport pools them).
// `fit` is the final fit's report; `stretch` from stretchAnalysis on the same state.
inline nlohmann::json outfitReport(const doc::GarmentDocument& d, const Result& r, const GarmentSimulation& sim, const FitReport& fit,
                                   const std::vector<InstanceMetrics>& metrics, const std::vector<GarmentStretch>& stretch) {
    nlohmann::json garments = nlohmann::json::array();
    nlohmann::json observations = nlohmann::json::array();
    nlohmann::json failures = nlohmann::json::array();
    nlohmann::json warnings = r.warnings;
    const float seamRule = r.garment.fit.convergedSeamGap;   // the fit procedure's own seam-closed criterion (FitSettings), not an acceptance gate
    for (size_t k = 0; k < r.parts.size(); ++k) {
        const InstancePart& part = r.parts[k];
        const doc::GarmentInstance* inst = doc::findInstance(d, part.instanceId);
        nlohmann::json g = {{"instanceId", part.instanceId}, {"name", part.name}, {"garmentKind", part.kind}, {"layer", part.layer},
                            {"collision_layer", part.collisionLayer}, {"visible", true}, {"fabricId", part.fabricId},
                            {"constructionFingerprint", doc::hex64(part.constructionFingerprint)}, {"preferredFitPose", part.preferredPose},
                            {"fitPose", r.pose.name}, {"poseTransfer", poseTransferToJson(part.poseTransfer)}, {"settings", part.settings}};
        if (inst) {
            g["placement"] = {{"dx", inst->placement.dx}, {"dy", inst->placement.dy}, {"dz", inst->placement.dz}, {"yawDeg", inst->placement.yawDeg}};
            const doc::GarmentDocument comp = doc::componentDocument(d, *inst);
            g["physical_preset"] = comp.material.presetId;
            g["physical_provenance"] = doc::provenanceToString(comp.material.provenanceStatus);
        }
        if (part.settledBeforeFinalFit)
            g["inner_stage_fit"] = {{"finite", part.stageFit.finite}, {"converged", part.stageFit.converged}, {"steps", part.stageFit.steps},
                                    {"seam_gap_max_mm", 1000.0 * part.stageFit.maxSeamGap}, {"stretch_p95", part.stageFit.strain.p95},
                                    {"body_penetrating", part.stageFit.penetration.penetrating}, {"milliseconds", part.stageFit.milliseconds},
                                    {"note", "this garment fitted alone (with the garments inside it, settled) before the next layer was added"}};
        nlohmann::json meas;
        if (k < metrics.size()) {
            const InstanceMetrics& m = metrics[k];
            meas = {{"particles", m.particles}, {"triangles", m.triangles}, {"seam_gap_max_mm", 1000.0 * m.maxSeamGap},
                    {"body_penetrating_particles", m.bodyPenetrating}, {"body_max_depth_mm", 1000.0 * m.bodyMaxDepth},
                    {"particles_behind_inner_layer", k > 0 ? nlohmann::json(m.behindInnerLayer) : nlohmann::json()},
                    {"outward_triangle_fraction", m.outwardTriangleFraction}};
            if (!(m.maxSeamGap < seamRule))
                failures.push_back("garment " + part.instanceId + ": seams not closed (max gap " + std::to_string(1000.0 * m.maxSeamGap) +
                                   " mm, the fit's own seam-closed criterion is " + std::to_string(1000.0 * seamRule) + " mm)");
            if (m.bodyPenetrating) warnings.push_back("garment " + part.instanceId + ": " + std::to_string(m.bodyPenetrating) + " particle(s) inside the body");
            if (k > 0 && m.behindInnerLayer)
                warnings.push_back("garment " + part.instanceId + ": " + std::to_string(m.behindInnerLayer) +
                                   " particle(s) on the body side of an inner garment's surface (layer order locally inverted)");
        }
        if (k < stretch.size()) {
            meas["stretch"] = stretchToJson(stretch[k]);
            const GarmentStretch& s = stretch[k];
            if (!s.top.empty()) {
                const Hotspot& h = s.top.front();
                char buf[400];
                std::snprintf(buf, sizeof buf,
                              "garment %s: largest edge strain %.3f (p95 %.3f, p99.9 %.3f) on panel '%s' near %s (%.0f mm), %.1f mm from the body%s; "
                              "rest %.1f mm -> %.1f mm",
                              part.instanceId.c_str(), h.strain, s.strain.p95, s.strain.p999, h.panelName.c_str(), h.nearestJoint.empty() ? "?" : h.nearestJoint.c_str(),
                              h.nearestJointMm, h.bodySignedDistanceMm, h.sewingEndpoint ? ", at a sewing endpoint" : "", h.restMm, h.lengthMm);
                observations.push_back(buf);
            }
        }
        g["measurements"] = meas;
        garments.push_back(g);
    }
    nlohmann::json hidden = nlohmann::json::array();
    for (const auto& i : d.instances) if (!i.visible) hidden.push_back({{"instanceId", i.instanceId}, {"name", i.garment.name}, {"note", "hidden: not built or simulated"}});
    nlohmann::json layers = nlohmann::json::array();
    for (const auto& lp : r.garment.sim.collision.layerPairs) {
        std::string inner, outer;
        for (const auto& part : r.parts) {
            if (part.collisionLayer == lp.inner) inner = part.instanceId;
            if (part.collisionLayer == lp.outer) outer = part.instanceId;
        }
        layers.push_back({{"inner", inner}, {"outer", outer}, {"contact_thickness_mm", 1000.0 * lp.thickness}});
    }
    if (!fit.finite) failures.push_back("final fit produced a non-finite state");
    if (fit.finite && !fit.converged)
        observations.push_back("final fit ran its full " + std::to_string(fit.steps) + " steps without meeting the speed / seam convergence criterion (state is finite)");
    const nlohmann::json combined = {
        {"finite", fit.finite}, {"converged", fit.converged}, {"steps", fit.steps}, {"max_speed_m_s", fit.maxSpeed}, {"milliseconds", fit.milliseconds},
        {"particles", sim.solver().positions.size()}, {"triangles", r.garment.sewn.flatMesh.indices.size() / 3}, {"seams", r.garment.sewn.seamsBuilt},
        {"materials", r.garment.sim.materials.size()}, {"layer_pairs", layers},
        {"solver", {{"substeps", r.garment.sim.substeps}, {"iterations", r.garment.sim.iterations}, {"collision_offset_m", r.garment.sim.thickness},
                    {"per_particle_friction", !r.garment.sim.particleFriction.empty()}, {"per_particle_seam_passes", !r.garment.sim.particleSeamPasses.empty()},
                    {"body_friction_substep_reference", r.garment.sim.bodyFrictionSubstepReference}}},
        {"note", "stretch, seam gap and penetration are reported per garment; a pooled value would mix unrelated garments"}};
    return {
        {"report_version", 1},
        {"acceptance", {{"gate", nullptr},
                        {"reason", "no outfit acceptance gate is defined: registered garment gates were established for each garment alone and do not transfer "
                                   "to combinations, and no measured basis exists for a combined threshold"}}},
        {"outfit_pose", poseToJson(r.pose)},
        {"garments", garments},
        {"hidden_garments", hidden},
        {"combined_system", combined},
        {"not_measured", nlohmann::json::array({
             "layer-to-layer clearance distribution (only particles on the body side of an inner garment within 2 cm are counted)",
             "inter-garment friction (off: ClothLayerPair::friction is 0, the layer pairs only push garments 6 mm apart)",
             "garment pressure on the body and comfort",
             "physical validity: fabric presets are ESTIMATED and the avatar is not validated against measured human scans"})},
        {"warnings", warnings},
        {"verified_failures", failures},
        {"observations", observations},
        {"notes", r.notes},
        {"provenance", {{"fabrics", "ESTIMATED presets (FabricPresets.h); not laboratory calibrated"},
                        {"avatar", "SMPL neutral body; not validated against measured human scans"},
                        {"simulation", "production CPU XPBD solver (GarmentSimulation); 8 mm body collision offset"}}}};
}

}   // namespace clo3d::outfit::analysis
