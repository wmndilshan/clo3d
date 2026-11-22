#pragma once

#include "FabricMeasurementData.h"
#include "FabricTensileCurve.h"
#include "../core/Sha256.h"

#include <string>
#include <vector>
#include <map>
#include <set>
#include <memory>
#include <sstream>
#include <fstream>
#include <cmath>
#include <cctype>
#include <algorithm>
#include <iomanip>
#include <filesystem>
#include <limits>
#include <tuple>

namespace clo3d {

// ============================================================================
// Calibration State Enum
// ============================================================================
// Explicitly enforces the 3-state system required by project governance:
// 1. TEST_ONLY: Synthetic or generated data used only for unit/integration testing.
//    Never accepted as physical measurement evidence.
// 2. MEASURED_UNVERIFIED: Actual laboratory data imported but not yet accepted
//    through provenance and mandatory quality checks.
// 3. PHYSICAL_DATA_VERIFIED: Real physical measurements with verified provenance
//    and all mandatory Category A integrity checks satisfied.
enum class MaterialCalibrationState {
    TEST_ONLY = 0,
    MEASURED_UNVERIFIED = 1,
    PHYSICAL_DATA_VERIFIED = 2
};

inline const char* materialCalibrationStateToString(MaterialCalibrationState s) {
    switch (s) {
        case MaterialCalibrationState::TEST_ONLY: return "TEST_ONLY";
        case MaterialCalibrationState::MEASURED_UNVERIFIED: return "MEASURED_UNVERIFIED";
        case MaterialCalibrationState::PHYSICAL_DATA_VERIFIED: return "PHYSICAL_DATA_VERIFIED";
        default: return "UNKNOWN";
    }
}

// ============================================================================
// Extended Data Structures for Close-Fit Measurements
// ============================================================================

struct CyclicDataPoint {
    int cycleNumber = 1;
    int sampleIndex = -1;          // sample_index as recorded (-1: not supplied)
    int sourceRow = 0;             // CSV line the observation came from
    float u_force_N = std::numeric_limits<float>::quiet_NaN();          // standard uncertainty as supplied (NaN: not supplied)
    float u_displacement_mm = std::numeric_limits<float>::quiet_NaN();
    std::string phase = "LOADING"; // "LOADING", "UNLOADING", "RECOVERY"
    float timeInCycle_s = 0.0f;
    float timeFromStart_s = 0.0f;
    float displacement_mm = 0.0f;
    float strain = 0.0f;           // Dimensionless engineering strain [-]
    float force_raw = 0.0f;        // Original sensor reading
    std::string force_raw_unit;    // Original sensor unit
    float force_N = 0.0f;          // Normalized force [N]
    float lineTension_N_m = 0.0f;  // Normalized line tension [N/m]
};

struct CyclicRecoveryReading {
    float recoveryElapsed_s = 0.0f; // Elapsed hold time: 60s, 1800s (30m), 86400s (24h)
    float residualGaugeLength_mm = 0.0f;
    float residualExtension_pct = 0.0f;
};

struct CyclicTensileSeries {
    std::string materialId;
    std::string specimenId;
    std::string testId;             // test_id; with material and specimen it identifies the series (2026-11-22)
    std::string methodEdition;      // test_method_edition ("" = not stated)
    float u_gaugeLength_mm = std::numeric_limits<float>::quiet_NaN();   // standard uncertainties as supplied (NaN: not supplied)
    float u_specimenWidth_mm = std::numeric_limits<float>::quiet_NaN();
    std::string uncertaintyBasis, instrumentId, loadCellId;
    std::string direction;          // "COURSE", "WALE", "BIAS45"
    std::string testMethod;
    float targetExtension_pct = 0.0f;
    int cyclesPlanned = 5;
    float gaugeLength_mm = 100.0f;
    float specimenWidth_mm = 50.0f;
    float crossheadSpeed_mm_min = 500.0f;
    float dataRate_Hz = 10.0f;
    std::vector<CyclicDataPoint> points;
    std::vector<CyclicRecoveryReading> recoveryReadings;

    // Derived observations
    float hysteresisArea_J_m2 = 0.0f;
    float residualSet_pct = 0.0f;
};

struct ElasticBindingRecord {
    std::string materialId;             // 2026-11-22: with specimenId and testId, the record's identity
    std::string specimenId;
    std::string testId;
    std::string materialRole;           // "BINDING_BASELINE_B1" or "BINDING_ALTERNATIVE_B2"
    std::string bindingConstruction;    // "SELF_FABRIC_JERSEY" or "WOVEN_ELASTIC_WEBBING"
    std::string specimenForm;           // "STRIP", "LOOP", "FINISHED_BAND"
    float relaxedLength_mm = 0.0f;
    float workingLength_mm = 0.0f;
    float specimenWidth_mm = 35.0f;
    float loopPinDiameter_mm = 0.0f;
    std::vector<CyclicDataPoint> rawCurve;
    std::vector<CyclicRecoveryReading> recoveryReadings;
    std::string seamOrEdgeObservation;
};

struct SurfaceFrictionRecord {
    std::string specimenId;
    std::string direction;              // "COURSE", "WALE"
    std::string contactSurface;         // e.g. "SILICONE_SKIN_SIMULANT"
    float normalLoad_N = 1.96f;         // Sled normal load [N]
    float slidingSpeed_mm_min = 150.0f; // Sled sliding velocity
    float staticCoefficientMuS = 0.0f;  // Static friction coefficient
    float kineticCoefficientMuK = 0.0f; // Kinetic friction coefficient
    bool isCustomExploratory = true;    // Flagged non-accredited exploratory research
};

struct DerivedMeasurementRecord {
    std::string derivedId;
    std::string quantity;
    std::string direction;
    float targetExtension_pct = 0.0f;
    int cycleNumber = 1;
    float recoveryElapsed_s = 0.0f;
    std::string statistic; // "MEAN", "MEDIAN", etc.
    float value = 0.0f;
    std::string unit;
    float normalizedValue = 0.0f;
    std::string calculationMethod;
    std::string dataOrigin;
    std::string reviewStatus;
};

// Per-specimen audit trail from the metadata CSV (CLOSE_FIT_LAB_DATA_GUIDE.md sections 8, 10, 11). Every specimen of a
// material must pass the verification gate before the material can be PHYSICAL_DATA_VERIFIED (2026-11-21).
// One monotonic tensile test as recorded: identity, conditions and every raw observation in CSV order (2026-11-22).
struct TensileRawObservation {
    float u_force_N = std::numeric_limits<float>::quiet_NaN();          // standard uncertainty as supplied (NaN: not supplied)
    float u_displacement_mm = std::numeric_limits<float>::quiet_NaN();
    int sourceRow = 0;
    int sampleIndex = -1;
    float time_s = 0.0f;
    float displacement_mm = 0.0f;
    float force_raw = 0.0f;
    std::string force_raw_unit;
    float strain = 0.0f;
    float force_N = 0.0f;
    float lineTension_N_m = 0.0f;
};

struct TensileSeriesRecord {
    std::string materialId, specimenId, testId, direction, testMethod;
    float gaugeLength_mm = 0.0f, specimenWidth_mm = 0.0f;
    float crossheadSpeed_mm_min = std::numeric_limits<float>::quiet_NaN();   // NaN: not stated
    std::string methodEdition, preload;   // "" = not stated (preload: value and unit as recorded)
    float u_gaugeLength_mm = std::numeric_limits<float>::quiet_NaN(), u_specimenWidth_mm = std::numeric_limits<float>::quiet_NaN();
    std::string uncertaintyBasis, instrumentId, loadCellId;
    std::vector<TensileRawObservation> observations;
};

// Derived replicate statistics of one group of COMPATIBLE specimens (2026-11-22). Never written back into raw records.
// Grid: the union of the specimens' own sample strains inside the common observed domain [max of minima, min of maxima]
// (no extrapolation); each specimen is linearly interpolated onto it. The statistical unit is the specimen: n is the number
// of specimens, not of samples. sd uses n - 1; the 95% confidence half-width (Student t) is given only for n >= 3 and
// assumes independent, normally distributed specimen responses at each strain.
struct ReplicateAggregate {
    std::string kind;              // MONOTONIC_TENSILE, CYCLIC_LOADING_CYCLE1, CYCLIC_UNLOADING_CYCLE1
    std::string groupKey;          // compatibility key (direction, method, gauge, width, speed[, target extension])
    std::string direction, testMethod;
    float gaugeLength_mm = 0.0f, specimenWidth_mm = 0.0f, crossheadSpeed_mm_min = 0.0f, targetExtension_pct = 0.0f;
    std::vector<std::string> specimenIds, testIds;
    int replicates = 0;
    float domainLo = 0.0f, domainHi = 0.0f;
    std::vector<float> strain, mean, sd, minimum, maximum, cv, ci95HalfWidth;   // sd, cv, ci95 = NaN where undefined
    std::string status;            // OK, SINGLE_SPECIMEN, NO_COMMON_DOMAIN
    // Grouping metadata (2026-11-22, later): COMPLETE when lot, conditioning, method edition (and preload for monotonic
    // tests) are known for every specimen; INSUFFICIENT_METADATA when any is unknown. Unknown values are a separate key
    // ("?"), so specimens with unknown metadata are never pooled with specimens whose value is known.
    std::string metadataStatus;
    std::vector<std::string> missingMetadata;
    // Instrument (measurement) uncertainty of the mean, per grid point: an UPPER BOUND (mean of the specimens' standard
    // uncertainties; valid for any non-negative correlation between specimens). Separate from sd / ci95HalfWidth, which
    // describe between-specimen variation. NaN unless every specimen supplied it on the same basis.
    std::vector<float> instrumentUncertainty;
    std::string instrumentUncertaintyStatus;   // AVAILABLE, UNAVAILABLE (inputs missing), INCONSISTENT_BASIS
    std::string uncertaintyBasis;
    std::vector<std::string> instruments;      // distinct instrument / load-cell identities in the group
    std::string method = "union of specimen sample strains within the common domain; linear interpolation; no extrapolation";
};

struct SpecimenAuditRecord {
    std::string specimenId;
    std::string dataOrigin;
    std::string laboratory;
    std::string calibrationCertificateRef;
    std::string auditStatus;
    std::string reviewer;
    std::string reviewDate;
    std::string verificationDate;
    std::string rawSourceFile;
    std::string rawSourceSha256;
    bool provenanceVerified = false;
    // Byte-level check of rawSourceSha256 against the raw file (FabricCsvImporter::verifyRawFileDigests):
    // NOT_CHECKED, VERIFIED_MATCH, MISMATCH, FILE_NOT_FOUND, NO_EXPECTED_DIGEST, MALFORMED_EXPECTED_DIGEST, NO_RAW_FILE.
    // A match is content integrity only: it does not establish who produced the file.
    std::string rawDigestStatus = "NOT_CHECKED";
    std::string computedRawSha256;
    uint64_t rawFileBytes = 0;
    // Grouping metadata as recorded ("" = not stated). Used for replicate compatibility (2026-11-22, later).
    std::string manufacturingLot, supplierArticle, conditioningStandard, conditioningTemperatureC, conditioningRelativeHumidityPct,
        conditioningDurationH;
};

// One physical-property reading as recorded (physical_raw_data), with the derived value it implies (2026-11-22, later).
struct PhysicalReading {
    std::string materialId, specimenId, testId, property, testMethod, methodEdition, direction, contactSurface;
    int sourceRow = 0, readingIndex = -1;
    float readingValue = 0.0f, secondaryValue = std::numeric_limits<float>::quiet_NaN();
    std::string readingUnit, secondaryUnit;
    // Derived: AREAL_MASS -> g/m2 (mass / area); AREAL_DENSITY (historical direct reading) -> g/m2; THICKNESS -> mm;
    // FRICTION_* -> coefficient (friction force / normal load, or a historical direct coefficient); counts -> 1/cm.
    float derivedValue = std::numeric_limits<float>::quiet_NaN();
    std::string derivedUnit;
    std::string condition;   // grouping condition: presser pressure (thickness) or normal load (friction), as recorded
    std::string status;      // DERIVED, NOT_DERIVABLE (reason in note), UNRECOGNIZED_PROPERTY (kept, not aggregated)
    std::string note;
};

// Between-specimen statistics of a scalar physical property for one compatible group (2026-11-22, later). The statistical
// unit is the specimen: each specimen's value is the mean of its readings; n counts specimens. withinSpecimenSd is the
// pooled sd of repeated readings on the same specimen (NaN when no specimen has repeats).
struct PropertyAggregate {
    std::string property, groupKey, testMethod, direction, contactSurface, condition, unit;
    std::vector<std::string> specimenIds;
    int replicates = 0, readings = 0;
    float mean = 0.0f, sd = 0.0f, minimum = 0.0f, maximum = 0.0f, cv = 0.0f, ci95HalfWidth = 0.0f, withinSpecimenSd = 0.0f;
    float pooledRatio = std::numeric_limits<float>::quiet_NaN();   // AREAL_MASS only: total mass / total area, g/m2
    std::string status;            // OK, SINGLE_SPECIMEN
    std::string metadataStatus;    // COMPLETE, INSUFFICIENT_METADATA
    std::vector<std::string> missingMetadata;
};

// Row-level outcome of one raw-data row (binding importer, 2026-11-22, later). No cell contents beyond identifiers and a
// short numeric summary are copied.
struct RowDiagnostic {
    std::string sourceFile;
    int row = 0;
    std::string materialId, specimenId, recordType;
    std::string status;            // ACCEPTED, ACCEPTED_RECOVERY, REJECTED
    std::string reason;            // empty when accepted
    std::string summary;
};

struct CloseFitMaterialDataset {
    std::string projectId;
    std::string materialId;
    std::string materialRole = "JERSEY_BODY";
    MaterialCalibrationState calibrationState = MaterialCalibrationState::TEST_ONLY;

    // Specimen record representation (compatible with primary schema). Holds the LAST metadata row of the material;
    // the provenance decision uses specimenAudits (every specimen), not this record alone.
    FabricSpecimenRecord specimenRecord;
    std::vector<SpecimenAuditRecord> specimenAudits;
    std::vector<std::string> verificationBlockers;   // why the material is not PHYSICAL_DATA_VERIFIED (empty when it is)
    std::vector<TensileSeriesRecord> tensileSeries;   // every monotonic tensile test with identity and raw observations
    std::vector<PhysicalReading> physicalReadings;   // every physical-property reading, as recorded
    std::vector<PropertyAggregate> propertyAggregates;   // derived, one per compatible group
    std::vector<ReplicateAggregate> replicateAggregates;   // derived, one per compatible group
    // Which aggregate each constitutive curve was built from, or why none was (fallback stiffness kept).
    std::string courseCurveSource, waleCurveSource, bias45CurveSource, courseUnloadingSource, waleUnloadingSource;

    // Detailed close-fit measurement series
    std::vector<CyclicTensileSeries> cyclicSeries;
    std::vector<ElasticBindingRecord> bindingRecords;
    std::vector<SurfaceFrictionRecord> frictionRecords;
    std::vector<DerivedMeasurementRecord> derivedMeasurements;

    // Stitch density (courses and wales per cm)
    float stitchDensityCourses_cm = 0.0f;
    float stitchDensityWales_cm = 0.0f;

