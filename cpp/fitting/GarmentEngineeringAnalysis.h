#pragma once
// Garment engineering analysis on the production C++ engine (2026-11-23; docs/engineering/PRODUCT_ARCHITECTURE_AND_ROADMAP.md).
//
// The application-facing entry point for "fit this garment on the avatar and play these motions, then tell me how it
// behaved". It is used by the engine CLI (cpp/tools/engine_cli.cpp), which the Python agent tools call through the
// existing engine bridge (python/cad/engine_client.py). It adds NO physics: every number comes from the same code the
// registered acceptance tests use.
//   - Garments are built exactly as test_new_garment_motion_cloth builds them (registered styles; no overrides).
//   - The fit is GarmentSimulation::fit with the garment's own FitSettings, against the overlap-aware body collider in
//     the garment's fitting pose.
//   - Each clip is played by clo3d::test::run (fitting/tests/MotionClothHarness.h), the measurement harness of every
//     motion test: every frame, the same penetration / depth / seam-gap / stretch metrics and the same Limits{}. The
//     supplementary geometric clearance report (MotionClearanceReport.h) can be requested; it is read-only.
//   - Gates: the general engineering limits (Limits{}), per metric, with the numerical sensitivity bands of GateMargins.h
//     as a NEAR_LIMIT flag. Registered waivers are REPORTED as such (the metric is still shown as over its limit); they are
//     mirrored from test_new_garment_motion_cloth.cpp and test_garment_engineering_analysis checks them against that file.
// What this is not: a physical validation. Fabric presets are estimated, the SMPL avatar's deformation is not validated
// against human measurements, and the limits are simulation engineering limits (PHYSICAL_VALIDATION_ROADMAP.md).
#include "BodyColliderSetup.h"
#include "BlouseGarments.h"
#include "BoxerBriefsGarments.h"
#include "BriefsGarments.h"
#include "GarmentDocument.h"
#include "TrouserGarments.h"
#include "tests/MotionClothHarness.h"
#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace clo3d::analysis {

struct RegisteredWaiver {
    std::string clip;
    bool stretch = false;      // stretch p95 waived for this clip
    bool fraction = false;     // penetration fraction waived for this clip
};

struct CatalogEntry {
    std::string id, name, description;
    float fitStretchGate = 0.10f;              // fitted-state stretch p95 gate of the registered test
    std::vector<RegisteredWaiver> waivers;     // registered known limitations (test_new_garment_motion_cloth.cpp)
    std::string status;                        // short, evidence-based status (PROJECT_STATE.md)
};

// The garments whose construction, fit and motion behaviour are covered by registered tests.
inline const std::vector<CatalogEntry>& catalog() {
    static const std::vector<CatalogEntry> c = {
        {"jeans", "Jeans", "Trouser block, full length, denim preset (estimated)", 0.10f,
         {{"Squat", true, false}, {"Spin", true, false}, {"Dance step", true, false}, {"Dance mandiya", true, false}, {"Dance turn", true, false}},
         "fit passes; motion stretch over the limit in 5 clips (registered known limitations)"},
        {"shorts", "Denim shorts", "Trouser block, shorts length", 0.10f, {{"Dance mandiya", true, false}, {"Spin", false, true}},
         "fit passes; 2 registered known limitations"},
        {"boxer_shorts", "Boxer shorts", "Trouser block, woven boxer style", 0.10f, {{"Dance mandiya", true, false}},
         "fit passes; 1 registered known limitation"},
        {"briefs", "Briefs", "Six-panel block with crotch gusset, close-fit knit preset (estimated)", 0.15f, {{"Spin", false, true}},
         "fit passes (provisional 15% fitted-stretch gate); 1 registered known limitation"},
        {"boxer_briefs", "Boxer briefs", "Trouser-style construction, diamond gusset, centre waist extension", 0.10f, {},
         "fit passes (p95 about 9.3%); MOTION FAILS: stretch p95 over 20% in all 11 clips (known, unresolved; physical calibration pending)"},
        {"blouse", "Women's blouse", "Blouse block, A-pose fit", 0.10f, {}, "fit and motion pass in the registered test"},
    };
    return c;
}

