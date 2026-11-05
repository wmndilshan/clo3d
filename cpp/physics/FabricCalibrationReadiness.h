#pragma once

#include "FabricMeasurementData.h"
#include "FabricCalibrationBenchmarks.h"
#include "XPBDClothSolver.h"
#include <nlohmann/json.hpp>

#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <chrono>

namespace clo3d {

// ============================================================================
// Status and Readiness Tracking
// ============================================================================

struct SpecimenReadinessStatus {
    // 1. Ingestion & Provenance verified: Parsed, schema validated, units explicitly converted, provenance intact
    bool ingestion_verified = false;
    bool measurement_provenance_verified = false;
    bool benchmark_comparability_verified = false;

    // 2. Benchmark & Solver execution
    bool benchmark_executed = false;
    bool optimizer_executed = false;
    // Renamed from held_out_validation_passed (P1 Phase 5): this field is
    // never actually assigned anywhere in this file (readiness evaluation
    // does not run the optimizer's train/untouched-parameter split at all -
    // see FabricCalibrationOptimizer.h for that), so it always reports its
    // default (false). Kept for report-schema shape/future wiring, renamed
    // for consistency with the optimizer pipeline's corrected terminology -
    // see CalibrationRunReport::untouched_parameter_stability_passed.
    bool untouched_parameter_stability_passed = false;
    bool cpu_gpu_parity_verified = false;

    // 3. Physical validation achieved: MUST BE FALSE unless engine models anisotropic/non-linear
    // constitutive behavior and authentic primary physical data is verified.
    bool physical_validation_achieved = false;

    // Reason physical validation is blocked
    std::string physical_validation_blocker_reason;
};

struct DirectionalReadinessComparison {
    std::string direction;                 // "warp" or "weft"
    std::string test_type;                 // "ASTM_D1388_CANTILEVER" or "ASTM_D5035_TENSILE"
    std::string measured_quantity_name;    // e.g. "tangent_modulus_N_m", "flexural_rigidity_Nm", "tip_deflection_mm"
    float measured_value = 0.0f;
    std::string measured_unit;
    float simulated_value = 0.0f;
    std::string simulated_unit;
    float absolute_error = 0.0f;
    float relative_error_pct = 0.0f;
    std::string error_metric_description;  // "|sim - meas| / meas * 100%"
    std::vector<std::string> comparability_limitations;
};

struct CalibrationReadinessAssessment {
    std::string specimen_id;
    std::string fabric_name;
    std::string data_origin;
    bool is_real_physical_measurement = false;

    SpecimenReadinessStatus status;

    // Material properties extracted via explicit unit conversion
    float density_kg_m2 = 0.0f;
    float thickness_m = 0.0f;
    float warp_stretch_stiffness_N_m = 0.0f;
    float weft_stretch_stiffness_N_m = 0.0f;
    float warp_bending_stiffness_Nm = 0.0f;
    float weft_bending_stiffness_Nm = 0.0f;

    // Directional comparisons
    std::vector<DirectionalReadinessComparison> comparisons;

    // Known constitutive and calibration blockers
    std::vector<std::string> constitutive_blockers;

