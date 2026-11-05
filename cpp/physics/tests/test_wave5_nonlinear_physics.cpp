// ============================================================================
// Wave 5 Test Suite: Nonlinear Fabric Mechanics, GPU Parity & Lab Readiness
//
// Rewritten against the current API (P1 forensic-audit remediation): the
// previous version of this file referenced members that never existed on
// the current classes (FabricTensileCurve::specimen_id/direction/validate/
// evaluateSecantModulus/evaluateTangentModulus, XPBDClothSolver::
// DistanceConstraint/EdgeOrientation/stretchStiffness/setTensileCurves,
// StripTensileConfig::warpTensileCurve) and did not compile against this
// source tree at all. Every call below was checked against the actual
// declarations in FabricTensileCurve.h, XPBDClothSolver.h, XPBDConstraints.h,
// FabricCalibrationBenchmarks.h, GPUXPBDClothSolver.h and FabricCalibration-
// Optimizer.h before being written.
//
// Tests:
// 1.  Nonlinear curve evaluation, knot interpolation & terminal extrapolation
// 2.  Compression slack and invalid-input sanitization
// 3.  Smoothness and continuity of secant stiffness across knots
// 4.  Independent warp and weft nonlinear response
// 5.  Linear / isotropic backward compatibility
// 6.  Actual CPU/GPU nonlinear parity execution with explicit error reporting
// 7.  Mesh refinement consistency and numerical stability
// 8.  Primary laboratory provenance and physical-validation gates rejection
// 9.  Benchmark geometry, units, and Peirce calculation consistency
// 10. Shear/tensile coupling of the diagonal "shear" constraint, measured
//     directly (see cpp/physics/FabricCalibrationBenchmarks.h::runBiasExtension
//     docstring and the P1 audit's independent shear-coupling derivation:
//     this benchmark is a rotated uniaxial pull, not a decoupled shear
//     measurement, and the test below verifies that honestly rather than
//     asserting the diagonal spring "identifies shear").
// ============================================================================

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>

#include "../FabricTensileCurve.h"
#include "../FabricMeasurementData.h"
#include "../FabricCalibrationBenchmarks.h"
#include "../FabricCalibrationOptimizer.h"
#include "../FabricCalibrationReadiness.h"
#include "../XPBDClothSolver.h"
#include "../GPUXPBDClothSolver.h"
#include "core/TestCheck.h"

#include <cstdio>
#include <cmath>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <iostream>

using namespace clo3d;

#ifndef CLO3D_DATA_DIR
#define CLO3D_DATA_DIR "data"
#endif

#ifndef CLO3D_SHADER_DIR
#define CLO3D_SHADER_DIR "cpp/shaders"
#endif

static std::string getDataFilePath(const std::string& filename) {
    std::string p1 = std::string(CLO3D_DATA_DIR) + "/fabrics/" + filename;
    std::ifstream f1(p1);
    if (f1.is_open()) return p1;

    std::string p2 = "d:/clo3d/data/fabrics/" + filename;
    std::ifstream f2(p2);
    if (f2.is_open()) return p2;

    std::string p3 = "../../data/fabrics/" + filename;
    std::ifstream f3(p3);
    if (f3.is_open()) return p3;

    return p1;
}

// ============================================================================
// 1. Nonlinear Curve Evaluation, Knot Interpolation & Terminal Extrapolation
// ============================================================================
static void test_nonlinear_curve_evaluation_and_extrapolation() {
    FabricTensileCurve curve;
    curve.name = "TEST_SPECIMEN_01_warp";
    curve.knots = {
        {0.0f, 0.0f},
        {0.05f, 50.0f},    // initial slope E0 = 1000 N/m
        {0.15f, 300.0f},   // segment slope = 2500 N/m
        {0.25f, 900.0f}    // terminal slope = 6000 N/m
    };

    CLO3D_CHECK(curve.validateAndSanitize());

    // Exact knot evaluation
    CLO3D_CHECK(std::fabs(curve.evaluateTension(0.0f) - 0.0f) < 1e-5f);
    CLO3D_CHECK(std::fabs(curve.evaluateTension(0.05f) - 50.0f) < 1e-5f);
    CLO3D_CHECK(std::fabs(curve.evaluateTension(0.15f) - 300.0f) < 1e-5f);
    CLO3D_CHECK(std::fabs(curve.evaluateTension(0.25f) - 900.0f) < 1e-5f);

    // Interior piecewise linear interpolation at eps = 0.10 (midway between 0.05 and 0.15)
    // T = 50 + 0.5 * (300 - 50) = 175 N/m
    float t_mid = curve.evaluateTension(0.10f);
    CLO3D_CHECK(std::fabs(t_mid - 175.0f) < 1e-4f);

    // Secant stiffness K_sec = T(eps)/eps = 175 / 0.10 = 1750 N/m
    float k_sec_mid = curve.evaluateSecantStiffness(0.10f);
    CLO3D_CHECK(std::fabs(k_sec_mid - 1750.0f) < 1e-3f);

    // Independent tangent-stiffness check via central finite difference on evaluateTension
    // (the production class only implements/uses secant stiffness in the solver -
    // see FabricTensileCurve.h header comment - so this is a test-local numerical
    // check, not a call into a nonexistent evaluateTangentModulus() API).
    const float h = 1e-5f;
    float tangentAt10 = (curve.evaluateTension(0.10f + h) - curve.evaluateTension(0.10f - h)) / (2.0f * h);
    CLO3D_CHECK(std::fabs(tangentAt10 - 2500.0f) < 1.0f);

    // Terminal extrapolation at eps = 0.35 (> 0.25)
    // Terminal slope = (900 - 300) / (0.25 - 0.15) = 6000 N/m
    // T(0.35) = 900 + 6000 * (0.35 - 0.25) = 1500 N/m
    float t_extrap = curve.evaluateTension(0.35f);
    CLO3D_CHECK(std::fabs(t_extrap - 1500.0f) < 1e-3f);
    float k_sec_extrap = curve.evaluateSecantStiffness(0.35f);
    CLO3D_CHECK(std::fabs(k_sec_extrap - (1500.0f / 0.35f)) < 1e-3f);

    // Near-zero strain limit: K_sec -> E0 = 1000 N/m
    float k_sec_zero = curve.evaluateSecantStiffness(1e-7f);
    CLO3D_CHECK(std::fabs(k_sec_zero - 1000.0f) < 1.0f);

    std::printf("PASS: test_nonlinear_curve_evaluation_and_extrapolation\n");
}

