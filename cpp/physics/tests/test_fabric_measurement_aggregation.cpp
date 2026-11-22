// Close-fit material measurement aggregation (2026-11-22, later; CLOSE_FIT_KNIT_CHARACTERIZATION_AND_INTEGRATION.md 4.2).
//
//   1. Replicate grouping identity: lot and conditioning join the key; unknown metadata is never pooled with known values
//      (INSUFFICIENT_METADATA), different lots / temperatures / humidities / speeds / methods never pooled.
//   2. Instrument uncertainty: first-order propagation of supplied standard uncertainties; unavailable when not supplied;
//      kept separate from between-specimen sd and the confidence interval.
//   3. Scalar physical properties (areal mass / density, thickness, friction, stitch counts): readings kept, specimen means
//      aggregated per compatible group; bending and shear have no schema and are kept unaggregated.
//   4. Elastic-binding row diagnostics: every row ACCEPTED, ACCEPTED_RECOVERY or REJECTED with a reason.
//   5. No invented defaults for width, gauge, speed or target extension.
// All values are ILLUSTRATIVE fixtures, not measurements of any fabric.
#include "physics/FabricCsvImporter.h"
#include "core/TestCheck.h"
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

using namespace clo3d;
using C = FabricCsvImporter::GroupingCompatibility;

