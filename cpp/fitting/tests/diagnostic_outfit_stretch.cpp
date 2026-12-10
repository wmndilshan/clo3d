// Phase 13 local-stretch investigation (docs/engineering/PHASE_13_IMPLEMENTATION_REPORT.md section "tee maximum stretch").
// Diagnostic only, read-only: no construction, material, solver, offset or gate change.
//
// Reproduces the phase 12 outfit (editable-pattern A-line skirt, layer 0; registered grown-on tee, layer 1; SMPL;
// bind pose) and locates the tee's largest edge strain (phase 12: stretch_max 0.8715, p95 0.0700):
//   A. combined outfit, every final-fit step tracked: the tee's largest strain, its edge, and the step it appears;
//   B. the same tee fitted alone (its own document, its own settings): same tracking, same edge compared;
//   C. the combined outfit run again: bitwise determinism of the final state and of the maximum;
//   D. the arranged (pre-fit) state: strain of the hotspot edges before any simulation;
//   E. distribution: quantiles, per-panel p95 / max, the 10 most stretched edges with location and body clearance;
//      factor isolation on the tee alone (FACTOR lines: outfit integration settings, per-triangle material table);
//   G. tucked-in case: tee inside jeans (TUCKED lines).
#include "fitting/BodyColliderSetup.h"
#include "fitting/OutfitAnalysis.h"
#include "fitting/PatternCommands.h"
#include "fitting/tests/MotionClothHarness.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <functional>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::doc;
using json = nlohmann::json;

