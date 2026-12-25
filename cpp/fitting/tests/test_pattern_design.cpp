// Editable pattern documents and the unified design commands (2026-12-04; UNIFIED_PATTERN_DESIGN_ARCHITECTURE.md).
//   1. Template A-line skirt from SMPL landmarks: valid, 2 pieces, 2 seams, 2 band edges.
//   2. Commands: dry run leaves the document unchanged; commits bump the revision with a history entry; every
//      geometry / sewing / construction / placement / fabric / scene command; typed errors for bad input.
//   3. Invalid geometry is rejected and the document is unchanged (self-intersection, duplicate point, degenerate
//      edge, seam length mismatch, sewn edge split).
//   4. Fabric library: visual edits leave the physical preset (and the construction) unchanged and vice versa;
//      provenance cannot be promoted without a dataset; an in-use fabric cannot be deleted.
//   5. Persistence: save / load round trip of pattern, fabrics and scene; a v2 file is read and upgraded; parametric
//      documents reject pattern commands.
//   6. Construction through SewnGarmentBuilder: no warnings, all boundary segments, seams paired, bands bound, mixed
//      fabrics -> per-triangle materials; the BoxerBriefs document still builds the adopted fingerprint.
//   7. Fit on the SMPL avatar (GarmentSimulation::fit): finite, seams closed.
#include "fitting/BodyColliderSetup.h"
#include "fitting/PatternCommands.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::doc;
using json = nlohmann::json;

namespace {
CommandResult run(GarmentDocument& d, const json& c, bool dry = false) { return applyDesignCommand(d, c, dry, "test", "test"); }
bool hasIssue(const std::vector<pat::Issue>& is, const std::string& code) { for (const auto& i : is) if (i.code == code) return true; return false; }
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const auto J = aPose.evaluation().jointPositions;

    // 1. Template.
    GarmentDocument d;
    CLO3D_CHECK(createPatternDocument("aline_skirt", body.landmarks, d, "Test skirt").valid);
    CLO3D_CHECK(d.garmentKind == "pattern" && d.schemaVersion == kCurrentSchemaVersion && d.revision == 1);   // 4 since phase 12
    CLO3D_CHECK(d.pattern.pieces.size() == 2 && d.pattern.seams.size() == 2 && d.fabrics.size() == 1);
    CLO3D_CHECK(!pat::hasErrors(patternIssues(d)));
    int bands = 0;
    for (const auto& p : d.pattern.pieces) for (const auto& e : p.edges) bands += e.band;
    CLO3D_CHECK(bands == 2);
    const uint64_t front = d.pattern.pieces[0].id, back = d.pattern.pieces[1].id;
    const uint64_t frontHem = d.pattern.pieces[0].edges[1].id;
    std::printf("TEMPLATE pieces=2 seams=2 waist_m=%.3f hem_m=%.3f\n", pat::edgeLength(d.pattern.pieces[0], 3) * 2, pat::edgeLength(d.pattern.pieces[0], 1) * 2);

    // 2. Dry run vs commit.
    {
        const json before = toJson(d);
        const CommandResult pr = run(d, {{"op", "add_notch"}, {"piece", front}, {"edge", frontHem}, {"t", 0.5}}, true);
        CLO3D_CHECK(pr.ok && toJson(d) == before && d.revision == 1);
        const CommandResult cr = run(d, {{"op", "add_notch"}, {"piece", front}, {"edge", frontHem}, {"t", 0.5}});
        CLO3D_CHECK(cr.ok && d.revision == 2 && cr.revisionAfter == 2);
        CLO3D_CHECK(d.revisionHistory.back().actor == "test" && d.revisionHistory.back().changes.front().param == "command.add_notch");
        CLO3D_CHECK(d.pattern.pieces[0].edges[1].notches.size() == 1);
    }
    // Typed errors leave the document unchanged.
    {
        const json before = toJson(d);
        for (const json& bad : {json{{"op", "explode"}}, json{{"op", "add_notch"}, {"piece", front}, {"edge", frontHem}},
                                json{{"op", "add_notch"}, {"piece", 99999}, {"edge", frontHem}, {"t", 0.3}},
                                json{{"op", "add_notch"}, {"piece", front}, {"edge", frontHem}, {"t", 1.5}},
                                json{{"op", "move_vertex"}, {"piece", front}, {"vertex", d.pattern.pieces[0].vertices[0].id}, {"to", "x"}},
                                json{{"op", "set_placement"}, {"piece", front}, {"radius", 5.0}},
                                json{{"op", "set_scene"}, {"camera", "drone"}}, json{{"op", "assign_fabric"}, {"fabric", "nope"}},
                                json{{"op", "set_fit_pose"}, {"pose", "handstand"}}}) {
            const CommandResult r = run(d, bad);
            CLO3D_CHECK(!r.ok && !r.errorCode.empty());
            std::printf("REJECT %-14s %-20s %s\n", bad.value("op", std::string("?")).c_str(), r.errorCode.c_str(), r.errorMessage.substr(0, 70).c_str());
        }
        CLO3D_CHECK(toJson(d) == before);
    }