    // Whether data ingestion and benchmark pipeline are ready for optimizer stage
    bool ready_for_optimization_stage = false;
    std::string readiness_summary;
};

// ============================================================================
// Evaluator Implementation
// ============================================================================

class FabricCalibrationReadinessEvaluator {
public:
    static CalibrationReadinessAssessment evaluateSpecimen(const FabricSpecimenRecord& record) {
        CalibrationReadinessAssessment assessment;
        assessment.specimen_id = record.specimenId;
        assessment.fabric_name = record.name;
        assessment.data_origin = record.provenance.dataOrigin;
        assessment.is_real_physical_measurement = record.isRealPhysicalMeasurement();

        // --------------------------------------------------------------------
        // Step 1: Ingestion & Provenance Verification
        // --------------------------------------------------------------------
        ValidationResult valResult = FabricMeasurementParser::validate(record);
        if (!valResult.valid) {
            assessment.status.ingestion_verified = false;
            assessment.status.benchmark_executed = false;
            assessment.status.physical_validation_achieved = false;
            assessment.status.physical_validation_blocker_reason = "Ingestion validation failed: record has schema or physical range errors.";
            assessment.readiness_summary = "BLOCKED: Ingestion validation failed.";
            return assessment;
        }

        assessment.status.ingestion_verified = true;

        // Extract physical quantities via explicit unit conversion
        if (!UnitConverter::toKgPerM2(record.arealDensity.value, record.arealDensity.unit, assessment.density_kg_m2)) {
            assessment.status.ingestion_verified = false;
            assessment.status.physical_validation_blocker_reason = "Failed to convert areal density unit.";
            return assessment;
        }

        if (!UnitConverter::toMeters(record.thickness.value, record.thickness.unit, assessment.thickness_m)) {
            assessment.status.ingestion_verified = false;
            assessment.status.physical_validation_blocker_reason = "Failed to convert thickness unit.";
            return assessment;
        }

        // Extract directional properties
        for (const auto& td : record.tensile) {
            if (td.direction == "warp") {
                assessment.warp_stretch_stiffness_N_m = (td.initialTangentModulus_N_m > 0.0f) ?
                    td.initialTangentModulus_N_m : td.secantModulus5pct_N_m;
            } else if (td.direction == "weft") {
                assessment.weft_stretch_stiffness_N_m = (td.initialTangentModulus_N_m > 0.0f) ?
                    td.initialTangentModulus_N_m : td.secantModulus5pct_N_m;
            }
        }

        for (const auto& bd : record.bending) {
            float bNm = 0.0f;
            if (UnitConverter::toNm(bd.flexuralRigidity.value, bd.flexuralRigidity.unit, bNm)) {
                if (bd.direction == "warp") {
                    assessment.warp_bending_stiffness_Nm = bNm;
                } else if (bd.direction == "weft") {
                    assessment.weft_bending_stiffness_Nm = bNm;
                }
            }
        }

        // --------------------------------------------------------------------
        // Step 2: Benchmark Execution
        // --------------------------------------------------------------------
        bool allBenchmarksSucceeded = true;

        // Run ASTM D5035 Strip Tensile simulation for warp and weft
        auto runTensileTest = [&](const std::string& dir, float stretchK, float bendingK) {
            if (stretchK <= 0.0f) return;

            StripTensileConfig tensCfg;
            tensCfg.geometry.length_m = 0.10f;       // 100 mm gauge length
            tensCfg.geometry.width_m = 0.05f;        // 50 mm specimen width
            tensCfg.geometry.thickness_m = assessment.thickness_m;
            tensCfg.geometry.lengthSegments = 10;
            tensCfg.geometry.widthSegments = 4;
            tensCfg.material.name = assessment.specimen_id + "_" + dir;
            tensCfg.material.density_kg_m2 = assessment.density_kg_m2;
            tensCfg.material.stretchStiffness_N_m = stretchK;
            tensCfg.material.bendingStiffness_Nm = (bendingK > 0.0f) ? bendingK : 1e-5f;
            tensCfg.targetStrain = 0.05f; // 5% strain
            tensCfg.solver.substeps = 4;
            tensCfg.solver.iterationsPerSubstep = 10;
            tensCfg.solver.frameCount = 200;

            StripTensileResult tensRes = FabricCalibrationRunner::runStripTensile(tensCfg);
            if (tensRes.status == BenchmarkStatus::FAIL) {
                allBenchmarksSucceeded = false;
                return;
            }

            DirectionalReadinessComparison comp;
            comp.direction = dir;
            comp.test_type = "ASTM_D5035_TENSILE";
            comp.measured_quantity_name = "effective_tangent_modulus_N_m";
            comp.measured_value = stretchK;
            comp.measured_unit = "N/m";
            comp.simulated_value = tensRes.effectiveTangentModulus_N_m;
            comp.simulated_unit = "N/m";
            comp.absolute_error = std::fabs(comp.simulated_value - comp.measured_value);
            comp.relative_error_pct = (comp.measured_value > 1e-6f) ?
                (comp.absolute_error / comp.measured_value * 100.0f) : 0.0f;
            comp.error_metric_description = "|simulated - measured| / measured * 100%";
            comp.comparability_limitations.push_back(
                "XPBD triangular mesh cross-bracing induces diagonal stiffening (+15%..+20% line tension) relative to 1D continuum elasticity."
            );
            comp.comparability_limitations.push_back(
                "Real textiles exhibit non-linear crimp decrimping J-curves; current solver assumes linear compliance."
            );
            assessment.comparisons.push_back(comp);
        };

        runTensileTest("warp", assessment.warp_stretch_stiffness_N_m, assessment.warp_bending_stiffness_Nm);
        runTensileTest("weft", assessment.weft_stretch_stiffness_N_m, assessment.weft_bending_stiffness_Nm);

        // Run ASTM D1388 Cantilever Bending simulation for warp and weft
        auto runBendingTest = [&](const std::string& dir, float stretchK, float bendingK) {
            if (bendingK <= 0.0f) return;

            // Determine appropriate overhang length from physical record or standard 41.5 deg regime (35-45 mm)
            float overhangM = 0.035f;
            for (const auto& bd : record.bending) {
                if (bd.direction == dir && bd.overhangLength.isValid()) {
                    UnitConverter::toMeters(bd.overhangLength.value, bd.overhangLength.unit, overhangM);
                }
            }

            CantileverBendingConfig bendCfg;
            bendCfg.geometry.length_m = overhangM;
            bendCfg.geometry.width_m = 0.025f;       // 25 mm standard width
            bendCfg.geometry.thickness_m = assessment.thickness_m;
            bendCfg.geometry.lengthSegments = 10;
            bendCfg.geometry.widthSegments = 2;
            bendCfg.material.name = assessment.specimen_id + "_" + dir;
            bendCfg.material.density_kg_m2 = assessment.density_kg_m2;
            bendCfg.material.stretchStiffness_N_m = (stretchK > 0.0f) ? stretchK : 1000.0f;
            bendCfg.material.bendingStiffness_Nm = bendingK;
            bendCfg.solver.substeps = 4;
            bendCfg.solver.iterationsPerSubstep = 10;
            bendCfg.solver.frameCount = 200;

            CantileverBendingResult bendRes = FabricCalibrationRunner::runCantileverBending(bendCfg);
            if (bendRes.status == BenchmarkStatus::FAIL) {
                allBenchmarksSucceeded = false;
                return;
            }

            DirectionalReadinessComparison comp;
            comp.direction = dir;
            comp.test_type = "ASTM_D1388_CANTILEVER";
            comp.measured_quantity_name = "flexural_rigidity_B_uNm";
            comp.measured_value = bendingK * 1e6f; // convert to uN*m for human-readable display
            comp.measured_unit = "uN*m";

            // Peirce Cantilever back-calculation (ASTM D1388 standard: B = q * c^3)
            float effectiveB_uNm = bendRes.peirceFlexuralRigidity_Nm * 1e6f;
            if (effectiveB_uNm <= 0.0f) {
                // Fallback to Euler-Bernoulli linear reference if small deflection
                float q = assessment.density_kg_m2 * 9.81f;
                float Leff = bendRes.effectiveOverhangLength_m;
                float delta = std::max(bendRes.tipDeflection_m, 1e-4f);
                effectiveB_uNm = ((q * Leff * Leff * Leff * Leff) / (8.0f * delta)) * 1e6f;
            }

            comp.simulated_value = effectiveB_uNm;
            comp.simulated_unit = "uN*m";
            comp.absolute_error = std::fabs(comp.simulated_value - comp.measured_value);
            comp.relative_error_pct = (comp.measured_value > 1e-6f) ?
                (comp.absolute_error / comp.measured_value * 100.0f) : 0.0f;
            comp.error_metric_description = "|effective_simulated_peirce_B - input_measured_B| / input_measured_B * 100%";
            comp.comparability_limitations.push_back(
                "Peirce cantilever standard calculation (B = rho * g * c^3) in ASTM D1388 41.5-deg regime."
            );
            comp.comparability_limitations.push_back(
                "XPBD dihedral bending uses scalar linear hinge compliance without friction hysteresis (2HB)."
            );
            assessment.comparisons.push_back(comp);
        };

        runBendingTest("warp", assessment.warp_stretch_stiffness_N_m, assessment.warp_bending_stiffness_Nm);
        runBendingTest("weft", assessment.weft_stretch_stiffness_N_m, assessment.weft_bending_stiffness_Nm);

        assessment.status.benchmark_executed = allBenchmarksSucceeded && !assessment.comparisons.empty();

        // --------------------------------------------------------------------
        // Step 3: Constitutive Blocker Analysis & Readiness Audit
        // --------------------------------------------------------------------
        // Check for Anisotropy
        if (assessment.warp_stretch_stiffness_N_m > 0.0f && assessment.weft_stretch_stiffness_N_m > 0.0f) {
            float stretchAnisotropyRatio = assessment.warp_stretch_stiffness_N_m / assessment.weft_stretch_stiffness_N_m;
            if (std::fabs(stretchAnisotropyRatio - 1.0f) > 0.10f) {
                std::ostringstream ss;
                ss << "Tensile anisotropy detected: Warp/Weft stiffness ratio = "
                   << std::fixed << std::setprecision(2) << stretchAnisotropyRatio
                   << ". Current XPBDClothSolver is isotropic and cannot simultaneously represent distinct warp/weft moduli in 2D cloth meshes.";
                assessment.constitutive_blockers.push_back(ss.str());
            }
        }

        if (assessment.warp_bending_stiffness_Nm > 0.0f && assessment.weft_bending_stiffness_Nm > 0.0f) {
            float bendingAnisotropyRatio = assessment.warp_bending_stiffness_Nm / assessment.weft_bending_stiffness_Nm;
            if (std::fabs(bendingAnisotropyRatio - 1.0f) > 0.10f) {
                std::ostringstream ss;
                ss << "Bending anisotropy detected: Warp/Weft flexural rigidity ratio = "
                   << std::fixed << std::setprecision(2) << bendingAnisotropyRatio
                   << ". Current solver applies a uniform dihedral bending compliance across all mesh edges.";
                assessment.constitutive_blockers.push_back(ss.str());
            }
        }

        // Check for non-linear strain and hysteresis data
        for (const auto& td : record.tensile) {
            if (td.rawCurve.size() > 2) {
                assessment.constitutive_blockers.push_back(
                    "Non-linear tensile raw curve present in dataset (" + td.direction + "), but solver uses linear Hookean distance constraints."
                );
                break;
            }
        }

        for (const auto& bd : record.bending) {
            if (bd.hysteresis2HB.isValid() && bd.hysteresis2HB.value > 0.0f) {
                assessment.constitutive_blockers.push_back(
                    "Bending hysteresis (2HB = " + std::to_string(bd.hysteresis2HB.value) + " " + bd.hysteresis2HB.unit +
                    ") measured, but solver lacks friction damping / plasticity."
                );
                break;
            }
        }

        // Optimization stage status
        assessment.constitutive_blockers.push_back(
            "Inverse parameter optimization / automatic fitting stage is not yet implemented (deferred to future calibration stage)."
        );

        // Physical validation MUST REMAIN FALSE
        assessment.status.physical_validation_achieved = false;
        assessment.status.physical_validation_blocker_reason =
            "Physical validation BLOCKED: Engine lacks anisotropic cloth formulation, non-linear tensile/bending models, and inverse parameter optimizer.";

        // Is the pipeline ready for the optimizer stage?
        // Ready means: ingestion verified, units explicitly converted, benchmarks execute stably, and gaps are formally identified.
        assessment.ready_for_optimization_stage = assessment.status.ingestion_verified && assessment.status.benchmark_executed;

        if (assessment.ready_for_optimization_stage) {
            assessment.readiness_summary =
                "CALIBRATION READY (Ingestion Verified, Benchmark Executed, Physical Validation BLOCKED by Constitutive Gaps)";
        } else {
            assessment.readiness_summary =
                "NOT READY: Ingestion or benchmark execution incomplete.";
        }

        return assessment;
    }

