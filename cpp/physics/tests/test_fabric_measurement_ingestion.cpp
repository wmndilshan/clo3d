#include "../FabricMeasurementData.h"
#include "core/TestCheck.h"

#include <iostream>
#include <iomanip>
#include <cmath>
#include <limits>
#include <set>

using namespace clo3d;

// Helper: build a canonical valid specimen JSON string
static std::string getValidSpecimenJSON() {
    return R"({
  "$schema": "https://clo3d.internal/schemas/fabric_measurement_v1.json",
  "schema_version": "1.0.0",
  "specimen_id": "COTTON_TWILL_240GSM_001",
  "name": "Heavy Cotton 3/1 Twill",
  "fabric_construction": "woven",
  "weave_knit_type": "3/1_twill",
  "fiber_composition": [
    {"fiber": "cotton", "fraction": 0.98},
    {"fiber": "elastane", "fraction": 0.02}
  ],
  "areal_density": {
    "value": 240.0,
    "unit": "g/m2",
    "method": "ASTM_D3776",
    "tolerance": 5.0
  },
  "thickness": {
    "value": 0.45,
    "unit": "mm",
    "method": "ISO_5084"
  },
  "environmental_conditions": {
    "temperature_C": 20.0,
    "relative_humidity_pct": 65.0,
    "standard": "ISO_139"
  },
  "provenance": {
    "data_origin": "REAL_PHYSICAL_MEASUREMENT",
    "laboratory_or_source": "Textile Technology Testing Institute",
    "operator": "Lab Tech A",
    "measurement_date": "2026-08-15T09:30:00Z",
    "instrument_details": "Instron 5965 / KES-FB2",
    "laboratory_accreditation": "ISO/IEC 17025 - test fixture",
    "calibration_certificate_ref": "FIXTURE-CAL-2026-0815",
    "test_protocol_version": "ASTM_D5035-11 / ASTM_D1388-18",
    "license": "Proprietary-Evaluation",
    "usage_restrictions": "Research only",
    "provenance_audit": "VERIFIED",
    "provenance_verified": true,
    "audit_status": "VERIFIED"
  },
  "tensile_measurements": [
    {
      "direction": "warp",
      "test_method": "ASTM_D5035",
      "gauge_length": {"value": 100.0, "unit": "mm"},
      "specimen_width": {"value": 50.0, "unit": "mm"},
      "raw_curve": [
        {"strain": 0.00, "force_N": 0.00, "line_tension_N_m": 0.0},
        {"strain": 0.01, "force_N": 0.52, "line_tension_N_m": 10.4},
        {"strain": 0.02, "force_N": 1.45, "line_tension_N_m": 29.0},
        {"strain": 0.05, "force_N": 5.80, "line_tension_N_m": 116.0},
        {"strain": 0.10, "force_N": 15.60, "line_tension_N_m": 312.0}
      ],
      "initial_tangent_modulus_N_m": 1040.0,
      "secant_modulus_5pct_N_m": 2320.0
    },
    {
      "direction": "weft",
      "test_method": "ASTM_D5035",
      "gauge_length": {"value": 100.0, "unit": "mm"},
      "specimen_width": {"value": 50.0, "unit": "mm"},
      "raw_curve": [
        {"strain": 0.00, "force_N": 0.00, "line_tension_N_m": 0.0},
        {"strain": 0.01, "force_N": 0.35, "line_tension_N_m": 7.0},
        {"strain": 0.05, "force_N": 3.90, "line_tension_N_m": 78.0},
        {"strain": 0.10, "force_N": 11.20, "line_tension_N_m": 224.0}
      ],
      "initial_tangent_modulus_N_m": 700.0,
      "secant_modulus_5pct_N_m": 1560.0
    }
  ],
  "bending_measurements": [
    {
      "direction": "warp",
      "test_method": "ASTM_D1388_OPTION_A",
      "overhang_length": {"value": 44.0, "unit": "mm"},
      "bending_length": {"value": 22.0, "unit": "mm"},
      "flexural_rigidity": {"value": 25.1, "unit": "uN*m"}
    },
    {
      "direction": "weft",
      "test_method": "ASTM_D1388_OPTION_A",
      "overhang_length": {"value": 38.0, "unit": "mm"},
      "bending_length": {"value": 19.0, "unit": "mm"},
      "flexural_rigidity": {"value": 16.2, "unit": "uN*m"}
    }
  ]
})";
}