namespace {

const char* kMeta = "project_id,material_id,specimen_id,fabric_construction,laboratory_name,data_origin,manufacturing_lot,conditioning_standard,"
                    "conditioning_temperature_C,conditioning_relative_humidity_pct,conditioning_duration_h\n";
std::string meta(const std::string& mat, const std::string& spec, const std::string& lot, const std::string& t = "20", const std::string& rh = "65",
                 const std::string& std_ = "ISO_139", const std::string& h = "24") {
    return "P," + mat + "," + spec + ",knit,Lab X,ILLUSTRATIVE_SYNTHETIC_FIXTURE," + lot + "," + std_ + "," + t + "," + rh + "," + h + "\n";
}

const char* kTens = "material_id,specimen_id,test_id,direction,sample_index,displacement_mm,force_raw,force_raw_unit,specimen_width_mm,gauge_length_mm,"
                    "crosshead_speed_mm_min,test_method,test_method_edition,preload_raw,preload_raw_unit\n";
// Linear line tension k * strain * 1000 N/m sampled at 5..30% (5 mm steps on a 100 mm gauge, 50 mm width).
std::string tens(const std::string& mat, const std::string& spec, float k, const std::string& speed = "100", const std::string& method = "EN_ISO_20932_1") {
    std::string s;
    int idx = 0;
    for (int d = 5; d <= 30; d += 5)
        s += mat + "," + spec + ",T1,COURSE," + std::to_string(idx++) + "," + std::to_string(d) + "," + std::to_string(k * d / 2.0f) + ",N,50,100," + speed + "," + method + ",2020,0.1,N\n";
    return s;
}

const ReplicateAggregate* groupWith(const CloseFitMaterialDataset& ds, const std::string& spec) {
    for (const auto& a : ds.replicateAggregates)
        for (const auto& s : a.specimenIds) if (s == spec) return &a;
    return nullptr;
}

void testGrouping() {
    CsvImportResult res;
    const std::string m = std::string(kMeta) + meta("J", "S1", "LOT_A") + meta("J", "S2", "LOT_A") + meta("J", "S3", "LOT_B") + meta("J", "S4", "LOT_A", "23") +
                          meta("J", "S5", "LOT_A", "20", "50") + meta("J", "S6", "LOT_A", "NA", "NA", "NA", "NA") + meta("J", "S9", "NA");
    CLO3D_CHECK(FabricCsvImporter::importSpecimenMetadata(m, res));
    // S7 has no metadata row at all; S8 matches S1/S2 but at another speed; S10 matches S1/S2 under another method.
    std::string t = kTens;
    t += tens("J", "S1", 1.0f) + tens("J", "S2", 1.2f) + tens("J", "S3", 1.4f) + tens("J", "S4", 1.1f) + tens("J", "S5", 1.3f) + tens("J", "S6", 0.9f) +
         tens("J", "S7", 0.8f) + tens("J", "S8", 1.0f, "500") + tens("J", "S9", 1.05f) + tens("J", "S10", 1.0f, "100", "ASTM_D4964");
    CLO3D_CHECK(FabricCsvImporter::importTensileRawData(t, res));
    CLO3D_CHECK(!res.hasErrors());
    FabricCsvImporter::finalizeDatasets(res);
    const auto& ds = res.datasets.at("J");
    const auto* g12 = groupWith(ds, "S1");
    CLO3D_CHECK(g12 && g12 == groupWith(ds, "S2") && g12->replicates == 2 && g12->metadataStatus == "COMPLETE");
    for (const char* s : {"S3", "S4", "S5", "S6", "S7", "S8", "S9", "S10"}) CLO3D_CHECK(groupWith(ds, s) != g12);   // never pooled with S1/S2
    CLO3D_CHECK(groupWith(ds, "S6")->metadataStatus == "INSUFFICIENT_METADATA" && groupWith(ds, "S7")->metadataStatus == "INSUFFICIENT_METADATA");
    CLO3D_CHECK(groupWith(ds, "S6") != groupWith(ds, "S7") && groupWith(ds, "S9") != groupWith(ds, "S7"));   // different unknown patterns stay apart
    // Invariant: within every group, all specimens share every grouping attribute (known equal, or unknown together).
    size_t pairs = 0;
    for (const auto& a : ds.replicateAggregates)
        for (size_t i = 0; i < a.specimenIds.size(); ++i)
            for (size_t j = i + 1; j < a.specimenIds.size(); ++j) {
                const auto ai = FabricCsvImporter::specimenGroupingAttributes(ds, a.specimenIds[i]), aj = FabricCsvImporter::specimenGroupingAttributes(ds, a.specimenIds[j]);
                CLO3D_CHECK(ai == aj);
                ++pairs;
            }
    std::printf("METRIC grouping groups=%zu pooled_pairs=%zu course_curve=\"%s\"\n", ds.replicateAggregates.size(), pairs, ds.courseCurveSource.c_str());
    CLO3D_CHECK(ds.replicateAggregates.size() == 9 && pairs == 1);
    CLO3D_CHECK(ds.courseCurveSource.rfind("NOT BUILT", 0) == 0);   // nine incompatible groups: no curve chosen silently
    // Pairwise classification.
    const auto s1 = FabricCsvImporter::specimenGroupingAttributes(ds, "S1");
    std::vector<std::string> why;
    CLO3D_CHECK(FabricCsvImporter::compareGrouping(s1, FabricCsvImporter::specimenGroupingAttributes(ds, "S2")) == C::COMPATIBLE);
    CLO3D_CHECK(FabricCsvImporter::compareGrouping(s1, FabricCsvImporter::specimenGroupingAttributes(ds, "S3"), &why) == C::INCOMPATIBLE && why[0] == "manufacturing_lot differs");
    CLO3D_CHECK(FabricCsvImporter::compareGrouping(s1, FabricCsvImporter::specimenGroupingAttributes(ds, "S4")) == C::INCOMPATIBLE);
    CLO3D_CHECK(FabricCsvImporter::compareGrouping(s1, FabricCsvImporter::specimenGroupingAttributes(ds, "S5")) == C::INCOMPATIBLE);
    CLO3D_CHECK(FabricCsvImporter::compareGrouping(s1, FabricCsvImporter::specimenGroupingAttributes(ds, "S6")) == C::INSUFFICIENT_METADATA);
    CLO3D_CHECK(FabricCsvImporter::compareGrouping(s1, FabricCsvImporter::specimenGroupingAttributes(ds, "S7")) == C::INSUFFICIENT_METADATA);
    // Known difference wins over unknown fields (S3 differs in lot even though S7-style unknowns would be insufficient).
    CLO3D_CHECK(FabricCsvImporter::compareGrouping(FabricCsvImporter::specimenGroupingAttributes(ds, "S3"), FabricCsvImporter::specimenGroupingAttributes(ds, "S6")) == C::INCOMPATIBLE);

    // Conflicting metadata rows for one specimen are rejected.
    CsvImportResult conflict;
    FabricCsvImporter::importSpecimenMetadata(std::string(kMeta) + meta("J", "S1", "LOT_A") + meta("J", "S1", "LOT_B"), conflict);
    CLO3D_CHECK(conflict.hasErrors());

    // A historical record without lot / conditioning / edition stays readable; its single group still yields the curve.
    CsvImportResult hist;
    CLO3D_CHECK(FabricCsvImporter::importTensileRawData("material_id,specimen_id,test_id,direction,displacement_mm,force_raw,force_raw_unit,specimen_width_mm,gauge_length_mm\n"
                                                        "H,S1,T1,COURSE,10,5,N,50,100\nH,S1,T1,COURSE,20,10,N,50,100\n", hist));
    FabricCsvImporter::finalizeDatasets(hist);
    const auto& h = hist.datasets.at("H");
    CLO3D_CHECK(h.replicateAggregates.size() == 1 && h.replicateAggregates[0].metadataStatus == "INSUFFICIENT_METADATA");
    CLO3D_CHECK(std::abs(h.courseTensileCurve.evaluateTension(0.2f) - 200.0f) < 1.0f && h.courseCurveSource.find("INSUFFICIENT_METADATA") != std::string::npos);
    std::puts("PASS: replicate grouping includes lot and conditioning; unknown never pooled with known; incompatible groups kept apart");
}

void testUncertainty() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    // First-order propagation: T = F / w, e = d / L.
    float uT = 0, uE = 0;
    FabricCsvImporter::observationUncertainty(10.0f, 50.0f, 0.1f, 0.5f, 20.0f, 100.0f, 0.1f, 0.5f, uT, uE);
    // u_T = sqrt((0.1 / 0.05)^2 + (10 * 0.0005 / 0.0025)^2) = sqrt(4 + 4); u_e = sqrt((0.1/100)^2 + (20 * 0.5 / 100^2)^2) = sqrt(2) * 1e-3
    CLO3D_CHECK(std::abs(uT - std::sqrt(8.0f)) < 1e-4f && std::abs(uE - std::sqrt(2.0f) * 1e-3f) < 1e-7f);
    FabricCsvImporter::observationUncertainty(10.0f, 50.0f, 0.0f, 0.0f, 20.0f, 100.0f, 0.0f, 0.0f, uT, uE);
    CLO3D_CHECK(uT == 0.0f && uE == 0.0f);                       // a reported zero propagates as zero
    FabricCsvImporter::observationUncertainty(10.0f, 50.0f, nan, 0.5f, 20.0f, 100.0f, 0.1f, 0.5f, uT, uE);
    CLO3D_CHECK(std::isnan(uT) && !std::isnan(uE));               // missing force uncertainty -> tension uncertainty unavailable