// ============================================================================
// 2. Compression Slack and Invalid-Input Sanitization
// ============================================================================
static void test_compression_slack_and_sanitization() {
    FabricTensileCurve curve;
    curve.knots = {
        {0.0f, 0.0f},
        {0.05f, 50.0f},
        {0.15f, 300.0f}
    };
    CLO3D_CHECK(curve.validateAndSanitize());

    // Negative strain: zero tension (fabrics do not support compression in membrane mode)
    CLO3D_CHECK(curve.evaluateTension(-0.01f) == 0.0f);
    CLO3D_CHECK(curve.evaluateTension(-0.50f) == 0.0f);

    // Secant stiffness at negative strain returns 0 (slack), not a divide-by-zero
    CLO3D_CHECK(curve.evaluateSecantStiffness(-0.05f) == 0.0f);

    // Verify distance constraint slack behavior in XPBD:
    // When distance < restLength, constraint must not generate outward tension
    XPBDClothSolver solver;
    solver.positions = {Vec3(0.0f, 0.0f, 0.0f), Vec3(0.08f, 0.0f, 0.0f)}; // Rest length 0.10m, compressed to 0.08m
    solver.prevPositions = solver.positions;
    solver.velocities = {Vec3(0.0f), Vec3(0.0f)};
    solver.invMass = {0.0f, 1.0f}; // p0 fixed, p1 free

    XPBDDistanceConstraintData dc;
    dc.p1 = 0;
    dc.p2 = 1;
    dc.restLength = 0.10f;
    dc.compliance = 1e-4f;
    dc.orientation = ConstraintOrientation::WARP;
    dc.tributaryArea = 0.01f;  // must be > 0 for the nonlinear curve path to engage
    solver.distanceConstraints.push_back(dc);
    solver.setNonlinearTensileCurves(curve, curve);
    solver.gravity = Vec3(0.0f); // No gravity, pure constraint test

    solver.step(1.0f / 60.0f);

    // p1 should not be pushed outward when compressed (slack membrane)
    CLO3D_CHECK(solver.positions[1].x <= 0.0801f && "Compressed cloth edge must remain slack without outward force");

    // Invalid-input sanitization checks
    FabricTensileCurve invalidCurve;

    // Empty curve
    CLO3D_CHECK(!invalidCurve.validateAndSanitize());

    // Single knot
    invalidCurve.knots = {{0.0f, 0.0f}};
    CLO3D_CHECK(!invalidCurve.validateAndSanitize());

    // Negative strain knot -> rejected outright (validateAndSanitize clears knots and returns false)
    invalidCurve.knots = {{-0.05f, 0.0f}, {0.10f, 100.0f}};
    CLO3D_CHECK(!invalidCurve.validateAndSanitize());

    // Negative tension knot -> rejected outright
    invalidCurve.knots = {{0.0f, 0.0f}, {0.10f, -50.0f}};
    CLO3D_CHECK(!invalidCurve.validateAndSanitize());

    // NaN / Inf values -> rejected outright
    invalidCurve.knots = {{0.0f, 0.0f}, {NAN, 100.0f}};
    CLO3D_CHECK(!invalidCurve.validateAndSanitize());

    // Non-monotonic strain: current implementation SORTS by strain rather than
    // rejecting, so {0,100,0.15},{0.10,200} becomes a valid, re-ordered curve.
    // Document this real behavior instead of asserting the previous (incorrect)
    // expectation that it is rejected.
    FabricTensileCurve reordered;
    reordered.knots = {{0.0f, 0.0f}, {0.15f, 100.0f}, {0.10f, 200.0f}};
    bool reorderedOk = reordered.validateAndSanitize();
    CLO3D_CHECK(reorderedOk);
    CLO3D_CHECK(reordered.knots[1].strain < reordered.knots[2].strain &&
                "validateAndSanitize must sort out-of-order knots by strain rather than silently misinterpreting them");

    std::printf("PASS: test_compression_slack_and_sanitization\n");
}

