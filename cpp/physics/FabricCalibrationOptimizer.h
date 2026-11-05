#pragma once

#include "FabricMeasurementData.h"
#include "FabricCalibrationBenchmarks.h"
#include "XPBDClothSolver.h"
#include <nlohmann/json.hpp>

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <iomanip>

namespace clo3d {

// ============================================================================
// Calibration Data Structures & Bounds
// ============================================================================

// Explicit per-parameter calibration status (P1 Phase 5 remediation).
// Previously every parameter in CalibrationParameters was reported the same
// way regardless of whether it was actually searched by the optimizer,
// backed by any measurement, or ever wired to a constructed CalibrationTarget
// at all - so a genuinely-fitted parameter (stretch_warp) and a never-touched,
// never-measured one (shear_stiffness_N_m) looked symmetric in the report.
enum class ParameterCalibrationStatus {
    FITTED,          // actually searched by optimizeParam() against a real training target this run
    FIXED,           // measurement/prior exists and was used to initialize the parameter, but it was
                      // never searched by the optimizer this run (currently true of weft stretch/bending
                      // whenever the weft-training branch does not fire - see calibrate())
    UNIDENTIFIABLE,   // no CalibrationTarget of any test_type in this pipeline responds to this parameter
                      // (currently always true of shear_stiffness_N_m - see FabricCalibrationOptimizer.h
                      // calibrate(): no BIAS_EXTENSION_SHEAR/ASTM_D5035_BIAS_SHEAR target is ever built,
                      // and runBiasExtension() would not provide a decoupled shear measurement even if it
                      // were - see its own documentation in FabricCalibrationBenchmarks.h)
    NOT_AVAILABLE    // the specimen record contains no measurement for this direction/parameter at all
};

inline std::string parameterCalibrationStatusToString(ParameterCalibrationStatus s) {
    switch (s) {
        case ParameterCalibrationStatus::FITTED: return "FITTED";
        case ParameterCalibrationStatus::FIXED: return "FIXED";
        case ParameterCalibrationStatus::UNIDENTIFIABLE: return "UNIDENTIFIABLE";
        case ParameterCalibrationStatus::NOT_AVAILABLE: return "NOT_AVAILABLE";
        default: return "UNKNOWN";
    }
}

// Local finite-difference Jacobian of per-target relative error with respect
// to each calibration parameter, evaluated at a single fixed point (the
// fitted parameters). This is NOT a global identifiability proof: it is a
// local, point-wise linearization, exactly like the existing one-at-a-time
// (OAT) sensitivity analysis, but computed per-target (not just aggregated
// into one scalar loss) so that near-collinear parameter columns - i.e.
// parameters that move every observable in a near-identical way, and are
// therefore confounded with each other at this point - can be detected via
// cosine similarity. A single local Jacobian cannot distinguish "genuinely
// well-identified" from "identifiable only along a direction we happened not
// to test"; it can only report what IS observable from the executed
// evaluations. See FabricCalibrationOptimizer.h::computeJointSensitivityJacobian.
struct ParameterCorrelationEntry {
    std::string paramA;
    std::string paramB;
    float cosineSimilarity = 0.0f;  // in [-1,1]; |value| close to 1 => near-collinear (confounded) at this point
};

struct JointSensitivityJacobian {
    std::vector<std::string> parameterNames;
    std::vector<std::string> targetLabels;          // e.g. "warp/ASTM_D5035_TENSILE"
    std::vector<std::vector<float>> jacobian;        // jacobian[targetIdx][paramIdx] = d(relative_error)/d(ln param)
    std::vector<ParameterCorrelationEntry> parameterCorrelations;
    std::string methodologyNote =
        "LOCAL finite-difference Jacobian evaluated at the fitted parameter point. "
        "This is NOT a global identifiability proof - it characterizes only the "
        "linearized, point-wise behavior of the executed benchmark set, using the "
        "existing deterministic CPU simulator. Near-collinear parameter columns "
        "(|cosineSimilarity| close to 1) indicate the corresponding parameters are "
        "confounded at this point given the current target set, not that they are "
        "confounded everywhere.";
};

struct OptimizerParameterBounds {
    float min_stretch_N_m = 10.0f;
    float max_stretch_N_m = 10000.0f;
    float min_bending_Nm = 1e-7f;
    float max_bending_Nm = 1e-2f;
    float min_shear_N_m = 5.0f;
    float max_shear_N_m = 5000.0f;
};

struct CalibrationParameters {
    float stretch_warp_N_m = 1000.0f;
    float stretch_weft_N_m = 1000.0f;
    float shear_stiffness_N_m = 250.0f;
    float bending_warp_Nm = 1e-4f;
    float bending_weft_Nm = 1e-4f;