    // Aggregate: two specimens T = 1000 k e (slopes 1000 and 1200 N/m per unit strain), u_T = 2 and 4 N/m, u_e = 0.001.
    auto spec = [](const char* id, float k, float u, const char* basis) {
        FabricCsvImporter::ReplicateInput in{id, "T1", {}, {}, {}, basis, "I1/LC1"};
        for (float e : {0.1f, 0.2f, 0.3f}) { in.points.push_back({e, 1000.0f * k * e}); in.uTension.push_back(u); in.uStrain.push_back(0.001f); }
        return in;
    };
    const auto agg = FabricCsvImporter::aggregateReplicates({spec("A", 1.0f, 2.0f, "k=1"), spec("B", 1.2f, 4.0f, "k=1")});
    CLO3D_CHECK(agg.instrumentUncertaintyStatus == "AVAILABLE" && agg.uncertaintyBasis == "k=1");
    // At e = 0.2: u_eff,A = sqrt(2^2 + (1000 * 0.001)^2) = sqrt(5); u_eff,B = sqrt(4^2 + (1200 * 0.001)^2) = sqrt(17.44); bound = mean.
    const float expected = 0.5f * (std::sqrt(5.0f) + std::sqrt(17.44f));
    std::printf("METRIC uncertainty mean@20%%=%.1f sd=%.2f instrument_u_bound=%.3f (expected %.3f)\n", agg.mean[1], agg.sd[1], agg.instrumentUncertainty[1], expected);
    CLO3D_CHECK(std::abs(agg.instrumentUncertainty[1] - expected) < 1e-3f);
    CLO3D_CHECK(std::abs(agg.sd[1] - std::sqrt(2.0f) * 20.0f) < 1e-2f && std::isnan(agg.ci95HalfWidth[1]));   // sd from specimens, no CI for n = 2
    // Interpolated grid point: specimen C sampled at 0.15 / 0.25 only, u_T 2 and 6: at the shared grid point 0.2 it is
    // interpolated linearly (4), as is the strain uncertainty.
    FabricCsvImporter::ReplicateInput c{"C", "T1", {{0.15f, 150.0f}, {0.25f, 250.0f}}, {2.0f, 6.0f}, {0.0f, 0.0f}, "k=1", "I1/LC2"};
    FabricCsvImporter::ReplicateInput d{"D", "T1", {{0.15f, 150.0f}, {0.2f, 200.0f}, {0.25f, 250.0f}}, {4.0f, 4.0f, 4.0f}, {0.0f, 0.0f, 0.0f}, "k=1", "I1/LC1"};
    const auto interp = FabricCsvImporter::aggregateReplicates({c, d});
    size_t i20 = 0;
    for (size_t i = 0; i < interp.strain.size(); ++i) if (std::abs(interp.strain[i] - 0.2f) < 1e-6f) i20 = i;
    CLO3D_CHECK(std::abs(interp.instrumentUncertainty[i20] - 4.0f) < 1e-4f && interp.instruments.size() == 2);   // two load cells recorded
    // Missing uncertainty on one specimen, or different bases: no aggregate instrument uncertainty.
    auto noU = spec("E", 1.0f, nan, "k=1");
    const auto missing = FabricCsvImporter::aggregateReplicates({spec("A", 1.0f, 2.0f, "k=1"), noU});
    CLO3D_CHECK(missing.instrumentUncertaintyStatus == "UNAVAILABLE" && std::isnan(missing.instrumentUncertainty[0]) && !std::isnan(missing.sd[0]));
    const auto mixed = FabricCsvImporter::aggregateReplicates({spec("A", 1.0f, 2.0f, "k=1"), spec("B", 1.2f, 4.0f, "expanded k=2")});
    CLO3D_CHECK(mixed.instrumentUncertaintyStatus == "INCONSISTENT_BASIS" && std::isnan(mixed.instrumentUncertainty[0]));
    const auto zero = FabricCsvImporter::aggregateReplicates({spec("A", 1.0f, 0.0f, "k=1")});
    CLO3D_CHECK(zero.instrumentUncertaintyStatus == "UNAVAILABLE" || zero.instrumentUncertainty[0] >= 0.0f);
    // The 95% CI for n = 3 uses Student t with 2 degrees of freedom. Closed form for df = 2: F(t) = 1/2 + t / (2 sqrt(2 + t^2)),
    // so F(t) = 0.975 at t = 0.95 sqrt(2) / sqrt(1 - 0.95^2) = 4.3027. With sd 40: half-width 4.3027 * 40 / sqrt(3) = 99.37.
    const double t975 = 0.95 * std::sqrt(2.0) / std::sqrt(1.0 - 0.95 * 0.95);
    CLO3D_CHECK(std::abs(t975 - 4.3027) < 1e-4);
    const auto three = FabricCsvImporter::aggregateReplicates({{"A", "T", {{0.2f, 200.0f}}}, {"B", "T", {{0.2f, 240.0f}}}, {"C", "T", {{0.2f, 280.0f}}}});
    CLO3D_CHECK(std::abs(three.sd[0] - 40.0f) < 1e-3f && std::abs(three.ci95HalfWidth[0] - float(t975 * 40.0 / std::sqrt(3.0))) < 0.01f);
    CLO3D_CHECK(three.instrumentUncertaintyStatus == "UNAVAILABLE");   // CI exists, instrument uncertainty does not

