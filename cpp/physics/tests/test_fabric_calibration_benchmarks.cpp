#include "../FabricCalibrationBenchmarks.h"
#include "core/TestCheck.h"

#include <iostream>
#include <iomanip>
#include <cmath>
#include <filesystem>
#include <fstream>

using namespace clo3d;

// ============================================================================
// 1. Test Boundary Conditions & Zero Drift
// ============================================================================
static void test_boundary_conditions_and_zero_drift() {
    CantileverBendingConfig cfg;
    cfg.geometry.length_m = 0.20f;
    cfg.geometry.width_m = 0.025f;
    cfg.geometry.lengthSegments = 20;
    cfg.geometry.widthSegments = 2;
    cfg.solver.frameCount = 100;

    auto res = FabricCalibrationRunner::runCantileverBending(cfg);
    CLO3D_CHECK(res.status == BenchmarkStatus::NOT_VALIDATED);
    CLO3D_CHECK(res.tipDeflection_m > 0.001f && "Overhang must deflect under gravity");

    // Profile root points must be exactly y=0
    CLO3D_CHECK(!res.centerlineProfile.empty());
    CLO3D_CHECK(std::fabs(res.centerlineProfile[0].second) < 1e-6f && "Root y must be zero");
    CLO3D_CHECK(std::fabs(res.centerlineProfile[1].second) < 1e-6f && "Clamped support second column y must be zero");

    std::printf("PASS: boundary_conditions_and_zero_drift (root_y=%.9f)\n", res.centerlineProfile[0].second);
}

// ============================================================================
// 2. Test Tensile Strain Direction and Magnitude
// ============================================================================
static void test_tensile_strain_direction_and_magnitude() {
    StripTensileConfig cfg;
    cfg.geometry.length_m = 0.10f;
    cfg.geometry.width_m = 0.025f;
    cfg.geometry.lengthSegments = 10;
    cfg.geometry.widthSegments = 2;
    cfg.targetStrain = 0.08f; // 8% target elongation
    cfg.solver.frameCount = 60;

    auto res = FabricCalibrationRunner::runStripTensile(cfg);
    CLO3D_CHECK(res.status == BenchmarkStatus::NOT_VALIDATED);
    CLO3D_CHECK(res.clampDrift_m < 1e-5f && "Pinned clamp must not drift");

    float strainDiff = std::fabs(res.measuredStrain - cfg.targetStrain);
    CLO3D_CHECK(strainDiff < 1e-4f && "Prescribed tensile displacement must produce exact target strain");
    CLO3D_CHECK(res.appliedElongation_m > 0.0f && "Applied elongation must be along +X");
    CLO3D_CHECK(res.reactionForce_N > 0.0f && "Tensile pull must generate positive restorative force");

    std::printf("PASS: tensile_strain_direction_and_magnitude (strain=%.6f, target=%.6f, diff=%.9f)\n",
                res.measuredStrain, cfg.targetStrain, strainDiff);
}

// ============================================================================
// 3. Test Cantilever Bending Monotonicity Sweep
// ============================================================================
static void test_cantilever_bending_monotonicity_sweep() {
    CantileverBendingConfig cfg;
    cfg.geometry.length_m = 0.20f;
    cfg.geometry.width_m = 0.025f;
    cfg.geometry.lengthSegments = 20;
    cfg.geometry.widthSegments = 2;
    cfg.material.density_kg_m2 = 0.15f;
    cfg.material.stretchStiffness_N_m = 2000.0f;
    cfg.solver.frameCount = 200;

    // Sweep bending rigidity: stiffer -> less deflection
    std::vector<float> B_values = {1e-5f, 5e-5f, 2e-4f, 1e-3f};
    std::vector<float> deflections;

    for (float B : B_values) {
        cfg.material.bendingStiffness_Nm = B;
        auto res = FabricCalibrationRunner::runCantileverBending(cfg);
        CLO3D_CHECK(res.status == BenchmarkStatus::NOT_VALIDATED);
        deflections.push_back(res.tipDeflection_m);
    }

    for (size_t i = 0; i + 1 < deflections.size(); ++i) {
        CLO3D_CHECK(deflections[i] >= deflections[i + 1] - 1e-4f &&
                    "Higher bending stiffness must strictly result in equal or smaller tip deflection");
    }

    std::printf("PASS: cantilever_bending_monotonicity_sweep (deflections: %.4fm, %.4fm, %.4fm, %.4fm)\n",
                deflections[0], deflections[1], deflections[2], deflections[3]);
}