    void clamp(const OptimizerParameterBounds& b) {
        stretch_warp_N_m = std::clamp(stretch_warp_N_m, b.min_stretch_N_m, b.max_stretch_N_m);
        stretch_weft_N_m = std::clamp(stretch_weft_N_m, b.min_stretch_N_m, b.max_stretch_N_m);
        shear_stiffness_N_m = std::clamp(shear_stiffness_N_m, b.min_shear_N_m, b.max_shear_N_m);
        bending_warp_Nm = std::clamp(bending_warp_Nm, b.min_bending_Nm, b.max_bending_Nm);
        bending_weft_Nm = std::clamp(bending_weft_Nm, b.min_bending_Nm, b.max_bending_Nm);
    }
};

struct CalibrationTarget {
    std::string specimen_id;
    std::string direction;           // "warp" or "weft"
    std::string test_type;           // "ASTM_D5035_TENSILE" or "ASTM_D1388_CANTILEVER"
    float target_value = 0.0f;
    std::string target_unit;
    float specimen_overhang_or_gauge_m = 0.05f;
    float target_strain = 0.05f;
    float weight = 1.0f;
    bool is_training = true;         // true = training set, false = held-out evaluation
};

struct TargetEvaluation {
    CalibrationTarget target;
    float simulated_value = 0.0f;
    std::string simulated_unit;
    float absolute_error = 0.0f;
    float relative_error_pct = 0.0f;
};

struct CalibrationRunReport {
    std::string run_id;
    std::string specimen_id;
    std::string data_origin;
    bool is_synthetic_fixture = false;

    // Status Fields required by Wave 4 & 5 specification
    bool measurement_provenance_verified = false;
    bool benchmark_comparability_verified = false;
    bool optimizer_executed = false;

    // P1 Phase 5 rename: this was previously named held_out_validation_passed,
    // which implied genuine unseen-data generalization. It does NOT provide
    // that: (a) the repository has only 2 non-synthetic independent
    // specimens (see Phase 1 dataset-independence audit), too few for a
    // meaningful specimen-level holdout, and (b) even with more specimens,
    // cross-specimen holdout is the wrong experimental design for per-
    // specimen material constants (each fabric has its own true warp/weft
    // values; there is no shared cross-fabric function whose generalization
    // a holdout would test). What this field actually measures: the
    // "held-out" (weft) parameters are initialized directly from the
    // specimen's own weft measurement and never touched by the optimizer, so
    // this checks whether fitting the WARP-training parameters caused the
    // loss against the (untouched, already-correct) weft parameters to get
    // meaningfully worse - a regression-safety check, not a generalization
    // test. See test_negative_control_untouched_parameter_stability for a
    // demonstration that this check has real detection power for its actual
    // (narrower) purpose.
    bool untouched_parameter_stability_passed = false;

    bool cpu_gpu_parity_verified = false;
    bool physical_validation_achieved = false;
    std::string physical_validation_status_reason;

    // Parameters and loss
    CalibrationParameters initial_parameters;
    CalibrationParameters fitted_parameters;
    float initial_training_loss = 0.0f;
    float final_training_loss = 0.0f;
    // Renamed alongside untouched_parameter_stability_passed above.
    float initial_untouched_target_loss = 0.0f;
    float final_untouched_target_loss = 0.0f;

    int iterations_executed = 0;
    bool converged = false;

    std::vector<TargetEvaluation> baseline_evaluations;
    std::vector<TargetEvaluation> fitted_evaluations;

    std::map<std::string, float> parameter_sensitivities; // OAT sensitivity dLoss / d(ln p)
    std::vector<std::string> identifiability_notes;
    std::vector<std::string> audit_notes;