    // True strain-rate comparison series (30% cyclic at 50, 500, 2000 mm/min). Every series at a speed is kept
    // (2026-11-22: previously one per speed, later specimens overwriting earlier ones).
    std::map<float, std::vector<CyclicTensileSeries>> rateSeriesCourse;
    std::map<float, std::vector<CyclicTensileSeries>> rateSeriesWale;

    // Material B1: Baseline self-fabric sewn loop properties
    ElasticBindingRecord baselineB1Loop;
    bool hasBaselineB1 = false;

    // Material B2: Optional alternative elastic webbing properties
    ElasticBindingRecord alternativeB2Webbing;
    bool hasAlternativeB2 = false;

    // Constructed constitutive models
    FabricTensileCurve courseTensileCurve;
    FabricTensileCurve waleTensileCurve;
    FabricTensileCurve bias45TensileCurve;
    FabricTensileCurve courseUnloadingCurve;
    FabricTensileCurve waleUnloadingCurve;

    // Measured diagnostics (Tier B)
    float courseWaleModulusRatio = 1.0f;
    float courseInitialModulus_N_m = 0.0f;
    float waleInitialModulus_N_m = 0.0f;
    float courseHysteresisArea_J_m2 = 0.0f;
    float waleHysteresisArea_J_m2 = 0.0f;
    float courseResidualSet_pct = 0.0f;
    float waleResidualSet_pct = 0.0f;
};

// ============================================================================
// Import Result Structure
// ============================================================================

// Row accounting for one raw-data file (2026-11-22): every input row is either parsed or rejected with a reason.
struct IngestionReport {
    int inputRows = 0;
    int parsedObservations = 0;
    int recoveryReadings = 0;
    int series = 0;
    int loadingPoints = 0;
    int unloadingPoints = 0;
    int rejectedRows = 0;
    std::map<std::string, int> rejectionReasons;
    void reject(const std::string& why) { ++rejectedRows; ++rejectionReasons[why]; }
};

// Every CSV read by importFromDirectory: its exact bytes were hashed and the same buffer was parsed. The digest is a
// generated content fingerprint for traceability, not a verification of origin.
struct InputFileRecord {
    std::string role, path, sha256;
    uint64_t bytes = 0;
};

struct CsvImportResult {
    bool success = false;
    std::string inputSource;
    std::vector<InputFileRecord> inputFiles;
    IngestionReport tensileReport, cyclicReport, physicalReport, bindingReport;
    std::vector<RowDiagnostic> bindingRows;   // one entry per binding CSV row
    MaterialCalibrationState calibrationState = MaterialCalibrationState::TEST_ONLY;
    std::vector<std::string> importedSpecimenIds;
    std::vector<std::string> rejectedSpecimenIds;
    std::vector<std::string> errors;   // "Row 14 [col 'force_raw']: Non-numeric value"
    std::vector<std::string> warnings; // "Row 2: Missing optional operator name"
    std::map<std::string, CloseFitMaterialDataset> datasets; // Keyed by materialId

    bool hasErrors() const { return !errors.empty(); }
    void addError(int row, const std::string& col, const std::string& msg) {
        std::ostringstream ss;
        ss << "Row " << row;
        if (!col.empty()) ss << " [col '" << col << "']";
        ss << ": " << msg;
        errors.push_back(ss.str());
        success = false;
    }
    void addWarning(int row, const std::string& col, const std::string& msg) {
        std::ostringstream ss;
        ss << "Row " << row;
        if (!col.empty()) ss << " [col '" << col << "']";
        ss << ": " << msg;
        warnings.push_back(ss.str());
    }
};

// ============================================================================
// Extended Unit Normalization Engine
// ============================================================================

class FabricUnitNormalizer {
public:
    // Force -> Newtons [N]
    static bool toNewtons(float val, const std::string& unit, float& outN) {
        if (unit.empty() || std::isnan(val) || std::isinf(val)) return false;
        if (unit == "N") { outN = val; return true; }
        if (unit == "cN") { outN = val * 0.01f; return true; }
        if (unit == "gf") { outN = val * 0.00980665f; return true; }
        if (unit == "kgf") { outN = val * 9.80665f; return true; }
        if (unit == "lbf") { outN = val * 4.4482216f; return true; }
        return false;
    }

    // Length / Displacement / Width -> Millimeters [mm]
    static bool toMillimeters(float val, const std::string& unit, float& outMm) {
        if (unit.empty() || std::isnan(val) || std::isinf(val)) return false;
        if (unit == "mm") { outMm = val; return true; }
        if (unit == "cm") { outMm = val * 10.0f; return true; }
        if (unit == "m") { outMm = val * 1000.0f; return true; }
        if (unit == "in" || unit == "inch") { outMm = val * 25.4f; return true; }
        return false;
    }

    // Length / Displacement / Width -> Meters [m]
    static bool toMeters(float val, const std::string& unit, float& outM) {
        float mm = 0.0f;
        if (!toMillimeters(val, unit, mm)) return false;
        outM = mm * 0.001f;
        return true;
    }

    // Line Tension -> N/m
    static bool toNPerM(float val, const std::string& unit, float& outNPerM) {
        if (unit.empty() || std::isnan(val) || std::isinf(val)) return false;
        if (unit == "N/m") { outNPerM = val; return true; }
        if (unit == "N/cm") { outNPerM = val * 100.0f; return true; }
        if (unit == "N/mm") { outNPerM = val * 1000.0f; return true; }
        if (unit == "gf/cm") { outNPerM = val * 0.980665f; return true; }
        if (unit == "kgf/m") { outNPerM = val * 9.80665f; return true; }
        if (unit == "lbf/in") { outNPerM = val * 175.126835f; return true; }
        return false;
    }

    // Areal Mass Density -> kg/m^2
    static bool toKgPerM2(float val, const std::string& unit, float& outKgM2) {
        if (unit.empty() || std::isnan(val) || std::isinf(val)) return false;
        if (unit == "kg/m2" || unit == "kg/m^2") { outKgM2 = val; return true; }
        if (unit == "g/m2" || unit == "g/m^2" || unit == "gsm" || unit == "GSM") {
            outKgM2 = val * 1e-3f;
            return true;
        }
        if (unit == "oz/yd2" || unit == "oz/yd^2") {
            outKgM2 = val * 0.0339057f;
            return true;
        }
        return false;
    }

    // Time -> Seconds [s]
    static bool toKilograms(float val, const std::string& unit, float& outKg) {
        if (unit == "kg") { outKg = val; return true; }
        if (unit == "g") { outKg = val * 1e-3f; return true; }
        if (unit == "mg") { outKg = val * 1e-6f; return true; }
        return false;
    }
    static bool toSquareMeters(float val, const std::string& unit, float& outM2) {
        if (unit == "m2" || unit == "m^2") { outM2 = val; return true; }
        if (unit == "cm2" || unit == "cm^2") { outM2 = val * 1e-4f; return true; }
        if (unit == "mm2" || unit == "mm^2") { outM2 = val * 1e-6f; return true; }
        return false;
    }
    static bool toSeconds(float val, const std::string& unit, float& outS) {
        if (unit.empty() || std::isnan(val) || std::isinf(val)) return false;
        if (unit == "s" || unit == "sec") { outS = val; return true; }
        if (unit == "ms") { outS = val * 0.001f; return true; }
        if (unit == "min") { outS = val * 60.0f; return true; }
        if (unit == "h" || unit == "hr") { outS = val * 3600.0f; return true; }
        return false;
    }

    // Speed -> mm/min
    static bool toMmPerMin(float val, const std::string& unit, float& outMmMin) {
        if (unit.empty() || std::isnan(val) || std::isinf(val)) return false;
        if (unit == "mm/min") { outMmMin = val; return true; }
        if (unit == "mm/s") { outMmMin = val * 60.0f; return true; }
        if (unit == "m/min") { outMmMin = val * 1000.0f; return true; }
        return false;
    }
};

// ============================================================================
// RFC 4180 High-Performance CSV Parser
// ============================================================================

class FabricCsvParser {
public:
    struct CsvRow {
        int lineNumber = 0;
        std::vector<std::string> fields;
    };

    struct CsvDocument {
        std::vector<std::string> headers;
        std::map<std::string, size_t> headerMap;
        std::vector<CsvRow> rows;

        bool hasColumn(const std::string& colName) const {
            return headerMap.find(colName) != headerMap.end();
        }

        int columnIndex(const std::string& colName) const {
            auto it = headerMap.find(colName);
            return (it != headerMap.end()) ? static_cast<int>(it->second) : -1;
        }

        std::string getValue(const CsvRow& row, const std::string& colName, const std::string& defaultVal = "") const {
            int idx = columnIndex(colName);
            if (idx >= 0 && idx < static_cast<int>(row.fields.size())) {
                return row.fields[idx];
            }
            return defaultVal;
        }
    };

    // Parses raw CSV text into a structured CsvDocument
    static bool parse(const std::string& csvContent, CsvDocument& outDoc, std::vector<std::string>& outErrors) {
        outDoc.headers.clear();
        outDoc.headerMap.clear();
        outDoc.rows.clear();

        if (csvContent.empty()) {
            outErrors.push_back("CSV file content is empty.");
            return false;
        }

        std::vector<std::vector<std::string>> rawRows;
        std::vector<int> lineNumbers;

        std::vector<std::string> currentRow;
        std::string currentField;
        bool inQuotes = false;
        int currentLineNumber = 1;
        int fieldStartLineNumber = 1;

        for (size_t i = 0; i < csvContent.size(); ++i) {
            char c = csvContent[i];

            if (inQuotes) {
                if (c == '"') {
                    if (i + 1 < csvContent.size() && csvContent[i + 1] == '"') {
                        currentField.push_back('"');
                        ++i; // skip escaped quote
                    } else {
                        inQuotes = false;
                    }
                } else {
                    currentField.push_back(c);
                    if (c == '\n') currentLineNumber++;
                }
            } else {
                if (c == '"') {
                    inQuotes = true;
                    fieldStartLineNumber = currentLineNumber;
                } else if (c == ',') {
                    trimField(currentField);
                    currentRow.push_back(currentField);
                    currentField.clear();
                } else if (c == '\r') {
                    if (i + 1 < csvContent.size() && csvContent[i + 1] == '\n') {
                        ++i;
                    }
                    trimField(currentField);
                    currentRow.push_back(currentField);
                    currentField.clear();
                    rawRows.push_back(currentRow);
                    lineNumbers.push_back(currentLineNumber);
                    currentRow.clear();
                    currentLineNumber++;
                } else if (c == '\n') {
                    trimField(currentField);
                    currentRow.push_back(currentField);
                    currentField.clear();
                    rawRows.push_back(currentRow);
                    lineNumbers.push_back(currentLineNumber);
                    currentRow.clear();
                    currentLineNumber++;
                } else {
                    currentField.push_back(c);
                }
            }
        }

        // Flush remaining field/row
        if (!currentField.empty() || !currentRow.empty()) {
            trimField(currentField);
            currentRow.push_back(currentField);
            rawRows.push_back(currentRow);
            lineNumbers.push_back(currentLineNumber);
        }

        if (inQuotes) {
            outErrors.push_back("Unclosed quotation mark starting at line " + std::to_string(fieldStartLineNumber));
            return false;
        }

        if (rawRows.empty()) {
            outErrors.push_back("No CSV rows found.");
            return false;
        }

        // Parse header row
        outDoc.headers = rawRows[0];
        for (size_t c = 0; c < outDoc.headers.size(); ++c) {
            std::string h = outDoc.headers[c];
            trimField(h);
            outDoc.headers[c] = h;
            outDoc.headerMap[h] = c;
        }

        // Parse data rows
        for (size_t r = 1; r < rawRows.size(); ++r) {
            const auto& rowFields = rawRows[r];
            // Skip empty blank lines
            if (rowFields.size() == 1 && rowFields[0].empty()) continue;

            if (rowFields.size() != outDoc.headers.size()) {
                outErrors.push_back("Line " + std::to_string(lineNumbers[r]) +
                                   ": Column count mismatch. Header has " + std::to_string(outDoc.headers.size()) +
                                   " columns, but row has " + std::to_string(rowFields.size()));
                continue;
            }

            CsvRow row;
            row.lineNumber = lineNumbers[r];
            row.fields = rowFields;
            outDoc.rows.push_back(row);
        }

        return outErrors.empty();
    }

    // Checks if field indicates a standardized missing value token
    static bool isMissingToken(const std::string& field) {
        return field == "NA" || field == "NR";
    }

    // Validates whether field contains a non-empty, non-sentinel value
    static bool isValidValue(const std::string& field) {
        if (field.empty() || field == "-" || field == "?" || field == "none" ||
            field == "null" || field == "N/A" || field == "999") {
            return false;
        }
        return true;
    }

    // Safely parses a floating-point number, checking for non-finite values and missing tokens
    static bool parseNumber(const std::string& str, float& outVal, bool allowMissing = true) {
        if (str.empty()) return false;
        if (isMissingToken(str)) {
            return allowMissing;
        }
        if (!isValidValue(str)) return false;

        char* end = nullptr;
        errno = 0;
        double v = std::strtod(str.c_str(), &end);
        if (errno != 0 || end == str.c_str() || *end != '\0') {
            return false;
        }
        if (std::isnan(v) || std::isinf(v)) {
            return false;
        }
        outVal = static_cast<float>(v);
        return true;
    }

private:
    static void trimField(std::string& s) {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    }
};

// ============================================================================
// Core Laboratory Measurement CSV Importer
// ============================================================================

class FabricCsvImporter {
public:
    // Imports a complete laboratory package from a folder containing the 6 standardized CSV files
    static CsvImportResult importFromDirectory(const std::string& dirPath) {
        // Reads a file once; the returned buffer is both hashed and parsed (one snapshot, no re-read).
        auto snapshot = [](CsvImportResult& res, const std::string& role, const std::string& path) {
            std::string bytes = readFile(path);
            res.inputFiles.push_back({role, path, Sha256::hex(bytes), static_cast<uint64_t>(bytes.size())});
            return bytes;
        };
        CsvImportResult result;
        result.inputSource = dirPath;
        result.success = true;

        namespace fs = std::filesystem;
        if (!fs::exists(dirPath) || !fs::is_directory(dirPath)) {
            result.errors.push_back("Directory path '" + dirPath + "' does not exist or is not a directory.");
            result.success = false;
            return result;
        }

        // Helper to locate file by name
        auto findFile = [&](const std::string& name) -> std::string {
            fs::path p1 = fs::path(dirPath) / name;
            if (fs::exists(p1)) return p1.string();
            fs::path p2 = fs::path(dirPath) / (name + ".csv");
            if (fs::exists(p2)) return p2.string();
            return "";
        };

        std::string metaPath = findFile("specimen_metadata");
        if (metaPath.empty()) metaPath = findFile("specimen_metadata_template");

        std::string physPath = findFile("physical_raw_data");
        if (physPath.empty()) physPath = findFile("physical_raw_data_template");

        std::string tensPath = findFile("tensile_raw_data");
        if (tensPath.empty()) tensPath = findFile("tensile_raw_data_template");

        std::string cycPath = findFile("cyclic_tensile_raw_data");
        if (cycPath.empty()) cycPath = findFile("cyclic_tensile_raw_data_template");

        std::string bndPath = findFile("elastic_binding_raw_data");
        if (bndPath.empty()) bndPath = findFile("elastic_binding_raw_data_template");

        std::string derPath = findFile("derived_measurements");
        if (derPath.empty()) derPath = findFile("derived_measurements_template");

        if (metaPath.empty()) {
            result.errors.push_back("Mandatory metadata file 'specimen_metadata.csv' not found in directory.");
            result.success = false;
            return result;
        }

        // 1. Ingest Specimen Metadata
        std::string metaContent = snapshot(result, "specimen_metadata", metaPath);
        importSpecimenMetadata(metaContent, result);
        if (result.hasErrors()) {
            result.success = false;
            return result;
        }

        // 2. Ingest Physical Raw Data
        if (!physPath.empty()) {
            std::string physContent = snapshot(result, "physical_raw_data", physPath);
            importPhysicalRawData(physContent, result);
        }

        // 3. Ingest Monotonic Tensile Data
        if (!tensPath.empty()) {
            std::string tensContent = snapshot(result, "tensile_raw_data", tensPath);
            importTensileRawData(tensContent, result);
        }

        // 4. Ingest Cyclic Tensile Data
        if (!cycPath.empty()) {
            std::string cycContent = snapshot(result, "cyclic_tensile_raw_data", cycPath);
            importCyclicTensileRawData(cycContent, result);
        }

        // 5. Ingest Elastic Binding Data
        if (!bndPath.empty()) {
            std::string bndContent = snapshot(result, "elastic_binding_raw_data", bndPath);
            importElasticBindingRawData(bndContent, result, bndPath);
        }

        // 6. Ingest Derived Measurements
        if (!derPath.empty()) {
            std::string derContent = snapshot(result, "derived_measurements", derPath);
            importDerivedMeasurements(derContent, result);
        }

        // 7. Byte-level check of each specimen's raw source file against its declared SHA-256 (relative paths resolve
        //    against the import directory).
        verifyRawFileDigests(result, dirPath);

        // 8. Finalize Datasets, Provenance & Constitutive Curves
        finalizeDatasets(result);

        result.success = !result.hasErrors();
        return result;
    }