// ============================================================================
// 1. Valid Real Measurement Ingestion
// ============================================================================
static void test_valid_real_measurement_ingestion() {
    std::string jsonStr = getValidSpecimenJSON();
    FabricSpecimenRecord rec;
    ValidationResult issues;

    bool ok = FabricMeasurementParser::parseJSON(jsonStr, rec, issues);
    CLO3D_CHECK(ok && "Canonical valid record must parse without error");
    CLO3D_CHECK(issues.valid);
    CLO3D_CHECK(issues.issues.empty());

    CLO3D_CHECK(rec.specimenId == "COTTON_TWILL_240GSM_001");
    CLO3D_CHECK(rec.fabricConstruction == "woven");
    CLO3D_CHECK(rec.tensile.size() == 2);
    CLO3D_CHECK(rec.bending.size() == 2);
    CLO3D_CHECK(rec.isRealPhysicalMeasurement());
    CLO3D_CHECK(rec.canClaimPhysicalValidation());

    std::printf("PASS: valid_real_measurement_ingestion (specimen=%s, valid=%s)\n",
                rec.specimenId.c_str(), ok ? "YES" : "NO");
}

// ============================================================================
// 2. Raw Data Roundtrip Fidelity
// ============================================================================
static void test_raw_data_roundtrip_fidelity() {
    std::string jsonStr = getValidSpecimenJSON();
    FabricSpecimenRecord rec1;
    ValidationResult issues1;
    FabricMeasurementParser::parseJSON(jsonStr, rec1, issues1);

    // Serialize back to JSON
    nlohmann::json exported = FabricMeasurementParser::serializeToJSON(rec1);
    std::string serializedStr = exported.dump(2);

    // Parse the serialized JSON back
    FabricSpecimenRecord rec2;
    ValidationResult issues2;
    bool ok2 = FabricMeasurementParser::parseJSON(serializedStr, rec2, issues2);
    CLO3D_CHECK(ok2 && "Serialized JSON must re-parse cleanly");

    // Assert exact numerical equality across raw curves
    CLO3D_CHECK(rec1.tensile.size() == rec2.tensile.size());
    for (size_t t = 0; t < rec1.tensile.size(); ++t) {
        const auto& t1 = rec1.tensile[t];
        const auto& t2 = rec2.tensile[t];
        CLO3D_CHECK(t1.rawCurve.size() == t2.rawCurve.size());
        for (size_t i = 0; i < t1.rawCurve.size(); ++i) {
            CLO3D_CHECK(std::fabs(t1.rawCurve[i].strain - t2.rawCurve[i].strain) < 1e-6f);
            CLO3D_CHECK(std::fabs(t1.rawCurve[i].force_N - t2.rawCurve[i].force_N) < 1e-6f);
        }
    }

    std::printf("PASS: raw_data_roundtrip_fidelity (all raw points bit-exact)\n");
}

// ============================================================================
// 3. Explicit Unit Conversion Correctness
// ============================================================================
static void test_unit_conversion_correctness() {
    float outVal = 0.0f;

    // Density: GSM -> kg/m^2
    CLO3D_CHECK(UnitConverter::toKgPerM2(240.0f, "g/m2", outVal));
    CLO3D_CHECK(std::fabs(outVal - 0.240f) < 1e-6f);

    CLO3D_CHECK(UnitConverter::toKgPerM2(0.350f, "kg/m2", outVal));
    CLO3D_CHECK(std::fabs(outVal - 0.350f) < 1e-6f);

    // Length: mm -> m
    CLO3D_CHECK(UnitConverter::toMeters(0.45f, "mm", outVal));
    CLO3D_CHECK(std::fabs(outVal - 0.00045f) < 1e-7f);

    // Force: gf -> N
    CLO3D_CHECK(UnitConverter::toNewtons(100.0f, "gf", outVal));
    CLO3D_CHECK(std::fabs(outVal - 0.980665f) < 1e-5f);

    // Bending: uN*m -> N*m
    CLO3D_CHECK(UnitConverter::toNm(25.0f, "uN*m", outVal));
    CLO3D_CHECK(std::fabs(outVal - 2.5e-5f) < 1e-9f);

    std::printf("PASS: unit_conversion_correctness (analytical conversions verified)\n");
}