    // P1 Phase 5 additions: explicit per-parameter status (see
    // ParameterCalibrationStatus above) and a local joint-sensitivity
    // Jacobian, kept separate from (not replacing) the existing OAT
    // sensitivity analysis.
    std::map<std::string, ParameterCalibrationStatus> parameter_status;
    JointSensitivityJacobian joint_sensitivity;
};

// ============================================================================
// Calibration Optimizer Engine
// ============================================================================

class FabricCalibrationOptimizer {
public:
    static TargetEvaluation evaluateTarget(const CalibrationTarget& target,
                                           const CalibrationParameters& params,
                                           float density_kg_m2,
                                           float thickness_m) {
        TargetEvaluation eval;
        eval.target = target;
        eval.simulated_unit = target.target_unit;

        XPBDClothSolver::OrthotropicMaterialInput oMat;
        oMat.density_kg_m2 = density_kg_m2;
        oMat.stretch_warp_N_m = params.stretch_warp_N_m;
        oMat.stretch_weft_N_m = params.stretch_weft_N_m;
        oMat.shear_stiffness_N_m = params.shear_stiffness_N_m;
        oMat.bending_warp_Nm = params.bending_warp_Nm;
        oMat.bending_weft_Nm = params.bending_weft_Nm;

        if (target.test_type == "ASTM_D5035_TENSILE") {
            StripTensileConfig tensCfg;
            tensCfg.useOrthotropic = true;
            tensCfg.orthotropicMaterial = oMat;
            tensCfg.geometry.length_m = target.specimen_overhang_or_gauge_m > 0.0f ? target.specimen_overhang_or_gauge_m : 0.10f;
            tensCfg.geometry.width_m = 0.05f;
            tensCfg.geometry.thickness_m = thickness_m > 0.0f ? thickness_m : 0.0004f;
            tensCfg.geometry.lengthSegments = 10;
            tensCfg.geometry.widthSegments = 4;
            tensCfg.targetStrain = target.target_strain > 0.0f ? target.target_strain : 0.05f;
            tensCfg.solver.substeps = 4;
            tensCfg.solver.iterationsPerSubstep = 8;
            tensCfg.solver.frameCount = 60;

            // Orient tension along warp or weft
            if (target.direction == "weft") {
                tensCfg.warpDirectionUV = Vec2(0.0f, 1.0f); // rotate by 90 deg so length is along weft
            } else {
                tensCfg.warpDirectionUV = Vec2(1.0f, 0.0f); // length along warp
            }

            StripTensileResult res = FabricCalibrationRunner::runStripTensile(tensCfg);
            eval.simulated_value = res.effectiveTangentModulus_N_m;
        } else if (target.test_type == "ASTM_D1388_CANTILEVER") {
            CantileverBendingConfig bendCfg;
            bendCfg.useOrthotropic = true;
            bendCfg.orthotropicMaterial = oMat;
            // Use proper physical overhang length to prevent geometric post-buckling collapse
            bendCfg.geometry.length_m = target.specimen_overhang_or_gauge_m > 0.0f ? target.specimen_overhang_or_gauge_m : 0.040f;
            bendCfg.geometry.width_m = 0.025f;
            bendCfg.geometry.thickness_m = thickness_m > 0.0f ? thickness_m : 0.0004f;
            bendCfg.geometry.lengthSegments = 10;
            bendCfg.geometry.widthSegments = 2;
            bendCfg.solver.substeps = 4;
            bendCfg.solver.iterationsPerSubstep = 8;
            bendCfg.solver.frameCount = 80;

            if (target.direction == "weft") {
                bendCfg.warpDirectionUV = Vec2(0.0f, 1.0f); // length along weft
            } else {
                bendCfg.warpDirectionUV = Vec2(1.0f, 0.0f); // length along warp
            }

            CantileverBendingResult res = FabricCalibrationRunner::runCantileverBending(bendCfg);
            // If target unit is uN*m, back-calculate effective flexural rigidity via Peirce's formula
            if (target.target_unit == "uN*m" || target.target_unit == "uNm") {
                eval.simulated_value = res.peirceFlexuralRigidity_Nm * 1e6f;
                if (eval.simulated_value <= 0.0f) {
                    // Fallback to Euler-Bernoulli if small deflection
                    float q = density_kg_m2 * 9.81f;
                    float Leff = res.effectiveOverhangLength_m;
                    float delta = std::max(res.tipDeflection_m, 1e-4f);
                    eval.simulated_value = ((q * Leff * Leff * Leff * Leff) / (8.0f * delta)) * 1e6f;
                }
            } else {
                eval.simulated_value = res.tipDeflection_mm;
            }
        } else if (target.test_type == "BIAS_EXTENSION_SHEAR" || target.test_type == "ASTM_D5035_BIAS_SHEAR") {
            BiasExtensionConfig biasCfg;
            biasCfg.useOrthotropic = true;
            biasCfg.orthotropicMaterial = oMat;
            biasCfg.geometry.length_m = target.specimen_overhang_or_gauge_m > 0.0f ? target.specimen_overhang_or_gauge_m : 0.10f;
            biasCfg.geometry.width_m = 0.05f;
            biasCfg.geometry.thickness_m = thickness_m > 0.0f ? thickness_m : 0.0004f;
            biasCfg.geometry.lengthSegments = 10;
            biasCfg.geometry.widthSegments = 4;
            biasCfg.targetStrain = target.target_strain > 0.0f ? target.target_strain : 0.05f;
            biasCfg.solver.substeps = 4;
            biasCfg.solver.iterationsPerSubstep = 8;
            biasCfg.solver.frameCount = 60;

            BiasExtensionResult res = FabricCalibrationRunner::runBiasExtension(biasCfg);
            eval.simulated_value = res.effectiveShearModulus_N_m;
        }

        eval.absolute_error = std::fabs(eval.simulated_value - target.target_value);
        eval.relative_error_pct = (target.target_value > 1e-6f) ?
            (eval.absolute_error / target.target_value * 100.0f) : 0.0f;

        return eval;
    }

    static float computeLoss(const std::vector<CalibrationTarget>& targets,
                             const CalibrationParameters& params,
                             float density,
                             float thickness,
                             bool trainingOnly) {
        float totalLoss = 0.0f;
        float totalWeight = 0.0f;

        for (const auto& tgt : targets) {
            if (trainingOnly && !tgt.is_training) continue;
            if (!trainingOnly && tgt.is_training) continue;

            TargetEvaluation ev = evaluateTarget(tgt, params, density, thickness);
            if (tgt.target_value > 1e-6f) {
                float relErr = ev.absolute_error / tgt.target_value;
                totalLoss += tgt.weight * (relErr * relErr);
                totalWeight += tgt.weight;
            }
        }

        return (totalWeight > 0.0f) ? (totalLoss / totalWeight) : 0.0f;
    }