    // Convenience method to import and return a specific dataset by material ID (or the first available)
    static CloseFitMaterialDataset createDatasetFromTemplates(const std::string& dirPath, const std::string& targetMaterialId = "") {
        CsvImportResult res = importFromDirectory(dirPath);
        if (!targetMaterialId.empty()) {
            auto it = res.datasets.find(targetMaterialId);
            if (it != res.datasets.end()) return it->second;
        }
        if (!res.datasets.empty()) {
            return res.datasets.begin()->second;
        }
        return CloseFitMaterialDataset{};
    }

    // 1. Ingests specimen metadata CSV
    static bool importSpecimenMetadata(const std::string& csvContent, CsvImportResult& result) {
        FabricCsvParser::CsvDocument doc;
        std::vector<std::string> parseErrors;
        if (!FabricCsvParser::parse(csvContent, doc, parseErrors)) {
            for (const auto& err : parseErrors) result.errors.push_back("Metadata parse error: " + err);
            result.success = false;
            return false;
        }

        // Verify required columns
        const std::vector<std::string> requiredCols = {
            "project_id", "material_id", "specimen_id", "fabric_construction",
            "laboratory_name", "data_origin"
        };
        for (const auto& req : requiredCols) {
            if (!doc.hasColumn(req)) {
                result.errors.push_back("Metadata CSV is missing mandatory column '" + req + "'");
                result.success = false;
                return false;
            }
        }

        for (const auto& row : doc.rows) {
            std::string specId = doc.getValue(row, "specimen_id");
            if (specId.empty()) {
                result.addError(row.lineNumber, "specimen_id", "Specimen ID cannot be empty.");
                continue;
            }

            std::string matId = doc.getValue(row, "material_id");
            if (matId.empty()) {
                result.addError(row.lineNumber, "material_id", "Material ID cannot be empty.");
                continue;
            }

            // Create or retrieve dataset
            auto& ds = result.datasets[matId];
            ds.projectId = doc.getValue(row, "project_id");
            ds.materialId = matId;
            ds.materialRole = doc.getValue(row, "material_role", "JERSEY_BODY");

            FabricSpecimenRecord& r = ds.specimenRecord;
            r.specimenId = specId;
            r.name = doc.getValue(row, "supplier_article", specId);
            r.fabricConstruction = doc.getValue(row, "fabric_construction");
            r.weaveKnitType = doc.getValue(row, "knit_or_binding_type");

            // Provenance mapping
            r.provenance.dataOrigin = doc.getValue(row, "data_origin", "ILLUSTRATIVE_SYNTHETIC_FIXTURE");
            r.provenance.laboratoryOrSource = doc.getValue(row, "laboratory_name");
            r.provenance.laboratoryAccreditation = doc.getValue(row, "laboratory_accreditation");
            r.provenance.operatorName = doc.getValue(row, "operator");
            r.provenance.measurementDateISO8601 = doc.getValue(row, "test_date_iso8601");
            r.provenance.instrumentDetails = doc.getValue(row, "instrument_id");
            r.provenance.calibrationCertificateRef = doc.getValue(row, "calibration_certificate_ref");
            r.provenance.testProtocolVersion = doc.getValue(row, "test_method");
            r.provenance.auditStatus = doc.getValue(row, "audit_status", "UNVERIFIED");
            r.provenance.auditReason = doc.getValue(row, "audit_reason");

            std::string provVerStr = doc.getValue(row, "provenance_verified", "false");
            r.provenance.provenanceVerified = (provVerStr == "true" || provVerStr == "1" || provVerStr == "TRUE");

            SpecimenAuditRecord audit;
            audit.specimenId = specId;
            audit.dataOrigin = r.provenance.dataOrigin;
            audit.laboratory = r.provenance.laboratoryOrSource;
            audit.calibrationCertificateRef = r.provenance.calibrationCertificateRef;
            audit.auditStatus = r.provenance.auditStatus;
            audit.reviewer = doc.getValue(row, "reviewer");
            audit.reviewDate = doc.getValue(row, "review_date_iso8601");
            audit.verificationDate = doc.getValue(row, "verification_date_iso8601");
            audit.rawSourceFile = doc.getValue(row, "raw_source_file");
            audit.rawSourceSha256 = doc.getValue(row, "raw_source_file_sha256");
            audit.provenanceVerified = r.provenance.provenanceVerified;
            auto stated = [&](const char* col) { const std::string v = doc.getValue(row, col); return auditValuePresent(v) ? v : std::string(); };
            audit.manufacturingLot = stated("manufacturing_lot");
            audit.supplierArticle = stated("supplier_article");
            audit.conditioningStandard = stated("conditioning_standard");
            audit.conditioningTemperatureC = stated("conditioning_temperature_C");
            audit.conditioningRelativeHumidityPct = stated("conditioning_relative_humidity_pct");
            audit.conditioningDurationH = stated("conditioning_duration_h");
            // A specimen may have several metadata rows (one per test). They must agree on lot and conditioning.
            bool conflict = false;
            for (const auto& prev : ds.specimenAudits)
                if (prev.specimenId == specId &&
                    (prev.manufacturingLot != audit.manufacturingLot || prev.conditioningStandard != audit.conditioningStandard ||
                     prev.conditioningTemperatureC != audit.conditioningTemperatureC ||
                     prev.conditioningRelativeHumidityPct != audit.conditioningRelativeHumidityPct || prev.conditioningDurationH != audit.conditioningDurationH))
                    conflict = true;
            if (conflict) {
                result.addError(row.lineNumber, "manufacturing_lot", "Metadata rows of specimen " + specId + " disagree on lot or conditioning");
                continue;
            }
            ds.specimenAudits.push_back(audit);

            // Environmental conditioning
            std::string tempStr = doc.getValue(row, "conditioning_temperature_C");
            std::string rhStr = doc.getValue(row, "conditioning_relative_humidity_pct");
            std::string durStr = doc.getValue(row, "conditioning_duration_h");
            float tVal = 20.0f, rhVal = 65.0f, durVal = 24.0f;
            if (FabricCsvParser::parseNumber(tempStr, tVal)) r.environment.temperature_C = tVal;
            if (FabricCsvParser::parseNumber(rhStr, rhVal)) r.environment.relativeHumidityPct = rhVal;
            if (FabricCsvParser::parseNumber(durStr, durVal)) r.environment.conditioningDurationHours = durVal;
            r.environment.standard = doc.getValue(row, "conditioning_standard", "ISO_139");

            // Dimensions
            std::string wStr = doc.getValue(row, "nominal_width_mm");
            std::string lStr = doc.getValue(row, "nominal_length_mm");
            float wMm = 50.0f, lMm = 200.0f;
            FabricCsvParser::parseNumber(wStr, wMm);
            FabricCsvParser::parseNumber(lStr, lMm);

            // Finished band relaxed circumference (for Material B1/B2)
            std::string circStr = doc.getValue(row, "finished_band_relaxed_circumference_mm");
            float circMm = 0.0f;
            if (FabricCsvParser::parseNumber(circStr, circMm) && circMm > 0.0f) {
                if (ds.materialRole.find("BINDING") != std::string::npos ||
                    doc.getValue(row, "test_type").find("LOOP") != std::string::npos) {
                    ds.baselineB1Loop.relaxedLength_mm = circMm;
                    ds.baselineB1Loop.specimenForm = "FINISHED_BAND";
                    ds.hasBaselineB1 = true;
                }
            }

            result.importedSpecimenIds.push_back(specId);
        }

        return true;
    }

    // 2. Ingests physical raw data (CLOSE_FIT_LAB_DATA_GUIDE.md section 11: property, reading_value / unit, secondary_value /
    //    unit, contact_surface). Every row is kept as a PhysicalReading (2026-11-22, later; previously only the LAST areal
    //    density / thickness row was kept, AREAL_MASS and COURSE_COUNT / WALE_COUNT rows were dropped silently, a friction
    //    force was stored as if it were the coefficient, kinetic readings were attached to whichever static record came
    //    last, and a missing counterface became "SILICONE_SKIN_SIMULANT"). Interpretation:
    //      AREAL_MASS            reading = mass, secondary = specimen area           -> g/m2 = mass / area
    //      AREAL_DENSITY (hist.) reading = areal density                             -> g/m2
    //      THICKNESS             reading = thickness, secondary = presser pressure   -> mm, grouped by pressure
    //      FRICTION_STATIC/_KINETIC reading = friction force, secondary = normal load (same unit) -> coefficient F/N; a
    //                            dimensionless reading without a normal load is a historical direct coefficient
    //      COURSE_COUNT / WALE_COUNT (and STITCH_DENSITY_* / *_PER_CM)               -> 1/cm
    //    Unrecognised properties (no schema exists for bending or shear) are kept as UNRECOGNIZED_PROPERTY and not aggregated.
    static bool importPhysicalRawData(const std::string& csvContent, CsvImportResult& result) {
        FabricCsvParser::CsvDocument doc;
        std::vector<std::string> parseErrors;
        if (!FabricCsvParser::parse(csvContent, doc, parseErrors)) {
            for (const auto& err : parseErrors) result.errors.push_back("Physical data parse error: " + err);
            return false;
        }
        IngestionReport& rep = result.physicalReport;
        for (const auto& row : doc.rows) {
            ++rep.inputRows;
            auto reject = [&](const std::string& col, const std::string& why) { rep.reject(why); result.addError(row.lineNumber, col, why); };
            const std::string matId = doc.getValue(row, "material_id");
            if (matId.empty()) { reject("material_id", "Missing material_id"); continue; }
            PhysicalReading rd;
            rd.materialId = matId;
            rd.specimenId = doc.getValue(row, "specimen_id");
            rd.testId = doc.getValue(row, "test_id");
            rd.property = doc.getValue(row, "property");
            std::transform(rd.property.begin(), rd.property.end(), rd.property.begin(), ::toupper);
            rd.testMethod = methodOrUnspecified(doc.getValue(row, "test_method"));
            const std::string ed = doc.getValue(row, "test_method_edition");
            rd.methodEdition = auditValuePresent(ed) ? ed : std::string();
            const std::string dir = doc.getValue(row, "direction");
            rd.direction = auditValuePresent(dir) ? normalizeDirectionName(dir) : std::string();
            const std::string cs = doc.getValue(row, "contact_surface");
            rd.contactSurface = auditValuePresent(cs) ? cs : std::string();
            rd.sourceRow = row.lineNumber;
            float idx = -1.0f;
            if (FabricCsvParser::parseNumber(doc.getValue(row, "reading_index"), idx) && idx >= 0.0f) rd.readingIndex = static_cast<int>(idx);
            const std::string valStr = doc.getValue(row, "reading_value");
            if (rd.specimenId.empty()) { reject("specimen_id", "Missing specimen_id"); continue; }
            if (!FabricCsvParser::parseNumber(valStr, rd.readingValue, false)) { reject("reading_value", "Invalid numeric reading value '" + valStr + "'"); continue; }
            rd.readingUnit = doc.getValue(row, "reading_unit");
            rd.secondaryValue = parseOptionalNumber(doc.getValue(row, "secondary_value"));
            rd.secondaryUnit = doc.getValue(row, "secondary_unit");
            auto& ds = result.datasets[matId];
            if (ds.materialId.empty()) ds.materialId = matId;

            const std::string& p = rd.property;
            auto notDerivable = [&](const std::string& why) { rd.status = "NOT_DERIVABLE"; rd.note = why; result.addWarning(row.lineNumber, "property", why); };
            if (p == "AREAL_MASS") {
                float massKg = 0.0f, areaM2 = 0.0f;
                if (!FabricUnitNormalizer::toKilograms(rd.readingValue, rd.readingUnit, massKg)) { reject("reading_unit", "Unrecognized mass unit '" + rd.readingUnit + "'"); continue; }
                if (std::isnan(rd.secondaryValue)) notDerivable("AREAL_MASS without specimen area (secondary_value): areal density not derived");
                else if (!FabricUnitNormalizer::toSquareMeters(rd.secondaryValue, rd.secondaryUnit, areaM2) || !(areaM2 > 0.0f)) { reject("secondary_unit", "Unrecognized or non-positive area '" + rd.secondaryUnit + "'"); continue; }
                else { rd.derivedValue = massKg / areaM2 * 1000.0f; rd.derivedUnit = "g/m2"; rd.status = "DERIVED"; }
            } else if (p == "AREAL_DENSITY" || p == "MASS_PER_UNIT_AREA" || p == "FABRIC_WEIGHT") {
                float kgM2 = 0.0f;
                if (!FabricUnitNormalizer::toKgPerM2(rd.readingValue, rd.readingUnit, kgM2)) { reject("reading_unit", "Unrecognized areal density unit '" + rd.readingUnit + "'"); continue; }
                rd.derivedValue = kgM2 * 1000.0f; rd.derivedUnit = "g/m2"; rd.status = "DERIVED";
            } else if (p == "THICKNESS") {
                float m = 0.0f;
                if (!FabricUnitNormalizer::toMeters(rd.readingValue, rd.readingUnit, m)) { reject("reading_unit", "Unrecognized thickness unit '" + rd.readingUnit + "'"); continue; }
                rd.derivedValue = m * 1000.0f; rd.derivedUnit = "mm"; rd.status = "DERIVED";
                if (!std::isnan(rd.secondaryValue)) { std::ostringstream o; o << "pressure " << rd.secondaryValue << " " << rd.secondaryUnit; rd.condition = o.str(); }
            } else if (p == "FRICTION_STATIC" || p == "FRICTION_KINETIC" || p == "FRICTION_COEFFICIENT_STATIC" || p == "FRICTION_COEFFICIENT_KINETIC") {
                rd.property = (p.find("STATIC") != std::string::npos) ? "FRICTION_STATIC" : "FRICTION_KINETIC";
                const std::string u = rd.readingUnit;
                const bool dimensionless = u.empty() || u == "-" || u == "1" || u == "NA" || u == "na";
                if (!std::isnan(rd.secondaryValue)) {
                    float fN = 0.0f, nN = 0.0f;
                    if (!FabricUnitNormalizer::toNewtons(rd.readingValue, rd.readingUnit, fN) || !FabricUnitNormalizer::toNewtons(rd.secondaryValue, rd.secondaryUnit, nN) || !(nN > 0.0f)) {
                        reject("secondary_unit", "Friction force or normal load unit not recognised, or normal load not positive");
                        continue;
                    }
                    rd.derivedValue = fN / nN; rd.derivedUnit = "1"; rd.status = "DERIVED";
                    std::ostringstream o; o << "normal load " << rd.secondaryValue << " " << rd.secondaryUnit; rd.condition = o.str();
                } else if (dimensionless) {
                    rd.derivedValue = rd.readingValue; rd.derivedUnit = "1"; rd.status = "DERIVED";
                    rd.note = "historical direct coefficient (no normal load recorded)";
                } else {
                    notDerivable("Friction force without normal load (secondary_value): coefficient not derived");
                }
                // Compatibility record (one per reading; never paired across readings).
                SurfaceFrictionRecord fr;
                fr.specimenId = rd.specimenId;
                fr.direction = rd.direction;
                fr.contactSurface = rd.contactSurface;   // empty when not recorded: no default counterface
                if (rd.status == "DERIVED") { if (rd.property == "FRICTION_STATIC") fr.staticCoefficientMuS = rd.derivedValue; else fr.kineticCoefficientMuK = rd.derivedValue; }
                ds.frictionRecords.push_back(fr);
            } else if (p == "COURSE_COUNT" || p == "STITCH_DENSITY_COURSES" || p == "COURSES_PER_CM" || p == "WALE_COUNT" || p == "STITCH_DENSITY_WALES" || p == "WALES_PER_CM") {
                rd.property = (p.find("COURSE") != std::string::npos) ? "COURSES_PER_CM" : "WALES_PER_CM";
                rd.derivedValue = rd.readingValue; rd.derivedUnit = "1/cm"; rd.status = "DERIVED";
            } else {
                rd.status = "UNRECOGNIZED_PROPERTY";
                rd.note = "property not in the physical_raw_data schema; kept, not aggregated";
                result.addWarning(row.lineNumber, "property", "Unrecognized property '" + rd.property + "' kept as a raw reading and not aggregated");
            }
            ds.physicalReadings.push_back(rd);
            ++rep.parsedObservations;
        }
        return true;
    }