inline const CatalogEntry* findGarment(const std::string& id) {
    for (const auto& e : catalog()) if (e.id == id) return &e;
    return nullptr;
}

// Garment pattern and sewing fingerprint (the same FNV-1a as test_boxer_briefs_garment.cpp).
inline uint64_t garmentFingerprint(const SewnGarment& s) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) { const auto* b = static_cast<const unsigned char*>(p); for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; } };
    for (const auto* m : {&s.flatMesh, &s.placedMesh}) { mix(m->vertices.data(), m->vertices.size() * sizeof(Vec3)); mix(m->indices.data(), m->indices.size() * sizeof(uint32_t)); }
    mix(s.placedMesh.normals.data(), s.placedMesh.normals.size() * sizeof(Vec3));
    for (const auto& sp : s.sewing) { mix(&sp.a, sizeof(sp.a)); mix(&sp.b, sizeof(sp.b)); mix(&sp.seam, sizeof(sp.seam)); }
    return h;
}

// Avatar and motions. Errors are returned, never aborted on, so a caller (the CLI) can report them.
struct Session {
    bool ok = false;
    std::string error;
    std::string assetDir;
    CharacterAsset body;
    std::vector<NamedClip> clips;
};

inline Session loadBodySession(const std::string& assetDir) {
    Session s;
    s.assetDir = assetDir;
    namespace fs = std::filesystem;
    if (!fs::is_directory(assetDir + "/avatars/smpl")) { s.error = "SMPL avatar directory not found: " + assetDir + "/avatars/smpl"; return s; }
    s.body = SmplAsset::load(assetDir + "/avatars/smpl");
    if (!s.body.ok) { s.error = "SMPL avatar failed to load"; return s; }
    if (!s.body.rig.hasPoseCorrectives()) { s.error = "SMPL pose correctives missing (posedirs_207_f16.bin)"; return s; }
    s.ok = true;
    return s;
}

inline Session loadSession(const std::string& assetDir) {
    Session s = loadBodySession(assetDir);
    if (!s.ok) return s;
    namespace fs = std::filesystem;
    if (!fs::is_directory(assetDir + "/motions/zdecn")) { s.ok = false; s.error = "motion directory not found: " + assetDir + "/motions/zdecn"; return s; }
    const std::string dir = assetDir + "/motions/zdecn";
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), s.body.rig.restJoints);
        if (!loaded.ok) { s.error = "motion clip failed to load: " + file; return s; }
        s.clips.push_back(std::move(loaded.clip));
    }
    if (s.clips.empty()) { s.error = "no motion clips in " + dir; return s; }
    s.ok = true;
    return s;
}

// Builds a registered garment exactly as test_new_garment_motion_cloth does (registered style, no overrides).
inline bool buildGarment(const Session& s, const std::string& id, AvatarGarment& g, std::string& error) {
    if (id == "jeans") g = TrouserGarments::jeans(s.body.landmarks);
    else if (id == "shorts") g = TrouserGarments::shorts(s.body.landmarks);
    else if (id == "boxer_shorts") {
        g = TrouserGarments::build(s.body.landmarks, TrouserStyle::boxerShorts());
        g.sim.bodyFrictionSubstepReference = false;   // as TrouserGarments::boxerShorts / the registered test
    } else if (id == "briefs") g = BriefsGarments::build(s.body.landmarks, BriefsStyle::briefs());
    else if (id == "boxer_briefs") g = BoxerBriefsGarments::build(s.body.landmarks, BoxerBriefsStyle::boxerBriefs());
    else if (id == "blouse") {
        MotionController aPose;
        aPose.initialize(s.body.renderMesh, s.body.rig);
        aPose.holdClipPose(MotionController::kAPoseClip);
        g = BlouseGarments::blouse(s.body.landmarks, aPose.evaluation().jointPositions);
    } else { error = "unknown garment '" + id + "'"; return false; }
    if (!g.sewn.warnings.empty() || g.sewn.missingBoundarySegments != 0) {
        error = "garment construction reported " + std::to_string(g.sewn.warnings.size()) + " warnings and " +
                std::to_string(g.sewn.missingBoundarySegments) + " missing boundary segments";
        return false;
    }
    return true;
}

