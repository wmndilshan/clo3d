// Footwear in contact with cloth under every clip, measured every frame.
//
//   test_footwear_interaction sock <kind> <style> [clip]             sock inside footwear: sock against shell and footbed
//   test_footwear_interaction garment <garment> <kind> [clip] [nocontact]   jeans | shorts | skirt | saree | uniform over footwear
//
// Metrics and their geometric definitions (FOOTWEAR_COLLISION_INTEGRATION.md):
//   crossing_pairs      exact triangle-triangle crossings between the two surfaces, worst frame (an intersection measure)
//   crossing_triangles  cloth triangles involved, worst frame
//   visible_pairs       the same for the sock's display surface (lifted along its normal, as rendered)
//   outside_shell       sock particles the shell contained at the fit that the winding number now finds outside it, with depth from the shell
//   inside_outer        garment particles under the footwear's outer surface, with depth (sign of the closest surface; a point-in-solid estimate, not a crossing)
//   below_footbed       sock particles under the footbed, with depth
// Each reports its worst frame's time. Nothing here is a proximity measure unless it says so.
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include "fitting/AvatarGarments.h"
#include "fitting/BlouseGarments.h"
#include "fitting/FabricPresets.h"
#include "fitting/SareeOutfit.h"
#include "fitting/TrouserGarments.h"
#include "footwear/FootwearBuildJob.h"
#include "footwear/FootwearContact.h"
#if __has_include("fitting/SchoolUniformGarments.h")
#include "fitting/SchoolUniformGarments.h"
#define CLO3D_HAS_SCHOOL_UNIFORM 1
#endif
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace clo3d;

namespace {
struct Worst { size_t value = 0; float depth = 0.0f, time = 0.0f; };
void keep(Worst& w, size_t v, float d, float t) { if (v > w.value || (v == w.value && d > w.depth)) { w.value = v; w.depth = std::max(d, w.depth); w.time = t; } else w.depth = std::max(w.depth, d); }

std::vector<NamedClip> loadClips(const CharacterAsset& body, const std::string& only) {
    std::vector<NamedClip> clips;
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), body.rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        if (only.empty() || loaded.clip.name == only) clips.push_back(std::move(loaded.clip));
    }
    CLO3D_CHECK(!clips.empty());
    return clips;
}