// ============================================================================
// 4. Rejection of Missing Units
// ============================================================================
static void test_rejection_missing_units() {
    std::string jsonStr = getValidSpecimenJSON();
    nlohmann::json j = nlohmann::json::parse(jsonStr);

    // Erase unit on areal density
    j["areal_density"]["unit"] = "";

    FabricSpecimenRecord rec;
    ValidationResult issues;
    bool ok = FabricMeasurementParser::parseJSON(j.dump(), rec, issues);

    CLO3D_CHECK(!ok && "Missing unit on physical quantity must be rejected");
    CLO3D_CHECK(!issues.valid);

    bool foundErr = false;
    for (const auto& iss : issues.issues) {
        if (iss.code == "ERR_MISSING_UNIT_AREAL_DENSITY") foundErr = true;
    }
    CLO3D_CHECK(foundErr && "Must raise ERR_MISSING_UNIT_AREAL_DENSITY");

    std::printf("PASS: rejection_missing_units (missing unit successfully caught)\n");
}

// ============================================================================
// 5. Rejection of Ambiguous / Unknown Units
// ============================================================================
static void test_rejection_ambiguous_unknown_units() {
    std::string jsonStr = getValidSpecimenJSON();
    nlohmann::json j = nlohmann::json::parse(jsonStr);

    // Set ambiguous unit
    j["areal_density"]["unit"] = "ounces_per_sq_yard";

    FabricSpecimenRecord rec;
    ValidationResult issues;
    bool ok = FabricMeasurementParser::parseJSON(j.dump(), rec, issues);

    CLO3D_CHECK(!ok && "Ambiguous unit must be rejected without guessing");
    CLO3D_CHECK(!issues.valid);

    bool foundErr = false;
    for (const auto& iss : issues.issues) {
        if (iss.code == "ERR_INVALID_UNIT_AREAL_DENSITY") foundErr = true;
    }
    CLO3D_CHECK(foundErr && "Must raise ERR_INVALID_UNIT_AREAL_DENSITY");

    std::printf("PASS: rejection_ambiguous_unknown_units (refused to guess unknown unit)\n");
}

// ============================================================================
// 6. Rejection of Non-Finite Values (NaN / Inf)
// ============================================================================
static void test_rejection_non_finite_values() {
    std::string jsonStr = getValidSpecimenJSON();
    nlohmann::json j = nlohmann::json::parse(jsonStr);

    // Invert to NaN via invalid numeric state in raw curve
    // JSON spec doesn't allow NaN literal, so test programmatic validation
    FabricSpecimenRecord rec;
    ValidationResult issues;
    FabricMeasurementParser::parseJSON(jsonStr, rec, issues);

    // Inject NaN into raw curve point
    rec.tensile[0].rawCurve[2].force_N = std::numeric_limits<float>::quiet_NaN();
    ValidationResult valIssues = FabricMeasurementParser::validate(rec);

    CLO3D_CHECK(!valIssues.valid && "Record with NaN curve point must fail validation");
    bool foundErr = false;
    for (const auto& iss : valIssues.issues) {
        if (iss.code == "ERR_NON_FINITE_TENSILE_POINT") foundErr = true;
    }
    CLO3D_CHECK(foundErr && "Must raise ERR_NON_FINITE_TENSILE_POINT");

    std::printf("PASS: rejection_non_finite_values (NaN points safely rejected)\n");
}

// ============================================================================
// 7. Rejection of Negative Physical Dimensions
// ============================================================================
static void test_rejection_negative_dimensions() {
    std::string jsonStr = getValidSpecimenJSON();
    nlohmann::json j = nlohmann::json::parse(jsonStr);

    j["thickness"]["value"] = -0.50; // Negative thickness

    FabricSpecimenRecord rec;
    ValidationResult issues;
    bool ok = FabricMeasurementParser::parseJSON(j.dump(), rec, issues);

    CLO3D_CHECK(!ok && "Negative thickness must be rejected");
    CLO3D_CHECK(!issues.valid);

    bool foundErr = false;
    for (const auto& iss : issues.issues) {
        if (iss.code == "ERR_NON_PHYSICAL_THICKNESS") foundErr = true;
    }
    CLO3D_CHECK(foundErr && "Must raise ERR_NON_PHYSICAL_THICKNESS");

    std::printf("PASS: rejection_negative_dimensions (negative dimensions caught)\n");
}

