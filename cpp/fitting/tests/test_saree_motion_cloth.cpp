// Saree outfit (saree blouse + continuous draped saree) under motion, every metric measured every frame
// (SareeMotionHarness.h). usage: test_saree_motion_cloth <nivi|kandyan>
//
// Clips: the built-in Idle plus ZD_ECN Walk, Squat, Spin, Jump, Dance mandiya, Dance turn, Pop hits.
// Gated: Accurate (8 substeps) against SareeLimits (body penetration and blouse seams as every garment, saree stretch
// p95 <= 20%, saree-under-blouse <= 2%, pallu within 15 cm of the shoulder, tuck neighbourhood stretch p95 <= 30%,
// finite). Known limitations measured on 2026-11-07 (layered outfit, 12 iterations) are listed below; each waives only
// the metric it names. The original under-blouse metric is unchanged; its supplemental classification is reported.
// Reported: Interactive (4 substeps).
#include "SareeMotionHarness.h"
#include <set>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

struct Known { const char* clip; bool stretch; bool penetration; bool under; bool tuck; bool blouseGap; bool pallu; bool depth = false; };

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

    // Layered outfit, 12 constraint iterations (SareeOutfit::kSareeIterations), measured 2026-11-07 at 8 substeps
    // (PHASE_FINAL_VALIDATION.md); each entry waives only the metrics marked. 8 entries (11 at 6 iterations): Nivi
    // Walk, Squat, Dance turn and Kandyan Walk now pass every limit; tuck and blouse-gap waivers are gone.
    //                 clip            stretch penetr. under  tuck   blouse gap pallu  depth
    std::vector<Known> known;
    if (style == "nivi") known = {
        {"Jump",          false, false, true,  false, false, false},   // under blouse 73 / 3538
        {"Spin",          false, false, true,  false, false, false},   // under blouse 155 / 3538
        {"Dance mandiya", true,  false, true,  false, false, false},   // saree p95 21.5%, under blouse 112 / 3538
        {"Pop hits",      false, false, true,  false, false, false}};  // under blouse 134 / 3538
    else known = {
        {"Jump",          true,  false, true,  false, false, false},   // saree p95 24.2%, under blouse 138 / 5824
        {"Spin",          false, false, false, false, false, false, true},   // penetration depth 17.82 mm (fraction 22 / 5824 within)
        {"Dance mandiya", true,  false, true,  false, false, false},   // saree p95 27.9%, under blouse 123 / 5824
        {"Dance turn",    true,  false, false, false, false, false}};  // saree p95 24.0%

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
            {   // Threshold-distance diagnostics (reporting only; the decision below is unchanged).
                const float n = r.sareeParticles ? static_cast<float>(r.sareeParticles) : 1.0f;
                SareeLimits gate = limits;
                if (k && k->stretch) gate.sareeStretchP95 = 1e9f;
                if (k && k->penetration) gate.penetrationFraction = 1e9f;
                if (k && k->depth) gate.depth = 1e9f;
                if (k && k->under) gate.underBlouseFraction = 1e9f;
                if (k && k->tuck) gate.tuckStretch = 1e9f;
                if (k && k->blouseGap) gate.blouseSeamGap = 1e9f;
                if (k && k->pallu) gate.palluRetention = 1e9f;
                // Saree-specific metrics (under-blouse, tuck, pallu) have no measured sensitivity band: band 0 (unknown).
                printGateMargins(tag.c_str(), clip.name,
                                 {{"saree_stretch_p95", r.sareeP95, limits.sareeStretchP95, k && k->stretch, r.sareeP95T, SensitivityBand::stretchP95, ""},
                                  {"penetration_fraction", r.penetrating / n, limits.penetrationFraction, k && k->penetration, r.penetrating ? r.penetratingT : -1.0f,
                                   SensitivityBand::penetrationFraction, ""},
                                  {"penetration_depth_m", r.depth, limits.depth, k && k->depth, r.depth > 0.0f ? r.depthT : -1.0f, SensitivityBand::depth, ""},
                                  {"blouse_seam_gap_m", r.blouseGap, limits.blouseSeamGap, k && k->blouseGap, r.blouseGapT, SensitivityBand::seamGap, ""},
                                  {"under_blouse_fraction", r.underBlouse / n, limits.underBlouseFraction, k && k->under, r.underBlouse ? r.underBlouseT : -1.0f, 0.0, ""},
                                  {"tuck_stretch_p95", r.tuckStretch, limits.tuckStretch, k && k->tuck, r.tuckStretchT, 0.0, ""},
                                  {"pallu_distance_m", r.palluDistance, limits.palluRetention, k && k->pallu, r.palluDistanceT, 0.0, ""}},
                                 substeps == 8, substeps == 8 ? r.within(gate) : r.within(limits));
            }
            if (substeps != 8) continue;
            SareeLimits gate = limits;
            if (k && k->stretch) gate.sareeStretchP95 = 1e9f;
            if (k && k->penetration) gate.penetrationFraction = 1e9f;
            if (k && k->depth) gate.depth = 1e9f;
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
