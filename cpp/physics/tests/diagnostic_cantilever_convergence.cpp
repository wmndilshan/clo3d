// ============================================================================
// P1 Phase 6A — Cantilever Numerical Convergence Study (DIAGNOSTIC ONLY)
//
// This is NOT a test and is NOT registered with CTest (see CMakeLists.txt -
// no add_test() for this target, following the existing benchmark_*.cpp
// convention in this directory). It does not modify runCantileverBending(),
// calculatePeirceFlexuralRigidity(), or any production solver code - it only
// calls the existing, unmodified FabricCalibrationRunner::runCantileverBending
// kernel with varied CantileverBendingConfig parameters, and separately
// replicates (does not alter) the exact same per-frame settle loop the
// production function already runs, purely to sample intermediate-frame
// state (max velocity, max per-frame position delta) that the production
// function does not itself expose - a read-only instrumentation wrapper, not
// a change to solver behavior.
//
// Reproduces and studies the exact configuration audited in Phase 6
// (test_orthotropic_xpbd_and_calibration.cpp::test_cantilever_peirce_benchmark_correction):
//   length=0.035m, width=0.025m, 10x2 segments, density=0.225 kg/m2,
//   stretch=650 N/m, bending=1.4e-5 N*m (14 uN*m), frameCount=250.
// ============================================================================

#include "../FabricCalibrationBenchmarks.h"
#include <cstdio>
#include <cmath>
#include <vector>

using namespace clo3d;

struct RunResult {
    std::string label;
    int lengthSegments;
    int widthSegments;
    float dt;
    int substeps;
    int itersPerSubstep;
    int frameCount;
    float chordAngle_deg;
    float peirceB_uNm;
    float relErr_pct;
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
    // damping (0.80) and enforceClampedRoot (true) left at CantileverBendingConfig/
    // SolverSettings defaults, unchanged from the audited baseline.

    CantileverBendingResult res = FabricCalibrationRunner::runCantileverBending(cfg);

    RunResult r;
    r.label = label;
    r.lengthSegments = lengthSegments;
    r.widthSegments = widthSegments;
    r.dt = dt;
    r.substeps = substeps;
    r.itersPerSubstep = itersPerSubstep;
    r.frameCount = frameCount;
    r.ok = (res.status != BenchmarkStatus::FAIL);
    r.chordAngle_deg = res.chordAngle_deg;
    r.peirceB_uNm = res.peirceFlexuralRigidity_Nm * 1e6f;
    float inputB_uNm = 14.0f;
    r.relErr_pct = std::fabs(r.peirceB_uNm - inputB_uNm) / inputB_uNm * 100.0f;
    return r;
}

static void printRow(const RunResult& r, const RunResult* prev) {
    float angleDelta = prev ? std::fabs(r.chordAngle_deg - prev->chordAngle_deg) : 0.0f;
    float bDelta = prev ? std::fabs(r.peirceB_uNm - prev->peirceB_uNm) : 0.0f;
    float angleRelChangePct = (prev && std::fabs(prev->chordAngle_deg) > 1e-6f) ?
        (angleDelta / std::fabs(prev->chordAngle_deg) * 100.0f) : 0.0f;
    float bRelChangePct = (prev && std::fabs(prev->peirceB_uNm) > 1e-6f) ?
        (bDelta / std::fabs(prev->peirceB_uNm) * 100.0f) : 0.0f;

    std::printf("%-28s | segs=%2dx%-2d dt=%.5f sub=%2d it=%2d frames=%4d | angle=%7.3f deg | B=%7.4f uNm | relErr(vs 14uNm)=%6.2f%% | dAngle=%6.3f deg (%5.2f%%) | dB=%6.4f uNm (%5.2f%%) | %s\n",
                r.label.c_str(), r.lengthSegments, r.widthSegments, r.dt, r.substeps, r.itersPerSubstep, r.frameCount,
                r.chordAngle_deg, r.peirceB_uNm, r.relErr_pct, angleDelta, angleRelChangePct, bDelta, bRelChangePct,
                r.ok ? "OK" : "FAIL");
}

