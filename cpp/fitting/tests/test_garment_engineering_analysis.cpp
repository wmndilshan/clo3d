// The application-facing analysis module (fitting/GarmentEngineeringAnalysis.h, used by the engine CLI and the agent
// tools) reproduces the registered test path exactly and carries the registered waivers unchanged (2026-11-23,
// PRODUCT_ARCHITECTURE_AND_ROADMAP.md).
//   1. Catalog waivers == the known-limitation lists of test_new_garment_motion_cloth.cpp (parsed from that source).
//   2. Construction: boxer briefs builds with the adopted fingerprint 40462b5dfd4e413a; an unknown garment is rejected.
//   3. Errors are returned, not aborted on: a missing asset directory gives ok=false with a message.
//   4. Engine path == registered path, bit for bit: briefs fitted by analysis::fitGarment equals setupSewn + fit; the
//      Jump clip through analysis::analyzeClip equals test::run with the registered RunOptions; the classification
//      agrees with Limits{} and the waivers.
#include "fitting/GarmentEngineeringAnalysis.h"
#include <cstring>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::analysis;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // 1. Waivers mirror the registered test.
    {
        std::ifstream in(std::string(CLO3D_ASSET_DIR) + "/../cpp/fitting/tests/test_new_garment_motion_cloth.cpp");
        CLO3D_CHECK(in.good());
        std::stringstream ss;
        ss << in.rdbuf();
        const std::string src = ss.str();
        for (const auto& e : catalog()) {
            const std::string key = "garment == \"" + e.id + "\"";
            const size_t at = src.find(key);
            CLO3D_CHECK(at != std::string::npos);
            const size_t end = src.find("} else", at + key.size());
            const std::string block = src.substr(at, end - at);
            std::set<std::string> expected, got;
            const size_t knownAt = block.find("known = {");
            if (knownAt != std::string::npos) {
                const std::string list = block.substr(knownAt, block.find(';', knownAt) - knownAt);
                const std::regex triple("\\{\"([^\"]+)\", (true|false), (true|false)\\}");
                for (std::sregex_iterator it(list.begin(), list.end(), triple), stop; it != stop; ++it)
                    expected.insert((*it)[1].str() + "|" + (*it)[2].str() + "|" + (*it)[3].str());
            }
            for (const auto& w : e.waivers) got.insert(w.clip + "|" + (w.stretch ? "true" : "false") + "|" + (w.fraction ? "true" : "false"));
            std::printf("WAIVERS %s registered=%zu catalog=%zu\n", e.id.c_str(), expected.size(), got.size());
            CLO3D_CHECK(expected == got);
        }
    }
    // 3. Missing assets: an error, not an abort.
    {
        const Session bad = loadSession(std::string(CLO3D_ASSET_DIR) + "/does_not_exist");
        CLO3D_CHECK(!bad.ok && !bad.error.empty());
    }
    const Session s = loadSession(CLO3D_ASSET_DIR);
    CLO3D_CHECK(s.ok && s.clips.size() == 11);
    // 2. Construction.
    {
        AvatarGarment g;
        std::string err;
        CLO3D_CHECK(buildGarment(s, "boxer_briefs", g, err));
        CLO3D_CHECK(garmentFingerprint(g.sewn) == 0x40462b5dfd4e413aull);
        AvatarGarment bad;
        CLO3D_CHECK(!buildGarment(s, "tee", bad, err) && !err.empty());
        CLO3D_CHECK(findGarment("tee") == nullptr && findGarment("briefs") != nullptr);
    }
    // 4. Engine path == registered path.
    const CatalogEntry& entry = *findGarment("briefs");
    AvatarGarment g;
    std::string err;
    CLO3D_CHECK(buildGarment(s, "briefs", g, err));
    DeformableBodyCollider colA;
    GarmentSimulation fittedA;
    const FitOutcome fo = fitGarment(s, entry, g, colA, fittedA);
    CLO3D_CHECK(fo.report.finite && fo.gatePass);
    // Registered flow (test_new_garment_motion_cloth): build collider, pose it, setupSewn, fit.
    const AvatarGarment g2 = BriefsGarments::build(s.body.landmarks, BriefsStyle::briefs());
    DeformableBodyCollider colB;
    CLO3D_CHECK(buildBodyCollider(colB, s.body, true));
    test::poseCollider(s.body, colB, g2.fitPoseClip);
    GarmentSimulation fittedB;
    CLO3D_CHECK(fittedB.setupSewn(g2.sewn, colB, g2.sim));
    const FitReport fitB = fittedB.fit(g2.fit);
    CLO3D_CHECK(fittedA.solver().positions.size() == fittedB.solver().positions.size());
    CLO3D_CHECK(std::memcmp(fittedA.solver().positions.data(), fittedB.solver().positions.data(), fittedA.solver().positions.size() * sizeof(Vec3)) == 0);
    CLO3D_CHECK(fo.report.strain.p95 == fitB.strain.p95 && fo.report.maxSeamGap == fitB.maxSeamGap);
    const NamedClip* jump = nullptr;
    for (const auto& c : s.clips) if (c.name == "Jump") jump = &c;
    CLO3D_CHECK(jump != nullptr);
    const ClipOutcome co = analyzeClip(s, entry, g, fittedA, *jump, 4, 0);
    test::RunOptions opt;
    opt.overlapCulling = true;
    opt.substeps = 4;
    opt.fitPoseClip = g2.fitPoseClip;
    const test::MotionClothResult rb = test::run(s.body, fittedB, *jump, opt);
    const auto& ra = co.result;
    CLO3D_CHECK(std::memcmp(ra.finalPositions.data(), rb.finalPositions.data(), ra.finalPositions.size() * sizeof(Vec3)) == 0);
    CLO3D_CHECK(ra.worstP95 == rb.worstP95 && ra.worstFraction == rb.worstFraction && ra.worstDepth == rb.worstDepth && ra.worstGap == rb.worstGap);
    CLO3D_CHECK(co.withinLimits == rb.within(test::Limits{}));
    CLO3D_CHECK(co.gates.size() == 4);
    CLO3D_CHECK((co.classification == "PASS" || co.classification == "PASS_NEAR_LIMIT") == co.withinLimits);
    CLO3D_CHECK(!co.result.clearance.measured);
    std::printf("METRIC garment_engineering_analysis fit_p95=%.4f fingerprint=%016llx jump_interactive_p95=%.4f class=%s identical_to_registered_path=1\n",
                fo.report.strain.p95, static_cast<unsigned long long>(fo.fingerprint), ra.worstP95, co.classification.c_str());
    std::printf("test_garment_engineering_analysis passed\n");
    return 0;
}