    // End to end through the CSV with uncertainty columns; different widths are different groups, each with its own u_T.
    CsvImportResult res;
    CLO3D_CHECK(FabricCsvImporter::importTensileRawData(
        "material_id,specimen_id,test_id,direction,displacement_mm,force_raw,force_raw_unit,specimen_width_mm,gauge_length_mm,force_uncertainty,"
        "displacement_uncertainty_mm,gauge_length_uncertainty_mm,specimen_width_uncertainty_mm,uncertainty_basis\n"
        "U,W50,T1,COURSE,10,5,N,50,100,0.05,0,0,0,k=1\nU,W50,T1,COURSE,20,10,N,50,100,0.05,0,0,0,k=1\n"
        "U,W25,T1,COURSE,10,2.5,N,25,100,0.05,0,0,0,k=1\nU,W25,T1,COURSE,20,5,N,25,100,0.05,0,0,0,k=1\n"
        "U,NEG,T1,COURSE,20,5,N,25,100,-1,0,0,0,k=1\n", res));
    CLO3D_CHECK(res.tensileReport.rejectedRows == 1);   // negative uncertainty rejected
    FabricCsvImporter::finalizeDatasets(res);
    const auto& u = res.datasets.at("U");
    CLO3D_CHECK(u.replicateAggregates.size() == 2);
    const auto* w50 = groupWith(u, "W50");
    const auto* w25 = groupWith(u, "W25");
    CLO3D_CHECK(w50 && w25 && std::abs(w50->instrumentUncertainty.back() - 1.0f) < 1e-4f && std::abs(w25->instrumentUncertainty.back() - 2.0f) < 1e-4f);
    std::puts("PASS: instrument uncertainty propagated (first order) and kept separate from sd and CI; unavailable when not supplied");
}

