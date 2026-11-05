// ============================================================================
// P1 Phase 6E — High-Iteration Numerical Convergence Reassessment (DIAGNOSTIC ONLY)
//
// NOT a test, NOT registered with CTest. Does not modify runCantileverBending,
// XPBDClothSolver::step(), the 2mm altitude guard, or any production solver
// code/defaults. Reuses the exact same kernel and instrumented-replica
// approach established in Phase 6A-6D (see those files for the underlying
// step()-lifecycle audit; not re-derived here).
//
// Scope trimmed per the Phase 6E computational-budget instructions: the
// high-iteration temporal family uses substeps={1,2,4,8,16} (5 points, not
// the full 1..32 range) to keep total cost bounded while still allowing 4
// distinct triples for order estimation; substeps=32 at a high iteration
// floor was judged not scientifically decisive enough to justify its cost
// (would roughly double total study runtime for one additional point at
// the already-near-plateau end of the sequence established in Phase 6D).
// ============================================================================

#include "../FabricCalibrationBenchmarks.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

using namespace clo3d;

struct RunResult {
    std::string configId;
    int widthSegments, substeps, itersPerSubstep, frameCount;
    float dt, h_eff;
    float chordAngle_deg, peirceB_uNm;
    double runtimeMs;
    bool ok;
};

static RunResult runCase(const std::string& id, int widthSegments, float dt, int substeps,
                          int itersPerSubstep, int frameCount) {
    SpecimenGeometry geo;
    geo.length_m = 0.035f; geo.width_m = 0.025f;
    geo.lengthSegments = 10; geo.widthSegments = widthSegments;

    CantileverBendingConfig cfg;
    cfg.geometry = geo;
    cfg.material.density_kg_m2 = 0.225f;
    cfg.material.stretchStiffness_N_m = 650.0f;
    cfg.material.bendingStiffness_Nm = 1.4e-5f;
    cfg.solver.dt = dt; cfg.solver.substeps = substeps;
    cfg.solver.iterationsPerSubstep = itersPerSubstep; cfg.solver.frameCount = frameCount;

    auto t0 = std::chrono::high_resolution_clock::now();
    CantileverBendingResult res = FabricCalibrationRunner::runCantileverBending(cfg);
    auto t1 = std::chrono::high_resolution_clock::now();

    RunResult r;
    r.configId = id; r.widthSegments = widthSegments; r.dt = dt; r.substeps = substeps;
    r.h_eff = dt / static_cast<float>(substeps); r.itersPerSubstep = itersPerSubstep; r.frameCount = frameCount;
    r.ok = (res.status != BenchmarkStatus::FAIL);
    r.chordAngle_deg = r.ok ? res.chordAngle_deg : std::nanf("");
    r.peirceB_uNm = r.ok ? res.peirceFlexuralRigidity_Nm * 1e6f : std::nanf("");
    r.runtimeMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return r;
}

static void printRun(const RunResult& r) {
    std::printf("  %-18s | sub=%2d it=%3d h_eff=1/%.1f | angle=%8.4f deg | B=%9.5f uNm | %9.1f ms | %s\n",
                r.configId.c_str(), r.substeps, r.itersPerSubstep, 1.0f/r.h_eff,
                r.chordAngle_deg, r.peirceB_uNm, r.runtimeMs, r.ok ? "OK" : "FAIL");
}

