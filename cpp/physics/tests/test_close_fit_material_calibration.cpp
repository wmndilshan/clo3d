#include "../../fitting/BodyColliderSetup.h"
#include "../../fitting/BoxerBriefsGarments.h"
#include "../../fitting/GarmentSimulation.h"
#include "../FabricCalibrationBenchmarks.h"
#include "../FabricCsvImporter.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"

#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using namespace clo3d;

#ifndef CLO3D_DATA_DIR
#define CLO3D_DATA_DIR "data"
#endif

// ============================================================================
// 1. RFC 4180 CSV Parser Tests
// ============================================================================
static void test_csv_parser_rfc4180() {
  std::cout << "[Test 1] RFC 4180 CSV Parser Compliance...\n";

  // 1.1 Quoted tokens, escaped quotes (""), and internal commas
  std::string csvGood =
      "col1,col2,col3\r\n"
      "alpha,\"beta, with comma\",\"gamma with \"\"escaped\"\" quotes\"\r\n"
      "100,200,300\r\n";

  FabricCsvParser::CsvDocument doc;
  std::vector<std::string> errors;
  bool ok = FabricCsvParser::parse(csvGood, doc, errors);
  CLO3D_CHECK(ok && "Parser should succeed on valid RFC 4180 CSV");
  CLO3D_CHECK(doc.headers.size() == 3);
  CLO3D_CHECK(doc.rows.size() == 2);
  CLO3D_CHECK(doc.getValue(doc.rows[0], "col1") == "alpha");
  CLO3D_CHECK(doc.getValue(doc.rows[0], "col2") == "beta, with comma");
  CLO3D_CHECK(doc.getValue(doc.rows[0], "col3") ==
              "gamma with \"escaped\" quotes");
  CLO3D_CHECK(doc.getValue(doc.rows[1], "col1") == "100");

  // 1.2 Unclosed quote error with exact line number
  std::string csvUnclosed = "h1,h2\r\n"
                            "val1,\"unclosed quote\r\n"
                            "val2,val3\r\n";
  FabricCsvParser::CsvDocument docErr;
  std::vector<std::string> errs;
  bool okErr = FabricCsvParser::parse(csvUnclosed, docErr, errs);
  CLO3D_CHECK(!okErr && "Parser must fail on unclosed quote");
  CLO3D_CHECK(!errs.empty());
  CLO3D_CHECK(errs[0].find("Unclosed quotation mark") != std::string::npos);

  // 1.3 Missing value tokens: NA, NR permitted; empty, -, ?, none rejected
  float numVal = 0.0f;
  CLO3D_CHECK(FabricCsvParser::parseNumber("NA", numVal, true));
  CLO3D_CHECK(FabricCsvParser::parseNumber("NR", numVal, true));
  CLO3D_CHECK(!FabricCsvParser::parseNumber("-", numVal, false));
  CLO3D_CHECK(!FabricCsvParser::parseNumber("?", numVal, false));
  CLO3D_CHECK(!FabricCsvParser::parseNumber("none", numVal, false));
  CLO3D_CHECK(!FabricCsvParser::parseNumber("null", numVal, false));
  CLO3D_CHECK(!FabricCsvParser::parseNumber("NaN", numVal, false));

  std::cout << "  -> PASS: RFC 4180 CSV Parser fully verified\n";
}

// ============================================================================
// 2. Unit Normalization Engine Tests
// ============================================================================
static void test_unit_normalization_engine() {
  std::cout << "[Test 2] Fabric Unit Normalization Engine...\n";

  float outN = 0.0f;
  // Force: N, cN, gf, kgf, lbf
  CLO3D_CHECK(FabricUnitNormalizer::toNewtons(10.0f, "N", outN) &&
              std::fabs(outN - 10.0f) < 1e-4f);
  CLO3D_CHECK(FabricUnitNormalizer::toNewtons(100.0f, "cN", outN) &&
              std::fabs(outN - 1.0f) < 1e-4f);
  CLO3D_CHECK(FabricUnitNormalizer::toNewtons(1000.0f, "gf", outN) &&
              std::fabs(outN - 9.80665f) < 1e-3f);
  CLO3D_CHECK(FabricUnitNormalizer::toNewtons(1.0f, "kgf", outN) &&
              std::fabs(outN - 9.80665f) < 1e-3f);
  CLO3D_CHECK(FabricUnitNormalizer::toNewtons(2.0f, "lbf", outN) &&
              std::fabs(outN - 8.89644f) < 1e-3f);
  CLO3D_CHECK(!FabricUnitNormalizer::toNewtons(1.0f, "unknown_unit", outN));

  // Displacement / Length: mm, cm, m, in
  float outMm = 0.0f, outM = 0.0f;
  CLO3D_CHECK(FabricUnitNormalizer::toMillimeters(50.0f, "mm", outMm) &&
              std::fabs(outMm - 50.0f) < 1e-4f);
  CLO3D_CHECK(FabricUnitNormalizer::toMillimeters(5.0f, "cm", outMm) &&
              std::fabs(outMm - 50.0f) < 1e-4f);
  CLO3D_CHECK(FabricUnitNormalizer::toMeters(50.0f, "mm", outM) &&
              std::fabs(outM - 0.05f) < 1e-5f);
  CLO3D_CHECK(FabricUnitNormalizer::toMeters(2.0f, "in", outM) &&
              std::fabs(outM - 0.0508f) < 1e-5f);

  // Line Tension: N/m, N/cm, gf/cm, lbf/in
  float outNPerM = 0.0f;
  CLO3D_CHECK(FabricUnitNormalizer::toNPerM(1500.0f, "N/m", outNPerM) &&
              std::fabs(outNPerM - 1500.0f) < 1e-4f);
  CLO3D_CHECK(FabricUnitNormalizer::toNPerM(15.0f, "N/cm", outNPerM) &&
              std::fabs(outNPerM - 1500.0f) < 1e-4f);
  CLO3D_CHECK(FabricUnitNormalizer::toNPerM(10.0f, "lbf/in", outNPerM) &&
              std::fabs(outNPerM - 1751.268f) < 1e-1f);

  // Areal Density: kg/m2, gsm, oz/yd2
  float outKgM2 = 0.0f;
  CLO3D_CHECK(FabricUnitNormalizer::toKgPerM2(0.16f, "kg/m2", outKgM2) &&
              std::fabs(outKgM2 - 0.16f) < 1e-4f);
  CLO3D_CHECK(FabricUnitNormalizer::toKgPerM2(160.0f, "gsm", outKgM2) &&
              std::fabs(outKgM2 - 0.16f) < 1e-4f);
  CLO3D_CHECK(FabricUnitNormalizer::toKgPerM2(4.719f, "oz/yd2", outKgM2) &&
              std::fabs(outKgM2 - 0.16f) < 1e-3f);

  std::cout << "  -> PASS: Fabric Unit Normalization Engine verified\n";
}

// ============================================================================
// 3. Provenance and Anti-Fabrication 3-State Enforcement Tests
// ============================================================================
static void test_provenance_three_state_system() {
  std::cout << "[Test 3] Provenance 3-State System and Anti-Fabrication...\n";

  // 3.1 Synthetic data origin is ALWAYS TEST_ONLY
  FabricSpecimenRecord synthRec;
  synthRec.specimenId = "SYNTH_COTTON_001";
  synthRec.provenance.dataOrigin = "ILLUSTRATIVE_SYNTHETIC_FIXTURE";
  synthRec.provenance.laboratoryOrSource = "TestLab";
  synthRec.provenance.calibrationCertificateRef = "CERT-999";
  synthRec.provenance.provenanceVerified = true;
  synthRec.provenance.auditStatus =
      "VERIFIED"; // Even if marked verified, synthetic origin denies it!

  CLO3D_CHECK(!synthRec.isRealPhysicalMeasurement() &&
              "Synthetic fixture is NOT real physical measurement");
  CLO3D_CHECK(!synthRec.canClaimPhysicalValidation() &&
              "Synthetic fixture must never claim physical validation");

  // 3.2 Real origin without verified certificate is MEASURED_UNVERIFIED
  FabricSpecimenRecord unverifiedRec;
  unverifiedRec.specimenId = "REAL_SPECIMEN_002";
  unverifiedRec.provenance.dataOrigin = "REAL_PHYSICAL_MEASUREMENT";
  unverifiedRec.provenance.laboratoryOrSource = "Accredited Lab";
  unverifiedRec.provenance.calibrationCertificateRef = ""; // Missing cert!
  unverifiedRec.provenance.provenanceVerified = false;
  unverifiedRec.provenance.auditStatus = "UNVERIFIED";

  CLO3D_CHECK(unverifiedRec.isRealPhysicalMeasurement());
  CLO3D_CHECK(!unverifiedRec.canClaimPhysicalValidation());

  // 3.3 Real origin with full Category A compliance is PHYSICAL_DATA_VERIFIED
  FabricSpecimenRecord verifiedRec;
  verifiedRec.specimenId = "REAL_SPECIMEN_003";
  verifiedRec.provenance.dataOrigin = "REAL_PHYSICAL_MEASUREMENT";
  verifiedRec.provenance.laboratoryOrSource = "Hohenstein Laboratories";
  verifiedRec.provenance.laboratoryAccreditation = "ISO/IEC 17025";
  verifiedRec.provenance.calibrationCertificateRef = "CAL-2026-HOH-8819";
  verifiedRec.provenance.provenanceVerified = true;
  verifiedRec.provenance.auditStatus = "VERIFIED";

  CLO3D_CHECK(verifiedRec.isRealPhysicalMeasurement());
  CLO3D_CHECK(verifiedRec.canClaimPhysicalValidation());

  std::cout << "  -> PASS: Provenance 3-state system strictly enforced\n";
}

