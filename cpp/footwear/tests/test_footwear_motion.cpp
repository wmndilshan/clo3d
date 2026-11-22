// Rigid and hybrid footwear under every ZD_ECN clip: measured every frame, on both feet, against the skinned SMPL body with pose
// correctives. Attachment is a pure function of the pose, so this measures fit under articulation; it is not a biomechanical
// validation and no walking realism is claimed.
//
// Declared limits (FOOTWEAR_MOTION_VALIDATION.md), fixed before the first motion measurement:
//   shell or strap vertices under the leg surface: at most 12 mm deep
//   foot vertices through the footbed: at most 6 mm deep, and never out through the bottom of the sole (hard failure, no naming)
//   foot outside a closed shell: at most 6 mm
//   sole below the ground: at most 5 mm further than the bare foot goes below its floor in the same frame range
//   attachment displacement (footwear point vs nearby skin): at most 20 mm
// A clip that exceeds a limit is reported with its metric, not excluded. Each exceedance must be named in kKnown below, with the
// measured value; an unnamed exceedance fails the test, and a named one that no longer occurs is reported as stale.
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include "footwear/FootwearContact.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>

using namespace clo3d;

namespace {
struct Limits { float shellDepth = 0.012f, soleDepth = 0.006f, outsideDepth = 0.006f, ground = 0.005f, attachment = 0.020f; };

struct RigidResult {
    size_t shellInside = 0, shellVertices = 0, footThrough = 0, footOutside = 0;
    float shellDepth = 0, soleDepth = 0, outsideDepth = 0, toePost = 0, attachment = 0, attachmentHeel = 0;
    float soleMinY = 1e9f, bareMinY = 1e9f, groundExcess = 0;
    float soleRemaining = 1e9f;
    float groundWorstTime = 0.0f, tipPen = 0.0f, forefootPen = 0.0f, flexDeg = 0.0f;
    float strapGapMax = 0.0f, strapStretch = 0.0f, buckleDrift = 0.0f;
    size_t strapCrossing = 0;
    float strapCrossingTime = 0.0f;
    FootwearRegion shellRegion = FootwearRegion::Upper;
    Vec3 shellLocal{0.0f};
    float shellTime = 0.0f;
    Vec3 outsideLocal{0.0f};
    float outsideTime = 0.0f;
    int frames = 0;
    double poseMs = 0, measureMs = 0;
};

// A named, measured exceedance: "kind clip metric".
const std::set<std::string> kKnown = {
#include "footwear_motion_known_limitations.inc"
};
}

