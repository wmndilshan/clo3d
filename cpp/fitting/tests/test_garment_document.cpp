#include "fitting/GarmentDocument.h"
#include "fitting/GarmentEngineeringAnalysis.h"
#include "serialization/ProjectFile.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

#ifndef CLO3D_DATA_DIR
#define CLO3D_DATA_DIR "D:/clo3d/data"
#endif

namespace fs = std::filesystem;
using namespace clo3d;
using namespace clo3d::doc;

static int g_checks = 0;

#define CHECK(cond)                                                                                   \
    do {                                                                                              \
        ++g_checks;                                                                                   \
        if (!(cond)) {                                                                                \
            std::cerr << "FAIL [" << __LINE__ << "]: " #cond "\n";                                    \
            return 1;                                                                                 \
        }                                                                                             \
    } while (0)

int main() {
    const fs::path tempDir = fs::temp_directory_path() / "clo3d_test_garment_document";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);

    // 1. Creation & validation across all supported document kinds
    std::string firstId;
    for (const std::string& kind : supportedGarmentKinds()) {
        GarmentDocument d = createDefault(kind);
        CHECK(d.schema == kDocumentSchema);
        CHECK(d.schemaVersion == kCurrentSchemaVersion);
        CHECK(d.revision == 1);
        CHECK(!d.documentId.empty());
        CHECK(d.documentId != firstId);
        if (firstId.empty()) firstId = d.documentId;
        CHECK(d.garmentKind == kind);
        CHECK(d.material.provenanceStatus == MaterialProvenanceStatus::Estimated);
        CHECK(std::fabs(d.simulation.collisionOffsetM - 0.008f) < 1e-7f);
        CHECK(validate(d).valid);
        CHECK(!listParameters(d).empty());
    }

    // 2. Reject invalid schemas, missing fields, wrong types, out-of-range (NO clamping), protected collisionOffsetM, unverified material
    {
        GarmentDocument d = createDefault("boxer_briefs", "Audit Boxer");
        CHECK(validate(d).valid);

        // Dry run preview does not mutate revision or field
        ParameterDelta delta{};
        doc::ValidationResult dr = setParameter(d, "inseam", 0.16, true, "agent", "unit_test", &delta);
        CHECK(dr.valid);
        CHECK(d.revision == 1);
        CHECK(std::fabs(d.boxerBriefsStyle.trouser.inseam - BoxerBriefsStyle::boxerBriefs().trouser.inseam) < 1e-6f);
        CHECK(delta.param == "inseam");

        // Out-of-range rejected strictly (no silent clamping)
        const float origWaistEase = d.boxerBriefsStyle.trouser.waistEase;
        doc::ValidationResult oob = setParameter(d, "waistEase", 0.99, false);
        CHECK(!oob.valid);
        CHECK(oob.errorCode == "OUT_OF_RANGE");
        CHECK(d.revision == 1);
        CHECK(std::fabs(d.boxerBriefsStyle.trouser.waistEase - origWaistEase) < 1e-7f);

        // NaN rejected
        doc::ValidationResult nanRes = setParameter(d, "waistEase", std::numeric_limits<double>::quiet_NaN(), false);
        CHECK(!nanRes.valid);
        CHECK(d.revision == 1);

        // Wrong type rejected
        doc::ValidationResult typeRes = setParameter(d, "waistEase", "very_tight", false);
        CHECK(!typeRes.valid);
        CHECK(typeRes.errorCode == "INVALID_TYPE");

        // Protected 8mm collisionOffsetM rejected
        doc::ValidationResult collRes = setParameter(d, "collisionOffsetM", 0.002, false);
        CHECK(!collRes.valid);
        CHECK(d.revision == 1);

        // PHYSICAL_DATA_VERIFIED without dataset file rejected
        GarmentDocument badMat = d;
        badMat.material.provenanceStatus = MaterialProvenanceStatus::PhysicalDataVerified;
        badMat.material.verifiedDatasetPath = (tempDir / "missing_dataset.csv").string();
        doc::ValidationResult matRes = validate(badMat);
        CHECK(!matRes.valid);
        CHECK(matRes.errorCode == "UNVERIFIED_MATERIAL");

        // Bad schema/version rejected in fromJson
        nlohmann::json badJson = toJson(d);
        badJson["schemaVersion"] = 99;
        GarmentDocument parsed;
        doc::ValidationResult svRes = fromJson(badJson, parsed);
        CHECK(!svRes.valid);
        CHECK(svRes.errorCode == "UNSUPPORTED_SCHEMA");

        nlohmann::json missingId = toJson(d);
        missingId.erase("documentId");
        CHECK(!fromJson(missingId, parsed).valid);
    }

    // 3. Atomic save/load round-trip, revision history & diff, legacy ProjectFile v1 migration
    {
        GarmentDocument d = createDefault("briefs", "Roundtrip Briefs");
        const GarmentDocument baseline = d;

        CHECK(setParameter(d, "waistDrop", 0.065, false, "designer", "unit_test").valid);
        CHECK(setParameter(d, "simulation.quality", "interactive", false, "designer", "unit_test").valid);
        CHECK(d.revision == 3);
        CHECK(d.revisionHistory.size() == 3);

        const auto diffs = diffParameters(baseline, d);
        bool sawWaistDrop = false, sawQuality = false;
        for (const auto& ch : diffs) {
            if (ch.param == "waistDrop") sawWaistDrop = true;
            if (ch.param == "simulation.quality") sawQuality = true;
        }
        CHECK(sawWaistDrop && sawQuality);

        const fs::path docPath = tempDir / "nested" / "briefs_project.clo3d.json";
        CHECK(saveToFile(docPath.string(), d).valid);
        // Save a second time to verify atomic overwrite leaves no stale .tmp files
        CHECK(saveToFile(docPath.string(), d).valid);

        int tmpCount = 0;
        for (const auto& entry : fs::directory_iterator(docPath.parent_path())) {
            if (entry.path().filename().string().find(".tmp.") != std::string::npos) ++tmpCount;
        }
        CHECK(tmpCount == 0);

        GarmentDocument loaded;
        CHECK(loadFromFile(docPath.string(), loaded).valid);
        CHECK(loaded.documentId == d.documentId);
        CHECK(loaded.revision == d.revision);
        CHECK(loaded.name == d.name);
        CHECK(loaded.garmentKind == "briefs");
        CHECK(std::fabs(loaded.briefsStyle.waistDrop - 0.065f) < 1e-6f);
        CHECK(loaded.simulation.quality == "interactive");
        CHECK(loaded.simulation.substeps == 4);
        CHECK(loaded.revisionHistory.size() == 3);

        // Legacy ProjectFile v1 compatibility & migration to v2
        Garment legacy;
        legacy.schemaVersion = 1;
        legacy.name = "Legacy Tee Project";
        const fs::path v1Path = tempDir / "legacy_v1.clo3d";
        CHECK(ProjectFile::save(v1Path.string(), legacy));
        int parsedVersion = 0;
        std::string parsedName;
        CHECK(ProjectFile::inspectSchemaVersion(v1Path.string(), parsedVersion, parsedName));
        CHECK(parsedVersion == 1 && parsedName == "Legacy Tee Project");

        GarmentDocument migrated;
        CHECK(loadFromFile(v1Path.string(), migrated).valid);
        CHECK(migrated.schemaVersion == kCurrentSchemaVersion);   // v1 migrates to the current schema (3 since 2026-12-04)
        CHECK(migrated.metadata.migratedFromSchemaVersion == 1);
        CHECK(migrated.garmentKind == "setin_tee");
        CHECK(migrated.name == "Legacy Tee Project");
        CHECK(!migrated.documentId.empty());
    }

    // 4. Deterministic construction & BoxerBriefs baseline fingerprint check + fitting equivalence
    const std::string dataDir = CLO3D_DATA_DIR;
    if (fs::is_directory(dataDir)) {
        GarmentDocument bbDoc = createDefault("boxer_briefs", "Baseline BB");
        CHECK(validateAssets(bbDoc, dataDir).valid);
        CHECK(!validateAssets(bbDoc, (tempDir / "nonexistent_data").string()).valid);

        clo3d::analysis::Session s = clo3d::analysis::loadSession(dataDir);
        CHECK(s.ok);
        std::string err;

        AvatarGarment docGarment;
        clo3d::analysis::CatalogEntry docEntry;
        std::string errCode;
        CHECK(clo3d::analysis::buildGarmentFromDocument(s, bbDoc, docGarment, err, &errCode, &docEntry));
        CHECK(bbDoc.construction.fingerprint == 0x40462b5dfd4e413aULL);
        CHECK(bbDoc.construction.fingerprintHex == "40462b5dfd4e413a");

        // Compare directly against registered catalog garment build & fit
        const auto* cat = clo3d::analysis::findGarment("boxer_briefs");
        CHECK(cat != nullptr);
        AvatarGarment catGarment;
        CHECK(clo3d::analysis::buildGarment(s, cat->id, catGarment, err));

        DeformableBodyCollider colA, colB;
        GarmentSimulation simA, simB;
        const auto fitDoc = clo3d::analysis::fitGarment(s, docEntry, docGarment, colA, simA);
        const auto fitCat = clo3d::analysis::fitGarment(s, *cat, catGarment, colB, simB);
        CHECK(fitDoc.fingerprint == fitCat.fingerprint);
        CHECK(fitDoc.particles == fitCat.particles);
        CHECK(fitDoc.triangles == fitCat.triangles);
        CHECK(fitDoc.seams == fitCat.seams);
        CHECK(fitDoc.gatePass == fitCat.gatePass);
        CHECK(std::fabs(fitDoc.report.maxSeamGap - fitCat.report.maxSeamGap) < 1e-7f);
        CHECK(std::fabs(fitDoc.report.strain.p95 - fitCat.report.strain.p95) < 1e-7f);

        // Modify parameter -> rebuild produces distinct valid fingerprint
        CHECK(setParameter(bbDoc, "inseam", 0.16, false, "user", "test").valid);
        AvatarGarment editedGarment;
        CHECK(clo3d::analysis::buildGarmentFromDocument(s, bbDoc, editedGarment, err, &errCode, &docEntry));
        CHECK(bbDoc.construction.fingerprint != 0x40462b5dfd4e413aULL);
        CHECK(editedGarment.sewn.warnings.empty());
    }

    fs::remove_all(tempDir, ec);
    std::cout << "PASS test_garment_document (" << g_checks << " checks)\n";
    return 0;
}
