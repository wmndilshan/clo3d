// Close-fit material CSV import integrity (2026-11-21 / 2026-11-22, CLOSE_FIT_KNIT_CHARACTERIZATION_AND_INTEGRATION.md).
//
// 2026-11-21 defects (regression):
//   1. cycle_number was never parsed, so every cyclic point was cycle 1;
//   2. tensile and cyclic series were copied into EVERY material's dataset;
//   3. the result-level calibration state could only be TEST_ONLY;
//   4. the PHYSICAL_DATA_VERIFIED gate looked only at the last specimen and accepted NA / NR placeholders.
// 2026-11-22 remediation:
//   5. cyclic series keyed by (material, specimen, test_id): repeated tests, replicates and reused specimen names are kept
//      apart; every observation is accounted for (parsed or rejected with a reason);
//   6. replicate specimens are kept individually and aggregated statistically per compatible group (no concatenation);
//      incompatible groups are not merged and no constitutive curve is chosen silently;
//   7. a missing test method is UNSPECIFIED, never a (withdrawn) standard; stated methods are kept verbatim;
//   8. SHA-256 is computed over the exact bytes (FIPS 180-4 vectors) and the declared raw-file digest is checked against
//      the file; a mismatch is an error and only a verified match satisfies the PHYSICAL_DATA_VERIFIED gate.
// All data below are ILLUSTRATIVE test fixtures, not measurements of any fabric. Fixtures on the REAL_PHYSICAL_MEASUREMENT
// path only exercise the gate logic and never configure a material.
#include "physics/FabricCsvImporter.h"
#include "core/Sha256.h"
#include "core/TestCheck.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

using namespace clo3d;
namespace fs = std::filesystem;

namespace {

const char* kMetaHeader =
    "project_id,material_id,material_role,specimen_id,fabric_construction,knit_or_binding_type,laboratory_name,calibration_certificate_ref,"
    "data_origin,provenance_verified,audit_status,reviewer,review_date_iso8601,verification_date_iso8601,raw_source_file,raw_source_file_sha256\n";
const char* kSynthetic = "ILLUSTRATIVE_SYNTHETIC_FIXTURE";
const char* kReal = "REAL_PHYSICAL_MEASUREMENT";

std::string rawBytes(const std::string& spec) { return "illustrative raw instrument export for " + spec + "\r\nline 2\n"; }

std::string metaRow(const std::string& mat, const std::string& spec, const std::string& origin, const std::string& verified, const std::string& audit,
                    const std::string& reviewer = "R. Reviewer", const std::string& lab = "Lab X", const std::string& sha = "") {
    const std::string digest = sha.empty() ? Sha256::hex(rawBytes(spec)) : sha;
    return "P1," + mat + ",JERSEY_BODY," + spec + ",knit,single_jersey," + lab + ",CERT-1," + origin + "," + verified + "," + audit + "," + reviewer +
           ",2026-01-02,2026-01-03,raw_" + spec + ".bin," + digest + "\n";
}

void writeFile(const fs::path& p, const std::string& bytes) { std::ofstream f(p, std::ios::binary); f.write(bytes.data(), static_cast<std::streamsize>(bytes.size())); }

fs::path freshDir(const std::string& name) {
    const fs::path d = fs::temp_directory_path() / ("clo3d_csv_integrity_" + name);
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d);
    return d;
}

// Writes the metadata and each specimen's raw file into a fresh directory and imports it.
CsvImportResult importDir(const std::string& name, const std::string& metaRows, const std::set<std::string>& rawFor, const std::string& tensile = "",
                          const std::string& cyclic = "") {
    const fs::path d = freshDir(name);
    writeFile(d / "specimen_metadata.csv", std::string(kMetaHeader) + metaRows);
    for (const auto& s : rawFor) writeFile(d / ("raw_" + s + ".bin"), rawBytes(s));
    if (!tensile.empty()) writeFile(d / "tensile_raw_data.csv", tensile);
    if (!cyclic.empty()) writeFile(d / "cyclic_tensile_raw_data.csv", cyclic);
    return FabricCsvImporter::importFromDirectory(d.string());
}