    // 3. Ingests monotonic tensile raw data (course, wale, 45° off-axis bias). A series is identified by (material_id,
    //    specimen_id, test_id); its rows must agree on direction, method and geometry. Rejected rows are counted in
    //    result.tensileReport with their reason and reported as errors (2026-11-22).
    static bool importTensileRawData(const std::string& csvContent, CsvImportResult& result) {
        FabricCsvParser::CsvDocument doc;
        std::vector<std::string> parseErrors;
        if (!FabricCsvParser::parse(csvContent, doc, parseErrors)) {
            for (const auto& err : parseErrors) result.errors.push_back("Tensile data parse error: " + err);
            return false;
        }
        IngestionReport& rep = result.tensileReport;
        using Key = std::tuple<std::string, std::string, std::string>;
        std::map<Key, TensileSeriesRecord> series;
        std::vector<Key> order;
        std::map<Key, std::set<int>> seenSample;
        bool warnedMethod = false;

        for (const auto& row : doc.rows) {
            ++rep.inputRows;
            auto reject = [&](const std::string& col, const std::string& why) { rep.reject(why); result.addError(row.lineNumber, col, why); };
            const std::string matId = doc.getValue(row, "material_id");
            if (matId.empty()) { reject("material_id", "Missing material_id"); continue; }
            const std::string specId = doc.getValue(row, "specimen_id");
            if (specId.empty()) { reject("specimen_id", "Missing specimen_id"); continue; }
            const std::string testId = doc.getValue(row, "test_id");
            const std::string dir = normalizeDirectionName(doc.getValue(row, "direction"));
            std::string method = methodOrUnspecified(doc.getValue(row, "test_method"));
            if (method == kUnspecifiedMethod && !warnedMethod) {
                result.addWarning(row.lineNumber, "test_method", "Test method not stated; recorded as UNSPECIFIED (no standard is assumed)");
                warnedMethod = true;
            }
            const std::string dispStr = doc.getValue(row, "displacement_mm"), forceRawStr = doc.getValue(row, "force_raw");
            const std::string forceUnitStr = doc.getValue(row, "force_raw_unit");
            float dispMm = 0.0f, forceRaw = 0.0f, widthMm = 0.0f, gaugeMm = 0.0f, t = 0.0f, sIdx = -1.0f;
            if (!FabricCsvParser::parseNumber(dispStr, dispMm, false)) { reject("displacement_mm", "Invalid displacement value '" + dispStr + "'"); continue; }
            if (!FabricCsvParser::parseNumber(forceRawStr, forceRaw, false)) { reject("force_raw", "Invalid raw force value '" + forceRawStr + "'"); continue; }
            if (!parsePositive(doc.getValue(row, "specimen_width_mm"), widthMm)) { reject("specimen_width_mm", "Specimen width missing or not positive (needed for line tension; no default is assumed)"); continue; }
            if (!parsePositive(doc.getValue(row, "gauge_length_mm"), gaugeMm)) { reject("gauge_length_mm", "Gauge length missing or not positive (needed for strain; no default is assumed)"); continue; }
            const float speed = parseOptionalNumber(doc.getValue(row, "crosshead_speed_mm_min"));
            const std::string edition = auditValuePresent(doc.getValue(row, "test_method_edition")) ? doc.getValue(row, "test_method_edition") : std::string();
            const std::string preload = auditValuePresent(doc.getValue(row, "preload_raw")) ? doc.getValue(row, "preload_raw") + " " + doc.getValue(row, "preload_raw_unit") : std::string();
            float uF = 0.0f, uD = 0.0f, uL = 0.0f, uW = 0.0f;
            if (!parseOptionalUncertainty(doc.getValue(row, "force_uncertainty"), uF) || !parseOptionalUncertainty(doc.getValue(row, "displacement_uncertainty_mm"), uD) ||
                !parseOptionalUncertainty(doc.getValue(row, "gauge_length_uncertainty_mm"), uL) || !parseOptionalUncertainty(doc.getValue(row, "specimen_width_uncertainty_mm"), uW)) {
                reject("force_uncertainty", "Uncertainty value negative or unreadable");
                continue;
            }
            const std::string basis = auditValuePresent(doc.getValue(row, "uncertainty_basis")) ? doc.getValue(row, "uncertainty_basis") : std::string();
            FabricCsvParser::parseNumber(doc.getValue(row, "time_from_test_start_s"), t);
            FabricCsvParser::parseNumber(doc.getValue(row, "sample_index"), sIdx);
            float forceN = 0.0f;
            if (!FabricUnitNormalizer::toNewtons(forceRaw, forceUnitStr, forceN)) { reject("force_raw_unit", "Unrecognized force unit '" + forceUnitStr + "'"); continue; }

            const Key key{matId, specId, testId};
            auto it = series.find(key);
            if (it == series.end()) {
                TensileSeriesRecord rec;
                rec.materialId = matId; rec.specimenId = specId; rec.testId = testId; rec.direction = dir; rec.testMethod = method;
                rec.gaugeLength_mm = gaugeMm; rec.specimenWidth_mm = widthMm; rec.crossheadSpeed_mm_min = speed;
                rec.methodEdition = edition; rec.preload = preload; rec.u_gaugeLength_mm = uL; rec.u_specimenWidth_mm = uW; rec.uncertaintyBasis = basis;
                rec.instrumentId = doc.getValue(row, "instrument_id"); rec.loadCellId = doc.getValue(row, "load_cell_id");
                it = series.emplace(key, rec).first;
                order.push_back(key);
            } else {
                const TensileSeriesRecord& r = it->second;
                if (r.direction != dir || r.testMethod != method || r.gaugeLength_mm != gaugeMm || r.specimenWidth_mm != widthMm || !sameOptional(r.crossheadSpeed_mm_min, speed) ||
                    r.methodEdition != edition || r.preload != preload || !sameOptional(r.u_gaugeLength_mm, uL) || !sameOptional(r.u_specimenWidth_mm, uW) || r.uncertaintyBasis != basis) {
                    reject("test_id", "Row disagrees with earlier rows of the same series (direction, method, edition, gauge, width, speed, preload or uncertainty); give it its own test_id");
                    continue;
                }
            }
            const int sampleIndex = sIdx >= 0.0f ? static_cast<int>(sIdx) : -1;
            if (sampleIndex >= 0 && !seenSample[key].insert(sampleIndex).second) { reject("sample_index", "Duplicate sample_index within the series"); continue; }

            TensileRawObservation ob;
            ob.sourceRow = row.lineNumber; ob.sampleIndex = sampleIndex; ob.time_s = t; ob.displacement_mm = dispMm;
            ob.force_raw = forceRaw; ob.force_raw_unit = forceUnitStr; ob.force_N = forceN;
            ob.strain = dispMm / gaugeMm;
            ob.lineTension_N_m = forceN / (widthMm * 0.001f);
            if (!std::isnan(uF)) { float uFN = 0.0f; FabricUnitNormalizer::toNewtons(uF, forceUnitStr, uFN); ob.u_force_N = uFN; }
            ob.u_displacement_mm = uD;
            it->second.observations.push_back(ob);
            ++rep.parsedObservations;
            ++rep.loadingPoints;
        }

        // Transfer into the dataset of the series' own material. The primary-schema record keeps one entry per series
        // (compatibility); tensileSeries keeps identity and the raw values.
        for (const Key& key : order) {
            const TensileSeriesRecord& rec = series.at(key);
            auto& ds = result.datasets[rec.materialId];
            DirectionalTensileData td;
            td.direction = rec.direction;
            td.testMethod = rec.testMethod;
            td.gaugeLength.value = rec.gaugeLength_mm; td.gaugeLength.unit = "mm";
            td.specimenWidth.value = rec.specimenWidth_mm; td.specimenWidth.unit = "mm";
            td.crossheadSpeed.value = rec.crossheadSpeed_mm_min; td.crossheadSpeed.unit = "mm/min";
            for (const auto& ob : rec.observations) td.rawCurve.push_back({ob.strain, ob.force_N, ob.lineTension_N_m});
            ds.specimenRecord.tensile.push_back(td);
            ds.tensileSeries.push_back(rec);
            ++rep.series;
        }
        return true;
    }