// Returns per-iteration bending-deformation trace for the LAST substep of
// the LAST frame (same instrumented-replica technique as Phase 6D: not a
// production code change, an independent reimplementation of the public
// step() algorithm calling the same public static solve functions).
struct TraceSample { int iter; float maxBend, meanBend, maxDist, meanDist; };
static void instrumentedFinalSubstepTrace(int widthSegments, int substeps, int itersPerSubstep,
                                           int totalFrames, std::vector<TraceSample>& outTrace,
                                           float& outFinalAngle, float& outFinalB) {
    SpecimenGeometry geo;
    geo.length_m = 0.035f; geo.width_m = 0.025f;
    geo.lengthSegments = 10; geo.widthSegments = widthSegments;
    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(geo);

    XPBDClothSolver solver;
    solver.initFromPhysicalProperties(mesh, 0.225f, 650.0f, 1.4e-5f);
    solver.selfCollisionEnabled = false;
    solver.gravity = Vec3(0.0f, -9.81f, 0.0f);
    solver.substeps = substeps;
    solver.iterationsPerSubstep = itersPerSubstep;

    int nx = geo.lengthSegments + 1;
    int nz = geo.widthSegments + 1;
    for (int iz = 0; iz < nz; ++iz)
        for (int ix = 0; ix < 2; ++ix)
            solver.pin(static_cast<uint32_t>(iz * nx + ix));

    for (int f = 0; f < totalFrames - 1; ++f) {
        solver.step(1.0f / 60.0f);
        for (auto& v : solver.velocities) v *= 0.80f;
    }

    float h = (1.0f / 60.0f) / static_cast<float>(substeps);
    for (int s = 0; s < substeps; ++s) {
        for (size_t i = 0; i < solver.positions.size(); ++i) {
            if (solver.invMass[i] <= 0.0f) { solver.prevPositions[i] = solver.positions[i]; continue; }
            solver.prevPositions[i] = solver.positions[i];
            solver.velocities[i] += solver.gravity * h;
            solver.positions[i] += solver.velocities[i] * h;
        }
        for (auto& c : solver.distanceConstraints) c.lambda = 0.0f;
        for (auto& c : solver.bendingConstraints) c.lambda = 0.0f;

        bool lastSubstep = (s == substeps - 1);
        for (int iter = 0; iter < itersPerSubstep; ++iter) {
            for (auto& c : solver.distanceConstraints)
                XPBDConstraintSolver::solveDistance(c, solver.positions, solver.invMass, h,
                                                     &solver.warpTensileCurve, &solver.weftTensileCurve);
            for (auto& c : solver.bendingConstraints)
                XPBDConstraintSolver::solveBending(c, solver.positions, solver.invMass, h);

            if (lastSubstep) {
                float maxD=0,sumD=0; int nD=0;
                for (const auto& c : solver.distanceConstraints) {
                    float d = glm::length(solver.positions[c.p1]-solver.positions[c.p2]);
                    float e = std::fabs(d - c.restLength); maxD=std::max(maxD,e); sumD+=e; nD++;
                }
                float maxB=0,sumB=0; int nB=0;
                for (const auto& c : solver.bendingConstraints) {
                    float ang = XPBDConstraintSolver::dihedralAngle(solver.positions[c.p1],solver.positions[c.p2],solver.positions[c.p3],solver.positions[c.p4]);
                    float e = std::fabs(ang - c.restAngle); maxB=std::max(maxB,e); sumB+=e; nB++;
                }
                outTrace.push_back({iter, maxB, nB>0?sumB/nB:0.0f, maxD, nD>0?sumD/nD:0.0f});
            }
        }
        for (size_t i = 0; i < solver.positions.size(); ++i) {
            if (solver.invMass[i] <= 0.0f) continue;
            solver.velocities[i] = (solver.positions[i]-solver.prevPositions[i])/h;
        }
    }
    for (auto& v : solver.velocities) v *= 0.80f;

    float sumTipY=0, sumTipX=0;
    for (int iz=0; iz<nz; ++iz) { uint32_t idx=static_cast<uint32_t>(iz*nx+(nx-1)); sumTipY+=solver.positions[idx].y; sumTipX+=solver.positions[idx].x; }
    float tipX=sumTipX/nz, tipDefl=-(sumTipY/nz);
    float dx = geo.length_m/geo.lengthSegments;
    float span = tipX - dx;
    outFinalAngle = (span>1e-6f) ? std::atan2(tipDefl,span)*(180.0f/3.14159265358979323846f) : 0.0f;
    outFinalB = FabricCalibrationRunner::calculatePeirceFlexuralRigidity(geo.length_m - dx, outFinalAngle, 0.225f) * 1e6f;
}

static bool observedOrder(float Q0, float Q1, float Q2, float r, float& pOut, std::string& reason) {
    float d1=Q1-Q0, d2=Q2-Q1;
    if (std::fabs(d2) < 1e-9f) { reason="denominator too small"; return false; }
    float ratio = std::fabs(d1/d2);
    if (ratio <= 1.0f) { reason="successive differences not decreasing"; return false; }
    if ((d1>0)!=(d2>0)) { reason="sign change (oscillatory)"; return false; }
    pOut = std::log(ratio)/std::log(r); reason="computed"; return true;
}