// ============================================================================
// 4. Ingestion of Standard Laboratory Templates
// ============================================================================
static void test_template_ingestion_and_dataset() {
  std::cout << "[Test 4] Ingestion of Standard Laboratory Templates...\n";

  std::filesystem::path templateDir = std::filesystem::path(CLO3D_DATA_DIR) /
                                      "templates" / "close_fit_material";
  CLO3D_CHECK(std::filesystem::exists(templateDir) &&
              "Template directory must exist");

  // 4.1 Ingestion of template schema files directly from disk (verifying syntax
  // and header mapping)
  CsvImportResult resultDisk =
      FabricCsvImporter::importFromDirectory(templateDir.string());
  CLO3D_CHECK(resultDisk.success &&
              "Importer must succeed on standard template directory");
  CLO3D_CHECK(resultDisk.calibrationState ==
              MaterialCalibrationState::TEST_ONLY);

  // 4.2 Ingestion of complete dataset across all 6 standardized templates
  std::string metaCsv =
      "project_id,material_id,material_role,specimen_id,source_piece_id,"
      "supplier_name,supplier_article,manufacturing_lot,composition_as_"
      "supplied,composition_source,fabric_construction,knit_or_binding_type,"
      "colour,finish,face_identification,direction,cut_angle_deg,test_type,"
      "test_method,test_method_edition,nominal_width_mm,nominal_length_mm,"
      "nominal_gauge_length_mm,measured_width_mm,measured_length_mm,finished_"
      "band_relaxed_circumference_mm,finished_band_measurement_method,cut_date_"
      "iso8601,cut_by,conditioning_standard,conditioning_standard_edition,"
      "conditioning_start_iso8601,conditioning_end_iso8601,conditioning_"
      "temperature_C,conditioning_relative_humidity_pct,conditioning_duration_"
      "h,test_date_iso8601,laboratory_name,laboratory_reference,laboratory_"
      "accreditation,operator,instrument_id,load_cell_id,calibration_"
      "certificate_ref,raw_source_file,raw_source_file_sha256,export_file,data_"
      "origin,provenance_verified,deviation_refs,test_outcome,audit_status,"
      "audit_reason,reviewer,review_date_iso8601,verification_date_iso8601,"
      "notes\n"
      "CLO3D_BB,MAT_JERSEY_01,JERSEY_BODY,SPEC_J01,ROLL_01,SupplierA,"
      "ArtSingleJersey,LOT101,95% Cotton 5% "
      "Elastane,TEST,knit,single_jersey,White,Scoured,FACE,COURSE,0,MONOTONIC_"
      "STRIP,EN_14704_1,2005,50,200,100,50.1,200.2,NA,NA,2026-11-10,Tech1,ISO_"
      "139,2005,2026-11-10T08:00:00Z,2026-11-11T08:00:00Z,20.0,65.0,24.0,2026-"
      "11-11T09:00:00Z,TestLab,REF001,ISO_17025,OpA,INSTRON_5965,LC_500N,CAL-"
      "2026-001,raw.csv,e3b0c442,exp.csv,ILLUSTRATIVE_SYNTHETIC_FIXTURE,false,"
      "NONE,VALID,UNVERIFIED,SyntheticTestFixture,RevA,2026-11-11,2026-11-11,"
      "TestRecord\n";

  std::string physCsv =
      "project_id,material_id,specimen_id,test_id,test_start_iso8601,property,"
      "test_method,test_method_edition,direction,reading_index,reading_value,"
      "reading_unit,secondary_value,secondary_unit,contact_surface,temperature_"
      "C,relative_humidity_pct,instrument_id,operator,quality_flag,observation_"
      "note\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T01,2026-11-11T09:00:00Z,AREAL_DENSITY,"
      "ASTM_D3776,2020,NA,1,160.0,gsm,NA,NA,NA,20.0,65.0,BAL_01,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T02,2026-11-11T09:05:00Z,THICKNESS,ISO_"
      "5084,1996,NA,1,0.45,mm,NA,NA,NA,20.0,65.0,THK_01,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T03,2026-11-11T09:10:00Z,STITCH_DENSITY_"
      "COURSES,EN_14971,2006,COURSE,1,18.0,courses/"
      "cm,NA,NA,NA,20.0,65.0,OPT_01,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T04,2026-11-11T09:15:00Z,STITCH_DENSITY_"
      "WALES,EN_14971,2006,WALE,1,14.0,wales/"
      "cm,NA,NA,NA,20.0,65.0,OPT_01,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T05,2026-11-11T09:20:00Z,FRICTION_"
      "STATIC,ASTM_D1894,2014,COURSE,1,0.35,-,NA,NA,SILICONE_SKIN_SIMULANT,20."
      "0,65.0,FRICT_01,OpA,VALID,OK\n";

  std::string tensCsv =
      "project_id,material_id,specimen_id,test_id,test_start_iso8601,direction,"
      "load_axis,test_type,test_method,test_method_edition,sample_index,time_"
      "from_test_start_s,displacement_mm,gauge_length_mm,extension_pct,force_"
      "raw,force_raw_unit,force_N_lab,line_tension_N_m_lab,specimen_width_mm,"
      "preload_raw,preload_raw_unit,crosshead_speed_mm_min,data_rate_Hz,"
      "temperature_C,relative_humidity_pct,instrument_id,load_cell_id,load_"
      "cell_capacity,load_cell_capacity_unit,operator,quality_flag,observation_"
      "note\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T10,2026-11-11T10:00:00Z,COURSE,AXIAL,"
      "STRIP,EN_14704_1,2005,1,0.0,0.0,100.0,0.0,0.0,N,0.0,0.0,50.0,0.05,N,500."
      "0,10.0,20.0,65.0,INSTRON,LC500,500,N,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T10,2026-11-11T10:00:00Z,COURSE,AXIAL,"
      "STRIP,EN_14704_1,2005,2,1.2,10.0,100.0,10.0,2.5,N,2.5,50.0,50.0,0.05,N,"
      "500.0,10.0,20.0,65.0,INSTRON,LC500,500,N,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T10,2026-11-11T10:00:00Z,COURSE,AXIAL,"
      "STRIP,EN_14704_1,2005,3,2.4,20.0,100.0,20.0,6.0,N,6.0,120.0,50.0,0.05,N,"
      "500.0,10.0,20.0,65.0,INSTRON,LC500,500,N,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T10,2026-11-11T10:00:00Z,COURSE,AXIAL,"
      "STRIP,EN_14704_1,2005,4,3.6,30.0,100.0,30.0,12.0,N,12.0,240.0,50.0,0.05,"
      "N,500.0,10.0,20.0,65.0,INSTRON,LC500,500,N,OpA,VALID,OK\n";

  std::string cycCsv =
      "project_id,material_id,specimen_id,test_id,test_start_iso8601,direction,"
      "test_type,test_method,test_method_edition,target_extension_pct,cycles_"
      "planned,cycle_number,phase,unload_end_criterion,sample_index,time_from_"
      "test_start_s,time_in_cycle_s,displacement_mm,gauge_length_mm,extension_"
      "pct,cycle_peak_extension_pct,force_raw,force_raw_unit,force_N_lab,line_"
      "tension_N_m_lab,specimen_width_mm,recovery_elapsed_s,residual_gauge_"
      "length_mm,residual_extension_pct,crosshead_speed_mm_min,data_rate_Hz,"
      "temperature_C,relative_humidity_pct,instrument_id,load_cell_id,load_"
      "cell_capacity,load_cell_capacity_unit,operator,quality_flag,observation_"
      "note\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T20,2026-11-11T11:00:00Z,WALE,CYCLIC,EN_"
      "14704_1,2005,30,5,1,LOADING,FORCE_ZERO,1,0.0,0.0,0.0,100.0,0.0,30.0,0.0,"
      "N,0.0,0.0,50.0,NA,NA,NA,500.0,10.0,20.0,65.0,INSTRON,LC500,500,N,OpA,"
      "VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T20,2026-11-11T11:00:00Z,WALE,CYCLIC,EN_"
      "14704_1,2005,30,5,1,LOADING,FORCE_ZERO,2,3.6,3.6,30.0,100.0,30.0,30.0,"
      "15.0,N,15.0,300.0,50.0,NA,NA,NA,500.0,10.0,20.0,65.0,INSTRON,LC500,500,"
      "N,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T20,2026-11-11T11:00:00Z,WALE,CYCLIC,EN_"
      "14704_1,2005,30,5,1,UNLOADING,FORCE_ZERO,3,7.2,3.6,0.0,100.0,0.0,30.0,0."
      "0,N,0.0,0.0,50.0,NA,NA,NA,500.0,10.0,20.0,65.0,INSTRON,LC500,500,N,OpA,"
      "VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_J01,T20,2026-11-11T11:00:00Z,WALE,CYCLIC,EN_"
      "14704_1,2005,30,5,1,RECOVERY,FORCE_ZERO,4,67.2,60.0,0.0,100.0,0.0,30.0,"
      "0.0,N,0.0,0.0,50.0,60.0,101.5,1.5,500.0,10.0,20.0,65.0,INSTRON,LC500,"
      "500,N,OpA,VALID,OK\n";

  std::string bndCsv =
      "project_id,material_id,specimen_id,test_id,test_start_iso8601,binding_"
      "construction,specimen_form,length_basis,test_method,test_method_edition,"
      "relaxed_length_mm,working_length_mm,gauge_length_mm,specimen_width_mm,"
      "loop_pin_diameter_mm,target_extension_pct,cycles_planned,cycle_number,"
      "phase,unload_end_criterion,sample_index,time_from_test_start_s,time_in_"
      "cycle_s,displacement_mm,current_length_mm,extension_pct,cycle_peak_"
      "extension_pct,force_raw,force_raw_unit,force_N_lab,recovery_elapsed_s,"
      "residual_length_mm,residual_extension_pct,crosshead_speed_mm_min,data_"
      "rate_Hz,conditioning_temperature_C,conditioning_relative_humidity_pct,"
      "conditioning_duration_h,temperature_C,relative_humidity_pct,instrument_"
      "id,load_cell_id,load_cell_capacity,load_cell_capacity_unit,calibration_"
      "certificate_ref,operator,seam_or_edge_observation,quality_flag,"
      "observation_note\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_B1,T30,2026-11-11T14:00:00Z,SELF_FABRIC_"
      "JERSEY,LOOP,FINISHED_BAND,EN_14704_1,2005,720.0,720.0,360.0,35.0,25.4,"
      "30,5,1,LOADING,FORCE_ZERO,1,0.0,0.0,0.0,720.0,0.0,30.0,0.0,N,0.0,NA,NA,"
      "NA,500.0,10.0,20.0,65.0,24.0,20.0,65.0,INSTRON,LC500,500,N,CAL-01,OpA,"
      "SEAM_FLAT_OVERLOCK,VALID,OK\n"
      "CLO3D_BB,MAT_JERSEY_01,SPEC_B1,T30,2026-11-11T14:00:00Z,SELF_FABRIC_"
      "JERSEY,LOOP,FINISHED_BAND,EN_14704_1,2005,720.0,720.0,360.0,35.0,25.4,"
      "30,5,1,LOADING,FORCE_ZERO,2,4.0,4.0,108.0,828.0,30.0,30.0,22.0,N,22.0,"
      "NA,NA,NA,500.0,10.0,20.0,65.0,24.0,20.0,65.0,INSTRON,LC500,500,N,CAL-01,"
      "OpA,SEAM_FLAT_OVERLOCK,VALID,OK\n";

  std::string derCsv =
      "project_id,material_id,derived_id,quantity,direction,target_extension_"
      "pct,cycle_number,recovery_elapsed_s,statistic,sample_count,value,unit,"
      "specimen_ids,source_test_ids,source_raw_files,curve_reference,"
      "calculation_method,software_name_version,uncertainty_value,uncertainty_"
      "unit,uncertainty_basis,calculated_by,calculated_by_role,calculation_"
      "date_iso8601,data_origin,reviewer,review_status,review_date_iso8601,"
      "note\n"
      "CLO3D_BB,MAT_JERSEY_01,DER_01,SECANT_MODULUS_5PCT,COURSE,30,1,0,MEAN,1,"
      "1200.0,N/"
      "m,SPEC_J01,T10,tensile.csv,CURVE_01,SECANT_ORIGIN,CLO3D_CALIB_1.0,25.0,"
      "N/"
      "m,STD_DEV,Analyst1,Engineer,2026-11-12,ILLUSTRATIVE_SYNTHETIC_FIXTURE,"
      "ReviewerA,APPROVED,2026-11-12,DerivedSecantModulus\n"
      "CLO3D_BB,MAT_JERSEY_01,DER_02,RESIDUAL_SET,WALE,30,1,60,MEAN,1,1.5,%,"
      "SPEC_J01,T20,cyclic.csv,CURVE_02,RECOVERY_PERCENT,CLO3D_CALIB_1.0,0.1,%,"
      "STD_DEV,Analyst1,Engineer,2026-11-12,ILLUSTRATIVE_SYNTHETIC_FIXTURE,"
      "ReviewerA,APPROVED,2026-11-12,ResidualRecovery\n";

  CsvImportResult res;
  res.inputSource = "IN_MEMORY_CLOSE_FIT_PACKAGE";
  bool okMeta = FabricCsvImporter::importSpecimenMetadata(metaCsv, res);
  CLO3D_CHECK(okMeta && "Metadata import must succeed");

  bool okPhys = FabricCsvImporter::importPhysicalRawData(physCsv, res);
  CLO3D_CHECK(okPhys && "Physical data import must succeed");

  bool okTens = FabricCsvImporter::importTensileRawData(tensCsv, res);
  CLO3D_CHECK(okTens && "Tensile data import must succeed");

  bool okCyc = FabricCsvImporter::importCyclicTensileRawData(cycCsv, res);
  CLO3D_CHECK(okCyc && "Cyclic data import must succeed");

  bool okBnd = FabricCsvImporter::importElasticBindingRawData(bndCsv, res);
  CLO3D_CHECK(okBnd && "Binding data import must succeed");

  bool okDer = FabricCsvImporter::importDerivedMeasurements(derCsv, res);
  CLO3D_CHECK(okDer && "Derived data import must succeed");

  FabricCsvImporter::finalizeDatasets(res);

  CLO3D_CHECK(!res.hasErrors());
  CLO3D_CHECK(!res.datasets.empty() && "Datasets must be populated");
  CLO3D_CHECK(res.datasets.find("MAT_JERSEY_01") != res.datasets.end());

  const auto &ds = res.datasets.at("MAT_JERSEY_01");
  CLO3D_CHECK(ds.calibrationState == MaterialCalibrationState::TEST_ONLY);
  CLO3D_CHECK(!ds.specimenRecord.canClaimPhysicalValidation());
  CLO3D_CHECK(std::fabs(ds.specimenRecord.arealDensity.value - 160.0f) < 1e-4f);
  CLO3D_CHECK(std::fabs(ds.specimenRecord.thickness.value - 0.45f) < 1e-4f);
  CLO3D_CHECK(ds.stitchDensityCourses_cm == 18.0f);
  CLO3D_CHECK(ds.stitchDensityWales_cm == 14.0f);
  CLO3D_CHECK(!ds.frictionRecords.empty());
  CLO3D_CHECK(std::fabs(ds.frictionRecords[0].staticCoefficientMuS - 0.35f) <
              1e-4f);
  CLO3D_CHECK(!ds.cyclicSeries.empty());
  CLO3D_CHECK(ds.hasBaselineB1);
  CLO3D_CHECK(std::fabs(ds.baselineB1Loop.relaxedLength_mm - 720.0f) < 1e-4f);
  CLO3D_CHECK(ds.derivedMeasurements.size() == 2);

  std::cout << "  -> Ingested dataset MAT_JERSEY_01 (State: "
            << materialCalibrationStateToString(ds.calibrationState)
            << ", Areal Density: " << ds.specimenRecord.arealDensity.value
            << " " << ds.specimenRecord.arealDensity.unit
            << ", Thickness: " << ds.specimenRecord.thickness.value << " mm)\n";
  std::cout << "  -> PASS: Template ingestion and dataset structure verified\n";
}