// ============================================================================
// 3. Smoothness and Continuity of Secant Stiffness Across Knots
// ============================================================================
static void test_secant_stiffness_continuity_across_knots() {
    FabricTensileCurve curve;
    curve.knots = {
        {0.0f, 0.0f},
        {0.04f, 40.0f},   // segment 0: E = 1000
        {0.12f, 240.0f},  // segment 1: E = 2500
        {0.20f, 800.0f},  // segment 2: E = 7000
        {0.30f, 1800.0f}  // segment 3: E = 10000
    };
    CLO3D_CHECK(curve.validateAndSanitize());

    const int SAMPLES = 600;
    const float epsMin = 0.0005f;
    const float epsMax = 0.35f;
    const float dEps = (epsMax - epsMin) / float(SAMPLES - 1);

    float prevKsec = curve.evaluateSecantStiffness(epsMin);
    CLO3D_CHECK(prevKsec > 0.0f && !std::isnan(prevKsec));

    float maxJump = 0.0f;
    for (int i = 1; i < SAMPLES; ++i) {
        float eps = epsMin + i * dEps;
        float ksec = curve.evaluateSecantStiffness(eps);

        CLO3D_CHECK(!std::isnan(ksec) && !std::isinf(ksec));
        CLO3D_CHECK(ksec > 0.0f);

        // Compliance alpha = restLength^2 / (ksec * tributaryArea)
        float alpha = 1.0f / (ksec * 0.001f);
        CLO3D_CHECK(!std::isnan(alpha) && alpha > 0.0f);

        float jump = std::fabs(ksec - prevKsec);
        maxJump = std::max(maxJump, jump);
        prevKsec = ksec;
    }

    // Continuity check: maximum jump between fine steps must be bounded
    CLO3D_CHECK(maxJump < 50.0f && "Secant stiffness must be C0 continuous across knots without discontinuities");

    std::printf("PASS: test_secant_stiffness_continuity_across_knots (max dKsec=%.2f N/m)\n", maxJump);
}

// ============================================================================
// 4. Independent Warp and Weft Nonlinear Response
// ============================================================================
static void test_independent_warp_weft_nonlinear_response() {
    SpecimenGeometry geo;
    geo.length_m = 0.10f;
    geo.width_m = 0.05f;
    geo.lengthSegments = 6;
    geo.widthSegments = 4;

    FabricTensileCurve warpCurve;
    warpCurve.name = "warp";
    warpCurve.knots = {
        {0.0f, 0.0f},
        {0.05f, 100.0f},   // Stiff warp: E0 = 2000 N/m
        {0.15f, 800.0f},   // Stiffens to 7000 N/m
        {0.25f, 2000.0f}
    };
    CLO3D_CHECK(warpCurve.validateAndSanitize());

    FabricTensileCurve weftCurve;
    weftCurve.name = "weft";
    weftCurve.knots = {
        {0.0f, 0.0f},
        {0.05f, 20.0f},    // Compliant weft: E0 = 400 N/m
        {0.15f, 100.0f},   // Stiffens to 800 N/m
        {0.25f, 300.0f}
    };
    CLO3D_CHECK(weftCurve.validateAndSanitize());

    // 1. Run Strip Tensile along Warp (warp along X). Nonlinear curves are
    //    injected via orthotropicMaterial.warpCurve/weftCurve, which is the
    //    only field initFromOrthotropicPhysicalProperties actually reads
    //    (StripTensileConfig has no separate warpTensileCurve field).
    StripTensileConfig cfgWarp;
    cfgWarp.geometry = geo;
    cfgWarp.useOrthotropic = true;
    cfgWarp.orthotropicMaterial.stretch_warp_N_m = 2000.0f;
    cfgWarp.orthotropicMaterial.stretch_weft_N_m = 400.0f;
    cfgWarp.orthotropicMaterial.shear_stiffness_N_m = 200.0f;
    cfgWarp.orthotropicMaterial.warpCurve = warpCurve;
    cfgWarp.orthotropicMaterial.weftCurve = weftCurve;
    cfgWarp.targetStrain = 0.10f;
    cfgWarp.solver.frameCount = 80;

    StripTensileResult resWarp = FabricCalibrationRunner::runStripTensile(cfgWarp);
    CLO3D_CHECK(resWarp.status != BenchmarkStatus::FAIL);

    // 2. Run Strip Tensile along Weft (specimen rotated 90 deg)
    StripTensileConfig cfgWeft = cfgWarp;
    cfgWeft.warpDirectionUV = Vec2(0.0f, 1.0f); // Pulling against weft
    StripTensileResult resWeft = FabricCalibrationRunner::runStripTensile(cfgWeft);
    CLO3D_CHECK(resWeft.status != BenchmarkStatus::FAIL);

    // Warp modulus must be substantially higher than weft modulus (> 2.5x)
    std::printf("DEBUG: warp modulus = %.1f N/m, weft modulus = %.1f N/m\n",
                resWarp.effectiveTangentModulus_N_m, resWeft.effectiveTangentModulus_N_m);
    CLO3D_CHECK(resWarp.effectiveTangentModulus_N_m > resWeft.effectiveTangentModulus_N_m * 2.5f);

    std::printf("PASS: test_independent_warp_weft_nonlinear_response (warp E=%.1f N/m vs weft E=%.1f N/m)\n",
                resWarp.effectiveTangentModulus_N_m, resWeft.effectiveTangentModulus_N_m);
}