    // 3. Invalid geometry.
    {
        const json before = toJson(d);
        const auto& f = d.pattern.pieces[0];
        // Bow-tie: move the bottom-left corner beyond the bottom-right one.
        CommandResult r = run(d, {{"op", "move_vertex"}, {"piece", front}, {"vertex", f.vertices[1].id}, {"to", json::array({f.vertices[2].p.x + 0.3f, f.vertices[2].p.y + 0.4f})}});
        CLO3D_CHECK(!r.ok && r.errorCode == "INVALID_PATTERN" && hasIssue(r.issues, "SELF_INTERSECTION"));
        r = run(d, {{"op", "move_vertex"}, {"piece", front}, {"vertex", f.vertices[1].id}, {"to", pat::v2j(f.vertices[2].p)}});
        CLO3D_CHECK(!r.ok && (hasIssue(r.issues, "DUPLICATE_POINT") || hasIssue(r.issues, "DEGENERATE_EDGE")));
        // Splitting a sewn edge is refused (the seam would lose its partner geometry).
        r = run(d, {{"op", "insert_vertex"}, {"piece", front}, {"edge", f.edges[0].id}, {"t", 0.5}});
        CLO3D_CHECK(!r.ok && r.errorCode == "EDGE_SEWN");
        // Sewing the short waist to the long hem: > 25 % length difference.
        r = run(d, {{"op", "add_seam"}, {"a", {{"piece", front}, {"edge", f.edges[3].id}}}, {"b", {{"piece", back}, {"edge", d.pattern.pieces[1].edges[1].id}}}});
        CLO3D_CHECK(!r.ok && hasIssue(r.issues, "SEAM_LENGTH_MISMATCH"));
        CLO3D_CHECK(toJson(d) == before);
    }

    // Geometry editing on a new piece (pocket): add, split, curve, move, join, mirror, duplicate, rotate, translate.
    {
        CommandResult r = run(d, {{"op", "add_piece"}, {"name", "Pocket"}, {"width", 0.14}, {"height", 0.16}, {"origin", json::array({1.0, -0.4})}});
        CLO3D_CHECK(r.ok);
        const uint64_t pocket = r.created["piece"].get<uint64_t>();
        const uint64_t topEdge = r.created["edges"][2].get<uint64_t>();
        CLO3D_CHECK(hasIssue(r.issues, "UNSEWN_EDGE"));   // a warning, not an error: committed
        r = run(d, {{"op", "insert_vertex"}, {"piece", pocket}, {"edge", topEdge}, {"t", 0.5}});
        CLO3D_CHECK(r.ok && pat::findPiece(d.pattern, pocket)->vertices.size() == 5);
        const uint64_t midVertex = r.created["vertex"].get<uint64_t>();
        r = run(d, {{"op", "move_vertex"}, {"piece", pocket}, {"vertex", midVertex}, {"to", json::array({1.07, -0.20})}});
        CLO3D_CHECK(r.ok);
        r = run(d, {{"op", "set_edge_curve"}, {"piece", pocket}, {"edge", topEdge}, {"controls", json::array({json::array({1.12, -0.22}), json::array({1.09, -0.21})})}});
        CLO3D_CHECK(r.ok && pat::findPiece(d.pattern, pocket)->edges[2].curved);
        r = run(d, {{"op", "remove_vertex"}, {"piece", pocket}, {"vertex", midVertex}});
        CLO3D_CHECK(r.ok && pat::findPiece(d.pattern, pocket)->vertices.size() == 4);
        const double area0 = std::fabs(pat::signedArea(pat::outline(*pat::findPiece(d.pattern, pocket))));
        r = run(d, {{"op", "rotate_piece"}, {"piece", pocket}, {"degrees", 30.0}});
        CLO3D_CHECK(r.ok && std::fabs(std::fabs(pat::signedArea(pat::outline(*pat::findPiece(d.pattern, pocket)))) - area0) < 1e-6);
        r = run(d, {{"op", "duplicate_piece"}, {"piece", pocket}, {"mirror", true}, {"offset", json::array({0.3, 0.0})}});
        CLO3D_CHECK(r.ok && pat::signedArea(pat::outline(*pat::findPiece(d.pattern, r.created["piece"].get<uint64_t>()))) > 0.0);   // mirrored copy kept CCW
        const uint64_t pocketCopy = r.created["piece"].get<uint64_t>();
        r = run(d, {{"op", "add_internal_line"}, {"piece", pocket}, {"type", "dart"}, {"points", json::array({json::array({1.03, -0.3}), json::array({1.05, -0.36})})}});
        CLO3D_CHECK(r.ok);
        r = run(d, {{"op", "delete_piece"}, {"piece", pocket}});
        CLO3D_CHECK(r.ok);
        r = run(d, {{"op", "delete_piece"}, {"piece", pocketCopy}});
        CLO3D_CHECK(r.ok && d.pattern.pieces.size() == 2);
    }
    // Mirror the front in place: edge ids (and therefore its seams) survive; outline stays CCW.
    {
        const CommandResult r = run(d, {{"op", "mirror_piece"}, {"piece", front}, {"axis", "x"}});
        CLO3D_CHECK(r.ok && !pat::hasErrors(r.issues) && pat::signedArea(pat::outline(d.pattern.pieces[0])) > 0.0);
    }

