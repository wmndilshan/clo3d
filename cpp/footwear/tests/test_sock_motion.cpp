// Socks under the ZD_ECN clips on the existing cloth pipeline, measured every frame against the skinned SMPL body with pose
// correctives. Accurate quality (8 substeps) is gated; Interactive (4) is reported.
//
// Declared limits: the project's motion limits (fraction inside the body 2 %, depth 15 mm, seam gap 15 mm, stretch p95 20 %), plus
// slip relative to the skin reference: toe and heel 25 mm, cuff band 12 mm. Fixed before the first motion measurement. An exceedance
// must be named in the .inc file with its metric, or the test fails. Slip is bounded by SockRetention's radii by design, so it is an
// integrity check on that mechanism, while stretch, seam gap and penetration are the results that can actually fail; mean_free_mm
// shows the cloth is not simply skinned.
//
// Usage: test_sock_motion ankle | crew | no_show | knee_high [clip name]
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include "footwear/FootwearBuildJob.h"
#include <algorithm>
#include <cstdio>
#include <set>

using namespace clo3d;

namespace {
struct SockResult {
    bool finite = true;
    size_t nonFinite = 0, inside = 0, particles = 0;
    float fraction = 0, depth = 0, gap = 0, p95 = 0, maxStretch = 0, speed = 0, toe = 0, heel = 0, cuff = 0, minY = 1e9f;
    double stepMs = 0, worstStepMs = 0;
    float meanFree = 0;
    size_t retentionLimited = 0;
    // Independent of the anchoring mechanism.
    float skinDistP95 = 0, skinDistMax = 0;     // closest-surface distance of the free cloth from the skin
    float boneDriftP95 = 0, boneDriftMax = 0;   // particle against its dominant bone, from the fitted state
    size_t protruding = 0;                      // foot and leg vertices under the cuff outside the cloth surface
    float protrusionDepth = 0;
    int frames = 0;
};
const std::set<std::string> kKnown = {
#include "sock_motion_known_limitations.inc"
};

SockResult run(const CharacterAsset& body, const FootwearBuild& build, const NamedClip& clip, int substeps) {
    SockResult r;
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
    auto retentionStats = std::make_shared<SockRetentionStats>();
    SockRetention::install(sim, collider, build.sock->retention, build.sock->sim.thickness, retentionStats);
    sim.setSubsteps(substeps);
    const int index = motion.addClip(clip);
    motion.setCrossfadeSeconds(0.5f);
    motion.setClipIndex(index);
    motion.setPlaying(true);
    const std::vector<Vec3> fitted = build.fittedSock->solver().positions;
    const SockBuild& sock = *build.sock;
    std::vector<float> anchorOffset, restOffset(fitted.size(), 0.0f);
    // The cloth as a query surface, and the body vertices it covers in the fitted state (inside its closed surface, below the cuff).
    GarmentMesh clothMesh = build.fittedSock->renderMesh();
    clothMesh.indices = sock.sewn.flatMesh.indices;
    clothMesh.vertices = fitted;
    clothMesh.computeNormals();
    DeformableBodyCollider clothProxy;
    CLO3D_CHECK(clothProxy.build(clothMesh));
    std::vector<uint32_t> covered;
    for (uint32_t v = 0; v < body.renderMesh.vertices.size(); ++v) {
        const BodyContact c = clothProxy.closest(body.renderMesh.vertices[v]);
        if (c.found && c.signedDistance < 0.0f && c.signedDistance > -0.03f) covered.push_back(v);
    }
    for (const SockRetentionAnchor& a : *sock.retention) restOffset[a.particle] = glm::length(fitted[a.particle] - collider.surfacePoint(a.triangle, a.barycentric));
    const float dt = 1.0f / 60.0f;
    const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
    for (int f = 0; f < frames; ++f) {
        motion.advance(dt);
        motion.deformMesh(body.renderMesh, skinned);
        collider.update(skinned.vertices);
        const ClothFrameMetrics m = sim.step(dt, false);
        r.stepMs += m.stepMilliseconds;
        r.worstStepMs = std::max(r.worstStepMs, m.stepMilliseconds);
        r.finite = r.finite && m.finite;
        r.gap = std::max(r.gap, sim.maxSeamGap());
        const StrainStats st = sim.strain();
        r.p95 = std::max(r.p95, st.p95);
        r.maxStretch = std::max(r.maxStretch, st.max);
        for (const auto& v : sim.solver().velocities) r.speed = std::max(r.speed, glm::length(v));
        const auto& P = sim.solver().positions;
        const auto& w = sim.solver().invMass;
        size_t inside = 0, counted = 0;
        float depth = 0.0f;
        for (size_t i = 0; i < P.size(); ++i) {
            if (!std::isfinite(P[i].x) || !std::isfinite(P[i].y) || !std::isfinite(P[i].z)) { r.finite = false; ++r.nonFinite; continue; }
            r.minY = std::min(r.minY, P[i].y);
            if (w[i] <= 0.0f) continue;
            ++counted;
            const BodyContact c = collider.closest(P[i]);
            if (c.found && c.signedDistance < 0.0f) { ++inside; depth = std::max(depth, -c.signedDistance); }
        }
        r.inside = std::max(r.inside, inside);
        r.particles = counted;
        if (counted) r.fraction = std::max(r.fraction, static_cast<float>(inside) / static_cast<float>(counted));
        r.depth = std::max(r.depth, depth);
        // Independent measures. Nothing here reads a retention anchor: the sock is compared with the live body surface, with its bones, and with
        // the body's own vertices.
        {
            std::vector<float> skin, drift;
            skin.reserve(P.size()); drift.reserve(P.size());
            const PoseEvaluation& ev = motion.evaluation();
            for (size_t i = 0; i < P.size(); ++i) {
                if (w[i] <= 0.0f) continue;
                const BodyContact c = collider.closest(P[i]);
                if (c.found) skin.push_back(std::abs(c.signedDistance));
                const int bone = sock.skin[i].joint[0];
                const Mat4 toBone = glm::inverse(ev.skinning[bone]);
                drift.push_back(glm::length(Vec3(toBone * Vec4(P[i], 1.0f)) - fitted[i]));
            }
            auto pct = [](std::vector<float>& v, float q) { std::sort(v.begin(), v.end()); return v.empty() ? 0.0f : v[static_cast<size_t>(q * static_cast<float>(v.size() - 1))]; };
            r.skinDistP95 = std::max(r.skinDistP95, pct(skin, 0.95f));
            r.skinDistMax = std::max(r.skinDistMax, skin.empty() ? 0.0f : skin.back());
            r.boneDriftP95 = std::max(r.boneDriftP95, pct(drift, 0.95f));
            r.boneDriftMax = std::max(r.boneDriftMax, drift.empty() ? 0.0f : drift.back());
            // Protrusion: a body vertex covered by the sock that lies outside the cloth surface (sign confirmed by the surface normal at the closest point).
            sim.renderMesh();
            clothProxy.update(P);
            clothProxy.snapToCurrent();
            size_t outside = 0;
            float deepest = 0.0f;
            for (uint32_t v : covered) {
                const BodyContact c = clothProxy.closest(skinned.vertices[v]);
                if (c.found && c.signedDistance > 0.0f && c.signedDistance < 0.03f) { ++outside; deepest = std::max(deepest, c.signedDistance); }
            }
            r.protruding = std::max(r.protruding, outside);
            r.protrusionDepth = std::max(r.protrusionDepth, deepest);
        }
        // Slip: how far each particle's offset from its point on the skin has changed since the fit. Against the skin the cloth actually
        // lies on, which includes the pose correctives. (A plain skinned reference differs from that skin by up to a centimetre at the
        // ankle and would count the correctives as slip.)
        anchorOffset.assign(P.size(), 0.0f);
        double meanOffset = 0.0;
        for (const SockRetentionAnchor& a : *sock.retention) {
            const Vec3 now = P[a.particle] - collider.surfacePoint(a.triangle, a.barycentric);
            const float s = std::abs(glm::length(now) - restOffset[a.particle]);
            anchorOffset[a.particle] = s;
            meanOffset += s;
        }
        auto slip = [&](const std::vector<uint32_t>& set) {
            float out = 0.0f;
            for (uint32_t i : set) out = std::max(out, anchorOffset[i]);
            return out;
        };
        // The cloth must stay cloth: mean offset change, not a rigid follower of the skin.
        r.meanFree = std::max(r.meanFree, static_cast<float>(meanOffset / static_cast<double>(std::max<size_t>(sock.retention->size(), 1))));
        for (int foot = 0; foot < 2; ++foot) {
            r.toe = std::max(r.toe, slip(sock.toeVertices[foot]));
            r.heel = std::max(r.heel, slip(sock.heelVertices[foot]));
            r.cuff = std::max(r.cuff, slip(sock.cuffBelowVertices[foot]));
        }
        r.frames = f + 1;
    }
    r.stepMs /= std::max(frames, 1);
    r.retentionLimited = retentionStats->limited;
    return r;
}
}

