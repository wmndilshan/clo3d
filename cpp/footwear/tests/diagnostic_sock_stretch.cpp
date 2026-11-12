// Sock stretch diagnostic (not a CTest test). Controlled experiments on what causes the stretch p95 exceedances:
//   skin_only  the strain the sock's edges would have if every particle simply sat on its skin anchor: the part the body's own deformation
//              forces, whatever the cloth does.
//   base       the production settings.
//   other rows one change each: wider retention, more ease, no friction.
// Also reports where the strained edges are at the worst frame (share of the over-limit edges by region).
// Usage: diagnostic_sock_stretch style clip
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include "footwear/FootwearBuildJob.h"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>

using namespace clo3d;

namespace {
struct Trial {
    const char* name;
    std::function<void(SockFit&)> fit;
    float footRadius = 0.008f, legRadius = 0.016f;
    std::function<void(ClothSimSettings&)> sim;
};

}

int main(int argc, char** argv) {
    CLO3D_CHECK(argc >= 3);
    const SockStyle style = sockStyleFromKey(argv[1]);
    const std::string clipName = argv[2];
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    NamedClip clip;
    bool found = false;
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), body.rig.restJoints);
        if (loaded.ok && loaded.clip.name == clipName) { clip = std::move(loaded.clip); found = true; }
    }
    CLO3D_CHECK(found);
    auto ease2 = [](SockFit& f) { f.ease += 0.02f; f.cuffEase += 0.02f; };
    auto ease4 = [](SockFit& f) { f.ease += 0.04f; f.cuffEase += 0.04f; };
    auto frictionless = [](ClothSimSettings& s) { s.friction = 0.0f; };
    std::vector<Trial> trials = {
        {"base", nullptr},
        {"radius_x0.5", nullptr, 0.004f, 0.008f},
        {"r0.5_ease2", ease2, 0.004f, 0.008f},
        {"r0.5_ease4", ease4, 0.004f, 0.008f},
        {"r0.75_ease2", ease2, 0.006f, 0.012f},
        {"ease4_frict0", ease4, 0.008f, 0.016f, frictionless},
        {"r0.5_e4_frict0", ease4, 0.004f, 0.008f, frictionless},
    };
    // "production": the style's own fit (SockFit::forStyle) and the production retention radii (computeRetention defaults), then one change each.
    const bool production = argc > 3 && std::string(argv[3]) == "production";
    if (production) {
        trials = {
            {"production", nullptr, 0.004f, 0.008f},
            {"prod_leg_ease+1", [](SockFit& f) { f.ease += 0.01f; }, 0.004f, 0.008f},
            {"prod_cuff_ease+1", [](SockFit& f) { f.cuffEase += 0.01f; }, 0.004f, 0.008f},
        };
    }
    for (const Trial& t : trials) {
        SockFit fit = production ? SockFit::forStyle(style) : SockFit{};
        if (t.fit) t.fit(fit);
        SockDesign design;
        auto sock = std::make_shared<SockBuild>(SockGarments::build(style, fit, design, body.renderMesh, body.rig));
        if (!sock->ok) { std::printf("TRIAL style=%s trial=%-16s build failed: %s\n", argv[1], t.name, sock->error.c_str()); continue; }
        if (t.sim) t.sim(sock->sim);
        DeformableBodyCollider bind;
        CLO3D_CHECK(buildBodyCollider(bind, body, true));
        GarmentSimulation fitted;
        CLO3D_CHECK(fitted.setupSewn(sock->sewn, bind, sock->sim));
        const FitReport rep = fitted.fit(sock->fit);
        sock->computeRetention(fitted, bind, t.footRadius, t.legRadius);

        DeformableBodyCollider collider;
        CLO3D_CHECK(buildBodyCollider(collider, body, true));
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        GarmentMesh skinned = body.renderMesh;
        motion.deformMesh(body.renderMesh, skinned);
        collider.update(skinned.vertices);
        collider.snapToCurrent();
        GarmentSimulation sim;
        sim.copyStateFrom(fitted, collider);
        SockRetention::install(sim, collider, sock->retention, sock->sim.thickness);
        sim.setSubsteps(8);
        // Anchor offsets at the fit, for the skin-only strain.
        struct AO { uint32_t p, tri; Vec3 bary; Vec3 local; };
        std::vector<AO> anchors;
        for (uint32_t i = 0; i < fitted.solver().positions.size(); ++i) {   // every particle, the bound cuff included
            const BodyContact c = collider.closest(fitted.solver().positions[i]);
            Vec3 T, B, N;
            collider.surfaceFrame(c.triangle, c.barycentric, T, B, N);
            const Vec3 d = fitted.solver().positions[i] - collider.surfacePoint(c.triangle, c.barycentric);
            anchors.push_back({i, c.triangle, c.barycentric, Vec3(glm::dot(d, T), glm::dot(d, B), glm::dot(d, N))});
        }
        const int index = motion.addClip(clip);
        motion.setCrossfadeSeconds(0.5f);
        motion.setClipIndex(index);
        motion.setPlaying(true);
        const float dt = 1.0f / 60.0f;
        const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
        float worstP95 = 0.0f, worstSkin = 0.0f, worstTime = 0.0f;
        std::array<int, 4> byRegion{};
        int overTotal = 0;
        float atFitP95 = rep.strain.p95;
        std::vector<Vec3> skinOnly = fitted.solver().positions;
        const auto& DC = fitted.solver().distanceConstraints;
        std::vector<float> strains(DC.size()), skinStrains(DC.size());
        float worstSkinDist = 0.0f, worstDepth = 0.0f, worstGap = 0.0f;
        for (int f = 0; f < frames; ++f) {
            motion.advance(dt);
            motion.deformMesh(body.renderMesh, skinned);
            collider.update(skinned.vertices);
            sim.step(dt, false);
            const auto& P = sim.solver().positions;
            {
                std::vector<float> dist;
                for (size_t i = 0; i < P.size(); ++i) {
                    const BodyContact c = collider.closest(P[i]);
                    if (!c.found) continue;
                    dist.push_back(std::abs(c.signedDistance));
                    if (c.signedDistance < 0.0f) worstDepth = std::max(worstDepth, -c.signedDistance);
                }
                std::sort(dist.begin(), dist.end());
                worstSkinDist = std::max(worstSkinDist, dist[static_cast<size_t>(0.95f * static_cast<float>(dist.size() - 1))]);
                worstGap = std::max(worstGap, sim.maxSeamGap());
            }
            for (const AO& a : anchors) {
                Vec3 T, B, N;
                collider.surfaceFrame(a.tri, a.bary, T, B, N);
                skinOnly[a.p] = collider.surfacePoint(a.tri, a.bary) + T * a.local.x + B * a.local.y + N * a.local.z;
            }
            for (size_t i = 0; i < DC.size(); ++i) {
                strains[i] = glm::length(P[DC[i].p1] - P[DC[i].p2]) / DC[i].restLength - 1.0f;
                skinStrains[i] = glm::length(skinOnly[DC[i].p1] - skinOnly[DC[i].p2]) / DC[i].restLength - 1.0f;
            }
            // The production definition for the cloth, and the same percentile base for the skin-only strain.
            const float p = sim.strain().p95;
            std::sort(skinStrains.begin(), skinStrains.end());
            const float ps = std::max(0.0f, skinStrains[static_cast<size_t>(0.95f * static_cast<float>(skinStrains.size() - 1))]);
            worstSkin = std::max(worstSkin, ps);
            if (p > worstP95) {
                worstP95 = p;
                worstTime = (f + 1) * dt;
                byRegion = {};
                overTotal = 0;
                for (size_t i = 0; i < DC.size(); ++i) {
                    if (strains[i] <= 0.15f) continue;
                    ++overTotal;
                    const FootMeasurements& m = sock->feet[sock->sewn.vertexPanel[DC[i].p1] / 2].measurements;
                    const Vec3 l = m.frame.toLocal(fitted.solver().positions[DC[i].p1]);
                    int r = 0;                                     // 0 leg, 1 ankle crease, 2 heel and sole, 3 forefoot and toe
                    if (l.z > 0.55f * m.length) r = 3;
                    else if (l.y < 0.5f * m.ankleHeight) r = 2;
                    else if (l.y < m.ankleHeight + 0.05f) r = 1;
                    ++byRegion[r];
                }
            }
        }
        std::printf("TRIAL style=%s clip=\"%s\" trial=%-16s fit_p95=%.3f worst_p95=%.3f t=%.2f skin_only_p95=%.3f skin_dist_p95_mm=%.1f depth_mm=%.1f gap_mm=%.1f over15pct=%d leg=%d ankle=%d heel_sole=%d forefoot=%d\n", argv[1], clipName.c_str(), t.name,
                    atFitP95, worstP95, worstTime, worstSkin, worstSkinDist * 1e3f, worstDepth * 1e3f, worstGap * 1e3f, overTotal, byRegion[0], byRegion[1], byRegion[2], byRegion[3]);
        std::fflush(stdout);
    }
    return 0;
}
