// ============================================================================
// P1 Phase 6D — Temporal/Iteration Non-Asymptotic Root-Cause Study (DIAGNOSTIC ONLY)
//
// NOT a test, NOT registered with CTest. Does not modify runCantileverBending,
// XPBDClothSolver::step(), XPBDConstraintSolver::solveDistance/solveBending,
// the 2mm altitude guard, or any production solver code. Sections A-C reuse
// the unmodified runCantileverBending kernel unchanged. Section D
// independently reimplements (does not alter) the exact same public
// step()-substep algorithm (gravity predict -> lambda reset -> Gauss-Seidel
// iteration loop -> velocity reconstruction), calling the same public static
// XPBDConstraintSolver::solveDistance/solveBending functions directly on a
// solver instance's public position/constraint arrays, purely to record
// per-iteration residual statistics that XPBDClothSolver::step() does not
// itself expose. This is read-only instrumentation, not a solver change -
// self-collision is skipped in the replica because selfCollisionEnabled is
// false for this benchmark (confirmed: resolveSelfCollisions() early-returns
// in that case in the production code, so omitting the call is behaviorally
// identical, not a deviation).
// ============================================================================

#include "../FabricCalibrationBenchmarks.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

using namespace clo3d;

// ----------------------------------------------------------------------
// Section A/B/C: reuse runCantileverBending unmodified, extended families
// ----------------------------------------------------------------------
struct RunResult {
    std::string configId;
    int widthSegments, substeps, itersPerSubstep, frameCount;
    float dt, h_eff;
    float chordAngle_deg, peirceB_uNm;
    double runtimeMs;
    bool ok;
    int totalConstraintSweepsPerFrame; // substeps * itersPerSubstep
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
    cfg.solver.dt = dt;
    cfg.solver.substeps = substeps;
    cfg.solver.iterationsPerSubstep = itersPerSubstep;
    cfg.solver.frameCount = frameCount;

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
    r.totalConstraintSweepsPerFrame = substeps * itersPerSubstep;
    return r;
}

static void printRun(const RunResult& r) {
    std::printf("  %-16s | sub=%2d it=%3d h_eff=1/%.1f sweeps/frame=%4d | angle=%8.4f deg | B=%9.5f uNm | %8.1f ms | %s\n",
                r.configId.c_str(), r.substeps, r.itersPerSubstep, 1.0f/r.h_eff, r.totalConstraintSweepsPerFrame,
                r.chordAngle_deg, r.peirceB_uNm, r.runtimeMs, r.ok ? "OK" : "FAIL");
}

// ----------------------------------------------------------------------
// Section D: instrumented replica of the step() substep/iteration loop,
// for the LAST N frames only (solver first advanced normally via the
// public step() for frameCount-N frames to reach the same near-equilibrium
// state runCantileverBending would reach).
// ----------------------------------------------------------------------
struct IterResidual {
    int frame, substep, iter;
    float maxDistErr, meanDistErr, maxBendErr, meanBendErr;
};