int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("================================================================================\n");
    std::printf("  P1 PHASE 6E: HIGH-ITERATION NUMERICAL CONVERGENCE REASSESSMENT (DIAGNOSTIC)\n");
    std::printf("================================================================================\n\n");

    // ---------------- STEP 1: ITERATION-FLOOR STUDY (sub=4, w=2 fixed) ----------------
    std::printf("--- STEP 1: ITERATION-FLOOR STUDY (sub=4, dt=1/60, w=2, frames=250 fixed) ---\n");
    int floorCandidates[] = {40, 80, 160, 320};
    std::vector<RunResult> floorRuns;
    std::vector<std::vector<TraceSample>> floorTraces;
    std::vector<float> floorTraceFinalAngle, floorTraceFinalB;
    for (int it : floorCandidates) {
        auto r = runCase("floor_it" + std::to_string(it), 2, 1.0f/60.0f, 4, it, 250);
        printRun(r);
        floorRuns.push_back(r);

        std::vector<TraceSample> trace;
        float fa, fb;
        instrumentedFinalSubstepTrace(2, 4, it, 250, trace, fa, fb);
        floorTraces.push_back(trace);
        floorTraceFinalAngle.push_back(fa);
        floorTraceFinalB.push_back(fb);
        // Print last 3 iterations' per-iteration delta to show plateau behavior.
        if (trace.size() >= 4) {
            std::printf("      last-substep bend-residual deltas (last 3 iters): ");
            for (size_t k = trace.size()-3; k < trace.size(); ++k) {
                float delta = std::fabs(trace[k].maxBend - trace[k-1].maxBend);
                std::printf("iter%d:%.6f  ", trace[k].iter, delta);
            }
            std::printf("\n");
        }
    }

    std::printf("\n  Doubling comparisons (angle / B / max-per-iter-delta-at-end):\n");
    for (size_t i = 1; i < floorRuns.size(); ++i) {
        float dAngle = std::fabs(floorRuns[i].chordAngle_deg - floorRuns[i-1].chordAngle_deg);
        float dB = std::fabs(floorRuns[i].peirceB_uNm - floorRuns[i-1].peirceB_uNm);
        std::printf("    it%d -> it%d: dAngle=%.4f deg, dB=%.5f uNm\n",
                    floorCandidates[i-1], floorCandidates[i], dAngle, dB);
    }

    // ---------------- STEP 1b: SELECT FLOOR (transparent, pre-defined criterion) ----------------
    // Criterion (defined before inspecting which candidate "looks best"):
    // an iteration count IT is an adequate floor if doubling IT->2*IT changes
    // angle by <0.25 deg AND B by <0.1 uNm AND the last-3-iteration bend
    // residual delta at IT is below 0.0005 rad/iteration (an order of
    // magnitude below the ~0.0034 rad/iter non-convergence signature
    // identified at it=10 in Phase 6D).
    int selectedFloor = -1;
    std::printf("\n--- STEP 1b: FLOOR SELECTION (pre-defined criterion: doubling dAngle<0.25deg AND dB<0.1uNm AND last-iter delta<0.0005 rad) ---\n");
    for (size_t i = 1; i < floorRuns.size(); ++i) {
        float dAngle = std::fabs(floorRuns[i].chordAngle_deg - floorRuns[i-1].chordAngle_deg);
        float dB = std::fabs(floorRuns[i].peirceB_uNm - floorRuns[i-1].peirceB_uNm);
        const auto& trace = floorTraces[i];
        float lastDelta = trace.size() >= 2 ? std::fabs(trace.back().maxBend - trace[trace.size()-2].maxBend) : 1e9f;
        bool meets = (dAngle < 0.25f) && (dB < 0.1f) && (lastDelta < 0.0005f);
        std::printf("    candidate it=%d: dAngle(vs prev)=%.4f, dB(vs prev)=%.5f, lastIterDelta=%.6f -> %s\n",
                    floorCandidates[i], dAngle, dB, lastDelta, meets ? "MEETS CRITERION" : "does not meet");
        if (meets && selectedFloor < 0) selectedFloor = floorCandidates[i];
    }
    if (selectedFloor < 0) {
        std::printf("    NO candidate met the criterion within the tested range (40..320). Using 320 (highest tested) as a\n");
        std::printf("    provisional floor, explicitly flagged as NOT CONFIRMED adequate by the pre-defined criterion.\n");
        selectedFloor = 320;
    }
    std::printf("  SELECTED ITERATION FLOOR = %d\n", selectedFloor);

    // ---------------- STEP 2: HIGH-ITERATION TEMPORAL FAMILY ----------------
    std::printf("\n--- STEP 2: HIGH-ITERATION TEMPORAL FAMILY (iterations=%d fixed, dt=1/60, w=2, frames=250) ---\n", selectedFloor);
    int subVals[] = {1,2,4,8,16};
    std::vector<RunResult> hiTemporal;
    for (int sub : subVals) {
        auto r = runCase("hitemp_sub" + std::to_string(sub), 2, 1.0f/60.0f, sub, selectedFloor, 250);
        printRun(r);
        hiTemporal.push_back(r);
    }

    std::printf("\n  Deltas: ");
    for (size_t i = 1; i < hiTemporal.size(); ++i)
        std::printf("d(sub%d->sub%d)=%.4f deg  ", subVals[i-1], subVals[i], std::fabs(hiTemporal[i].chordAngle_deg-hiTemporal[i-1].chordAngle_deg));
    std::printf("\n");

    // ---------------- STEP 3: DOUBLING CROSS-CHECK AT 2 REPRESENTATIVE h_eff VALUES ----------------
    std::printf("\n--- STEP 3: ITERATION-DOUBLING CROSS-CHECK AT REPRESENTATIVE h_eff (sub=4 and sub=16) ---\n");
    auto crossSub4_2x = runCase("cross_sub4_2xfloor", 2, 1.0f/60.0f, 4, selectedFloor*2, 250);
    printRun(crossSub4_2x);
    std::printf("    sub=4: floor=%d -> angle=%.4f; 2xfloor=%d -> angle=%.4f; delta=%.4f deg\n",
                selectedFloor, hiTemporal[2].chordAngle_deg, selectedFloor*2, crossSub4_2x.chordAngle_deg,
                std::fabs(hiTemporal[2].chordAngle_deg - crossSub4_2x.chordAngle_deg));

    auto crossSub16_2x = runCase("cross_sub16_2xfloor", 2, 1.0f/60.0f, 16, selectedFloor*2, 250);
    printRun(crossSub16_2x);
    std::printf("    sub=16: floor=%d -> angle=%.4f; 2xfloor=%d -> angle=%.4f; delta=%.4f deg\n",
                selectedFloor, hiTemporal[4].chordAngle_deg, selectedFloor*2, crossSub16_2x.chordAngle_deg,
                std::fabs(hiTemporal[4].chordAngle_deg - crossSub16_2x.chordAngle_deg));

    // ---------------- OBSERVED ORDER (high-iteration temporal family) ----------------
    std::printf("\n--- OBSERVED CONVERGENCE ORDER (high-iteration temporal family, r=2) ---\n");
    for (int i = 0; i + 2 < 5; ++i) {
        float p; std::string reason;
        bool okA = observedOrder(hiTemporal[i].chordAngle_deg, hiTemporal[i+1].chordAngle_deg, hiTemporal[i+2].chordAngle_deg, 2.0f, p, reason);
        if (okA)
            std::printf("  triple(sub%d,%d,%d) [angle]: p~=%.4f\n", subVals[i],subVals[i+1],subVals[i+2], p);
        else
            std::printf("  triple(sub%d,%d,%d) [angle]: order not identifiable (%s)\n", subVals[i],subVals[i+1],subVals[i+2], reason.c_str());

        bool okB = observedOrder(hiTemporal[i].peirceB_uNm, hiTemporal[i+1].peirceB_uNm, hiTemporal[i+2].peirceB_uNm, 2.0f, p, reason);
        if (okB)
            std::printf("  triple(sub%d,%d,%d) [B]:     p~=%.4f\n", subVals[i],subVals[i+1],subVals[i+2], p);
        else
            std::printf("  triple(sub%d,%d,%d) [B]:     order not identifiable (%s)\n", subVals[i],subVals[i+1],subVals[i+2], reason.c_str());
    }

    // ---------------- HIGH-ITERATION SPATIAL CROSS-CHECK ----------------
    std::printf("\n--- HIGH-ITERATION SPATIAL CROSS-CHECK (iterations=%d, sub=4 fixed) ---\n", selectedFloor);
    std::vector<RunResult> hiSpatial;
    for (int w : {2,4,8}) {
        auto r = runCase("hispatial_w" + std::to_string(w), w, 1.0f/60.0f, 4, selectedFloor, 250);
        printRun(r);
        hiSpatial.push_back(r);
    }
    {
        float p; std::string reason;
        bool ok = observedOrder(hiSpatial[0].chordAngle_deg, hiSpatial[1].chordAngle_deg, hiSpatial[2].chordAngle_deg, 2.0f, p, reason);
        if (ok) std::printf("  spatial triple(w2,4,8) [angle]: p~=%.4f\n", p);
        else std::printf("  spatial triple(w2,4,8) [angle]: order not identifiable (%s)\n", reason.c_str());
    }

    // ---------------- EQUILIBRIUM CONFIRMATION (finest temporal config) ----------------
    std::printf("\n--- EQUILIBRIUM CONFIRMATION (finest hi-temporal config, sub=16, frames=250 vs 500) ---\n");
    auto eqCheck = runCase("eq_sub16_f500", 2, 1.0f/60.0f, 16, selectedFloor, 500);
    printRun(eqCheck);
    std::printf("    frames=250 vs 500: dAngle=%.5f deg, dB=%.5f uNm\n",
                std::fabs(hiTemporal[4].chordAngle_deg - eqCheck.chordAngle_deg),
                std::fabs(hiTemporal[4].peirceB_uNm - eqCheck.peirceB_uNm));

    // ---------------- CROSS-FAMILY LIMIT COMPARISON ----------------
    std::printf("\n--- CROSS-FAMILY LIMIT COMPARISON (Phase 6D iteration family finest vs this phase's temporal family finest) ---\n");
    std::printf("  Phase 6D iteration family (sub=4,it=160): angle=46.8318 deg (cited, not re-run)\n");
    std::printf("  This phase's high-iteration temporal family finest (sub=16,it=%d): angle=%.4f deg\n",
                selectedFloor, hiTemporal[4].chordAngle_deg);
    std::printf("  Difference: %.4f deg (observation only - NOT a claim of ground truth or physical validation)\n",
                std::fabs(46.8318f - hiTemporal[4].chordAngle_deg));

    // ---------------- WRITE ARTIFACTS ----------------
    std::ofstream csv("artifacts/phase6e_convergence_study.csv");
    csv << "configId,widthSegments,substeps,itersPerSubstep,frameCount,h_eff,chordAngle_deg,peirceB_uNm,runtimeMs,ok\n";
    nlohmann::json jarr = nlohmann::json::array();
    auto writeAll = [&](const std::vector<RunResult>& v) {
        for (const auto& r : v) {
            csv << r.configId<<","<<r.widthSegments<<","<<r.substeps<<","<<r.itersPerSubstep<<","<<r.frameCount<<","
                <<r.h_eff<<","<<r.chordAngle_deg<<","<<r.peirceB_uNm<<","<<r.runtimeMs<<","<<(r.ok?"true":"false")<<"\n";
            jarr.push_back({{"configId",r.configId},{"widthSegments",r.widthSegments},{"substeps",r.substeps},
                             {"itersPerSubstep",r.itersPerSubstep},{"frameCount",r.frameCount},{"h_eff",r.h_eff},
                             {"chordAngle_deg",r.chordAngle_deg},{"peirceB_uNm",r.peirceB_uNm},
                             {"runtimeMs",r.runtimeMs},{"ok",r.ok}});
        }
    };
    writeAll(floorRuns); writeAll(hiTemporal); writeAll(hiSpatial);
    csv.close();
    nlohmann::json root; root["study"]="P1 Phase 6E (diagnostic only)"; root["selectedIterationFloor"]=selectedFloor; root["results"]=jarr;
    std::ofstream jf("artifacts/phase6e_convergence_study.json"); jf << root.dump(2); jf.close();
    std::printf("\nWrote artifacts/phase6e_convergence_study.csv and .json\n");

    std::printf("\n================================================================================\n");
    std::printf("  DIAGNOSTIC STUDY COMPLETE. No production code modified. No thresholds changed.\n");
    std::printf("================================================================================\n");
    return 0;
}