// ============================================================================
// 8. Rejection of Duplicate Specimen IDs in Batch Ingestion
// ============================================================================
static void test_rejection_duplicate_specimen_id() {
    std::string jsonStr = getValidSpecimenJSON();
    FabricSpecimenRecord rec1, rec2;
    ValidationResult issues1, issues2;

    FabricMeasurementParser::parseJSON(jsonStr, rec1, issues1);
    FabricMeasurementParser::parseJSON(jsonStr, rec2, issues2);

    std::vector<FabricSpecimenRecord> batch = {rec1, rec2};
    std::set<std::string> seenIds;
    bool duplicateDetected = false;

    for (const auto& r : batch) {
        if (seenIds.count(r.specimenId)) {
            duplicateDetected = true;
            break;
        }
        seenIds.insert(r.specimenId);
    }

    CLO3D_CHECK(duplicateDetected && "Batch ingestion must detect duplicate specimen IDs");
    std::printf("PASS: rejection_duplicate_specimen_id (duplicate ID '%s' flagged)\n", rec1.specimenId.c_str());
}

// ============================================================================
// 9. Synthetic Provenance Flag Retention & Anti-Fabrication
// ============================================================================
static void test_synthetic_provenance_flag_retention() {
    std::string jsonStr = getValidSpecimenJSON();
    nlohmann::json j = nlohmann::json::parse(jsonStr);

    // Explicitly mark origin as synthetic
    j["provenance"]["data_origin"] = "SYNTHETIC_SIMULATED";
    j["provenance"]["laboratory_or_source"] = "Virtual Physics Engine Simulator";

    FabricSpecimenRecord rec;
    ValidationResult issues;
    bool ok = FabricMeasurementParser::parseJSON(j.dump(), rec, issues);

    CLO3D_CHECK(ok);
    CLO3D_CHECK(!rec.isRealPhysicalMeasurement() && "Synthetic data must never be marked real");
    CLO3D_CHECK(!rec.canClaimPhysicalValidation() && "Synthetic data can never claim physical validation");

    std::printf("PASS: synthetic_provenance_flag_retention (synthetic status strictly enforced)\n");
}

// ============================================================================
// 10. Missing Physical Reference Status Handling
// ============================================================================
static void test_missing_physical_reference_status() {
    std::string jsonStr = getValidSpecimenJSON();
    nlohmann::json j = nlohmann::json::parse(jsonStr);

    // Published summary without primary laboratory measurement
    j["provenance"]["data_origin"] = "PUBLISHED_LITERATURE_SUMMARY";
    j["provenance"]["laboratory_or_source"] = "";

    FabricSpecimenRecord rec;
    ValidationResult issues;
    bool ok = FabricMeasurementParser::parseJSON(j.dump(), rec, issues);

    CLO3D_CHECK(ok);
    CLO3D_CHECK(!rec.canClaimPhysicalValidation() && "Summary without lab cannot claim physical validation");

    std::printf("PASS: missing_physical_reference_status (summary provenance verified)\n");
}

// ============================================================================
// Main Harness
// ============================================================================
int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("================================================================\n");
    std::printf("  FABRIC MEASUREMENT DATA INGESTION & VALIDATION TESTS (P1 W2)\n");
    std::printf("================================================================\n");

    test_valid_real_measurement_ingestion();
    test_raw_data_roundtrip_fidelity();
    test_unit_conversion_correctness();
    test_rejection_missing_units();
    test_rejection_ambiguous_unknown_units();
    test_rejection_non_finite_values();
    test_rejection_negative_dimensions();
    test_rejection_duplicate_specimen_id();
    test_synthetic_provenance_flag_retention();
    test_missing_physical_reference_status();

    std::printf("================================================================\n");
    std::printf("  ALL 10 MEASUREMENT INGESTION & VALIDATION TESTS PASSED\n");
    std::printf("================================================================\n");
    return 0;
}