    // Extracted from calibrate() (P1 Phase 5) so tests can construct the
    // exact same target set calibrate() would use and evaluate custom/
    // deliberately-corrupted parameter values against it directly - needed
    // for a genuine negative-control test of untouched_parameter_stability
    // (see test_negative_control_untouched_parameter_stability). Behavior
    // is unchanged from the code previously inlined in calibrate().
    static std::vector<CalibrationTarget> buildTargets(const FabricSpecimenRecord& record) {
        std::vector<CalibrationTarget> targets;

        for (const auto& td : record.tensile) {
            if (td.direction == "warp") {
                CalibrationTarget tgt;
                tgt.specimen_id = record.specimenId;
                tgt.direction = "warp";
                tgt.test_type = "ASTM_D5035_TENSILE";
                tgt.target_value = (td.initialTangentModulus_N_m > 0.0f) ? td.initialTangentModulus_N_m : td.secantModulus5pct_N_m;
                tgt.target_unit = "N/m";
                tgt.target_strain = 0.05f;
                tgt.weight = 1.0f;
                tgt.is_training = true;
                targets.push_back(tgt);
            } else if (td.direction == "weft") {
                // Untouched-parameter-stability target: Weft Tensile
                CalibrationTarget tgt;
                tgt.specimen_id = record.specimenId;
                tgt.direction = "weft";
                tgt.test_type = "ASTM_D5035_TENSILE";
                tgt.target_value = (td.initialTangentModulus_N_m > 0.0f) ? td.initialTangentModulus_N_m : td.secantModulus5pct_N_m;
                tgt.target_unit = "N/m";
                tgt.target_strain = 0.05f;
                tgt.weight = 1.0f;
                tgt.is_training = false;
                targets.push_back(tgt);
            }
        }

        for (const auto& bd : record.bending) {
            float bNm = 0.0f;
            UnitConverter::toNm(bd.flexuralRigidity.value, bd.flexuralRigidity.unit, bNm);
            float overhangM = 0.035f;
            if (bd.overhangLength.isValid()) {
                UnitConverter::toMeters(bd.overhangLength.value, bd.overhangLength.unit, overhangM);
            }

            if (bd.direction == "warp") {
                CalibrationTarget tgt;
                tgt.specimen_id = record.specimenId;
                tgt.direction = "warp";
                tgt.test_type = "ASTM_D1388_CANTILEVER";
                tgt.target_value = bNm * 1e6f;
                tgt.target_unit = "uN*m";
                tgt.specimen_overhang_or_gauge_m = overhangM;
                tgt.weight = 1.0f;
                tgt.is_training = true;
                targets.push_back(tgt);
            } else if (bd.direction == "weft") {
                CalibrationTarget tgt;
                tgt.specimen_id = record.specimenId;
                tgt.direction = "weft";
                tgt.test_type = "ASTM_D1388_CANTILEVER";
                tgt.target_value = bNm * 1e6f;
                tgt.target_unit = "uN*m";
                tgt.specimen_overhang_or_gauge_m = overhangM;
                tgt.weight = 1.0f;
                tgt.is_training = false;
                targets.push_back(tgt);
            }
        }

        return targets;
    }

    static CalibrationParameters initializeParameters(const FabricSpecimenRecord& record,
                                                       const OptimizerParameterBounds& bounds) {
        CalibrationParameters params;
        for (const auto& td : record.tensile) {
            float val = (td.initialTangentModulus_N_m > 0.0f) ? td.initialTangentModulus_N_m : td.secantModulus5pct_N_m;
            if (td.direction == "warp") params.stretch_warp_N_m = val;
            if (td.direction == "weft") params.stretch_weft_N_m = val;
        }
        for (const auto& bd : record.bending) {
            float bNm = 0.0f;
            UnitConverter::toNm(bd.flexuralRigidity.value, bd.flexuralRigidity.unit, bNm);
            if (bd.direction == "warp") params.bending_warp_Nm = bNm;
            if (bd.direction == "weft") params.bending_weft_Nm = bNm;
        }
        params.clamp(bounds);
        return params;
    }