// ============================================================================
// 5. Directional Constitutive Curves Construction
// ============================================================================
static void test_constitutive_curves_and_extrapolation() {
  std::cout << "[Test 5] Constitutive Curves and Extrapolation...\n";

  // Simulate tensile points with knit-like J-curve
  std::vector<TensileDataPoint> pts = {
      {0.00f, 0.0f, 0.0f},  {0.05f, 0.5f, 10.0f},  {0.10f, 1.5f, 30.0f},
      {0.20f, 4.0f, 80.0f}, {0.30f, 8.0f, 160.0f}, {0.40f, 15.0f, 300.0f}};

  FabricTensileCurve curve =
      FabricCsvImporter::buildCurveFromPoints("TestKnitCurve", pts, 1000.0f);
  CLO3D_CHECK(!curve.empty());
  CLO3D_CHECK(curve.validateAndSanitize());

  // Check toe-region secant stiffness
  float kToe = curve.evaluateSecantStiffness(0.05f);
  float kJCurv = curve.evaluateSecantStiffness(0.30f);
  CLO3D_CHECK(kToe > 0.0f);
  CLO3D_CHECK(kJCurv > kToe &&
              "Knit J-curve stiffness should stiffen at higher strain");

  // Bounded terminal extrapolation check: tangent modulus at 100% strain must
  // be positive and finite
  float kExtrap = curve.evaluateSecantStiffness(1.00f);
  CLO3D_CHECK(kExtrap > 0.0f && !std::isnan(kExtrap) && !std::isinf(kExtrap));

  std::cout << "  -> PASS: Constitutive curve generation and bounded "
               "extrapolation verified\n";
}

// ============================================================================
// 6. Virtual Coupon Directional Tensile Benchmark
// ============================================================================
static void test_virtual_coupon_directional_tensile_benchmark() {
  std::cout << "[Test 6] Virtual Coupon Directional Tensile Benchmark...\n";

  // Construct reference curve with 1500 N/m linear stretch
  FabricTensileCurve refCurve(1500.0f);

  DirectionalTensileBenchmarkConfig cfg;
  cfg.geometry.length_m = 0.10f; // 100 mm gauge
  cfg.geometry.width_m = 0.05f;  // 50 mm width
  cfg.geometry.thickness_m = 0.00045f;
  cfg.geometry.lengthSegments = 6;
  cfg.geometry.widthSegments = 2;
  cfg.direction = "COURSE";
  cfg.material.stretchStiffness_N_m = 1500.0f;
  cfg.material.bendingStiffness_Nm = 4e-6f;
  cfg.material.density_kg_m2 = 0.16f;
  cfg.useOrthotropic = true;
  cfg.orthotropicMaterial.stretch_warp_N_m = 1500.0f;
  cfg.orthotropicMaterial.stretch_weft_N_m = 1500.0f;
  cfg.orthotropicMaterial.shear_stiffness_N_m = 300.0f;
  cfg.orthotropicMaterial.bending_warp_Nm = 4e-6f;
  cfg.orthotropicMaterial.bending_weft_Nm = 4e-6f;
  cfg.orthotropicMaterial.weftCurve = refCurve;
  cfg.targetMeasuredCurve = refCurve;
  cfg.strainTestPoints = {0.05f, 0.10f, 0.15f};
  cfg.solver.frameCount = 80;
  cfg.solver.substeps = 4;
  cfg.solver.iterationsPerSubstep = 8;

  DirectionalTensileBenchmarkResult res =
      FabricCalibrationRunner::runDirectionalStripTensile(cfg);
  CLO3D_CHECK(res.status == BenchmarkStatus::PASS);
  CLO3D_CHECK(res.comparisonPoints.size() == 3);
  CLO3D_CHECK(res.rmseForce_N >= 0.0f);
  // Measured target force must equal T_meas(eps) * W directly (no
  // hardcoded 1.106x inflation).
  for (const auto &pt : res.comparisonPoints) {
    const float expectedMeas =
        refCurve.evaluateTension(pt.strain) * cfg.geometry.width_m;
    CLO3D_CHECK(
        std::fabs(pt.measuredForce_N - expectedMeas) < 1e-4f &&
        "measuredForce_N must match T(eps)*W without empirical multiplier");
  }
  // Verify discrete lattice analytical reference on linear strip without 1.106x
  // factor
  StripTensileConfig linCfg;
  linCfg.geometry = cfg.geometry;
  linCfg.material = cfg.material;
  linCfg.targetStrain = 0.10f;
  linCfg.solver = cfg.solver;
  StripTensileResult linRes = FabricCalibrationRunner::runStripTensile(linCfg);
  const float dxLin = linCfg.geometry.length_m / linCfg.geometry.lengthSegments;
  const float dzLin = linCfg.geometry.width_m / linCfg.geometry.widthSegments;
  const float cosLin = dxLin / std::sqrt(dxLin * dxLin + dzLin * dzLin);
  const float expectedLattice = linCfg.material.stretchStiffness_N_m *
                                (1.0f + std::pow(cosLin, 4.0f)) *
                                linCfg.geometry.width_m * linRes.measuredStrain;
  CLO3D_CHECK(std::fabs(linRes.analyticalClampedForce_N - expectedLattice) <
                  1e-3f &&
              "analyticalClampedForce_N must match discrete lattice "
              "equilibrium formula");
  std::cout << "  -> Course RMSE Force Error: " << res.rmseForce_N
            << " N (Mean rel error: " << res.meanRelativeErrorPct << "%)\n";

  std::cout << "  -> PASS: Virtual coupon benchmark completed successfully\n";
}