// ============================================================================
// 5. Linear / Isotropic Backward Compatibility
// ============================================================================
static void test_linear_isotropic_backward_compatibility() {
    SpecimenGeometry geo;
    geo.length_m = 0.12f;
    geo.width_m = 0.08f;
    geo.lengthSegments = 6;
    geo.widthSegments = 4;

    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(geo);

    const float density = 0.20f;
    const float stretch = 1200.0f;
    const float bending = 5e-5f;

    // Isotropic convenience constructor (delegates to the orthotropic path
    // with warp=weft=shear=stretch internally - see
    // XPBDClothSolver::initFromPhysicalProperties).
    XPBDClothSolver isoSolver;
    isoSolver.initFromPhysicalProperties(mesh, density, stretch, bending);
    isoSolver.pin(0);
    isoSolver.pin(4);

    // Orthotropic solver called directly with the SAME isotropic parameters,
    // including shear == stretch (the actual isotropic condition per
    // initFromPhysicalProperties - a previous version of this test used a
    // mismatched shear value here, which would not reproduce the isotropic
    // solver's behavior since the diagonal "shear" bucket is a distinct
    // compliance channel, not a value that cancels out).
    XPBDClothSolver orthoLinearSolver;
    XPBDClothSolver::OrthotropicMaterialInput oMat;
    oMat.density_kg_m2 = density;
    oMat.stretch_warp_N_m = stretch;
    oMat.stretch_weft_N_m = stretch;
    oMat.shear_stiffness_N_m = stretch;
    oMat.bending_warp_Nm = bending;
    oMat.bending_weft_Nm = bending;
    orthoLinearSolver.initFromOrthotropicPhysicalProperties(mesh, oMat, Vec2(1.0f, 0.0f));
    orthoLinearSolver.pin(0);
    orthoLinearSolver.pin(4);

    // Step both solvers for 25 steps
    for (int i = 0; i < 25; ++i) {
        isoSolver.step(1.0f / 60.0f);
        orthoLinearSolver.step(1.0f / 60.0f);
    }

    float maxPosDiff = 0.0f;
    for (size_t i = 0; i < isoSolver.positions.size(); ++i) {
        maxPosDiff = std::max(maxPosDiff, glm::distance(isoSolver.positions[i], orthoLinearSolver.positions[i]));
    }

    CLO3D_CHECK(maxPosDiff < 1e-4f && "Linear orthotropic path must maintain backward compatibility with isotropic solver");
    std::printf("PASS: test_linear_isotropic_backward_compatibility (max diff=%.2e m)\n", maxPosDiff);
}