    // 4. Ingests cyclic tensile raw data (5-cycle loading/unloading, rates, recovery). A series is identified by
    //    (material_id, specimen_id, test_id): repeated tests of one specimen, replicate specimens and materials that reuse
    //    specimen names stay separate. Within a series every observation is kept in CSV order with its cycle, phase and
    //    sample index; rows that cannot be read are rejected with a reason (result.cyclicReport) and reported as errors,
    //    never dropped silently (2026-11-22).
    static bool importCyclicTensileRawData(const std::string& csvContent, CsvImportResult& result) {
        FabricCsvParser::CsvDocument doc;
        std::vector<std::string> parseErrors;
        if (!FabricCsvParser::parse(csvContent, doc, parseErrors)) {
            for (const auto& err : parseErrors) result.errors.push_back("Cyclic data parse error: " + err);
            return false;
        }
        IngestionReport& rep = result.cyclicReport;
        using Key = std::tuple<std::string, std::string, std::string>;
        std::map<Key, CyclicTensileSeries> seriesMap;
        std::vector<Key> order;
        std::map<Key, std::set<std::tuple<int, std::string, int>>> seen;
        bool warnedMethod = false;

        for (const auto& row : doc.rows) {
            ++rep.inputRows;
            auto reject = [&](const std::string& col, const std::string& why) { rep.reject(why); result.addError(row.lineNumber, col, why); };
            const std::string matId = doc.getValue(row, "material_id");
            if (matId.empty()) { reject("material_id", "Missing material_id"); continue; }
            const std::string specId = doc.getValue(row, "specimen_id");
            if (specId.empty()) { reject("specimen_id", "Missing specimen_id"); continue; }
            const std::string testId = doc.getValue(row, "test_id");
            const std::string dir = normalizeDirectionName(doc.getValue(row, "direction"));
            std::string phase = doc.getValue(row, "phase", "LOADING");
            std::transform(phase.begin(), phase.end(), phase.begin(), ::toupper);
            const std::string cycleStr = doc.getValue(row, "cycle_number", "1");
            std::string method = methodOrUnspecified(doc.getValue(row, "test_method"));
            if (method == kUnspecifiedMethod && !warnedMethod) {
                result.addWarning(row.lineNumber, "test_method", "Test method not stated; recorded as UNSPECIFIED (no standard is assumed)");
                warnedMethod = true;
            }
            // No defaults for missing conditions (2026-11-22, later: previously 30% / 500 mm/min / 50 mm / 100 mm were assumed).
            const float targetExt = parseOptionalNumber(doc.getValue(row, "target_extension_pct"));
            const float speed = parseOptionalNumber(doc.getValue(row, "crosshead_speed_mm_min"));
            float widthMm = 0.0f, gaugeMm = 0.0f;
            if (!parsePositive(doc.getValue(row, "specimen_width_mm"), widthMm)) { reject("specimen_width_mm", "Specimen width missing or not positive (needed for line tension; no default is assumed)"); continue; }
            if (!parsePositive(doc.getValue(row, "gauge_length_mm"), gaugeMm)) { reject("gauge_length_mm", "Gauge length missing or not positive (needed for strain; no default is assumed)"); continue; }
            const std::string edition = auditValuePresent(doc.getValue(row, "test_method_edition")) ? doc.getValue(row, "test_method_edition") : std::string();
            float uF = 0.0f, uD = 0.0f, uL = 0.0f, uW = 0.0f;
            if (!parseOptionalUncertainty(doc.getValue(row, "force_uncertainty"), uF) || !parseOptionalUncertainty(doc.getValue(row, "displacement_uncertainty_mm"), uD) ||
                !parseOptionalUncertainty(doc.getValue(row, "gauge_length_uncertainty_mm"), uL) || !parseOptionalUncertainty(doc.getValue(row, "specimen_width_uncertainty_mm"), uW)) {
                reject("force_uncertainty", "Uncertainty value negative or unreadable");
                continue;
            }
            const std::string basis = auditValuePresent(doc.getValue(row, "uncertainty_basis")) ? doc.getValue(row, "uncertainty_basis") : std::string();
            int cNum = 1;
            if (!parseCycleNumber(cycleStr, cNum)) { reject("cycle_number", "Invalid cycle number '" + cycleStr + "' (positive integer expected)"); continue; }

            const Key key{matId, specId, testId};
            auto it = seriesMap.find(key);
            if (it == seriesMap.end()) {
                CyclicTensileSeries ser;
                ser.materialId = matId; ser.specimenId = specId; ser.testId = testId; ser.direction = dir; ser.testMethod = method;
                ser.targetExtension_pct = targetExt; ser.crossheadSpeed_mm_min = speed; ser.specimenWidth_mm = widthMm; ser.gaugeLength_mm = gaugeMm;
                ser.methodEdition = edition; ser.u_gaugeLength_mm = uL; ser.u_specimenWidth_mm = uW; ser.uncertaintyBasis = basis;
                ser.instrumentId = doc.getValue(row, "instrument_id"); ser.loadCellId = doc.getValue(row, "load_cell_id");
                it = seriesMap.emplace(key, ser).first;
                order.push_back(key);
            } else {
                const CyclicTensileSeries& r = it->second;
                if (r.direction != dir || r.testMethod != method || !sameOptional(r.targetExtension_pct, targetExt) || !sameOptional(r.crossheadSpeed_mm_min, speed) ||
                    r.specimenWidth_mm != widthMm || r.gaugeLength_mm != gaugeMm || r.methodEdition != edition || !sameOptional(r.u_gaugeLength_mm, uL) ||
                    !sameOptional(r.u_specimenWidth_mm, uW) || r.uncertaintyBasis != basis) {
                    reject("test_id", "Row disagrees with earlier rows of the same series (direction, method, target, speed, width or gauge); give it its own test_id");
                    continue;
                }
            }
            CyclicTensileSeries& ser = it->second;

            // Timed recovery observation rows
            float recElapsed = 0.0f, resExt = 0.0f;
            if (FabricCsvParser::parseNumber(doc.getValue(row, "recovery_elapsed_s"), recElapsed) && recElapsed > 0.0f) {
                FabricCsvParser::parseNumber(doc.getValue(row, "residual_extension_pct"), resExt);
                CyclicRecoveryReading rec;
                rec.recoveryElapsed_s = recElapsed;
                rec.residualExtension_pct = resExt;
                FabricCsvParser::parseNumber(doc.getValue(row, "residual_gauge_length_mm"), rec.residualGaugeLength_mm);
                ser.recoveryReadings.push_back(rec);
                ++rep.recoveryReadings;
                continue;
            }
            if (phase != "LOADING" && phase != "UNLOADING") { reject("phase", "Phase '" + phase + "' is neither LOADING nor UNLOADING (and the row is not a recovery reading)"); continue; }

            const std::string dispStr = doc.getValue(row, "displacement_mm"), forceRawStr = doc.getValue(row, "force_raw");
            const std::string forceUnitStr = doc.getValue(row, "force_raw_unit");
            float dispMm = 0.0f, forceRaw = 0.0f, sIdx = -1.0f;
            if (!FabricCsvParser::parseNumber(dispStr, dispMm, false)) { reject("displacement_mm", "Invalid displacement value '" + dispStr + "'"); continue; }
            if (!FabricCsvParser::parseNumber(forceRawStr, forceRaw, false)) { reject("force_raw", "Invalid raw force value '" + forceRawStr + "'"); continue; }
            float forceN = 0.0f;
            if (!FabricUnitNormalizer::toNewtons(forceRaw, forceUnitStr, forceN)) { reject("force_raw_unit", "Unrecognized force unit '" + forceUnitStr + "'"); continue; }
            FabricCsvParser::parseNumber(doc.getValue(row, "sample_index"), sIdx);
            const int sampleIndex = sIdx >= 0.0f ? static_cast<int>(sIdx) : -1;
            if (sampleIndex >= 0 && !seen[key].insert({cNum, phase, sampleIndex}).second) {
                reject("sample_index", "Duplicate (cycle, phase, sample_index) within the series");
                continue;
            }

            CyclicDataPoint pt;
            pt.cycleNumber = cNum;
            pt.sampleIndex = sampleIndex;
            pt.sourceRow = row.lineNumber;
            pt.phase = phase;
            FabricCsvParser::parseNumber(doc.getValue(row, "time_from_test_start_s"), pt.timeFromStart_s);
            FabricCsvParser::parseNumber(doc.getValue(row, "time_in_cycle_s"), pt.timeInCycle_s);
            pt.displacement_mm = dispMm;
            pt.strain = dispMm / gaugeMm;
            pt.force_raw = forceRaw;
            pt.force_raw_unit = forceUnitStr;
            pt.force_N = forceN;
            pt.lineTension_N_m = forceN / (widthMm * 0.001f);
            if (!std::isnan(uF)) { float uFN = 0.0f; FabricUnitNormalizer::toNewtons(uF, forceUnitStr, uFN); pt.u_force_N = uFN; }
            pt.u_displacement_mm = uD;
            ser.points.push_back(pt);
            ++rep.parsedObservations;
            if (phase == "LOADING") ++rep.loadingPoints; else ++rep.unloadingPoints;
        }

        // Store into the dataset of the series' own material, in first-appearance order.
        for (const Key& key : order) {
            const CyclicTensileSeries& ser = seriesMap.at(key);
            auto& ds = result.datasets[ser.materialId];
            ds.cyclicSeries.push_back(ser);
            ++rep.series;
            // Rate comparison maps (30% cyclic): every series at a speed is kept.
            if (!std::isnan(ser.targetExtension_pct) && std::abs(ser.targetExtension_pct - 30.0f) < 2.0f && !std::isnan(ser.crossheadSpeed_mm_min)) {
                if (ser.direction == "COURSE") ds.rateSeriesCourse[ser.crossheadSpeed_mm_min].push_back(ser);
                else if (ser.direction == "WALE") ds.rateSeriesWale[ser.crossheadSpeed_mm_min].push_back(ser);
            }
        }
        return true;
    }

    // 5. Ingests elastic binding raw data (Material B1 baseline & B2 alternative). Every row gets a RowDiagnostic in
    //    result.bindingRows (ACCEPTED, ACCEPTED_RECOVERY or REJECTED with a reason) and is counted in result.bindingReport;
    //    rejected rows are also errors. Records are keyed by (material_id, specimen_id, test_id) and stored only in their
    //    own material (2026-11-22). Checks: material_id present and, when metadata has been imported, declared there;
    //    specimen_id and binding_construction present; numeric displacement / force; recognised force unit; positive
    //    relaxed length and width when stated; cycle number; no duplicate (cycle, phase, sample_index) within a record.
    //    binding_construction is free text in the lab guide (e.g. "1x1 rib", "knitted elastic"), so it is not checked
    //    against a closed list; B1 / B2 are identified as before.
    static bool importElasticBindingRawData(const std::string& csvContent, CsvImportResult& result, const std::string& sourceFile = "elastic_binding_raw_data") {
        FabricCsvParser::CsvDocument doc;
        std::vector<std::string> parseErrors;
        if (!FabricCsvParser::parse(csvContent, doc, parseErrors)) {
            for (const auto& err : parseErrors) result.errors.push_back("Elastic binding parse error: " + err);
            return false;
        }
        IngestionReport& rep = result.bindingReport;
        std::set<std::string> declared;
        for (const auto& [id, d] : result.datasets) if (!d.specimenAudits.empty()) declared.insert(id);
        using Key = std::tuple<std::string, std::string, std::string>;
        std::map<Key, ElasticBindingRecord> bndMap;
        std::vector<Key> order;
        std::map<Key, std::set<std::tuple<int, std::string, int>>> seen;

        for (const auto& row : doc.rows) {
            ++rep.inputRows;
            RowDiagnostic dg;
            dg.sourceFile = sourceFile;
            dg.row = row.lineNumber;
            dg.materialId = doc.getValue(row, "material_id");
            dg.specimenId = doc.getValue(row, "specimen_id");
            dg.recordType = doc.getValue(row, "binding_construction");
            auto reject = [&](const std::string& col, const std::string& why) {
                dg.status = "REJECTED"; dg.reason = why; result.bindingRows.push_back(dg);
                rep.reject(why); result.addError(row.lineNumber, col, why);
            };
            if (dg.materialId.empty()) { reject("material_id", "Missing material_id"); continue; }
            if (!declared.empty() && !declared.count(dg.materialId)) { reject("material_id", "Unknown material_id (not in the specimen metadata)"); continue; }
            if (dg.specimenId.empty()) { reject("specimen_id", "Missing specimen_id"); continue; }
            if (!auditValuePresent(dg.recordType)) { reject("binding_construction", "Missing binding_construction"); continue; }
            float relLen = 0.0f, widthMm = 0.0f;
            const std::string relStr = doc.getValue(row, "relaxed_length_mm"), widthStr = doc.getValue(row, "specimen_width_mm");
            if (auditValuePresent(relStr) && !parsePositive(relStr, relLen)) { reject("relaxed_length_mm", "Relaxed length not positive or unreadable"); continue; }
            if (auditValuePresent(widthStr) && !parsePositive(widthStr, widthMm)) { reject("specimen_width_mm", "Specimen width not positive or unreadable"); continue; }
            const Key key{dg.materialId, dg.specimenId, doc.getValue(row, "test_id")};
            auto it = bndMap.find(key);
            if (it == bndMap.end()) {
                ElasticBindingRecord rec;
                rec.materialId = dg.materialId; rec.specimenId = dg.specimenId; rec.testId = std::get<2>(key);
                rec.bindingConstruction = dg.recordType;
                rec.specimenForm = doc.getValue(row, "specimen_form");
                rec.seamOrEdgeObservation = doc.getValue(row, "seam_or_edge_observation");
                rec.relaxedLength_mm = relLen;     // 0 when not stated (no default)
                rec.specimenWidth_mm = widthMm;
                it = bndMap.emplace(key, rec).first;
                order.push_back(key);
            } else if (it->second.bindingConstruction != dg.recordType) {
                reject("binding_construction", "binding_construction differs from earlier rows of the same record");
                continue;
            }
            ElasticBindingRecord& bnd = it->second;

            float recElapsed = 0.0f;
            if (FabricCsvParser::parseNumber(doc.getValue(row, "recovery_elapsed_s"), recElapsed) && recElapsed > 0.0f) {
                CyclicRecoveryReading rec;
                rec.recoveryElapsed_s = recElapsed;
                FabricCsvParser::parseNumber(doc.getValue(row, "residual_extension_pct"), rec.residualExtension_pct);
                FabricCsvParser::parseNumber(doc.getValue(row, "residual_length_mm"), rec.residualGaugeLength_mm);
                bnd.recoveryReadings.push_back(rec);
                ++rep.recoveryReadings;
                dg.status = "ACCEPTED_RECOVERY";
                std::ostringstream o; o << "recovery " << recElapsed << " s";
                dg.summary = o.str();
                result.bindingRows.push_back(dg);
                continue;
            }
            const std::string dispStr = doc.getValue(row, "displacement_mm"), forceRawStr = doc.getValue(row, "force_raw"), forceUnitStr = doc.getValue(row, "force_raw_unit");
            float dispMm = 0.0f, forceRaw = 0.0f, forceN = 0.0f;
            if (!FabricCsvParser::parseNumber(dispStr, dispMm, false)) { reject("displacement_mm", "Unreadable displacement"); continue; }
            if (!FabricCsvParser::parseNumber(forceRawStr, forceRaw, false)) { reject("force_raw", "Unreadable force"); continue; }
            if (!FabricUnitNormalizer::toNewtons(forceRaw, forceUnitStr, forceN)) { reject("force_raw_unit", "Unrecognized force unit '" + forceUnitStr + "'"); continue; }
            const std::string cycleStr = doc.getValue(row, "cycle_number");
            int cNum = 1;
            if (!parseCycleNumber(cycleStr, cNum)) { reject("cycle_number", "Invalid cycle number '" + cycleStr + "' (positive integer expected)"); continue; }
            CyclicDataPoint pt;
            pt.cycleNumber = cNum;
            pt.phase = doc.getValue(row, "phase", "LOADING");
            pt.sourceRow = row.lineNumber;
            float sIdx = -1.0f;
            if (FabricCsvParser::parseNumber(doc.getValue(row, "sample_index"), sIdx) && sIdx >= 0.0f) pt.sampleIndex = static_cast<int>(sIdx);
            if (pt.sampleIndex >= 0 && !seen[key].insert({cNum, pt.phase, pt.sampleIndex}).second) { reject("sample_index", "Duplicate (cycle, phase, sample_index) within the record"); continue; }
            pt.displacement_mm = dispMm;
            pt.force_raw = forceRaw;
            pt.force_raw_unit = forceUnitStr;
            pt.force_N = forceN;
            bnd.rawCurve.push_back(pt);
            ++rep.parsedObservations;
            if (pt.phase == "UNLOADING") ++rep.unloadingPoints; else ++rep.loadingPoints;
            dg.status = "ACCEPTED";
            std::ostringstream o; o << "cycle " << cNum << " " << pt.phase << ", " << dispMm << " mm, " << forceN << " N";
            dg.summary = o.str();
            result.bindingRows.push_back(dg);
        }

        for (const Key& key : order) {
            const ElasticBindingRecord& bnd = bndMap.at(key);
            auto& ds = result.datasets[bnd.materialId];
            ds.bindingRecords.push_back(bnd);
            ++rep.series;
            if (bnd.bindingConstruction == "SELF_FABRIC_JERSEY" || bnd.specimenForm == "FINISHED_BAND") {
                ds.baselineB1Loop = bnd;
                ds.hasBaselineB1 = true;
            } else if (bnd.bindingConstruction == "WOVEN_ELASTIC_WEBBING") {
                ds.alternativeB2Webbing = bnd;
                ds.hasAlternativeB2 = true;
            }
        }
        return true;
    }

    // 6. Ingests derived measurements (moduli, hysteresis, recovery percentages)
    static bool importDerivedMeasurements(const std::string& csvContent, CsvImportResult& result) {
        FabricCsvParser::CsvDocument doc;
        std::vector<std::string> parseErrors;
        if (!FabricCsvParser::parse(csvContent, doc, parseErrors)) {
            for (const auto& err : parseErrors) result.errors.push_back("Derived measurements parse error: " + err);
            return false;
        }

        for (const auto& row : doc.rows) {
            std::string matId = doc.getValue(row, "material_id");
            if (matId.empty()) continue;
            auto& ds = result.datasets[matId];

            DerivedMeasurementRecord der;
            der.derivedId = doc.getValue(row, "derived_id");
            der.quantity = doc.getValue(row, "quantity");
            der.direction = normalizeDirectionName(doc.getValue(row, "direction"));
            FabricCsvParser::parseNumber(doc.getValue(row, "target_extension_pct"), der.targetExtension_pct);

            int cNum = 1;
            const std::string cycleStr = doc.getValue(row, "cycle_number");
            if (!parseCycleNumber(cycleStr, cNum)) {
                result.addError(row.lineNumber, "cycle_number", "Invalid cycle number '" + cycleStr + "' (positive integer, NA or empty expected)");
                continue;
            }
            der.cycleNumber = cNum;

            FabricCsvParser::parseNumber(doc.getValue(row, "recovery_elapsed_s"), der.recoveryElapsed_s);
            der.statistic = doc.getValue(row, "statistic", "MEAN");

            std::string valStr = doc.getValue(row, "value");
            std::string unitStr = doc.getValue(row, "unit");
            float val = 0.0f;
            if (FabricCsvParser::parseNumber(valStr, val)) {
                der.value = val;
                der.unit = unitStr;

                // Normalize value to SI based on quantity/unit
                if (der.quantity.find("MODULUS") != std::string::npos ||
                    der.quantity.find("STIFFNESS") != std::string::npos ||
                    der.quantity.find("TENSION") != std::string::npos) {
                    float nVal = 0.0f;
                    if (FabricUnitNormalizer::toNPerM(val, unitStr, nVal)) der.normalizedValue = nVal;
                    else der.normalizedValue = val;
                } else if (der.quantity.find("FORCE") != std::string::npos ||
                           der.quantity.find("LOAD") != std::string::npos) {
                    float nVal = 0.0f;
                    if (FabricUnitNormalizer::toNewtons(val, unitStr, nVal)) der.normalizedValue = nVal;
                    else der.normalizedValue = val;
                } else {
                    der.normalizedValue = val;
                }
            }

            der.calculationMethod = doc.getValue(row, "calculation_method");
            der.dataOrigin = doc.getValue(row, "data_origin");
            der.reviewStatus = doc.getValue(row, "review_status");

            ds.derivedMeasurements.push_back(der);
        }
        return true;
    }

