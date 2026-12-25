// Outfit documents, garment library and pattern conversion (phase 12; PHASE_12_IMPLEMENTATION_REPORT.md).
//   1. Outfit document: create with a registered garment and a pattern garment, stable instance ids, save / load
//      round trip (identical JSON), schema v3 single-garment documents read unchanged and wrapped only explicitly.
//   2. Outfit commands: parameters, fabric assignment (physical preset change reported; visual-only edits leave the
//      construction unchanged), placement (absolute / relative / reset, bounds), layers, visibility, duplicate, remove,
//      garment_command on a pattern garment, typed errors, atomic failure leaves the document unchanged.
//   3. Invalid outfit documents are rejected (nested outfit, duplicate id, unknown fabric, shared section inside a
//      garment, out-of-range placement, outfit on schema v3).
//   4. Garment library: the new registered kinds build exactly the generator garments; conversion to an editable
//      pattern is exact for the A-line skirt and the grown-on tee (construction fingerprint identical) and refused,
//      with the reason, for closure-placed / arc-edged styles.
//   5. Outfit build: one visible garment = exactly its own document's garment; placement moves the pre-fit
//      arrangement rigidly; garments fitted in different poses are built in the composed outfit pose (phase 13;
//      phase 12 refused them with FIT_POSE_CONFLICT), which needs the avatar for the arrangement transfer.
//   6. Combined outfit (pattern A-line skirt inside, registered grown-on tee outside) assembled through the layered
//      path and fitted on the SMPL avatar: every garment present, sewing and materials carried over, per-garment
//      metrics reported (no acceptance gate exists for outfits; finite and seams closed are checked).
#include "fitting/BodyColliderSetup.h"
#include "fitting/OutfitBuilder.h"
#include "fitting/PatternCommands.h"
#include "fitting/tests/MotionClothHarness.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <chrono>
#include <cstdio>
#include <filesystem>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::doc;
using json = nlohmann::json;

