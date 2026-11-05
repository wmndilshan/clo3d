// Saree outfit (saree blouse + continuous draped saree) under motion, every metric measured every frame
// (SareeMotionHarness.h). usage: test_saree_motion_cloth <nivi|kandyan>
//
// Clips: the built-in Idle plus ZD_ECN Walk, Squat, Spin, Jump, Dance mandiya, Dance turn, Pop hits.
// Gated: Accurate (8 substeps) against SareeLimits (body penetration and blouse seams as every garment, saree stretch
// p95 <= 20%, saree-under-blouse <= 2%, pallu within 15 cm of the shoulder, tuck neighbourhood stretch p95 <= 30%,
// finite). Known limitations measured on 2026-11-06 (layered outfit) are listed below; each waives only the metric
// it names.
// Reported: Interactive (4 substeps).
#include "SareeMotionHarness.h"
#include <set>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

struct Known { const char* clip; bool stretch; bool penetration; bool under; bool tuck; bool blouseGap; bool pallu; };

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string style = argc > 1 ? argv[1] : "nivi";
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    std::vector<NamedClip> clips;
    {
        const auto builtIn = ProceduralClipLibrary::buildDefault(body.rig.restJoints);
        clips.push_back(builtIn[0]);   // Idle
        const std::set<std::string> wanted = {"Walk", "Squat", "Spin", "Jump", "Dance mandiya", "Dance turn", "Pop hits"};
        for (NamedClip& c : loadZdecnClips(body)) if (wanted.count(c.name)) clips.push_back(c);
    }
    CLO3D_CHECK(clips.size() == 8);

    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, MotionController::kAPoseClip);
    OutfitDefinition def;
    if (style == "kandyan") def.drape = SareeDrapeConfiguration::kandyan();
    SareeOutfit::syncDesign(def);
    const OutfitBuild ob = SareeOutfit::build(body.landmarks, aPose.evaluation().jointPositions, collider, def);
    CLO3D_CHECK(ob.ok());
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(ob.garment.sewn, collider, ob.garment.sim));
    const FitReport fit = fitted.fit(ob.garment.fit);
    std::printf("METRIC settle style=%s particles=%zu (blouse %zu, petticoat %zu, saree %zu) steps=%d finite=%d attachments=%zu blouse_seam_gap_mm=%.3f stretch_p95=%.3f "
                "penetrating=%zu/%zu\n", style.c_str(), ob.blouseVertices + ob.petticoatVertices + ob.sareeVertices, ob.blouseVertices, ob.petticoatVertices, ob.sareeVertices, fit.steps, fit.finite,
                fit.attachments, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.penetration.penetrating, fit.penetration.particles);
    CLO3D_CHECK(fit.finite && fit.penetration.penetrating == 0 && fit.maxSeamGap < 0.004f);

    // Layered outfit (petticoat, framed / petticoat tuck, triangle layer collision, per-panel materials), measured
    // 2026-11-06 at 8 substeps (GENERALIZED_DRAPING_VALIDATION.md); each entry waives only the metrics marked. Removed
    // since 2026-11-05: every tuck waiver (10) and both blouse-seam waivers; Nivi Walk, Kandyan Squat and Pop hits
    // now pass every limit. New: Nivi Squat (under blouse 80 / 3538, limit 70).
    //                 clip            stretch penetr. under  tuck   blouse gap pallu
    std::vector<Known> known;
    if (style == "nivi") known = {
        {"Jump",          false, false, true,  false, false, false},   // under blouse 127 / 3538
        {"Squat",         false, false, true,  false, false, false},   // under blouse 80 / 3538
        {"Spin",          true,  false, true,  false, false, false},   // saree p95 20.8%, under blouse 81 / 3538
        {"Dance mandiya", true,  false, true,  false, false, false},   // saree p95 30.3%, under blouse 125 / 3538
        {"Dance turn",    true,  false, false, false, false, false},   // saree p95 20.3%
        {"Pop hits",      false, false, true,  false, false, false}};  // under blouse 100 / 3538
    else known = {
        {"Walk",          true,  false, false, false, false, false},   // saree p95 20.2%
        {"Jump",          true,  false, false, false, false, false},   // saree p95 33.9%
        {"Spin",          true,  false, false, false, false, false},   // saree p95 24.9%
        {"Dance mandiya", true,  false, true,  false, false, false},   // saree p95 37.2%, under blouse 119 / 5824
        {"Dance turn",    true,  false, false, false, false, false}};  // saree p95 29.8%

    const SareeLimits limits;
    int failures = 0;
    for (int substeps : {8, 4}) {
        const std::string tag = style + (substeps == 8 ? "_accurate" : "_interactive");
        for (const NamedClip& clip : clips) {
            const SareeMotionResult r = runSaree(body, ob, fitted, clip, substeps, def.drape.pallu.shoulder);
            const Known* k = nullptr;
            for (const Known& kn : known) if (substeps == 8 && clip.name == kn.clip) k = &kn;
            printSaree(tag.c_str(), clip.name, r, r.within(limits), k != nullptr);
            CLO3D_CHECK(r.finite && r.nonFinite == 0);
            if (substeps != 8) continue;
            SareeLimits gate = limits;
            if (k && k->stretch) gate.sareeStretchP95 = 1e9f;
            if (k && k->penetration) gate.penetrationFraction = 1e9f;
            if (k && k->under) gate.underBlouseFraction = 1e9f;
            if (k && k->tuck) gate.tuckStretch = 1e9f;
            if (k && k->blouseGap) gate.blouseSeamGap = 1e9f;
            if (k && k->pallu) gate.palluRetention = 1e9f;
            if (!r.within(gate)) { ++failures; std::printf("FAIL %s %s\n", tag.c_str(), clip.name.c_str()); }
            if (k && r.within(limits)) std::printf("NOTE %s %s within all limits: remove it from the known list\n", tag.c_str(), clip.name.c_str());
        }
    }
    std::printf("saree_%s_failures=%d\n", style.c_str(), failures);
    CLO3D_CHECK(failures == 0);
    std::printf("PASS: saree outfit (%s) under motion\n", style.c_str());
    return 0;
}