// ============================================================================
// 6. Actual CPU/GPU Nonlinear Parity Execution with Explicit Error Reporting
// ============================================================================
static void test_cpu_gpu_nonlinear_parity_execution() {
    if (!glfwInit()) {
        std::printf("SKIPPED: test_cpu_gpu_nonlinear_parity_execution (glfwInit unavailable)\n");
        return;
    }
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* win = glfwCreateWindow(64, 64, "gpu_nonlinear_parity_test", nullptr, nullptr);
    if (!win) {
        glfwTerminate();
        std::printf("SKIPPED: test_cpu_gpu_nonlinear_parity_execution (OpenGL 4.3 context unavailable)\n");
        return;
    }
    glfwMakeContextCurrent(win);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        glfwDestroyWindow(win);
        glfwTerminate();
        std::printf("SKIPPED: test_cpu_gpu_nonlinear_parity_execution (glad loader failed)\n");
        return;
    }

    SpecimenGeometry geo;
    geo.length_m = 0.15f;
    geo.width_m = 0.15f;
    geo.lengthSegments = 6;
    geo.widthSegments = 6;
    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(geo);

    FabricTensileCurve warpCurve;
    warpCurve.knots = {{0.0f, 0.0f}, {0.05f, 60.0f}, {0.15f, 350.0f}, {0.25f, 1200.0f}};
    FabricTensileCurve weftCurve;
    weftCurve.knots = {{0.0f, 0.0f}, {0.05f, 30.0f}, {0.15f, 150.0f}, {0.25f, 500.0f}};

    XPBDClothSolver::OrthotropicMaterialInput oMat;
    oMat.density_kg_m2 = 0.20f;
    oMat.stretch_warp_N_m = 1200.0f;
    oMat.stretch_weft_N_m = 500.0f;
    oMat.shear_stiffness_N_m = 200.0f;
    oMat.bending_warp_Nm = 1e-4f;
    oMat.bending_weft_Nm = 5e-5f;

    // Setup CPU solver
    XPBDClothSolver cpuSolver;
    cpuSolver.initFromOrthotropicPhysicalProperties(mesh, oMat, Vec2(1.0f, 0.0f));
    cpuSolver.setNonlinearTensileCurves(warpCurve, weftCurve);
    cpuSolver.pin(0);
    cpuSolver.pin(6);
    cpuSolver.substeps = 4;
    cpuSolver.iterationsPerSubstep = 6;

    // Setup GPU solver
    GPUXPBDClothSolver gpuSolver;
    std::string shaderDir = CLO3D_SHADER_DIR;
    bool ok = gpuSolver.initFromOrthotropicPhysicalProperties(mesh, oMat, Vec2(1.0f, 0.0f), shaderDir);
    CLO3D_CHECK(ok && "GPU orthotropic solver must initialize");
    gpuSolver.setTensileCurves(warpCurve, weftCurve);
    gpuSolver.pin(0);
    gpuSolver.pin(6);
    gpuSolver.substeps = 4;
    gpuSolver.iterationsPerSubstep = 6;

    // Step both solvers for 30 steps
    const int STEPS = 30;
    const float DT = 1.0f / 60.0f;
    for (int i = 0; i < STEPS; ++i) {
        cpuSolver.step(DT);
        gpuSolver.step(DT);
    }
    gpuSolver.readback();

    CLO3D_CHECK(cpuSolver.positions.size() == gpuSolver.positions.size());
    size_t n = cpuSolver.positions.size();

    double posSqSum = 0.0, maxPosErr = 0.0;
    for (size_t i = 0; i < n; ++i) {
        float err = glm::distance(cpuSolver.positions[i], gpuSolver.positions[i]);
        posSqSum += static_cast<double>(err) * err;
        maxPosErr = std::max(maxPosErr, static_cast<double>(err));
    }
    float posRMS = static_cast<float>(std::sqrt(posSqSum / n));
    float constraintDiff = std::fabs(cpuSolver.diagnostics.maxDistanceConstraintError -
                                     gpuSolver.diagnostics.maxDistanceConstraintError);

    std::printf("CPU/GPU NONLINEAR PARITY: posRMS=%.6f m (tol=0.035m), maxPosErr=%.6f m (tol=0.080m), constraintDiff=%.6f m\n",
                posRMS, maxPosErr, constraintDiff);

    CLO3D_CHECK(posRMS < 0.035f && "Nonlinear CPU/GPU position RMS divergence within tolerance");
    CLO3D_CHECK(maxPosErr < 0.080f && "Nonlinear CPU/GPU max position error within tolerance");

    glfwDestroyWindow(win);
    glfwTerminate();
    std::printf("PASS: test_cpu_gpu_nonlinear_parity_execution\n");
}

// ============================================================================
// 7. Mesh Refinement Consistency and Numerical Stability
// ============================================================================
static void test_mesh_refinement_consistency_and_stability() {
    SpecimenGeometry geoCoarse;
    geoCoarse.length_m = 0.10f;
    geoCoarse.width_m = 0.08f;
    geoCoarse.lengthSegments = 6;
    geoCoarse.widthSegments = 4;

    SpecimenGeometry geoFine = geoCoarse;
    geoFine.lengthSegments = 12;
    geoFine.widthSegments = 8;

    FabricTensileCurve warpCurve;
    warpCurve.knots = {{0.0f, 0.0f}, {0.05f, 80.0f}, {0.15f, 400.0f}, {0.25f, 1500.0f}};

    StripTensileConfig cfgCoarse;
    cfgCoarse.geometry = geoCoarse;
    cfgCoarse.useOrthotropic = true;
    cfgCoarse.orthotropicMaterial.stretch_warp_N_m = 1000.0f;
    cfgCoarse.orthotropicMaterial.stretch_weft_N_m = 400.0f;
    cfgCoarse.orthotropicMaterial.shear_stiffness_N_m = 150.0f;
    cfgCoarse.orthotropicMaterial.warpCurve = warpCurve;
    cfgCoarse.targetStrain = 0.08f;
    cfgCoarse.solver.frameCount = 80;

    StripTensileConfig cfgFine = cfgCoarse;
    cfgFine.geometry = geoFine;

    StripTensileResult resCoarse = FabricCalibrationRunner::runStripTensile(cfgCoarse);
    StripTensileResult resFine = FabricCalibrationRunner::runStripTensile(cfgFine);

    CLO3D_CHECK(resCoarse.status != BenchmarkStatus::FAIL);
    CLO3D_CHECK(resFine.status != BenchmarkStatus::FAIL);

    // Check numerical stability: no NaN, positive modulus
    CLO3D_CHECK(!std::isnan(resCoarse.effectiveTangentModulus_N_m));
    CLO3D_CHECK(!std::isnan(resFine.effectiveTangentModulus_N_m));

    // Consistency across refinement (within 20%)
    float diffPct = std::fabs(resCoarse.effectiveTangentModulus_N_m - resFine.effectiveTangentModulus_N_m) /
                    resCoarse.effectiveTangentModulus_N_m * 100.0f;
    CLO3D_CHECK(diffPct < 20.0f && "Modulus must remain consistent across mesh refinement levels");

    std::printf("PASS: test_mesh_refinement_consistency_and_stability (coarse=%.1f N/m, fine=%.1f N/m, diff=%.1f%%)\n",
                resCoarse.effectiveTangentModulus_N_m, resFine.effectiveTangentModulus_N_m, diffPct);
}

