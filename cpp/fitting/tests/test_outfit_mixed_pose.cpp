// Mixed fitting poses and the outfit settings model (phase 13; PHASE_13_IMPLEMENTATION_REPORT.md).
//   1. Pose composition: bind + trouser_fit = trouser_fit (registered clip); a_pose + trouser_fit = composite (union of
//      the joint rotations, no registered clip); two poses rotating one joint differently = conflict, with both garments
//      named (synthetic pose: the registered poses have disjoint joints).
//   2. Tee (bind) + jeans (trouser_fit): planned in trouser_fit; the jeans are untouched (bit-identical to the jeans
//      planned alone), the tee's arrangement is transferred by the body's skinning and reported; flat patterns, sewing
//      and construction fingerprints unchanged; the plan is deterministic and survives save / load.
//   3. Settings: substeps / iterations from the outfit document; body friction per particle (denim jeans vs jersey
//      tee) and post-collision seam passes per particle where garments differ; complete materials per triangle;
//      typed refusals (OUTFIT_SETTINGS_CONFLICT / OUTFIT_SETTINGS_UNSUPPORTED); friction-reference disagreement warns.
//   4. The opt-in per-particle paths are bit-identical to the scalar path when filled with the scalar values.
//   5. Tee + jeans assembled and fitted: finite, per-garment metrics, bitwise deterministic.
//   6. Set-in tee (a_pose) + jeans: composite pose a_pose+trouser_fit, both arrangements transferred, collider posed
//      through the baked composite clip, fitted finite.
//   7. Boxer briefs (grain directions, orthotropic material) + tee: materials and grain carried per garment.
// No acceptance gate exists for outfits; metrics are printed, not judged.
#include "fitting/BodyColliderSetup.h"
#include "fitting/OutfitBuilder.h"
#include "fitting/PatternCommands.h"
#include "fitting/tests/MotionClothHarness.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::doc;
using json = nlohmann::json;