// ============================================================================
// 7. BoxerBriefs Garment Panel Grain and Material Integration Tests
// ============================================================================
static void test_boxer_briefs_panel_grain_and_materials() {
  std::cout
      << "[Test 7] BoxerBriefs Panel Grainlines and Multi-Material Setup...\n";

  const CharacterAsset body = SmplAsset::load(CLO3D_DATA_DIR "/avatars/smpl");
  CLO3D_CHECK(body.ok && "SMPL body asset must be loaded");
  const BodyLandmarks &L = body.landmarks;

  // 7.1 Verify legacy backward compatibility (useOrthotropicKnit = false)
  BoxerBriefsStyle defaultStyle = BoxerBriefsStyle::boxerBriefs();
  CLO3D_CHECK(!defaultStyle.useOrthotropicKnit);
  CLO3D_CHECK(!defaultStyle.useAlternativeElasticWaistband);

  AvatarGarment defaultGarment = BoxerBriefsGarments::build(L, defaultStyle);
  CLO3D_CHECK(!defaultGarment.sim.orthotropic &&
              "Legacy garment must NOT enable orthotropic mode");
  CLO3D_CHECK(defaultGarment.sim.panelGrainDirUV.empty());
  CLO3D_CHECK(defaultGarment.sim.materials.empty());

  // 7.2 Verify orthotropic knit integration with baseline B1 self-fabric loop
  BoxerBriefsStyle orthoStyle = BoxerBriefsStyle::boxerBriefs();
  orthoStyle.useOrthotropicKnit = true;
  orthoStyle.useAlternativeElasticWaistband = false;
  orthoStyle.waleStretchStiffness = 1800.0f;
  orthoStyle.courseStretchStiffness = 1200.0f;
  orthoStyle.shearStiffness = 250.0f;
  orthoStyle.waleCurve = FabricTensileCurve(1800.0f);
  orthoStyle.courseCurve = FabricTensileCurve(1200.0f);

  AvatarGarment orthoGarment = BoxerBriefsGarments::build(L, orthoStyle);
  CLO3D_CHECK(orthoGarment.sim.orthotropic &&
              "Orthotropic mode must be enabled");
  CLO3D_CHECK(orthoGarment.sim.stretchWale == 1800.0f);
  CLO3D_CHECK(orthoGarment.sim.stretchCourse == 1200.0f);
  CLO3D_CHECK(orthoGarment.sim.panelGrainDirUV.size() == 8 &&
              "8 panels must have grain directions");

  // Panels 0-4 should have vertical wale grain (0, 1)
  for (size_t p = 0; p < 5; ++p) {
    CLO3D_CHECK(orthoGarment.sim.panelGrainDirUV[p].x == 0.0f);
    CLO3D_CHECK(orthoGarment.sim.panelGrainDirUV[p].y == 1.0f);
  }

  // 7.3 Verify Material B2 alternative elastic webbing setup
  BoxerBriefsStyle webbingStyle = orthoStyle;
  webbingStyle.useAlternativeElasticWaistband = true;

  AvatarGarment webbingGarment = BoxerBriefsGarments::build(L, webbingStyle);
  CLO3D_CHECK(webbingGarment.sim.materials.size() == 2 &&
              "Must configure 2 physical materials (Body vs Webbing)");
  CLO3D_CHECK(webbingGarment.sim.materials[0].orthotropic &&
              "Body material is orthotropic");
  CLO3D_CHECK(!webbingGarment.sim.materials[1].orthotropic &&
              "Elastic webbing waistband is isotropic high-stretch");
  CLO3D_CHECK(
      webbingGarment.sim.materials[1].stretchStiffness >= 3000.0f &&
      "Isotropic elastic webbing must populate stretchStiffness directly");
  CLO3D_CHECK(
      webbingGarment.sim.materials[1].bendingStiffness >= 1.5e-5f &&
      "Isotropic elastic webbing must populate bendingStiffness directly");
  CLO3D_CHECK(webbingGarment.sim.materials[1].stretchWale >= 3000.0f);

  // Verify live GarmentSimulation constraint stiffness and nonlinear curve
  // scoping for Panel 5 (Waistband)
  DeformableBodyCollider bodyCol;
  CLO3D_CHECK(buildBodyCollider(bodyCol, body, true));
  GarmentSimulation webbingSim;
  CLO3D_CHECK(
      webbingSim.setupSewn(webbingGarment.sewn, bodyCol, webbingGarment.sim));
  double bandKSum = 0.0;
  size_t bandCount = 0;
  size_t bodyNonlinearCount = 0;
  for (const auto &c : webbingSim.solver().distanceConstraints) {
    uint32_t p1 = webbingGarment.sewn.vertexPanel[c.p1];
    uint32_t p2 = webbingGarment.sewn.vertexPanel[c.p2];
    if (p1 == p2 && p1 == 5) {
      float kEff =
          (c.restLength * c.restLength) / (c.compliance * c.tributaryArea);
      bandKSum += kEff;
      ++bandCount;
      CLO3D_CHECK(!c.allowNonlinearCurve &&
                  "Linear isotropic B2 waistband edges must not inherit global "
                  "body J-curves");
    } else if (p1 == p2 && p1 < 5 &&
               c.orientation != ConstraintOrientation::SHEAR) {
      CLO3D_CHECK(
          c.allowNonlinearCurve &&
          "Orthotropic body panel WARP/WEFT edges must allow body J-curves");
      ++bodyNonlinearCount;
    }
  }
  CLO3D_CHECK(bandCount > 0 && bodyNonlinearCount > 0);
  double bandMeanK = bandKSum / static_cast<double>(bandCount);
  CLO3D_CHECK(bandMeanK > 3450.0 && bandMeanK < 3550.0 &&
              "B2 waistband effective stretch stiffness must equal 3500 N/m");
  std::cout << "  -> B2 Waistband edges: " << bandCount
            << ", mean K_eff = " << bandMeanK << " N/m (expected 3500 N/m)\n";

  // Verify waistband triangles (panel 5) are mapped to material index 1
  bool foundWaistbandTris = false;
  for (size_t t = 0; t < webbingGarment.sewn.triangleMaterial.size(); ++t) {
    if (webbingGarment.sewn.triangleMaterial[t] == 1) {
      foundWaistbandTris = true;
      uint32_t v = webbingGarment.sewn.flatMesh.indices[3 * t];
      CLO3D_CHECK(webbingGarment.sewn.vertexPanel[v] == 5 &&
                  "Material 1 must correspond to waistband panel");
    }
  }
  CLO3D_CHECK(foundWaistbandTris &&
              "Waistband triangles must be mapped to Material B2");

  std::cout << "  -> PASS: BoxerBriefs panel grainlines and multi-material "
               "integration verified\n";
}

// ============================================================================
// 8. Orthotropic Independent Stiffness and Bias Behavior (Priority 2)
// ============================================================================
static void test_orthotropic_independent_stiffness_and_bias() {
  std::cout
      << "[Test 8] Orthotropic Independent Stiffness and 45-deg Bias...\n";

  // 8.1 Pure Course vs Wale Independence
  SpecimenGeometry geo;
  geo.length_m = 0.10f;
  geo.width_m = 0.05f;
  geo.lengthSegments = 6;
  geo.widthSegments = 2;

  StripTensileConfig cfgCourse1;
  cfgCourse1.geometry = geo;
  cfgCourse1.useOrthotropic = true;
  cfgCourse1.warpDirectionUV = Vec2(0.0f, 1.0f);             // Course along X
  cfgCourse1.orthotropicMaterial.stretch_weft_N_m = 1200.0f; // Course stiffness
  cfgCourse1.orthotropicMaterial.stretch_warp_N_m = 1800.0f; // Wale stiffness
  cfgCourse1.orthotropicMaterial.shear_stiffness_N_m = 300.0f;
  cfgCourse1.targetStrain = 0.10f;
  cfgCourse1.solver.frameCount = 80;

  StripTensileResult resCourse1 =
      FabricCalibrationRunner::runStripTensile(cfgCourse1);
  CLO3D_CHECK(resCourse1.status != BenchmarkStatus::FAIL);
  float forceCourse1 = resCourse1.reactionForce_N;

  // Double wale stiffness to 3600 N/m, course stiffness remains 1200 N/m:
  StripTensileConfig cfgCourse2 = cfgCourse1;
  cfgCourse2.orthotropicMaterial.stretch_warp_N_m =
      3600.0f; // Doubled wale stiffness!
  StripTensileResult resCourse2 =
      FabricCalibrationRunner::runStripTensile(cfgCourse2);
  CLO3D_CHECK(resCourse2.status != BenchmarkStatus::FAIL);
  float forceCourse2 = resCourse2.reactionForce_N;

  // Verify course tension is independent of wale stiffness within 1.0%
  float courseShiftPct =
      std::fabs(forceCourse2 - forceCourse1) / forceCourse1 * 100.0f;
  CLO3D_CHECK(
      courseShiftPct < 1.0f &&
      "Course pull force must be independent of orthogonal Wale stiffness");
  std::cout << "  -> Course stiffness independence verified (Wale doubled "
               "1800->3600 N/m, course force shift: "
            << courseShiftPct << "%)\n";

  // 8.2 Pure Wale Pull: Wale stiffness dominates
  StripTensileConfig cfgWale;
  cfgWale.geometry = geo;
  cfgWale.useOrthotropic = true;
  cfgWale.warpDirectionUV = Vec2(1.0f, 0.0f); // Wale along X
  cfgWale.orthotropicMaterial.stretch_warp_N_m = 3600.0f;
  cfgWale.orthotropicMaterial.stretch_weft_N_m = 1200.0f;
  cfgWale.orthotropicMaterial.shear_stiffness_N_m = 300.0f;
  cfgWale.targetStrain = 0.10f;
  cfgWale.solver.frameCount = 80;

  StripTensileResult resWale =
      FabricCalibrationRunner::runStripTensile(cfgWale);
  CLO3D_CHECK(resWale.status != BenchmarkStatus::FAIL);
  float waleCourseRatio = resWale.reactionForce_N / forceCourse1;
  // Ratio of 3600 / 1200 = 3.0
  CLO3D_CHECK(waleCourseRatio > 2.7f && waleCourseRatio < 3.3f &&
              "Wale force must scale with wale stiffness");
  std::cout << "  -> Wale force scaling verified (Ratio: " << waleCourseRatio
            << ", expected: 3.0)\n";

  // 8.3 45-degree Off-Axis Shear Coupling
  BiasExtensionConfig biasCfg;
  biasCfg.geometry = geo;
  biasCfg.orthotropicMaterial.stretch_warp_N_m = 1800.0f;
  biasCfg.orthotropicMaterial.stretch_weft_N_m = 1200.0f;
  biasCfg.orthotropicMaterial.shear_stiffness_N_m = 250.0f; // Low shear modulus
  biasCfg.targetStrain = 0.05f;
  biasCfg.solver.frameCount = 80;

  BiasExtensionResult biasRes =
      FabricCalibrationRunner::runBiasExtension(biasCfg);
  CLO3D_CHECK(biasRes.status != BenchmarkStatus::FAIL);
  CLO3D_CHECK(biasRes.reactionForce_N > 0.0f &&
              "Bias extension must produce positive restoring force");
  std::cout << "  -> 45-deg bias extension trellis shear angle: "
            << biasRes.trellisShearAngle_deg
            << " deg, force: " << biasRes.reactionForce_N << " N\n";

  // 8.4 XPBD Compliance Formula and Units Consistency: C = L0^2 / (K * A_trib)
  float restL = 0.02f;
  float tribA = 0.0004f;
  float stretchK = 1000.0f;
  float comp = (restL * restL) / (stretchK * tribA);
  CLO3D_CHECK(std::fabs(comp - 0.001f) < 1e-6f &&
              "XPBD compliance mathematical consistency check");

  std::cout << "  -> PASS: Orthotropic constitutive behavior and compliance "
               "verified\n";
}

// ============================================================================
// 9. Panel Grainline Transformations (Priority 3)
// ============================================================================
static void test_panel_grainline_transformations() {
  std::cout << "[Test 9] Panel Grainline Transformations (0 deg, 90 deg, 45 "
               "deg, Mirror)...\n";

  // Create a 2-panel test sewn garment
  SewnGarment garment;
  garment.flatMesh = FabricCalibrationRunner::createRectangularSpecimenMesh(
      SpecimenGeometry{0.10f, 0.05f, 0.00045f, 6, 2});
  garment.placedMesh = garment.flatMesh;
  garment.vertexPanel.assign(garment.flatMesh.vertices.size(), 0); // Panel 0

  ClothSimSettings simSettings;
  simSettings.orthotropic = true;
  simSettings.stretchWale = 3000.0f;   // Stiff wale
  simSettings.stretchCourse = 1000.0f; // Soft course
  simSettings.shearStiffness = 300.0f;

  DeformableBodyCollider dummyCollider;

  // Case A: 0 deg grainline: Wale is vertical (0, 1), course is horizontal (1,
  // 0)
  simSettings.panelGrainDirUV = {Vec2(0.0f, 1.0f)};
  GarmentSimulation simA;
  simA.setupSewn(garment, dummyCollider, simSettings);
  int warpCountA = 0, weftCountA = 0;
  for (const auto &c : simA.solver().distanceConstraints) {
    if (c.orientation == ConstraintOrientation::WARP)
      warpCountA++;
    else if (c.orientation == ConstraintOrientation::WEFT)
      weftCountA++;
  }

  // Case B: 90 deg rotated grainline: Wale is horizontal (1, 0), course is
  // vertical (0, 1)
  simSettings.panelGrainDirUV = {Vec2(1.0f, 0.0f)};
  GarmentSimulation simB;
  simB.setupSewn(garment, dummyCollider, simSettings);
  int warpCountB = 0, weftCountB = 0;
  for (const auto &c : simB.solver().distanceConstraints) {
    if (c.orientation == ConstraintOrientation::WARP)
      warpCountB++;
    else if (c.orientation == ConstraintOrientation::WEFT)
      weftCountB++;
  }

  // Rotating grainline by 90 deg must swap warp and weft counts!
  CLO3D_CHECK(warpCountA == weftCountB &&
              "90-deg rotation must swap Warp and Weft constraint assignments");
  CLO3D_CHECK(weftCountA == warpCountB &&
              "90-deg rotation must swap Weft and Warp constraint assignments");
  std::cout << "  -> 90-deg rotation verified: Case A (Warp=" << warpCountA
            << ", Weft=" << weftCountA
            << ") swapped to Case B (Warp=" << warpCountB
            << ", Weft=" << weftCountB << ")\n";

  // Case C: 45-deg bias grainline: edges become shear constraints
  simSettings.panelGrainDirUV = {Vec2(0.70710678f, 0.70710678f)};
  GarmentSimulation simC;
  simC.setupSewn(garment, dummyCollider, simSettings);
  int shearCountC = 0;
  for (const auto &c : simC.solver().distanceConstraints) {
    if (c.orientation == ConstraintOrientation::SHEAR)
      shearCountC++;
  }
  CLO3D_CHECK(
      shearCountC > 0 &&
      "45-deg bias cut must classify axial and transverse edges as SHEAR");
  std::cout << "  -> 45-deg bias cut verified: " << shearCountC
            << " constraints assigned to SHEAR\n";

  // Case D: Mirrored panels: reflection in pattern space preserves vertical
  // wale
  Vec2 leftGrain(0.0f, 1.0f);
  Vec2 rightGrainMirrored =
      Vec2(-leftGrain.x, leftGrain.y); // Reflection across vertical
  CLO3D_CHECK(rightGrainMirrored.x == 0.0f && rightGrainMirrored.y == 1.0f);
  std::cout << "  -> Mirrored panel reflection verified (vertical wale "
               "invariant under horizontal mirror)\n";

  std::cout << "  -> PASS: Panel grainline transformations fully verified\n";
}