    // 4. Fabric library: visual and physical are separate.
    {
        CommandResult r = run(d, {{"op", "create_fabric"}, {"name", "Navy denim"}, {"physicalPreset", "denim"}, {"color", json::array({0.1, 0.15, 0.35})}});
        CLO3D_CHECK(r.ok);
        const std::string denim = r.created["fabric"].get<std::string>();
        const FabricEntry* f = nullptr;
        for (const auto& x : d.fabrics) if (x.id == denim) f = &x;
        CLO3D_CHECK(f && f->physical.presetId == "denim" && f->physical.provenanceStatus == MaterialProvenanceStatus::Estimated);
        r = run(d, {{"op", "update_fabric_visual"}, {"fabric", denim}, {"color", json::array({0.8, 0.1, 0.1})}, {"roughness", 0.6}});
        CLO3D_CHECK(r.ok);
        for (const auto& x : d.fabrics) if (x.id == denim) CLO3D_CHECK(x.physical.presetId == "denim" && std::fabs(x.visual.color.x - 0.8f) < 1e-6f);
        r = run(d, {{"op", "update_fabric_physical"}, {"fabric", denim}, {"physicalPreset", "woven_blouse"}});
        CLO3D_CHECK(r.ok);
        for (const auto& x : d.fabrics) if (x.id == denim) CLO3D_CHECK(x.physical.presetId == "woven_blouse" && std::fabs(x.visual.color.x - 0.8f) < 1e-6f);
        r = run(d, {{"op", "assign_fabric"}, {"piece", back}, {"fabric", denim}});
        CLO3D_CHECK(r.ok && d.pattern.pieces[1].fabricId == denim);
        r = run(d, {{"op", "delete_fabric"}, {"fabric", denim}});
        CLO3D_CHECK(!r.ok && r.errorCode == "FABRIC_IN_USE");
        // Provenance cannot be promoted without a dataset file.
        GarmentDocument promoted = d;
        promoted.fabrics[0].physical.provenanceStatus = MaterialProvenanceStatus::PhysicalDataVerified;
        CLO3D_CHECK(validate(promoted).errorCode == "UNVERIFIED_MATERIAL");
        r = run(d, {{"op", "set_scene"}, {"camera", "three_quarter"}, {"background", json::array({1.0, 1.0, 1.0})}, {"lightIntensity", 1.4}});
        CLO3D_CHECK(r.ok && d.scene.camera == "three_quarter");
    }

