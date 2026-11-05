// ============================================================================
// P1 Phase 6C — Controlled Convergence-Order & Asymptotic Study (DIAGNOSTIC ONLY)
//
// NOT a test, NOT registered with CTest. Does not modify runCantileverBending,
// calculatePeirceFlexuralRigidity, the 2mm altitude guard, or any production
// solver code - only calls the existing, unmodified
// FabricCalibrationRunner::runCantileverBending kernel with isolated,
// geometric-ratio-controlled parameter sequences, and writes results to CSV
// and JSON artifacts for machine-readable inspection.
//
// Reuses infrastructure verified in Phase 6A/6B (diagnostic_cantilever_
// convergence.cpp, diagnostic_cantilever_combined_convergence.cpp): the same
// runCase()-style wrapper around runCantileverBending, the same baseline
// physical configuration (length=0.035m, width=0.025m, density=0.225 kg/m2,
// stretch=650 N/m, bending=1.4e-5 N*m), and the already-established fact
// (Phase 6A) that frame-count/equilibrium settling at the baseline mesh/
// timestep is converged by frame ~150 - re-verified here only at the
// finest tested configuration in each family, not re-run wholesale.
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
    std::string family;
    int lengthSegments, widthSegments;
    float dt;
    int substeps;
    float h_eff;
    int itersPerSubstep;
    int frameCount;
    float chordAngle_deg;
    float peirceB_uNm;
    double runtimeMs;
    bool ok;
    std::string failReason;
    bool guardTriggered;
};

static RunResult runCase(const std::string& configId, const std::string& family,
                          int lengthSegments, int widthSegments,
                          float dt, int substeps, int itersPerSubstep, int frameCount) {
    SpecimenGeometry geo;
    geo.length_m = 0.035f;
    geo.width_m = 0.025f;
    geo.lengthSegments = lengthSegments;
    geo.widthSegments = widthSegments;

    CantileverBendingConfig cfg;
    cfg.geometry = geo;
    cfg.material.density_kg_m2 = 0.225f;
    cfg.material.stretchStiffness_N_m = 650.0f;
    cfg.material.bendingStiffness_Nm = 1.4e-5f;
    cfg.solver.dt = dt;
    cfg.solver.substeps = substeps;
    cfg.solver.iterationsPerSubstep = itersPerSubstep;
    cfg.solver.frameCount = frameCount;
    // damping=0.80, enforceClampedRoot=true: unchanged SolverSettings/
    // CantileverBendingConfig defaults throughout.

    float dx = geo.length_m / static_cast<float>(lengthSegments);
    float dz = geo.width_m / static_cast<float>(widthSegments);
    bool guardWouldTrigger = (dx < 0.002f || dz < 0.002f);

    auto t0 = std::chrono::high_resolution_clock::now();
    CantileverBendingResult res = FabricCalibrationRunner::runCantileverBending(cfg);
    auto t1 = std::chrono::high_resolution_clock::now();

    RunResult r;
    r.configId = configId;
    r.family = family;
    r.lengthSegments = lengthSegments;
    r.widthSegments = widthSegments;
    r.dt = dt;
    r.substeps = substeps;
    r.h_eff = dt / static_cast<float>(substeps);
    r.itersPerSubstep = itersPerSubstep;
    r.frameCount = frameCount;
    r.ok = (res.status != BenchmarkStatus::FAIL);
    r.failReason = res.statusMessage;
    r.guardTriggered = guardWouldTrigger;
    r.chordAngle_deg = r.ok ? res.chordAngle_deg : std::nanf("");
    r.peirceB_uNm = r.ok ? (res.peirceFlexuralRigidity_Nm * 1e6f) : std::nanf("");
    r.runtimeMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return r;
}

static void printRow(const RunResult& r) {
    if (!r.ok) {
        std::printf("  %-14s | segs=%2dx%-2d dt=1/%.1f sub=%2d h_eff=1/%.1f it=%2d f=%4d | FAIL: %s | guardTriggered=%s | %.1f ms\n",
                    r.configId.c_str(), r.lengthSegments, r.widthSegments, 1.0f/r.dt, r.substeps, 1.0f/r.h_eff,
                    r.itersPerSubstep, r.frameCount, r.failReason.c_str(), r.guardTriggered ? "YES" : "no", r.runtimeMs);
        return;
    }
    std::printf("  %-14s | segs=%2dx%-2d dt=1/%.1f sub=%2d h_eff=1/%.1f it=%2d f=%4d | angle=%8.4f deg | B=%9.5f uNm | %8.1f ms | guard=%s\n",
                r.configId.c_str(), r.lengthSegments, r.widthSegments, 1.0f/r.dt, r.substeps, 1.0f/r.h_eff,
                r.itersPerSubstep, r.frameCount, r.chordAngle_deg, r.peirceB_uNm, r.runtimeMs, r.guardTriggered ? "YES" : "no");
}