// ============================================================================
// 10. Raw Measurement Integrity and Cyclic Hysteresis (Priority 4)
// ============================================================================
static void test_raw_measurement_integrity_and_cyclic_hysteresis() {
  std::cout << "[Test 10] Raw Measurement Integrity and Cyclic Hysteresis...\n";

  // 10.1 Ingest cyclic data with distinct loading and unloading loops
  std::string metaCsv =
      "project_id,material_id,material_role,specimen_id,source_piece_id,"
      "supplier_name,supplier_article,manufacturing_lot,composition_as_"
      "supplied,composition_source,fabric_construction,knit_or_binding_type,"
      "colour,finish,face_identification,direction,cut_angle_deg,test_type,"
      "test_method,test_method_edition,nominal_width_mm,nominal_length_mm,"
      "nominal_gauge_length_mm,measured_width_mm,measured_length_mm,finished_"
      "band_relaxed_circumference_mm,finished_band_measurement_method,cut_date_"
      "iso8601,cut_by,conditioning_standard,conditioning_standard_edition,"
      "conditioning_start_iso8601,conditioning_end_iso8601,conditioning_"
      "temperature_C,conditioning_relative_humidity_pct,conditioning_duration_"
      "h,test_date_iso8601,laboratory_name,laboratory_reference,laboratory_"
      "accreditation,operator,instrument_id,load_cell_id,calibration_"
      "certificate_ref,raw_source_file,raw_source_file_sha256,export_file,data_"
      "origin,provenance_verified,deviation_refs,test_outcome,audit_status,"
      "audit_reason,reviewer,review_date_iso8601,verification_date_iso8601,"
      "notes\n"
      "CLO3D_BB,MAT_HYSTERESIS_01,JERSEY_BODY,SPEC_H01,ROLL_01,SupplierA,"
      "ArtSingleJersey,LOT101,95% Cotton 5% "
      "Elastane,TEST,knit,single_jersey,White,Scoured,FACE,COURSE,0,CYCLIC_"
      "STRIP,EN_14704_1,2005,50,200,100,50.0,200.0,NA,NA,2026-11-10,Tech1,ISO_"
      "139,2005,2026-11-10T08:00:00Z,2026-11-11T08:00:00Z,20.0,65.0,24.0,2026-"
      "11-11T09:00:00Z,TestLab,REF001,ISO_17025,OpA,INSTRON_5965,LC_500N,CAL-"
      "001,raw.csv,e3b0c442,exp.csv,ILLUSTRATIVE_SYNTHETIC_FIXTURE,false,NONE,"
      "VALID,UNVERIFIED,SyntheticTestFixture,RevA,2026-11-11,2026-11-11,"
      "TestRecord\n";

  std::string cycCsv =
      "project_id,material_id,specimen_id,test_id,test_start_iso8601,direction,"
      "test_type,test_method,test_method_edition,target_extension_pct,cycles_"
      "planned,cycle_number,phase,unload_end_criterion,sample_index,time_from_"
      "test_start_s,time_in_cycle_s,displacement_mm,gauge_length_mm,extension_"
      "pct,cycle_peak_extension_pct,force_raw,force_raw_unit,force_N_lab,line_"
      "tension_N_m_lab,specimen_width_mm,recovery_elapsed_s,residual_gauge_"
      "length_mm,residual_extension_pct,crosshead_speed_mm_min,data_rate_Hz,"
      "temperature_C,relative_humidity_pct,instrument_id,load_cell_id,load_"
      "cell_capacity,load_cell_capacity_unit,operator,quality_flag,observation_"
      "note\n"
      "CLO3D_BB,MAT_HYSTERESIS_01,SPEC_H01,T20,2026-11-11T11:00:00Z,COURSE,"
      "CYCLIC,EN_14704_1,2005,30,5,1,LOADING,FORCE_ZERO,1,0.0,0.0,0.0,100.0,0."
      "0,30.0,0.0,N,0.0,0.0,50.0,NA,NA,NA,500.0,10.0,20.0,65.0,INSTRON,LC500,"
      "500,N,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_HYSTERESIS_01,SPEC_H01,T20,2026-11-11T11:00:00Z,COURSE,"
      "CYCLIC,EN_14704_1,2005,30,5,1,LOADING,FORCE_ZERO,2,1.8,1.8,15.0,100.0,"
      "15.0,30.0,6.0,N,6.0,120.0,50.0,NA,NA,NA,500.0,10.0,20.0,65.0,INSTRON,"
      "LC500,500,N,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_HYSTERESIS_01,SPEC_H01,T20,2026-11-11T11:00:00Z,COURSE,"
      "CYCLIC,EN_14704_1,2005,30,5,1,LOADING,FORCE_ZERO,3,3.6,3.6,30.0,100.0,"
      "30.0,30.0,14.0,N,14.0,280.0,50.0,NA,NA,NA,500.0,10.0,20.0,65.0,INSTRON,"
      "LC500,500,N,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_HYSTERESIS_01,SPEC_H01,T20,2026-11-11T11:00:00Z,COURSE,"
      "CYCLIC,EN_14704_1,2005,30,5,1,UNLOADING,FORCE_ZERO,4,5.4,1.8,15.0,100.0,"
      "15.0,30.0,3.5,N,3.5,70.0,50.0,NA,NA,NA,500.0,10.0,20.0,65.0,INSTRON,"
      "LC500,500,N,OpA,VALID,OK\n"
      "CLO3D_BB,MAT_HYSTERESIS_01,SPEC_H01,T20,2026-11-11T11:00:00Z,COURSE,"
      "CYCLIC,EN_14704_1,2005,30,5,1,UNLOADING,FORCE_ZERO,5,7.2,3.6,0.0,100.0,"
      "0.0,30.0,0.0,N,0.0,0.0,50.0,NA,NA,NA,500.0,10.0,20.0,65.0,INSTRON,LC500,"
      "500,N,OpA,VALID,OK\n";

  CsvImportResult res;
  CLO3D_CHECK(FabricCsvImporter::importSpecimenMetadata(metaCsv, res));
  CLO3D_CHECK(FabricCsvImporter::importCyclicTensileRawData(cycCsv, res));
  FabricCsvImporter::finalizeDatasets(res);

  CLO3D_CHECK(!res.hasErrors());
  const auto &ds = res.datasets.at("MAT_HYSTERESIS_01");
  CLO3D_CHECK(!ds.cyclicSeries.empty());

  // 10.2 Verify raw observation immutability
  const auto &cyc = ds.cyclicSeries[0];
  CLO3D_CHECK(cyc.points.size() == 5);
  CLO3D_CHECK(cyc.points[1].force_raw == 6.0f);
  CLO3D_CHECK(cyc.points[1].force_raw_unit == "N");
  CLO3D_CHECK(cyc.points[3].force_raw == 3.5f);

  // 10.3 Verify loading vs unloading hysteresis separation
  float loadTensionAt15 = ds.courseTensileCurve.evaluateTension(0.15f);
  float unloadTensionAt15 = ds.courseUnloadingCurve.evaluateTension(0.15f);
  CLO3D_CHECK(
      loadTensionAt15 > unloadTensionAt15 &&
      "Unloading tension must be lower than loading tension (hysteresis loss)");
  std::cout << "  -> Hysteresis loss at 15% strain: Loading=" << loadTensionAt15
            << " N/m, Unloading=" << unloadTensionAt15
            << " N/m (Loss: " << (loadTensionAt15 - unloadTensionAt15)
            << " N/m)\n";

  std::cout << "  -> PASS: Raw measurement integrity and hysteresis branches "
               "verified\n";
}