// ============================================================================
// 4. Test Mass Isolation in Bending
// ============================================================================
static void test_mass_isolation_in_bending() {
    CantileverBendingConfig cfg;
    cfg.geometry.length_m = 0.20f;
    cfg.geometry.width_m = 0.025f;
    cfg.geometry.lengthSegments = 20;
    cfg.geometry.widthSegments = 2;
    cfg.material.bendingStiffness_Nm = 1e-4f; // Fixed stiffness
    cfg.solver.frameCount = 200;

    // Sweep areal density: heavier -> more gravitational load -> more deflection
    cfg.material.density_kg_m2 = 0.05f;
    auto resLight = FabricCalibrationRunner::runCantileverBending(cfg);

    cfg.material.density_kg_m2 = 0.15f;
    auto resMed = FabricCalibrationRunner::runCantileverBending(cfg);

    cfg.material.density_kg_m2 = 0.40f;
    auto resHeavy = FabricCalibrationRunner::runCantileverBending(cfg);

    CLO3D_CHECK(resLight.tipDeflection_m <= resMed.tipDeflection_m + 1e-4f &&
                resMed.tipDeflection_m <= resHeavy.tipDeflection_m + 1e-4f &&
                "With fixed bending stiffness, heavier fabric must sag more under gravity");

    std::printf("PASS: mass_isolation_in_bending (light=%.4fm, med=%.4fm, heavy=%.4fm)\n",
                resLight.tipDeflection_m, resMed.tipDeflection_m, resHeavy.tipDeflection_m);
}

// ============================================================================
// 5. Test Mesh Resolution Scaling Invariance
// ============================================================================
static void test_mesh_resolution_scaling_invariance() {
    StripTensileConfig cfg1;
    cfg1.geometry.length_m = 0.10f;
    cfg1.geometry.width_m = 0.025f;
    cfg1.geometry.lengthSegments = 10;
    cfg1.geometry.widthSegments = 2;
    cfg1.material.density_kg_m2 = 0.20f;
    cfg1.material.stretchStiffness_N_m = 1000.0f;
    cfg1.targetStrain = 0.05f;
    cfg1.solver.frameCount = 100;

    auto res1 = FabricCalibrationRunner::runStripTensile(cfg1);

    // Verify total mass is invariant under mesh refinement
    CantileverBendingConfig bCfg1;
    bCfg1.geometry.lengthSegments = 10;
    bCfg1.geometry.widthSegments = 2;
    auto bRes1 = FabricCalibrationRunner::runCantileverBending(bCfg1);

    CantileverBendingConfig bCfg2 = bCfg1;
    bCfg2.geometry.lengthSegments = 20;
    bCfg2.geometry.widthSegments = 4;
    auto bRes2 = FabricCalibrationRunner::runCantileverBending(bCfg2);

    float massDiff = std::fabs(bRes1.totalMass_kg - bRes2.totalMass_kg);
    CLO3D_CHECK(massDiff < 1e-6f && "Mesh refinement must conserve exact specimen mass");

    // Proportional refinement in tensile test (preserves triangle aspect ratio)
    StripTensileConfig cfg2 = cfg1;
    cfg2.geometry.lengthSegments = 20;
    cfg2.geometry.widthSegments = 4;
    auto res2 = FabricCalibrationRunner::runStripTensile(cfg2);

    float relDiff = std::fabs(res1.reactionForce_N - res2.reactionForce_N) / res1.reactionForce_N;
    std::printf("[DEBUG] F_coarse=%.4fN, F_fine_proportional=%.4fN, relDiff=%.4f\n",
                res1.reactionForce_N, res2.reactionForce_N, relDiff);
    CLO3D_CHECK(relDiff < 0.10f && "Proportional mesh refinement preserves tensile stiffness within 10%");

    std::printf("PASS: mesh_resolution_scaling_invariance (mass_diff=%.9fkg, F_relDiff=%.4f)\n",
                massDiff, relDiff);
}

