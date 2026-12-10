// Collision offset and surface clearance study (diagnostic, NOT a CTest test; 2026-11-23,
// docs/engineering/COLLISION_OFFSET_AND_SURFACE_CLEARANCE_VALIDATION.md).
//
// Plays a registered motion-test garment through the ZD_ECN clips with a frame loop that is a copy of test::run()
// (MotionClothHarness.h): with no experiment key the gated numbers equal the registered test's (checked against
// test_<garment>_motion_cloth). On top of the gated metrics, read-only (fitting/SurfaceClearance.h):
//   - every frame (clearance=1): point samples (vertices, edge midpoints, centroids, interior points) with the
//     closest-point sign and the winding number; exact cloth-edge / body-triangle and body-edge / cloth-triangle
//     intersection against the runtime (overlap-culled) surface; "hidden" = intersecting while every cloth vertex
//     involved has signed distance >= 0 (invisible to the particle metric);
//   - every substep (ccd=1): swept vertex / face, face / vertex and edge / edge tests between consecutive substep
//     states (body exactly linear within a frame; cloth path taken as straight).
// The substep observer wraps XPBDClothSolver::substepHook and only reads: verified by bit-identical gated metrics with and
// without it.
//
// usage: diagnostic_collision_clearance out=<dir> [key=value ...]
//   exp=<name>          label written to every row
//   garment=<name>      boxer_briefs (default) | shorts | boxer_shorts | briefs | blouse  (as test_new_garment_motion_cloth)
//   clips=A,B,...       clip display names (default: all 11)
//   fitOffset=m         ClothSimSettings::thickness during the FIT (default: the garment's, 0.008). The waistband of a
//                       garment bound "at the cloth offset" (bandMaxOffset == thickness) follows it.
//   motionOffset=m      ClothSimSettings::thickness during the MOTION run (default: the garment's, 0.008)
//   allowance=m         CONSTRUCTION-COUPLED CONTROL (boxer_briefs, briefs only): pattern collisionOffset (girth allowance
//                       2 pi x this; default 0.008). Changes the pattern and the fingerprint. Never a proposal.
//   spacing=m           mesh spacing of the sewn garment (boxer_briefs only; default 0.025 = production)
//   substeps=n          motion substeps (default 8, registered Accurate)
//   iterations=n        constraint iterations per substep in the motion run (default: the garment's, 6)
//   clearance=0|1       per-frame discrete clearance scan (default 1)
//   ccd=0|1             per-substep swept tests (default 0)
//   winding=0|1         winding-number cross-check of near-surface samples (default 1)
//   frames=0|1          frames.csv rows (default 1)
// Phase 9 (2026-11-23, BODY_CLOTH_CONTACT_AND_EXTERIOR_HULL_VALIDATION.md). All MOTION-ONLY experiment switches: the fit is
// the registered one, the switches are set on the fitted settings before each clip's copy. None is a production setting.
//   garment=school_uniform   the registered uniform (tie, Exterior collision; A-pose fit) as test_school_uniform_motion_cloth
//   exterior=0|1        ClothSimSettings::bodyExteriorHull in the motion (default: the garment's; uniform 1, others 0)
//   tri=a+b+...         BodyClothTriangleContact groups, all cloth particles against the body segments of each preset:
//                         groin  = pelvis + both thighs (SMPL segments pelvis, L/R hip)
//                         limbs  = both elbows (forearms), wrists and hands
//                         shoulders = both collars and upper arms
//                         uniform_hands = the school uniform's own hand group (forearms/hands vs trunk cloth) switched on
//   triThickness=m, triPasses=n, triMaxStep=m, triClearance=m   BodyTriangleContactGroup fields (defaults 0.003, 4, 0, 0)
//   measure=runtime|exterior   surface the clearance scan and the swept tests measure against: runtime = the collider the
//                       cloth uses (phase 8; default); exterior = a separate winding-number exterior-hull collider of the same
//                       pose (one common reference for runs whose runtime surfaces differ). The GATED particle metric always
//                       uses the runtime collider, as test::run().
//
// Outputs (appended; header written when new): <out>/fit.csv, summary.csv, frames.csv, regions.csv, records.csv.
#include "MotionClothHarness.h"
#include "fitting/BlouseGarments.h"
#include "fitting/BoxerBriefsGarments.h"
#include "fitting/BriefsGarments.h"
#include "fitting/SchoolUniformGarments.h"
#include "fitting/TrouserGarments.h"
#include "fitting/SurfaceClearance.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;
using namespace clo3d::clearance;

namespace {

std::ofstream openCsv(const std::string& path, const char* header) {
    const bool fresh = !std::filesystem::exists(path);
    std::ofstream f(path, std::ios::app);
    if (fresh) f << header << "\n";
    return f;
}

uint64_t fingerprint(const SewnGarment& s) {   // = test_boxer_briefs_garment.cpp fingerprint()
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) { const auto* c = static_cast<const unsigned char*>(p); for (size_t i = 0; i < n; ++i) { h ^= c[i]; h *= 1099511628211ull; } };
    for (const auto* m : {&s.flatMesh, &s.placedMesh}) { mix(m->vertices.data(), m->vertices.size() * sizeof(Vec3)); mix(m->indices.data(), m->indices.size() * sizeof(uint32_t)); }
    mix(s.placedMesh.normals.data(), s.placedMesh.normals.size() * sizeof(Vec3));
    for (const auto& sp : s.sewing) { mix(&sp.a, sizeof(sp.a)); mix(&sp.b, sizeof(sp.b)); mix(&sp.seam, sizeof(sp.seam)); }
    return h;
}

float quantile(std::vector<float> v, double q) {
    if (v.empty()) return 0.0f;
    const size_t k = static_cast<size_t>(q * (v.size() - 1));
    std::nth_element(v.begin(), v.begin() + k, v.end());
    return v[k];
}