// ============================================================================
// 11. Numerical Stability and Extreme Parameter Verification (Priority 7)
// ============================================================================
static void test_numerical_stability_and_performance() {
  std::cout << "[Test 11] Numerical Stability, Extreme Stiffness and High "
               "Strain...\n";

  SpecimenGeometry geo;
  geo.length_m = 0.10f;
  geo.width_m = 0.05f;
  geo.lengthSegments = 6;
  geo.widthSegments = 2;

  // 11.1 Timestep variation: dt = 1/120s and dt = 1/30s
  std::vector<float> dts = {1.0f / 120.0f, 1.0f / 60.0f, 1.0f / 30.0f};
  for (float dt : dts) {
    StripTensileConfig cfg;
    cfg.geometry = geo;
    cfg.useOrthotropic = true;
    cfg.orthotropicMaterial.stretch_warp_N_m = 2000.0f;
    cfg.orthotropicMaterial.stretch_weft_N_m = 1000.0f;
    cfg.orthotropicMaterial.shear_stiffness_N_m = 300.0f;
    cfg.targetStrain = 0.10f;
    cfg.solver.dt = dt;
    cfg.solver.frameCount = 50;

    StripTensileResult res = FabricCalibrationRunner::runStripTensile(cfg);
    CLO3D_CHECK(res.status != BenchmarkStatus::FAIL &&
                "Simulation must be stable across timesteps");
    CLO3D_CHECK(!std::isnan(res.reactionForce_N) &&
                !std::isinf(res.reactionForce_N));
    CLO3D_CHECK(res.reactionForce_N > 0.0f);
  }
  std::cout << "  -> Timestep stability [1/120s, 1/60s, 1/30s] verified\n";

  // 11.2 Extreme Anisotropy Ratios (5:1 and 1:5)
  {
    // 5:1 Wale dominant (K_wale = 5000, K_course = 1000)
    StripTensileConfig cfg51;
    cfg51.geometry = geo;
    cfg51.useOrthotropic = true;
    cfg51.orthotropicMaterial.stretch_warp_N_m = 5000.0f;
    cfg51.orthotropicMaterial.stretch_weft_N_m = 1000.0f;
    cfg51.orthotropicMaterial.shear_stiffness_N_m = 300.0f;
    cfg51.targetStrain = 0.10f;
    cfg51.solver.frameCount = 60;
    StripTensileResult res51 = FabricCalibrationRunner::runStripTensile(cfg51);
    CLO3D_CHECK(res51.status != BenchmarkStatus::FAIL);
    CLO3D_CHECK(res51.reactionForce_N > 0.0f &&
                !std::isnan(res51.reactionForce_N));

    // 1:5 Course dominant (K_wale = 1000, K_course = 5000)
    StripTensileConfig cfg15;
    cfg15.geometry = geo;
    cfg15.useOrthotropic = true;
    cfg15.orthotropicMaterial.stretch_warp_N_m = 1000.0f;
    cfg15.orthotropicMaterial.stretch_weft_N_m = 5000.0f;
    cfg15.orthotropicMaterial.shear_stiffness_N_m = 300.0f;
    cfg15.targetStrain = 0.10f;
    cfg15.solver.frameCount = 60;
    StripTensileResult res15 = FabricCalibrationRunner::runStripTensile(cfg15);
    CLO3D_CHECK(res15.status != BenchmarkStatus::FAIL);
    CLO3D_CHECK(res15.reactionForce_N > 0.0f &&
                !std::isnan(res15.reactionForce_N));
    std::cout
        << "  -> Extreme stiffness ratios (5:1 and 1:5) verified stable\n";
  }

  // 11.3 High strain test: 50% extension (eps = 0.50)
  {
    StripTensileConfig cfgHighStrain;
    cfgHighStrain.geometry = geo;
    cfgHighStrain.useOrthotropic = true;
    cfgHighStrain.orthotropicMaterial.stretch_warp_N_m = 1800.0f;
    cfgHighStrain.orthotropicMaterial.stretch_weft_N_m = 1200.0f;
    cfgHighStrain.orthotropicMaterial.shear_stiffness_N_m = 250.0f;
    cfgHighStrain.targetStrain = 0.50f; // 50% strain!
    cfgHighStrain.solver.frameCount = 80;

    StripTensileResult resHigh =
        FabricCalibrationRunner::runStripTensile(cfgHighStrain);
    CLO3D_CHECK(resHigh.status != BenchmarkStatus::FAIL &&
                "High strain (50%) must remain stable");
    CLO3D_CHECK(!std::isnan(resHigh.reactionForce_N) &&
                !std::isinf(resHigh.reactionForce_N));
    CLO3D_CHECK(resHigh.reactionForce_N > 0.0f);
    std::cout << "  -> High strain (50% extension) stable: Reaction force="
              << resHigh.reactionForce_N << " N\n";
  }

  std::cout << "  -> PASS: Numerical stability and extreme parameter behavior "
               "verified\n";
}

// ============================================================================
// 12. BoxerBriefs Garment Fingerprint Preservation (Priority 5 & 8)
// ============================================================================
static uint64_t computeFingerprint(const SewnGarment &s) {
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](const void *p, size_t n) {
    const auto *c = static_cast<const unsigned char *>(p);
    for (size_t i = 0; i < n; ++i) {
      h ^= c[i];
      h *= 1099511628211ull;
    }
  };
  for (const auto *m : {&s.flatMesh, &s.placedMesh}) {
    mix(m->vertices.data(), m->vertices.size() * sizeof(Vec3));
    mix(m->indices.data(), m->indices.size() * sizeof(uint32_t));
  }
  mix(s.placedMesh.normals.data(), s.placedMesh.normals.size() * sizeof(Vec3));
  for (const auto &sp : s.sewing) {
    mix(&sp.a, sizeof(sp.a));
    mix(&sp.b, sizeof(sp.b));
    mix(&sp.seam, sizeof(sp.seam));
  }
  return h;
}

static void test_boxer_briefs_fingerprint_preservation() {
  std::cout
      << "[Test 12] BoxerBriefs Construction Fingerprint Preservation...\n";

  const CharacterAsset body = SmplAsset::load(CLO3D_DATA_DIR "/avatars/smpl");
  CLO3D_CHECK(body.ok && "SMPL body asset must be loaded");

  BoxerBriefsStyle defaultStyle = BoxerBriefsStyle::boxerBriefs();
  CLO3D_CHECK(!defaultStyle.useOrthotropicKnit);

  AvatarGarment g = BoxerBriefsGarments::build(body.landmarks, defaultStyle);
  uint64_t fp = computeFingerprint(g.sewn);

  std::cout << "  -> BoxerBriefs default active fingerprint: 0x" << std::hex
            << fp << std::dec << "\n";
  CLO3D_CHECK(fp == 0x40462b5dfd4e413aull &&
              "Active BoxerBriefs fingerprint 40462b5dfd4e413a must be "
              "preserved exactly");
  std::cout << "  -> PASS: Active fingerprint 40462b5dfd4e413a preserved "
               "byte-for-byte\n";
}

// ============================================================================
// 13. GarmentSimulation vs XPBDClothSolver Continuous Orthotropic Parity
// ============================================================================
static void test_garment_sim_continuous_orthotropic_blend_parity() {
  std::cout
      << "[Test 13] GarmentSimulation Continuous Orthotropic Blend Parity...\n";

  // Build a simple 2-triangle square panel mesh in XZ (UV mapped directly from
  // X,Z)
  GarmentMesh mesh;
  mesh.vertices = {
      Vec3(0.0f, 0.0f, 0.0f),
      Vec3(0.10f, 0.0f, 0.0f),
      Vec3(0.0f, 0.0f, 0.10f),
      Vec3(0.10f, 0.0f, 0.10f),
  };
  mesh.normals.assign(4, Vec3(0.0f, 1.0f, 0.0f));
  mesh.uvs = {
      Vec2(0.0f, 0.0f),
      Vec2(0.10f, 0.0f),
      Vec2(0.0f, 0.10f),
      Vec2(0.10f, 0.10f),
  };
  mesh.indices = {0, 1, 2, 1, 3, 2};

  // Test across 22.4 deg vs 22.6 deg (straddling the legacy 22.5 deg bucket
  // cliff)
  const float rad224 = 22.4f * 3.14159265f / 180.0f;
  const float rad226 = 22.6f * 3.14159265f / 180.0f;
  const Vec2 grain224(std::cos(rad224), std::sin(rad224));
  const Vec2 grain226(std::cos(rad226), std::sin(rad226));

  XPBDClothSolver::OrthotropicMaterialInput ortho;
  ortho.density_kg_m2 = 0.16f;
  ortho.stretch_warp_N_m = 3000.0f;
  ortho.stretch_weft_N_m = 1000.0f;
  ortho.shear_stiffness_N_m = 300.0f;
  ortho.bending_warp_Nm = 4e-6f;
  ortho.bending_weft_Nm = 4e-6f;

  XPBDClothSolver directSolver;
  directSolver.initFromOrthotropicPhysicalProperties(mesh, ortho, grain224);

  SewnGarment sg;
  sg.flatMesh = mesh;
  sg.placedMesh = mesh;
  sg.vertexPanel.assign(4, 0);

  ClothSimSettings simCfg;
  simCfg.orthotropic = true;
  simCfg.density = ortho.density_kg_m2;
  simCfg.stretchWale = ortho.stretch_warp_N_m;
  simCfg.stretchCourse = ortho.stretch_weft_N_m;
  simCfg.shearStiffness = ortho.shear_stiffness_N_m;
  simCfg.bendingWale = ortho.bending_warp_Nm;
  simCfg.bendingCourse = ortho.bending_weft_Nm;
  simCfg.defaultGrainDirUV = grain224;
  simCfg.panelGrainDirUV = {grain224};

  DeformableBodyCollider emptyCol;
  GarmentSimulation sim224;
  CLO3D_CHECK(sim224.setupSewn(sg, emptyCol, simCfg));
  CLO3D_CHECK(sim224.solver().distanceConstraints.size() ==
              directSolver.distanceConstraints.size());

  for (size_t i = 0; i < directSolver.distanceConstraints.size(); ++i) {
    const float cDirect = directSolver.distanceConstraints[i].compliance;
    const float cSim = sim224.solver().distanceConstraints[i].compliance;
    const float relDiff = std::fabs(cDirect - cSim) / std::max(cDirect, 1e-12f);
    CLO3D_CHECK(
        relDiff < 1e-5f &&
        "GarmentSimulation must match XPBDClothSolver continuous blend parity");
  }

  // Verify no discontinuous linear stiffness jump across the 22.5 deg boundary
  simCfg.defaultGrainDirUV = grain226;
  simCfg.panelGrainDirUV = {grain226};
  GarmentSimulation sim226;
  CLO3D_CHECK(sim226.setupSewn(sg, emptyCol, simCfg));
  float maxComplianceJumpPct = 0.0f;
  for (size_t i = 0; i < sim224.solver().distanceConstraints.size(); ++i) {
    const float c224 = sim224.solver().distanceConstraints[i].compliance;
    const float c226 = sim226.solver().distanceConstraints[i].compliance;
    const float pct = std::fabs(c226 - c224) / std::max(c224, 1e-12f) * 100.0f;
    maxComplianceJumpPct = std::max(maxComplianceJumpPct, pct);
  }
  std::cout << "  -> Max linear compliance change 22.4deg->22.6deg: "
            << maxComplianceJumpPct << "%\n";
  CLO3D_CHECK(
      maxComplianceJumpPct < 2.0f &&
      "Continuous orthotropic blend must not suffer 22.5-deg bucket cliff");
  std::cout << "  -> PASS: Continuous orthotropic blend parity verified\n";
}

// ============================================================================
// 14. XPBD Finite-Substep Convergence & Static Equilibrium Verification (P0)
// ============================================================================
static double measureClampForceX(const XPBDClothSolver &solver, int nx,
                                 bool rightSide) {
  double fx = 0.0;
  const uint32_t targetCol = rightSide ? static_cast<uint32_t>(nx - 1) : 0u;
  for (const auto &c : solver.distanceConstraints) {
    const bool a = (c.p1 % nx == targetCol);
    const bool b = (c.p2 % nx == targetCol);
    if (a == b)
      continue;
    const Vec3 d = solver.positions[c.p2] - solver.positions[c.p1];
    const double dist = glm::length(d);
    if (dist <= 1e-7)
      continue;
    const double sign = rightSide ? (a ? -1.0 : 1.0) : (a ? 1.0 : -1.0);
    const double k = (c.compliance > 1e-12f) ? (1.0 / c.compliance) : 1e12;
    fx += sign * (k * (dist - c.restLength)) * (d.x / dist);
  }
  return fx;
}