// ============================================================================
// 8. Primary Laboratory Provenance and Physical-Validation Gates Rejection
// ============================================================================
static void test_primary_lab_provenance_and_validation_gates() {
    std::string pathTwill = getDataFilePath("TRI_KES_COTTON_TWILL_79.json");
    FabricSpecimenRecord twillRec;
    ValidationResult twillVal;
    std::ifstream fTwill(pathTwill);
    CLO3D_CHECK(fTwill.is_open());
    std::stringstream ssTwill;
    ssTwill << fTwill.rdbuf();
    FabricMeasurementParser::parseJSON(ssTwill.str(), twillRec, twillVal);

    // KES literature record: lacks primary ASTM calibration certificate
    CalibrationRunReport twillReport = FabricCalibrationOptimizer::calibrate(twillRec, {}, 5);

    CLO3D_CHECK(!twillReport.measurement_provenance_verified && "Literature record must have measurement_provenance_verified = false");
    CLO3D_CHECK(!twillReport.benchmark_comparability_verified && "KES method mismatch must have benchmark_comparability_verified = false");
    CLO3D_CHECK(!twillReport.physical_validation_achieved && "Literature summary must have physical_validation_achieved = false");
    // The previous version of this test checked for the literal substrings
    // "PROVENANCE_NOT_VERIFIED" or "KES", neither of which the actual
    // calibrate() implementation ever produces (see FabricCalibrationOptimizer.h:
    // the real reason string is "PHYSICAL_VALIDATION_BLOCKED: Record marked
    // UNVERIFIED (<provenance_audit code>)..." for an unverified-provenance
    // record). Since this file never compiled before, that mismatch was never
    // caught. Assert against what the implementation actually produces.
    CLO3D_CHECK(twillReport.physical_validation_status_reason.find("UNVERIFIED") != std::string::npos &&
                "Reason string must explicitly state the provenance is unverified");
    CLO3D_CHECK(twillReport.physical_validation_status_reason.find("PHYSICAL_VALIDATION_BLOCKED") != std::string::npos &&
                "Reason string must explicitly state that physical validation is blocked");

    // Synthetic record: verified provenance, but synthetic fixture CANNOT claim physical validation
    std::string pathSyn = getDataFilePath("SYNTHETIC_ORTHOTROPIC_FIXTURE_O1.json");
    FabricSpecimenRecord synRec;
    ValidationResult synVal;
    std::ifstream fSyn(pathSyn);
    CLO3D_CHECK(fSyn.is_open());
    std::stringstream ssSyn;
    ssSyn << fSyn.rdbuf();
    FabricMeasurementParser::parseJSON(ssSyn.str(), synRec, synVal);

    CalibrationRunReport synReport = FabricCalibrationOptimizer::calibrate(synRec, {}, 5);
    CLO3D_CHECK(synReport.is_synthetic_fixture);
    CLO3D_CHECK(!synReport.physical_validation_achieved && "Synthetic fixture must strictly set physical_validation_achieved = false");
    CLO3D_CHECK(synReport.physical_validation_status_reason.find("SYNTHETIC_ONLY") != std::string::npos);

    std::printf("PASS: test_primary_lab_provenance_and_validation_gates (strict validation gating enforced)\n");
}