struct ClipAgg {
    // Discrete (worst frame values and times).
    size_t worstInside[kSampleKinds] = {}, worstWindingInside[kSampleKinds] = {}, worstSignOnly[kSampleKinds] = {}, worstWindingOnly[kSampleKinds] = {};
    float minSigned[kSampleKinds] = {1e9f, 1e9f, 1e9f, 1e9f};
    float worstInsideT[kSampleKinds] = {};
    size_t worstTriInteriorOnly = 0, worstTriSampleInside = 0;
    size_t worstEdgesCross = 0, worstEdgesCrossHidden = 0, worstEdgesIndet = 0;
    size_t worstTrisIntersecting = 0, worstTrisHidden = 0, worstTrisIndet = 0, worstTrisPierced = 0, worstBodyEdgesCross = 0;
    float worstTrisHiddenT = 0, worstTrisIntersectingT = 0;
    size_t framesWithHidden = 0, framesWithIntersection = 0, framesWithParticleInside = 0;
    double discreteMsSum = 0, discreteMsMax = 0;
    size_t discreteFrames = 0, exactTestsMax = 0, candidatesMax = 0;
    float triMinSampledP01Worst = 1e9f;
    // Swept (totals over the clip).
    size_t vfCross = 0, vfIndet = 0, fvCross = 0, fvIndet = 0, eeCross = 0, eeIndet = 0, tunnelVertices = 0, crossingVertices = 0;
    size_t substepsWithCrossing = 0, substepsWithTunnelling = 0, substeps = 0, cubicSolves = 0, candidatesSwept = 0, degenerate = 0;
    float maxClothDisp = 0, maxBodyDisp = 0;
    double sweptMsSum = 0, sweptMsMax = 0;
    // Regions: intersecting cloth triangles (all frames) by panel, and records by body segment.
    std::map<int, size_t> trisByPanel, hiddenByPanel;
    std::map<int, size_t> recordsBySegment, hiddenBySegment;
};

} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::map<std::string, std::string> kv;
    for (int a = 1; a < argc; ++a) {
        const std::string s = argv[a];
        const size_t eq = s.find('=');
        if (eq == std::string::npos) { std::printf("expected key=value, got %s\n", s.c_str()); return 2; }
        kv[s.substr(0, eq)] = s.substr(eq + 1);
    }
    auto num = [&](const char* k, float d) { return kv.count(k) ? std::stof(kv[k]) : d; };
    const std::string outDir = kv.count("out") ? kv["out"] : ".";
    const std::string exp = kv.count("exp") ? kv["exp"] : "baseline";
    const std::string garment = kv.count("garment") ? kv["garment"] : "boxer_briefs";
    std::filesystem::create_directories(outDir);
    std::vector<std::string> clipFilter;
    if (kv.count("clips")) { std::stringstream ss(kv["clips"]); std::string c; while (std::getline(ss, c, ',')) clipFilter.push_back(c); }
    const int substeps = static_cast<int>(num("substeps", 8));
    const int iterations = static_cast<int>(num("iterations", -1));
    const bool doClearance = num("clearance", 1) != 0.0f, doCcd = num("ccd", 0) != 0.0f, writeFrames = num("frames", 1) != 0.0f;
    const bool winding = num("winding", 1) != 0.0f;

    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);

    // ---- Garment exactly as test_new_garment_motion_cloth builds it (registered defaults unless a control key is given).
    AvatarGarment g;
    const float allowance = num("allowance", -1.0f);
    const float spacing = num("spacing", -1.0f);
    if ((allowance > 0.0f || spacing > 0.0f) && garment != "boxer_briefs" && !(garment == "briefs" && spacing <= 0.0f)) {
        std::printf("allowance= applies to boxer_briefs and briefs, spacing= to boxer_briefs only\n");
        return 2;
    }
    if (garment == "boxer_briefs") {
        BoxerBriefsStyle st = BoxerBriefsStyle::boxerBriefs();
        if (allowance > 0.0f) { st.trouser.collisionOffset = allowance; std::printf("CONTROL pattern allowance collisionOffset=%.4f (construction changed; not a proposal)\n", allowance); }
        g = spacing > 0.0f ? BoxerBriefsGarments::build(body.landmarks, st, spacing) : BoxerBriefsGarments::build(body.landmarks, st);
    } else if (garment == "shorts") {
        g = TrouserGarments::shorts(body.landmarks);
    } else if (garment == "boxer_shorts") {
        g = TrouserGarments::build(body.landmarks, TrouserStyle::boxerShorts());
        g.sim.bodyFrictionSubstepReference = false;   // as test_new_garment_motion_cloth / TrouserGarments::boxerShorts
    } else if (garment == "briefs") {
        BriefsStyle st = BriefsStyle::briefs();
        if (allowance > 0.0f) { st.collisionOffset = allowance; std::printf("CONTROL pattern allowance collisionOffset=%.4f (construction changed; not a proposal)\n", allowance); }
        g = BriefsGarments::build(body.landmarks, st);
    } else if (garment == "blouse") {
        MotionController aPose;
        aPose.initialize(body.renderMesh, body.rig);
        aPose.holdClipPose(MotionController::kAPoseClip);
        g = BlouseGarments::blouse(body.landmarks, aPose.evaluation().jointPositions);
    } else if (garment == "school_uniform") {
        MotionController aPose;
        aPose.initialize(body.renderMesh, body.rig);
        aPose.holdClipPose(MotionController::kAPoseClip);
        g = SchoolUniformGarments::build(body.landmarks, aPose.evaluation().jointPositions, SchoolUniformConfig{});
    } else { std::printf("unknown garment %s\n", garment.c_str()); return 2; }
    CLO3D_CHECK(g.sewn.warnings.empty() && g.sewn.missingBoundarySegments == 0);
    const std::string triSpec = kv.count("tri") ? kv["tri"] : "";
    const int exteriorKey = kv.count("exterior") ? std::stoi(kv["exterior"]) : -1;
    const bool measureExterior = kv.count("measure") && kv["measure"] == "exterior";
    if (kv.count("measure") && kv["measure"] != "exterior" && kv["measure"] != "runtime") { std::printf("measure=runtime|exterior\n"); return 2; }
    const float productionOffset = g.sim.thickness;
    const float fitOffset = num("fitOffset", productionOffset), motionOffset = num("motionOffset", productionOffset);
    const bool bandFollows = g.fit.bandMaxOffset == productionOffset;
    g.sim.thickness = fitOffset;
    if (bandFollows) g.fit.bandMaxOffset = fitOffset;
    const uint64_t fp = fingerprint(g.sewn);

    // ---- Fit (as the registered test).
    DeformableBodyCollider fitCollider;
    CLO3D_CHECK(buildBodyCollider(fitCollider, body, true));
    poseCollider(body, fitCollider, g.fitPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, fitCollider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    const EdgeTopology clothTopo = clothTopology(fitted.garment().flatMesh.indices);
    const EdgeTopology bodyTopo = bodyTopology(fitCollider);
    // Mesh statistics (flat pattern = rest geometry; edge lengths over the triangle edges).
    std::vector<float> restEdge, aspect;
    double flatArea = 0.0;
    {
        const auto& F = fitted.garment().flatMesh.vertices;
        for (const auto& e : clothTopo.edges) restEdge.push_back(glm::length(F[e[0]] - F[e[1]]));
        for (const auto& t : clothTopo.tris) {
            const Vec3 a = F[t[0]], b = F[t[1]], c = F[t[2]];
            const float A = 0.5f * glm::length(glm::cross(b - a, c - a));
            flatArea += A;
            const float lmax = std::max({glm::length(b - a), glm::length(c - b), glm::length(a - c)});
            aspect.push_back(A > 0.0f ? lmax * lmax / (2.0f * A) : 1e9f);   // longest edge^2 / (2 area): 1.15 equilateral, 2 right isoceles
        }
    }
    // Fitted clearance (vertex signed distances, per panel medians) and the discrete scan at the fitted state.
    DiscreteOptions dopt;
    dopt.offset = motionOffset;
    dopt.winding = winding;
    const DiscreteResult fitScan = discreteClearance(fitCollider, bodyTopo, fitted.solver().positions, fitted.solver().invMass, clothTopo, dopt);
    std::vector<float> fitSd;
    std::map<int, std::vector<float>> fitSdPanel;
    for (size_t i = 0; i < fitted.solver().positions.size(); ++i) {
        if (fitted.solver().invMass[i] <= 0.0f) continue;
        const BodyContact c = fitCollider.closest(fitted.solver().positions[i]);
        if (!c.found) continue;
        fitSd.push_back(c.signedDistance);
        fitSdPanel[i < fitted.garment().vertexPanel.size() ? static_cast<int>(fitted.garment().vertexPanel[i]) : -1].push_back(c.signedDistance);
    }
    std::string panelMed;
    for (auto& [p, v] : fitSdPanel) { char b[48]; std::snprintf(b, sizeof(b), "%s%d:%.1f", panelMed.empty() ? "" : "|", p, quantile(v, 0.5) * 1000.0f); panelMed += b; }
    {
        auto fitCsv = openCsv(outDir + "/fit.csv",
            "exp,garment,fit_offset_mm,motion_offset_mm,allowance_mm,spacing_mm,band_follows_offset,fingerprint,particles,triangles,edges,seams,sewing_pairs,mass_kg,"
            "flat_area_m2,edge_min_mm,edge_p50_mm,edge_max_mm,aspect_p50,aspect_p95,aspect_max,fit_steps,fit_converged,fit_finite,fit_ms,seam_gap_max_mm,seam_gap_mean_mm,"
            "stretch_p95,stretch_max,penetrating,particles_free,depth_max_mm,initial_resolved,attachments,sd_min_mm,sd_p05_mm,sd_p50_mm,sd_p95_mm,"
            "scan_vertex_inside,scan_edgemid_inside,scan_centroid_inside,scan_interior_inside,scan_tris_intersecting,scan_tris_hidden,scan_edges_cross,scan_indeterminate_tris,"
            "scan_ms,panel_median_sd_mm");
        fitCsv << exp << "," << garment << "," << fitOffset * 1000.0f << "," << motionOffset * 1000.0f << "," << (allowance > 0.0f ? allowance : 0.008f) * 1000.0f << ","
               << (spacing > 0.0f ? spacing : 0.025f) * 1000.0f << "," << bandFollows << "," << std::hex << fp << std::dec << "," << fitted.solver().positions.size() << ","
               << clothTopo.tris.size() << "," << clothTopo.edges.size() << "," << g.sewn.seamsBuilt << "," << g.sewn.sewing.size() << "," << fitted.solver().getTotalMass() << ","
               << flatArea << "," << *std::min_element(restEdge.begin(), restEdge.end()) * 1000.0f << "," << quantile(restEdge, 0.5) * 1000.0f << ","
               << *std::max_element(restEdge.begin(), restEdge.end()) * 1000.0f << "," << quantile(aspect, 0.5) << "," << quantile(aspect, 0.95) << ","
               << *std::max_element(aspect.begin(), aspect.end()) << "," << fit.steps << "," << fit.converged << "," << fit.finite << "," << fit.milliseconds << ","
               << fit.maxSeamGap * 1000.0f << "," << fit.meanSeamGap * 1000.0f << "," << fit.strain.p95 << "," << fit.strain.max << "," << fit.penetration.penetrating << ","
               << fit.penetration.particles << "," << fit.penetration.maxDepth * 1000.0f << "," << fit.initialPenetrationsResolved << "," << fitted.attachments().size() << ","
               << (fitSd.empty() ? 0.0f : *std::min_element(fitSd.begin(), fitSd.end()) * 1000.0f) << "," << quantile(fitSd, 0.05) * 1000.0f << "," << quantile(fitSd, 0.5) * 1000.0f << ","
               << quantile(fitSd, 0.95) * 1000.0f << "," << fitScan.sample[kVertex].inside << "," << fitScan.sample[kEdgeMid].inside << "," << fitScan.sample[kCentroid].inside << ","
               << fitScan.sample[kInterior].inside << "," << fitScan.clothTrisIntersecting << "," << fitScan.clothTrisIntersectingHidden << "," << fitScan.clothEdgesCross << ","
               << fitScan.clothTrisIndeterminateOnly << "," << fitScan.milliseconds << "," << panelMed << "\n";
    }
    std::printf("FIT exp=%s garment=%s fit_offset_mm=%.1f motion_offset_mm=%.1f fingerprint=%016llx particles=%zu triangles=%zu edges=%zu steps=%d converged=%d "
                "stretch_p95=%.4f seam_gap_mm=%.3f penetrating=%zu/%zu sd_min_mm=%.2f sd_p50_mm=%.2f scan_tris_intersecting=%zu hidden=%zu\n",
                exp.c_str(), garment.c_str(), fitOffset * 1000.0f, motionOffset * 1000.0f, static_cast<unsigned long long>(fp), fitted.solver().positions.size(),
                clothTopo.tris.size(), clothTopo.edges.size(), fit.steps, fit.converged, fit.strain.p95, fit.maxSeamGap * 1000.0f, fit.penetration.penetrating,
                fit.penetration.particles, fitSd.empty() ? 0.0f : *std::min_element(fitSd.begin(), fitSd.end()) * 1000.0f, quantile(fitSd, 0.5) * 1000.0f,
                fitScan.clothTrisIntersecting, fitScan.clothTrisIntersectingHidden);

    // ---- Phase 9 motion-only switches, on the fitted settings (copied into every clip's simulation by copyStateFrom,
    // whose installHook configures them; the fitted state itself is not changed).
    {
        ClothSimSettings& fs = const_cast<ClothSimSettings&>(fitted.settings());   // fitted is non-const: well-defined
        if (exteriorKey >= 0) fs.bodyExteriorHull = exteriorKey == 1;
        std::stringstream ss(triSpec);
        std::string preset;
        const std::vector<uint8_t> allCloth(fitted.solver().positions.size(), 1);
        while (std::getline(ss, preset, '+')) {
            if (preset.empty()) continue;
            if (preset == "uniform_hands") {
                CLO3D_CHECK(garment == "school_uniform" && !fs.bodyTriangleGroups.empty());
                fs.bodyTriangleGroups[0].enabled = true;
                if (kv.count("triClearance")) fs.bodyTriangleGroups[0].minBodyClearance = num("triClearance", 0.0f);
                if (kv.count("triPasses")) fs.bodyTriangleGroups[0].passes = static_cast<int>(num("triPasses", 4));
                if (kv.count("triMaxStep")) fs.bodyTriangleGroups[0].maxStep = num("triMaxStep", 0.0f);
                continue;
            }
            ClothSimSettings::BodyTriangleContactGroup grp;
            grp.enabled = true;
            if (preset == "groin") grp.regions = {static_cast<int8_t>(kPelvis), static_cast<int8_t>(kLeftHip), static_cast<int8_t>(kRightHip)};
            else if (preset == "limbs") grp.regions = {static_cast<int8_t>(kLeftElbow), static_cast<int8_t>(kRightElbow), static_cast<int8_t>(kLeftWrist),
                                                       static_cast<int8_t>(kRightWrist), static_cast<int8_t>(kLeftHand), static_cast<int8_t>(kRightHand)};
            else if (preset == "shoulders") grp.regions = {static_cast<int8_t>(kLeftCollar), static_cast<int8_t>(kRightCollar), static_cast<int8_t>(kLeftShoulder),
                                                           static_cast<int8_t>(kRightShoulder)};
            else { std::printf("unknown tri preset %s\n", preset.c_str()); return 2; }
            grp.cloth = allCloth;
            grp.thickness = num("triThickness", 0.003f);
            grp.passes = static_cast<int>(num("triPasses", 4));
            grp.maxStep = num("triMaxStep", 0.0f);
            grp.minBodyClearance = num("triClearance", 0.0f);
            fs.bodyTriangleGroups.push_back(grp);
        }
        std::printf("SWITCHES exp=%s exterior=%d tri=%s groups_enabled=%zu measure=%s\n", exp.c_str(), fs.bodyExteriorHull ? 1 : 0, triSpec.c_str(),
                    static_cast<size_t>(std::count_if(fs.bodyTriangleGroups.begin(), fs.bodyTriangleGroups.end(), [](const auto& x) { return x.enabled; })),
                    measureExterior ? "exterior" : "runtime");
    }

    auto summary = openCsv(outDir + "/summary.csv",
        "exp,garment,clip,fit_offset_mm,motion_offset_mm,allowance_mm,spacing_mm,substeps,iterations,frames,finite,within_limits,stretch_p95_worst,stretch_p95_time,"
        "stretch_p99_worst,stretch_max_worst,stretch_max_time,stretch_fit_p95_worst,penetrating_worst,particles,penetrating_fraction_worst,penetrating_time,depth_max_mm,"
        "depth_time,seam_gap_max_mm,seam_gap_time,residual_rms_max,step_ms_mean,"
        "v_inside_worst,em_inside_worst,ct_inside_worst,in_inside_worst,v_min_mm,em_min_mm,ct_min_mm,in_min_mm,v_winding_inside_worst,em_winding_inside_worst,"
        "ct_winding_inside_worst,in_winding_inside_worst,v_sign_only_worst,v_winding_only_worst,in_sign_only_worst,in_winding_only_worst,"
        "tris_interior_only_inside_worst,tris_sample_inside_worst,edges_cross_worst,edges_cross_hidden_worst,edges_indeterminate_worst,tris_intersecting_worst,"
        "tris_intersecting_time,tris_hidden_worst,tris_hidden_time,tris_pierced_worst,tris_indeterminate_worst,body_edges_cross_worst,frames_with_particle_inside,"
        "frames_with_intersection,frames_with_hidden,tri_min_sampled_p01_worst_mm,discrete_ms_mean,discrete_ms_max,exact_tests_max,candidate_pairs_max,"
        "swept_substeps,vf_cross,vf_indeterminate,fv_cross,fv_indeterminate,ee_cross,ee_indeterminate,crossing_vertex_events,tunnelling_vertex_events,"
        "substeps_with_crossing,substeps_with_tunnelling,cubic_solves,swept_candidates,swept_degenerate,max_cloth_disp_mm,max_body_disp_mm,swept_ms_mean,swept_ms_max,"
        "exterior,tri,measure,tri_vf_total,tri_ee_total,tri_moved_total,tri_maxcorr_mm,frames_with_tri_contact,speed_max,speed_p99_worst,measure_culled_max,"
        "records_body_buried,records_total,records_normal_dev_p50_deg,cloth_degenerate_tris_max");
    auto frames = writeFrames ? openCsv(outDir + "/frames.csv",
        "exp,garment,clip,frame,t,fit_offset_mm,motion_offset_mm,p95,max,gap_mm,inside,frac,depth_mm,v_inside,em_inside,ct_inside,in_inside,v_min_mm,in_min_mm,"
        "tris_intersecting,tris_hidden,edges_cross,edges_cross_hidden,tris_indeterminate,tri_min_sampled_p01_mm,ccd_vf,ccd_tunnel,ccd_fv,ccd_ee,discrete_ms,swept_ms") : std::ofstream();
    auto regions = openCsv(outDir + "/regions.csv", "exp,garment,clip,fit_offset_mm,motion_offset_mm,scope,key,count,hidden");
    auto recordsCsv = openCsv(outDir + "/records.csv", "exp,garment,clip,frame,t,kind,hidden,cloth_tri,panel,body_tri,body_segment,x_mm,y_mm,z_mm,cloth_vertex_sd_min_mm,body_buried,body_normal_dev_deg");

    const Limits limits;
    int clipsRun = 0, outOfLimits = 0;
    for (const NamedClip& clip : clips) {
        if (!clipFilter.empty() && std::find(clipFilter.begin(), clipFilter.end(), clip.name) == clipFilter.end()) continue;
        ++clipsRun;
        // ---- test::run(), copied; additions are marked DIAG ----
        MotionClothResult r;
        DeformableBodyCollider collider;
        buildBodyCollider(collider, body, true);
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        motion.setPoseCorrectives(true);
        holdFitPose(motion, g.fitPoseClip, nullptr);
        GarmentMesh skinned = body.renderMesh;
        motion.deformMesh(body.renderMesh, skinned);
        collider.update(skinned.vertices);
        collider.snapToCurrent();
        // DIAG (phase 9): the measurement surface. measure=exterior: a separate exterior-hull collider in the same pose,
        // updated with the same skinned vertices every frame (never seen by the cloth).
        DeformableBodyCollider measureCol;
        if (measureExterior) {
            buildBodyCollider(measureCol, body, true);
            measureCol.setExteriorHull(true);
            measureCol.update(skinned.vertices);
            measureCol.snapToCurrent();
        }
        const DeformableBodyCollider& M = measureExterior ? measureCol : collider;
        GarmentSimulation sim;
        sim.copyStateFrom(fitted, collider);
        sim.setSubsteps(substeps);
        ClothSimSettings& live = const_cast<ClothSimSettings&>(sim.settings());   // DIAG (sim is non-const: well-defined)
        live.thickness = motionOffset;
        if (iterations > 0) { live.iterations = iterations; sim.solver().iterationsPerSubstep = iterations; }
        std::vector<float> fitLength;
        for (const auto& c : sim.solver().distanceConstraints) fitLength.push_back(glm::length(sim.solver().positions[c.p1] - sim.solver().positions[c.p2]));
        std::vector<float> fitStretch;
        const int index = motion.addClip(clip);
        motion.setCrossfadeSeconds(0.5f);
        motion.setClipIndex(index);
        motion.setPlaying(true);
        const float dt = 1.0f / 60.0f;
        const int nFrames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
        double ms = 0;
        ClipAgg A;
        struct {   // phase 9 per-clip accumulators
            size_t triVf = 0, triEe = 0, triMoved = 0, framesWithTri = 0, culledMax = 0, degenMax = 0, recBuried = 0, recTotal = 0;
            float triMaxCorr = 0.0f, speedMax = 0.0f, speedP99 = 0.0f;
            std::map<int, float> panelP95, panelP95T;
            std::vector<float> recDev;
        } X9;
        float resMax = 0.0f, p99Worst = 0.0f;
        // DIAG: substep observer (read-only) for the swept tests.
        std::vector<Vec3> bodyPrev(collider.vertexCount()), bodyNow(collider.vertexCount()), clothPrev = sim.solver().positions;
        for (size_t v = 0; v < bodyPrev.size(); ++v) bodyPrev[v] = collider.queryVertexPosition(v);
        std::vector<float> sdPrev(clothPrev.size(), 1.0f), sdNow(clothPrev.size(), 1.0f);
        for (size_t i = 0; i < clothPrev.size(); ++i) { const BodyContact c = collider.closest(clothPrev[i]); sdPrev[i] = c.found ? c.signedDistance : -1.0f; }
        size_t frameVf = 0, frameTun = 0, frameFv = 0, frameEe = 0;
        double frameSweptMs = 0.0;
        int curFrame = 0;
        float curT = 0.0f;
        size_t hookCalls = 0;
        SweptOptions sopt;
        if (doCcd) {
            auto base = sim.solver().substepHook;
            sim.solver().substepHook = [&, base](int s, int n) {
                if (base) base(s, n);
                ++hookCalls;
                const auto& X = sim.solver().positions;
                for (size_t v = 0; v < bodyNow.size(); ++v) bodyNow[v] = collider.queryVertexPosition(v);
                for (size_t i = 0; i < X.size(); ++i) { const BodyContact c = collider.closest(X[i]); sdNow[i] = c.found ? c.signedDistance : -1.0f; }
                std::vector<char> active(bodyTopo.tris.size());
                for (uint32_t t = 0; t < active.size(); ++t) active[t] = M.triangleCulled(t) ? 0 : 1;
                const SweptResult sw = sweptClearance(bodyTopo, active, bodyPrev, bodyNow, clothTopo, clothPrev, X, &sdPrev, &sdNow, sopt);
                A.vfCross += sw.vfCross; A.vfIndet += sw.vfIndeterminate; A.fvCross += sw.fvCross; A.fvIndet += sw.fvIndeterminate;
                A.eeCross += sw.eeCross; A.eeIndet += sw.eeIndeterminate; A.crossingVertices += sw.clothVerticesCrossing; A.tunnelVertices += sw.clothVerticesTunnelling;
                A.substepsWithCrossing += (sw.vfCross + sw.fvCross + sw.eeCross) > 0; A.substepsWithTunnelling += sw.clothVerticesTunnelling > 0;
                A.cubicSolves += sw.cubicSolves; A.candidatesSwept += sw.candidates; A.degenerate += sw.degenerate; ++A.substeps;
                A.maxClothDisp = std::max(A.maxClothDisp, sw.maxClothDisplacement); A.maxBodyDisp = std::max(A.maxBodyDisp, sw.maxBodyDisplacement);
                A.sweptMsSum += sw.milliseconds; A.sweptMsMax = std::max(A.sweptMsMax, sw.milliseconds);
                frameVf += sw.vfCross; frameTun += sw.clothVerticesTunnelling; frameFv += sw.fvCross; frameEe += sw.eeCross; frameSweptMs += sw.milliseconds;
                for (const SweptRecord& rc : sw.records) {
                    if (rc.kind == 0 && !rc.tunnelling) continue;   // keep tunnelling vf, all fv / ee
                    const int pn = rc.kind == 1 ? static_cast<int>(fitted.garment().vertexPanel[clothTopo.tris[rc.cloth][0]]) : rc.kind == 2 ? static_cast<int>(fitted.garment().vertexPanel[clothTopo.edges[rc.cloth][0]]) : static_cast<int>(fitted.garment().vertexPanel[rc.cloth]);
                    recordsCsv << exp << "," << garment << ",\"" << clip.name << "\"," << curFrame + 1 << "," << curT << ",swept_" << (rc.kind == 0 ? "vf_tunnel" : rc.kind == 1 ? "fv" : "ee")
                               << "," << rc.tunnelling << "," << rc.cloth << "," << pn << "," << rc.body << ",-1," << rc.where.x * 1000.0f << "," << rc.where.y * 1000.0f << ","
                               << rc.where.z * 1000.0f << ",0,-1,-1\n";
                }
                bodyPrev.swap(bodyNow);
                clothPrev = X;
                sdPrev.swap(sdNow);
            };
        }
        const float h = dt / static_cast<float>(substeps);
        for (int f = 0; f < nFrames; ++f) {
            curFrame = f; curT = (f + 1) * dt;
            frameVf = frameTun = frameFv = frameEe = 0; frameSweptMs = 0.0;
            motion.advance(dt);
            motion.deformMesh(body.renderMesh, skinned);
            collider.update(skinned.vertices);
            if (measureExterior) measureCol.update(skinned.vertices);   // DIAG
            const ClothFrameMetrics m = sim.step(dt, false);
            ms += m.stepMilliseconds;
            const float t = (f + 1) * dt;
            r.finite = r.finite && m.finite;
            const float gapNow = sim.maxSeamGap();
            if (gapNow > r.worstGap) { r.worstGap = gapNow; r.worstGapTime = t; }
            const StrainStats st = sim.strain();
            if (st.p95 > r.worstP95) { r.worstP95 = st.p95; r.worstP95Time = t; }
            if (st.max > r.worstMax) { r.worstMax = st.max; r.worstMaxTime = t; }
            if (!fitLength.empty()) r.worstFitP95 = std::max(r.worstFitP95, fitStateStretchP95(sim.solver().positions, sim.solver().distanceConstraints, fitLength, fitStretch));
            const auto& P = sim.solver().positions;
            const auto& w = sim.solver().invMass;
            size_t inside = 0, counted = 0;
            float depth = 0.0f;
            for (size_t i = 0; i < P.size(); ++i) {
                if (w[i] <= 0.0f) continue;
                if (!std::isfinite(P[i].x) || !std::isfinite(P[i].y) || !std::isfinite(P[i].z)) { r.finite = false; ++r.nonFiniteParticles; continue; }
                ++counted;
                const BodyContact c = collider.closest(P[i]);
                if (!c.found || c.signedDistance >= 0.0f) continue;
                ++inside;
                depth = std::max(depth, -c.signedDistance);
            }
            r.particles = counted;
            if (inside > r.worstPenetrating) { r.worstPenetrating = inside; r.worstPenetratingTime = t; }
            if (counted) r.worstFraction = std::max(r.worstFraction, static_cast<float>(inside) / static_cast<float>(counted));
            if (depth > r.worstDepth) { r.worstDepth = depth; r.worstDepthTime = t; }
            r.frames = f + 1;
            // ---- DIAG ----
            if (inside) ++A.framesWithParticleInside;
            {   // stretch p99 (same per-edge stretch as strain()) and the distance-constraint residual
                const auto& C = sim.solver().distanceConstraints;
                std::vector<float> e(C.size());
                double resSq = 0.0;
                for (size_t k = 0; k < C.size(); ++k) {
                    const float len = glm::length(P[C[k].p1] - P[C[k].p2]);
                    e[k] = std::max(0.0f, (len - C[k].restLength) / std::max(C[k].restLength, 1e-9f));
                    const float res = ((len - C[k].restLength) + C[k].compliance / (h * h) * C[k].lambda) / std::max(C[k].restLength, 1e-9f);
                    resSq += double(res) * res;
                }
                p99Worst = std::max(p99Worst, quantile(e, 0.99));
                resMax = std::max(resMax, C.empty() ? 0.0f : static_cast<float>(std::sqrt(resSq / C.size())));
            }
            DiscreteResult d;
            float triP01 = 0.0f;
            {   // phase 9: triangle-contact activity, speeds, per-panel stretch, measurement-surface culling, degenerate cloth triangles
                const BodyClothTriangleContactStats& tc = sim.lastFrameTriangleContacts();
                X9.triVf += tc.vertexFace; X9.triEe += tc.edgeEdge; X9.triMoved += tc.particlesMoved;
                X9.triMaxCorr = std::max(X9.triMaxCorr, tc.maxCorrection);
                if (tc.vertexFace + tc.edgeEdge) ++X9.framesWithTri;
                std::vector<float> sp;
                sp.reserve(P.size());
                for (const auto& v : sim.solver().velocities) sp.push_back(glm::length(v));
                if (!sp.empty()) { X9.speedMax = std::max(X9.speedMax, *std::max_element(sp.begin(), sp.end())); X9.speedP99 = std::max(X9.speedP99, quantile(sp, 0.99)); }
                std::map<int, std::vector<float>> byPanel;
                const auto& panel = fitted.garment().vertexPanel;
                for (const auto& c : sim.solver().distanceConstraints)
                    if (c.p1 < panel.size()) byPanel[static_cast<int>(panel[c.p1])].push_back(std::max(0.0f, (glm::length(P[c.p1] - P[c.p2]) - c.restLength) / std::max(c.restLength, 1e-9f)));
                for (auto& [pn, v] : byPanel) { const float q = quantile(v, 0.95); if (q > X9.panelP95[pn]) { X9.panelP95[pn] = q; X9.panelP95T[pn] = t; } }
                X9.culledMax = std::max(X9.culledMax, M.culledTriangles());
                size_t degen = 0;
                for (const auto& T : clothTopo.tris) if (glm::length(glm::cross(P[T[1]] - P[T[0]], P[T[2]] - P[T[0]])) < 1e-10f) ++degen;
                X9.degenMax = std::max(X9.degenMax, degen);
            }
            if (doClearance) {
                d = discreteClearance(M, bodyTopo, P, w, clothTopo, dopt);
                triP01 = quantile(d.triangleMinSampled, 0.01);
                A.triMinSampledP01Worst = std::min(A.triMinSampledP01Worst, triP01);
                for (int k = 0; k < kSampleKinds; ++k) {
                    if (d.sample[k].inside > A.worstInside[k]) { A.worstInside[k] = d.sample[k].inside; A.worstInsideT[k] = t; }
                    A.worstWindingInside[k] = std::max(A.worstWindingInside[k], d.sample[k].insideWinding);
                    A.worstSignOnly[k] = std::max(A.worstSignOnly[k], d.sample[k].signOnly);
                    A.worstWindingOnly[k] = std::max(A.worstWindingOnly[k], d.sample[k].windingOnly);
                    A.minSigned[k] = std::min(A.minSigned[k], d.sample[k].minSigned);
                }
                A.worstTriInteriorOnly = std::max(A.worstTriInteriorOnly, d.trianglesInteriorOnlyInside);
                A.worstTriSampleInside = std::max(A.worstTriSampleInside, d.trianglesSampleInside);
                A.worstEdgesCross = std::max(A.worstEdgesCross, d.clothEdgesCross);
                A.worstEdgesCrossHidden = std::max(A.worstEdgesCrossHidden, d.clothEdgesCrossHidden);
                A.worstEdgesIndet = std::max(A.worstEdgesIndet, d.clothEdgesIndeterminate);
                if (d.clothTrisIntersecting > A.worstTrisIntersecting) { A.worstTrisIntersecting = d.clothTrisIntersecting; A.worstTrisIntersectingT = t; }
                if (d.clothTrisIntersectingHidden > A.worstTrisHidden) { A.worstTrisHidden = d.clothTrisIntersectingHidden; A.worstTrisHiddenT = t; }
                A.worstTrisIndet = std::max(A.worstTrisIndet, d.clothTrisIndeterminateOnly);
                A.worstTrisPierced = std::max(A.worstTrisPierced, d.clothTrisPierced);
                A.worstBodyEdgesCross = std::max(A.worstBodyEdgesCross, d.bodyEdgesCross);
                if (d.clothTrisIntersecting) ++A.framesWithIntersection;
                if (d.clothTrisIntersectingHidden) ++A.framesWithHidden;
                A.discreteMsSum += d.milliseconds; A.discreteMsMax = std::max(A.discreteMsMax, d.milliseconds); ++A.discreteFrames;
                A.exactTestsMax = std::max(A.exactTestsMax, d.exactTests); A.candidatesMax = std::max(A.candidatesMax, d.candidatePairs);
                const auto& panel = fitted.garment().vertexPanel;
                for (uint32_t tt = 0; tt < d.triangleState.size(); ++tt) {
                    if (d.triangleState[tt] != 1 && d.triangleState[tt] != 2) continue;
                    const int pn = static_cast<int>(panel[clothTopo.tris[tt][0]]);
                    ++A.trisByPanel[pn];
                    if (d.triangleState[tt] == 2) ++A.hiddenByPanel[pn];
                }
                for (const IntersectionRecord& rc : d.records) {
                    const int seg = body.rig.vertexSegment[M.triangleRenderVertex(rc.bodyTri, 0)];
                    ++A.recordsBySegment[seg];
                    if (rc.hidden) ++A.hiddenBySegment[seg];
                    // Phase 9: is the body triangle itself buried in the body (winding number of the point 1 mm outside its
                    // centroid; independent of any culling), and how far its face normal is from its vertex normals (a fold
                    // or a sliver turns them apart: the contact normal there is unreliable).
                    const Vec3 ba = M.queryVertexPosition(bodyTopo.tris[rc.bodyTri][0]), bb = M.queryVertexPosition(bodyTopo.tris[rc.bodyTri][1]),
                               bc = M.queryVertexPosition(bodyTopo.tris[rc.bodyTri][2]);
                    Vec3 fn = glm::cross(bb - ba, bc - ba);
                    const float fl = glm::length(fn);
                    int buried = -1;
                    float dev = -1.0f;
                    if (fl > 1e-20f) {
                        fn /= fl;
                        buried = M.insideBody((ba + bb + bc) / 3.0f + fn * 0.001f) ? 1 : 0;
                        dev = 0.0f;
                        for (int k = 0; k < 3; ++k)
                            dev = std::max(dev, glm::degrees(std::acos(std::clamp(glm::dot(fn, M.queryVertexNormal(bodyTopo.tris[rc.bodyTri][k])), -1.0f, 1.0f))));
                        X9.recBuried += buried; ++X9.recTotal; X9.recDev.push_back(dev);
                    }
                    if (!rc.hidden) continue;   // records.csv: hidden intersections only (all intersections are counted above)
                    float sdMin = 1e9f;
                    for (int k = 0; k < 3; ++k) { const BodyContact c = M.closest(P[clothTopo.tris[rc.clothTri][k]]); if (c.found) sdMin = std::min(sdMin, c.signedDistance); }
                    recordsCsv << exp << "," << garment << ",\"" << clip.name << "\"," << f + 1 << "," << t << "," << (rc.kind == 0 ? "cloth_edge" : "body_edge") << ","
                               << rc.hidden << "," << rc.clothTri << "," << panel[clothTopo.tris[rc.clothTri][0]] << "," << rc.bodyTri << "," << seg << ","
                               << rc.where.x * 1000.0f << "," << rc.where.y * 1000.0f << "," << rc.where.z * 1000.0f << "," << sdMin * 1000.0f << "," << buried << "," << dev << "\n";
                }
            }
            if (writeFrames)
                frames << exp << "," << garment << ",\"" << clip.name << "\"," << f + 1 << "," << t << "," << fitOffset * 1000.0f << "," << motionOffset * 1000.0f << ","
                       << st.p95 << "," << st.max << "," << gapNow * 1000.0f << "," << inside << "," << (counted ? static_cast<float>(inside) / counted : 0.0f) << ","
                       << depth * 1000.0f << "," << d.sample[kVertex].inside << "," << d.sample[kEdgeMid].inside << "," << d.sample[kCentroid].inside << ","
                       << d.sample[kInterior].inside << "," << (doClearance ? d.sample[kVertex].minSigned * 1000.0f : 0.0f) << ","
                       << (doClearance ? d.sample[kInterior].minSigned * 1000.0f : 0.0f) << "," << d.clothTrisIntersecting << "," << d.clothTrisIntersectingHidden << ","
                       << d.clothEdgesCross << "," << d.clothEdgesCrossHidden << "," << d.clothTrisIndeterminateOnly << "," << triP01 * 1000.0f << "," << frameVf << ","
                       << frameTun << "," << frameFv << "," << frameEe << "," << d.milliseconds << "," << frameSweptMs << "\n";
        }
        r.stepMs = ms / std::max(nFrames, 1);
        if (doCcd) CLO3D_CHECK(hookCalls == static_cast<size_t>(nFrames) * static_cast<size_t>(substeps));
        const bool within = r.within(limits);
        if (!within) ++outOfLimits;
        const int its = iterations > 0 ? iterations : g.sim.iterations;
        summary << exp << "," << garment << ",\"" << clip.name << "\"," << fitOffset * 1000.0f << "," << motionOffset * 1000.0f << "," << (allowance > 0.0f ? allowance : 0.008f) * 1000.0f << ","
                << (spacing > 0.0f ? spacing : 0.025f) * 1000.0f << "," << substeps << "," << its << "," << r.frames << "," << (r.finite && r.nonFiniteParticles == 0) << "," << within << ","
                << r.worstP95 << "," << r.worstP95Time << "," << p99Worst << "," << r.worstMax << "," << r.worstMaxTime << "," << r.worstFitP95 << "," << r.worstPenetrating << ","
                << r.particles << "," << r.worstFraction << "," << r.worstPenetratingTime << "," << r.worstDepth * 1000.0f << "," << r.worstDepthTime << ","
                << r.worstGap * 1000.0f << "," << r.worstGapTime << "," << resMax << "," << r.stepMs;
        for (int k = 0; k < kSampleKinds; ++k) summary << "," << A.worstInside[k];
        for (int k = 0; k < kSampleKinds; ++k) summary << "," << (doClearance ? A.minSigned[k] * 1000.0f : 0.0f);
        for (int k = 0; k < kSampleKinds; ++k) summary << "," << A.worstWindingInside[k];
        summary << "," << A.worstSignOnly[kVertex] << "," << A.worstWindingOnly[kVertex] << "," << A.worstSignOnly[kInterior] << "," << A.worstWindingOnly[kInterior] << ","
                << A.worstTriInteriorOnly << "," << A.worstTriSampleInside << "," << A.worstEdgesCross << "," << A.worstEdgesCrossHidden << "," << A.worstEdgesIndet << ","
                << A.worstTrisIntersecting << "," << A.worstTrisIntersectingT << "," << A.worstTrisHidden << "," << A.worstTrisHiddenT << "," << A.worstTrisPierced << ","
                << A.worstTrisIndet << "," << A.worstBodyEdgesCross << "," << A.framesWithParticleInside << "," << A.framesWithIntersection << "," << A.framesWithHidden << ","
                << (doClearance ? A.triMinSampledP01Worst * 1000.0f : 0.0f) << "," << (A.discreteFrames ? A.discreteMsSum / A.discreteFrames : 0.0) << "," << A.discreteMsMax << ","
                << A.exactTestsMax << "," << A.candidatesMax << "," << A.substeps << "," << A.vfCross << "," << A.vfIndet << "," << A.fvCross << "," << A.fvIndet << ","
                << A.eeCross << "," << A.eeIndet << "," << A.crossingVertices << "," << A.tunnelVertices << "," << A.substepsWithCrossing << "," << A.substepsWithTunnelling << ","
                << A.cubicSolves << "," << A.candidatesSwept << "," << A.degenerate << "," << A.maxClothDisp * 1000.0f << "," << A.maxBodyDisp * 1000.0f << ","
                << (A.substeps ? A.sweptMsSum / A.substeps : 0.0) << "," << A.sweptMsMax << ","
                << sim.settings().bodyExteriorHull << "," << (triSpec.empty() ? "none" : triSpec) << "," << (measureExterior ? "exterior" : "runtime") << ","
                << X9.triVf << "," << X9.triEe << "," << X9.triMoved << "," << X9.triMaxCorr * 1000.0f << "," << X9.framesWithTri << "," << X9.speedMax << ","
                << X9.speedP99 << "," << X9.culledMax << "," << X9.recBuried << "," << X9.recTotal << "," << quantile(X9.recDev, 0.5) << "," << X9.degenMax << "\n";
        for (const auto& [p, q] : X9.panelP95)
            regions << exp << "," << garment << ",\"" << clip.name << "\"," << fitOffset * 1000.0f << "," << motionOffset * 1000.0f << ",panel_p95_worst," << p << "," << q << "," << X9.panelP95T[p] << "\n";
        for (const auto& [p, n] : A.trisByPanel) regions << exp << "," << garment << ",\"" << clip.name << "\"," << fitOffset * 1000.0f << "," << motionOffset * 1000.0f << ",panel_tri_frames," << p << "," << n << "," << (A.hiddenByPanel.count(p) ? A.hiddenByPanel[p] : 0) << "\n";
        for (const auto& [s, n] : A.recordsBySegment) regions << exp << "," << garment << ",\"" << clip.name << "\"," << fitOffset * 1000.0f << "," << motionOffset * 1000.0f << ",body_segment_records," << (s >= 0 && s < static_cast<int>(kSmplJointCount) ? kSmplJointNames[s] : "none") << "," << n << "," << (A.hiddenBySegment.count(s) ? A.hiddenBySegment[s] : 0) << "\n";
        summary.flush(); frames.flush(); regions.flush(); recordsCsv.flush();
        std::printf("RUN exp=%s garment=%s clip=\"%s\" fit_mm=%.1f motion_mm=%.1f substeps=%d iterations=%d stretch_p95_worst=%.4f@%.2f p99=%.4f penetrating=%zu/%zu (%.4f) depth_mm=%.2f gap_mm=%.2f within=%d "
                    "v_in=%zu em_in=%zu ct_in=%zu in_in=%zu tris_x=%zu hidden=%zu@%.2f edges_x=%zu edges_hidden=%zu indet=%zu ccd_vf=%zu tunnel=%zu fv=%zu ee=%zu step_ms=%.1f disc_ms=%.1f swept_ms=%.2f\n",
                    exp.c_str(), garment.c_str(), clip.name.c_str(), fitOffset * 1000.0f, motionOffset * 1000.0f, substeps, its, r.worstP95, r.worstP95Time, p99Worst,
                    r.worstPenetrating, r.particles, r.worstFraction, r.worstDepth * 1000.0f, r.worstGap * 1000.0f, within, A.worstInside[0], A.worstInside[1], A.worstInside[2],
                    A.worstInside[3], A.worstTrisIntersecting, A.worstTrisHidden, A.worstTrisHiddenT, A.worstEdgesCross, A.worstEdgesCrossHidden, A.worstTrisIndet, A.vfCross,
                    A.tunnelVertices, A.fvCross, A.eeCross, r.stepMs, A.discreteFrames ? A.discreteMsSum / A.discreteFrames : 0.0, A.substeps ? A.sweptMsSum / A.substeps : 0.0);
        std::printf("RUN9 exp=%s clip=\"%s\" exterior=%d tri=%s measure=%s tri_vf=%zu tri_ee=%zu tri_moved=%zu tri_maxcorr_mm=%.2f tri_frames=%zu speed_max=%.2f speed_p99=%.3f "
                    "culled_max=%zu rec_buried=%zu/%zu dev_p50=%.1f degen=%zu\n",
                    exp.c_str(), clip.name.c_str(), sim.settings().bodyExteriorHull ? 1 : 0, triSpec.empty() ? "none" : triSpec.c_str(), measureExterior ? "exterior" : "runtime",
                    X9.triVf, X9.triEe, X9.triMoved, X9.triMaxCorr * 1000.0f, X9.framesWithTri, X9.speedMax, X9.speedP99, X9.culledMax, X9.recBuried, X9.recTotal,
                    quantile(X9.recDev, 0.5), X9.degenMax);
    }
    std::printf("DONE exp=%s clips=%d out_of_limits=%d (diagnostic: no gate)\n", exp.c_str(), clipsRun, outOfLimits);
    return 0;
}