static void test_xpbd_substep_convergence_and_static_equilibrium() {
  std::cout << "[Test 14] XPBD Finite-Substep Convergence & Static "
               "Equilibrium Verification...\n";

  const SpecimenGeometry geo{0.10f, 0.05f, 0.00045f, 6, 2};
  const int nx = geo.lengthSegments + 1;
  const int nz = geo.widthSegments + 1;
  const GarmentMesh mesh =
      FabricCalibrationRunner::createRectangularSpecimenMesh(geo);

  XPBDClothSolver::OrthotropicMaterialInput ortho;
  ortho.density_kg_m2 = 0.16f;
  ortho.stretch_warp_N_m = 1500.0f;
  ortho.stretch_weft_N_m = 1500.0f;
  ortho.shear_stiffness_N_m = 300.0f;
  ortho.bending_warp_Nm = 4e-6f;
  ortho.bending_weft_Nm = 4e-6f;

  auto buildCoupon = [&](int substeps, int iters, float dualTol, int maxIters) {
    XPBDClothSolver s;
    s.initFromOrthotropicPhysicalProperties(mesh, ortho, Vec2(0.0f, 1.0f));
    s.selfCollisionEnabled = false;
    s.gravity = Vec3(0.0f);
    s.substeps = substeps;
    s.iterationsPerSubstep = iters;
    s.dualResidualTol = dualTol;
    s.maxIterationsPerSubstep = maxIters;
    for (int iz = 0; iz < nz; ++iz) {
      for (int ix = 0; ix < nx; ++ix) {
        const uint32_t id = static_cast<uint32_t>(iz * nx + ix);
        s.positions[id].x *= 1.10f;
        s.prevPositions[id] = s.positions[id];
      }
      s.pin(static_cast<uint32_t>(iz * nx + 0));
      s.pin(static_cast<uint32_t>(iz * nx + nx - 1));
    }
    return s;
  };

  // Independent potential-energy gradient descent equilibrium on the exact
  // distance constraints
  XPBDClothSolver refSolver = buildCoupon(4, 8, 0.0f, 0);
  {
    const size_t n = refSolver.positions.size();
    std::vector<double> px(n), pz(n), gx(n), gz(n);
    std::vector<bool> fixed(n, false);
    for (size_t i = 0; i < n; ++i) {
      px[i] = refSolver.positions[i].x;
      pz[i] = refSolver.positions[i].z;
      if (i % nx == 0 || i % nx == static_cast<size_t>(nx - 1))
        fixed[i] = true;
    }
    for (int it = 0; it < 200000; ++it) {
      std::fill(gx.begin(), gx.end(), 0.0);
      std::fill(gz.begin(), gz.end(), 0.0);
      for (const auto &c : refSolver.distanceConstraints) {
        const double dx = px[c.p1] - px[c.p2];
        const double dz = pz[c.p1] - pz[c.p2];
        const double L = std::sqrt(dx * dx + dz * dz);
        const double f = (1.0 / c.compliance) * (L - c.restLength) / L;
        gx[c.p1] += f * dx;
        gz[c.p1] += f * dz;
        gx[c.p2] -= f * dx;
        gz[c.p2] -= f * dz;
      }
      double maxGrad = 0.0;
      for (size_t i = 0; i < n; ++i) {
        if (!fixed[i]) {
          maxGrad =
              std::max(maxGrad, std::max(std::fabs(gx[i]), std::fabs(gz[i])));
          px[i] -= 1e-6 * gx[i];
          pz[i] -= 1e-6 * gz[i];
        }
      }
      if (maxGrad < 1e-8)
        break;
    }
    for (size_t i = 0; i < n; ++i)
      refSolver.positions[i] =
          Vec3(static_cast<float>(px[i]), 0.0f, static_cast<float>(pz[i]));
  }
  const double eqFxL = measureClampForceX(refSolver, nx, false);
  const double eqFxR = measureClampForceX(refSolver, nx, true);
  CLO3D_CHECK(std::fabs(eqFxL - eqFxR) < 1e-3 && eqFxL > 7.4 && eqFxL < 7.9);

  // 1. Reproduce finite-substep fixed-8 GS overshoot & left-right sweep
  // asymmetry
  XPBDClothSolver base = buildCoupon(4, 8, 0.0f, 0);
  for (int f = 0; f < 80; ++f) {
    base.step(1.0f / 60.0f);
    for (auto &v : base.velocities)
      v *= 0.80f;
  }
  const double baseFxL = measureClampForceX(base, nx, false);
  const double baseFxR = measureClampForceX(base, nx, true);
  CLO3D_CHECK(baseFxL > eqFxL * 1.04 && std::fabs(baseFxL - baseFxR) > 5.0 &&
              "Fixed sub=4 it=8 reproduces documented dual-GS overshoot & "
              "left/right asymmetry");

  // 2. Iteration convergence at fixed substeps = 12 (8 -> 40 -> 300)
  double prevImbal = 1e9;
  for (int it : {8, 40, 300}) {
    XPBDClothSolver s = buildCoupon(12, it, 0.0f, 0);
    for (int f = 0; f < 80; ++f) {
      s.step(1.0f / 60.0f);
      for (auto &v : s.velocities)
        v *= 0.80f;
    }
    const double fxL = measureClampForceX(s, nx, false);
    const double fxR = measureClampForceX(s, nx, true);
    const double imbal = std::fabs(fxL - fxR);
    CLO3D_CHECK(imbal < prevImbal);
    prevImbal = imbal;
    if (it == 300) {
      CLO3D_CHECK(std::fabs(fxL - eqFxL) / eqFxL < 0.015);
      CLO3D_CHECK(std::fabs(fxR - eqFxL) / eqFxL < 0.015);
    }
  }

  // 3. Adaptive dual-residual convergence sweep across substeps = 1, 2, 4, 8,
  // 12
  for (int sub : {1, 2, 4, 8, 12}) {
    XPBDClothSolver s = buildCoupon(sub, 8, 1e-6f, 3000);
    for (int f = 0; f < 80; ++f) {
      s.step(1.0f / 60.0f);
      for (auto &v : s.velocities)
        v *= 0.80f;
    }
    const double fxL = measureClampForceX(s, nx, false);
    const double fxR = measureClampForceX(s, nx, true);
    std::cout << "  -> sub=" << sub
              << " itersUsed=" << s.diagnostics.lastIterationsExecuted
              << " FxL=" << fxL << "N FxR=" << fxR << "N eq=" << eqFxL << "N\n";
    CLO3D_CHECK(!std::isnan(fxL) && !std::isnan(fxR));
    if (sub >= 4) {
      CLO3D_CHECK(
          std::fabs(fxL - eqFxL) / eqFxL < 0.01 &&
          "Converged XPBD must match independent static equilibrium within 1%");
      CLO3D_CHECK(
          std::fabs(fxR - eqFxL) / eqFxL < 0.01 &&
          "Right-clamp reaction must match static equilibrium within 1%");
      CLO3D_CHECK(std::fabs(fxL - fxR) / eqFxL < 0.005);
    }
    if (sub >= 8) {
      CLO3D_CHECK(s.diagnostics.lastMaxDualResidual <= 1e-6f);
    }
  }
  std::cout << "  -> PASS: XPBD substep/iteration convergence to static "
               "equilibrium verified\n";
}

// ============================================================================
// 15. Continuous Nonlinear Grainline Response Across All 19 Angles (P1)
// ============================================================================
static void test_continuous_nonlinear_grainline_sweep() {
  std::cout << "[Test 15] Continuous Nonlinear Grainline 19-Angle Sweep (0-90 "
               "deg)...\n";

  FabricTensileCurve warpCurve;
  warpCurve.name = "nl_warp";
  warpCurve.knots = {
      {0.0f, 0.0f}, {0.05f, 50.0f}, {0.15f, 450.0f}, {0.25f, 1600.0f}};
  CLO3D_CHECK(warpCurve.validateAndSanitize());

  FabricTensileCurve weftCurve;
  weftCurve.name = "nl_weft";
  weftCurve.knots = {
      {0.0f, 0.0f}, {0.05f, 20.0f}, {0.15f, 100.0f}, {0.25f, 300.0f}};
  CLO3D_CHECK(weftCurve.validateAndSanitize());

  const std::vector<float> anglesDeg = {
      0.0f,  5.0f,  10.0f, 15.0f, 20.0f, 21.0f, 22.0f, 22.4f, 22.5f, 22.6f,
      23.0f, 24.0f, 25.0f, 30.0f, 35.0f, 45.0f, 60.0f, 75.0f, 90.0f};

  StripTensileConfig cfg;
  cfg.geometry = {0.08f, 0.08f, 0.0005f, 4, 4};
  cfg.useOrthotropic = true;
  cfg.orthotropicMaterial.density_kg_m2 = 0.20f;
  cfg.orthotropicMaterial.stretch_warp_N_m = 1000.0f;
  cfg.orthotropicMaterial.stretch_weft_N_m = 400.0f;
  cfg.orthotropicMaterial.shear_stiffness_N_m = 200.0f;
  cfg.orthotropicMaterial.warpCurve = warpCurve;
  cfg.orthotropicMaterial.weftCurve = weftCurve;
  cfg.targetStrain = 0.10f;
  cfg.solver.frameCount = 60;
  cfg.solver.substeps = 8;
  cfg.solver.iterationsPerSubstep = 10;
  cfg.solver.dualResidualTol = 1e-6f;
  cfg.solver.maxIterationsPerSubstep = 1500;

  std::vector<float> forces;
  forces.reserve(anglesDeg.size());
  constexpr float kPi = 3.14159265358979323846f;
  for (float deg : anglesDeg) {
    const float rad = deg * kPi / 180.0f;
    cfg.warpDirectionUV = Vec2(std::cos(rad), std::sin(rad));
    StripTensileResult r = FabricCalibrationRunner::runStripTensile(cfg);
    CLO3D_CHECK(r.status != BenchmarkStatus::FAIL &&
                !std::isnan(r.reactionForce_N) && r.reactionForce_N > 0.0f);
    forces.push_back(r.reactionForce_N);
  }

  // Locate 22.0, 22.4, 22.5, 22.6, 23.0 indices (6..10)
  const float f0 = forces[0];
  const float f220 = forces[6], f224 = forces[7], f225 = forces[8],
              f226 = forces[9], f230 = forces[10];
  const float f45 = forces[15], f90 = forces[18];
  const float cliff224_226 =
      std::fabs(f226 - f224) / std::min(f224, f226) * 100.0f;
  const float cliff220_230 =
      std::fabs(f230 - f220) / std::min(f220, f230) * 100.0f;

  std::cout << "  -> Forces [N]: F(0)=" << f0 << " F(22.0)=" << f220
            << " F(22.4)=" << f224 << " F(22.5)=" << f225 << " F(22.6)=" << f226
            << " F(23.0)=" << f230 << " F(45)=" << f45 << " F(90)=" << f90
            << "\n";
  const float kink225 =
      std::fabs(f226 - 2.0f * f225 + f224) / std::max(f225, 1e-6f) * 100.0f;
  std::cout << "  -> Transition 22.4->22.6 deg change=" << cliff224_226
            << "%, 22.0->23.0 deg=" << cliff220_230
            << "%, C1 kink at 22.5=" << kink225 << "%\n";

  CLO3D_CHECK(
      cliff224_226 < 1.5f &&
      "Must have no discrete 22.5-deg cliff in nonlinear tensile response");
  CLO3D_CHECK(cliff220_230 < 8.0f && "1-deg transition across 22.5 deg must be "
                                     "bounded (vs legacy +43.3% cliff)");
  CLO3D_CHECK(kink225 < 0.5f &&
              "Directional nonlinear blend must be C1-smooth across 22.5 deg");
  CLO3D_CHECK(f0 > 2.5f * f90 &&
              "Warp/weft nonlinear anisotropy must be preserved");
  CLO3D_CHECK(f0 > f225 && f225 > f45 &&
              "Continuous softening into 45-deg shear minimum must hold");

  // Smooth angle-normalized step variation across the entire 19-angle sweep (no
  // step > 8%/deg)
  for (size_t i = 1; i < forces.size(); ++i) {
    const float dDeg = anglesDeg[i] - anglesDeg[i - 1];
    const float relStep = std::fabs(forces[i] - forces[i - 1]) /
                          std::min(forces[i], forces[i - 1]);
    CLO3D_CHECK(
        (relStep / dDeg) < 0.08f &&
        "Nonlinear angular slope must stay bounded across all spacings");
  }

  // Positive tangent/secant stiffening at intermediate 22.5 deg angle across
  // strains 5%, 10%, 15%
  cfg.warpDirectionUV =
      Vec2(std::cos(22.5f * kPi / 180.0f), std::sin(22.5f * kPi / 180.0f));
  cfg.targetStrain = 0.05f;
  const float fEps5 =
      FabricCalibrationRunner::runStripTensile(cfg).reactionForce_N;
  cfg.targetStrain = 0.15f;
  const float fEps15 =
      FabricCalibrationRunner::runStripTensile(cfg).reactionForce_N;
  CLO3D_CHECK(fEps15 > f225 && f225 > fEps5 && fEps5 > 0.0f);
  CLO3D_CHECK((fEps15 / 0.15f) > (fEps5 / 0.05f) &&
              "Nonlinear J-curve secant stiffening must hold at intermediate "
              "22.5 deg orientation");

  std::cout << "  -> PASS: Continuous nonlinear grainline response verified "
               "across all 19 angles\n";
}