// ============================================================================
// 6. Test Invalid Inputs & Degeneracy Rejection
// ============================================================================
static void test_invalid_inputs_and_degeneracy_rejection() {
    CantileverBendingConfig badCfg;
    badCfg.geometry.length_m = -0.20f; // Negative length
    auto res1 = FabricCalibrationRunner::runCantileverBending(badCfg);
    CLO3D_CHECK(res1.status == BenchmarkStatus::FAIL);

    badCfg.geometry.length_m = 0.20f;
    badCfg.material.bendingStiffness_Nm = std::numeric_limits<float>::quiet_NaN(); // NaN
    auto res2 = FabricCalibrationRunner::runCantileverBending(badCfg);
    CLO3D_CHECK(res2.status == BenchmarkStatus::FAIL);

    badCfg.material.bendingStiffness_Nm = 1e-4f;
    badCfg.geometry.lengthSegments = 1000; // dx = 0.2mm < 2mm altitude filter
    auto res3 = FabricCalibrationRunner::runCantileverBending(badCfg);
    CLO3D_CHECK(res3.status == BenchmarkStatus::FAIL && "Sliver elements below 2mm filter must be safely rejected");

    StripTensileConfig badTens;
    badTens.targetStrain = -0.05f; // Negative strain
    auto res4 = FabricCalibrationRunner::runStripTensile(badTens);
    CLO3D_CHECK(res4.status == BenchmarkStatus::FAIL);

    std::printf("PASS: invalid_inputs_and_degeneracy_rejection (all failure paths safely handled)\n");
}

// ============================================================================
// 7. Test JSON Schema & Units Completeness
// ============================================================================
static void test_json_schema_and_units_completeness() {
    CantileverBendingConfig bendCfg;
    auto bendRes = FabricCalibrationRunner::runCantileverBending(bendCfg);

    StripTensileConfig tensCfg;
    auto tensRes = FabricCalibrationRunner::runStripTensile(tensCfg);

    nlohmann::json j = FabricCalibrationRunner::exportToJSON(bendCfg, bendRes, tensCfg, tensRes);

    CLO3D_CHECK(j.contains("$schema") && j["$schema"].is_string());
    CLO3D_CHECK(j.contains("version") && j["version"] == "1.0.0");
    CLO3D_CHECK(j.contains("benchmarks") && j["benchmarks"].is_array());
    CLO3D_CHECK(j["benchmarks"].size() == 2);

    const auto& b0 = j["benchmarks"][0];
    CLO3D_CHECK(b0["benchmark_name"] == "ASTM_D1388_VIRTUAL_CANTILEVER_BENDING");
    CLO3D_CHECK(b0["measurements"].contains("tip_deflection_m"));
    CLO3D_CHECK(b0["measurements"].contains("tip_deflection_mm"));
    CLO3D_CHECK(b0["measurements"].contains("chord_angle_deg"));
    CLO3D_CHECK(b0["measurements"].contains("centerline_profile"));

    const auto& b1 = j["benchmarks"][1];
    CLO3D_CHECK(b1["benchmark_name"] == "ASTM_D5035_VIRTUAL_STRIP_TENSILE");
    CLO3D_CHECK(b1["measurements"].contains("reaction_force_N"));
    CLO3D_CHECK(b1["measurements"].contains("line_tension_N_m"));
    CLO3D_CHECK(b1["measurements"].contains("engineering_stress_Pa"));
    CLO3D_CHECK(b1["measurements"].contains("effective_tangent_modulus_N_m"));

    // Write to artifacts
    std::filesystem::create_directories("artifacts");
    std::ofstream out("artifacts/fabric_calibration_benchmarks.json");
    CLO3D_CHECK(out.is_open());
    out << j.dump(2);
    out.close();

    std::printf("PASS: json_schema_and_units_completeness (exported to artifacts/fabric_calibration_benchmarks.json)\n");
}

// ============================================================================
// 8. Test Status NOT_VALIDATED Without Physical Reference
// ============================================================================
static void test_status_not_validated_without_physical_reference() {
    CantileverBendingConfig cfg;
    auto res = FabricCalibrationRunner::runCantileverBending(cfg);
    CLO3D_CHECK(res.status == BenchmarkStatus::NOT_VALIDATED &&
                "Runner must never claim PASS/validated without measured physical fabric reference");
    CLO3D_CHECK(res.validationLevel == "SYNTHETIC_ANALYTICAL_UNVALIDATED");

    std::printf("PASS: status_not_validated_without_physical_reference (status=%s, level=%s)\n",
                benchmarkStatusToString(res.status).c_str(), res.validationLevel.c_str());
}