int runSock(const CharacterAsset& body, FootwearKind kind, SockStyle style, const std::string& only) {
    const FootwearDefinition def = FootwearDefinition::make(kind, style);
    CLO3D_CHECK(def.hasSock() && def.hasRigid());
    FootwearBuild build = FootwearBuilder::build(def, body);
    if (!build.ok()) std::printf("build error: %s\n", build.error.c_str());
    CLO3D_CHECK(build.ok());
    FootwearAssembly& a = build.assembly;
    PoseEvaluation rest;
    evaluatePose(body.rig.restJoints, SkeletonPose{}, rest);
    a.pose(rest);
    const SockBuild& sock = *build.sock;
    // Fit state, before any motion: the base line of each interaction.
    std::array<std::vector<uint32_t>, 2> contained;
    for (FootSide s : kFootSides) contained[static_cast<size_t>(s)] = particlesInsideShell(a.foot(s), build.fittedSock->solver().positions, sock.sewn.vertexPanel, static_cast<size_t>(s), body.renderMesh, body.rig);
    std::array<GarmentMesh, 2> outerParts;
    std::array<std::vector<uint32_t>, 2> clothByFoot;
    const auto& I = sock.sewn.flatMesh.indices;
    for (size_t t = 0; t + 2 < I.size(); t += 3) { auto& d = clothByFoot[sock.sewn.vertexPanel[I[t]] / 2]; d.insert(d.end(), {I[t], I[t + 1], I[t + 2]}); }
    // Diagnostics (FOOTWEAR_INTERACTION_COLLAR=1): the fitted sock against the collar binding, before any motion. Crossings at fit, and for the sock
    // particles within 12 mm of the binding, how far they sit from the skin against how far the binding's inner side does.
    if (std::getenv("FOOTWEAR_INTERACTION_COLLAR")) {
        DeformableBodyCollider skin;
        CLO3D_CHECK(skin.build(body.renderMesh));
        const auto& P0 = build.fittedSock->solver().positions;
        for (FootSide s : kFootSides) {
            const size_t k = static_cast<size_t>(s);
            const FootwearPart* c = a.foot(s).part(FootwearRegion::Collar);
            if (!c) continue;
            const IntersectionCount fitCross = countIntersections(P0, clothByFoot[k], c->posed.vertices, c->posed.indices);
            float collarMin = 1e9f, collarMax = -1e9f;
            for (const Vec3& v : c->posed.vertices) { const BodyContact h = skin.closest(v); if (h.found) { collarMin = std::min(collarMin, h.signedDistance); collarMax = std::max(collarMax, h.signedDistance); } }
            std::vector<float> near;
            for (size_t i = 0; i < P0.size(); ++i) {
                if (sock.sewn.vertexPanel[i] / 2 != k) continue;
                float best = 1e9f;
                for (const Vec3& v : c->posed.vertices) best = std::min(best, glm::length(v - P0[i]));
                if (best > 0.012f) continue;
                const BodyContact h = skin.closest(P0[i]);
                if (h.found) near.push_back(h.signedDistance);
            }
            std::sort(near.begin(), near.end());
            auto pct = [&](float q) { return near.empty() ? 0.0f : near[static_cast<size_t>(q * static_cast<float>(near.size() - 1))]; };
            std::printf("COLLAR side=%s fit_crossing_pairs=%zu cloth_tris=%zu binding_skin_mm min=%.1f max=%.1f sock_near_binding=%zu sock_skin_mm p10=%.1f p50=%.1f p90=%.1f max=%.1f\n",
                        footSideName(s), fitCross.pairs, fitCross.trianglesA, collarMin * 1e3f, collarMax * 1e3f, near.size(), pct(0.1f) * 1e3f, pct(0.5f) * 1e3f, pct(0.9f) * 1e3f, pct(1.0f) * 1e3f);
            // The containment rule applied once to the fitted sock, against the walls only and against walls + binding. Which particles it moves,
            // and how far, with their height against the foot's ankle (foot-local) and their distance from the skin.
            for (int withBinding = 0; withBinding < 2; ++withBinding) {
                DeformableBodyCollider shellSurface;
                const auto pred = [&](FootwearRegion r) { return FootwearContactSurfaces::isShellWall(r) || (withBinding && r == FootwearRegion::Collar); };
                CLO3D_CHECK(shellSurface.build(FootwearCollision::combined(a.foot(s), pred, true)));
                std::vector<Vec3> P = P0;
                size_t moved = 0, movedOver5 = 0;
                float maxMove = 0.0f, ySum = 0.0f, skinSum = 0.0f;
                for (uint32_t i : contained[k]) {
                    const BodyContact c = shellSurface.closest(P[i]);
                    if (!c.found || c.signedDistance <= -0.0005f) continue;
                    const Vec3 to = c.point - c.normal * 0.0005f;
                    const float d = glm::length(to - P[i]);
                    ++moved; if (d > 0.005f) ++movedOver5;
                    maxMove = std::max(maxMove, d);
                    ySum += a.foot(s).measurements.frame.toLocal(P[i]).y;
                    const BodyContact h = skin.closest(P[i]);
                    if (h.found) skinSum += h.signedDistance;
                    P[i] = to;
                }
                const IntersectionCount after = countIntersections(P, clothByFoot[k], c->posed.vertices, c->posed.indices);
                std::printf("COLLAR side=%s rule=%s moved=%zu moved_over_5mm=%zu max_move_mm=%.1f mean_local_y_mm=%.1f mean_skin_mm=%.1f binding_crossing_after=%zu\n", footSideName(s),
                            withBinding ? "walls+binding" : "walls", moved, movedOver5, maxMove * 1e3f, moved ? ySum / moved * 1e3f : 0.0f, moved ? skinSum / moved * 1e3f : 0.0f, after.pairs);
            }
        }
        std::fflush(stdout);
    }
    for (const NamedClip& clip : loadClips(body, only)) {
        DeformableBodyCollider collider;
        CLO3D_CHECK(buildBodyCollider(collider, body, true));
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        GarmentMesh skinned = body.renderMesh;
        motion.deformMesh(body.renderMesh, skinned);
        collider.update(skinned.vertices);
        collider.snapToCurrent();
        GarmentSimulation sim;
        sim.copyStateFrom(*build.fittedSock, collider);
        SockRetention::install(sim, collider, sock.retention, sock.sim.thickness);
        a.pose(rest);
        std::array<FootwearContactSurfaces, 2> surf;
        for (FootSide s : kFootSides) { surf[static_cast<size_t>(s)].build(a.foot(s)); surf[static_cast<size_t>(s)].update(a.foot(s)); surf[static_cast<size_t>(s)].snap(); }
        auto state = std::make_shared<FootwearClothContact::State>();
        state->surfaces = {&surf[0], &surf[1]};
        state->outside = false;
        state->footbed = true;
        state->thickness = 0.001f;
        state->contained = contained;
        state->refresh = [&]() {
            a.pose(motion.evaluation(), motion.currentPose(), body.rig);
            for (FootSide s : kFootSides) surf[static_cast<size_t>(s)].update(a.foot(s));
        };
        FootwearClothContact::install(sim.solver(), state);
        sim.setSubsteps(8);
        const int index = motion.addClip(clip);
        motion.setCrossfadeSeconds(0.5f);
        motion.setClipIndex(index);
        motion.setPlaying(true);
        const float dt = 1.0f / 60.0f;
        const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
        Worst crossing, visible, outside, below;
        size_t crossingTriangles = 0;
        float p95 = 0.0f;
        double ms = 0.0;
        for (int f = 0; f < frames; ++f) {
            motion.advance(dt);
            motion.deformMesh(body.renderMesh, skinned);
            collider.update(skinned.vertices);
            const ClothFrameMetrics m = sim.step(dt, false);
            ms += m.stepMilliseconds;
            CLO3D_CHECK(m.finite);
            const float t = (f + 1) * dt;
            const auto& P = sim.solver().positions;
            p95 = std::max(p95, sim.strain().p95);
            size_t frameCross = 0, frameVisible = 0, frameTris = 0, frameOutside = 0, frameBelow = 0;
            float outDepth = 0.0f, belowDepth = 0.0f;
            GarmentMesh shown = sim.renderMesh();
            std::vector<Vec3> lifted = shown.vertices;
            for (size_t i = 0; i < lifted.size(); ++i) lifted[i] += shown.normals[i] * 0.003f;
            for (FootSide s : kFootSides) {
                const size_t k = static_cast<size_t>(s);
                const GarmentMesh worn = FootwearCollision::combined(a.foot(s), [](FootwearRegion r) { return !footwearRegionRenderOnly(r) && r != FootwearRegion::ToePost && r != FootwearRegion::Tongue; }, true);
                const IntersectionCount c = countIntersections(P, clothByFoot[k], worn.vertices, worn.indices);
                const IntersectionCount cv = countIntersections(lifted, clothByFoot[k], worn.vertices, worn.indices);
                // Which product surfaces the cloth crosses, per region, in the first frame (or every frame with the variable set to "all").
                if (const char* reg = std::getenv("FOOTWEAR_INTERACTION_REGIONS"); reg && (f == 0 || std::string(reg) == "all")) {
                    for (const FootwearPart& p : a.foot(s).parts) {
                        if (footwearRegionRenderOnly(p.region) || p.region == FootwearRegion::ToePost || p.region == FootwearRegion::Tongue) continue;
                        const IntersectionCount pc = countIntersections(P, clothByFoot[k], p.posed.vertices, p.posed.indices);
                        if (pc.pairs) std::printf("REGION t=%.2f side=%s region=%s crossing_pairs=%zu cloth_triangles=%zu\n", t, footSideName(s), footwearRegionKey(p.region), pc.pairs, pc.trianglesA);
                    }
                }
                frameCross += c.pairs; frameTris += c.trianglesA; frameVisible += cv.pairs;
                FootwearCollision::FootQuery wq;
                for (const FootwearPart& p : a.foot(s).parts) {
                    if (p.region == FootwearRegion::Footbed) { const uint32_t b = static_cast<uint32_t>(wq.soleVerts.size()); wq.soleVerts.insert(wq.soleVerts.end(), p.posed.vertices.begin(), p.posed.vertices.end()); for (uint32_t x : p.bind.indices) wq.soleIndices.push_back(b + x); }
                    if (FootwearCollision::isClosedShell(p.region)) { const uint32_t b = static_cast<uint32_t>(wq.upperVerts.size()); wq.upperVerts.insert(wq.upperVerts.end(), p.posed.vertices.begin(), p.posed.vertices.end()); for (uint32_t x : p.bind.indices) wq.upperIndices.push_back(b + x); }
                }
                for (uint32_t i : contained[k]) {
                    if (!surf[k].hasShell()) break;
                    const BodyContact h = surf[k].shell().closest(P[i]);
                    if (!h.found || h.signedDistance <= 0.0f) continue;
                    if (FootwearCollision::windingNumber(P[i], wq) < 0.25f) { ++frameOutside; outDepth = std::max(outDepth, h.signedDistance); }
                }
                if (surf[k].hasBed()) {
                    for (size_t i = 0; i < P.size(); ++i) {
                        if (sock.sewn.vertexPanel[i] / 2 != k || !surf[k].isNear(P[i], 0.0f)) continue;
                        const BodyContact h = surf[k].bed().closest(P[i]);
                        if (h.found && h.signedDistance < 0.0f && -h.signedDistance < 0.05f) { ++frameBelow; belowDepth = std::max(belowDepth, -h.signedDistance); }
                    }
                }
            }
            keep(crossing, frameCross, 0.0f, t);
            keep(visible, frameVisible, 0.0f, t);
            keep(outside, frameOutside, outDepth, t);
            keep(below, frameBelow, belowDepth, t);
            crossingTriangles = std::max(crossingTriangles, frameTris);
        }
        std::printf("METRIC interaction mode=sock kind=%s sock=%s clip=\"%s\" frames=%d contained=%zu crossing_pairs=%zu crossing_triangles=%zu crossing_t=%.2f visible_pairs=%zu visible_t=%.2f outside_shell=%zu outside_depth_mm=%.2f outside_t=%.2f below_footbed=%zu below_depth_mm=%.2f below_t=%.2f stretch_p95=%.3f contained_corrections=%zu step_ms=%.1f\n",
                    footwearKindKey(kind), sockStyleKey(style), clip.name.c_str(), frames, contained[0].size() + contained[1].size(), crossing.value, crossingTriangles, crossing.time, visible.value, visible.time, outside.value, outside.depth * 1e3f, outside.time, below.value, below.depth * 1e3f, below.time, p95, state->stats.contained, ms / frames);
        std::fflush(stdout);
    }
    return 0;
}