void testProperties() {
    CsvImportResult res;
    CLO3D_CHECK(FabricCsvImporter::importSpecimenMetadata(std::string(kMeta) + meta("J", "D1", "LOT_A") + meta("J", "D2", "LOT_A") + meta("J", "D3", "LOT_A") +
                                                          meta("J", "F1", "LOT_A") + meta("J", "F2", "LOT_A"), res));
    const std::string h = "material_id,specimen_id,test_id,property,test_method,test_method_edition,direction,reading_index,reading_value,reading_unit,secondary_value,secondary_unit,contact_surface\n";
    std::string p = h;
    // Areal mass: mass (g) of a 100 cm2 specimen, two readings each -> 160/162, 170/170, 150/152 g/m2.
    p += "J,D1,T1,AREAL_MASS,EN_12127,1997,NA,1,1.60,g,100,cm2,NA\nJ,D1,T1,AREAL_MASS,EN_12127,1997,NA,2,1.62,g,100,cm2,NA\n";
    p += "J,D2,T1,AREAL_MASS,EN_12127,1997,NA,1,1.70,g,100,cm2,NA\nJ,D2,T1,AREAL_MASS,EN_12127,1997,NA,2,1.70,g,100,cm2,NA\n";
    p += "J,D3,T1,AREAL_MASS,EN_12127,1997,NA,1,1.50,g,100,cm2,NA\nJ,D3,T1,AREAL_MASS,EN_12127,1997,NA,2,1.52,g,100,cm2,NA\n";
    p += "J,D1,T2,AREAL_MASS,EN_12127,1997,NA,3,1.6,g,NA,NA,NA\n";   // no area: kept, not derivable
    // Thickness at two pressures (never pooled) and without a stated pressure.
    p += "J,D1,T3,THICKNESS,ISO_5084,1996,NA,1,0.45,mm,1,kPa,NA\nJ,D2,T3,THICKNESS,ISO_5084,1996,NA,1,0.47,mm,1,kPa,NA\n";
    p += "J,D3,T3,THICKNESS,ISO_5084,1996,NA,1,0.40,mm,5,kPa,NA\nJ,D3,T4,THICKNESS,ISO_5084,1996,NA,1,0.44,mm,NA,NA,NA\n";
    // Friction: force / normal load; static vs kinetic; two counterfaces; two normal loads; no counterface; force without load.
    p += "J,F1,T5,FRICTION_STATIC,PROJECT_SLED,1,COURSE,1,0.70,N,2,N,SIM_A\nJ,F2,T5,FRICTION_STATIC,PROJECT_SLED,1,COURSE,1,0.80,N,2,N,SIM_A\n";
    p += "J,F1,T6,FRICTION_KINETIC,PROJECT_SLED,1,COURSE,1,0.50,N,2,N,SIM_A\n";
    p += "J,F1,T7,FRICTION_STATIC,PROJECT_SLED,1,COURSE,1,0.90,N,2,N,SIM_B\n";
    p += "J,F1,T8,FRICTION_STATIC,PROJECT_SLED,1,COURSE,1,1.40,N,5,N,SIM_A\n";
    p += "J,F2,T9,FRICTION_STATIC,PROJECT_SLED,1,COURSE,1,0.60,N,2,N,NA\n";
    p += "J,F2,T10,FRICTION_STATIC,PROJECT_SLED,1,COURSE,1,0.60,N,NA,NA,SIM_A\n";
    // Counts, and a bending reading (no schema): kept, not aggregated.
    p += "J,D1,T11,COURSE_COUNT,EN_14971,2006,COURSE,1,18,1/cm,NA,NA,NA\n";
    p += "J,D1,T12,BENDING_LENGTH,ASTM_D1388,2023,COURSE,1,22,mm,NA,NA,NA\n";
    CLO3D_CHECK(FabricCsvImporter::importPhysicalRawData(p, res));
    CLO3D_CHECK(!res.hasErrors());
    FabricCsvImporter::finalizeDatasets(res);
    const auto& ds = res.datasets.at("J");
    CLO3D_CHECK(ds.physicalReadings.size() == 20 && res.physicalReport.parsedObservations == 20 && res.physicalReport.rejectedRows == 0);
    auto find = [&](const std::string& prop, const std::string& needle) -> const PropertyAggregate* {
        for (const auto& a : ds.propertyAggregates) if (a.property == prop && a.groupKey.find(needle) != std::string::npos) return &a;
        return nullptr;
    };
    const auto* dens = find("AREAL_MASS", "");
    // Specimen means 161, 170, 151 -> mean 160.667, sd 9.504; within-specimen pooled sd sqrt((2+0+2)/3) = 1.155; pooled 960/6/100cm2.
    std::printf("METRIC property areal n=%d mean=%.3f sd=%.3f within=%.3f pooled=%.3f\n", dens->replicates, dens->mean, dens->sd, dens->withinSpecimenSd, dens->pooledRatio);
    CLO3D_CHECK(dens && dens->replicates == 3 && dens->readings == 6 && std::abs(dens->mean - 160.6667f) < 1e-2f && std::abs(dens->sd - 9.5044f) < 1e-2f);
    CLO3D_CHECK(std::abs(dens->withinSpecimenSd - 1.1547f) < 1e-3f && std::abs(dens->pooledRatio - 160.6667f) < 1e-2f && dens->metadataStatus == "COMPLETE");
    CLO3D_CHECK(std::abs(ds.specimenRecord.arealDensity.value - 160.6667f) < 1e-2f);   // single group -> compatibility field
    int notDerivable = 0, unrecognized = 0;
    for (const auto& r : ds.physicalReadings) { notDerivable += r.status == "NOT_DERIVABLE"; unrecognized += r.status == "UNRECOGNIZED_PROPERTY"; }
    CLO3D_CHECK(notDerivable == 2 && unrecognized == 1);
    int thicknessGroups = 0;
    for (const auto& a : ds.propertyAggregates) thicknessGroups += a.property == "THICKNESS";
    CLO3D_CHECK(thicknessGroups == 3 && find("THICKNESS", "pressure 1 kPa")->replicates == 2 && find("THICKNESS", "|?|")->metadataStatus == "INSUFFICIENT_METADATA");
    const auto* fs = find("FRICTION_STATIC", "counterface SIM_A|normal load 2 N");
    CLO3D_CHECK(fs && fs->replicates == 2 && std::abs(fs->mean - 0.375f) < 1e-5f);   // (0.35 + 0.40) / 2
    CLO3D_CHECK(find("FRICTION_KINETIC", "SIM_A")->replicates == 1 && find("FRICTION_STATIC", "counterface SIM_B")->replicates == 1);
    CLO3D_CHECK(std::abs(find("FRICTION_STATIC", "normal load 5 N")->mean - 0.28f) < 1e-5f);
    const auto* noSurface = find("FRICTION_STATIC", "counterface ?");
    CLO3D_CHECK(noSurface && noSurface->metadataStatus == "INSUFFICIENT_METADATA");
    for (const auto& fr : ds.frictionRecords) CLO3D_CHECK(fr.contactSurface != "SILICONE_SKIN_SIMULANT");   // no invented counterface
    CLO3D_CHECK(ds.stitchDensityCourses_cm == 18.0f);
    for (const auto& a : ds.propertyAggregates) CLO3D_CHECK(a.property != "BENDING_LENGTH");
    std::puts("PASS: scalar properties: readings kept, specimen means aggregated per compatible group; bending/shear kept unaggregated");
}