    // Normalizes direction string to standardized tokens
    static std::string normalizeDirectionName(const std::string& dir) {
        std::string d = dir;
        std::transform(d.begin(), d.end(), d.begin(), ::toupper);
        if (d == "C" || d == "COURSE" || d == "TRANSVERSE" || d == "WEFT") return "COURSE";
        if (d == "W" || d == "WALE" || d == "LONGITUDINAL" || d == "WARP") return "WALE";
        if (d == "B45" || d == "BIAS45" || d == "BIAS_45" || d == "45") return "BIAS45";
        return d;
    }

private:
    // Cycle number: a positive integer; empty / NA / NR keep the default (1). Returns false for anything else.
    // (2026-11-21: replaces numToFloat(), which handed parseNumber() a static dummy, so every cycle number was lost and
    // all cycles were read as cycle 1.)
    static bool parseCycleNumber(const std::string& str, int& out) {
        std::string t = str;
        t.erase(0, t.find_first_not_of(" \t"));
        t.erase(t.find_last_not_of(" \t") + 1);
        if (t.empty() || t == "NA" || t == "NR" || t == "na" || t == "nr") return true;
        float v = 0.0f;
        if (!FabricCsvParser::parseNumber(t, v, false) || !(v >= 1.0f) || v != std::floor(v) || v > 1e6f) return false;
        out = static_cast<int>(v);
        return true;
    }

public:
    // Test method of a raw-data row. A missing, empty, NA or NR value is recorded as UNSPECIFIED: no standard is assumed
    // (2026-11-22: previously the withdrawn EN 14704-1 was filled in silently). Stated values are kept verbatim, including
    // historical ones such as EN_14704_1.
    static constexpr const char* kUnspecifiedMethod = "UNSPECIFIED";

    // Optional standard uncertainty column: NaN when absent / NA / NR; false for a negative or unreadable value.
    static bool parseOptionalUncertainty(const std::string& str, float& out) {
        out = std::numeric_limits<float>::quiet_NaN();
        if (!auditValuePresent(str)) return true;
        float v = 0.0f;
        if (!FabricCsvParser::parseNumber(str, v, false) || !(v >= 0.0f)) return false;
        out = v;
        return true;
    }
    // Required positive geometry (gauge length, width). No default is substituted (2026-11-22, later).
    static bool parsePositive(const std::string& str, float& out) {
        float v = 0.0f;
        if (!auditValuePresent(str) || !FabricCsvParser::parseNumber(str, v, false) || !(v > 0.0f)) return false;
        out = v;
        return true;
    }
    static float parseOptionalNumber(const std::string& str) {
        float v = 0.0f;
        return auditValuePresent(str) && FabricCsvParser::parseNumber(str, v, false) ? v : std::numeric_limits<float>::quiet_NaN();
    }
    static bool sameOptional(float a, float b) { return (std::isnan(a) && std::isnan(b)) || a == b; }
    static std::string methodOrUnspecified(const std::string& v) { return auditValuePresent(v) ? v : std::string(kUnspecifiedMethod); }

    // Checks each specimen's raw_source_file against raw_source_file_sha256 by hashing the file's exact bytes (streamed,
    // no line-ending or encoding translation). Relative paths resolve against rootDir. A mismatch is an import error.
    // Sets SpecimenAuditRecord::rawDigestStatus; only VERIFIED_MATCH satisfies the PHYSICAL_DATA_VERIFIED gate.
    static void verifyRawFileDigests(CsvImportResult& result, const std::string& rootDir) {
        namespace fs = std::filesystem;
        for (auto& [matId, ds] : result.datasets) {
            for (auto& a : ds.specimenAudits) {
                a.computedRawSha256.clear();
                a.rawFileBytes = 0;
                if (!auditValuePresent(a.rawSourceFile)) { a.rawDigestStatus = "NO_RAW_FILE"; continue; }
                fs::path p(a.rawSourceFile);
                if (p.is_relative()) p = fs::path(rootDir) / p;
                std::string computed;
                uint64_t bytes = 0;
                const bool readable = fs::is_regular_file(p) && Sha256::fileHex(p.string(), computed, &bytes);
                if (readable) { a.computedRawSha256 = computed; a.rawFileBytes = bytes; }
                if (!auditValuePresent(a.rawSourceSha256)) { a.rawDigestStatus = readable ? "NO_EXPECTED_DIGEST" : "FILE_NOT_FOUND"; continue; }
                if (!Sha256::isHexDigest(a.rawSourceSha256)) { a.rawDigestStatus = "MALFORMED_EXPECTED_DIGEST"; continue; }
                if (!readable) { a.rawDigestStatus = "FILE_NOT_FOUND"; continue; }
                if (Sha256::digestsEqual(a.rawSourceSha256, computed)) {
                    a.rawDigestStatus = "VERIFIED_MATCH";
                } else {
                    a.rawDigestStatus = "MISMATCH";
                    result.errors.push_back("Specimen " + a.specimenId + ": raw file '" + a.rawSourceFile + "' SHA-256 mismatch (expected " +
                                            a.rawSourceSha256 + ", computed " + computed + ")");
                    result.success = false;
                }
            }
        }
    }

    // A mandatory audit value is present when it is non-empty and not one of the template placeholders NA / NR.
    static bool auditValuePresent(const std::string& v) {
        std::string u = v;
        std::transform(u.begin(), u.end(), u.begin(), ::toupper);
        return !u.empty() && u != "NA" && u != "NR" && u != "N/A";
    }

    static bool isSha256Hex(const std::string& v) {
        if (v.size() != 64) return false;
        for (char c : v) if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
        return true;
    }

private:

    static std::string readFile(const std::string& path) {
        std::ifstream f(path, std::ios::in | std::ios::binary);
        if (!f.is_open()) return "";
        std::ostringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }

public:
    // Finalizes dataset, builds constitutive curves, and enforces provenance status
    static void finalizeDatasets(CsvImportResult& result) {
        for (auto& [matId, ds] : result.datasets) {
            auto& r = ds.specimenRecord;

            // 1. Evaluate provenance and data origin over EVERY specimen of the material (2026-11-21). Previously only the
            // last metadata row was checked, NA/NR placeholders counted as present, and the reviewer, review and
            // verification dates and the raw-file checksum (mandatory audit fields, CLOSE_FIT_LAB_DATA_GUIDE.md
            // section 10) were not required.
            ds.verificationBlockers.clear();
            auto isSynthetic = [](const std::string& o) {
                return o == "TEST_ONLY" || o == "SYNTHETIC_SIMULATED" || o == "ILLUSTRATIVE_SYNTHETIC_FIXTURE";
            };
            std::vector<SpecimenAuditRecord> audits = ds.specimenAudits;
            if (audits.empty()) {   // no metadata row: judge by the record's (default: synthetic fixture) provenance
                SpecimenAuditRecord a;
                a.specimenId = r.specimenId;
                a.dataOrigin = r.provenance.dataOrigin;
                a.laboratory = r.provenance.laboratoryOrSource;
                a.calibrationCertificateRef = r.provenance.calibrationCertificateRef;
                a.auditStatus = r.provenance.auditStatus;
                a.provenanceVerified = r.provenance.provenanceVerified;
                audits.push_back(a);
            }
            bool anySynthetic = false, allReal = true;
            for (const auto& a : audits) {
                anySynthetic = anySynthetic || isSynthetic(a.dataOrigin);
                allReal = allReal && a.dataOrigin == "REAL_PHYSICAL_MEASUREMENT";
            }
            if (anySynthetic) {
                ds.calibrationState = MaterialCalibrationState::TEST_ONLY;
                r.provenance.provenanceVerified = false;
                r.provenance.auditStatus = "TEST_ONLY";
                ds.verificationBlockers.push_back("Synthetic or test-only data origin");
            } else if (allReal) {
                for (const auto& a : audits) {
                    const std::string id = a.specimenId.empty() ? std::string("<no specimen id>") : a.specimenId;
                    auto block = [&](const std::string& why) { ds.verificationBlockers.push_back(id + ": " + why); };
                    if (!auditValuePresent(a.specimenId)) block("Missing specimen ID");
                    if (!auditValuePresent(a.laboratory)) block("Missing laboratory identity");
                    if (!auditValuePresent(a.calibrationCertificateRef)) block("Missing calibration certificate reference");
                    if (!a.provenanceVerified) block("Provenance verification flag false");
                    if (a.auditStatus != "VERIFIED") block("Audit status is not VERIFIED");
                    if (!ds.specimenAudits.empty()) {   // fields that exist only in the metadata CSV
                        if (!auditValuePresent(a.reviewer)) block("Missing reviewer");
                        if (!auditValuePresent(a.reviewDate)) block("Missing review date");
                        if (!auditValuePresent(a.verificationDate)) block("Missing verification date");
                        if (!auditValuePresent(a.rawSourceFile)) block("Missing raw source file");
                        if (!isSha256Hex(a.rawSourceSha256)) block("Missing or malformed raw source file SHA-256");
                        else if (a.rawDigestStatus != "VERIFIED_MATCH")
                            block("Raw source file SHA-256 not verified against the file bytes (" + a.rawDigestStatus + ")");
                    }
                }
                if (ds.verificationBlockers.empty()) {
                    ds.calibrationState = MaterialCalibrationState::PHYSICAL_DATA_VERIFIED;
                } else {
                    ds.calibrationState = MaterialCalibrationState::MEASURED_UNVERIFIED;
                    if (r.provenance.auditReason.empty()) r.provenance.auditReason = ds.verificationBlockers.front();
                }
            } else {
                ds.calibrationState = MaterialCalibrationState::MEASURED_UNVERIFIED;
                ds.verificationBlockers.push_back("Data origin is not REAL_PHYSICAL_MEASUREMENT for every specimen");
            }

            // 2. Build Nonlinear Directional Constitutive Curves
            buildDirectionalCurves(ds);
        }
        // Global result state = the most conservative dataset state (TEST_ONLY < MEASURED_UNVERIFIED < PHYSICAL_DATA_VERIFIED);
        // no dataset -> TEST_ONLY. (2026-11-21: previously initialised to TEST_ONLY and only ever lowered, so it could not
        // report anything else.)
        if (result.datasets.empty()) {
            result.calibrationState = MaterialCalibrationState::TEST_ONLY;
        } else {
            int state = static_cast<int>(MaterialCalibrationState::PHYSICAL_DATA_VERIFIED);
            for (const auto& [id, d] : result.datasets) state = std::min(state, static_cast<int>(d.calibrationState));
            result.calibrationState = static_cast<MaterialCalibrationState>(state);
        }
    }

    // A branch sample: strain, line tension, and the standard uncertainties of both (NaN: not available).
    struct BranchPoint { float x, y, uy, ux; };

    // One specimen's branch as a strictly increasing strain -> line tension function: positive strains only, sorted, and
    // samples that share a strain averaged within the specimen (their uncertainties averaged too, i.e. treated as fully
    // correlated). Raw records are not modified.
    static std::vector<BranchPoint> specimenBranch(std::vector<BranchPoint> pts) {
        pts.erase(std::remove_if(pts.begin(), pts.end(), [](const BranchPoint& p) { return !(p.x > 0.0f) || std::isnan(p.y); }), pts.end());
        std::stable_sort(pts.begin(), pts.end(), [](const BranchPoint& a, const BranchPoint& b) { return a.x < b.x; });
        std::vector<BranchPoint> out;
        for (size_t i = 0; i < pts.size();) {
            size_t j = i;
            double sy = 0.0, suy = 0.0, sux = 0.0;
            while (j < pts.size() && pts[j].x == pts[i].x) { sy += pts[j].y; suy += pts[j].uy; sux += pts[j].ux; ++j; }
            const double n = double(j - i);
            out.push_back({pts[i].x, float(sy / n), float(suy / n), float(sux / n)});
            i = j;
        }
        return out;
    }

    // Linear interpolation of tension and of its uncertainties (uncertainties interpolated linearly = neighbouring samples
    // treated as fully correlated, the conservative choice for one instrument). Also returns the local slope dT/de.
    static BranchPoint interpolateBranch(const std::vector<BranchPoint>& b, float x, float* slope = nullptr) {
        auto seg = [&](size_t i) { return (b[i + 1].y - b[i].y) / (b[i + 1].x - b[i].x); };
        if (b.size() == 1) { if (slope) *slope = 0.0f; return b[0]; }
        if (x <= b.front().x) { if (slope) *slope = seg(0); return b.front(); }
        if (x >= b.back().x) { if (slope) *slope = seg(b.size() - 2); return b.back(); }
        const auto it = std::lower_bound(b.begin(), b.end(), x, [](const BranchPoint& p, float v) { return p.x < v; });
        const size_t hi = static_cast<size_t>(it - b.begin()), lo = hi - 1;
        if (slope) {
            if (b[hi].x == x && hi + 1 < b.size()) *slope = 0.5f * (seg(lo) + seg(hi));   // at a node: mean of both segments
            else *slope = seg(lo);
        }
        if (b[hi].x == x) return b[hi];
        const float t = (x - b[lo].x) / (b[hi].x - b[lo].x);
        return {x, b[lo].y + t * (b[hi].y - b[lo].y), (1 - t) * b[lo].uy + t * b[hi].uy, (1 - t) * b[lo].ux + t * b[hi].ux};
    }

    // Two-sided 95% Student t quantile for df degrees of freedom.
    static double tQuantile975(int df) {
        static const double t[] = {0, 12.706, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365, 2.306, 2.262, 2.228, 2.201, 2.179, 2.160, 2.145, 2.131,
                                   2.120, 2.110, 2.101, 2.093, 2.086, 2.080, 2.074, 2.069, 2.064, 2.060, 2.056, 2.052, 2.048, 2.045, 2.042};
        return df <= 30 ? t[std::max(df, 1)] : 1.960;
    }

public:
    // Standard uncertainties of one observation by first-order propagation of the supplied inputs, assuming the inputs
    // are uncorrelated (2026-11-22, later):
    //   line tension T = F / w        u_T^2 = (u_F / w)^2 + (F u_w / w^2)^2
    //   strain       e = d / L        u_e^2 = (u_d / L)^2 + (d u_L / L^2)^2
    // Any missing input makes the corresponding output NaN (unavailable); a supplied zero propagates as zero.
    static void observationUncertainty(float forceN, float widthMm, float uForceN, float uWidthMm, float dispMm, float gaugeMm, float uDispMm, float uGaugeMm,
                                       float& uTension_N_m, float& uStrain) {
        const double w = widthMm * 1e-3, uw = uWidthMm * 1e-3;
        uTension_N_m = (std::isnan(uForceN) || std::isnan(uWidthMm)) ? std::numeric_limits<float>::quiet_NaN()
                                                                     : float(std::sqrt(std::pow(uForceN / w, 2) + std::pow(forceN * uw / (w * w), 2)));
        uStrain = (std::isnan(uDispMm) || std::isnan(uGaugeMm)) ? std::numeric_limits<float>::quiet_NaN()
                                                                : float(std::sqrt(std::pow(uDispMm / gaugeMm, 2) + std::pow(dispMm * uGaugeMm / (gaugeMm * gaugeMm), 2)));
    }