    // 6. Construction.
    AvatarGarment g;
    {
        const doc::ValidationResult br = buildGarment(d, body.landmarks, J, g);
        if (!br.valid) {
            std::printf("BUILD_FAILED %s: %s\n", br.errorCode.c_str(), br.errorMessage.c_str());
            for (const auto& p : d.pattern.pieces) {
                pat::PatternData one;
                one.pieces.push_back(p);
                std::vector<PanelArrangement> arr;
                const Garment gg = pat::toGarment(one, "diag", body.landmarks, arr);
                const SewnGarment sg = SewnGarmentBuilder::build(gg, arr, d.simulation.meshSpacingM);
                std::printf("  piece %s: vertices=%zu missing=%zu outline:", p.name.c_str(), sg.flatMesh.vertices.size(), sg.missingBoundarySegments);
                for (const auto& v : p.vertices) std::printf(" (%.4f,%.4f)", v.p.x, v.p.y);
                std::printf("\n");
            }
            GarmentDocument t;
            createPatternDocument("aline_skirt", body.landmarks, t);
            AvatarGarment gt;
            const doc::ValidationResult tr = buildGarment(t, body.landmarks, J, gt);
            std::printf("  fresh template build: %s %s\n", tr.valid ? "ok" : tr.errorCode.c_str(), tr.errorMessage.c_str());
        }
        CLO3D_CHECK(br.valid);
        CLO3D_CHECK(g.sewn.warnings.empty() && g.sewn.missingBoundarySegments == 0 && g.sewn.seamsBuilt == 2 && !g.sewn.sewing.empty());
        CLO3D_CHECK(g.fit.bandEdges.size() == 2);
        CLO3D_CHECK(g.sim.materials.size() == 2 && g.sewn.triangleMaterial.size() == g.sewn.flatMesh.indices.size() / 3);   // mixed fabrics
        CLO3D_CHECK(g.sim.thickness == 0.008f);
        const std::string fp = d.construction.fingerprintHex;
        // A visual change does not change the construction.
        GarmentDocument v = d;
        CLO3D_CHECK(run(v, {{"op", "update_fabric_visual"}, {"fabric", d.fabrics[0].id}, {"color", json::array({0.5, 0.5, 0.5})}}).ok);
        AvatarGarment gv;
        CLO3D_CHECK(buildGarment(v, body.landmarks, J, gv).valid && v.construction.fingerprintHex == fp && gv.sim.density == g.sim.density);
        std::printf("BUILD vertices=%zu triangles=%zu sewing_pairs=%zu fingerprint=%s materials=%zu\n", g.sewn.flatMesh.vertices.size(),
                    g.sewn.flatMesh.indices.size() / 3, g.sewn.sewing.size(), fp.c_str(), g.sim.materials.size());
    }
    // The registered BoxerBriefs construction through the document path is unchanged by schema v3.
    {
        GarmentDocument bb = createDefault("boxer_briefs");
        AvatarGarment gb;
        CLO3D_CHECK(buildGarment(bb, body.landmarks, J, gb).valid && bb.construction.fingerprintHex == "40462b5dfd4e413a");
        CLO3D_CHECK(!run(bb, {{"op", "add_piece"}, {"name", "x"}, {"width", 0.1}, {"height", 0.1}}).ok);   // NOT_A_PATTERN_DOCUMENT
        CLO3D_CHECK(run(bb, {{"op", "add_piece"}, {"name", "x"}, {"width", 0.1}, {"height", 0.1}}).errorCode == "NOT_A_PATTERN_DOCUMENT");
    }

    // 5. Persistence.
    {
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "clo3d_test_pattern_design";
        fs::create_directories(dir);
        const std::string path = (dir / "skirt.clo3d.json").string();
        CLO3D_CHECK(saveToFile(path, d).valid);
        GarmentDocument back2;
        CLO3D_CHECK(loadFromFile(path, back2).valid);
        CLO3D_CHECK(pat::toJson(back2.pattern) == pat::toJson(d.pattern));
        CLO3D_CHECK(toJson(back2)["fabrics"] == toJson(d)["fabrics"] && toJson(back2)["scene"] == toJson(d)["scene"]);
        CLO3D_CHECK(back2.documentId == d.documentId && back2.revision == d.revision);
        // A schema v2 parametric file is read and upgraded in memory.
        json v2 = toJson(createDefault("briefs"));
        v2["schemaVersion"] = 2;
        v2.erase("fabrics"); v2.erase("scene");
        GarmentDocument up;
        CLO3D_CHECK(fromJson(v2, up).valid && up.schemaVersion == kCurrentSchemaVersion && up.metadata.migratedFromSchemaVersion == 2);
        // Unknown future schema is refused.
        json v9 = toJson(d); v9["schemaVersion"] = 9;
        CLO3D_CHECK(fromJson(v9, up).errorCode == "UNSUPPORTED_SCHEMA");
        fs::remove_all(dir);
    }

    // 7. Fit on the SMPL avatar.
    {
        DeformableBodyCollider collider;
        CLO3D_CHECK(buildBodyCollider(collider, body, true));
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(g.sewn, collider, g.sim));
        const FitReport fit = sim.fit(g.fit);
        std::printf("FIT steps=%d finite=%d seam_gap_max_mm=%.3f stretch_p95=%.4f penetrating=%zu/%zu ms=%.0f\n", fit.steps, fit.finite,
                    fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.penetration.penetrating, fit.penetration.particles, fit.milliseconds);
        CLO3D_CHECK(fit.finite && fit.maxSeamGap < 0.004f);
        CLO3D_CHECK(fit.penetration.penetratingFraction() < 0.02f);
    }
    std::printf("test_pattern_design passed\n");
    return 0;
}