    static CalibrationRunReport calibrate(const FabricSpecimenRecord& record,
                                          const OptimizerParameterBounds& bounds = {},
                                          int maxIterations = 15) {
        CalibrationRunReport report;
        report.run_id = "CALIB_" + record.specimenId + "_W4";
        report.specimen_id = record.specimenId;
        report.data_origin = record.provenance.dataOrigin;
        report.is_synthetic_fixture = (record.provenance.dataOrigin == "ILLUSTRATIVE_SYNTHETIC_FIXTURE" ||
                                       record.provenance.dataOrigin == "SYNTHETIC_SIMULATED");

        // 1. Audit Check: Provenance & Comparability
        if (record.isRealPhysicalMeasurement()) {
            report.measurement_provenance_verified = record.provenance.provenanceVerified;
            report.audit_notes.push_back(
                "Primary source: " + record.provenance.laboratoryOrSource + "; Operator: " + record.provenance.operatorName
            );
            if (!record.provenance.provenanceVerified) {
                report.audit_notes.push_back(
                    "Provenance audit: " + record.provenance.provenanceAudit + " - " + record.provenance.auditReason
                );
                report.benchmark_comparability_verified = false;
                report.physical_validation_status_reason =
                    "PHYSICAL_VALIDATION_BLOCKED: Record marked UNVERIFIED (" + record.provenance.provenanceAudit + "). Literature-derived summary values with reconstructed raw curves cannot claim physical validation.";
            } else {
                report.benchmark_comparability_verified = false; // KES-FB / FAST test protocols differ from ASTM standards
                report.physical_validation_status_reason =
                    "PHYSICAL_VALIDATION_BLOCKED: Literature summary values verified, but raw curves are literature-derived approximations and test methods differ from standard ASTM D5035 / D1388.";
            }
        } else {
            report.measurement_provenance_verified = false;
            report.benchmark_comparability_verified = true; // Synthetic analytical fixture is matched to ideal solver equations
            report.physical_validation_status_reason =
                "SYNTHETIC_ONLY: Specimen is an illustrative synthetic fixture; physical validation is strictly forbidden.";
        }

        // Convert physical units
        float density_kg_m2 = 0.15f;
        UnitConverter::toKgPerM2(record.arealDensity.value, record.arealDensity.unit, density_kg_m2);
        float thickness_m = 0.0004f;
        UnitConverter::toMeters(record.thickness.value, record.thickness.unit, thickness_m);

        // 2. Build Targets with Training vs Untouched-Parameter Split, and
        // initialize parameters - see buildTargets()/initializeParameters()
        // above (extracted, behavior unchanged).
        std::vector<CalibrationTarget> targets = buildTargets(record);
        CalibrationParameters currentParams = initializeParameters(record, bounds);
        report.initial_parameters = currentParams;

        // Baseline evaluations
        for (const auto& tgt : targets) {
            report.baseline_evaluations.push_back(evaluateTarget(tgt, currentParams, density_kg_m2, thickness_m));
        }
        report.initial_training_loss = computeLoss(targets, currentParams, density_kg_m2, thickness_m, true);
        report.initial_untouched_target_loss = computeLoss(targets, currentParams, density_kg_m2, thickness_m, false);

        // Whether weft is actually in the training set (and therefore will be
        // searched by the optimizer below) is determined once, from the
        // targets list itself - not recomputed per-iteration, since it cannot
        // change during optimization. Hoisted out of the loop (was previously
        // recomputed identically on every iteration) so it can also drive
        // report.parameter_status after the loop.
        bool hasWeftTraining = false;
        for (const auto& t : targets) if (t.is_training && t.direction == "weft") hasWeftTraining = true;

        // 3. Coordinate Descent Optimization on Training Targets
        // Fits [stretch_warp_N_m, bending_warp_Nm], and additionally
        // [stretch_weft_N_m, bending_weft_Nm] only if hasWeftTraining (see
        // above) - shear_stiffness_N_m is never searched (see §4/UNIDENTIFIABLE
        // status assignment below: no constructed CalibrationTarget in this
        // function responds to it).
        int iter = 0;
        float currentLoss = report.initial_training_loss;

        for (iter = 0; iter < maxIterations; ++iter) {
            float prevLoss = currentLoss;

            // Step 1: Optimize stretch_warp
            auto optimizeParam = [&](float& param, float pMin, float pMax, float stepFrac) {
                float bestP = param;
                float bestL = currentLoss;
                float candidates[4] = {
                    std::clamp(param * (1.0f - stepFrac), pMin, pMax),
                    param,
                    std::clamp(param * (1.0f + stepFrac), pMin, pMax),
                    std::clamp(param * (1.0f + 2.0f * stepFrac), pMin, pMax)
                };
                for (float c : candidates) {
                    float orig = param;
                    param = c;
                    float l = computeLoss(targets, currentParams, density_kg_m2, thickness_m, true);
                    if (l < bestL) {
                        bestL = l;
                        bestP = c;
                    }
                    param = orig;
                }
                param = bestP;
                currentLoss = bestL;
            };

            optimizeParam(currentParams.stretch_warp_N_m, bounds.min_stretch_N_m, bounds.max_stretch_N_m, 0.15f / (1.0f + iter));
            optimizeParam(currentParams.bending_warp_Nm, bounds.min_bending_Nm, bounds.max_bending_Nm, 0.20f / (1.0f + iter));

            // Also fit weft parameters on training targets if weft is included in training
            if (hasWeftTraining) {
                optimizeParam(currentParams.stretch_weft_N_m, bounds.min_stretch_N_m, bounds.max_stretch_N_m, 0.15f / (1.0f + iter));
                optimizeParam(currentParams.bending_weft_Nm, bounds.min_bending_Nm, bounds.max_bending_Nm, 0.20f / (1.0f + iter));
            }

            if (std::fabs(prevLoss - currentLoss) < 1e-4f) {
                break;
            }
        }

        report.iterations_executed = iter + 1;
        report.converged = (report.iterations_executed < maxIterations);
        report.fitted_parameters = currentParams;
        report.optimizer_executed = true;

        // Evaluate fitted targets
        for (const auto& tgt : targets) {
            report.fitted_evaluations.push_back(evaluateTarget(tgt, currentParams, density_kg_m2, thickness_m));
        }
        report.final_training_loss = computeLoss(targets, currentParams, density_kg_m2, thickness_m, true);
        report.final_untouched_target_loss = computeLoss(targets, currentParams, density_kg_m2, thickness_m, false);

        // Check untouched-parameter stability (see the field's own doc
        // comment in CalibrationRunReport for why this is NOT genuine
        // held-out generalization validation).
        report.untouched_parameter_stability_passed =
            (report.final_untouched_target_loss <= report.initial_untouched_target_loss * 1.10f);

        // Physical validation achieved? (Strict check!)
        report.physical_validation_achieved = (
            report.measurement_provenance_verified &&
            report.benchmark_comparability_verified &&
            report.optimizer_executed &&
            report.untouched_parameter_stability_passed &&
            !report.is_synthetic_fixture
        );

        // 4. Sensitivity & Identifiability Analysis (OAT - unchanged behavior)
        auto computeSensitivity = [&](const std::string& name, float& param) {
            float orig = param;
            float pPlus = orig * 1.05f;
            float pMinus = orig * 0.95f;

            param = pPlus;
            float lPlus = computeLoss(targets, currentParams, density_kg_m2, thickness_m, true);
            param = pMinus;
            float lMinus = computeLoss(targets, currentParams, density_kg_m2, thickness_m, true);
            param = orig;

            float dL_dlnP = (lPlus - lMinus) / 0.10f;
            report.parameter_sensitivities[name] = dL_dlnP;

            if (std::fabs(dL_dlnP) < 1e-3f) {
                report.identifiability_notes.push_back(
                    "Parameter " + name + " has low identifiability (|sensitivity| < 1e-3) under current test set."
                );
            }
        };

        computeSensitivity("stretch_warp", currentParams.stretch_warp_N_m);
        computeSensitivity("stretch_weft", currentParams.stretch_weft_N_m);
        computeSensitivity("shear_stiffness", currentParams.shear_stiffness_N_m);
        computeSensitivity("bending_warp", currentParams.bending_warp_Nm);
        computeSensitivity("bending_weft", currentParams.bending_weft_Nm);

        // 5. Joint local sensitivity Jacobian (P1 Phase 5 addition - purely
        // diagnostic, does not change currentParams or optimizer behavior).
        report.joint_sensitivity = computeJointSensitivityJacobian(targets, currentParams, density_kg_m2, thickness_m);

        // 6. Explicit per-parameter calibration status (P1 Phase 5 addition).
        bool hasWeftTensileData = false, hasWeftBendingData = false;
        for (const auto& td : record.tensile) if (td.direction == "weft") hasWeftTensileData = true;
        for (const auto& bd : record.bending) if (bd.direction == "weft") hasWeftBendingData = true;

        report.parameter_status["stretch_warp"] = ParameterCalibrationStatus::FITTED;
        report.parameter_status["bending_warp"] = ParameterCalibrationStatus::FITTED;
        report.parameter_status["stretch_weft"] = !hasWeftTensileData ? ParameterCalibrationStatus::NOT_AVAILABLE :
            (hasWeftTraining ? ParameterCalibrationStatus::FITTED : ParameterCalibrationStatus::FIXED);
        report.parameter_status["bending_weft"] = !hasWeftBendingData ? ParameterCalibrationStatus::NOT_AVAILABLE :
            (hasWeftTraining ? ParameterCalibrationStatus::FITTED : ParameterCalibrationStatus::FIXED);
        // shear_stiffness_N_m is always UNIDENTIFIABLE from this pipeline: no
        // CalibrationTarget constructed above ever has test_type
        // BIAS_EXTENSION_SHEAR/ASTM_D5035_BIAS_SHEAR, so evaluateTarget()'s
        // shear branch is never reached for any target in `targets`, and the
        // optimizer loop above never calls optimizeParam on it. This must
        // not be silently reported as FITTED or FIXED alongside genuinely
        // measured parameters.
        report.parameter_status["shear_stiffness"] = ParameterCalibrationStatus::UNIDENTIFIABLE;
        report.identifiability_notes.push_back(
            "shear_stiffness_N_m status = UNIDENTIFIABLE: no calibration target in this pipeline is constructed "
            "from a shear measurement (FabricSpecimenRecord::shear is never populated by the JSON parser), and no "
            "BIAS_EXTENSION_SHEAR target is built by calibrate(). Even if one were added, runBiasExtension() is a "
            "rotated uniaxial pull, not an independent shear-angle measurement - see its documentation."
        );

        return report;
    }