int main(int argc, char** argv) {
    CLO3D_CHECK(argc >= 2);
    const SockStyle style = sockStyleFromKey(argv[1]);
    CLO3D_CHECK(style != SockStyle::None);
    const std::string onlyClip = argc >= 3 ? argv[2] : "";
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    std::vector<NamedClip> clips;
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), body.rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        if (onlyClip.empty() || loaded.clip.name == onlyClip) clips.push_back(std::move(loaded.clip));
    }
    CLO3D_CHECK(!clips.empty());
    FootwearBuild build = FootwearBuilder::build(FootwearDefinition::make(FootwearKind::None, style), body);
    if (!build.ok()) std::printf("build error: %s\n", build.error.c_str());
    CLO3D_CHECK(build.ok());
    std::printf("METRIC sock_build style=%s particles=%zu pattern_ms=%.0f fit_ms=%.0f fit_steps=%d\n", argv[1], build.sock->particleCount(), build.sockBuildMilliseconds, build.sockFitMilliseconds, build.sockFit.steps);
    std::fflush(stdout);
    std::set<std::string> seen;
    int unnamed = 0;
    for (const NamedClip& clip : clips) {
        for (int substeps : {8, 4}) {
            const SockResult r = run(body, build, clip, substeps);
            const bool accurate = substeps == 8;
            bool ok = true;
            auto gate = [&](const char* metric, float value, float limit) {
                if (value <= limit) return;
                ok = false;
                if (!accurate) return;
                const std::string name = std::string(argv[1]) + " " + clip.name + " " + metric;
                std::printf("EXCEEDED %s value=%.4f limit=%.4f %s\n", name.c_str(), value, limit, kKnown.count(name) ? "(named)" : "(UNNAMED)");
                seen.insert(name);
                if (!kKnown.count(name)) ++unnamed;
            };
            gate("fraction", r.fraction, 0.02f);
            gate("depth", r.depth, 0.015f);
            gate("seam_gap", r.gap, 0.015f);
            gate("stretch_p95", r.p95, 0.20f);
            gate("toe_slip", r.toe, 0.025f);
            gate("heel_slip", r.heel, 0.025f);
            gate("cuff_slip", r.cuff, 0.012f);
            std::printf("METRIC sock_motion style=%s clip=\"%s\" quality=%s substeps=%d within=%d finite=%d non_finite=%zu frames=%d inside_worst=%zu/%zu fraction=%.4f depth_mm=%.2f seam_gap_mm=%.2f "
                        "stretch_p95=%.3f stretch_max=%.2f speed_max=%.2f toe_slip_mm=%.1f heel_slip_mm=%.1f cuff_slip_mm=%.1f mean_free_mm=%.2f retention_limited=%zu skin_dist_p95_mm=%.2f skin_dist_max_mm=%.2f bone_drift_p95_mm=%.1f bone_drift_max_mm=%.1f protruding=%zu protrusion_mm=%.2f min_y_mm=%.1f step_ms=%.1f worst_step_ms=%.1f\n",
                        argv[1], clip.name.c_str(), accurate ? "accurate" : "interactive", substeps, ok, r.finite, r.nonFinite, r.frames, r.inside, r.particles, r.fraction, r.depth * 1e3f, r.gap * 1e3f,
                        r.p95, r.maxStretch, r.speed, r.toe * 1e3f, r.heel * 1e3f, r.cuff * 1e3f, r.meanFree * 1e3f, r.retentionLimited, r.skinDistP95 * 1e3f, r.skinDistMax * 1e3f, r.boneDriftP95 * 1e3f, r.boneDriftMax * 1e3f, r.protruding, r.protrusionDepth * 1e3f, r.minY * 1e3f, r.stepMs, r.worstStepMs);
            std::fflush(stdout);
            CLO3D_CHECK(r.finite);
            CLO3D_CHECK(r.meanFree > 0.0005f);   // retention must not have turned the sock into a skinned surface
        }
    }
    if (onlyClip.empty()) for (const std::string& k : kKnown) if (k.rfind(argv[1], 0) == 0 && !seen.count(k)) std::printf("STALE named limitation (strict limit now passes): %s\n", k.c_str());
    std::printf("test_sock_motion %s unnamed_exceedances=%d\n", argv[1], unnamed);
    CLO3D_CHECK(unnamed == 0);
    std::printf("test_sock_motion OK\n");
    return 0;
}