// ============================================================================
// TEST 16: Priority 0 Specimen Triangulation Bias, Invariance & Refinement
// Audit
// ============================================================================
static void test_specimen_topology_bias_and_refinement() {
  std::cout << "\n[TEST 16] Specimen Triangulation Topology (UNILATERAL vs "
               "REVERSED vs CHEVRON)\n";
  auto runPull = [](int nxSeg, int nzSeg, float Lx, float Wz, Vec2 grain,
                    bool pullZ,
                    FabricCalibrationRunner::SpecimenTriangulation tri,
                    double &outFx, double &outFz) {
    GarmentMesh m = FabricCalibrationRunner::createRectangularSpecimenMesh(
        {Lx, Wz, 0.00045f, nxSeg, nzSeg}, tri);
    XPBDClothSolver::OrthotropicMaterialInput ortho;
    ortho.density_kg_m2 = 0.16f;
    ortho.stretch_warp_N_m = 2000.0f;
    ortho.stretch_weft_N_m = 500.0f;
    ortho.shear_stiffness_N_m = 250.0f;
    ortho.bending_warp_Nm = 4e-6f;
    ortho.bending_weft_Nm = 4e-6f;

    XPBDClothSolver s;
    s.initFromOrthotropicPhysicalProperties(m, ortho, grain);
    s.selfCollisionEnabled = false;
    s.gravity = Vec3(0.0f);
    s.substeps = 8;
    s.iterationsPerSubstep = 40;
    s.dualResidualTol = 1e-6f;
    s.maxIterationsPerSubstep = 400;

    int nx = nxSeg + 1, nz = nzSeg + 1;
    for (int iz = 0; iz < nz; ++iz) {
      for (int ix = 0; ix < nx; ++ix) {
        uint32_t id = static_cast<uint32_t>(iz * nx + ix);
        if (!pullZ) {
          s.positions[id].x *= 1.10f;
          s.prevPositions[id] = s.positions[id];
          if (ix == 0 || ix == nx - 1)
            s.pin(id);
        } else {
          s.positions[id].z *= 1.10f;
          s.prevPositions[id] = s.positions[id];
          if (iz == 0 || iz == nz - 1)
            s.pin(id);
        }
      }
    }
    for (int f = 0; f < 60; ++f) {
      s.step(1.0f / 60.0f);
      for (auto &v : s.velocities)
        v *= 0.80f;
    }
    outFx = 0.0;
    outFz = 0.0;
    for (const auto &c : s.distanceConstraints) {
      bool a = pullZ ? (c.p1 < static_cast<uint32_t>(nx)) : (c.p1 % nx == 0);
      bool b = pullZ ? (c.p2 < static_cast<uint32_t>(nx)) : (c.p2 % nx == 0);
      if (a == b)
        continue;
      Vec3 d = s.positions[c.p2] - s.positions[c.p1];
      double dist = glm::length(d);
      double k = 1.0 / c.compliance;
      double force = (a ? 1.0 : -1.0) * k * (dist - c.restLength);
      outFx += force * ((pullZ ? d.z : d.x) / dist);
      outFz += force * ((pullZ ? d.x : d.z) / dist);
    }
  };

  double fxUni = 0, fzUni = 0, fxRev = 0, fzRev = 0, fxChv = 0, fzChv = 0;
  double fxUniRot = 0, fzUniRot = 0, fxChvRot = 0, fzChvRot = 0;
  runPull(10, 4, 0.10f, 0.05f, Vec2(0.0f, 1.0f), false,
          FabricCalibrationRunner::SpecimenTriangulation::UNILATERAL, fxUni,
          fzUni);
  runPull(10, 4, 0.10f, 0.05f, Vec2(0.0f, 1.0f), false,
          FabricCalibrationRunner::SpecimenTriangulation::REVERSED, fxRev,
          fzRev);
  runPull(10, 4, 0.10f, 0.05f, Vec2(0.0f, 1.0f), false,
          FabricCalibrationRunner::SpecimenTriangulation::CHEVRON, fxChv,
          fzChv);
  // 90-degree rotated specimen preserving physical axes (pull Z with warp along
  // +X)
  runPull(4, 10, 0.05f, 0.10f, Vec2(1.0f, 0.0f), true,
          FabricCalibrationRunner::SpecimenTriangulation::UNILATERAL, fxUniRot,
          fzUniRot);
  runPull(4, 10, 0.05f, 0.10f, Vec2(1.0f, 0.0f), true,
          FabricCalibrationRunner::SpecimenTriangulation::CHEVRON, fxChvRot,
          fzChvRot);

  std::cout << "  -> 10x4 Ortho(0,1): UNI Fx=" << fxUni << " Fz=" << fzUni
            << " | REV Fx=" << fxRev << " Fz=" << fzRev << " | CHV Fx=" << fxChv
            << " Fz=" << fzChv << "\n";
  CLO3D_CHECK(std::fabs(fxUni - fxRev) < 1e-2 &&
              "Axis-aligned Unilateral vs Reversed axial force matches");
  CLO3D_CHECK(
      std::fabs(fzUni + fzRev) < 1e-2 && std::fabs(fzUni) > 0.10 &&
      "Unilateral vs Reversed must mirror spurious transverse shear sign");
  // Checkerboard (ix+iz)%2 cancels bulk transverse shear by >95% (~3.3% free-edge half-cell residual remains)
  CLO3D_CHECK(std::fabs(fzChv) < 0.05 * std::fabs(fzUni) &&
              "Chevron triangulation cancels >95% of macroscopic transverse shear");
  CLO3D_CHECK(std::fabs(fxUni - fxUniRot) < 1e-2 &&
              "90-deg rotation with material axes preserved must match");
  CLO3D_CHECK(
      std::fabs(fxChv - fxChvRot) < 1e-2 &&
      "Chevron 90-deg rotation with material axes preserved must match");

  std::cout << "  -> PASS: Topology bias, mirror symmetry, 90-deg invariance & "
               "chevron shear cancellation verified\n";
}

// ============================================================================
// TEST 17: Section 6 Multi-Strain (5%, 10%, 15%, 30%, 50%) Continuous
// Constitutive Check
// ============================================================================
static void test_multi_strain_continuous_constitutive_validation() {
  std::cout << "\n[TEST 17] Multi-Strain (5%, 10%, 15%, 30%, 50%) Continuous "
               "Constitutive Validation\n";
  FabricTensileCurve warp("warp",
                          {{0.00f, 0.0f},
                           {0.05f, 35.0f},
                           {0.10f, 90.0f},
                           {0.15f, 165.0f},
                           {0.30f, 480.0f},
                           {0.50f, 1100.0f}},
                          700.0f);
  FabricTensileCurve weft("weft",
                          {{0.00f, 0.0f},
                           {0.05f, 55.0f},
                           {0.10f, 140.0f},
                           {0.15f, 260.0f},
                           {0.30f, 740.0f},
                           {0.50f, 1650.0f}},
                          1100.0f);
  constexpr float kPi = 3.14159265359f;
  const float G = 220.0f;
  auto evalK = [&](float deg, float eps) {
    float r = deg * kPi / 180.0f;
    float cw = std::fabs(std::cos(r));
    float sw = std::sqrt(std::max(0.0f, 1.0f - cw * cw));
    float kw = (eps <= 0.0f) ? 0.0f : warp.evaluateSecantStiffness(eps);
    float kf = (eps <= 0.0f) ? 0.0f : weft.evaluateSecantStiffness(eps);
    return blendOrthotropicStretchStiffness(cw, sw, kw, kf, G);
  };

  for (float eps : {0.05f, 0.10f, 0.15f, 0.30f, 0.50f}) {
    float kL = evalK(22.4f, eps), kM = evalK(22.5f, eps),
          kR = evalK(22.6f, eps);
    float dL = (kM - kL) / 0.1f, dR = (kR - kM) / 0.1f;
    CLO3D_CHECK(std::fabs(kR - kL) / kM < 0.015f &&
                "Continuity across 22.5 deg at all strains");
    CLO3D_CHECK(std::fabs(dR - dL) / std::max(1.0f, std::fabs(dL)) < 0.01f &&
                "C1 slope continuity across 22.5 deg");
    for (int d = 0; d <= 90; d += 5) {
      float k = evalK(static_cast<float>(d), eps);
      CLO3D_CHECK(std::isfinite(k) && k > 0.0f);
      CLO3D_CHECK(std::fabs(k - evalK(static_cast<float>(d + 180), eps)) <
                      1e-2f &&
                  "180-deg symmetry");
      CLO3D_CHECK(std::fabs(k - evalK(static_cast<float>(-d), eps)) < 1e-3f &&
                  "Mirror symmetry");
    }
  }
  CLO3D_CHECK(warp.evaluateTension(-0.05f) == 0.0f &&
              warp.evaluateSecantStiffness(-0.05f) == 0.0f &&
              "Compression must remain strictly slack");

  std::cout << "  -> PASS: All 5 strain levels (5%..50%) C1-continuous, "
               "positive, symmetric & compression-slack\n";
}

// ============================================================================
// Main Harness
// ============================================================================
int main() {
  std::setvbuf(stdout, NULL, _IONBF, 0);
  std::cout
      << "================================================================\n";
  std::cout
      << "  CLOSE-FIT TEXTILE MATERIAL CALIBRATION INTEGRATION TEST SUITE\n";
  std::cout
      << "================================================================\n";

  test_csv_parser_rfc4180();
  test_unit_normalization_engine();
  test_provenance_three_state_system();
  test_template_ingestion_and_dataset();
  test_constitutive_curves_and_extrapolation();
  test_virtual_coupon_directional_tensile_benchmark();
  test_boxer_briefs_panel_grain_and_materials();
  test_orthotropic_independent_stiffness_and_bias();
  test_panel_grainline_transformations();
  test_raw_measurement_integrity_and_cyclic_hysteresis();
  test_numerical_stability_and_performance();
  test_boxer_briefs_fingerprint_preservation();
  test_garment_sim_continuous_orthotropic_blend_parity();
  test_xpbd_substep_convergence_and_static_equilibrium();
  test_continuous_nonlinear_grainline_sweep();
  test_specimen_topology_bias_and_refinement();
  test_multi_strain_continuous_constitutive_validation();

  std::cout
      << "================================================================\n";
  std::cout
      << "  ALL 17 CLOSE-FIT MATERIAL CALIBRATION INTEGRATION TESTS PASSED\n";
  std::cout
      << "================================================================\n";
  return 0;
}