    // Local finite-difference Jacobian of per-target relative error w.r.t.
    // each of the 5 calibration parameters, evaluated at `params` (does not
    // mutate its argument - takes a local copy internally). See
    // JointSensitivityJacobian's doc comment for what this can and cannot
    // establish.
    static JointSensitivityJacobian computeJointSensitivityJacobian(
        const std::vector<CalibrationTarget>& targets,
        const CalibrationParameters& paramsIn,
        float density_kg_m2,
        float thickness_m) {

        JointSensitivityJacobian result;
        result.parameterNames = {"stretch_warp", "stretch_weft", "shear_stiffness", "bending_warp", "bending_weft"};

        CalibrationParameters params = paramsIn;
        float* paramPtrs[5] = {
            &params.stretch_warp_N_m, &params.stretch_weft_N_m, &params.shear_stiffness_N_m,
            &params.bending_warp_Nm, &params.bending_weft_Nm
        };

        for (const auto& tgt : targets) {
            result.targetLabels.push_back(tgt.direction + "/" + tgt.test_type + (tgt.is_training ? "" : "[untouched]"));
        }

        size_t nTargets = targets.size();
        size_t nParams = result.parameterNames.size();
        result.jacobian.assign(nTargets, std::vector<float>(nParams, 0.0f));

        for (size_t ti = 0; ti < nTargets; ++ti) {
            const auto& tgt = targets[ti];
            for (size_t pi = 0; pi < nParams; ++pi) {
                float orig = *paramPtrs[pi];
                if (std::fabs(orig) < 1e-9f) { result.jacobian[ti][pi] = 0.0f; continue; }

                *paramPtrs[pi] = orig * 1.05f;
                TargetEvaluation evPlus = evaluateTarget(tgt, params, density_kg_m2, thickness_m);
                *paramPtrs[pi] = orig * 0.95f;
                TargetEvaluation evMinus = evaluateTarget(tgt, params, density_kg_m2, thickness_m);
                *paramPtrs[pi] = orig;

                result.jacobian[ti][pi] = (evPlus.relative_error_pct - evMinus.relative_error_pct) / 0.10f;
            }
        }

        // Pairwise cosine similarity between parameter columns across all
        // targets - a real, standard measure of near-collinearity: if two
        // parameters move every target's error in the same (or exactly
        // opposite) proportion at this point, cosine similarity approaches
        // +-1 and the two parameters are confounded given this target set.
        for (size_t a = 0; a < nParams; ++a) {
            for (size_t b = a + 1; b < nParams; ++b) {
                double dot = 0.0, normA = 0.0, normB = 0.0;
                for (size_t ti = 0; ti < nTargets; ++ti) {
                    double va = result.jacobian[ti][a];
                    double vb = result.jacobian[ti][b];
                    dot += va * vb;
                    normA += va * va;
                    normB += vb * vb;
                }
                float cosSim = 0.0f;
                if (normA > 1e-12 && normB > 1e-12) {
                    cosSim = static_cast<float>(dot / (std::sqrt(normA) * std::sqrt(normB)));
                }
                result.parameterCorrelations.push_back({result.parameterNames[a], result.parameterNames[b], cosSim});
            }
        }

        return result;
    }

