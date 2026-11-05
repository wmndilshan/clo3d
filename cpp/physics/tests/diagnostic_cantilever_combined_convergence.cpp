// ============================================================================
// P1 Phase 6B — Combined Cantilever Numerical Convergence Study (DIAGNOSTIC ONLY)
//
// NOT a test, NOT registered with CTest (see CMakeLists.txt), does not modify
// runCantileverBending(), calculatePeirceFlexuralRigidity(), or any production
// solver code. Only calls the existing, unmodified
// FabricCalibrationRunner::runCantileverBending kernel with jointly-varied
// (width mesh + temporal + iteration) parameters. Length segments are held
// fixed at 10 throughout, since Phase 6A established that length refinement
// at this 35mm specimen scale is blocked by the solver's own 2mm
// altitude-filter guard (dx < 0.002m -> FAIL) - not something this diagnostic
// works around.
// ============================================================================

#include "../FabricCalibrationBenchmarks.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <chrono>

using namespace clo3d;

struct RunResult {
    std::string label;
    int lengthSegments;
    int widthSegments;
    float dt;
    int substeps;
    int itersPerSubstep;
    int frameCount;
    float effectiveSubstepDt;
    float chordAngle_deg;
    float peirceB_uNm;
    float relErr_pct;
    double runtimeMs;
    bool ok;
};

static RunResult runCase(const std::string& label, int lengthSegments, int widthSegments,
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
    // damping (0.80) and enforceClampedRoot (true) unchanged from baseline.

    auto t0 = std::chrono::high_resolution_clock::now();
    CantileverBendingResult res = FabricCalibrationRunner::runCantileverBending(cfg);
    auto t1 = std::chrono::high_resolution_clock::now();

    RunResult r;
    r.label = label;
    r.lengthSegments = lengthSegments;
    r.widthSegments = widthSegments;
    r.dt = dt;
    r.substeps = substeps;
    r.itersPerSubstep = itersPerSubstep;
    r.frameCount = frameCount;
    r.effectiveSubstepDt = dt / static_cast<float>(substeps);
    r.ok = (res.status != BenchmarkStatus::FAIL);
    r.chordAngle_deg = res.chordAngle_deg;
    r.peirceB_uNm = res.peirceFlexuralRigidity_Nm * 1e6f;
    float inputB_uNm = 14.0f;
    r.relErr_pct = std::fabs(r.peirceB_uNm - inputB_uNm) / inputB_uNm * 100.0f;
    r.runtimeMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return r;
}

static void printRow(const RunResult& r, const RunResult* prev) {
    float angleDelta = prev ? std::fabs(r.chordAngle_deg - prev->chordAngle_deg) : 0.0f;
    float bDelta = prev ? std::fabs(r.peirceB_uNm - prev->peirceB_uNm) : 0.0f;
    float angleRelChangePct = (prev && std::fabs(prev->chordAngle_deg) > 1e-6f) ?
        (angleDelta / std::fabs(prev->chordAngle_deg) * 100.0f) : 0.0f;
    float bRelChangePct = (prev && std::fabs(prev->peirceB_uNm) > 1e-6f) ?
        (bDelta / std::fabs(prev->peirceB_uNm) * 100.0f) : 0.0f;

    std::printf("%-10s | w=%d dt=%.6f(1/%.1f) sub=%2d it=%2d f=%4d h_eff=%.6f | angle=%7.3f deg | B=%7.4f uNm | relErr(14uNm)=%6.2f%% | dAngle=%6.3f(%5.2f%%) | dB=%6.4f(%5.2f%%) | %6.1f ms | %s\n",
                r.label.c_str(), r.widthSegments, r.dt, 1.0f/r.dt, r.substeps, r.itersPerSubstep, r.frameCount, r.effectiveSubstepDt,
                r.chordAngle_deg, r.peirceB_uNm, r.relErr_pct, angleDelta, angleRelChangePct, bDelta, bRelChangePct,
                r.runtimeMs, r.ok ? "OK" : "FAIL");
}

int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("================================================================================\n");
    std::printf("  P1 PHASE 6B: COMBINED CANTILEVER CONVERGENCE STUDY (DIAGNOSTIC ONLY)\n");
    std::printf("  Length segments fixed at 10 throughout (2mm altitude filter blocks refinement).\n");
    std::printf("================================================================================\n\n");

    // Total simulated time held constant across levels (250/60 = 500/120 =
    // 750/180 = 1000/240 = 1500/360 s ~= 4.1667s) so refinement changes
    // resolution, not total settle duration (already shown converged in 6A).
    std::vector<RunResult> results;
    RunResult prev0 = runCase("Level0", 10, 2, 1.0f/60.0f, 4, 10, 250);
    printRow(prev0, nullptr);
    results.push_back(prev0);

    RunResult lvl1 = runCase("Level1", 10, 3, 1.0f/90.0f, 6, 15, 375);
    printRow(lvl1, &prev0);
    results.push_back(lvl1);

    RunResult lvl2 = runCase("Level2", 10, 4, 1.0f/120.0f, 8, 20, 500);
    printRow(lvl2, &lvl1);
    results.push_back(lvl2);

    RunResult lvl3 = runCase("Level3", 10, 6, 1.0f/180.0f, 12, 30, 750);
    printRow(lvl3, &lvl2);
    results.push_back(lvl3);

    RunResult lvl4 = runCase("Level4", 10, 8, 1.0f/240.0f, 16, 40, 1000);
    printRow(lvl4, &lvl3);
    results.push_back(lvl4);

    std::printf("\n--- Consistency check: is dt-halving+frames-doubling equivalent to substep-doubling alone? ---\n");
    RunResult substepOnly = runCase("SubOnly", 10, 2, 1.0f/60.0f, 8, 10, 250);
    RunResult dtOnly = runCase("dtOnly ", 10, 2, 1.0f/120.0f, 4, 10, 500);
    printRow(substepOnly, &prev0);
    printRow(dtOnly, &prev0);
    std::printf("  Both refine effective substep dt (h_eff = dt/substeps) from %.6f to %.6f identically.\n",
                prev0.effectiveSubstepDt, substepOnly.effectiveSubstepDt);
    std::printf("  SubOnly angle=%.4f vs dtOnly angle=%.4f (difference=%.6f deg) -> %s\n",
                substepOnly.chordAngle_deg, dtOnly.chordAngle_deg,
                std::fabs(substepOnly.chordAngle_deg - dtOnly.chordAngle_deg),
                (std::fabs(substepOnly.chordAngle_deg - dtOnly.chordAngle_deg) < 0.01f) ?
                    "CONFIRMED EQUIVALENT (not independent refinement axes)" : "NOT equivalent (unexpected)");

    std::printf("\n================================================================================\n");
    std::printf("  SUMMARY TABLE (relative changes vs previous level)\n");
    std::printf("================================================================================\n");
    for (size_t i = 0; i < results.size(); ++i) {
        printRow(results[i], i > 0 ? &results[i-1] : nullptr);
    }

    std::printf("\n================================================================================\n");
    std::printf("  DIAGNOSTIC STUDY COMPLETE. No production code modified. No thresholds changed.\n");
    std::printf("================================================================================\n");
    return 0;
}
