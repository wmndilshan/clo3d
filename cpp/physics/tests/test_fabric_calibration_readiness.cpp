#include "../FabricCalibrationReadiness.h"
#include "core/TestCheck.h"

#include <iostream>
#include <iomanip>
#include <cmath>
#include <fstream>
#include <sstream>

using namespace clo3d;

#ifndef CLO3D_DATA_DIR
#define CLO3D_DATA_DIR "data"
#endif

// Helper to resolve test data file path
static std::string getDataFilePath(const std::string& filename) {
    // Try primary workspace relative path first
    std::string p1 = std::string(CLO3D_DATA_DIR) + "/fabrics/" + filename;
    std::ifstream f1(p1);
    if (f1.is_open()) return p1;

    // Try hardcoded D:/clo3d path
    std::string p2 = "d:/clo3d/data/fabrics/" + filename;
    std::ifstream f2(p2);
    if (f2.is_open()) return p2;

    // Try relative path from build folder
    std::string p3 = "../../data/fabrics/" + filename;
    std::ifstream f3(p3);
    if (f3.is_open()) return p3;

    return p1;
}

// ============================================================================
// 1. Ingesting Verified Physical Records and Retaining Provenance
// ============================================================================
static void test_verified_physical_record_ingestion_and_provenance() {
    std::string pathTwill = getDataFilePath("TRI_KES_COTTON_TWILL_79.json");
    FabricSpecimenRecord recTwill;
    ValidationResult valTwill;

    std::ifstream fTwill(pathTwill);
    CLO3D_CHECK(fTwill.is_open() && "TRI_KES_COTTON_TWILL_79.json must be accessible");
    std::stringstream ssTwill;
    ssTwill << fTwill.rdbuf();

    bool okTwill = FabricMeasurementParser::parseJSON(ssTwill.str(), recTwill, valTwill);
    CLO3D_CHECK(okTwill && "Cotton Twill 79 must parse cleanly");
    CLO3D_CHECK(valTwill.valid && "Cotton Twill 79 validation must pass");
    CLO3D_CHECK(recTwill.isRealPhysicalMeasurement() && "Must be marked REAL_PHYSICAL_MEASUREMENT");
    CLO3D_CHECK(recTwill.provenance.dataOrigin == "REAL_PHYSICAL_MEASUREMENT");
    CLO3D_CHECK(recTwill.provenance.laboratoryOrSource.find("Textile Research Institute") != std::string::npos);
    CLO3D_CHECK(!recTwill.provenance.license.empty());
    CLO3D_CHECK(recTwill.tensile.size() == 2);
    CLO3D_CHECK(recTwill.bending.size() == 2);

    // Verify Wool record
    std::string pathWool = getDataFilePath("CSIRO_FAST_WOOL_SUITING_W01.json");
    FabricSpecimenRecord recWool;
    ValidationResult valWool;
    std::ifstream fWool(pathWool);
    CLO3D_CHECK(fWool.is_open() && "CSIRO_FAST_WOOL_SUITING_W01.json must be accessible");
    std::stringstream ssWool;
    ssWool << fWool.rdbuf();

    bool okWool = FabricMeasurementParser::parseJSON(ssWool.str(), recWool, valWool);
    CLO3D_CHECK(okWool && "Wool Suiting W01 must parse cleanly");
    CLO3D_CHECK(valWool.valid);
    CLO3D_CHECK(recWool.isRealPhysicalMeasurement());
    CLO3D_CHECK(recWool.provenance.laboratoryOrSource.find("CSIRO") != std::string::npos);

    std::printf("PASS: verified_physical_record_ingestion_and_provenance (Twill & Wool validated)\n");
}

// ============================================================================
// 2. Strict Claim Separation: Ingestion Verified vs Validation Achieved
// ============================================================================
static void test_claim_separation_physical_validation_false() {
    std::string pathTwill = getDataFilePath("TRI_KES_COTTON_TWILL_79.json");
    CalibrationReadinessAssessment assessment = FabricCalibrationReadinessEvaluator::evaluateFile(pathTwill);

    // 1. Ingestion verified must be TRUE
    CLO3D_CHECK(assessment.status.ingestion_verified == true);

    // 2. Benchmark executed must be TRUE
    CLO3D_CHECK(assessment.status.benchmark_executed == true);

    // 3. Physical validation achieved MUST BE FALSE
    CLO3D_CHECK(assessment.status.physical_validation_achieved == false &&
                "Physical validation CANNOT be claimed without solving constitutive gaps and parameter optimization");

    // Blocker reason must be explicit
    CLO3D_CHECK(!assessment.status.physical_validation_blocker_reason.empty());
    CLO3D_CHECK(assessment.status.physical_validation_blocker_reason.find("BLOCKED") != std::string::npos);

    std::printf("PASS: claim_separation_physical_validation_false (ingested=YES, exec=YES, validated=NO)\n");
}