static void instrumentedTrace(int widthSegments, int substeps, int itersPerSubstep,
                               int totalFrames, int instrumentLastNFrames,
                               std::vector<IterResidual>& outTrace,
                               float& outFinalAngle, float& outFinalB,
                               int& outBendingConstraintCount, int& outMaxPossibleInteriorEdges,
                               float& outMinAltitude, float& outMaxAltitude) {
    SpecimenGeometry geo;
    geo.length_m = 0.035f; geo.width_m = 0.025f;
    geo.lengthSegments = 10; geo.widthSegments = widthSegments;
    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(geo);

    XPBDClothSolver solver;
    solver.initFromPhysicalProperties(mesh, 0.225f, 650.0f, 1.4e-5f);
    solver.selfCollisionEnabled = false; // confirmed no-op path either way (see file header)
    solver.gravity = Vec3(0.0f, -9.81f, 0.0f);
    solver.substeps = substeps;
    solver.iterationsPerSubstep = itersPerSubstep;

    int nx = geo.lengthSegments + 1;
    int nz = geo.widthSegments + 1;
    int clampedCols = 2;
    for (int iz = 0; iz < nz; ++iz)
        for (int ix = 0; ix < clampedCols; ++ix)
            solver.pin(static_cast<uint32_t>(iz * nx + ix));

    outBendingConstraintCount = static_cast<int>(solver.bendingConstraints.size());
    // Max possible interior (2-triangle-shared) edges for this grid topology:
    // interior edges are those NOT on the mesh boundary. For an nx*nz grid
    // triangulated 2 tris/quad, total unique edges = horizontal + vertical +
    // diagonal; here we just report the constructed count vs a reference
    // upper bound (all shared edges regardless of altitude) obtained by
    // re-deriving via mesh topology directly is out of scope for this
    // diagnostic - we report constructed count and altitude range instead,
    // which directly answers "did any edges get filtered".
    outMaxPossibleInteriorEdges = -1; // not computed; see altitude range instead
    outMinAltitude = 1e9f; outMaxAltitude = -1e9f;
    // Recompute altitude range for ALL interior edges (including any that
    // would be filtered) by re-deriving the same geometry the production
    // altitude check uses, read-only, matching XPBDClothSolver's own formula
    // exactly (glm::cross(...)/eLen), without altering solver state.
    {
        struct EdgeKey { uint32_t a, b; bool operator<(const EdgeKey& o) const { if (a!=o.a) return a<o.a; return b<o.b; } };
        struct EdgeInfo { std::vector<uint32_t> opp; };
        std::map<EdgeKey, EdgeInfo> edgeMap;
        auto addEdge = [&](uint32_t v0, uint32_t v1, uint32_t opp) {
            EdgeKey k{std::min(v0,v1), std::max(v0,v1)};
            edgeMap[k].opp.push_back(opp);
        };
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            uint32_t i0=mesh.indices[i], i1=mesh.indices[i+1], i2=mesh.indices[i+2];
            addEdge(i0,i1,i2); addEdge(i1,i2,i0); addEdge(i2,i0,i1);
        }
        int interiorCount = 0;
        for (const auto& [key, info] : edgeMap) {
            if (info.opp.size() != 2) continue;
            interiorCount++;
            Vec3 e = mesh.vertices[key.b] - mesh.vertices[key.a];
            float eLen = glm::length(e);
            Vec3 n1 = glm::cross(e, mesh.vertices[info.opp[0]] - mesh.vertices[key.a]);
            Vec3 n2 = glm::cross(mesh.vertices[info.opp[1]] - mesh.vertices[key.a], e);
            float alt1 = glm::length(n1) / (eLen + 1e-9f);
            float alt2 = glm::length(n2) / (eLen + 1e-9f);
            outMinAltitude = std::min({outMinAltitude, alt1, alt2});
            outMaxAltitude = std::max({outMaxAltitude, alt1, alt2});
        }
        outMaxPossibleInteriorEdges = interiorCount;
    }

    int normalFrames = totalFrames - instrumentLastNFrames;
    for (int f = 0; f < normalFrames; ++f) {
        solver.step(1.0f / 60.0f);
        for (auto& v : solver.velocities) v *= 0.80f;
    }

    float h = (1.0f / 60.0f) / static_cast<float>(substeps);
    for (int f = normalFrames; f < totalFrames; ++f) {
        for (int s = 0; s < substeps; ++s) {
            for (size_t i = 0; i < solver.positions.size(); ++i) {
                if (solver.invMass[i] <= 0.0f) { solver.prevPositions[i] = solver.positions[i]; continue; }
                solver.prevPositions[i] = solver.positions[i];
                solver.velocities[i] += solver.gravity * h;
                solver.positions[i] += solver.velocities[i] * h;
            }
            for (auto& c : solver.distanceConstraints) c.lambda = 0.0f;
            for (auto& c : solver.bendingConstraints) c.lambda = 0.0f;

            for (int iter = 0; iter < itersPerSubstep; ++iter) {
                for (auto& c : solver.distanceConstraints)
                    XPBDConstraintSolver::solveDistance(c, solver.positions, solver.invMass, h,
                                                         &solver.warpTensileCurve, &solver.weftTensileCurve);
                for (auto& c : solver.bendingConstraints)
                    XPBDConstraintSolver::solveBending(c, solver.positions, solver.invMass, h);

                // Read-only residual measurement AFTER this iteration's sweep.
                float maxD=0, sumD=0; int nD=0;
                for (const auto& c : solver.distanceConstraints) {
                    float dist = glm::length(solver.positions[c.p1] - solver.positions[c.p2]);
                    float err = std::fabs(dist - c.restLength);
                    maxD = std::max(maxD, err); sumD += err; nD++;
                }
                float maxB=0, sumB=0; int nB=0;
                for (const auto& c : solver.bendingConstraints) {
                    float ang = XPBDConstraintSolver::dihedralAngle(
                        solver.positions[c.p1], solver.positions[c.p2], solver.positions[c.p3], solver.positions[c.p4]);
                    float err = std::fabs(ang - c.restAngle);
                    maxB = std::max(maxB, err); sumB += err; nB++;
                }
                outTrace.push_back({f, s, iter, maxD, nD>0?sumD/nD:0.0f, maxB, nB>0?sumB/nB:0.0f});
            }

            for (size_t i = 0; i < solver.positions.size(); ++i) {
                if (solver.invMass[i] <= 0.0f) continue;
                solver.velocities[i] = (solver.positions[i] - solver.prevPositions[i]) / h;
            }
        }
        for (auto& v : solver.velocities) v *= 0.80f;
    }

    // Final angle/B, matching runCantileverBending's own measurement exactly.
    float sumTipY=0, sumTipX=0;
    for (int iz = 0; iz < nz; ++iz) {
        uint32_t idx = static_cast<uint32_t>(iz*nx + (nx-1));
        sumTipY += solver.positions[idx].y; sumTipX += solver.positions[idx].x;
    }
    float tipX = sumTipX/nz, tipDefl = -(sumTipY/nz);
    float dx = geo.length_m/geo.lengthSegments;
    float clampedLength = (clampedCols-1)*dx;
    float span = tipX - clampedLength;
    outFinalAngle = (span > 1e-6f) ? std::atan2(tipDefl, span)*(180.0f/3.14159265358979323846f) : 0.0f;
    outFinalB = FabricCalibrationRunner::calculatePeirceFlexuralRigidity(0.035f - clampedLength, outFinalAngle, 0.225f) * 1e6f;
}