int runGarment(const CharacterAsset& body, const std::string& garment, FootwearKind kind, const std::string& only, bool contact) {
    const BodyLandmarks& L = body.landmarks;
    AvatarGarment g;
    int fitClip = -1;
    {
        MotionController pose;
        pose.initialize(body.renderMesh, body.rig);
        DeformableBodyCollider posed;
        CLO3D_CHECK(buildBodyCollider(posed, body, true));
        auto holdFor = [&](int clipIndex) {
            pose.holdClipPose(clipIndex);
            GarmentMesh m;
            pose.deformMesh(body.renderMesh, m);
            posed.update(m.vertices);
            posed.snapToCurrent();
        };
        if (garment == "jeans") { holdFor(MotionController::kTrouserFitClip); g = TrouserGarments::jeans(L); fitClip = MotionController::kTrouserFitClip; }
        else if (garment == "shorts") { holdFor(MotionController::kTrouserFitClip); g = TrouserGarments::shorts(L); fitClip = MotionController::kTrouserFitClip; }
        else if (garment == "skirt") { g = AvatarGarments::circleSkirt(L, 0.5f); }
        else if (garment == "saree") {
            holdFor(MotionController::kAPoseClip);
            OutfitDefinition outfit;
            SareeOutfit::syncDesign(outfit);
            OutfitBuild build = SareeOutfit::build(L, pose.evaluation().jointPositions, posed, outfit);
            CLO3D_CHECK(build.ok());
            g = build.garment;
            fitClip = MotionController::kAPoseClip;
        }
#ifdef CLO3D_HAS_SCHOOL_UNIFORM
        else if (garment == "uniform") {
            holdFor(MotionController::kAPoseClip);
            g = SchoolUniformGarments::build(L, pose.evaluation().jointPositions, SchoolUniformConfig{});
            fitClip = MotionController::kAPoseClip;
        }
#endif
        else { std::printf("garment '%s' is not available in this tree\n", garment.c_str()); return 3; }
    }
    FootwearAssembly a = FootwearFactory::build(FootwearDefinition::make(kind), body.renderMesh, body.rig);
    CLO3D_CHECK(a.ok);
    // Fit the garment alone, in its fitting pose, then run each clip from that state.
    DeformableBodyCollider fitCollider;
    CLO3D_CHECK(buildBodyCollider(fitCollider, body, true));
    MotionController fitMotion;
    fitMotion.initialize(body.renderMesh, body.rig);
    GarmentMesh fitBody = body.renderMesh;
    if (fitClip >= 0) fitMotion.holdClipPose(fitClip);
    fitMotion.deformMesh(body.renderMesh, fitBody);
    fitCollider.update(fitBody.vertices);
    fitCollider.snapToCurrent();
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, fitCollider, g.sim));
    const FitReport fr = fitted.fit(g.fit);
    CLO3D_CHECK(fr.finite);
    std::printf("METRIC garment_fit garment=%s particles=%zu seam_gap_mm=%.2f steps=%d\n", garment.c_str(), g.sewn.placedMesh.vertices.size(), fr.maxSeamGap * 1e3f, fr.steps);
    std::fflush(stdout);
    for (const NamedClip& clip : loadClips(body, only)) {
        DeformableBodyCollider collider;
        CLO3D_CHECK(buildBodyCollider(collider, body, true));
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        if (fitClip >= 0) motion.holdClipPose(fitClip);
        GarmentMesh skinned = body.renderMesh;
        motion.deformMesh(body.renderMesh, skinned);
        collider.update(skinned.vertices);
        collider.snapToCurrent();
        a.pose(motion.evaluation(), motion.currentPose(), body.rig);
        GarmentSimulation sim;
        sim.copyStateFrom(fitted, collider);
        sim.setSubsteps(8);
        std::array<FootwearContactSurfaces, 2> surf;
        for (FootSide s : kFootSides) { surf[static_cast<size_t>(s)].build(a.foot(s)); surf[static_cast<size_t>(s)].update(a.foot(s)); surf[static_cast<size_t>(s)].snap(); }
        auto state = std::make_shared<FootwearClothContact::State>();
        state->surfaces = {&surf[0], &surf[1]};
        state->thickness = 0.003f;
        state->refresh = [&]() {
            a.pose(motion.evaluation(), motion.currentPose(), body.rig);
            for (FootSide s : kFootSides) surf[static_cast<size_t>(s)].update(a.foot(s));
        };
        if (contact) FootwearClothContact::install(sim.solver(), state);
        const int index = motion.addClip(clip);
        motion.setCrossfadeSeconds(0.5f);
        motion.setClipIndex(index);
        motion.setPlaying(true);
        const float dt = 1.0f / 60.0f;
        const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
        Worst crossing, inside;
        size_t crossingTriangles = 0;
        float p95 = 0.0f, gap = 0.0f, bodyDepth = 0.0f, minHem = 1e9f;
        double ms = 0.0;
        const auto& I = g.sewn.flatMesh.indices;
        for (int f = 0; f < frames; ++f) {
            motion.advance(dt);
            motion.deformMesh(body.renderMesh, skinned);
            collider.update(skinned.vertices);
            if (!contact) state->refresh();
            const ClothFrameMetrics m = sim.step(dt, false);
            ms += m.stepMilliseconds;
            CLO3D_CHECK(m.finite);
            const float t = (f + 1) * dt;
            const auto& P = sim.solver().positions;
            p95 = std::max(p95, sim.strain().p95);
            gap = std::max(gap, sim.maxSeamGap());
            size_t frameCross = 0, frameTris = 0, frameInside = 0;
            float inDepth = 0.0f;
            for (FootSide s : kFootSides) {
                const size_t k = static_cast<size_t>(s);
                const GarmentMesh worn = FootwearCollision::combined(a.foot(s), [](FootwearRegion r) { return !footwearRegionRenderOnly(r) && r != FootwearRegion::Footbed && r != FootwearRegion::Tongue; }, true);
                const IntersectionCount c = countIntersections(P, I, worn.vertices, worn.indices);
                frameCross += c.pairs; frameTris += c.trianglesA;
                for (const Vec3& p : P) {
                    if (!surf[k].isNear(p, 0.002f)) continue;
                    const BodyContact h = surf[k].outer().closest(p);
                    if (h.found && h.signedDistance < 0.0f) { ++frameInside; inDepth = std::max(inDepth, -h.signedDistance); }
                }
            }
            for (const Vec3& p : P) minHem = std::min(minHem, p.y);
            for (size_t i = 0; i < P.size(); ++i) { if (sim.solver().invMass[i] <= 0.0f) continue; const BodyContact c = collider.closest(P[i]); if (c.found && c.signedDistance < 0.0f) bodyDepth = std::max(bodyDepth, -c.signedDistance); }
            keep(crossing, frameCross, 0.0f, t);
            keep(inside, frameInside, inDepth, t);
            crossingTriangles = std::max(crossingTriangles, frameTris);
        }
        std::printf("METRIC interaction mode=garment contact=%d garment=%s kind=%s clip=\"%s\" frames=%d crossing_pairs=%zu crossing_triangles=%zu crossing_t=%.2f inside_outer=%zu inside_depth_mm=%.2f inside_t=%.2f stretch_p95=%.3f seam_gap_mm=%.2f body_depth_mm=%.2f lowest_y_mm=%.1f ground_mm=%.1f corrections=%zu step_ms=%.1f\n",
                    contact, garment.c_str(), footwearKindKey(kind), clip.name.c_str(), frames, crossing.value, crossingTriangles, crossing.time, inside.value, inside.depth * 1e3f, inside.time, p95, gap * 1e3f, bodyDepth * 1e3f, minHem * 1e3f, a.groundY * 1e3f, state->stats.corrected, ms / frames);
        std::fflush(stdout);
    }
    return 0;
}
}

int main(int argc, char** argv) {
    CLO3D_CHECK(argc >= 4);
    const std::string mode = argv[1];
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    int rc = 2;
    if (mode == "sock") rc = runSock(body, footwearKindFromKey(argv[2]), sockStyleFromKey(argv[3]), argc > 4 ? argv[4] : "");
    else if (mode == "garment") rc = runGarment(body, argv[2], footwearKindFromKey(argv[3]), argc > 4 ? argv[4] : "", !(argc > 5 && std::string(argv[5]) == "nocontact"));
    if (rc == 0) std::printf("test_footwear_interaction OK\n");
    return rc;
}