    static nlohmann::json exportReportToJSON(const std::vector<CalibrationRunReport>& reports) {
        nlohmann::json root;
        root["$schema"] = "https://clo3d.internal/schemas/fabric_calibration_report_v2.json";
        root["platform"] = "CLO3D Orthotropic Calibration Pipeline (P1 Wave 4)";
        root["version"] = "2.0.0";
        root["timestamp"] = "2026-09-17T13:00:00Z";

        nlohmann::json repArr = nlohmann::json::array();
        for (const auto& rep : reports) {
            nlohmann::json rj;
            rj["run_id"] = rep.run_id;
            rj["specimen_id"] = rep.specimen_id;
            rj["data_origin"] = rep.data_origin;
            rj["is_synthetic_fixture"] = rep.is_synthetic_fixture;

            // F/G. Validation status. Precise terminology (P1 Phase 5): "fit"
            // for the coordinate-descent result itself, "untouched_parameter_
            // stability" (NOT "held_out_validation") for what
            // untouched_parameter_stability_passed actually checks, and
            // "physical_validation" kept strictly separate from both.
            // independent_specimen_holdout is reported as unavailable/false
            // with an explicit reason (Phase 1 finding: only 2 non-synthetic
            // specimens exist in data/fabrics/, too few for a meaningful
            // specimen-level split, and cross-specimen holdout is not the
            // right experimental design for per-specimen material constants
            // regardless of count - see docs/fabric_calibration_methodology.md).
            rj["status"] = {
                {"measurement_provenance_verified", rep.measurement_provenance_verified},
                {"benchmark_comparability_verified", rep.benchmark_comparability_verified},
                {"optimizer_executed", rep.optimizer_executed},
                {"untouched_parameter_stability_passed", rep.untouched_parameter_stability_passed},
                {"untouched_parameter_stability_note",
                    "Checks whether fitting the training parameters degraded loss against the untouched "
                    "(weft) parameters by more than 10%. Does NOT establish generalization to unseen data - "
                    "the untouched parameters were initialized directly from their own measurement and never "
                    "optimized. This is NOT independent_specimen_holdout."},
                {"independent_specimen_holdout_available", false},
                {"independent_specimen_holdout_reason",
                    "Only 2 non-synthetic (REAL_PHYSICAL_MEASUREMENT) specimens exist in data/fabrics/ "
                    "(CSIRO_FAST_WOOL_SUITING_W01, TRI_KES_COTTON_TWILL_79) - too few for a statistically "
                    "meaningful specimen-level split, and each specimen has its own independent true material "
                    "constants, so a cross-specimen holdout would not test generalization of any shared model "
                    "even with more specimens. See P1 Phase 5 audit §1."},
                {"cpu_gpu_parity_verified", rep.cpu_gpu_parity_verified},
                {"physical_validation_achieved", rep.physical_validation_achieved},
                {"physical_validation_status_reason", rep.physical_validation_status_reason}
            };

            rj["optimization_metrics"] = {
                {"iterations_executed", rep.iterations_executed},
                {"converged", rep.converged},
                {"initial_training_loss", rep.initial_training_loss},
                {"final_training_loss", rep.final_training_loss},
                {"initial_untouched_target_loss", rep.initial_untouched_target_loss},
                {"final_untouched_target_loss", rep.final_untouched_target_loss}
            };

            rj["parameters"] = {
                {"initial", {
                    {"stretch_warp_N_m", rep.initial_parameters.stretch_warp_N_m},
                    {"stretch_weft_N_m", rep.initial_parameters.stretch_weft_N_m},
                    {"shear_stiffness_N_m", rep.initial_parameters.shear_stiffness_N_m},
                    {"bending_warp_Nm", rep.initial_parameters.bending_warp_Nm},
                    {"bending_weft_Nm", rep.initial_parameters.bending_weft_Nm}
                }},
                {"fitted", {
                    {"stretch_warp_N_m", rep.fitted_parameters.stretch_warp_N_m},
                    {"stretch_weft_N_m", rep.fitted_parameters.stretch_weft_N_m},
                    {"shear_stiffness_N_m", rep.fitted_parameters.shear_stiffness_N_m},
                    {"bending_warp_Nm", rep.fitted_parameters.bending_warp_Nm},
                    {"bending_weft_Nm", rep.fitted_parameters.bending_weft_Nm}
                }}
            };

            // A/B/C/D. Explicit per-parameter status - see
            // ParameterCalibrationStatus. shear_stiffness_N_m is never
            // grouped with genuinely FITTED parameters here.
            nlohmann::json statusJ;
            for (const auto& [name, status] : rep.parameter_status) {
                statusJ[name] = parameterCalibrationStatusToString(status);
            }
            rj["parameter_calibration_status"] = statusJ;

            nlohmann::json baseEvals = nlohmann::json::array();
            for (const auto& ev : rep.baseline_evaluations) {
                baseEvals.push_back({
                    {"test_type", ev.target.test_type},
                    {"direction", ev.target.direction},
                    {"is_training", ev.target.is_training},
                    {"target_value", ev.target.target_value},
                    {"target_unit", ev.target.target_unit},
                    {"simulated_value", ev.simulated_value},
                    {"relative_error_pct", ev.relative_error_pct}
                });
            }
            rj["baseline_evaluations"] = baseEvals;

            nlohmann::json fitEvals = nlohmann::json::array();
            for (const auto& ev : rep.fitted_evaluations) {
                fitEvals.push_back({
                    {"test_type", ev.target.test_type},
                    {"direction", ev.target.direction},
                    {"is_training", ev.target.is_training},
                    {"target_value", ev.target.target_value},
                    {"target_unit", ev.target.target_unit},
                    {"simulated_value", ev.simulated_value},
                    {"relative_error_pct", ev.relative_error_pct}
                });
            }
            rj["fitted_evaluations"] = fitEvals;

            // E. Sensitivity diagnostics: OAT (unchanged, existing field) and
            // the new local joint Jacobian, kept clearly separate and
            // explicitly labeled as non-global.
            rj["parameter_sensitivities_oat"] = rep.parameter_sensitivities;
            rj["identifiability_notes"] = rep.identifiability_notes;
            rj["audit_notes"] = rep.audit_notes;

            nlohmann::json jsJ;
            jsJ["methodology_note"] = rep.joint_sensitivity.methodologyNote;
            jsJ["parameter_names"] = rep.joint_sensitivity.parameterNames;
            jsJ["target_labels"] = rep.joint_sensitivity.targetLabels;
            jsJ["jacobian_d_relative_error_pct_d_ln_param"] = rep.joint_sensitivity.jacobian;
            nlohmann::json corrArr = nlohmann::json::array();
            for (const auto& c : rep.joint_sensitivity.parameterCorrelations) {
                corrArr.push_back({{"param_a", c.paramA}, {"param_b", c.paramB}, {"cosine_similarity", c.cosineSimilarity}});
            }
            jsJ["parameter_correlations"] = corrArr;
            rj["joint_sensitivity_jacobian"] = jsJ;

            repArr.push_back(rj);
        }

        root["calibration_reports"] = repArr;
        return root;
    }
};

} // namespace clo3d