void testSha256() {
    CLO3D_CHECK(Sha256::hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CLO3D_CHECK(Sha256::hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CLO3D_CHECK(Sha256::hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
                "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    Sha256 m;
    const std::string a1000(1000, 'a');
    for (int i = 0; i < 1000; ++i) m.update(a1000);   // one million 'a', streamed in pieces
    CLO3D_CHECK(m.finalHex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    // File hashing reads exact bytes: CRLF vs LF, trailing whitespace and encoding all change the digest.
    const fs::path d = freshDir("sha");
    writeFile(d / "lf.txt", "a,b\n1,2\n");
    writeFile(d / "crlf.txt", "a,b\r\n1,2\r\n");
    writeFile(d / "ws.txt", "a,b\n1,2 \n");
    writeFile(d / "bom.txt", "\xEF\xBB\xBF" "a,b\n1,2\n");
    writeFile(d / "empty.txt", "");
    std::string hl, hc, hw, hb, he;
    CLO3D_CHECK(Sha256::fileHex((d / "lf.txt").string(), hl) && hl == Sha256::hex("a,b\n1,2\n"));
    CLO3D_CHECK(Sha256::fileHex((d / "crlf.txt").string(), hc) && hc != hl);
    CLO3D_CHECK(Sha256::fileHex((d / "ws.txt").string(), hw) && hw != hl);
    CLO3D_CHECK(Sha256::fileHex((d / "bom.txt").string(), hb) && hb != hl);
    CLO3D_CHECK(Sha256::fileHex((d / "empty.txt").string(), he) && he == Sha256::hex(""));
    // A file larger than the 64 KiB read chunk.
    std::string big(300000, '\0');
    for (size_t i = 0; i < big.size(); ++i) big[i] = static_cast<char>((i * 131u + 7u) & 0xFF);
    writeFile(d / "big.bin", big);
    std::string hbig;
    uint64_t n = 0;
    CLO3D_CHECK(Sha256::fileHex((d / "big.bin").string(), hbig, &n) && n == big.size() && hbig == Sha256::hex(big));
    std::string none;
    CLO3D_CHECK(!Sha256::fileHex((d / "missing.bin").string(), none));
    CLO3D_CHECK(Sha256::digestsEqual(hl, std::string(hl).replace(0, 1, 1, static_cast<char>(std::toupper(hl[0])))));
    CLO3D_CHECK(!Sha256::isHexDigest("xyz") && Sha256::isHexDigest(hl));
    std::puts("PASS: SHA-256 (FIPS 180-4 vectors; exact-byte file hashing; streamed large file)");
}

void testCycleNumbers() {
    std::string cyc = "material_id,specimen_id,test_id,direction,cycle_number,phase,sample_index,displacement_mm,force_raw,force_raw_unit,specimen_width_mm,gauge_length_mm,target_extension_pct,test_method\n";
    const float slope[4] = {0.0f, 1.0f, 0.6f, 0.5f};
    int sample = 0;
    for (int c = 1; c <= 3; ++c)
        for (int k = 1; k <= 6; ++k) {
            const float d = 5.0f * k;
            cyc += "M1,S1,T1,COURSE," + std::to_string(c) + ",LOADING," + std::to_string(sample++) + "," + std::to_string(d) + "," + std::to_string(slope[c] * d) + ",N,50,100,30,EN_ISO_20932_1\n";
            cyc += "M1,S1,T1,COURSE," + std::to_string(c) + ",UNLOADING," + std::to_string(sample++) + "," + std::to_string(d) + "," + std::to_string(0.5f * slope[c] * d) + ",N,50,100,30,EN_ISO_20932_1\n";
        }
    CsvImportResult res;
    CLO3D_CHECK(FabricCsvImporter::importSpecimenMetadata(std::string(kMetaHeader) + metaRow("M1", "S1", kSynthetic, "false", "UNVERIFIED"), res));
    CLO3D_CHECK(FabricCsvImporter::importCyclicTensileRawData(cyc, res));
    CLO3D_CHECK(!res.hasErrors());
    FabricCsvImporter::finalizeDatasets(res);
    const auto& ds = res.datasets.at("M1");
    CLO3D_CHECK(ds.cyclicSeries.size() == 1);
    std::set<int> cycles;
    for (const auto& p : ds.cyclicSeries[0].points) cycles.insert(p.cycleNumber);
    CLO3D_CHECK(cycles == std::set<int>({1, 2, 3}));
    CLO3D_CHECK(std::abs(ds.courseTensileCurve.evaluateTension(0.15f) - 300.0f) < 1.0f);   // cycle 1 only
    CLO3D_CHECK(std::abs(ds.courseUnloadingCurve.evaluateTension(0.15f) - 150.0f) < 1.0f);
    const auto ready = FabricCsvImporter::assessIntegrationReadiness(ds, &res);
    CLO3D_CHECK(!ready.productionLoaderEnabled && !ready.notRepresentableBySolver.empty());   // hysteresis is stored, not simulated
    CsvImportResult bad;
    FabricCsvImporter::importCyclicTensileRawData("material_id,specimen_id,direction,cycle_number,phase,displacement_mm,force_raw,force_raw_unit,specimen_width_mm,gauge_length_mm\nM1,S1,COURSE,2.5,LOADING,1,1,N,50,100\n", bad);
    CLO3D_CHECK(bad.hasErrors() && bad.cyclicReport.rejectedRows == 1 && bad.cyclicReport.rejectionReasons.begin()->first.find("cycle number") != std::string::npos);
    CsvImportResult der;
    CLO3D_CHECK(FabricCsvImporter::importDerivedMeasurements(
        "project_id,material_id,derived_id,quantity,direction,cycle_number,statistic,value,unit,data_origin\nP1,M1,D1,RESIDUAL_EXTENSION,COURSE,5,MEAN,2.0,%,ILLUSTRATIVE_SYNTHETIC_FIXTURE\n", der));
    CLO3D_CHECK(der.datasets.at("M1").derivedMeasurements[0].cycleNumber == 5);
    std::puts("PASS: cycle numbers preserved; first-cycle curves use cycle 1 only; invalid cycle numbers rejected");
}

// Cyclic series identity and row accounting (2026-11-22).
void testCyclicSeriesPreservation() {
    const std::string h = "material_id,specimen_id,test_id,direction,cycle_number,phase,sample_index,time_from_test_start_s,displacement_mm,force_raw,force_raw_unit,crosshead_speed_mm_min,target_extension_pct,test_method,specimen_width_mm,gauge_length_mm\n";
    std::string c = h;
    int inputs = 0;
    auto row = [&](const std::string& mat, const std::string& spec, const std::string& test, int cyc, const std::string& phase, int idx, float d, float f, float speed = 500) {
        c += mat + "," + spec + "," + test + ",COURSE," + std::to_string(cyc) + "," + phase + "," + std::to_string(idx) + "," + std::to_string(0.1f * idx) + "," +
             std::to_string(d) + "," + std::to_string(f) + ",N," + std::to_string(speed) + ",30,EN_ISO_20932_1,50,100\n";
        ++inputs;
    };
    // Specimen A: two tests (T1, T2) with the same cycle numbers; unloading rows listed before loading rows in T2.
    for (int k = 0; k < 4; ++k) row("JERSEY", "A", "T1", 1, "LOADING", k, 5.0f * k, 1.0f * k);
    for (int k = 0; k < 4; ++k) row("JERSEY", "A", "T1", 2, "LOADING", 10 + k, 5.0f * k, 0.8f * k);
    for (int k = 0; k < 3; ++k) row("JERSEY", "A", "T2", 1, "UNLOADING", 100 + k, 5.0f * (3 - k), 0.4f * (3 - k));
    for (int k = 0; k < 4; ++k) row("JERSEY", "A", "T2", 1, "LOADING", 200 + k, 5.0f * k, 1.1f * k);
    // Replicate specimen B, same material and conditions.
    for (int k = 0; k < 4; ++k) row("JERSEY", "B", "T1", 1, "LOADING", k, 5.0f * k, 1.2f * k);
    // Another material reusing the specimen name "A".
    for (int k = 0; k < 4; ++k) row("WEBBING", "A", "T1", 1, "LOADING", k, 5.0f * k, 9.0f * k);
    // A slower rate series for specimen C.
    for (int k = 0; k < 4; ++k) row("JERSEY", "C", "T1", 1, "LOADING", k, 5.0f * k, 0.9f * k, 50);
    const int valid = inputs;
    // Rejected: duplicate (cycle, phase, sample_index), unreadable force, unknown phase, metadata conflict within a series.
    row("JERSEY", "A", "T1", 1, "LOADING", 2, 99.0f, 99.0f);
    c += "JERSEY,B,T1,COURSE,1,LOADING,50,5,10,abc,N,500,30,EN_ISO_20932_1,50,100\n"; ++inputs;
    c += "JERSEY,B,T1,COURSE,1,HOLDING,51,5,10,1,N,500,30,EN_ISO_20932_1,50,100\n"; ++inputs;
    c += "JERSEY,B,T1,COURSE,1,LOADING,52,5,10,1,N,2000,30,EN_ISO_20932_1,50,100\n"; ++inputs;

    CsvImportResult res;
    FabricCsvImporter::importCyclicTensileRawData(c, res);
    const IngestionReport& r = res.cyclicReport;
    std::printf("METRIC csv_cyclic input_rows=%d parsed=%d series=%d loading=%d unloading=%d rejected=%d reasons=%zu\n", r.inputRows, r.parsedObservations,
                r.series, r.loadingPoints, r.unloadingPoints, r.rejectedRows, r.rejectionReasons.size());
    CLO3D_CHECK(r.inputRows == inputs && r.parsedObservations == valid && r.rejectedRows == inputs - valid);
    CLO3D_CHECK(r.parsedObservations + r.rejectedRows + r.recoveryReadings == r.inputRows);   // nothing lost silently
    CLO3D_CHECK(r.series == 5 && r.unloadingPoints == 3 && r.loadingPoints == valid - 3);
    CLO3D_CHECK(r.rejectionReasons.size() == 4 && res.hasErrors());
    const auto& j = res.datasets.at("JERSEY");
    const auto& w = res.datasets.at("WEBBING");
    CLO3D_CHECK(j.cyclicSeries.size() == 4 && w.cyclicSeries.size() == 1);
    const CyclicTensileSeries* aT1 = nullptr;
    for (const auto& s : j.cyclicSeries) if (s.specimenId == "A" && s.testId == "T1") aT1 = &s;
    CLO3D_CHECK(aT1 && aT1->points.size() == 8 && aT1->points[0].sampleIndex == 0 && aT1->points[4].cycleNumber == 2);
    CLO3D_CHECK(std::abs(aT1->points[3].timeFromStart_s - 0.3f) < 1e-5f);   // timestamps retained
    // Every series at a speed is kept (previously one per speed).
    CLO3D_CHECK(j.rateSeriesCourse.at(500.0f).size() == 3 && j.rateSeriesCourse.at(50.0f).size() == 1);
    std::puts("PASS: cyclic series keyed by material/specimen/test; every row parsed or rejected with a reason");
}

// Replicates: kept individually, aggregated per compatible group, incompatible groups not merged (2026-11-22).
void testReplicateAggregation() {
    const std::string h = "material_id,specimen_id,test_id,direction,sample_index,displacement_mm,force_raw,force_raw_unit,specimen_width_mm,gauge_length_mm,crosshead_speed_mm_min,test_method\n";
    std::string t = h;
    // Three replicates, different sample grids and ranges: line tension = k * strain * 1000 N/m with k = 1.0, 1.2, 1.4
    // (force = k * d / 2 N on a 50 mm strip over a 100 mm gauge).
    const float k[3] = {1.0f, 1.2f, 1.4f};
    const float step[3] = {5.0f, 4.0f, 6.0f}, maxD[3] = {40.0f, 36.0f, 42.0f};
    for (int s = 0; s < 3; ++s) {
        int idx = 0;
        for (float d = step[s]; d <= maxD[s] + 1e-3f; d += step[s])
            t += "J,R" + std::to_string(s) + ",T1,COURSE," + std::to_string(idx++) + "," + std::to_string(d) + "," + std::to_string(k[s] * d / 2.0f) + ",N,50,100,100,EN_ISO_20932_1\n";
    }
    CsvImportResult res;
    CLO3D_CHECK(FabricCsvImporter::importSpecimenMetadata(std::string(kMetaHeader) + metaRow("J", "R0", kSynthetic, "false", "UNVERIFIED"), res));
    CLO3D_CHECK(FabricCsvImporter::importTensileRawData(t, res));
    CLO3D_CHECK(!res.hasErrors());
    FabricCsvImporter::finalizeDatasets(res);
    const auto& ds = res.datasets.at("J");
    CLO3D_CHECK(ds.tensileSeries.size() == 3 && ds.specimenRecord.tensile.size() == 3);
    CLO3D_CHECK(ds.tensileSeries[0].observations.size() == 8 && ds.tensileSeries[0].observations[0].force_raw_unit == "N");   // raw kept
    CLO3D_CHECK(ds.replicateAggregates.size() == 1);
    const ReplicateAggregate& a = ds.replicateAggregates[0];
    // Common domain: max of minima 0.06 .. min of maxima 0.36 (no extrapolation).
    CLO3D_CHECK(a.replicates == 3 && a.status == "OK" && std::abs(a.domainLo - 0.06f) < 1e-5f && std::abs(a.domainHi - 0.36f) < 1e-5f);
    size_t i20 = 0;
    for (size_t i = 0; i < a.strain.size(); ++i) if (std::abs(a.strain[i] - 0.20f) < 1e-5f) i20 = i;
    CLO3D_CHECK(std::abs(a.strain[i20] - 0.20f) < 1e-5f);
    // At 20%: 200, 240, 280 N/m -> mean 240, sd 40, cv 1/6, CI half-width t(0.975, 2) * 40 / sqrt(3) = 99.4.
    std::printf("METRIC csv_replicates n=%d domain=[%.2f, %.2f] grid=%zu mean@20%%=%.2f sd=%.2f cv=%.4f ci95=%.2f\n", a.replicates, a.domainLo, a.domainHi,
                a.strain.size(), a.mean[i20], a.sd[i20], a.cv[i20], a.ci95HalfWidth[i20]);
    CLO3D_CHECK(std::abs(a.mean[i20] - 240.0f) < 0.5f && std::abs(a.sd[i20] - 40.0f) < 0.5f && std::abs(a.cv[i20] - 1.0f / 6.0f) < 2e-3f);
    CLO3D_CHECK(std::abs(a.ci95HalfWidth[i20] - 4.303f * 40.0f / std::sqrt(3.0f)) < 0.5f);
    CLO3D_CHECK(std::abs(a.minimum[i20] - 200.0f) < 0.5f && std::abs(a.maximum[i20] - 280.0f) < 0.5f);
    CLO3D_CHECK(std::abs(ds.courseTensileCurve.evaluateTension(0.20f) - 240.0f) < 1.0f && ds.courseCurveSource.find("n=3") != std::string::npos);

    // Two specimens: sd and cv defined, no confidence interval (n < 3).
    const auto two = FabricCsvImporter::aggregateReplicates({{"A", "T", {{0.1f, 100.0f}, {0.2f, 200.0f}}}, {"B", "T", {{0.1f, 120.0f}, {0.2f, 240.0f}}}});
    CLO3D_CHECK(two.replicates == 2 && !std::isnan(two.sd[0]) && std::isnan(two.ci95HalfWidth[0]));
    // A single specimen keeps its own knots exactly.
    const auto one = FabricCsvImporter::aggregateReplicates({{"A", "T", {{0.15f, 300.0f}, {0.05f, 100.0f}, {0.30f, 500.0f}}}});
    CLO3D_CHECK(one.status == "SINGLE_SPECIMEN" && one.strain.size() == 3 && one.mean[1] == 300.0f && std::isnan(one.sd[1]));
    // Disjoint strain ranges: no common domain, no fabricated mean.
    const auto disjoint = FabricCsvImporter::aggregateReplicates({{"A", "T", {{0.1f, 1.0f}, {0.2f, 2.0f}}}, {"B", "T", {{0.3f, 3.0f}, {0.4f, 4.0f}}}});
    CLO3D_CHECK(disjoint.status == "NO_COMMON_DOMAIN" && disjoint.mean.empty());

    // Incompatible conditions (different speed) are separate groups, and no curve is chosen silently.
    std::string t2 = h;
    for (int s = 0; s < 2; ++s)
        for (int d = 5; d <= 30; d += 5)
            t2 += "J,S" + std::to_string(s) + ",T1,COURSE," + std::to_string(d) + "," + std::to_string(d) + "," + std::to_string(0.5f * d) + ",N,50,100," +
                  (s == 0 ? "100" : "500") + ",EN_ISO_20932_1\n";
    CsvImportResult res2;
    CLO3D_CHECK(FabricCsvImporter::importTensileRawData(t2, res2));
    FabricCsvImporter::finalizeDatasets(res2);
    const auto& d2 = res2.datasets.at("J");
    CLO3D_CHECK(d2.replicateAggregates.size() == 2 && d2.replicateAggregates[0].replicates == 1 && d2.replicateAggregates[1].replicates == 1);
    CLO3D_CHECK(d2.courseCurveSource.rfind("NOT BUILT", 0) == 0 && d2.courseTensileCurve.evaluateTension(0.1f) == FabricTensileCurve(1500.0f).evaluateTension(0.1f));
    const FabricTensileCurve chosen = FabricCsvImporter::buildCurveFromAggregate("explicit", d2.replicateAggregates[0]);
    CLO3D_CHECK(std::abs(chosen.evaluateTension(0.2f) - 200.0f) < 1.0f);
    std::puts("PASS: replicates kept individually; compatible groups aggregated (n, mean, sd, cv, CI); incompatible groups kept apart");
}

void testMethodMetadata() {
    CsvImportResult res;
    CLO3D_CHECK(FabricCsvImporter::importTensileRawData(
        "material_id,specimen_id,test_id,direction,displacement_mm,force_raw,force_raw_unit,specimen_width_mm,gauge_length_mm\nM,S1,T1,COURSE,5,1,N,50,100\n", res));
    CLO3D_CHECK(FabricCsvImporter::importTensileRawData(
        "material_id,specimen_id,test_id,direction,displacement_mm,force_raw,force_raw_unit,test_method,specimen_width_mm,gauge_length_mm\nM,S2,T1,COURSE,5,1,N,NA,50,100\nM,S3,T1,COURSE,5,1,N,EN_14704_1,50,100\n", res));
    const auto& ts = res.datasets.at("M").tensileSeries;
    CLO3D_CHECK(ts.size() == 3 && ts[0].testMethod == "UNSPECIFIED" && ts[1].testMethod == "UNSPECIFIED");
    CLO3D_CHECK(ts[2].testMethod == "EN_14704_1");   // a stated historical method is kept verbatim, not rewritten
    CLO3D_CHECK(!res.warnings.empty());
    std::puts("PASS: missing test method -> UNSPECIFIED (no standard assumed); stated methods kept verbatim");
}

void testMaterialRouting() {
    std::string tens = "material_id,specimen_id,test_id,direction,displacement_mm,force_raw,force_raw_unit,specimen_width_mm,gauge_length_mm\n";
    for (int k = 1; k <= 5; ++k) {
        tens += "JERSEY,SJ1,T1,COURSE," + std::to_string(5 * k) + "," + std::to_string(1.0f * 5 * k) + ",N,50,100\n";
        tens += "WEBBING,SW1,T1,COURSE," + std::to_string(5 * k) + "," + std::to_string(10.0f * 5 * k) + ",N,50,100\n";
    }
    CsvImportResult res;
    CLO3D_CHECK(FabricCsvImporter::importTensileRawData(tens, res));
    FabricCsvImporter::finalizeDatasets(res);
    CLO3D_CHECK(res.datasets.at("JERSEY").specimenRecord.tensile.size() == 1 && res.datasets.at("WEBBING").specimenRecord.tensile.size() == 1);
    CLO3D_CHECK(std::abs(res.datasets.at("JERSEY").courseTensileCurve.evaluateTension(0.20f) - 400.0f) < 1.0f);
    CLO3D_CHECK(std::abs(res.datasets.at("WEBBING").courseTensileCurve.evaluateTension(0.20f) - 4000.0f) < 5.0f);
    // Elastic binding records stay with their own material (2026-11-22: a B2 webbing record used to be copied into every
    // material, setting hasAlternativeB2 on the jersey as well).
    CsvImportResult b;
    CLO3D_CHECK(FabricCsvImporter::importElasticBindingRawData(
        "material_id,specimen_id,test_id,binding_construction,specimen_form,cycle_number,phase,sample_index,displacement_mm,force_raw,force_raw_unit\n"
        "JERSEY,SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,1,LOADING,0,10,1,N\n"
        "JERSEY,SB1,T1,SELF_FABRIC_JERSEY,FINISHED_BAND,2,LOADING,1,10,0.8,N\n"
        "WEBBING,SB2,T1,WOVEN_ELASTIC_WEBBING,STRIP,1,LOADING,0,10,5,N\n", b));
    CLO3D_CHECK(!b.hasErrors());
    const auto& bj = b.datasets.at("JERSEY");
    const auto& bw = b.datasets.at("WEBBING");
    CLO3D_CHECK(bj.bindingRecords.size() == 1 && bj.hasBaselineB1 && !bj.hasAlternativeB2);
    CLO3D_CHECK(bw.bindingRecords.size() == 1 && bw.hasAlternativeB2 && !bw.hasBaselineB1);
    CLO3D_CHECK(bj.bindingRecords[0].rawCurve.size() == 2 && bj.bindingRecords[0].rawCurve[1].cycleNumber == 2);
    std::puts("PASS: tensile, cyclic and elastic-binding records stay with their own material");
}

void testProvenanceAndRawDigests() {
    using S = MaterialCalibrationState;
    auto stateOf = [](const CsvImportResult& r, const std::string& mat) { return r.datasets.at(mat).calibrationState; };
    // Complete audit trail and raw files that match their declared digests: verified, and the result follows.
    CsvImportResult ok = importDir("ok", metaRow("M", "S1", kReal, "true", "VERIFIED") + metaRow("M", "S2", kReal, "true", "VERIFIED"), {"S1", "S2"});
    CLO3D_CHECK(ok.success && stateOf(ok, "M") == S::PHYSICAL_DATA_VERIFIED && ok.calibrationState == S::PHYSICAL_DATA_VERIFIED);
    CLO3D_CHECK(ok.datasets.at("M").specimenAudits[0].rawDigestStatus == "VERIFIED_MATCH");
    CLO3D_CHECK(ok.inputFiles.size() == 1 && ok.inputFiles[0].sha256.size() == 64);   // the metadata CSV's own fingerprint
    // One byte changed in a raw file: integrity failure (error), not verified.
    {
        const fs::path d = freshDir("tampered");
        writeFile(d / "specimen_metadata.csv", std::string(kMetaHeader) + metaRow("M", "S1", kReal, "true", "VERIFIED"));
        std::string raw = rawBytes("S1");
        raw[5] ^= 0x01;
        writeFile(d / "raw_S1.bin", raw);
        CsvImportResult r = FabricCsvImporter::importFromDirectory(d.string());
        const auto& a = r.datasets.at("M").specimenAudits[0];
        CLO3D_CHECK(!r.success && r.hasErrors() && a.rawDigestStatus == "MISMATCH" && a.computedRawSha256 == Sha256::hex(raw));
        CLO3D_CHECK(stateOf(r, "M") == S::MEASURED_UNVERIFIED);
    }
    // Line endings converted (CRLF -> LF) after the digest was taken: mismatch.
    {
        const fs::path d = freshDir("lineendings");
        writeFile(d / "specimen_metadata.csv", std::string(kMetaHeader) + metaRow("M", "S1", kReal, "true", "VERIFIED"));
        std::string raw = rawBytes("S1");
        raw.erase(raw.find('\r'), 1);
        writeFile(d / "raw_S1.bin", raw);
        CsvImportResult r = FabricCsvImporter::importFromDirectory(d.string());
        CLO3D_CHECK(r.datasets.at("M").specimenAudits[0].rawDigestStatus == "MISMATCH" && stateOf(r, "M") == S::MEASURED_UNVERIFIED);
    }
    // Raw file absent: not verifiable -> not verified.
    CsvImportResult missing = importDir("missing", metaRow("M", "S1", kReal, "true", "VERIFIED"), {});
    CLO3D_CHECK(missing.datasets.at("M").specimenAudits[0].rawDigestStatus == "FILE_NOT_FOUND" && stateOf(missing, "M") == S::MEASURED_UNVERIFIED);
    // Malformed declared digest.
    CsvImportResult malformed = importDir("malformed", metaRow("M", "S1", kReal, "true", "VERIFIED", "R. Reviewer", "Lab X", "xyz"), {"S1"});
    CLO3D_CHECK(malformed.datasets.at("M").specimenAudits[0].rawDigestStatus == "MALFORMED_EXPECTED_DIGEST" && stateOf(malformed, "M") == S::MEASURED_UNVERIFIED);
    // No declared digest: the computed one is recorded as a fingerprint, but nothing is verified.
    CsvImportResult nodigest = importDir("nodigest", metaRow("M", "S1", kReal, "true", "VERIFIED", "R. Reviewer", "Lab X", "NA"), {"S1"});
    const auto& nd = nodigest.datasets.at("M").specimenAudits[0];
    CLO3D_CHECK(nd.rawDigestStatus == "NO_EXPECTED_DIGEST" && nd.computedRawSha256 == Sha256::hex(rawBytes("S1")) && stateOf(nodigest, "M") == S::MEASURED_UNVERIFIED);
    // A matching digest is integrity, not verification: an unverified audit stays unverified.
    CsvImportResult intact = importDir("intact_unverified", metaRow("M", "S1", kReal, "false", "UNVERIFIED"), {"S1"});
    CLO3D_CHECK(intact.datasets.at("M").specimenAudits[0].rawDigestStatus == "VERIFIED_MATCH" && stateOf(intact, "M") == S::MEASURED_UNVERIFIED);
    // String-only import (no files): the digest cannot be checked, so the material cannot be verified.
    CsvImportResult strOnly;
    CLO3D_CHECK(FabricCsvImporter::importSpecimenMetadata(std::string(kMetaHeader) + metaRow("M", "S1", kReal, "true", "VERIFIED"), strOnly));
    FabricCsvImporter::finalizeDatasets(strOnly);
    CLO3D_CHECK(stateOf(strOnly, "M") == S::MEASURED_UNVERIFIED && strOnly.datasets.at("M").verificationBlockers.back().find("NOT_CHECKED") != std::string::npos);
    // 2026-11-21 gate cases, now with verified raw files so that only the named field blocks.
    CsvImportResult lastRow = importDir("lastrow", metaRow("M", "S1", kReal, "false", "UNVERIFIED") + metaRow("M", "S2", kReal, "true", "VERIFIED"), {"S1", "S2"});
    CLO3D_CHECK(stateOf(lastRow, "M") == S::MEASURED_UNVERIFIED && lastRow.datasets.at("M").verificationBlockers.front().rfind("S1:", 0) == 0);
    CsvImportResult noReviewer = importDir("noreviewer", metaRow("M", "S1", kReal, "true", "VERIFIED", "NA"), {"S1"});
    const auto& nb = noReviewer.datasets.at("M").verificationBlockers;
    CLO3D_CHECK(stateOf(noReviewer, "M") == S::MEASURED_UNVERIFIED && nb.size() == 1 && nb[0] == "S1: Missing reviewer");
    CsvImportResult noLab = importDir("nolab", metaRow("M", "S1", kReal, "true", "VERIFIED", "R. Reviewer", "NR"), {"S1"});
    CLO3D_CHECK(stateOf(noLab, "M") == S::MEASURED_UNVERIFIED);
    CsvImportResult mixed = importDir("mixed", metaRow("M", "S1", kReal, "true", "VERIFIED") + metaRow("M", "S2", "SYNTHETIC_SIMULATED", "true", "VERIFIED"), {"S1", "S2"});
    CLO3D_CHECK(stateOf(mixed, "M") == S::TEST_ONLY);
    CsvImportResult lit = importDir("lit", metaRow("M", "S1", "PUBLISHED_LITERATURE_SUMMARY", "true", "VERIFIED"), {"S1"});
    CLO3D_CHECK(stateOf(lit, "M") == S::MEASURED_UNVERIFIED);
    CsvImportResult two = importDir("two", metaRow("A", "S1", kReal, "true", "VERIFIED") + metaRow("B", "S2", kReal, "false", "UNVERIFIED"), {"S1", "S2"});
    CLO3D_CHECK(stateOf(two, "A") == S::PHYSICAL_DATA_VERIFIED && two.calibrationState == S::MEASURED_UNVERIFIED);
    CsvImportResult empty;
    FabricCsvImporter::finalizeDatasets(empty);
    CLO3D_CHECK(empty.calibrationState == S::TEST_ONLY);
    // Integration readiness is a report: a verified dataset without directional curves is not ready, and the production
    // loader is never enabled by the importer.
    const auto ready = FabricCsvImporter::assessIntegrationReadiness(ok.datasets.at("M"), &ok);
    CLO3D_CHECK(!ready.productionLoaderEnabled && !ready.allChecksPass());
    bool checksumsPass = false, curvesPass = true;
    for (const auto& c : ready.checks) { if (c.name == "raw_checksums_verified") checksumsPass = c.pass; if (c.name == "course_and_wale_curves") curvesPass = c.pass; }
    CLO3D_CHECK(checksumsPass && !curvesPass);
    std::puts("PASS: raw-file SHA-256 checked against the bytes; verification requires a verified match plus the full audit trail");
}

// The CSV buffer that is hashed is the buffer that is parsed: changing the file afterwards does not affect the result.
void testSnapshot() {
    const fs::path d = freshDir("snapshot");
    const std::string meta = std::string(kMetaHeader) + metaRow("M", "S1", kSynthetic, "false", "UNVERIFIED");
    writeFile(d / "specimen_metadata.csv", meta);
    CsvImportResult r = FabricCsvImporter::importFromDirectory(d.string());
    writeFile(d / "specimen_metadata.csv", meta + metaRow("M", "S9", kSynthetic, "false", "UNVERIFIED"));   // file changes after import
    CLO3D_CHECK(r.inputFiles.size() == 1 && r.inputFiles[0].sha256 == Sha256::hex(meta) && r.inputFiles[0].bytes == meta.size());
    CLO3D_CHECK(r.datasets.at("M").specimenAudits.size() == 1);
    std::puts("PASS: imported CSV fingerprint matches the parsed bytes (single snapshot)");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    testSha256();
    testCycleNumbers();
    testCyclicSeriesPreservation();
    testReplicateAggregation();
    testMethodMetadata();
    testMaterialRouting();
    testProvenanceAndRawDigests();
    testSnapshot();
    std::puts("PASS: fabric CSV import integrity");
    return 0;
}