int main(int argc, char** argv) {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    std::vector<NamedClip> clips;
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), body.rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        clips.push_back(std::move(loaded.clip));
    }
    CLO3D_CHECK(clips.size() == 11);
    const Limits limits;
    std::set<std::string> seen;
    int unnamed = 0;
    std::vector<FootwearKind> kinds;
    for (int k = 1; k < kFootwearKindCount; ++k) kinds.push_back(static_cast<FootwearKind>(k));
    float heelMm = -1.0f;
    if (argc > 2 && std::string(argv[1]) == "--heel") {
        heelMm = std::stof(argv[2]);
        kinds.clear();
        for (int k = 1; k < kFootwearKindCount; ++k) if (footwearIsHeeled(static_cast<FootwearKind>(k))) kinds.push_back(static_cast<FootwearKind>(k));
    } else if (argc > 1) { kinds = {footwearKindFromKey(argv[1])}; CLO3D_CHECK(kinds[0] != FootwearKind::None); }
    for (FootwearKind kind : kinds) {
        FootwearDefinition def = FootwearDefinition::make(kind);
        if (heelMm > 0.0f) {
            def.heel.heelHeight = heelMm * 0.001f;
            if (kind == FootwearKind::PlatformHeel) def.heel.platformHeight = 0.42f * def.heel.heelHeight;
        }
        const std::string label = std::string(footwearKindKey(kind)) + (heelMm > 0.0f ? "@" + std::to_string(static_cast<int>(heelMm)) : std::string());
        FootwearAssembly a = FootwearFactory::build(def, body.renderMesh, body.rig);
        CLO3D_CHECK(a.ok);
        std::array<FootwearCollision::FootQuery, 2> queries;
        std::array<FootwearAttachmentTracker, 2> trackers;
        // The state the product was fitted in: the bind pose, or the adapted pose for a heeled product. Bare-foot reference from the same state.
        MotionController fitted;
        fitted.initialize(body.renderMesh, body.rig);
        if (a.adaptation.active) fitted.setJointOverlay(a.adaptation.overlay());
        GarmentMesh fittedBody = body.renderMesh;
        fitted.deformMesh(body.renderMesh, fittedBody);
        a.pose(fitted.evaluation(), fitted.currentPose(), body.rig);
        float restBare = 1e9f;
        for (FootSide s : kFootSides) {
            FootwearCollision::buildQuery(queries[static_cast<size_t>(s)], a.foot(s), body.renderMesh, body.rig);
            trackers[static_cast<size_t>(s)].setup(a.foot(s), fittedBody, body.rig);
            for (uint32_t v : FootMeasurer::footVertexIndices(body.rig, a.foot(s).measurements)) restBare = std::min(restBare, fittedBody.vertices[v].y);
        }
        const float bareFloor = std::min(restBare, 0.0f);   // the flat body's floor is y = 0
        if (std::getenv("FOOTWEAR_MOTION_TRACE")) {
            for (FootSide s : kFootSides) {
                const FootwearFootMetrics m0 = FootwearCollision::measure(queries[static_cast<size_t>(s)], a.foot(s), fittedBody.vertices, body.rig, fitted.evaluation());
                std::printf("TRACE fitted side=%s shell_depth_mm=%.2f inside=%zu\n", footSideName(s), m0.shellInsideDepth * 1e3f, m0.shellInsideFoot);
            }
        }
        // Buckle against the nearest point of its strap, from the fitted state.
        std::array<uint32_t, 2> buckleAnchor{0, 0};
        std::array<float, 2> buckleRest{0.0f, 0.0f};
        for (FootSide s : kFootSides) {
            const size_t i = static_cast<size_t>(s);
            const FootwearPart* bk = a.foot(s).part(FootwearRegion::Buckle), *st = a.foot(s).part(FootwearRegion::Strap);
            if (!bk || !st || bk->posed.vertices.empty()) continue;
            float best = 1e9f;
            for (uint32_t v = 0; v < st->posed.vertices.size(); ++v) { const float d = glm::length(st->posed.vertices[v] - bk->posed.vertices[0]); if (d < best) { best = d; buckleAnchor[i] = v; } }
            buckleRest[i] = best;
        }
        const char* only = std::getenv("FOOTWEAR_MOTION_CLIP");   // diagnostics: one clip
        for (const NamedClip& clip : clips) {
            if (only && clip.name != only) continue;
            MotionController motion;
            motion.initialize(body.renderMesh, body.rig);
            if (a.adaptation.active) motion.setJointOverlay(a.adaptation.overlay());
            GarmentMesh skinned = body.renderMesh;
            const int index = motion.addClip(clip);
            motion.setCrossfadeSeconds(0.5f);
            motion.setClipIndex(index);
            motion.setPlaying(true);
            const float dt = 1.0f / 60.0f;
            const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
            RigidResult r;
            for (int fr = 0; fr < frames; ++fr) {
                motion.advance(dt);
                motion.deformMesh(body.renderMesh, skinned);
                const PoseEvaluation& eval = motion.evaluation();
                const auto t0 = std::chrono::steady_clock::now();
                a.pose(eval, motion.currentPose(), body.rig);
                const auto t1 = std::chrono::steady_clock::now();
                float frameBare = 1e9f, frameSole = 1e9f;
                for (FootSide s : kFootSides) {
                    const size_t i = static_cast<size_t>(s);
                    const FootwearFootMetrics m = FootwearCollision::measure(queries[i], a.foot(s), skinned.vertices, body.rig, eval);
                    r.shellVertices += m.shellVertices;
                    r.shellInside = std::max(r.shellInside, m.shellInsideFoot);
                    if (std::getenv("FOOTWEAR_MOTION_TRACE") && fr < 8) {
                        const FootMeasurements& fm = a.foot(s).measurements;
                        const SkeletonPose cp = motion.currentPose();
                        std::printf("TRACE fr=%d side=%s shell_depth_mm=%.2f inside=%zu ankle_local_deg=%.1f foot_local_deg=%.1f root_y_mm=%.1f\n", fr, footSideName(s), m.shellInsideDepth * 1e3f, m.shellInsideFoot,
                                    glm::degrees(glm::angle(cp.local[fm.ankleJoint])), glm::degrees(glm::angle(cp.local[fm.footJoint])), eval.global[0][3].y * 1e3f);
                    }
                    if (m.shellInsideDepth > r.shellDepth) { r.shellDepth = m.shellInsideDepth; r.shellRegion = m.shellInsideRegion; r.shellLocal = m.shellInsideLocal; r.shellTime = (fr + 1) * dt; }
                    r.footThrough = std::max(r.footThrough, m.footThroughSole);
                    r.soleDepth = std::max(r.soleDepth, m.footThroughSoleDepth);
                    r.soleRemaining = std::min(r.soleRemaining, m.soleRemaining);
                    r.footOutside = std::max(r.footOutside, m.footOutsideShell);
                    if (m.footOutsideDepth > r.outsideDepth) {
                        r.outsideDepth = m.footOutsideDepth; r.outsideTime = (fr + 1) * dt;
                        r.outsideLocal = a.foot(s).measurements.frame.toLocal(body.renderMesh.vertices[m.footOutsideVertex]);   // bind position: where on the foot
                    }
                    r.toePost = std::max(r.toePost, m.toePostInside);
                    r.attachment = std::max(r.attachment, trackers[i].maxDisplacement(a.foot(s), skinned.vertices));
                    frameBare = std::min(frameBare, m.footMinY);
                    frameSole = std::min(frameSole, m.soleMinY);
                    for (const FootwearPart& p : a.foot(s).parts) for (const Vec3& v : p.posed.vertices) CLO3D_CHECK(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z));
                }
                // Ground excess: how much further the sole goes below the footwear's ground than the bare foot goes below y = 0.
                const float solePen = std::max(0.0f, a.groundY - frameSole), barePen = std::max(0.0f, bareFloor - frameBare);
                if (solePen - barePen > r.groundExcess) { r.groundExcess = solePen - barePen; r.groundWorstTime = (fr + 1) * dt; }
                for (FootSide s : kFootSides) {
                    const size_t i = static_cast<size_t>(s);
                    const FootwearFootBuild& fb = a.foot(s);
                    // Heel tip and forefoot below the ground, against the bare foot's own depth in this frame. Sole flex: heel against toe segment.
                    if (const FootwearPart* tip = fb.part(FootwearRegion::HeelTip)) for (const Vec3& v : tip->posed.vertices) r.tipPen = std::max(r.tipPen, a.groundY - v.y - barePen);
                    if (const FootwearPart* o = fb.part(FootwearRegion::Outsole)) for (const Vec3& v : o->posed.vertices) r.forefootPen = std::max(r.forefootPen, a.groundY - v.y - barePen);
                    const FootMeasurements& fm = fb.measurements;
                    const glm::mat3 Ra(eval.global[fm.ankleJoint]), Rf(eval.global[fm.footJoint]);
                    r.flexDeg = std::max(r.flexDeg, glm::degrees(std::acos(std::clamp(glm::dot(Ra[2], Rf[2]), -1.0f, 1.0f))));
                    // Straps, on the posed surface against the live leg: gap to the skin, stretch of the strap's own edges, exact crossings between straps.
                    if (const FootwearPart* st = fb.part(FootwearRegion::Strap)) {
                        for (const Vec3& v : st->posed.vertices) { const BodyContact c = queries[i].leg.closest(v); if (c.found) r.strapGapMax = std::max(r.strapGapMax, c.signedDistance); }
                        for (size_t t = 0; t + 2 < st->bind.indices.size(); t += 3)
                            for (int e = 0; e < 3; ++e) {
                                const uint32_t u = st->bind.indices[t + e], w = st->bind.indices[t + (e + 1) % 3];
                                const float l0 = glm::length(st->bind.vertices[u] - st->bind.vertices[w]);
                                if (l0 > 1e-4f) r.strapStretch = std::max(r.strapStretch, glm::length(st->posed.vertices[u] - st->posed.vertices[w]) / l0 - 1.0f);
                            }
                        if (fr % 6 == 0) {   // Exact pair tests over every strap pair are the costliest measure here: every 6th frame, and reported as such.
                            size_t crossings = 0;
                            for (size_t x = 0; x < fb.straps.size(); ++x)
                                for (size_t y = x + 1; y < fb.straps.size(); ++y) {
                                    const std::vector<uint32_t> ia(st->bind.indices.begin() + fb.straps[x].firstIndex, st->bind.indices.begin() + fb.straps[x].firstIndex + fb.straps[x].indexCount);
                                    const std::vector<uint32_t> ib(st->bind.indices.begin() + fb.straps[y].firstIndex, st->bind.indices.begin() + fb.straps[y].firstIndex + fb.straps[y].indexCount);
                                    crossings += countIntersections(st->posed.vertices, ia, st->posed.vertices, ib).pairs;
                                }
                            if (crossings > r.strapCrossing) { r.strapCrossing = crossings; r.strapCrossingTime = (fr + 1) * dt; }
                        }
                    }
                    if (const FootwearPart* bk = fb.part(FootwearRegion::Buckle)) {
                        const FootwearPart* st = fb.part(FootwearRegion::Strap);
                        if (st && !bk->posed.vertices.empty()) {
                            const float d = glm::length(bk->posed.vertices[0] - st->posed.vertices[buckleAnchor[i]]);
                            r.buckleDrift = std::max(r.buckleDrift, std::abs(d - buckleRest[i]));
                        }
                    }
                }
                r.groundExcess = std::max(r.groundExcess, solePen - barePen);
                r.soleMinY = std::min(r.soleMinY, frameSole);
                r.bareMinY = std::min(r.bareMinY, frameBare);
                r.poseMs += std::chrono::duration<double, std::milli>(t1 - t0).count();
                r.measureMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
                r.frames = fr + 1;
            }
            const std::string key = label + " " + clip.name + " ";
            auto gate = [&](const char* metric, float value, float limit) {
                if (value <= limit) return true;
                const std::string name = key + metric;
                std::printf("EXCEEDED %s value_mm=%.2f limit_mm=%.2f %s\n", name.c_str(), value * 1e3f, limit * 1e3f, kKnown.count(name) ? "(named)" : "(UNNAMED)");
                seen.insert(name);
                if (!kKnown.count(name)) ++unnamed;
                return false;
            };
            bool ok = gate("shell_depth", r.shellDepth, limits.shellDepth);
            ok = gate("sole_depth", r.soleDepth, limits.soleDepth) && ok;
            ok = gate("outside_depth", r.outsideDepth, limits.outsideDepth) && ok;
            ok = gate("ground_excess", r.groundExcess, limits.ground) && ok;
            ok = gate("attachment", r.attachment, limits.attachment) && ok;
            std::printf("METRIC footwear_motion kind=%s clip=\"%s\" within=%d frames=%d shell_inside_worst=%zu shell_depth_mm=%.2f worst_region=%s foot_through_sole=%zu sole_depth_mm=%.2f sole_remaining_mm=%.1f "
                        "foot_outside=%zu outside_depth_mm=%.2f toe_post_inside_mm=%.1f ground_y_mm=%.1f sole_min_y_mm=%.1f bare_min_y_mm=%.1f ground_excess_mm=%.2f ground_t=%.2f tip_pen_mm=%.2f outsole_pen_mm=%.2f flex_deg=%.1f attachment_mm=%.2f straps=%zu strap_gap_max_mm=%.1f strap_stretch=%.3f strap_crossings=%zu strap_crossing_t=%.2f buckle_drift_mm=%.2f pose_us=%.0f measure_ms=%.2f\n",
                        label.c_str(), clip.name.c_str(), ok, r.frames, r.shellInside, r.shellDepth * 1e3f, footwearRegionKey(r.shellRegion), r.footThrough, r.soleDepth * 1e3f, r.soleRemaining > 1e8f ? -1.0f : r.soleRemaining * 1e3f,
                        r.footOutside, r.outsideDepth * 1e3f, r.toePost * 1e3f, a.groundY * 1e3f, r.soleMinY * 1e3f, r.bareMinY * 1e3f, r.groundExcess * 1e3f, r.groundWorstTime, r.tipPen * 1e3f, r.forefootPen * 1e3f, r.flexDeg, r.attachment * 1e3f, a.foot(FootSide::Left).straps.size(), r.strapGapMax * 1e3f, r.strapStretch, r.strapCrossing, r.strapCrossingTime, r.buckleDrift * 1e3f,
                        r.poseMs / r.frames * 1e3, r.measureMs / r.frames);
            std::printf("METRIC footwear_shell kind=%s clip=\"%s\" shell_depth_mm=%.2f region=%s local_mm=%.0f,%.0f,%.0f shell_t=%.2f\n", label.c_str(), clip.name.c_str(), r.shellDepth * 1e3f,
                        footwearRegionKey(r.shellRegion), r.shellLocal.x * 1e3f, r.shellLocal.y * 1e3f, r.shellLocal.z * 1e3f, r.shellTime);
            std::printf("METRIC footwear_outside kind=%s clip=\"%s\" outside_depth_mm=%.2f foot_local_mm=%.0f,%.0f,%.0f outside_t=%.2f\n", label.c_str(), clip.name.c_str(), r.outsideDepth * 1e3f,
                        r.outsideLocal.x * 1e3f, r.outsideLocal.y * 1e3f, r.outsideLocal.z * 1e3f, r.outsideTime);
            std::fflush(stdout);
            CLO3D_CHECK(r.soleRemaining > 0.0f);   // the foot never breaks through the bottom of the sole
        }
    }
    if (argc <= 1) for (const std::string& k : kKnown) if (k.find('@') == std::string::npos) if (!seen.count(k)) std::printf("STALE named limitation (strict limit now passes): %s\n", k.c_str());
    std::printf("test_footwear_motion unnamed_exceedances=%d\n", unnamed);
    CLO3D_CHECK(unnamed == 0);
    std::printf("test_footwear_motion OK\n");
    return 0;
}