// Observed order p = log(|Q1-Q0|/|Q2-Q1|) / log(r), for a controlled triple
// (Q0 at coarsest, Q1 at intermediate, Q2 at finest) with constant refinement
// ratio r between consecutive levels. Returns false (order not identifiable)
// if the denominator is not meaningful (near-zero, sign-inconsistent, or NaN).
static bool observedOrder(float Q0, float Q1, float Q2, float r, float& pOut, std::string& reasonOut) {
    float d1 = Q1 - Q0;
    float d2 = Q2 - Q1;
    if (std::fabs(d2) < 1e-9f) {
        reasonOut = "denominator (Q2-Q1) too small to be meaningful";
        return false;
    }
    float ratio = std::fabs(d1 / d2);
    if (ratio <= 1.0f) {
        reasonOut = "successive differences not decreasing (|d1|<=|d2|) - not in an asymptotic regime";
        return false;
    }
    if ((d1 > 0) != (d2 > 0)) {
        reasonOut = "sign of successive differences changed (oscillatory, not monotonic) - order estimate not meaningful";
        return false;
    }
    pOut = std::log(ratio) / std::log(r);
    reasonOut = "computed";
    return true;
}

int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("================================================================================\n");
    std::printf("  P1 PHASE 6C: CONTROLLED CONVERGENCE-ORDER & ASYMPTOTIC STUDY (DIAGNOSTIC ONLY)\n");
    std::printf("  Isolated refinement families (temporal / spatial / iteration), geometric r=2.\n");
    std::printf("================================================================================\n\n");

    std::vector<RunResult> allResults;

    // ------------------------------------------------------------------
    // FAMILY A: TEMPORAL. mesh=10x2 (fixed), iterations=10 (fixed),
    // dt=1/60 and frameCount=250 held FIXED, only substeps varied -> h_eff
    // = dt/substeps takes exactly the sequence 1/60, 1/120, 1/240, 1/480.
    // substeps=4 (h_eff=1/240) is the actual production baseline point.
    // Frame count fixed => total simulated time (250/60 = 4.1667s) is
    // identical across all 4 runs, isolating h_eff as the only variable.
    // ------------------------------------------------------------------
    std::printf("--- FAMILY A: TEMPORAL REFINEMENT (mesh=10x2, iters=10 fixed; only h_eff=dt/substeps varies) ---\n");
    std::vector<RunResult> famA;
    famA.push_back(runCase("A0_sub1", "temporal", 10, 2, 1.0f/60.0f, 1, 10, 250));
    famA.push_back(runCase("A1_sub2", "temporal", 10, 2, 1.0f/60.0f, 2, 10, 250));
    famA.push_back(runCase("A2_sub4_BASE", "temporal", 10, 2, 1.0f/60.0f, 4, 10, 250));
    famA.push_back(runCase("A3_sub8", "temporal", 10, 2, 1.0f/60.0f, 8, 10, 250));
    for (auto& r : famA) { printRow(r); allResults.push_back(r); }

    // ------------------------------------------------------------------
    // FAMILY B: SPATIAL. h_eff fixed at production-baseline 1/240
    // (dt=1/60, substeps=4), iterations=10 (fixed), only widthSegments
    // varied (length fixed at 10, already established blocked below 2mm
    // dx). 16 included to explicitly confirm/record it is guard-blocked
    // (dz=0.025/16=0.0015625 < 0.002), not silently skipped.
    // ------------------------------------------------------------------
    std::printf("\n--- FAMILY B: SPATIAL (WIDTH) REFINEMENT (h_eff=1/240, iters=10 fixed; only width mesh varies) ---\n");
    std::vector<RunResult> famB;
    famB.push_back(runCase("B0_w2_BASE", "spatial", 10, 2, 1.0f/60.0f, 4, 10, 250));
    famB.push_back(runCase("B1_w4", "spatial", 10, 4, 1.0f/60.0f, 4, 10, 250));
    famB.push_back(runCase("B2_w8", "spatial", 10, 8, 1.0f/60.0f, 4, 10, 250));
    famB.push_back(runCase("B3_w16_EXPECT_GUARD", "spatial", 10, 16, 1.0f/60.0f, 4, 10, 250));
    for (auto& r : famB) { printRow(r); allResults.push_back(r); }

    // ------------------------------------------------------------------
    // FAMILY C: ITERATION. mesh=10x2 fixed, h_eff fixed at 1/240
    // (dt=1/60, substeps=4), only iterationsPerSubstep varied.
    // ------------------------------------------------------------------
    std::printf("\n--- FAMILY C: SOLVER-ITERATION REFINEMENT (mesh=10x2, h_eff=1/240 fixed; only iterations vary) ---\n");
    std::vector<RunResult> famC;
    famC.push_back(runCase("C0_it10_BASE", "iteration", 10, 2, 1.0f/60.0f, 4, 10, 250));
    famC.push_back(runCase("C1_it20", "iteration", 10, 2, 1.0f/60.0f, 4, 20, 250));
    famC.push_back(runCase("C2_it40", "iteration", 10, 2, 1.0f/60.0f, 4, 40, 250));
    famC.push_back(runCase("C3_it80", "iteration", 10, 2, 1.0f/60.0f, 4, 80, 250));
    for (auto& r : famC) { printRow(r); allResults.push_back(r); }

    // ------------------------------------------------------------------
    // EQUILIBRIUM SPOT-CHECK at the finest config of each family (does
    // NOT repeat Phase 6A's already-established baseline frame-convergence
    // - only checks whether the NEW finer configurations are also settled
    // by frame 250, by comparing against 2x frame count).
    // ------------------------------------------------------------------
    std::printf("\n--- EQUILIBRIUM SPOT-CHECK (finest config per family, frames=250 vs frames=500) ---\n");
    RunResult eqA_2x = runCase("A3_sub8_f500", "equilibrium", 10, 2, 1.0f/60.0f, 8, 10, 500);
    printRow(eqA_2x);
    std::printf("    A3 (sub8) frame250 vs frame500: dAngle=%.5f deg, dB=%.5f uNm\n",
                std::fabs(famA[3].chordAngle_deg - eqA_2x.chordAngle_deg),
                std::fabs(famA[3].peirceB_uNm - eqA_2x.peirceB_uNm));
    allResults.push_back(eqA_2x);

    RunResult eqB_2x = runCase("B2_w8_f500", "equilibrium", 10, 8, 1.0f/60.0f, 4, 10, 500);
    printRow(eqB_2x);
    std::printf("    B2 (w8) frame250 vs frame500: dAngle=%.5f deg, dB=%.5f uNm\n",
                std::fabs(famB[2].chordAngle_deg - eqB_2x.chordAngle_deg),
                std::fabs(famB[2].peirceB_uNm - eqB_2x.peirceB_uNm));
    allResults.push_back(eqB_2x);

    RunResult eqC_2x = runCase("C3_it80_f500", "equilibrium", 10, 2, 1.0f/60.0f, 4, 80, 500);
    printRow(eqC_2x);
    std::printf("    C3 (it80) frame250 vs frame500: dAngle=%.5f deg, dB=%.5f uNm\n",
                std::fabs(famC[3].chordAngle_deg - eqC_2x.chordAngle_deg),
                std::fabs(famC[3].peirceB_uNm - eqC_2x.peirceB_uNm));
    allResults.push_back(eqC_2x);

    // ------------------------------------------------------------------
    // OBSERVED CONVERGENCE ORDER (r=2 throughout, per controlled family)
    // ------------------------------------------------------------------
    std::printf("\n--- OBSERVED CONVERGENCE ORDER (r=2) ---\n");
    auto reportOrder = [](const std::string& label, const std::vector<RunResult>& fam, int i0, int i1, int i2,
                           const char* qname, bool angle) {
        float Q0 = angle ? fam[i0].chordAngle_deg : fam[i0].peirceB_uNm;
        float Q1 = angle ? fam[i1].chordAngle_deg : fam[i1].peirceB_uNm;
        float Q2 = angle ? fam[i2].chordAngle_deg : fam[i2].peirceB_uNm;
        float p; std::string reason;
        if (!fam[i0].ok || !fam[i1].ok || !fam[i2].ok) {
            std::printf("  %-30s [%s]: observed order not identifiable - one or more configs FAILED\n", label.c_str(), qname);
            return;
        }
        bool valid = observedOrder(Q0, Q1, Q2, 2.0f, p, reason);
        if (valid) {
            std::printf("  %-30s [%s]: Q0=%.4f Q1=%.4f Q2=%.4f -> observed order p ~= %.4f\n",
                        label.c_str(), qname, Q0, Q1, Q2, p);
        } else {
            std::printf("  %-30s [%s]: Q0=%.4f Q1=%.4f Q2=%.4f -> observed order not identifiable from this sequence (%s)\n",
                        label.c_str(), qname, Q0, Q1, Q2, reason.c_str());
        }
    };

    reportOrder("Family A temporal (0,1,2)", famA, 0, 1, 2, "angle_deg", true);
    reportOrder("Family A temporal (0,1,2)", famA, 0, 1, 2, "B_uNm", false);
    reportOrder("Family A temporal (1,2,3)", famA, 1, 2, 3, "angle_deg", true);
    reportOrder("Family A temporal (1,2,3)", famA, 1, 2, 3, "B_uNm", false);
    reportOrder("Family B spatial (0,1,2)", famB, 0, 1, 2, "angle_deg", true);
    reportOrder("Family B spatial (0,1,2)", famB, 0, 1, 2, "B_uNm", false);
    reportOrder("Family C iteration (0,1,2)", famC, 0, 1, 2, "angle_deg", true);
    reportOrder("Family C iteration (0,1,2)", famC, 0, 1, 2, "B_uNm", false);
    reportOrder("Family C iteration (1,2,3)", famC, 1, 2, 3, "angle_deg", true);
    reportOrder("Family C iteration (1,2,3)", famC, 1, 2, 3, "B_uNm", false);

    // ------------------------------------------------------------------
    // WRITE MACHINE-READABLE ARTIFACTS (CSV + JSON)
    // ------------------------------------------------------------------
    std::ofstream csv("artifacts/phase6c_convergence_study.csv");
    csv << "configId,family,lengthSegments,widthSegments,dt,substeps,h_eff,itersPerSubstep,frameCount,chordAngle_deg,peirceB_uNm,runtimeMs,ok,failReason,guardTriggered\n";
    nlohmann::json jarr = nlohmann::json::array();
    for (const auto& r : allResults) {
        csv << r.configId << "," << r.family << "," << r.lengthSegments << "," << r.widthSegments << ","
            << r.dt << "," << r.substeps << "," << r.h_eff << "," << r.itersPerSubstep << "," << r.frameCount << ","
            << r.chordAngle_deg << "," << r.peirceB_uNm << "," << r.runtimeMs << "," << (r.ok ? "true" : "false") << ","
            << "\"" << r.failReason << "\"" << "," << (r.guardTriggered ? "true" : "false") << "\n";
        jarr.push_back({
            {"configId", r.configId}, {"family", r.family},
            {"lengthSegments", r.lengthSegments}, {"widthSegments", r.widthSegments},
            {"dt", r.dt}, {"substeps", r.substeps}, {"h_eff", r.h_eff},
            {"itersPerSubstep", r.itersPerSubstep}, {"frameCount", r.frameCount},
            {"chordAngle_deg", r.chordAngle_deg}, {"peirceB_uNm", r.peirceB_uNm},
            {"runtimeMs", r.runtimeMs}, {"ok", r.ok}, {"failReason", r.failReason},
            {"guardTriggered", r.guardTriggered}
        });
    }
    csv.close();
    std::ofstream jf("artifacts/phase6c_convergence_study.json");
    nlohmann::json root;
    root["study"] = "P1 Phase 6C Controlled Convergence-Order Study (diagnostic only)";
    root["results"] = jarr;
    jf << root.dump(2);
    jf.close();
    std::printf("\nWrote artifacts/phase6c_convergence_study.csv and .json\n");

    std::printf("\n================================================================================\n");
    std::printf("  DIAGNOSTIC STUDY COMPLETE. No production code modified. No thresholds changed.\n");
    std::printf("================================================================================\n");
    return 0;
}