namespace {
CommandResult run(GarmentDocument& d, const json& c, const DesignContext* ctx = nullptr) { return applyDesignCommand(d, c, false, "test", "test", ctx); }
double ms(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
bool sameBits(const std::vector<Vec3>& a, const std::vector<Vec3>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(Vec3)) == 0);
}
const outfit::InstancePart* partOf(const std::vector<outfit::InstancePart>& parts, const std::string& kind) {
    for (const auto& p : parts) if (p.kind == kind) return &p;
    return nullptr;
}
struct Fitted {
    outfit::Result r;
    FitReport f;
    std::vector<Vec3> positions;
    std::vector<outfit::InstanceMetrics> m;
    double assembleMs = 0, fitMs = 0;
};
Fitted assembleAndFit(const outfit::Plan& p, const CharacterAsset& body) {
    Fitted out;
    DeformableBodyCollider col;
    CLO3D_CHECK(buildBodyCollider(col, body, true));
    outfit::poseColliderForOutfit(body, col, p.pose);
    auto t0 = std::chrono::steady_clock::now();
    out.r = outfit::assemble(p, col);
    out.assembleMs = ms(t0);
    CLO3D_CHECK(out.r.ok);
    GarmentSimulation sim;
    CLO3D_CHECK(sim.setupSewn(out.r.garment.sewn, col, out.r.garment.sim));
    t0 = std::chrono::steady_clock::now();
    out.f = sim.fit(out.r.garment.fit);
    out.fitMs = ms(t0);
    out.positions = sim.solver().positions;
    out.m = outfit::measure(out.r, sim, col);
    return out;
}
void printFit(const char* tag, const Fitted& x) {
    std::printf("%s pose=%s particles=%zu assemble_ms=%.0f final_fit_ms=%.0f finite=%d converged=%d steps=%d seam_gap_mm=%.3f stretch_p95=%.4f\n", tag,
                x.r.pose.name.c_str(), x.positions.size(), x.assembleMs, x.fitMs, x.f.finite, x.f.converged, x.f.steps, 1000.0 * x.f.maxSeamGap, x.f.strain.p95);
    for (const auto& mi : x.m)
        std::printf("%s_GARMENT %s %s particles=%zu stretch_p95=%.4f stretch_max=%.4f seam_gap_mm=%.3f body_penetrating=%zu depth_mm=%.2f behind_inner=%zu\n", tag,
                    mi.instanceId.c_str(), mi.kind.c_str(), mi.particles, mi.stretchP95, mi.stretchMax, 1000.0 * mi.maxSeamGap, mi.bodyPenetrating,
                    1000.0 * mi.bodyMaxDepth, mi.behindInnerLayer);
    for (const auto& w : x.r.warnings) std::printf("  warning %s\n", w.c_str());
    for (const auto& n : x.r.notes) std::printf("  note %s\n", n.c_str());
}
}   // namespace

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
    const std::string tmp = (std::filesystem::temp_directory_path() / "clo3d_test_outfit_mixed").string();
    std::filesystem::create_directories(tmp);

    // 1. Pose composition.
    {
        const outfit::PoseComposition a = outfit::composePoses({-1, MotionController::kTrouserFitClip, -1}, {"tee", "jeans", "skirt"});
        CLO3D_CHECK(a.ok && !a.pose.composite && a.pose.name == "trouser_fit" && a.pose.clip == MotionController::kTrouserFitClip);
        CLO3D_CHECK(a.pose.joints.size() == 2);
        const outfit::PoseComposition b = outfit::composePoses({MotionController::kAPoseClip, MotionController::kTrouserFitClip}, {"blouse", "jeans"});
        CLO3D_CHECK(b.ok && b.pose.composite && b.pose.name == "a_pose+trouser_fit" && b.pose.clip == -1 && b.pose.joints.size() == 4);
        const outfit::PoseComposition c = outfit::composePoses({MotionController::kTrouserFitClip, MotionController::kAPoseClip}, {"jeans", "blouse"});
        CLO3D_CHECK(c.ok && c.pose.name == b.pose.name && c.pose.joints == b.pose.joints);   // order-independent
        const outfit::PoseComposition d = outfit::composePoses({-1, -1}, {"tee", "skirt"});
        CLO3D_CHECK(d.ok && d.pose.name == "bind" && d.pose.joints.empty());
        // Conflict: a synthetic pose rotating the hips differently from trouser_fit.
        outfit::FitPose wide = outfit::registeredFitPose(MotionController::kTrouserFitClip);
        wide.name = "wide_stance";
        for (int j : wide.joints) wide.pose.local[j] = wide.pose.local[j] * wide.pose.local[j];
        const outfit::PoseComposition e =
            outfit::composeFitPoses({outfit::registeredFitPose(MotionController::kTrouserFitClip), wide}, {"g1 ('Jeans')", "g2 ('Wide trousers')"});
        CLO3D_CHECK(!e.ok && e.errorMessage.find("g1 ('Jeans')") != std::string::npos && e.errorMessage.find("g2 ('Wide trousers')") != std::string::npos &&
                    e.errorMessage.find("Hip") != std::string::npos);
        std::printf("COMPOSE bind+trouser=%s blouse+jeans=%s joints=%zu conflict=\"%s\"\n", a.pose.name.c_str(), b.pose.name.c_str(), b.pose.joints.size(),
                    e.errorMessage.c_str());
    }

    // 2. Tee + jeans: plan.
    GarmentDocument o;
    CLO3D_CHECK(createOutfitDocument("Tee and jeans", json::array({{{"style", "jeans"}, {"name", "Jeans"}}, {{"style", "fitted_tee"}, {"name", "Tee"}}}), o, &ctx,
                                     "test", "test")
                    .ok);
    CLO3D_CHECK(o.instances.size() == 2 && o.instances[0].layer == 0 && o.instances[1].layer == 1);
    auto t0 = std::chrono::steady_clock::now();
    const outfit::Plan p = outfit::plan(o, L, J, &body);
    const double planMs = ms(t0);
    CLO3D_CHECK(p.ok);
    CLO3D_CHECK(p.fitPose == "trouser_fit" && p.fitPoseClip == MotionController::kTrouserFitClip && !p.pose.composite);
    const outfit::InstancePart* jeans = partOf(p.parts, "jeans");
    const outfit::InstancePart* tee = partOf(p.parts, "fitted_tee");
    CLO3D_CHECK(jeans && tee);
    CLO3D_CHECK(jeans->preferredPose == "trouser_fit" && !jeans->poseTransfer.applied);
    CLO3D_CHECK(tee->preferredPose == "bind" && tee->poseTransfer.applied && tee->poseTransfer.to == "trouser_fit");
    CLO3D_CHECK(tee->poseTransfer.moved > 0 && tee->poseTransfer.moved <= tee->poseTransfer.vertices && tee->poseTransfer.joints.size() == 2);
    CLO3D_CHECK(std::isfinite(tee->poseTransfer.maxDisplacementMm) && tee->garment.fitPoseClip == MotionController::kTrouserFitClip);
    CLO3D_CHECK(tee->poseTransfer.movedOver1mm <= tee->poseTransfer.movedOver01mm && tee->poseTransfer.movedOver01mm <= tee->poseTransfer.moved);
    std::printf("PLAN tee+jeans pose=%s plan_ms=%.0f tee_transfer changed=%zu over_0.1mm=%zu over_1mm=%zu of %zu max_mm=%.2f mean_mm=%.3f joints=%s,%s\n",
                p.fitPose.c_str(), planMs, tee->poseTransfer.moved, tee->poseTransfer.movedOver01mm, tee->poseTransfer.movedOver1mm, tee->poseTransfer.vertices,
                tee->poseTransfer.maxDisplacementMm, tee->poseTransfer.meanDisplacementMm, tee->poseTransfer.joints[0].c_str(), tee->poseTransfer.joints[1].c_str());
    for (const auto& w : p.warnings) std::printf("  plan warning %s\n", w.c_str());
    {
        // The jeans are exactly the jeans planned alone; the tee's flat pattern, sewing and fingerprint are its own.
        GarmentDocument jeansOnly = o;
        CLO3D_CHECK(run(jeansOnly, {{"op", "set_garment_visibility"}, {"instance", tee->instanceId}, {"visible", false}}).ok);
        const outfit::Plan pj = outfit::plan(jeansOnly, L, J);
        CLO3D_CHECK(pj.ok && pj.parts.size() == 1 && sameBits(pj.parts[0].garment.sewn.placedMesh.vertices, jeans->garment.sewn.placedMesh.vertices));
        GarmentDocument teeDoc = componentDocument(o, *findInstance(o, tee->instanceId));
        AvatarGarment teeAlone;
        CLO3D_CHECK(buildGarment(teeDoc, L, J, teeAlone).valid);
        // Flat pattern, triangulation and sewing identical (the transfer moves only the pre-fit arrangement).
        CLO3D_CHECK(sameBits(teeAlone.sewn.flatMesh.vertices, tee->garment.sewn.flatMesh.vertices) && teeAlone.sewn.flatMesh.indices == tee->garment.sewn.flatMesh.indices);
        CLO3D_CHECK(teeAlone.sewn.sewing.size() == tee->garment.sewn.sewing.size());
        for (size_t k = 0; k < teeAlone.sewn.sewing.size(); ++k)
            CLO3D_CHECK(teeAlone.sewn.sewing[k].a == tee->garment.sewn.sewing[k].a && teeAlone.sewn.sewing[k].b == tee->garment.sewn.sewing[k].b);
        CLO3D_CHECK(tee->constructionFingerprint == teeDoc.construction.fingerprint);
        // Vertices with unmoved anchors stay bit-identical; moved ones differ.
        size_t same = 0;
        for (size_t i = 0; i < teeAlone.sewn.placedMesh.vertices.size(); ++i) same += teeAlone.sewn.placedMesh.vertices[i] == tee->garment.sewn.placedMesh.vertices[i];
        CLO3D_CHECK(same == tee->poseTransfer.vertices - tee->poseTransfer.moved);
        // Deterministic plan; identical after save / load.
        const outfit::Plan p2 = outfit::plan(o, L, J, &body);
        CLO3D_CHECK(p2.ok && sameBits(partOf(p2.parts, "fitted_tee")->garment.sewn.placedMesh.vertices, tee->garment.sewn.placedMesh.vertices));
        const std::string path = tmp + "/tee_jeans.clo3d.json";
        CLO3D_CHECK(saveToFile(path, o).valid);
        GarmentDocument back;
        CLO3D_CHECK(loadFromFile(path, back).valid && toJson(back) == toJson(o));
        const outfit::Plan p3 = outfit::plan(back, L, J, &body);
        CLO3D_CHECK(p3.ok && sameBits(partOf(p3.parts, "fitted_tee")->garment.sewn.placedMesh.vertices, tee->garment.sewn.placedMesh.vertices));
        CLO3D_CHECK(outfit::planToJson(p3) == outfit::planToJson(p));
        std::printf("PLAN_CHECKS jeans_bit_identical=1 tee_fingerprint=%s unmoved_bit_identical=%zu deterministic=1 save_load=1\n",
                    doc::hex64(tee->constructionFingerprint).c_str(), same);
    }

    // 3. Settings.
    {
        CLO3D_CHECK(p.solver.substeps == o.simulation.substeps && p.solver.iterations == o.simulation.iterations);
        const float fj = jeans->garment.sim.friction, ft = tee->garment.sim.friction;
        CLO3D_CHECK(p.solver.anyFrictionDifference == (fj != ft));
        CLO3D_CHECK(jeans->settings.contains("own") && tee->settings["in_outfit"]["friction"].get<float>() == ft);
        std::printf("SETTINGS outfit substeps=%d iterations=%d jeans friction=%.3f substeps=%d tee friction=%.3f substeps=%d seam_passes jeans=%d tee=%d\n",
                    p.solver.substeps, p.solver.iterations, fj, jeans->garment.sim.substeps, ft, tee->garment.sim.substeps,
                    jeans->garment.sim.postCollisionSeamPasses, tee->garment.sim.postCollisionSeamPasses);
        // A different outfit integration setting reaches the plan.
        GarmentDocument fast = o;
        fast.simulation.substeps = 4;
        const outfit::Plan pf = outfit::plan(fast, L, J, &body);
        CLO3D_CHECK(pf.ok && pf.solver.substeps == 4);
        // Refusals, on a copy of the plan (resolveSettings is the rule; no partial state is kept on failure).
        auto refused = [&](auto mutate) {
            outfit::Plan q = p;
            q.warnings.clear();
            mutate(q.parts[1].garment.sim);
            const bool ok = outfit::detail::resolveSettings(q, o);
            return std::make_pair(ok, q);
        };
        auto [okT, qT] = refused([](ClothSimSettings& s) { s.thickness = 0.006f; });
        CLO3D_CHECK(!okT && qT.errorCode == "OUTFIT_SETTINGS_CONFLICT" && qT.errorMessage.find("body collision offset") != std::string::npos);
        auto [okD, qD] = refused([](ClothSimSettings& s) { s.airDamping += 0.01f; });
        CLO3D_CHECK(!okD && qD.errorCode == "OUTFIT_SETTINGS_CONFLICT");
        auto [okA, qA] = refused([](ClothSimSettings& s) { s.armSideMode = 1; });
        CLO3D_CHECK(!okA && qA.errorCode == "OUTFIT_SETTINGS_UNSUPPORTED" && qA.errorMessage.find("arm-side") != std::string::npos);
        auto [okH, qH] = refused([](ClothSimSettings& s) { s.tetherLayers = {0}; });
        CLO3D_CHECK(!okH && qH.errorCode == "OUTFIT_SETTINGS_UNSUPPORTED");
        auto [okR, qR] = refused([](ClothSimSettings& s) { s.bodyFrictionSubstepReference = !s.bodyFrictionSubstepReference; });
        CLO3D_CHECK(okR && !qR.solver.bodyFrictionSubstepReference && !qR.warnings.empty());
        std::printf("REFUSALS conflict=\"%s\" unsupported=\"%s\"\n", qT.errorMessage.c_str(), qA.errorMessage.c_str());
    }

    // 4. Opt-in per-particle paths filled with the scalar values = the scalar path, bit for bit (short fit).
    {
        AvatarGarment g = jeans->garment;
        g.fit.maxSteps = 120;
        DeformableBodyCollider col;
        CLO3D_CHECK(buildBodyCollider(col, body, true));
        test::poseCollider(body, col, MotionController::kTrouserFitClip);
        GarmentSimulation a;
        CLO3D_CHECK(a.setupSewn(g.sewn, col, g.sim));
        const FitReport fa = a.fit(g.fit);
        ClothSimSettings s2 = g.sim;
        s2.particleFriction.assign(g.sewn.flatMesh.vertices.size(), g.sim.friction);
        s2.particleSeamPasses.assign(g.sewn.flatMesh.vertices.size(), static_cast<uint8_t>(g.sim.postCollisionSeamPasses));
        GarmentSimulation b;
        CLO3D_CHECK(b.setupSewn(g.sewn, col, s2));
        const FitReport fb = b.fit(g.fit);
        CLO3D_CHECK(fa.finite && fb.finite && fa.steps == fb.steps && sameBits(a.solver().positions, b.solver().positions));
        std::printf("OPT_IN_IDENTITY steps=%d particles=%zu bit_identical=1\n", fa.steps, a.solver().positions.size());
    }

    // 5. Tee + jeans assembled and fitted (twice: determinism).
    {
        const Fitted x = assembleAndFit(p, body);
        printFit("TEE_JEANS", x);
        CLO3D_CHECK(x.f.finite && x.m.size() == 2);
        const auto& s = x.r.garment.sim;
        const outfit::InstancePart* rj = partOf(x.r.parts, "jeans");
        const outfit::InstancePart* rt = partOf(x.r.parts, "fitted_tee");
        CLO3D_CHECK(rj && rt && rj->settledBeforeFinalFit && rj->stageFit.finite);
        CLO3D_CHECK(s.substeps == o.simulation.substeps && s.iterations == o.simulation.iterations);
        if (jeans->garment.sim.friction != tee->garment.sim.friction) {
            CLO3D_CHECK(s.particleFriction.size() == x.positions.size());
            for (size_t v = rj->vertexBegin; v < rj->vertexEnd; ++v) CLO3D_CHECK(s.particleFriction[v] == jeans->garment.sim.friction);
            for (size_t v = rt->vertexBegin; v < rt->vertexEnd; ++v) CLO3D_CHECK(s.particleFriction[v] == tee->garment.sim.friction);
        } else {
            CLO3D_CHECK(s.particleFriction.empty());
        }
        CLO3D_CHECK(s.materials.size() == 2 && s.materials[0].stretchStiffness == jeans->garment.sim.stretchStiffness &&
                    s.materials[1].stretchStiffness == tee->garment.sim.stretchStiffness);
        const Fitted y = assembleAndFit(p, body);
        CLO3D_CHECK(y.f.steps == x.f.steps && sameBits(y.positions, x.positions));
        std::printf("TEE_JEANS deterministic=1 inner_stage_ms=%.0f\n", rj->stageFit.milliseconds);
    }

    // 6. Set-in tee (a_pose) + jeans: composite outfit pose.
    {
        GarmentDocument c;
        CLO3D_CHECK(createOutfitDocument("Set-in tee and jeans", json::array({{{"style", "jeans"}}, {{"style", "setin_tee"}}}), c, &ctx, "test", "test").ok);
        const outfit::Plan pc = outfit::plan(c, L, J, &body);
        CLO3D_CHECK(pc.ok && pc.pose.composite && pc.fitPose == "a_pose+trouser_fit" && pc.fitPoseClip == -1);
        for (const auto& part : pc.parts) CLO3D_CHECK(part.poseTransfer.applied && part.poseTransfer.to == "a_pose+trouser_fit");
        MotionController m;
        m.initialize(body.renderMesh, body.rig);
        outfit::holdOutfitPose(m, pc.pose, body);
        const auto& lj = m.evaluation().jointPositions;
        const auto& rest = body.rig.restJoints;
        // Both requirements present: elbows lowered (A-pose) and knees apart (abducted hips).
        CLO3D_CHECK(lj[18].y < rest[18].y - 0.05f && std::fabs(lj[4].x - lj[5].x) > std::fabs(rest[4].x - rest[5].x) + 0.05f);
        const Fitted x = assembleAndFit(pc, body);
        printFit("SETIN_JEANS", x);
        CLO3D_CHECK(x.f.finite && x.m.size() == 2);
        for (const auto& part : pc.parts)
            std::printf("SETIN_JEANS_TRANSFER %s moved=%zu/%zu max_mm=%.2f\n", part.kind.c_str(), part.poseTransfer.moved, part.poseTransfer.vertices,
                        part.poseTransfer.maxDisplacementMm);
    }

    // 7. Boxer briefs + tee: materials (orthotropic, curves) and grain directions per garment.
    {
        GarmentDocument bb;
        CLO3D_CHECK(createOutfitDocument("Briefs and tee", json::array({{{"style", "boxer_briefs"}}, {{"style", "fitted_tee"}}}), bb, &ctx, "test", "test").ok);
        const outfit::Plan pb = outfit::plan(bb, L, J, &body);
        if (!pb.ok) {
            std::printf("BOXER_TEE refused code=%s reason=\"%s\"\n", pb.errorCode.c_str(), pb.errorMessage.c_str());
            CLO3D_CHECK(pb.errorCode == "OUTFIT_SETTINGS_UNSUPPORTED" || pb.errorCode == "OUTFIT_SETTINGS_CONFLICT");
        } else {
            const outfit::InstancePart* b = partOf(pb.parts, "boxer_briefs");
            CLO3D_CHECK(b && b->constructionFingerprint == 0x40462b5dfd4e413aull);   // protected construction fingerprint
            // Final-stage settings without running the inner fit (stageSettings is pure bookkeeping).
            std::vector<outfit::InstancePart> parts = pb.parts;
            AvatarGarment combined = parts[0].garment;
            size_t v = 0, t = 0;
            for (size_t k = 0; k < parts.size(); ++k) {
                parts[k].collisionLayer = static_cast<uint8_t>(k);
                parts[k].vertexBegin = v; v += parts[k].garment.sewn.flatMesh.vertices.size(); parts[k].vertexEnd = v;
                parts[k].triangleBegin = t; t += parts[k].garment.sewn.flatMesh.indices.size() / 3; parts[k].triangleEnd = t;
                if (k > 0) {
                    for (uint32_t pn : combined.sewn.vertexPanel) parts[k].panelBegin = std::max<size_t>(parts[k].panelBegin, pn + 1);
                    outfit::detail::append(combined.sewn, parts[k].garment.sewn);
                }
            }
            std::vector<std::string> notes;
            outfit::detail::stageSettings(parts, parts.size() - 1, combined, pb.solver, pb.fitPoseClip, notes);
            const ClothSimSettings& bs = b->garment.sim;
            const auto& m0 = combined.sim.materials[0];
            CLO3D_CHECK(m0.orthotropic == bs.orthotropic && m0.stretchWale == bs.stretchWale && m0.stretchCourse == bs.stretchCourse &&
                        m0.shearStiffness == bs.shearStiffness);
            size_t bbPanels = 0;
            for (uint32_t pn : b->garment.sewn.vertexPanel) bbPanels = std::max<size_t>(bbPanels, pn + 1);
            std::printf("BOXER_TEE grain: briefs own=%zu pattern_panels=%zu mesh_panels=%zu tee pattern_panels=%zu tee_panel_begin=%zu combined=%zu\n",
                        bs.panelGrainDirUV.size(), b->panelNames.size(), bbPanels, parts[1].panelNames.size(), parts[1].panelBegin,
                        combined.sim.panelGrainDirUV.size());
            if (bs.panelGrainDirUV.empty() && parts[1].garment.sim.panelGrainDirUV.empty()) {
                CLO3D_CHECK(combined.sim.panelGrainDirUV.empty());   // no grain anywhere: the unchanged path
            } else {
                CLO3D_CHECK(combined.sim.panelGrainDirUV.size() == parts[1].panelBegin + parts[1].panelNames.size());
                for (size_t pn = 0; pn < bs.panelGrainDirUV.size() && pn < parts[1].panelBegin; ++pn) CLO3D_CHECK(combined.sim.panelGrainDirUV[pn] == bs.panelGrainDirUV[pn]);
                for (size_t pn = parts[1].panelBegin; pn < combined.sim.panelGrainDirUV.size(); ++pn) CLO3D_CHECK(combined.sim.panelGrainDirUV[pn] == Vec2(0.0f));
            }
            CLO3D_CHECK(combined.sewn.triangleMaterial.size() == t);
            std::printf("BOXER_TEE pose=%s materials=%zu orthotropic=%d grain_entries=%zu (briefs %zu) fingerprint=0x40462b5dfd4e413a\n", pb.fitPose.c_str(),
                        combined.sim.materials.size(), m0.orthotropic ? 1 : 0, combined.sim.panelGrainDirUV.size(), bs.panelGrainDirUV.size());
        }
    }
    std::printf("test_outfit_mixed_pose: OK\n");
    return 0;
}