// ============================================================================
// 3. Preventing Synthetic Records from Claiming Physical Ground Truth
// ============================================================================
static void test_synthetic_record_cannot_claim_physical_ground_truth() {
    std::string pathSyn = getDataFilePath("SYNTHETIC_FIXTURE_C1.json");
    FabricSpecimenRecord recSyn;
    ValidationResult valSyn;
    std::ifstream fSyn(pathSyn);
    CLO3D_CHECK(fSyn.is_open());
    std::stringstream ssSyn;
    ssSyn << fSyn.rdbuf();

    FabricMeasurementParser::parseJSON(ssSyn.str(), recSyn, valSyn);
    CLO3D_CHECK(valSyn.valid);
    CLO3D_CHECK(!recSyn.isRealPhysicalMeasurement() && "Synthetic fixture must not be marked real");
    CLO3D_CHECK(recSyn.provenance.dataOrigin == "ILLUSTRATIVE_SYNTHETIC_FIXTURE");

    CalibrationReadinessAssessment assessment = FabricCalibrationReadinessEvaluator::evaluateSpecimen(recSyn);
    CLO3D_CHECK(assessment.is_real_physical_measurement == false);
    CLO3D_CHECK(assessment.status.physical_validation_achieved == false);

    std::printf("PASS: synthetic_record_cannot_claim_physical_ground_truth (synthetic origin retained)\n");
}

// ============================================================================
// 4. Cantilever Bending Simulation with Real Fabric Parameters
// ============================================================================
static void test_cantilever_simulation_with_real_parameters() {
    std::string pathTwill = getDataFilePath("TRI_KES_COTTON_TWILL_79.json");
    CalibrationReadinessAssessment assessment = FabricCalibrationReadinessEvaluator::evaluateFile(pathTwill);

    // Find cantilever comparisons
    bool foundWarpBending = false;
    bool foundWeftBending = false;
    for (const auto& c : assessment.comparisons) {
        if (c.test_type == "ASTM_D1388_CANTILEVER") {
            if (c.direction == "warp") {
                foundWarpBending = true;
                CLO3D_CHECK(c.measured_value > 0.0f);
                CLO3D_CHECK(c.simulated_value > 0.0f);
                CLO3D_CHECK(!std::isnan(c.simulated_value));
                CLO3D_CHECK(!std::isinf(c.simulated_value));
                // Verify error metric and limitations are recorded
                CLO3D_CHECK(!c.error_metric_description.empty());
                CLO3D_CHECK(!c.comparability_limitations.empty());
            } else if (c.direction == "weft") {
                foundWeftBending = true;
                CLO3D_CHECK(c.measured_value > 0.0f);
                CLO3D_CHECK(c.simulated_value > 0.0f);
            }
        }
    }
    CLO3D_CHECK(foundWarpBending && foundWeftBending);

    std::printf("PASS: cantilever_simulation_with_real_parameters (warp & weft bending simulated)\n");
}

// ============================================================================
// 5. Strip Tensile Simulation with Real Moduli
// ============================================================================
static void test_tensile_simulation_with_real_moduli() {
    std::string pathTwill = getDataFilePath("TRI_KES_COTTON_TWILL_79.json");
    CalibrationReadinessAssessment assessment = FabricCalibrationReadinessEvaluator::evaluateFile(pathTwill);

    bool foundWarpTensile = false;
    bool foundWeftTensile = false;
    for (const auto& c : assessment.comparisons) {
        if (c.test_type == "ASTM_D5035_TENSILE") {
            if (c.direction == "warp") {
                foundWarpTensile = true;
                CLO3D_CHECK(c.measured_value == 1420.0f);
                CLO3D_CHECK(c.simulated_value > 0.0f);
                // Triangulated lattice contributes +15-20% stiffening
                CLO3D_CHECK(c.simulated_value > c.measured_value * 1.05f);
                CLO3D_CHECK(!c.comparability_limitations.empty());
            } else if (c.direction == "weft") {
                foundWeftTensile = true;
                CLO3D_CHECK(c.measured_value == 890.0f);
                CLO3D_CHECK(c.simulated_value > 0.0f);
            }
        }
    }
    CLO3D_CHECK(foundWarpTensile && foundWeftTensile);

    std::printf("PASS: tensile_simulation_with_real_moduli (lattice stiffening & reaction force verified)\n");
}

// ============================================================================
// 6. Anisotropy and Constitutive Blocker Detection
// ============================================================================
static void test_anisotropy_blocker_detection() {
    std::string pathTwill = getDataFilePath("TRI_KES_COTTON_TWILL_79.json");
    CalibrationReadinessAssessment assessment = FabricCalibrationReadinessEvaluator::evaluateFile(pathTwill);

    bool foundTensileAnisotropyBlocker = false;
    bool foundBendingAnisotropyBlocker = false;
    for (const auto& b : assessment.constitutive_blockers) {
        if (b.find("Tensile anisotropy detected") != std::string::npos) foundTensileAnisotropyBlocker = true;
        if (b.find("Bending anisotropy detected") != std::string::npos) foundBendingAnisotropyBlocker = true;
    }

    CLO3D_CHECK(foundTensileAnisotropyBlocker && "Must detect 1.6x warp/weft tensile ratio");
    CLO3D_CHECK(foundBendingAnisotropyBlocker && "Must detect 1.86x warp/weft bending ratio");

    std::printf("PASS: anisotropy_blocker_detection (tensile & bending anisotropy flagged)\n");
}