// ============================================================================
// 9. Benchmark Geometry, Units, and Peirce Calculation Consistency
// ============================================================================
static void test_benchmark_geometry_units_and_peirce_calculation() {
    // Peirce Cantilever Equation verification:
    // B = q * (L/2)^3 * [cos(theta/2) / tan(theta)], where q is fabric WEIGHT
    // per unit area (force/area), not mass density. calculatePeirceFlexuralRigidity
    // takes mass density (kg/m2) and converts via q = density * gravity - the
    // physically correct form, matching how the real ASTM D1388/Peirce formula
    // is used (it is stated in terms of weight, and weight = mass * g). The
    // previous version of this test passed density directly into the "w"
    // slot of the analytical reference WITHOUT multiplying by gravity, i.e.
    // it silently compared a weight-based production formula against a
    // mass-density-based reference formula - a real dimensional bug in the
    // test's own hand-derived check that only surfaced now that the file
    // actually compiles and runs. Fixed here: both sides use q = density * g.
    float density_kg_m2 = 0.225f;
    float gravity_m_s2 = 9.81f;
    float q = density_kg_m2 * gravity_m_s2;
    float L = 0.035f;
    float theta_deg = 41.5f;
    float theta_rad = theta_deg * 3.14159265f / 180.0f;

    float expectedB = q * std::pow(L * 0.5f, 3.0f) * (std::cos(theta_rad * 0.5f) / std::tan(theta_rad));
    float computedB = FabricCalibrationRunner::calculatePeirceFlexuralRigidity(L, theta_deg, density_kg_m2, gravity_m_s2);

    float relErr = std::fabs(computedB - expectedB) / expectedB;
    CLO3D_CHECK(relErr < 1e-4f && "Peirce formula must match exact analytical equation");

    // Verify runCantileverBending returns valid SI units (N*m, m, degrees)
    CantileverBendingConfig cfg;
    cfg.geometry.length_m = 0.035f;
    cfg.geometry.width_m = 0.025f;
    cfg.geometry.lengthSegments = 10;
    cfg.geometry.widthSegments = 2;
    cfg.material.density_kg_m2 = density_kg_m2;
    cfg.material.stretchStiffness_N_m = 650.0f;
    cfg.material.bendingStiffness_Nm = 1.4e-5f; // 14 uN*m
    cfg.solver.frameCount = 250;

    CantileverBendingResult res = FabricCalibrationRunner::runCantileverBending(cfg);
    CLO3D_CHECK(res.status != BenchmarkStatus::FAIL);
    // effectiveOverhangLength_m = geometry.length_m - clampedLength, where
    // clampedLength = (clampedCols-1)*dx consumes one element width for the
    // clamped root (enforceClampedRoot=true pins 2 columns to enforce dy/dx=0
    // at the root - see runCantileverBending). With length=0.035m and
    // lengthSegments=10, dx=0.0035m, clampedLength=0.0035m, so the effective
    // overhang is 0.035 - 0.0035 = 0.0315m, not the full 0.035m specimen
    // length. The previous version of this test asserted exact equality to
    // the full specimen length, which the implementation has never actually
    // produced - never caught before because this file did not compile.
    float dx = cfg.geometry.length_m / static_cast<float>(cfg.geometry.lengthSegments);
    float expectedOverhang = cfg.geometry.length_m - dx;  // clampedCols=2 by default
    CLO3D_CHECK(std::fabs(res.effectiveOverhangLength_m - expectedOverhang) < 1e-5f &&
                "Effective overhang must equal specimen length minus the clamped-root element width");
    CLO3D_CHECK(res.chordAngle_deg > 15.0f && res.chordAngle_deg < 65.0f);
    CLO3D_CHECK(res.peirceFlexuralRigidity_Nm > 1e-7f && res.peirceFlexuralRigidity_Nm < 1e-3f);

    std::printf("PASS: test_benchmark_geometry_units_and_peirce_calculation (Peirce B=%.2e N*m, exact match)\n", computedB);
}