void testBindingDiagnostics() {
    CsvImportResult res;
    CLO3D_CHECK(FabricCsvImporter::importSpecimenMetadata(std::string(kMeta) + meta("JERSEY", "SB1", "L") + meta("WEBBING", "SB2", "L"), res));
    const std::string h = "material_id,specimen_id,test_id,binding_construction,specimen_form,relaxed_length_mm,specimen_width_mm,cycle_number,phase,sample_index,"
                          "displacement_mm,force_raw,force_raw_unit,recovery_elapsed_s,residual_extension_pct\n";
    std::string b = h;
    b += "JERSEY,SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,720,35,1,LOADING,0,10,1,N,NA,NA\n";        // accepted
    b += "JERSEY,SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,720,35,1,LOADING,1,20,2,N,NA,NA\n";        // accepted
    b += "JERSEY,SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,720,35,1,LOADING,NA,NA,NA,N,60,1.5\n";      // recovery
    b += "WEBBING,SB2,T1,WOVEN_ELASTIC_WEBBING,STRIP,500,25,1,LOADING,0,10,5,N,NA,NA\n";             // accepted
    b += "UNKNOWN,SX,T1,SELF_FABRIC_JERSEY,LOOP,720,35,1,LOADING,0,10,1,N,NA,NA\n";                   // unknown material
    b += "JERSEY,SB1,T2,NA,LOOP,720,35,1,LOADING,0,10,1,N,NA,NA\n";                                  // missing binding type
    b += "JERSEY,SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,720,35,1,LOADING,2,30,3,furlong,NA,NA\n";  // bad unit
    b += "JERSEY,SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,720,35,1,LOADING,3,30,abc,N,NA,NA\n";      // unreadable force
    b += "JERSEY,SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,720,35,1,LOADING,1,25,2.5,N,NA,NA\n";      // duplicate sample
    b += "JERSEY,SB1,T3,SELF_FABRIC_JERSEY,FINISHED_BAND,-5,35,1,LOADING,0,10,1,N,NA,NA\n";        // invalid relaxed length
    b += "JERSEY,SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,720,35,0,LOADING,4,10,1,N,NA,NA\n";        // invalid cycle
    b += ",SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,720,35,1,LOADING,5,10,1,N,NA,NA\n";              // missing material
    FabricCsvImporter::importElasticBindingRawData(b, res, "bindings.csv");
    const auto& rows = res.bindingRows;
    int accepted = 0, recovery = 0, rejected = 0;
    std::set<std::string> reasons;
    for (const auto& r : rows) {
        accepted += r.status == "ACCEPTED"; recovery += r.status == "ACCEPTED_RECOVERY"; rejected += r.status == "REJECTED";
        if (r.status == "REJECTED") { CLO3D_CHECK(!r.reason.empty()); reasons.insert(r.reason.substr(0, 24)); }
        CLO3D_CHECK(r.sourceFile == "bindings.csv" && r.row >= 2);
    }
    std::printf("METRIC binding rows=%zu accepted=%d recovery=%d rejected=%d distinct_reasons=%zu\n", rows.size(), accepted, recovery, rejected, reasons.size());
    CLO3D_CHECK(rows.size() == 12 && accepted == 3 && recovery == 1 && rejected == 8 && reasons.size() == 8);
    CLO3D_CHECK(res.bindingReport.inputRows == 12 && res.bindingReport.rejectedRows == 8 && res.bindingReport.parsedObservations == 3 && res.bindingReport.recoveryReadings == 1);
    CLO3D_CHECK(rows[4].materialId == "UNKNOWN" && rows[4].reason.find("Unknown material_id") != std::string::npos);
    CLO3D_CHECK(rows[8].reason.find("Duplicate") != std::string::npos && rows[6].reason.find("force unit") != std::string::npos);
    // Routing (2026-11-22 fix) intact.
    const auto& j = res.datasets.at("JERSEY");
    const auto& w = res.datasets.at("WEBBING");
    CLO3D_CHECK(j.bindingRecords.size() == 1 && j.hasBaselineB1 && !j.hasAlternativeB2 && j.bindingRecords[0].rawCurve.size() == 2 && j.bindingRecords[0].recoveryReadings.size() == 1);
    CLO3D_CHECK(w.bindingRecords.size() == 1 && w.hasAlternativeB2 && !w.hasBaselineB1);
    std::puts("PASS: binding rows reported individually (accepted / recovery / rejected with reason); routing intact");
}