namespace {
CommandResult run(GarmentDocument& d, const json& c, const DesignContext* ctx = nullptr, bool dry = false) {
    return applyDesignCommand(d, c, dry, "test", "test", ctx);
}
double ms(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const auto J = aPose.evaluation().jointPositions;
    const BodyLandmarks& L = body.landmarks;
    DesignContext ctx{&L, &J};
    const std::string tmp = (std::filesystem::temp_directory_path() / "clo3d_test_outfit").string();
    std::filesystem::create_directories(tmp);

    // 1. Outfit document.
    GarmentDocument o;
    {
        const auto t0 = std::chrono::steady_clock::now();
        const CommandResult cr = createOutfitDocument("Weekend outfit",
                                                      json::array({{{"style", "pattern"}, {"template", "aline_skirt"}, {"name", "Drafted skirt"}},
                                                                   {{"style", "fitted_tee"}, {"name", "Tee"}}}),
                                                      o, &ctx, "test", "test");
        CLO3D_CHECK(cr.ok);
        std::printf("CREATE outfit garments=2 ms=%.1f\n", ms(t0));
    }
    CLO3D_CHECK(o.garmentKind == "outfit" && o.schemaVersion == 4 && o.revision == 1 && o.revisionHistory.size() == 1);
    CLO3D_CHECK(o.instances.size() == 2 && o.instances[0].instanceId == "g1" && o.instances[1].instanceId == "g2" && o.nextInstance == 3);
    CLO3D_CHECK(o.instances[0].layer == 0 && o.instances[1].layer == 1);
    CLO3D_CHECK(o.instances[0].garment.garmentKind == "pattern" && o.instances[0].garment.pattern.pieces.size() == 2);
    CLO3D_CHECK(o.instances[0].garment.fabrics.empty() && o.fabrics.size() == 1);   // one shared library, no copies
    {
        const std::string path = tmp + "/outfit.clo3d.json";
        const auto t0 = std::chrono::steady_clock::now();
        CLO3D_CHECK(saveToFile(path, o).valid);
        const double saveMs = ms(t0);
        GarmentDocument back;
        const auto t1 = std::chrono::steady_clock::now();
        CLO3D_CHECK(loadFromFile(path, back).valid);
        std::printf("PERSIST bytes=%llu save_ms=%.1f load_ms=%.1f\n", static_cast<unsigned long long>(std::filesystem::file_size(path)), saveMs, ms(t1));
        CLO3D_CHECK(toJson(back) == toJson(o));
        CLO3D_CHECK(back.instances[1].instanceId == "g2" && back.documentId == o.documentId);
        CLO3D_CHECK(diffParameters(o, back).empty());
    }
    // A v3 single-garment document is read as a single garment (never silently an outfit); wrapping is explicit.
    {
        GarmentDocument jeans = createDefault("jeans", "Old jeans");
        json v3 = toJson(jeans);
        v3["schemaVersion"] = 3;
        GarmentDocument up;
        CLO3D_CHECK(fromJson(v3, up).valid && up.garmentKind == "jeans" && up.instances.empty() && up.metadata.migratedFromSchemaVersion == 3);
        GarmentDocument wrapped;
        CLO3D_CHECK(wrapSingleGarmentAsOutfit(up, wrapped).valid);
        CLO3D_CHECK(wrapped.garmentKind == "outfit" && wrapped.documentId == up.documentId && wrapped.instances.size() == 1 &&
                    wrapped.instances[0].garment.garmentKind == "jeans" && wrapped.revision == up.revision + 1);
        GarmentDocument again;
        CLO3D_CHECK(!wrapSingleGarmentAsOutfit(wrapped, again).valid);
        // An outfit cannot be declared in a v3 file.
        json bad = toJson(o);
        bad["schemaVersion"] = 3;
        GarmentDocument x;
        const doc::ValidationResult vr = fromJson(bad, x);
        CLO3D_CHECK(!vr.valid && vr.errorCode == "UNSUPPORTED_SCHEMA");
    }

    // 2. Commands.
    {
        const json before = toJson(o);
        CommandResult r = run(o, {{"op", "add_garment"}, {"style", "jeans"}, {"parameters", {{"inseam", 0.70}}}}, &ctx, true);
        CLO3D_CHECK(r.ok && toJson(o) == before);   // dry run: unchanged
        r = run(o, {{"op", "add_garment"}, {"style", "jeans"}, {"parameters", {{"inseam", 0.70}}}});
        CLO3D_CHECK(r.ok && r.created["instance"] == "g3" && o.revision == 2);
        r = run(o, {{"op", "set_garment_parameter"}, {"instance", "g3"}, {"parameter", "inseam"}, {"value", 0.72}});
        CLO3D_CHECK(r.ok && std::fabs(o.instances[2].garment.trouserStyle.inseam - 0.72f) < 1e-6f);
        // Typed errors; nothing changes.
        const json mid = toJson(o);
        CLO3D_CHECK(run(o, {{"op", "set_garment_parameter"}, {"instance", "g3"}, {"parameter", "inseam"}, {"value", 5.0}}).errorCode == "OUT_OF_RANGE");
        CLO3D_CHECK(run(o, {{"op", "set_garment_parameter"}, {"instance", "g3"}, {"parameter", "material.presetId"}, {"value", "denim"}}).errorCode == "UNKNOWN_PARAMETER");
        CLO3D_CHECK(run(o, {{"op", "set_garment_parameter"}, {"instance", "g9"}, {"parameter", "inseam"}, {"value", 0.7}}).errorCode == "UNKNOWN_INSTANCE");
        CLO3D_CHECK(run(o, {{"op", "add_garment"}, {"style", "saree"}}).errorCode == "UNKNOWN_STYLE");
        CLO3D_CHECK(run(o, {{"op", "add_garment"}, {"style", "pattern"}, {"template", "aline_skirt"}}).errorCode == "BODY_REQUIRED");
        CLO3D_CHECK(run(o, {{"op", "add_piece"}, {"name", "X"}, {"width", 0.2}, {"height", 0.2}}).errorCode == "USE_GARMENT_COMMAND");
        CLO3D_CHECK(run(o, {{"op", "garment_command"}, {"instance", "g3"}, {"command", {{"op", "add_piece"}, {"name", "X"}, {"width", 0.2}, {"height", 0.2}}}}).errorCode == "NOT_EDITABLE");
        CLO3D_CHECK(run(o, {{"op", "set_garment_placement"}, {"instance", "g2"}, {"dz", 0.5}}).errorCode == "OUT_OF_RANGE");
        CLO3D_CHECK(run(o, {{"op", "set_garment_layer"}, {"instance", "g2"}, {"layer", 9}}).errorCode == "OUT_OF_RANGE");
        CLO3D_CHECK(run(o, {{"op", "assign_garment_fabric"}, {"instance", "g2"}, {"fabric", "nope"}}).errorCode == "UNKNOWN_FABRIC");
        CLO3D_CHECK(run(o, {{"op", "delete_fabric"}, {"fabric", "fabric_1"}}).errorCode == "FABRIC_IN_USE");
        CLO3D_CHECK(toJson(o) == mid);
        // Remove the jeans again (fit poses differ from the skirt / tee: checked in 5).
        GarmentDocument withJeans = o;
        CLO3D_CHECK(run(o, {{"op", "remove_garment"}, {"instance", "g3"}}).ok && o.instances.size() == 2 && o.nextInstance == 4);
        // Ids are never reused.
        GarmentDocument tmpDoc = o;
        CLO3D_CHECK(run(tmpDoc, {{"op", "duplicate_garment"}, {"instance", "g2"}}).created["instance"] == "g4");

        // Fabrics: a denim fabric for the skirt pieces, a jersey for the tee. Visual edits never touch physics.
        CLO3D_CHECK(run(o, {{"op", "create_fabric"}, {"id", "denim"}, {"name", "Indigo denim"}, {"physicalPreset", "denim"}, {"color", {0.15, 0.22, 0.42}}}).ok);
        CLO3D_CHECK(run(o, {{"op", "create_fabric"}, {"id", "rose"}, {"name", "Rose jersey"}, {"physicalPreset", "cotton_jersey"}, {"color", {0.85, 0.45, 0.55}}}).ok);
        r = run(o, {{"op", "assign_garment_fabric"}, {"instance", "g1"}, {"fabric", "denim"}});
        CLO3D_CHECK(r.ok);
        r = run(o, {{"op", "assign_garment_fabric"}, {"instance", "g2"}, {"fabric", "rose"}});
        CLO3D_CHECK(r.ok && r.summary.find("unchanged") != std::string::npos);   // jersey = the tee's registered default
        CLO3D_CHECK(!componentDocument(o, o.instances[1]).material.presetOverride);
        GarmentDocument denimTee = o;
        r = run(denimTee, {{"op", "assign_garment_fabric"}, {"instance", "g2"}, {"fabric", "denim"}});
        CLO3D_CHECK(r.ok && r.summary.find("cotton_jersey -> denim") != std::string::npos && componentDocument(denimTee, denimTee.instances[1]).material.presetOverride);
        {
            AvatarGarment a, b;
            GarmentDocument c1 = componentDocument(o, o.instances[1]);
            CLO3D_CHECK(buildGarment(c1, L, J, a).valid);
            GarmentDocument recoloured = o;
            CLO3D_CHECK(run(recoloured, {{"op", "update_fabric_visual"}, {"fabric", "rose"}, {"color", {0.2, 0.8, 0.3}}, {"textureAsset", "textures/stripe.png"}, {"textureScaleM", 0.05}}).ok);
            GarmentDocument c2 = componentDocument(recoloured, recoloured.instances[1]);
            CLO3D_CHECK(buildGarment(c2, L, J, b).valid);
            CLO3D_CHECK(computeSewnFingerprint(a.sewn) == computeSewnFingerprint(b.sewn) && a.sim.stretchStiffness == b.sim.stretchStiffness &&
                        a.sim.density == b.sim.density);
            CLO3D_CHECK(recoloured.fabrics[2].visual.textureAsset == "textures/stripe.png");
        }
        // Placement: absolute, relative, reset.
        CLO3D_CHECK(run(o, {{"op", "set_garment_placement"}, {"instance", "g2"}, {"dz", 0.02}, {"yawDeg", 5.0}}).ok);
        CLO3D_CHECK(run(o, {{"op", "nudge_garment"}, {"instance", "g2"}, {"dz", 0.01}}).ok && std::fabs(o.instances[1].placement.dz - 0.03f) < 1e-6f);
        CLO3D_CHECK(run(o, {{"op", "reset_garment_placement"}, {"instance", "g2"}}).ok && o.instances[1].placement.identity());
        // Visibility and layer.
        CLO3D_CHECK(run(o, {{"op", "set_garment_visibility"}, {"instance", "g2"}, {"visible", false}}).ok && !o.instances[1].visible);
        CLO3D_CHECK(run(o, {{"op", "set_garment_visibility"}, {"instance", "g2"}, {"visible", true}}).ok);
        // garment_command on the pattern garment (the same command layer as a pattern document).
        const uint64_t hemEdge = o.instances[0].garment.pattern.pieces[0].edges[1].id, frontId = o.instances[0].garment.pattern.pieces[0].id;
        r = run(o, {{"op", "garment_command"}, {"instance", "g1"}, {"command", {{"op", "add_notch"}, {"piece", frontId}, {"edge", hemEdge}, {"t", 0.5}}}});
        CLO3D_CHECK(r.ok && o.instances[0].garment.pattern.pieces[0].edges[1].notches.size() == 1);
        CLO3D_CHECK(run(o, {{"op", "garment_command"}, {"instance", "g1"}, {"command", {{"op", "create_fabric"}, {"name", "x"}}}}).errorCode == "INVALID_COMMAND");
        // History and diff.
        CLO3D_CHECK(o.revisionHistory.back().changes.size() == 1 && o.revisionHistory.back().changes[0].param == "command.garment_command");
        const auto diffs = diffParameters(withJeans, o);
        bool sawRemoved = false, sawFabric = false;
        for (const auto& d : diffs) { sawRemoved |= d.param == "instances.g3" && d.after.is_null(); sawFabric |= d.param == "instances.g1.fabricId"; }
        CLO3D_CHECK(sawRemoved && sawFabric);
        std::printf("COMMANDS revision=%llu history=%zu\n", static_cast<unsigned long long>(o.revision), o.revisionHistory.size());
    }

    // 3. Invalid outfit documents.
    {
        const json good = toJson(o);
        GarmentDocument x;
        auto rejects = [&](json j, const char* code) {
            const doc::ValidationResult v = fromJson(j, x);
            if (v.valid || v.errorCode != code) std::printf("  expected %s, got %s (%s)\n", code, v.errorCode.c_str(), v.errorMessage.c_str());
            return !v.valid && v.errorCode == code;
        };
        json j = good; j["outfit"]["instances"][1]["instanceId"] = "g1";
        CLO3D_CHECK(rejects(j, "INVALID_OUTFIT"));
        j = good; j["outfit"]["instances"][1]["fabricId"] = "missing";
        CLO3D_CHECK(rejects(j, "INVALID_MATERIAL"));
        j = good; j["outfit"]["instances"][1]["garment"]["fabrics"] = json::array();
        CLO3D_CHECK(rejects(j, "INVALID_OUTFIT"));
        j = good; j["outfit"]["instances"][1]["garment"]["garmentKind"] = "outfit";
        CLO3D_CHECK(rejects(j, "INVALID_OUTFIT"));
        j = good; j["outfit"]["instances"][1]["placement"]["yawDeg"] = 90.0;
        CLO3D_CHECK(rejects(j, "OUT_OF_RANGE"));
        j = good; j["outfit"]["instances"][1]["garment"]["style"] = {{"chestEase", 3.0}};
        CLO3D_CHECK(!fromJson(j, x).valid);
        j = good; j["outfit"]["nextInstance"] = 2;
        CLO3D_CHECK(rejects(j, "INVALID_OUTFIT"));
        j = good; j.erase("outfit");
        CLO3D_CHECK(rejects(j, "MISSING_REQUIRED_FIELD"));
        CLO3D_CHECK(fromJson(good, x).valid);
    }

    // 4. Library: new registered kinds and conversion.
    {
        const json lib = garmentLibrary();
        size_t convertible = 0;
        for (const auto& s : lib["styles"]) if (s.contains("conversion") && s["conversion"]["convertible"].get<bool>()) ++convertible;
        CLO3D_CHECK(lib["styles"].size() == 11 && convertible == 2);
        for (const char* k : {"aline_skirt", "fitted_tee"}) {
            GarmentDocument reg = createDefault(k);
            AvatarGarment viaDoc;
            CLO3D_CHECK(buildGarment(reg, L, J, viaDoc).valid);
            const AvatarGarment gen = std::string(k) == "aline_skirt" ? AvatarGarments::skirt(L) : AvatarGarments::fittedTee(L);
            CLO3D_CHECK(computeSewnFingerprint(viaDoc.sewn) == computeSewnFingerprint(gen.sewn));
            const auto t0 = std::chrono::steady_clock::now();
            const conv::ConversionResult cr = conv::convertRegistered(reg, L, J);
            std::printf("CONVERT %s ok=%d identical=%d generator=%s pattern=%s differences=%zu ms=%.1f\n", k, cr.ok, cr.constructionIdentical,
                        hex64(cr.generatorFingerprint).c_str(), hex64(cr.patternFingerprint).c_str(), cr.settingDifferences.size(), ms(t0));
            for (const auto& d : cr.settingDifferences) std::printf("  difference %s\n", d.dump().c_str());
            CLO3D_CHECK(cr.ok && cr.constructionIdentical);
        }
        for (const char* k : {"jeans", "briefs", "boxer_briefs", "setin_tee", "blouse", "revised_skirt"}) {
            const conv::ConversionResult cr = conv::convertRegistered(createDefault(k), L, J);
            CLO3D_CHECK(!cr.ok && cr.errorCode == "CONVERSION_UNSUPPORTED");
        }
        // In an outfit: convert the registered tee, keep the original hidden.
        GarmentDocument t = o;
        CommandResult r = run(t, {{"op", "convert_garment_to_pattern"}, {"instance", "g2"}}, &ctx);
        CLO3D_CHECK(r.ok && r.created["conversion"]["constructionIdentical"].get<bool>());
        const std::string pid = r.created["instance"];
        CLO3D_CHECK(!findInstance(t, "g2")->visible && findInstance(t, pid)->garment.garmentKind == "pattern" && findInstance(t, pid)->fabricId == "rose");
        CLO3D_CHECK(run(t, {{"op", "convert_garment_to_pattern"}, {"instance", "g2"}}).errorCode == "BODY_REQUIRED");
        GarmentDocument withJeans = o;
        CLO3D_CHECK(run(withJeans, {{"op", "add_garment"}, {"style", "jeans"}}).ok);
        const json beforeConvert = toJson(withJeans);
        r = run(withJeans, {{"op", "convert_garment_to_pattern"}, {"instance", withJeans.instances.back().instanceId}}, &ctx);
        CLO3D_CHECK(toJson(withJeans) == beforeConvert);   // refused: nothing changed, nothing approximated
        std::printf("CONVERT jeans refused: %s\n", r.errorMessage.c_str());
        CLO3D_CHECK(!r.ok && r.errorCode == "CONVERSION_UNSUPPORTED" && r.errorMessage.find("closures") != std::string::npos);
    }

    // 5. Outfit build rules.
    {
        // One visible garment: exactly its own document's garment.
        GarmentDocument single = o;
        CLO3D_CHECK(run(single, {{"op", "set_garment_visibility"}, {"instance", "g1"}, {"visible", false}}).ok);
        const outfit::Plan p1 = outfit::plan(single, L, J);
        CLO3D_CHECK(p1.ok && p1.parts.size() == 1);
        DeformableBodyCollider col;
        CLO3D_CHECK(buildBodyCollider(col, body, true));
        test::poseCollider(body, col, p1.fitPoseClip);
        const outfit::Result r1 = outfit::assemble(p1, col);
        GarmentDocument teeDoc = componentDocument(single, *findInstance(single, "g2"));
        AvatarGarment tee;
        CLO3D_CHECK(buildGarment(teeDoc, L, J, tee).valid);
        CLO3D_CHECK(r1.ok && computeSewnFingerprint(r1.garment.sewn) == computeSewnFingerprint(tee.sewn));
        // Placement moves the arrangement rigidly (no change to the flat pattern or sewing).
        GarmentDocument moved = single;
        CLO3D_CHECK(run(moved, {{"op", "set_garment_placement"}, {"instance", "g2"}, {"dy", 0.02}, {"yawDeg", 10.0}}).ok);
        const outfit::Plan p2 = outfit::plan(moved, L, J);
        CLO3D_CHECK(p2.ok);
        const auto& a = p1.parts[0].garment.sewn;
        const auto& b = p2.parts[0].garment.sewn;
        CLO3D_CHECK(a.flatMesh.vertices == b.flatMesh.vertices && a.sewing.size() == b.sewing.size());
        float maxEdgeChange = 0.0f;
        for (size_t t = 0; t + 2 < a.placedMesh.indices.size(); t += 3) {
            const uint32_t i0 = a.placedMesh.indices[t], i1 = a.placedMesh.indices[t + 1];
            maxEdgeChange = std::max(maxEdgeChange, std::fabs(glm::length(a.placedMesh.vertices[i0] - a.placedMesh.vertices[i1]) -
                                                              glm::length(b.placedMesh.vertices[i0] - b.placedMesh.vertices[i1])));
        }
        CLO3D_CHECK(maxEdgeChange < 1e-5f && std::fabs((b.placedMesh.vertices[0].y - a.placedMesh.vertices[0].y) - 0.02f) < 1e-4f);
        // Mixed fitting poses (phase 13; phase 12 refused them with FIT_POSE_CONFLICT): the outfit pose is the union of the
        // garments' poses, and transferring the bind-pose garments' arrangements needs the avatar.
        GarmentDocument mixed = o;
        CLO3D_CHECK(run(mixed, {{"op", "add_garment"}, {"style", "jeans"}}).ok);
        const outfit::Plan pc = outfit::plan(mixed, L, J);
        CLO3D_CHECK(!pc.ok && pc.errorCode == "POSE_TRANSFER_NEEDS_BODY");
        const outfit::Plan pm = outfit::plan(mixed, L, J, &body);
        CLO3D_CHECK(pm.ok && pm.fitPose == "trouser_fit" && pm.fitPoseClip == MotionController::kTrouserFitClip);
        std::printf("RULES single_identical=1 placement_rigid=%.2e mixed_without_body=%s mixed_with_body=%s\n", maxEdgeChange, pc.errorMessage.c_str(),
                    pm.fitPose.c_str());
    }

    // 6. Combined outfit: pattern skirt (layer 0) + registered tee (layer 1), fitted on the avatar.
    {
        const auto t0 = std::chrono::steady_clock::now();
        const outfit::Plan p = outfit::plan(o, L, J);
        CLO3D_CHECK(p.ok && p.parts.size() == 2 && p.parts[0].instanceId == "g1" && p.parts[1].instanceId == "g2");
        const double planMs = ms(t0);
        DeformableBodyCollider col;
        CLO3D_CHECK(buildBodyCollider(col, body, true));
        test::poseCollider(body, col, p.fitPoseClip);
        const auto t1 = std::chrono::steady_clock::now();
        const outfit::Result r = outfit::assemble(p, col);
        CLO3D_CHECK(r.ok);
        const double assembleMs = ms(t1);
        const SewnGarment& s = r.garment.sewn;
        size_t vSum = 0, sewSum = 0, seamSum = 0;
        for (const auto& part : r.parts) {
            vSum += part.garment.sewn.flatMesh.vertices.size();
            sewSum += part.garment.sewn.sewing.size();
            seamSum += part.garment.sewn.seamsBuilt;
        }
        CLO3D_CHECK(s.flatMesh.vertices.size() == vSum && s.sewing.size() == sewSum && s.seamsBuilt == seamSum);
        CLO3D_CHECK(s.vertexLayer.size() == vSum && s.triangleMaterial.size() == s.flatMesh.indices.size() / 3);
        CLO3D_CHECK(r.garment.sim.materials.size() == 2 && r.garment.sim.collision.layerPairs.size() == 1);
        CLO3D_CHECK(r.parts[0].settledBeforeFinalFit && r.parts[0].stageFit.finite);
        // Per-triangle materials: the skirt is denim, the tee jersey (ESTIMATED presets).
        CLO3D_CHECK(r.garment.sim.materials[0].stretchStiffness == FabricPresets::get(FabricPresetId::Denim).stretchStiffness);
        CLO3D_CHECK(r.garment.sim.materials[1].stretchStiffness == FabricPresets::get(FabricPresetId::CottonJersey).stretchStiffness);
        size_t bands = 0;
        for (const auto& bnd : r.garment.fit.bandEdges) bands += bnd.rfind("g1:", 0) == 0;
        CLO3D_CHECK(bands == 2);   // the skirt's waist bands are re-bound in the combined fit
        for (const auto& n : r.notes) std::printf("  note %s\n", n.c_str());
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(r.garment.sewn, col, r.garment.sim));
        const auto t2 = std::chrono::steady_clock::now();
        const FitReport f = sim.fit(r.garment.fit);
        const double fitMs = ms(t2);
        CLO3D_CHECK(f.finite);
        const auto m = outfit::measure(r, sim, col);
        std::printf("OUTFIT_FIT particles=%zu triangles=%zu seams=%zu plan_ms=%.0f assemble_ms=%.0f (inner fit %.0f ms) final_fit_ms=%.0f converged=%d steps=%d\n",
                    s.flatMesh.vertices.size(), s.flatMesh.indices.size() / 3, s.seamsBuilt, planMs, assembleMs, r.parts[0].stageFit.milliseconds, fitMs,
                    f.converged, f.steps);
        std::printf("OUTFIT_FIT combined seam_gap_mm=%.3f stretch_p95=%.4f penetrating=%zu/%zu max_depth_mm=%.2f\n", 1000.0 * f.maxSeamGap, f.strain.p95,
                    f.penetration.penetrating, f.penetration.particles, 1000.0 * f.penetration.maxDepth);
        std::printf("INNER_STAGE g1 seam_gap_mm=%.3f stretch_p95=%.4f penetrating=%zu\n", 1000.0 * r.parts[0].stageFit.maxSeamGap,
                    r.parts[0].stageFit.strain.p95, r.parts[0].stageFit.penetration.penetrating);
        for (const auto& mi : m)
            std::printf("OUTFIT_GARMENT %s %s particles=%zu stretch_p95=%.4f stretch_max=%.4f seam_gap_mm=%.3f body_penetrating=%zu depth_mm=%.2f behind_inner=%zu outward=%.3f\n",
                        mi.instanceId.c_str(), mi.kind.c_str(), mi.particles, mi.stretchP95, mi.stretchMax, 1000.0 * mi.maxSeamGap, mi.bodyPenetrating,
                        1000.0 * mi.bodyMaxDepth, mi.behindInnerLayer, mi.outwardTriangleFraction);
        CLO3D_CHECK(m.size() == 2 && m[0].particles + m[1].particles == s.flatMesh.vertices.size());
        CLO3D_CHECK(f.maxSeamGap < 0.004f);   // the registered fit check's seam rule (seams closed)
    }
    std::printf("test_outfit_document: OK\n");
    return 0;
}