int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("================================================================================\n");
    std::printf("  P1 PHASE 6D: TEMPORAL/ITERATION NON-ASYMPTOTIC ROOT-CAUSE STUDY (DIAGNOSTIC)\n");
    std::printf("================================================================================\n\n");

    nlohmann::json root;

    // ---------------- Section 6: extended temporal (substeps 1..32) ----------------
    std::printf("--- SECTION 6: EXTENDED TEMPORAL FAMILY (dt=1/60, frames=250, it=10 fixed) ---\n");
    std::vector<RunResult> temporal;
    int subVals[] = {1,2,4,8,16,32};
    for (int sub : subVals) {
        auto r = runCase("sub" + std::to_string(sub), 2, 1.0f/60.0f, sub, 10, 250);
        printRun(r);
        temporal.push_back(r);
    }

    // ---------------- Section 7: matched constraint-sweep work ----------------
    std::printf("\n--- SECTION 7: SUBSTEP-VS-ITERATION-WORK MATCHED COMPARISON ---\n");
    std::vector<RunResult> matched;
    matched.push_back(runCase("A_sub4_it10_w40", 2, 1.0f/60.0f, 4, 10, 250));
    matched.push_back(runCase("B_sub8_it5_w40",  2, 1.0f/60.0f, 8, 5, 250));
    matched.push_back(runCase("A2_sub8_it10_w80", 2, 1.0f/60.0f, 8, 10, 250));
    matched.push_back(runCase("B2_sub16_it5_w80", 2, 1.0f/60.0f, 16, 5, 250));
    for (auto& r : matched) printRun(r);
    std::printf("  A(sub4,it10,w=40) vs B(sub8,it5,w=40): same total sweeps/frame, different h_eff -> ");
    std::printf("dAngle=%.4f deg, dB=%.5f uNm (isolates h_eff effect at matched total work)\n",
                std::fabs(matched[0].chordAngle_deg-matched[1].chordAngle_deg), std::fabs(matched[0].peirceB_uNm-matched[1].peirceB_uNm));
    std::printf("  A2(sub8,it10,w=80) vs B2(sub16,it5,w=80): same total sweeps/frame, different h_eff -> ");
    std::printf("dAngle=%.4f deg, dB=%.5f uNm\n",
                std::fabs(matched[2].chordAngle_deg-matched[3].chordAngle_deg), std::fabs(matched[2].peirceB_uNm-matched[3].peirceB_uNm));

    // ---------------- Section 8: extended iteration (10..160) ----------------
    std::printf("\n--- SECTION 8: EXTENDED ITERATION FAMILY (sub=4, dt=1/60, frames=250 fixed) ---\n");
    std::vector<RunResult> iterFam;
    int itVals[] = {10,20,40,80,160};
    for (int it : itVals) {
        auto r = runCase("it" + std::to_string(it), 2, 1.0f/60.0f, 4, it, 250);
        printRun(r);
        iterFam.push_back(r);
    }

    // ---------------- Section 9: constraint-level residual trace ----------------
    std::printf("\n--- SECTION 9: PER-ITERATION RESIDUAL TRACE (last frame, baseline sub=4 it=10, and it=80) ---\n");
    std::vector<IterResidual> trace10, trace80;
    float fa10, fb10, fa80, fb80;
    int bc10, bc80, maxEdges10, maxEdges80;
    float minAlt10, maxAlt10, minAlt80, maxAlt80;
    instrumentedTrace(2, 4, 10, 250, 1, trace10, fa10, fb10, bc10, maxEdges10, minAlt10, maxAlt10);
    instrumentedTrace(2, 4, 80, 250, 1, trace80, fa80, fb80, bc80, maxEdges80, minAlt80, maxAlt80);
    std::printf("  [it=10] last-frame trace (substep 0 shown, all iterations):\n");
    for (const auto& t : trace10) if (t.substep == 0)
        std::printf("    iter=%2d maxDistErr=%.6f meanDistErr=%.6f maxBendErr(rad)=%.6f meanBendErr(rad)=%.6f\n",
                    t.iter, t.maxDistErr, t.meanDistErr, t.maxBendErr, t.meanBendErr);
    std::printf("  [it=80] last-frame trace (substep 0, iterations 0,10,20,...,79):\n");
    for (const auto& t : trace80) if (t.substep == 0 && (t.iter % 10 == 0 || t.iter == 79))
        std::printf("    iter=%2d maxDistErr=%.6f meanDistErr=%.6f maxBendErr(rad)=%.6f meanBendErr(rad)=%.6f\n",
                    t.iter, t.maxDistErr, t.meanDistErr, t.maxBendErr, t.meanBendErr);
    std::printf("  Reconstructed final angle: it=10 -> %.4f deg, it=80 -> %.4f deg (cf. runCantileverBending: %.4f / %.4f)\n",
                fa10, fa80, iterFam[0].chordAngle_deg, iterFam[3].chordAngle_deg);

    // ---------------- Section 10: constraint activation across mesh resolutions ----------------
    std::printf("\n--- SECTION 10: CONSTRAINT ACTIVATION / ALTITUDE STATS ACROSS WIDTH REFINEMENT ---\n");
    for (int w : {2,4,8}) {
        std::vector<IterResidual> dummy; float fa, fb; int bc, maxE; float minA, maxA;
        instrumentedTrace(w, 4, 10, 5, 1, dummy, fa, fb, bc, maxE, minA, maxA); // short run, only need topology stats
        std::printf("  width=%2d: interior edges=%3d, bending constraints constructed=%3d (filtered=%d), minAltitude=%.6f m, maxAltitude=%.6f m, 2mm guard margin=%.6f m\n",
                    w, maxE, bc, maxE-bc, minA, maxA, minA - 0.002f);
    }

    // ---------------- Section 11/12: damping sensitivity (diagnostic only) ----------------
    std::printf("\n--- SECTION 12: DAMPING SENSITIVITY (diagnostic only; production damping=0.80 unchanged) ---\n");
    {
        // Manual replica with damping=0.80 (matches production) vs damping=0.0,
        // at the baseline sub=4/it=10 configuration, 250 frames.
        auto runWithDamping = [](float damping) -> std::pair<float,float> {
            SpecimenGeometry geo; geo.length_m=0.035f; geo.width_m=0.025f; geo.lengthSegments=10; geo.widthSegments=2;
            GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(geo);
            XPBDClothSolver solver;
            solver.initFromPhysicalProperties(mesh, 0.225f, 650.0f, 1.4e-5f);
            solver.selfCollisionEnabled = false;
            solver.gravity = Vec3(0.0f, -9.81f, 0.0f);
            solver.substeps = 4; solver.iterationsPerSubstep = 10;
            int nx = 11, nz = 3;
            for (int iz=0; iz<nz; ++iz) for (int ix=0; ix<2; ++ix) solver.pin(static_cast<uint32_t>(iz*nx+ix));
            for (int f = 0; f < 250; ++f) {
                solver.step(1.0f/60.0f);
                for (auto& v : solver.velocities) v *= damping;
            }
            float sumTipY=0, sumTipX=0;
            for (int iz=0; iz<nz; ++iz) { uint32_t idx=static_cast<uint32_t>(iz*nx+10); sumTipY+=solver.positions[idx].y; sumTipX+=solver.positions[idx].x; }
            float tipX=sumTipX/nz, tipDefl=-(sumTipY/nz);
            float span = tipX - 0.0035f;
            float angle = (span>1e-6f) ? std::atan2(tipDefl,span)*(180.0f/3.14159265358979323846f) : 0.0f;
            float B = FabricCalibrationRunner::calculatePeirceFlexuralRigidity(0.0315f, angle, 0.225f) * 1e6f;
            return {angle, B};
        };
        auto [angleProd, bProd] = runWithDamping(0.80f);
        auto [angleZero, bZero] = runWithDamping(0.0f);
        std::printf("  damping=0.80 (production): angle=%.4f deg, B=%.5f uNm\n", angleProd, bProd);
        std::printf("  damping=0.00 (diagnostic-only, NOT production): angle=%.4f deg, B=%.5f uNm\n", angleZero, bZero);
        std::printf("  difference: dAngle=%.4f deg, dB=%.5f uNm\n", std::fabs(angleProd-angleZero), std::fabs(bProd-bZero));
    }

    std::printf("\n================================================================================\n");
    std::printf("  DIAGNOSTIC STUDY COMPLETE. No production code modified. No thresholds changed.\n");
    std::printf("================================================================================\n");
    return 0;
}