namespace {

struct Step { int step; float maxStrain; uint32_t localA, localB; };

// Largest positive strain of the edges whose first particle is in [vb, ve).
Step maxEdge(const GarmentSimulation& sim, size_t vb, size_t ve, int step) {
    const auto& P = sim.solver().positions;
    Step s{step, 0.0f, 0, 0};
    for (const auto& c : sim.solver().distanceConstraints) {
        if (c.p1 < vb || c.p1 >= ve) continue;
        const float e = (glm::length(P[c.p1] - P[c.p2]) - c.restLength) / std::max(c.restLength, 1e-9f);
        if (e > s.maxStrain) { s.maxStrain = e; s.localA = c.p1 - static_cast<uint32_t>(vb); s.localB = c.p2 - static_cast<uint32_t>(vb); }
    }
    return s;
}

float edgeStrain(const GarmentSimulation& sim, size_t vb, uint32_t la, uint32_t lb) {
    const auto& P = sim.solver().positions;
    for (const auto& c : sim.solver().distanceConstraints)
        if ((c.p1 == vb + la && c.p2 == vb + lb) || (c.p1 == vb + lb && c.p2 == vb + la))
            return (glm::length(P[c.p1] - P[c.p2]) - c.restLength) / std::max(c.restLength, 1e-9f);
    return std::numeric_limits<float>::quiet_NaN();
}

std::vector<Step> trackedFit(GarmentSimulation& sim, const FitSettings& fs, size_t vb, size_t ve, FitReport& report) {
    std::vector<Step> track;
    sim.beginFit(fs);
    track.push_back(maxEdge(sim, vb, ve, 0));
    while (sim.advanceFit(1)) track.push_back(maxEdge(sim, vb, ve, static_cast<int>(track.size())));
    report = sim.finishFit();
    track.push_back(maxEdge(sim, vb, ve, report.steps));
    return track;
}

void printTrack(const char* tag, const std::vector<Step>& t, const FitSettings& fs) {
    // First step at which the final maximum edge became the maximum and stayed so, and the stage of the fit.
    const Step& last = t.back();
    int since = last.step;
    for (size_t i = t.size(); i-- > 0;) {
        if (t[i].localA != last.localA || t[i].localB != last.localB) break;
        since = t[i].step;
    }
    float peak = 0.0f; int peakStep = 0;
    for (const auto& s : t) if (s.maxStrain > peak) { peak = s.maxStrain; peakStep = s.step; }
    auto stage = [&](int s) { return s <= fs.seamClosingSteps ? "seam_closing" : s <= fs.seamClosingSteps + fs.gravityRampSteps ? "gravity_ramp" : "settling"; };
    std::printf("TRACK %s final_max=%.4f edge=(%u,%u) max_edge_since_step=%d (%s) peak=%.4f at_step=%d (%s) steps=%d\n", tag, last.maxStrain, last.localA,
                last.localB, since, stage(since), peak, peakStep, stage(peakStep), last.step);
    for (int s : {0, 1, 30, 60, 120, 150, 180, 240, 300, 360, 419}) {
        for (const auto& x : t) if (x.step == s) { std::printf("  %s step %3d max=%.4f edge=(%u,%u)\n", tag, s, x.maxStrain, x.localA, x.localB); break; }
    }
}

void printStretch(const char* tag, const outfit::analysis::GarmentStretch& g) {
    const auto& d = g.strain;
    std::printf("DIST %s %s edges=%zu mean=%.4f p50=%.4f p90=%.4f p95=%.4f p99=%.4f p99.9=%.4f max=%.4f\n", tag, g.instanceId.c_str(), d.count, d.mean, d.p50,
                d.p90, d.p95, d.p99, d.p999, d.max);
    if (g.clearanceM.count)
        std::printf("CLEAR %s %s min_mm=%.2f p50_mm=%.2f p95_mm=%.2f\n", tag, g.instanceId.c_str(), 1000 * g.clearanceM.min, 1000 * g.clearanceM.p50,
                    1000 * g.clearanceM.p95);
    for (const auto& p : g.panels)
        std::printf("  PANEL %s %s %d '%s' edges=%zu p95=%.4f max=%.4f\n", tag, g.instanceId.c_str(), p.panel, p.name.c_str(), p.edges, p.p95, p.max);
    for (const auto& h : g.top)
        std::printf("  HOT %s %s strain=%.4f panel=%d '%s' edge=(%u,%u) rest_mm=%.2f len_mm=%.2f pos=(%.3f,%.3f,%.3f) body_mm=%.2f joint=%s@%.0fmm sewn=%d cross_panel=%d\n",
                    tag, g.instanceId.c_str(), h.strain, h.panel, h.panelName.c_str(), h.localA, h.localB, h.restMm, h.lengthMm, h.midpoint.x, h.midpoint.y,
                    h.midpoint.z, h.bodySignedDistanceMm, h.nearestJoint.c_str(), h.nearestJointMm, h.sewingEndpoint, h.crossPanel);
}

}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const auto J = aPose.evaluation().jointPositions;
    MotionController bindPose;
    bindPose.initialize(body.renderMesh, body.rig);
    bindPose.resetToRestPose();
    const auto bindJ = bindPose.evaluation().jointPositions;
    const BodyLandmarks& L = body.landmarks;
    DesignContext ctx{&L, &J};

    GarmentDocument o;
    CLO3D_CHECK(createOutfitDocument("Weekend outfit", json::array({{{"style", "pattern"}, {"template", "aline_skirt"}, {"name", "Drafted skirt"}},
                                                                    {{"style", "fitted_tee"}, {"name", "Tee"}}}),
                                     o, &ctx, "diag", "diag").ok);

    // A. combined outfit, tracked.
    std::vector<Vec3> finalA;
    float maxA = 0.0f;
    {
        const outfit::Plan p = outfit::plan(o, L, J);
        CLO3D_CHECK(p.ok && p.parts.size() == 2);
        DeformableBodyCollider col;
        CLO3D_CHECK(buildBodyCollider(col, body, true));
        test::poseCollider(body, col, p.fitPoseClip);
        const outfit::Result r = outfit::assemble(p, col);
        CLO3D_CHECK(r.ok);
        const outfit::InstancePart& tee = r.parts[1];
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(r.garment.sewn, col, r.garment.sim));
        // D. arranged state (before the final fit: the tee as arranged, the skirt settled).
        const Step arranged = maxEdge(sim, tee.vertexBegin, tee.vertexEnd, -1);
        std::printf("ARRANGED combined tee max=%.4f edge=(%u,%u)\n", arranged.maxStrain, arranged.localA, arranged.localB);
        FitReport f;
        const auto track = trackedFit(sim, r.garment.fit, tee.vertexBegin, tee.vertexEnd, f);
        std::printf("FIT combined finite=%d steps=%d converged=%d seam_gap_mm=%.3f p95_all=%.4f penetrating=%zu\n", f.finite, f.steps, f.converged,
                    1000 * f.maxSeamGap, f.strain.p95, f.penetration.penetrating);
        printTrack("combined", track, r.garment.fit);
        const auto st = outfit::analysis::stretchAnalysis(r, sim, &col, &bindJ, 10);
        for (const auto& g : st) printStretch("combined", g);
        const auto m = outfit::measure(r, sim, col);
        for (const auto& mi : m) std::printf("MEASURE combined %s p95=%.4f max=%.4f\n", mi.instanceId.c_str(), mi.stretchP95, mi.stretchMax);
        finalA = sim.solver().positions;
        maxA = st[1].strain.max;
        // Hotspot edge strain in the arranged geometry (D) and its body clearance there.
        const auto& h = st[1].top.front();
        GarmentSimulation arrangedSim;
        CLO3D_CHECK(arrangedSim.setupSewn(r.garment.sewn, col, r.garment.sim));
        std::printf("HOTSPOT_ARRANGED combined edge=(%u,%u) strain_before_fit=%.4f\n", h.localA, h.localB,
                    edgeStrain(arrangedSim, tee.vertexBegin, h.localA, h.localB));
        // Skirt proximity of the hotspot (is the inner garment under it?).
        const auto& P = sim.solver().positions;
        float nearSkirt = std::numeric_limits<float>::infinity();
        for (size_t v = r.parts[0].vertexBegin; v < r.parts[0].vertexEnd; ++v) nearSkirt = std::min(nearSkirt, glm::length(P[v] - h.midpoint));
        std::printf("HOTSPOT_CONTEXT combined nearest_skirt_particle_mm=%.1f\n", 1000 * nearSkirt);
    }

    // B. the tee alone (its own document, built and fitted exactly as a single garment).
    {
        GarmentDocument teeDoc = componentDocument(o, *findInstance(o, "g2"));
        AvatarGarment tee;
        CLO3D_CHECK(buildGarment(teeDoc, L, J, tee).valid);
        DeformableBodyCollider col;
        CLO3D_CHECK(buildBodyCollider(col, body, true));
        test::poseCollider(body, col, tee.fitPoseClip);
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(tee.sewn, col, tee.sim));
        const Step arranged = maxEdge(sim, 0, tee.sewn.flatMesh.vertices.size(), -1);
        std::printf("ARRANGED alone tee max=%.4f edge=(%u,%u)\n", arranged.maxStrain, arranged.localA, arranged.localB);
        FitReport f;
        const auto track = trackedFit(sim, tee.fit, 0, tee.sewn.flatMesh.vertices.size(), f);
        std::printf("FIT alone finite=%d steps=%d converged=%d seam_gap_mm=%.3f p95=%.4f max=%.4f penetrating=%zu\n", f.finite, f.steps, f.converged,
                    1000 * f.maxSeamGap, f.strain.p95, f.strain.max, f.penetration.penetrating);
        printTrack("alone", track, tee.fit);
        outfit::Result single;
        outfit::InstancePart part;
        part.instanceId = "g2"; part.name = "Tee"; part.kind = "fitted_tee";
        part.vertexEnd = tee.sewn.flatMesh.vertices.size();
        part.triangleEnd = tee.sewn.flatMesh.indices.size() / 3;
        for (const auto& pn : tee.pattern.panels) part.panelNames.push_back(pn.name);
        single.parts.push_back(part);
        const auto st = outfit::analysis::stretchAnalysis(single, sim, &col, &bindJ, 10);
        printStretch("alone", st[0]);
    }

    // C. determinism: the combined outfit again from a fresh plan.
    {
        const outfit::Plan p = outfit::plan(o, L, J);
        DeformableBodyCollider col;
        CLO3D_CHECK(buildBodyCollider(col, body, true));
        test::poseCollider(body, col, p.fitPoseClip);
        const outfit::Result r = outfit::assemble(p, col);
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(r.garment.sewn, col, r.garment.sim));
        const FitReport f = sim.fit(r.garment.fit);
        CLO3D_CHECK(f.finite);
        const bool identical = sim.solver().positions == finalA;
        const auto st = outfit::analysis::stretchAnalysis(r, sim, &col, nullptr, 1);
        std::printf("DETERMINISM combined_rerun positions_bitwise_identical=%d tee_max=%.6f first=%.6f\n", identical, st[1].strain.max, maxA);
    }
    // E. factor isolation on the tee alone (phase 13): which combined-stage setting changes the tee's maximum?
    //   E1 integration: the combined stage's substeps / iterations (the outfit document's) instead of the tee's own;
    //   E2 material path: the tee's own material as a one-entry per-triangle material table (ClothSimSettings::materials)
    //      instead of the scalar fields (the combined stage always uses the table).
    {
        GarmentDocument teeDoc = componentDocument(o, *findInstance(o, "g2"));
        auto fitAlone = [&](const char* tag, const std::function<void(AvatarGarment&)>& mutate) {
            AvatarGarment tee;
            CLO3D_CHECK(buildGarment(teeDoc, L, J, tee).valid);
            mutate(tee);
            DeformableBodyCollider col;
            CLO3D_CHECK(buildBodyCollider(col, body, true));
            test::poseCollider(body, col, tee.fitPoseClip);
            GarmentSimulation sim;
            CLO3D_CHECK(sim.setupSewn(tee.sewn, col, tee.sim));
            const FitReport f = sim.fit(tee.fit);
            const Step m = maxEdge(sim, 0, tee.sewn.flatMesh.vertices.size(), -1);
            std::printf("FACTOR %s substeps=%d iterations=%d materials=%zu finite=%d steps=%d p95=%.4f max=%.4f edge=(%u,%u)\n", tag, tee.sim.substeps,
                        tee.sim.iterations, tee.sim.materials.size(), f.finite, f.steps, f.strain.p95, m.maxStrain, m.localA, m.localB);
            return sim.solver().positions;
        };
        const auto own = fitAlone("E0_own_settings", [](AvatarGarment&) {});
        fitAlone("E1_outfit_integration", [&](AvatarGarment& g) { g.sim.substeps = o.simulation.substeps; g.sim.iterations = o.simulation.iterations; });
        const auto table = fitAlone("E2_material_table", [](AvatarGarment& g) {
            g.sim.materials = {outfit::detail::materialOf(g.sim)};
            g.sewn.triangleMaterial.assign(g.sewn.flatMesh.indices.size() / 3, 0);
        });
        std::printf("FACTOR E2_vs_E0 positions_bitwise_identical=%d\n", table == own);
    }

    // G. tucked-in case (phase 13): tee INSIDE (layer 0) jeans (layer 1). The jeans' waistband is bound to the body in
    //    the combined fit while the tee is between them; reported, not judged.
    {
        GarmentDocument t;
        CLO3D_CHECK(createOutfitDocument("Tucked", json::array({{{"style", "fitted_tee"}}, {{"style", "jeans"}}}), t, &ctx, "diag", "diag").ok);
        const outfit::Plan p = outfit::plan(t, L, J, &body);
        std::printf("TUCKED plan ok=%d code=%s pose=%s\n", p.ok, p.errorCode.c_str(), p.fitPose.c_str());
        if (p.ok) {
            DeformableBodyCollider col;
            CLO3D_CHECK(buildBodyCollider(col, body, true));
            outfit::poseColliderForOutfit(body, col, p.pose);
            const outfit::Result r = outfit::assemble(p, col);
            CLO3D_CHECK(r.ok);
            GarmentSimulation sim;
            CLO3D_CHECK(sim.setupSewn(r.garment.sewn, col, r.garment.sim));
            const FitReport f = sim.fit(r.garment.fit);
            std::printf("TUCKED fit finite=%d converged=%d steps=%d seam_gap_mm=%.3f\n", f.finite, f.converged, f.steps, 1000 * f.maxSeamGap);
            for (const auto& mi : outfit::measure(r, sim, col))
                std::printf("TUCKED %s %s p95=%.4f max=%.4f seam_gap_mm=%.3f body_penetrating=%zu behind_inner=%zu outward=%.3f\n", mi.instanceId.c_str(),
                            mi.kind.c_str(), mi.stretchP95, mi.stretchMax, 1000 * mi.maxSeamGap, mi.bodyPenetrating, mi.behindInnerLayer, mi.outwardTriangleFraction);
            for (const auto& b : r.garment.fit.bandEdges) std::printf("TUCKED band %s\n", b.c_str());
        }
    }
    std::printf("diagnostic_outfit_stretch: done\n");
    return 0;
}