    static CalibrationReadinessAssessment evaluateFromJSON(const std::string& jsonString) {
        FabricSpecimenRecord record;
        ValidationResult valResult;
        bool ok = FabricMeasurementParser::parseJSON(jsonString, record, valResult);
        if (!ok || !valResult.valid) {
            CalibrationReadinessAssessment assessment;
            assessment.status.ingestion_verified = false;
            assessment.status.benchmark_executed = false;
            assessment.status.physical_validation_achieved = false;
            assessment.status.physical_validation_blocker_reason = "JSON parse error or schema invalidation.";
            assessment.readiness_summary = "BLOCKED: JSON parsing failed.";
            return assessment;
        }
        return evaluateSpecimen(record);
    }

    static CalibrationReadinessAssessment evaluateFile(const std::string& filePath) {
        std::ifstream file(filePath);
        if (!file.is_open()) {
            CalibrationReadinessAssessment assessment;
            assessment.specimen_id = filePath;
            assessment.status.ingestion_verified = false;
            assessment.status.benchmark_executed = false;
            assessment.status.physical_validation_achieved = false;
            assessment.status.physical_validation_blocker_reason = "File not found: " + filePath;
            assessment.readiness_summary = "BLOCKED: File I/O failure.";
            return assessment;
        }

        std::stringstream buffer;
        buffer << file.rdbuf();
        return evaluateFromJSON(buffer.str());
    }