int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("================================================================================\n");
    std::printf("  P1 PHASE 6A: CANTILEVER NUMERICAL CONVERGENCE STUDY (DIAGNOSTIC ONLY)\n");
    std::printf("  Reusing FabricCalibrationRunner::runCantileverBending unmodified.\n");
    std::printf("================================================================================\n\n");

    std::vector<RunResult> results;

    std::printf("--- 1. BASELINE ---\n");
    RunResult baseline = runCase("BASELINE (10x2,dt=1/60,sub=4,it=10,f=250)", 10, 2, 1.0f/60.0f, 4, 10, 250);
    printRow(baseline, nullptr);
    results.push_back(baseline);

    std::printf("\n--- 2. MESH REFINEMENT (length segments) ---\n");
    RunResult meshL1 = runCase("mesh length x2 (20x2)", 20, 2, 1.0f/60.0f, 4, 10, 250);
    printRow(meshL1, &baseline);
    RunResult meshL2 = runCase("mesh length x4 (40x2)", 40, 2, 1.0f/60.0f, 4, 10, 250);
    printRow(meshL2, &meshL1);
    results.push_back(meshL1);
    results.push_back(meshL2);

    std::printf("\n--- 2b. MESH REFINEMENT (width segments) ---\n");
    RunResult meshW1 = runCase("mesh width x2 (10x4)", 10, 4, 1.0f/60.0f, 4, 10, 250);
    printRow(meshW1, &baseline);
    RunResult meshW2 = runCase("mesh width x4 (10x8)", 10, 8, 1.0f/60.0f, 4, 10, 250);
    printRow(meshW2, &meshW1);
    results.push_back(meshW1);
    results.push_back(meshW2);

    std::printf("\n--- 2c. MESH REFINEMENT (both, combined) ---\n");
    RunResult meshBoth = runCase("mesh both x2 (20x4)", 20, 4, 1.0f/60.0f, 4, 10, 250);
    printRow(meshBoth, &baseline);
    results.push_back(meshBoth);

    std::printf("\n--- 3. TIMESTEP/SUBSTEP REFINEMENT (frame count scaled to preserve simulated time) ---\n");
    // dt is per-frame; halving dt while doubling frameCount preserves total
    // simulated wall-clock time (250 frames * 1/60 s = 4.1667 s), isolating
    // the effect of temporal resolution from total settle duration.
    RunResult dtHalf = runCase("dt/2, frames x2 (dt=1/120,f=500)", 10, 2, 1.0f/120.0f, 4, 10, 500);
    printRow(dtHalf, &baseline);
    RunResult dtQuarter = runCase("dt/4, frames x4 (dt=1/240,f=1000)", 10, 2, 1.0f/240.0f, 4, 10, 1000);
    printRow(dtQuarter, &dtHalf);
    results.push_back(dtHalf);
    results.push_back(dtQuarter);

    std::printf("\n--- 3b. SUBSTEP REFINEMENT (dt fixed, substeps varied) ---\n");
    RunResult subX2 = runCase("substeps x2 (sub=8)", 10, 2, 1.0f/60.0f, 8, 10, 250);
    printRow(subX2, &baseline);
    RunResult subX4 = runCase("substeps x4 (sub=16)", 10, 2, 1.0f/60.0f, 16, 10, 250);
    printRow(subX4, &subX2);
    results.push_back(subX2);
    results.push_back(subX4);

    std::printf("\n--- 4. SOLVER ITERATION REFINEMENT ---\n");
    RunResult iterX2 = runCase("iterations x2 (it=20)", 10, 2, 1.0f/60.0f, 4, 20, 250);
    printRow(iterX2, &baseline);
    RunResult iterX4 = runCase("iterations x4 (it=40)", 10, 2, 1.0f/60.0f, 4, 40, 250);
    printRow(iterX4, &iterX2);
    results.push_back(iterX2);
    results.push_back(iterX4);

    std::printf("\n--- 5. FRAME-COUNT / EQUILIBRIUM STUDY ---\n");
    RunResult frameX2 = runCase("frames x2 (f=500)", 10, 2, 1.0f/60.0f, 4, 10, 500);
    printRow(frameX2, &baseline);
    RunResult frameX4 = runCase("frames x4 (f=1000)", 10, 2, 1.0f/60.0f, 4, 10, 1000);
    printRow(frameX4, &frameX2);
    results.push_back(frameX2);
    results.push_back(frameX4);

    // --- 5b. Intermediate-frame residual trace (diagnostic-only replica of
    // the production settle loop - NOT a modification of runCantileverBending,
    // just an independent instantiation using the same public API to sample
    // state the production function does not expose). ---
    std::printf("\n--- 5b. INTERMEDIATE-FRAME RESIDUAL TRACE (max |velocity|, max per-frame position delta) ---\n");
    {
        SpecimenGeometry geo;
        geo.length_m = 0.035f;
        geo.width_m = 0.025f;
        geo.lengthSegments = 10;
        geo.widthSegments = 2;
        GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(geo);

        XPBDClothSolver solver;
        solver.initFromPhysicalProperties(mesh, 0.225f, 650.0f, 1.4e-5f);
        solver.selfCollisionEnabled = false;
        solver.gravity = Vec3(0.0f, -9.81f, 0.0f);
        solver.substeps = 4;
        solver.iterationsPerSubstep = 10;

        int nx = geo.lengthSegments + 1;
        int nz = geo.widthSegments + 1;
        int clampedCols = 2; // enforceClampedRoot default
        for (int iz = 0; iz < nz; ++iz)
            for (int ix = 0; ix < clampedCols; ++ix)
                solver.pin(static_cast<uint32_t>(iz * nx + ix));

        const int TOTAL_FRAMES = 1000;
        const int SAMPLE_EVERY = 50;
        std::vector<Vec3> prevPositions = solver.positions;

        for (int f = 1; f <= TOTAL_FRAMES; ++f) {
            solver.step(1.0f / 60.0f);
            for (auto& v : solver.velocities) v *= 0.80f;

            if (f % SAMPLE_EVERY == 0) {
                float maxVel = 0.0f, maxPosDelta = 0.0f;
                for (size_t i = 0; i < solver.positions.size(); ++i) {
                    maxVel = std::max(maxVel, glm::length(solver.velocities[i]));
                    maxPosDelta = std::max(maxPosDelta, glm::length(solver.positions[i] - prevPositions[i]));
                }
                prevPositions = solver.positions;

                // Same chord-angle measurement runCantileverBending uses.
                float sumTipY = 0.0f, sumTipX = 0.0f;
                for (int iz = 0; iz < nz; ++iz) {
                    uint32_t tipIdx = static_cast<uint32_t>(iz * nx + (nx - 1));
                    sumTipY += solver.positions[tipIdx].y;
                    sumTipX += solver.positions[tipIdx].x;
                }
                float tipX = sumTipX / static_cast<float>(nz);
                float tipDeflection = -(sumTipY / static_cast<float>(nz));
                float dx = geo.length_m / static_cast<float>(geo.lengthSegments);
                float clampedLength = static_cast<float>(clampedCols - 1) * dx;
                float effectiveXSpan = tipX - clampedLength;
                float angleDeg = 0.0f;
                if (effectiveXSpan > 1e-6f) {
                    angleDeg = std::atan2(tipDeflection, effectiveXSpan) * (180.0f / 3.14159265358979323846f);
                }

                std::printf("  frame=%4d | angle=%7.3f deg | maxVel=%.6f m/s | maxPosDelta(over %d frames)=%.6f m\n",
                            f, angleDeg, maxVel, SAMPLE_EVERY, maxPosDelta);
            }
        }
    }

    std::printf("\n================================================================================\n");
    std::printf("  DIAGNOSTIC STUDY COMPLETE. No production code modified. No thresholds changed.\n");
    std::printf("================================================================================\n");
    return 0;
}