inline CatalogEntry catalogEntryForDocument(const doc::GarmentDocument& d) {
    if (const CatalogEntry* existing = findGarment(d.garmentKind)) {
        CatalogEntry entry = *existing;
        // If style/material was edited away from the default registered construction, keep the same fit gate
        // but annotate status truthfully as a derived garment document.
        const doc::GarmentDocument def = doc::createDefault(d.garmentKind);
        if (!doc::diffParameters(def, d).empty()) {
            entry.name = d.name;
            entry.status = "edited garment document derived from registered '" + d.garmentKind + "' generator (estimated materials)";
        }
        return entry;
    }
    if (d.garmentKind == "pattern")
        return CatalogEntry{"pattern", d.name.empty() ? "Custom pattern" : d.name, "Editable pattern document (PatternModel.h)", 0.10f, {},
                            "user-drafted pattern: not a registered garment, no registered tests or waivers; estimated materials"};
    return CatalogEntry{
        d.garmentKind,
        d.name.empty() ? d.garmentKind : d.name,
        "Parametric garment document (" + d.garmentKind + ")",
        0.10f,
        {},
        "custom garment document built via registered generator (not in registered 6-garment waiver suite)"
    };
}

inline bool buildGarmentFromDocument(const Session& s, doc::GarmentDocument& doc, AvatarGarment& g,
                                     std::string& error, std::string* errorCode = nullptr,
                                     CatalogEntry* outEntry = nullptr) {
    const doc::ValidationResult vr = doc::validate(doc);
    if (!vr.valid) {
        error = vr.errorMessage;
        if (errorCode) *errorCode = vr.errorCode;
        return false;
    }
    MotionController aPose;
    aPose.initialize(s.body.renderMesh, s.body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const doc::ValidationResult br = doc::buildGarment(doc, s.body.landmarks, aPose.evaluation().jointPositions, g);
    if (!br.valid) {
        error = br.errorMessage;
        if (errorCode) *errorCode = br.errorCode;
        return false;
    }
    if (outEntry) *outEntry = catalogEntryForDocument(doc);
    return true;
}

struct FitOutcome {
    FitReport report;
    uint64_t fingerprint = 0;
    size_t particles = 0, triangles = 0, seams = 0;
    float fitStretchGate = 0.10f;
    bool gatePass = false;              // the registered test's fit check (finite, seam gap < 4 mm, no penetration, p95 < gate)
    std::string gateDetail;
    double milliseconds = 0.0;
};

// `customPose`: a fitting pose that is not a registered clip (an outfit's composite pose, OutfitPose.h); nullptr = g.fitPoseClip.
inline FitOutcome fitGarment(const Session& s, const CatalogEntry& entry, const AvatarGarment& g, DeformableBodyCollider& collider, GarmentSimulation& fitted,
                             const NamedClip* customPose = nullptr) {
    FitOutcome o;
    const auto t0 = std::chrono::steady_clock::now();
    buildBodyCollider(collider, s.body, true);
    test::poseCollider(s.body, collider, g.fitPoseClip, customPose);
    fitted.setupSewn(g.sewn, collider, g.sim);
    o.report = fitted.fit(g.fit);
    o.fingerprint = garmentFingerprint(g.sewn);
    o.particles = fitted.solver().positions.size();
    o.triangles = g.sewn.flatMesh.indices.size() / 3;
    o.seams = g.sewn.seamsBuilt;
    o.fitStretchGate = entry.fitStretchGate;
    const FitReport& f = o.report;
    std::string why;
    if (!f.finite) why += "non-finite state; ";
    if (!(f.maxSeamGap < 0.004f)) why += "seam gap >= 4 mm; ";
    if (f.penetration.penetrating != 0) why += "particles inside the body; ";
    if (!(f.strain.p95 < entry.fitStretchGate)) why += "fitted stretch p95 >= gate; ";
    o.gatePass = why.empty();
    o.gateDetail = why.empty() ? "all fit checks pass" : why;
    o.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return o;
}

struct MetricGate {
    std::string name;
    double value = 0.0, limit = 0.0, band = 0.0;
    bool pass = false, waived = false, nearLimit = false;
    float timeSeconds = -1.0f;
};

struct ClipOutcome {
    std::string clip;
    int substeps = 8;
    test::MotionClothResult result;
    std::vector<MetricGate> gates;
    bool withinLimits = false;     // every metric within the general limits (no waiver)
    bool passWithWaivers = false;  // every non-waived metric within its limit (the registered test's decision for gated rows)
    bool nearLimit = false;        // a non-waived metric within its sensitivity band of the limit
    std::string classification;    // PASS | PASS_NEAR_LIMIT | KNOWN_LIMITATION | FAIL | FAIL_NEAR_LIMIT
    double milliseconds = 0.0;
};

inline ClipOutcome analyzeClip(const Session& s, const CatalogEntry& entry, const AvatarGarment& g, const GarmentSimulation& fitted,
                               const NamedClip& clip, int substeps, int clearanceLevel, const NamedClip* customPose = nullptr) {
    ClipOutcome o;
    o.clip = clip.name;
    o.substeps = substeps;
    const auto t0 = std::chrono::steady_clock::now();
    test::RunOptions opt;
    opt.overlapCulling = true;
    opt.substeps = substeps;
    opt.fitPoseClip = g.fitPoseClip;
    opt.fitPose = customPose;
    opt.clearanceReport = clearanceLevel;
    o.result = test::run(s.body, fitted, clip, opt);
    const test::Limits limits;
    bool waiveStretch = false, waiveFraction = false;
    for (const auto& w : entry.waivers) if (w.clip == clip.name) { waiveStretch = w.stretch; waiveFraction = w.fraction; }
    const auto& r = o.result;
    auto gate = [&](const char* name, double v, double lim, bool waived, float t, double band) {
        MetricGate m{name, v, lim, band, v <= lim, waived, std::fabs(lim - v) < band, t};
        o.gates.push_back(m);
    };
    gate("stretch_p95", r.worstP95, limits.stretchP95, waiveStretch, r.worstP95Time, test::SensitivityBand::stretchP95);
    gate("penetration_fraction", r.worstFraction, limits.fraction, waiveFraction, r.worstPenetrating > 0 ? r.worstPenetratingTime : -1.0f, test::SensitivityBand::penetrationFraction);
    gate("penetration_depth_m", r.worstDepth, limits.depth, false, r.worstDepth > 0.0f ? r.worstDepthTime : -1.0f, test::SensitivityBand::depth);
    gate("seam_gap_m", r.worstGap, limits.seamGap, false, r.worstGapTime, test::SensitivityBand::seamGap);
    o.withinLimits = r.finite && r.within(limits);
    o.passWithWaivers = r.finite;
    for (const auto& m : o.gates) {
        if (!m.pass && !m.waived) o.passWithWaivers = false;
        if (m.nearLimit && !m.waived) o.nearLimit = true;
    }
    if (o.withinLimits) o.classification = o.nearLimit ? "PASS_NEAR_LIMIT" : "PASS";
    else if (o.passWithWaivers) o.classification = "KNOWN_LIMITATION";
    else o.classification = o.nearLimit ? "FAIL_NEAR_LIMIT" : "FAIL";
    o.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return o;
}

} // namespace clo3d::analysis