    static nlohmann::json exportReportToJSON(const std::vector<CalibrationReadinessAssessment>& assessments) {
        nlohmann::json root;
        root["$schema"] = "https://clo3d.internal/schemas/calibration_readiness_report_v1.json";
        root["report_version"] = "1.0.0";
        root["timestamp"] = "2026-09-17T12:00:00Z";
        root["platform"] = "CLO3D Physical Calibration Pipeline (P1 Wave 3)";

        nlohmann::json specs = nlohmann::json::array();
        for (const auto& a : assessments) {
            nlohmann::json j;
            j["specimen_id"] = a.specimen_id;
            j["fabric_name"] = a.fabric_name;
            j["data_origin"] = a.data_origin;
            j["is_real_physical_measurement"] = a.is_real_physical_measurement;

            j["status"] = {
                {"ingestion_verified", a.status.ingestion_verified},
                {"measurement_provenance_verified", a.status.measurement_provenance_verified},
                {"benchmark_comparability_verified", a.status.benchmark_comparability_verified},
                {"benchmark_executed", a.status.benchmark_executed},
                {"optimizer_executed", a.status.optimizer_executed},
                {"untouched_parameter_stability_passed", a.status.untouched_parameter_stability_passed},
                {"cpu_gpu_parity_verified", a.status.cpu_gpu_parity_verified},
                {"physical_validation_achieved", a.status.physical_validation_achieved},
                {"physical_validation_blocker_reason", a.status.physical_validation_blocker_reason}
            };

            j["material_mapping"] = {
                {"density_kg_m2", a.density_kg_m2},
                {"thickness_m", a.thickness_m},
                {"warp_stretch_stiffness_N_m", a.warp_stretch_stiffness_N_m},
                {"weft_stretch_stiffness_N_m", a.weft_stretch_stiffness_N_m},
                {"warp_bending_stiffness_Nm", a.warp_bending_stiffness_Nm},
                {"weft_bending_stiffness_Nm", a.weft_bending_stiffness_Nm}
            };

            nlohmann::json comps = nlohmann::json::array();
            for (const auto& c : a.comparisons) {
                nlohmann::json cj;
                cj["direction"] = c.direction;
                cj["test_type"] = c.test_type;
                cj["measured_quantity"] = c.measured_quantity_name;
                cj["measured_value"] = c.measured_value;
                cj["measured_unit"] = c.measured_unit;
                cj["simulated_value"] = c.simulated_value;
                cj["simulated_unit"] = c.simulated_unit;
                cj["absolute_error"] = c.absolute_error;
                cj["relative_error_pct"] = c.relative_error_pct;
                cj["error_metric_description"] = c.error_metric_description;
                cj["comparability_limitations"] = c.comparability_limitations;
                comps.push_back(cj);
            }
            j["benchmark_comparisons"] = comps;

            j["constitutive_blockers"] = a.constitutive_blockers;
            j["ready_for_optimization_stage"] = a.ready_for_optimization_stage;
            j["readiness_summary"] = a.readiness_summary;

            specs.push_back(j);
        }

        root["specimens"] = specs;
        return root;
    }
};

} // namespace clo3d
