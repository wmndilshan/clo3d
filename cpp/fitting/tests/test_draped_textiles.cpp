// Draped textiles beyond the saree (TEXTILE_DRAPING_ARCHITECTURE.md, GENERALIZED_DRAPING_VALIDATION.md): dupatta
// and shawl built from DrapedTextileDefinition with the shared drape primitives, worn over the saree blouse in the
// layered outfit (layer 3: blouse collision, self-collision, shoulder pins on the blouse for the dupatta).
// Checked: deterministic initialisation, fabric size, attachments; settle; Idle / Walk / Spin every frame:
// finite, body penetration (<= 2%, depth <= 15 mm), stretch p95 <= 20%, retention: the centre of its middle section
// moves less than 0.15 m relative to the neck joint from its fitted offset (it stays on the shoulders / back).
// Gated: Idle and Walk; Spin reported.
#include "SareeMotionHarness.h"
#include <cstdio>
#include <set>

using namespace clo3d;
using namespace clo3d::test;

struct TextileRun {
    bool finite = true;
    float p95 = 0, maxSpeed = 0, depth = 0, retention = 0;
    size_t penetrating = 0, particles = 0;
    double stepMs = 0;
    bool within() const { return finite && p95 <= 0.20f && depth <= 0.015f && penetrating <= particles / 50 && retention <= 0.15f; }
};

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    std::vector<NamedClip> clips;
    clips.push_back(ProceduralClipLibrary::buildDefault(body.rig.restJoints)[0]);   // Idle
    for (NamedClip& c : loadZdecnClips(body)) if (c.name == "Walk" || c.name == "Spin") clips.push_back(c);
    CLO3D_CHECK(clips.size() == 3);
    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, MotionController::kAPoseClip);
    const auto& J = aPose.evaluation().jointPositions;
    int failures = 0;
    for (TextileKind kind : {TextileKind::Dupatta, TextileKind::Shawl}) {
        const DrapedTextileDefinition td = DrapedTextileDefinition::of(kind);
        const DrapedTextileResult a = DrapedTextileInitializer::initialize(td, J, collider), b = DrapedTextileInitializer::initialize(td, J, collider);
        CLO3D_CHECK(a.ok() && a.placed == b.placed);   // deterministic
        CLO3D_CHECK(std::abs(a.panel.length - td.fabric.length) < 1e-6f && std::abs(a.panel.width - td.fabric.width) < 1e-6f);
        size_t pinned = 0;
        for (const auto& v : a.attachmentVertices) pinned += v.size();
        if (kind == TextileKind::Dupatta) CLO3D_CHECK(a.attachmentVertices.size() == 2 && !a.attachmentVertices[0].empty() && !a.attachmentVertices[1].empty());
        OutfitDefinition def;
        def.includeSaree = false;
        def.accessory = kind;
        SareeOutfit::syncDesign(def);
        const OutfitBuild ob = SareeOutfit::build(body.landmarks, J, collider, def);
        CLO3D_CHECK(ob.ok() && ob.accessoryVertices == a.placed.size() && ob.sareeVertices == 0);
        GarmentSimulation fitted;
        CLO3D_CHECK(fitted.setupSewn(ob.garment.sewn, collider, ob.garment.sim));
        const FitReport fit = fitted.fit(ob.garment.fit);
        std::printf("METRIC textile=%s length=%.2f width=%.2f folds=%d particles=%zu path_m=%.2f pinned=%zu cloth_attachments=%zu settle_finite=%d "
                    "settle_p95=%.3f settle_penetrating=%zu\n", td.name.c_str(), td.fabric.length, td.fabric.width, td.folds, ob.accessoryVertices,
                    a.pathLength, pinned, ob.clothAttachments, fit.finite, fit.strain.p95, fit.penetration.penetrating);
        CLO3D_CHECK(fit.finite && fit.penetration.penetrating == 0);
        const uint32_t base = static_cast<uint32_t>(ob.accessoryBase()), end = base + static_cast<uint32_t>(ob.accessoryVertices);
        std::vector<size_t> cs;
        for (size_t k = 0; k < fitted.solver().distanceConstraints.size(); ++k)
            if (fitted.solver().distanceConstraints[k].p1 >= base) cs.push_back(k);
        std::vector<uint32_t> middle;
        const SareeFabricPanel& p = ob.accessory.panel;
        for (size_t ci = 0; ci < p.columns(); ++ci)
            if (std::abs(p.us[ci] - 0.5f * p.length) < 0.12f) for (size_t r = 0; r < p.rows(); ++r) middle.push_back(base + p.index(ci, r));
        Vec3 c0(0.0f);
        for (uint32_t i : middle) c0 += fitted.solver().positions[i];
        c0 = c0 / static_cast<float>(std::max<size_t>(1, middle.size())) - J[kNeck];
        for (const NamedClip& clip : clips) {
            TextileRun r;
            DeformableBodyCollider col;
            buildBodyCollider(col, body, true);
            MotionController motion;
            motion.initialize(body.renderMesh, body.rig);
            motion.holdClipPose(MotionController::kAPoseClip);
            GarmentMesh skinned = body.renderMesh;
            motion.deformMesh(body.renderMesh, skinned);
            col.update(skinned.vertices);
            col.snapToCurrent();
            GarmentSimulation sim;
            sim.copyStateFrom(fitted, col);
            sim.setSubsteps(8);
            const int idx = motion.addClip(clip);
            motion.setCrossfadeSeconds(0.5f);
            motion.setClipIndex(idx);
            motion.setPlaying(true);
            const float dt = 1.0f / 60.0f;
            const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
            for (int f = 0; f < frames; ++f) {
                motion.advance(dt);
                motion.deformMesh(body.renderMesh, skinned);
                col.update(skinned.vertices);
                const ClothFrameMetrics m = sim.step(dt, false);
                r.stepMs += m.stepMilliseconds / frames;
                const XPBDClothSolver& s = sim.solver();
                float mx;
                r.p95 = std::max(r.p95, SareeMetrics::stretchP95(s, cs, mx));
                size_t inside = 0;
                for (uint32_t i = base; i < end; ++i) {
                    const Vec3& x = s.positions[i];
                    if (!std::isfinite(x.x) || !std::isfinite(x.y) || !std::isfinite(x.z)) { r.finite = false; continue; }
                    r.maxSpeed = std::max(r.maxSpeed, glm::length(s.velocities[i]));
                    if (s.invMass[i] <= 0.0f) continue;
                    const BodyContact c = col.closest(x);
                    if (c.found && c.signedDistance < 0.0f) { ++inside; r.depth = std::max(r.depth, -c.signedDistance); }
                }
                r.penetrating = std::max(r.penetrating, inside);
                r.particles = end - base;
                Vec3 cm(0.0f);
                for (uint32_t i : middle) cm += s.positions[i];
                cm /= static_cast<float>(std::max<size_t>(1, middle.size()));
                r.retention = std::max(r.retention, glm::length((cm - motion.evaluation().jointPositions[kNeck]) - c0));
            }
            const bool gated = clip.name != "Spin";
            std::printf("TEXTILE %s clip=%s within=%d gated=%d finite=%d stretch_p95=%.3f penetrating=%zu/%zu depth_mm=%.2f retention_m=%.3f speed_max=%.2f step_ms=%.1f\n",
                        td.name.c_str(), clip.name.c_str(), r.within(), gated, r.finite, r.p95, r.penetrating, r.particles, r.depth * 1000.0f, r.retention,
                        r.maxSpeed, r.stepMs);
            CLO3D_CHECK(r.finite);
            if (gated && !r.within()) { ++failures; std::printf("FAIL %s %s\n", td.name.c_str(), clip.name.c_str()); }
        }
    }
    std::printf("draped_textile_failures=%d\n", failures);
    CLO3D_CHECK(failures == 0);
    std::printf("PASS: draped textiles\n");
    return 0;
}