    struct ReplicateInput {
        std::string specimenId, testId;
        std::vector<std::pair<float, float>> points;   // (strain, line tension)
        std::vector<float> uTension, uStrain;          // per point; empty or NaN = not available
        std::string uncertaintyBasis, instrument;
    };

    // Aggregates compatible replicate specimens (see ReplicateAggregate). The specimens' own inputs are not modified.
    // Instrument uncertainty at a grid strain x for one specimen: u_eff^2 = u_T(x)^2 + (dT/de(x) u_e(x))^2 (the strain
    // uncertainty mapped into tension through the local slope). For the mean: the average of the specimens' u_eff, an
    // upper bound for any non-negative correlation between specimens; NaN unless every specimen has it on one basis.
    static ReplicateAggregate aggregateReplicates(const std::vector<ReplicateInput>& inputs) {
        ReplicateAggregate agg;
        const float nan = std::numeric_limits<float>::quiet_NaN();
        std::vector<std::vector<BranchPoint>> branches;
        bool uAvailable = true;
        std::set<std::string> bases;
        std::set<std::string> instruments;
        for (const auto& in : inputs) {
            std::vector<BranchPoint> pts;
            for (size_t i = 0; i < in.points.size(); ++i)
                pts.push_back({in.points[i].first, in.points[i].second, i < in.uTension.size() ? in.uTension[i] : nan, i < in.uStrain.size() ? in.uStrain[i] : nan});
            auto b = specimenBranch(pts);
            if (b.empty()) continue;
            for (const auto& p : b) uAvailable = uAvailable && !std::isnan(p.uy) && !std::isnan(p.ux);
            bases.insert(in.uncertaintyBasis);
            if (!in.instrument.empty()) instruments.insert(in.instrument);
            branches.push_back(std::move(b));
            agg.specimenIds.push_back(in.specimenId);
            agg.testIds.push_back(in.testId);
        }
        agg.instruments.assign(instruments.begin(), instruments.end());
        agg.replicates = static_cast<int>(branches.size());
        if (branches.empty()) { agg.status = "NO_DATA"; agg.instrumentUncertaintyStatus = "UNAVAILABLE"; return agg; }
        if (!uAvailable) agg.instrumentUncertaintyStatus = "UNAVAILABLE";
        else if (bases.size() != 1 || bases.begin()->empty()) agg.instrumentUncertaintyStatus = bases.size() != 1 ? "INCONSISTENT_BASIS" : "UNAVAILABLE";
        else { agg.instrumentUncertaintyStatus = "AVAILABLE"; agg.uncertaintyBasis = *bases.begin(); }
        float lo = branches[0].front().x, hi = branches[0].back().x;
        for (const auto& b : branches) { lo = std::max(lo, b.front().x); hi = std::min(hi, b.back().x); }
        agg.domainLo = lo; agg.domainHi = hi;
        if (!(hi >= lo)) { agg.status = "NO_COMMON_DOMAIN"; return agg; }
        std::vector<float> grid;
        for (const auto& b : branches) for (const auto& p : b) if (p.x >= lo && p.x <= hi) grid.push_back(p.x);
        std::sort(grid.begin(), grid.end());
        grid.erase(std::unique(grid.begin(), grid.end()), grid.end());
        const int n = agg.replicates;
        for (float x : grid) {
            double sum = 0.0, mn = 1e30, mx = -1e30, usum = 0.0;
            std::vector<double> v;
            for (const auto& b : branches) {
                float slope = 0.0f;
                const BranchPoint p = interpolateBranch(b, x, &slope);
                v.push_back(p.y); sum += p.y; mn = std::min(mn, double(p.y)); mx = std::max(mx, double(p.y));
                usum += std::sqrt(double(p.uy) * p.uy + std::pow(double(slope) * p.ux, 2));
            }
            const double mean = sum / n;
            double var = 0.0;
            for (double y : v) var += (y - mean) * (y - mean);
            const double sd = n >= 2 ? std::sqrt(var / (n - 1)) : nan;
            agg.strain.push_back(x);
            agg.mean.push_back(static_cast<float>(mean));
            agg.sd.push_back(static_cast<float>(sd));
            agg.minimum.push_back(static_cast<float>(mn));
            agg.maximum.push_back(static_cast<float>(mx));
            agg.cv.push_back(n >= 2 && std::abs(mean) > 1e-12 ? static_cast<float>(sd / mean) : nan);
            agg.ci95HalfWidth.push_back(n >= 3 ? static_cast<float>(tQuantile975(n - 1) * sd / std::sqrt(double(n))) : nan);
            agg.instrumentUncertainty.push_back(agg.instrumentUncertaintyStatus == "AVAILABLE" ? static_cast<float>(usum / n) : nan);
        }
        agg.status = n == 1 ? "SINGLE_SPECIMEN" : "OK";
        return agg;
    }

    // Replicate compatibility of two specimens from their grouping attributes (name -> value; "" = unknown):
    // INCOMPATIBLE if any attribute is known on both sides and differs; otherwise INSUFFICIENT_METADATA if any attribute is
    // unknown on either side; otherwise COMPATIBLE. Values are compared exactly as recorded (no tolerance is assumed).
    enum class GroupingCompatibility { COMPATIBLE, INCOMPATIBLE, INSUFFICIENT_METADATA };
    using GroupingAttributes = std::vector<std::pair<std::string, std::string>>;
    static GroupingCompatibility compareGrouping(const GroupingAttributes& a, const GroupingAttributes& b, std::vector<std::string>* reasons = nullptr) {
        bool unknown = false, differs = false;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
            if (a[i].second.empty() || b[i].second.empty()) { unknown = true; if (reasons) reasons->push_back(a[i].first + " unknown"); continue; }
            if (a[i].second != b[i].second) { differs = true; if (reasons) reasons->push_back(a[i].first + " differs"); }
        }
        return differs ? GroupingCompatibility::INCOMPATIBLE : unknown ? GroupingCompatibility::INSUFFICIENT_METADATA : GroupingCompatibility::COMPATIBLE;
    }

    // Grouping attributes of a specimen (lot and conditioning from its metadata row, "" when not stated or no row).
    static GroupingAttributes specimenGroupingAttributes(const CloseFitMaterialDataset& ds, const std::string& specimenId) {
        const SpecimenAuditRecord* a = nullptr;
        for (const auto& r : ds.specimenAudits) if (r.specimenId == specimenId) { a = &r; break; }
        auto v = [&](const std::string SpecimenAuditRecord::*m) { return a ? a->*m : std::string(); };
        return {{"manufacturing_lot", v(&SpecimenAuditRecord::manufacturingLot)},
                {"conditioning_standard", v(&SpecimenAuditRecord::conditioningStandard)},
                {"conditioning_temperature_C", v(&SpecimenAuditRecord::conditioningTemperatureC)},
                {"conditioning_relative_humidity_pct", v(&SpecimenAuditRecord::conditioningRelativeHumidityPct)},
                {"conditioning_duration_h", v(&SpecimenAuditRecord::conditioningDurationH)}};
    }

    // Groups the dataset's specimens into compatible sets, stores one ReplicateAggregate per set, and builds each
    // constitutive curve from the mean of the ONLY candidate set for that direction. With several incompatible sets the
    // curve is not built (fallback stiffness kept) and the *Source field says why: no set is chosen silently.
    // Group key (2026-11-22, later): kind, direction, method, method edition, gauge, width, speed (target extension for
    // cyclic, preload for monotonic) PLUS the specimen's lot and conditioning (standard, temperature, humidity, duration).
    // An unknown value becomes "?" in the key: unknown is never pooled with known; specimens that are unknown in the same
    // fields form their own group, flagged INSUFFICIENT_METADATA.
    static void buildDirectionalCurves(CloseFitMaterialDataset& ds) {
        ds.replicateAggregates.clear();
        auto fmt = [](float v) { if (std::isnan(v)) return std::string("?"); std::ostringstream o; o << v; return o.str(); };
        auto txt = [](const std::string& v) { return v.empty() ? std::string("?") : v; };
        struct Group { ReplicateAggregate meta; std::vector<ReplicateInput> inputs; };
        std::map<std::string, Group> groups;
        std::vector<std::string> order;
        auto add = [&](const std::string& kind, const std::string& dir, const std::string& method, const std::string& edition, float gauge, float width,
                       float speed, float target, const std::string& preload, const ReplicateInput& in) {
            std::vector<std::string> missing;
            std::string key = kind + "|" + dir + "|" + method + "|edition " + txt(edition) + "|gauge " + fmt(gauge) + "|width " + fmt(width) + "|speed " + fmt(speed);
            if (edition.empty()) missing.push_back("test_method_edition");
            if (std::isnan(speed)) missing.push_back("crosshead_speed_mm_min");
            if (kind == "MONOTONIC_TENSILE") { key += "|preload " + txt(preload); if (preload.empty()) missing.push_back("preload"); }
            else { key += "|target " + fmt(target); if (std::isnan(target)) missing.push_back("target_extension_pct"); }
            for (const auto& [name, value] : specimenGroupingAttributes(ds, in.specimenId)) {
                key += "|" + name + " " + txt(value);
                if (value.empty()) missing.push_back(name);
            }
            auto it = groups.find(key);
            if (it == groups.end()) {
                Group g;
                g.meta.kind = kind; g.meta.groupKey = key; g.meta.direction = dir; g.meta.testMethod = method;
                g.meta.gaugeLength_mm = gauge; g.meta.specimenWidth_mm = width; g.meta.crossheadSpeed_mm_min = speed; g.meta.targetExtension_pct = target;
                g.meta.missingMetadata = missing;
                g.meta.metadataStatus = missing.empty() ? "COMPLETE" : "INSUFFICIENT_METADATA";
                it = groups.emplace(key, g).first;
                order.push_back(key);
            }
            it->second.inputs.push_back(in);
        };
        auto withUncertainty = [](ReplicateInput& in, float forceN, float widthMm, float uF, float uW, float dispMm, float gaugeMm, float uD, float uL) {
            float uT = 0.0f, uE = 0.0f;
            observationUncertainty(forceN, widthMm, uF, uW, dispMm, gaugeMm, uD, uL, uT, uE);
            in.uTension.push_back(uT);
            in.uStrain.push_back(uE);
        };
        for (const auto& ts : ds.tensileSeries) {
            ReplicateInput in{ts.specimenId, ts.testId, {}, {}, {}, ts.uncertaintyBasis, ts.instrumentId + "/" + ts.loadCellId};
            for (const auto& ob : ts.observations) {
                in.points.push_back({ob.strain, ob.lineTension_N_m});
                withUncertainty(in, ob.force_N, ts.specimenWidth_mm, ob.u_force_N, ts.u_specimenWidth_mm, ob.displacement_mm, ts.gaugeLength_mm, ob.u_displacement_mm, ts.u_gaugeLength_mm);
            }
            add("MONOTONIC_TENSILE", ts.direction, ts.testMethod, ts.methodEdition, ts.gaugeLength_mm, ts.specimenWidth_mm, ts.crossheadSpeed_mm_min, 0.0f, ts.preload, in);
        }
        // Records added to specimenRecord.tensile directly (not through the CSV importer) have no identity: one group each.
        if (ds.tensileSeries.empty())
            for (size_t i = 0; i < ds.specimenRecord.tensile.size(); ++i) {
                const auto& td = ds.specimenRecord.tensile[i];
                ReplicateInput in{"record_" + std::to_string(i), "", {}, {}, {}, "", ""};
                for (const auto& p : td.rawCurve) in.points.push_back({p.strain, p.lineTension_N_m});
                add("MONOTONIC_TENSILE", normalizeDirectionName(td.direction), td.testMethod, "", td.gaugeLength.value, td.specimenWidth.value, td.crossheadSpeed.value, 0.0f, "", in);
            }
        for (const auto& cyc : ds.cyclicSeries) {
            ReplicateInput load{cyc.specimenId, cyc.testId, {}, {}, {}, cyc.uncertaintyBasis, cyc.instrumentId + "/" + cyc.loadCellId};
            ReplicateInput unload = load;
            for (const auto& pt : cyc.points) {
                if (pt.cycleNumber != 1) continue;
                ReplicateInput* target = pt.phase == "LOADING" ? &load : pt.phase == "UNLOADING" ? &unload : nullptr;
                if (!target) continue;
                target->points.push_back({pt.strain, pt.lineTension_N_m});
                withUncertainty(*target, pt.force_N, cyc.specimenWidth_mm, pt.u_force_N, cyc.u_specimenWidth_mm, pt.displacement_mm, cyc.gaugeLength_mm, pt.u_displacement_mm, cyc.u_gaugeLength_mm);
            }
            if (!load.points.empty())
                add("CYCLIC_LOADING_CYCLE1", cyc.direction, cyc.testMethod, cyc.methodEdition, cyc.gaugeLength_mm, cyc.specimenWidth_mm, cyc.crossheadSpeed_mm_min, cyc.targetExtension_pct, "", load);
            if (!unload.points.empty())
                add("CYCLIC_UNLOADING_CYCLE1", cyc.direction, cyc.testMethod, cyc.methodEdition, cyc.gaugeLength_mm, cyc.specimenWidth_mm, cyc.crossheadSpeed_mm_min, cyc.targetExtension_pct, "", unload);
        }
        for (const std::string& key : order) {
            Group& g = groups.at(key);
            ReplicateAggregate a = aggregateReplicates(g.inputs);
            a.kind = g.meta.kind; a.groupKey = key; a.direction = g.meta.direction; a.testMethod = g.meta.testMethod;
            a.gaugeLength_mm = g.meta.gaugeLength_mm; a.specimenWidth_mm = g.meta.specimenWidth_mm;
            a.crossheadSpeed_mm_min = g.meta.crossheadSpeed_mm_min; a.targetExtension_pct = g.meta.targetExtension_pct;
            a.metadataStatus = g.meta.metadataStatus; a.missingMetadata = g.meta.missingMetadata;
            ds.replicateAggregates.push_back(a);
        }

        auto usable = [](const ReplicateAggregate& a) { return (a.status == "OK" || a.status == "SINGLE_SPECIMEN") && !a.strain.empty(); };
        auto pick = [&](const std::string& kind, const std::string& dir, std::string& source) -> const ReplicateAggregate* {
            std::vector<const ReplicateAggregate*> c;
            for (const auto& a : ds.replicateAggregates) if (a.kind == kind && a.direction == dir && usable(a)) c.push_back(&a);
            if (c.size() == 1) {
                source = c[0]->groupKey + " (n=" + std::to_string(c[0]->replicates) + ", metadata " + c[0]->metadataStatus + ")";
                return c[0];
            }
            if (c.size() > 1) source = "NOT BUILT: " + std::to_string(c.size()) + " incompatible " + kind + " groups for " + dir + "; select one with buildCurveFromAggregate";
            return nullptr;
        };
        auto curveFor = [&](const std::string& dir, const char* name, float fallbackK, std::string& source) {
            source = "NONE: no data (fallback stiffness)";
            const ReplicateAggregate* a = pick("MONOTONIC_TENSILE", dir, source);
            if (!a && source.rfind("NOT BUILT", 0) != 0) a = pick("CYCLIC_LOADING_CYCLE1", dir, source);
            return a ? buildCurveFromAggregate(name, *a, fallbackK) : FabricTensileCurve(fallbackK);
        };
        ds.courseTensileCurve = curveFor("COURSE", "CottonJersey_Course", 1500.0f, ds.courseCurveSource);
        ds.waleTensileCurve = curveFor("WALE", "CottonJersey_Wale", 1500.0f, ds.waleCurveSource);
        ds.bias45TensileCurve = curveFor("BIAS45", "CottonJersey_Bias45", 1000.0f, ds.bias45CurveSource);
        auto unloadFor = [&](const std::string& dir, const char* name, std::string& source) {
            source = "NONE: no data";
            const ReplicateAggregate* a = pick("CYCLIC_UNLOADING_CYCLE1", dir, source);
            return a ? buildCurveFromAggregate(name, *a, 1000.0f) : FabricTensileCurve(1000.0f);
        };
        ds.courseUnloadingCurve = unloadFor("COURSE", "Course_Unloading", ds.courseUnloadingSource);
        ds.waleUnloadingCurve = unloadFor("WALE", "Wale_Unloading", ds.waleUnloadingSource);

        // Calculate initial moduli
        ds.courseInitialModulus_N_m = ds.courseTensileCurve.evaluateSecantStiffness(0.01f);
        ds.waleInitialModulus_N_m = ds.waleTensileCurve.evaluateSecantStiffness(0.01f);
        if (ds.waleInitialModulus_N_m > 1e-5f) {
            ds.courseWaleModulusRatio = ds.courseInitialModulus_N_m / ds.waleInitialModulus_N_m;
        }
        buildPropertyAggregates(ds);
    }