void testNoDefaults() {
    CsvImportResult res;
    FabricCsvImporter::importCyclicTensileRawData(
        "material_id,specimen_id,test_id,direction,cycle_number,phase,displacement_mm,force_raw,force_raw_unit,specimen_width_mm,gauge_length_mm\n"
        "M,S1,T1,COURSE,1,LOADING,10,1,N,50,100\nM,S1,T1,COURSE,1,LOADING,20,2,N,50,100\nM,S2,T1,COURSE,1,LOADING,20,2,N,NA,100\n", res);
    CLO3D_CHECK(res.cyclicReport.rejectedRows == 1 && res.cyclicReport.rejectionReasons.begin()->first.find("width") != std::string::npos);
    FabricCsvImporter::finalizeDatasets(res);
    const auto& s = res.datasets.at("M").cyclicSeries[0];
    CLO3D_CHECK(std::isnan(s.crossheadSpeed_mm_min) && std::isnan(s.targetExtension_pct));   // not 500 mm/min / 30% any more
    const auto& a = res.datasets.at("M").replicateAggregates[0];
    CLO3D_CHECK(a.metadataStatus == "INSUFFICIENT_METADATA" && a.groupKey.find("speed ?") != std::string::npos);
    CLO3D_CHECK(res.datasets.at("M").rateSeriesCourse.empty());   // unknown speed / target: not filed as a 30% rate series
    std::puts("PASS: no invented defaults for width, gauge, speed or target extension");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    testGrouping();
    testUncertainty();
    testProperties();
    testBindingDiagnostics();
    testNoDefaults();
    std::puts("PASS: fabric measurement aggregation");
    return 0;
}