// ============================================================================
// 9. Test Tensile Analytical Force Match
// ============================================================================
static void test_tensile_analytical_force_match() {
    StripTensileConfig cfg;
    cfg.geometry.length_m = 0.10f;
    cfg.geometry.width_m = 0.025f;
    cfg.geometry.lengthSegments = 10;
    cfg.geometry.widthSegments = 2;
    cfg.material.stretchStiffness_N_m = 1000.0f; // 1000 N/m
    cfg.targetStrain = 0.05f; // 5% strain
    cfg.solver.frameCount = 100;

    auto res = FabricCalibrationRunner::runStripTensile(cfg);

    // Continuum 1D baseline (uncoupled springs along X only):
    // F_1D = Ct * W * strain = 1000 N/m * 0.025m * 0.05 = 1.25 N
    float f1D = cfg.material.stretchStiffness_N_m * cfg.geometry.width_m * cfg.targetStrain;

    // Triangulated lattice continuum mechanics:
    // Diagonal cross-bracing springs contribute along X proportional to cos^4(theta):
    // dx = 0.010m, dz = 0.0125m => cos(theta) = dx / sqrt(dx^2 + dz^2)
    float dx = cfg.geometry.length_m / static_cast<float>(cfg.geometry.lengthSegments);
    float dz = cfg.geometry.width_m / static_cast<float>(cfg.geometry.widthSegments);
    float cosTheta = dx / std::sqrt(dx * dx + dz * dz);
    float fLattice = f1D * (1.0f + std::pow(cosTheta, 4.0f));

    float latticeError = std::fabs(res.reactionForce_N - fLattice) / fLattice;
    CLO3D_CHECK(latticeError < 0.08f && "Measured reaction force must match triangulated XPBD lattice mechanics within 8%");

    // Verify bounded stiffening relative to uncoupled 1D continuum
    float continuumError = std::fabs(res.reactionForce_N - f1D) / f1D;
    CLO3D_CHECK(continuumError < 0.25f && "Triangulation cross-bracing stiffening must remain bounded under 25%");

    std::printf("PASS: tensile_analytical_force_match (F_meas=%.4fN, F_lattice=%.4fN [err=%.2f%%], F_1D=%.4fN [bias=+%.2f%%])\n",
                res.reactionForce_N, fLattice, latticeError * 100.0f, f1D, continuumError * 100.0f);
}

// ============================================================================
// 10. Test Cantilever Profile Monotonic Descent
// ============================================================================
static void test_cantilever_profile_monotonic_descent() {
    CantileverBendingConfig cfg;
    cfg.geometry.length_m = 0.20f;
    cfg.geometry.width_m = 0.025f;
    cfg.geometry.lengthSegments = 20;
    cfg.geometry.widthSegments = 2;
    cfg.material.bendingStiffness_Nm = 1e-4f;
    cfg.solver.frameCount = 250;

    auto res = FabricCalibrationRunner::runCantileverBending(cfg);
    CLO3D_CHECK(res.monotonicDescent && "Cantilever strip profile must decrease monotonically along +X");

    std::printf("PASS: cantilever_profile_monotonic_descent (monotonic_verified=%s, tip_drop=%.4fm)\n",
                res.monotonicDescent ? "YES" : "NO", res.tipDeflection_m);
}

// ============================================================================
// Main Harness
// ============================================================================
int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("  FABRIC CALIBRATION BENCHMARK RUNNER TESTS (ASTM D1388 / D5035)\n");
    std::printf("================================================================\n");

    test_boundary_conditions_and_zero_drift();
    test_tensile_strain_direction_and_magnitude();
    test_cantilever_bending_monotonicity_sweep();
    test_mass_isolation_in_bending();
    test_mesh_resolution_scaling_invariance();
    test_invalid_inputs_and_degeneracy_rejection();
    test_json_schema_and_units_completeness();
    test_status_not_validated_without_physical_reference();
    test_tensile_analytical_force_match();
    test_cantilever_profile_monotonic_descent();

    std::printf("================================================================\n");
    std::printf("  ALL 10 FABRIC CALIBRATION ADVERSARIAL TESTS PASSED\n");
    std::printf("================================================================\n");
    return 0;
}