    // Scalar physical-property aggregation (2026-11-22, later). Group key: property, method, method edition, direction,
    // contact surface (friction counterface), condition (normal load for friction, presser pressure for thickness), unit,
    // and the specimen's lot and conditioning. Unknown values are "?" (never pooled with known). Each specimen contributes
    // the mean of its readings; statistics are between specimens. AREAL_MASS also reports the pooled ratio total mass /
    // total area. Static and kinetic friction are different properties; different counterfaces or normal loads are never
    // combined. The coefficients describe the specimen-counterface pair; they are not the solver's per-substep slip
    // fraction (ClothSimSettings::friction) and are not converted to it. UNRECOGNIZED / NOT_DERIVABLE readings are kept
    // in physicalReadings and not aggregated. The compatibility fields of specimenRecord (areal density, thickness,
    // stitch density) are set only from a single unambiguous group.
    static void buildPropertyAggregates(CloseFitMaterialDataset& ds) {
        ds.propertyAggregates.clear();
        const float nan = std::numeric_limits<float>::quiet_NaN();
        auto txt = [](const std::string& v) { return v.empty() ? std::string("?") : v; };
        struct G { PropertyAggregate meta; std::map<std::string, std::vector<const PhysicalReading*>> bySpecimen; std::vector<std::string> specOrder; };
        std::map<std::string, G> groups;
        std::vector<std::string> order;
        for (const auto& rd : ds.physicalReadings) {
            if (rd.status != "DERIVED") continue;
            const bool friction = rd.property.rfind("FRICTION", 0) == 0, thickness = rd.property == "THICKNESS";
            std::vector<std::string> missing;
            std::string key = rd.property + "|" + rd.testMethod + "|edition " + txt(rd.methodEdition) + "|" + rd.derivedUnit;
            if (rd.methodEdition.empty()) missing.push_back("test_method_edition");
            if (friction) {
                key += "|direction " + txt(rd.direction) + "|counterface " + txt(rd.contactSurface) + "|" + txt(rd.condition);
                if (rd.direction.empty()) missing.push_back("direction");
                if (rd.contactSurface.empty()) missing.push_back("contact_surface");
                if (rd.condition.empty()) missing.push_back("normal_load");
            }
            if (thickness) { key += "|" + txt(rd.condition); if (rd.condition.empty()) missing.push_back("presser_pressure"); }
            for (const auto& [name, value] : specimenGroupingAttributes(ds, rd.specimenId)) { key += "|" + name + " " + txt(value); if (value.empty()) missing.push_back(name); }
            auto it = groups.find(key);
            if (it == groups.end()) {
                G g;
                g.meta.property = rd.property; g.meta.groupKey = key; g.meta.testMethod = rd.testMethod; g.meta.direction = rd.direction;
                g.meta.contactSurface = rd.contactSurface; g.meta.condition = rd.condition; g.meta.unit = rd.derivedUnit;
                g.meta.missingMetadata = missing; g.meta.metadataStatus = missing.empty() ? "COMPLETE" : "INSUFFICIENT_METADATA";
                it = groups.emplace(key, g).first;
                order.push_back(key);
            }
            if (!it->second.bySpecimen.count(rd.specimenId)) it->second.specOrder.push_back(rd.specimenId);
            it->second.bySpecimen[rd.specimenId].push_back(&rd);
        }
        for (const auto& key : order) {
            G& g = groups.at(key);
            PropertyAggregate a = g.meta;
            std::vector<double> specVals;
            double within = 0.0; int withinDf = 0;
            double massKgSum = 0.0, areaSum = 0.0;
            bool pooled = a.property == "AREAL_MASS";
            for (const auto& sid : g.specOrder) {
                const auto& rs = g.bySpecimen.at(sid);
                double m = 0.0;
                for (const auto* r : rs) m += r->derivedValue;
                m /= double(rs.size());
                for (const auto* r : rs) within += (r->derivedValue - m) * (r->derivedValue - m);
                withinDf += static_cast<int>(rs.size()) - 1;
                specVals.push_back(m);
                a.specimenIds.push_back(sid);
                a.readings += static_cast<int>(rs.size());
                for (const auto* r : rs) {
                    float kg = 0.0f, m2 = 0.0f;
                    if (pooled && FabricUnitNormalizer::toKilograms(r->readingValue, r->readingUnit, kg) && FabricUnitNormalizer::toSquareMeters(r->secondaryValue, r->secondaryUnit, m2)) { massKgSum += kg; areaSum += m2; }
                }
            }
            const int n = static_cast<int>(specVals.size());
            double sum = 0.0, mn = 1e30, mx = -1e30;
            for (double v : specVals) { sum += v; mn = std::min(mn, v); mx = std::max(mx, v); }
            const double mean = sum / n;
            double var = 0.0;
            for (double v : specVals) var += (v - mean) * (v - mean);
            const double sd = n >= 2 ? std::sqrt(var / (n - 1)) : nan;
            a.replicates = n;
            a.mean = float(mean); a.sd = float(sd); a.minimum = float(mn); a.maximum = float(mx);
            a.cv = n >= 2 && std::abs(mean) > 1e-12 ? float(sd / mean) : nan;
            a.ci95HalfWidth = n >= 3 ? float(tQuantile975(n - 1) * sd / std::sqrt(double(n))) : nan;
            a.withinSpecimenSd = withinDf > 0 ? float(std::sqrt(within / withinDf)) : nan;
            if (pooled && areaSum > 0.0) a.pooledRatio = float(massKgSum / areaSum * 1000.0);
            a.status = n == 1 ? "SINGLE_SPECIMEN" : "OK";
            ds.propertyAggregates.push_back(a);
        }
        // Compatibility fields: only from a single unambiguous group per quantity.
        auto single = [&](std::initializer_list<const char*> props) -> const PropertyAggregate* {
            const PropertyAggregate* found = nullptr;
            int count = 0;
            for (const auto& a : ds.propertyAggregates) for (const char* p : props) if (a.property == p) { found = &a; ++count; }
            return count == 1 ? found : nullptr;
        };
        if (const auto* a = single({"AREAL_MASS", "AREAL_DENSITY", "MASS_PER_UNIT_AREA", "FABRIC_WEIGHT"})) {
            ds.specimenRecord.arealDensity.value = a->mean; ds.specimenRecord.arealDensity.unit = "g/m2"; ds.specimenRecord.arealDensity.testMethod = a->testMethod;
        }
        if (const auto* a = single({"THICKNESS"})) {
            ds.specimenRecord.thickness.value = a->mean; ds.specimenRecord.thickness.unit = "mm"; ds.specimenRecord.thickness.testMethod = a->testMethod;
        }
        if (const auto* a = single({"COURSES_PER_CM"})) ds.stitchDensityCourses_cm = a->mean;
        if (const auto* a = single({"WALES_PER_CM"})) ds.stitchDensityWales_cm = a->mean;
    }

    // Integration readiness of one imported dataset (2026-11-22). A REPORT ONLY: nothing here assigns a material to a
    // garment, and productionLoaderEnabled is always false. The future path is raw files -> byte integrity -> ingestion ->
    // specimen validation -> replicate preservation -> compatible aggregation -> curves -> provenance -> material approval
    // -> explicit panel assignment; the last two steps do not exist in code and require PHYSICAL_DATA_VERIFIED data.
    struct ReadinessCheck { std::string name; bool pass = false; std::string detail; };
    struct IntegrationReadiness {
        std::vector<ReadinessCheck> checks;
        std::vector<std::string> notRepresentableBySolver;   // measured behaviour the solver cannot use today
        bool productionLoaderEnabled = false;
        std::string productionLoaderReason =
            "No material-to-garment loader exists; production materials change only through a reviewed code change after "
            "PHYSICAL_DATA_VERIFIED data and material approval.";
        bool allChecksPass() const { for (const auto& c : checks) if (!c.pass) return false; return !checks.empty(); }
    };
    static IntegrationReadiness assessIntegrationReadiness(const CloseFitMaterialDataset& ds, const CsvImportResult* importResult = nullptr) {
        IntegrationReadiness r;
        auto add = [&](const std::string& n, bool p, const std::string& d) { r.checks.push_back({n, p, d}); };
        add("specimen_metadata", !ds.specimenAudits.empty(), std::to_string(ds.specimenAudits.size()) + " metadata row(s)");
        if (importResult) {
            const int rej = importResult->tensileReport.rejectedRows + importResult->cyclicReport.rejectedRows;
            add("rows_accounted", rej == 0 && !importResult->hasErrors(), std::to_string(rej) + " rejected raw row(s), " + std::to_string(importResult->errors.size()) + " error(s)");
        }
        size_t verified = 0;
        for (const auto& a : ds.specimenAudits) verified += a.rawDigestStatus == "VERIFIED_MATCH";
        add("raw_checksums_verified", !ds.specimenAudits.empty() && verified == ds.specimenAudits.size(),
            std::to_string(verified) + "/" + std::to_string(ds.specimenAudits.size()) + " raw files match their declared SHA-256");
        bool groupsOk = !ds.replicateAggregates.empty();
        for (const auto& a : ds.replicateAggregates) groupsOk = groupsOk && (a.status == "OK" || a.status == "SINGLE_SPECIMEN");
        add("replicate_groups", groupsOk, std::to_string(ds.replicateAggregates.size()) + " group(s)");
        size_t complete = 0;
        for (const auto& a : ds.replicateAggregates) complete += a.metadataStatus == "COMPLETE";
        for (const auto& a : ds.propertyAggregates) complete += a.metadataStatus == "COMPLETE";
        const size_t allGroups = ds.replicateAggregates.size() + ds.propertyAggregates.size();
        add("grouping_metadata_complete", allGroups > 0 && complete == allGroups, std::to_string(complete) + "/" + std::to_string(allGroups) + " groups with known lot, conditioning and test conditions");
        size_t withU = 0;
        for (const auto& a : ds.replicateAggregates) withU += a.instrumentUncertaintyStatus == "AVAILABLE";
        add("instrument_uncertainty", !ds.replicateAggregates.empty() && withU == ds.replicateAggregates.size(),
            std::to_string(withU) + "/" + std::to_string(ds.replicateAggregates.size()) + " tensile groups with instrument uncertainty");
        size_t methodsStated = 0, seriesCount = 0;
        for (const auto& t : ds.tensileSeries) { ++seriesCount; methodsStated += t.testMethod != kUnspecifiedMethod; }
        for (const auto& c : ds.cyclicSeries) { ++seriesCount; methodsStated += c.testMethod != kUnspecifiedMethod; }
        add("test_methods_stated", seriesCount > 0 && methodsStated == seriesCount, std::to_string(methodsStated) + "/" + std::to_string(seriesCount) + " series state a method");
        auto built = [](const std::string& src) { return !src.empty() && src.rfind("NONE", 0) != 0 && src.rfind("NOT BUILT", 0) != 0; };
        add("course_and_wale_curves", built(ds.courseCurveSource) && built(ds.waleCurveSource), "course: " + ds.courseCurveSource + "; wale: " + ds.waleCurveSource);
        add("provenance", ds.calibrationState == MaterialCalibrationState::PHYSICAL_DATA_VERIFIED, materialCalibrationStateToString(ds.calibrationState));
        bool unloading = false;
        for (const auto& a : ds.replicateAggregates) unloading = unloading || a.kind == "CYCLIC_UNLOADING_CYCLE1";
        if (unloading) r.notRepresentableBySolver.push_back("loading/unloading hysteresis and permanent set (stored, not simulated)");
        if (ds.rateSeriesCourse.size() > 1 || ds.rateSeriesWale.size() > 1) r.notRepresentableBySolver.push_back("rate dependence (stored, not simulated)");
        if (!ds.frictionRecords.empty()) r.notRepresentableBySolver.push_back("Coulomb friction coefficients (the solver's friction is a per-substep slip fraction)");
        if (built(ds.bias45CurveSource)) r.notRepresentableBySolver.push_back("bias extension: needs an inverse coupon analysis before a shear stiffness can be stated");
        return r;
    }

    // Constitutive curve from an aggregate's mean (a derived artifact; the aggregate and the raw records are unchanged).
    static FabricTensileCurve buildCurveFromAggregate(const std::string& name, const ReplicateAggregate& a, float fallbackK = 1000.0f) {
        std::vector<TensileDataPoint> pts;
        for (size_t i = 0; i < a.strain.size(); ++i) pts.push_back({a.strain[i], 0.0f, a.mean[i]});
        return buildCurveFromPoints(name, pts, fallbackK);
    }

public:
    // Helper: constructs and sanitizes a FabricTensileCurve from raw data points
    static FabricTensileCurve buildCurveFromPoints(const std::string& name,
                                                  const std::vector<TensileDataPoint>& points,
                                                  float fallbackK = 1000.0f) {
        if (points.empty()) {
            return FabricTensileCurve(fallbackK);
        }

        std::vector<TensileKnot> knots;
        knots.reserve(points.size() + 1);
        knots.push_back({0.0f, 0.0f}); // origin knot

        for (const auto& pt : points) {
            if (pt.strain > 0.0f && !std::isnan(pt.strain) && !std::isnan(pt.lineTension_N_m)) {
                knots.push_back({pt.strain, std::max(0.0f, pt.lineTension_N_m)});
            }
        }

        FabricTensileCurve curve(name, knots, fallbackK);
        curve.validateAndSanitize();
        return curve;
    }
};

} // namespace clo3d