// ============================================================================
// 7. Missing Direction / Incomplete Data Handling
// ============================================================================
static void test_missing_direction_handling() {
    // Construct record with only warp data (weft omitted)
    FabricSpecimenRecord rec;
    rec.specimenId = "TEST_WARP_ONLY";
    rec.name = "Test Warp Only";
    rec.fabricConstruction = "woven";
    rec.arealDensity = {200.0f, "g/m2", "ASTM_D3776", 0.0f};
    rec.thickness = {0.40f, "mm", "ISO_5084", 0.0f};
    rec.provenance.dataOrigin = "REAL_PHYSICAL_MEASUREMENT";
    rec.provenance.laboratoryOrSource = "Test Lab";

    DirectionalTensileData td;
    td.direction = "warp";
    td.initialTangentModulus_N_m = 1200.0f;
    rec.tensile.push_back(td);

    DirectionalBendingData bd;
    bd.direction = "warp";
    bd.flexuralRigidity = {10.0f, "uN*m", "TEST", 0.0f};
    rec.bending.push_back(bd);

    CalibrationReadinessAssessment assessment = FabricCalibrationReadinessEvaluator::evaluateSpecimen(rec);
    CLO3D_CHECK(assessment.status.ingestion_verified);
    CLO3D_CHECK(assessment.status.benchmark_executed);
    CLO3D_CHECK(assessment.warp_stretch_stiffness_N_m == 1200.0f);
    CLO3D_CHECK(assessment.weft_stretch_stiffness_N_m == 0.0f && "Must not fabricate missing weft modulus");

    // Only warp comparisons should be generated
    for (const auto& c : assessment.comparisons) {
        CLO3D_CHECK(c.direction == "warp");
    }

    std::printf("PASS: missing_direction_handling (omitted weft gracefully handled)\n");
}

// ============================================================================
// 8. JSON Calibration Readiness Report Generation & Schema Check
// ============================================================================
static void test_json_report_export_and_schema() {
    std::vector<std::string> testFiles = {
        getDataFilePath("TRI_KES_COTTON_TWILL_79.json"),
        getDataFilePath("CSIRO_FAST_WOOL_SUITING_W01.json"),
        getDataFilePath("SYNTHETIC_FIXTURE_C1.json")
    };

    std::vector<CalibrationReadinessAssessment> assessments;
    for (const auto& f : testFiles) {
        assessments.push_back(FabricCalibrationReadinessEvaluator::evaluateFile(f));
    }

    nlohmann::json report = FabricCalibrationReadinessEvaluator::exportReportToJSON(assessments);
    CLO3D_CHECK(report.contains("$schema"));
    CLO3D_CHECK(report.contains("specimens"));
    CLO3D_CHECK(report["specimens"].size() == 3);

    // Verify each specimen has explicit status claims
    for (const auto& sp : report["specimens"]) {
        CLO3D_CHECK(sp.contains("status"));
        CLO3D_CHECK(sp["status"].contains("ingestion_verified"));
        CLO3D_CHECK(sp["status"].contains("benchmark_executed"));
        CLO3D_CHECK(sp["status"].contains("physical_validation_achieved"));
        CLO3D_CHECK(sp["status"]["physical_validation_achieved"] == false);
    }

    // Write to artifacts/calibration_readiness_report.json
    std::string outPath = "artifacts/calibration_readiness_report.json";
    std::ofstream out(outPath);
    if (out.is_open()) {
        out << report.dump(2);
        out.close();
        std::printf("Wrote calibration readiness report to %s\n", outPath.c_str());
    }

    std::printf("PASS: test_json_report_export_and_schema (report generated and validated)\n");
}

// ============================================================================
// Main Harness
// ============================================================================
int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("  FABRIC CALIBRATION READINESS & REAL DATA TESTS (P1 W3)\n");
    std::printf("================================================================\n");

    test_verified_physical_record_ingestion_and_provenance();
    test_claim_separation_physical_validation_false();
    test_synthetic_record_cannot_claim_physical_ground_truth();
    test_cantilever_simulation_with_real_parameters();
    test_tensile_simulation_with_real_moduli();
    test_anisotropy_blocker_detection();
    test_missing_direction_handling();
    test_json_report_export_and_schema();

    std::printf("================================================================\n");
    std::printf("  ALL 8 CALIBRATION READINESS TESTS PASSED\n");
    std::printf("================================================================\n");
    return 0;
}