// ============================================================================
// 10. Diagonal "Shear" Constraint Tensile Coupling (honest measurement)
// ============================================================================
// The P1 forensic audit independently derived that the diagonal distance
// constraint used for the SHEAR-bucketed edges is not a decoupled shear
// measure: under uniaxial stretch it carries ~half the axial strain, and
// under equibiaxial stretch it carries the FULL axial strain (see
// XPBDClothSolver.h:68 comment vs. actual math in XPBDConstraints.h). This
// test measures that coupling directly and honestly instead of asserting
// (as the previous, non-compiling version of this file did) that a pure
// uniaxial warp pull "cannot identify shear" while 45-degree bias extension
// "successfully identifies shear modulus" - runBiasExtension is itself just
// a rotated uniaxial pull (see FabricCalibrationBenchmarks.h::runBiasExtension),
// not an independent shear-angle measurement, so both benchmarks are
// expected to respond to a shear_stiffness_N_m perturbation whenever any of
// their diagonal edges are load-bearing. This is exactly the false "shear
// modulus" framing the audit flagged; the test below documents the real,
// measured coupling rather than a desired conclusion.
static void test_shear_tensile_coupling_measurement() {
    SpecimenGeometry geo;
    geo.length_m = 0.15f;
    geo.width_m = 0.05f;
    geo.lengthSegments = 8;
    geo.widthSegments = 4;

    XPBDClothSolver::OrthotropicMaterialInput matBase;
    matBase.density_kg_m2 = 0.20f;
    matBase.stretch_warp_N_m = 1500.0f;
    matBase.stretch_weft_N_m = 600.0f;
    matBase.shear_stiffness_N_m = 200.0f;

    XPBDClothSolver::OrthotropicMaterialInput matPerturbed = matBase;
    matPerturbed.shear_stiffness_N_m = 400.0f; // 2x shear-parameter perturbation

    // (A) Pure Warp Uniaxial Tensile Benchmark - straight edges along warp
    // dominate; few or no diagonal ("shear"-bucketed) edges carry load for a
    // rectangular specimen pulled along its own warp axis.
    StripTensileConfig cfgWarpBase;
    cfgWarpBase.geometry = geo;
    cfgWarpBase.useOrthotropic = true;
    cfgWarpBase.orthotropicMaterial = matBase;
    cfgWarpBase.targetStrain = 0.06f;
    cfgWarpBase.solver.frameCount = 80;

    StripTensileConfig cfgWarpPerturbed = cfgWarpBase;
    cfgWarpPerturbed.orthotropicMaterial = matPerturbed;

    StripTensileResult resWarpBase = FabricCalibrationRunner::runStripTensile(cfgWarpBase);
    StripTensileResult resWarpPerturbed = FabricCalibrationRunner::runStripTensile(cfgWarpPerturbed);

    float warpSensitivity = std::fabs(resWarpPerturbed.effectiveTangentModulus_N_m - resWarpBase.effectiveTangentModulus_N_m) /
                            resWarpBase.effectiveTangentModulus_N_m;

    // (B) 45-degree "Bias Extension" Benchmark - per runBiasExtension's own
    // implementation this is runStripTensile with warpDirectionUV rotated
    // 45 degrees, i.e. still a uniaxial pull, just against a specimen whose
    // edges are now classified almost entirely into the SHEAR bucket.
    BiasExtensionConfig cfgBiasBase;
    cfgBiasBase.geometry = geo;
    cfgBiasBase.useOrthotropic = true;
    cfgBiasBase.orthotropicMaterial = matBase;
    cfgBiasBase.targetStrain = 0.08f;
    cfgBiasBase.solver.frameCount = 100;

    BiasExtensionConfig cfgBiasPerturbed = cfgBiasBase;
    cfgBiasPerturbed.orthotropicMaterial = matPerturbed;

    BiasExtensionResult resBiasBase = FabricCalibrationRunner::runBiasExtension(cfgBiasBase);
    BiasExtensionResult resBiasPerturbed = FabricCalibrationRunner::runBiasExtension(cfgBiasPerturbed);

    float biasSensitivity = std::fabs(resBiasPerturbed.effectiveShearModulus_N_m - resBiasBase.effectiveShearModulus_N_m) /
                            resBiasBase.effectiveShearModulus_N_m;

    std::printf("SHEAR-PARAMETER / AXIAL-RESPONSE COUPLING: warp-pull sensitivity = %.6f, 45deg-pull sensitivity = %.4f\n",
                warpSensitivity, biasSensitivity);

    // Both benchmarks are uniaxial pulls; the 45-degree orientation is
    // expected to show materially higher sensitivity to shear_stiffness_N_m
    // than the warp-aligned pull, because its edges fall in the SHEAR
    // compliance bucket while the warp pull's edges mostly do not. This is
    // evidence of tensile/shear coupling in the diagonal-spring model, NOT
    // evidence of a decoupled shear-modulus measurement - do not read
    // "biasSensitivity > warpSensitivity" as "shear is correctly identified."
    CLO3D_CHECK(biasSensitivity > warpSensitivity &&
                "45-degree pull's edges are SHEAR-bucketed and must show more sensitivity to shear_stiffness_N_m than the warp-aligned pull");

    std::printf("PASS: test_shear_tensile_coupling_measurement (coupling measured and reported, NOT claimed to be a decoupled shear modulus)\n");
}

// ============================================================================
// Main Test Runner
// ============================================================================
int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("  WAVE 5: NONLINEAR MECHANICS, GPU PARITY & READINESS TESTS\n");
    std::printf("================================================================\n");

    test_nonlinear_curve_evaluation_and_extrapolation();
    test_compression_slack_and_sanitization();
    test_secant_stiffness_continuity_across_knots();
    test_independent_warp_weft_nonlinear_response();
    test_linear_isotropic_backward_compatibility();
    test_cpu_gpu_nonlinear_parity_execution();
    test_mesh_refinement_consistency_and_stability();
    test_primary_lab_provenance_and_validation_gates();
    test_benchmark_geometry_units_and_peirce_calculation();
    test_shear_tensile_coupling_measurement();

    std::printf("================================================================\n");
    std::printf("  ALL 10 WAVE 5 NONLINEAR & READINESS TESTS PASSED!\n");
    std::printf("================================================================\n");
    return 0;
}
