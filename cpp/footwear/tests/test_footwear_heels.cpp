// The high-heel collection through the production pipeline, at several heel heights: components, heights as built, ground contact, left and right, fit around
// the posed foot, and the honest mismatch on the flat foot. Motion is in test_footwear_motion.
//
// A heel shoe fits a foot posed for it (FootwearPoseAdaptation). This test does not show anatomical wearability: the posture is a geometric result of the existing
// joints under linear blend skinning, and foot-surface distortion is reported.
#include "avatar/MotionController.h"
#include "avatar/ProceduralClips.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/FootwearCollision.h"
#include "footwear/FootwearSerializer.h"
#include <cstdio>

using namespace clo3d;

namespace {
struct Extent { float minY = 1e9f, maxY = -1e9f; };
Extent extentOf(const FootwearPart* p) {
    Extent e;
    if (!p) return e;
    for (const Vec3& v : p->posed.vertices) { e.minY = std::min(e.minY, v.y); e.maxY = std::max(e.maxY, v.y); }
    return e;
}
}

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const std::array<FootwearKind, 5> kinds = {FootwearKind::StilettoPump, FootwearKind::BlockHeelPump, FootwearKind::WedgeHeel, FootwearKind::PlatformHeel, FootwearKind::AnkleStrapHeel};
    using R = FootwearRegion;
    for (FootwearKind kind : kinds) {
        for (float heightMm : {40.0f, 60.0f, 80.0f}) {
            FootwearDefinition def = FootwearDefinition::make(kind);
            def.heel.heelHeight = heightMm * 0.001f;
            if (kind == FootwearKind::PlatformHeel) def.heel.platformHeight = 0.42f * def.heel.heelHeight;   // the platform stays below the heel at every height
            std::string why;
            CLO3D_CHECK(FootwearSerializer::validate(def, why));
            FootwearAssembly a = FootwearFactory::build(def, body.renderMesh, body.rig);
            if (!a.ok) std::printf("build error: %s\n", a.error.c_str());
            CLO3D_CHECK(a.ok);
            CLO3D_CHECK(a.adaptation.active);
            // The posture: no skeleton data changes, only the overlay.
            MotionController motion;
            motion.initialize(body.renderMesh, body.rig);
            const SkeletonPose plain = motion.currentPose();
            motion.setJointOverlay(a.adaptation.overlay());
            CLO3D_CHECK(motion.jointOverlayActive());
            GarmentMesh posed = body.renderMesh;
            motion.deformMesh(body.renderMesh, posed);
            a.pose(motion.evaluation(), motion.currentPose(), body.rig);
            for (FootSide s : kFootSides) {
                FootwearFootBuild& f = a.foot(s);
                const FootMeasurements& m = f.measurements;
                // Components: real geometry per product.
                CLO3D_CHECK(f.part(R::Footbed) && f.part(R::Outsole));
                const bool wedge = kind == FootwearKind::WedgeHeel;
                if (wedge) { CLO3D_CHECK(!f.part(R::Heel) && !f.part(R::HeelTip) && f.part(R::Platform)); }
                else { CLO3D_CHECK(f.part(R::Heel) && f.part(R::HeelTip) && !f.part(R::Heel)->bind.indices.empty()); }
                if (kind == FootwearKind::PlatformHeel) CLO3D_CHECK(f.part(R::Platform));
                if (kind == FootwearKind::AnkleStrapHeel) { CLO3D_CHECK(f.part(R::Strap) && !f.part(R::Upper) && !f.straps.empty()); }
                else { CLO3D_CHECK(f.part(R::Upper) && f.part(R::HeelCounter)); }
                for (const FootwearPart& p : f.parts) {
                    for (const Vec3& v : p.posed.vertices) CLO3D_CHECK(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z));
                    for (const SkinInfluences& inf : p.skin) { float w = 0.0f; for (float x : inf.weight) w += x; CLO3D_CHECK(std::abs(w - 1.0f) < 1e-3f); }
                }
                // The sole is a closed solid, and a wedge is continuous from heel to forefoot (no separate block).
                // In the pose it was built for: each vertex has its own way back to bind space, so the surfaces coincide here, not in bind space.
                const GarmentMesh sole = FootwearCollision::combined(f, [](R r) { return r == R::Outsole || r == R::Midsole || r == R::Footbed || r == R::Platform; }, true);
                const size_t open = FootwearCollision::boundaryEdges(sole, 5e-5f);
                // As built: ground contact at both ends, the heel's actual height against the configured one.
                const Extent out = extentOf(f.part(R::Outsole));
                const Extent tip = extentOf(f.part(R::HeelTip));
                const float forefootContact = out.minY - a.groundY, tipContact = wedge ? 0.0f : tip.minY - a.groundY;
                const float seatHeight = f.heelSeatY - a.groundY, forefootHeight = f.forefootTopY - a.groundY;
                CLO3D_CHECK(std::abs(forefootContact) < 1e-3f);
                CLO3D_CHECK(wedge || std::abs(tipContact) < 1e-3f);
                // Fit around the posed foot.
                FootwearCollision::FootQuery q;
                FootwearCollision::buildQuery(q, f, body.renderMesh, body.rig);
                const FootwearFootMetrics fit = FootwearCollision::measure(q, f, posed.vertices, body.rig, motion.evaluation());
                // The same shoe on the flat foot: the mismatch, measured.
                FootwearCollision::FootQuery qf;
                FootwearCollision::buildQuery(qf, f, body.renderMesh, body.rig);
                const FootwearFootMetrics flat = FootwearCollision::measure(qf, f, body.renderMesh.vertices, body.rig, motion.evaluation());
                std::printf("METRIC heel kind=%s config_mm=%.0f side=%s ankle_deg=%.1f seat_mm=%.1f forefoot_top_mm=%.1f forefoot_contact_mm=%.2f tip_contact_mm=%.2f open_edges=%zu shell_inside=%zu depth_mm=%.2f through_footbed=%zu depth_mm=%.2f outside_shell=%zu depth_mm=%.2f flat_foot_through=%zu depth_mm=%.1f flat_outside=%zu depth_mm=%.1f\n",
                            footwearKindKey(kind), heightMm, footSideName(s), glm::degrees(a.adaptation.angle[static_cast<size_t>(s)]), seatHeight * 1e3f, forefootHeight * 1e3f, forefootContact * 1e3f, tipContact * 1e3f, open,
                            fit.shellInsideFoot, fit.shellInsideDepth * 1e3f, fit.footThroughSole, fit.footThroughSoleDepth * 1e3f, fit.footOutsideShell, fit.footOutsideDepth * 1e3f, flat.footThroughSole, flat.footThroughSoleDepth * 1e3f, flat.footOutsideShell, flat.footOutsideDepth * 1e3f);
                if (fit.footOutsideShell > 0) {
                    const Vec3 l = m.frame.toLocal(posed.vertices[fit.footOutsideVertex]);
                    std::printf("  outside: deepest foot vertex %u at foot-local %.0f, %.0f, %.0f mm (posed)\n", fit.footOutsideVertex, l.x * 1e3f, l.y * 1e3f, l.z * 1e3f);
                }
                std::fflush(stdout);
                CLO3D_CHECK(open == 0);
                // The heel's height as built: within 10 mm of the configuration. The posture is solved on the coarse foot.
                CLO3D_CHECK(std::abs(seatHeight - def.heel.heelHeight) < 0.012f);
                // The heel is higher than the forefoot.
                CLO3D_CHECK(seatHeight > forefootHeight);
                // Fit on the posed foot stays within the footwear limits of test_footwear_motion.
                CLO3D_CHECK(fit.shellInsideDepth < 0.012f);
                CLO3D_CHECK(fit.footThroughSoleDepth < 0.006f);
                CLO3D_CHECK(fit.footOutsideDepth < 0.006f);
                // The flat foot does not fit the same shoe, and the measure says so (known-mismatch case).
                CLO3D_CHECK(flat.footThroughSole > 0 || flat.footOutsideShell > 0);
            }
            // Left and right on their own sides.
            for (FootSide s : kFootSides) for (const Vec3& v : a.foot(s).part(R::Footbed)->posed.vertices) CLO3D_CHECK(s == FootSide::Left ? v.x > 0.0f : v.x < 0.0f);
            // The overlay leaves no trace: cleared, the avatar's pose is exactly the clip's.
            motion.clearJointOverlay();
            const SkeletonPose restored = motion.currentPose();
            for (int j = 0; j < kSmplJointCount; ++j) CLO3D_CHECK(restored.local[j] == plain.local[j]);
            // Deterministic.
            FootwearAssembly b = FootwearFactory::build(def, body.renderMesh, body.rig);
            for (FootSide s : kFootSides) for (size_t p = 0; p < a.foot(s).parts.size(); ++p) CLO3D_CHECK(a.foot(s).parts[p].bind.vertices == b.foot(s).parts[p].bind.vertices);
        }
    }
    // The overlay is composed exactly once, also while a clip crossfades in. (Regression: the crossfade used to start from the overlaid pose, so the
    // posture was counted twice and three times at the start of a clip.)
    {
        FootwearDefinition d = FootwearDefinition::make(FootwearKind::StilettoPump);
        const auto ov = FootwearFactory::solveAdaptation(d, body.renderMesh, body.rig).overlay();
        const std::vector<NamedClip> clips = ProceduralClipLibrary::buildDefault(body.rig.restJoints);
        CLO3D_CHECK(!clips.empty());
        MotionController with, without;
        for (MotionController* m : {&with, &without}) {
            m->initialize(body.renderMesh, body.rig);
            const int k = m->addClip(clips[1 % clips.size()]);
            m->setCrossfadeSeconds(0.5f);
            if (m == &with) m->setJointOverlay(ov);
            m->setClipIndex(k);
            m->setPlaying(true);
        }
        float worst = 0.0f;
        for (int fr = 0; fr < 60; ++fr) {
            with.advance(1.0f / 60.0f);
            without.advance(1.0f / 60.0f);
            const SkeletonPose a = with.currentPose(), b = without.currentPose();
            for (int j = 0; j < kSmplJointCount; ++j) {
                const glm::quat expect = b.local[j] * ov[j];
                worst = std::max(worst, 1.0f - std::abs(glm::dot(a.local[j], expect)));
            }
        }
        std::printf("METRIC heel_overlay_crossfade worst_quat_error=%.2e\n", worst);
        CLO3D_CHECK(worst < 1e-5f);
    }
    // Higher heels need more ankle angle, and the platform's forefoot is higher than a pump's.
    {
        auto angleAt = [&](float mm) { FootwearDefinition d = FootwearDefinition::make(FootwearKind::StilettoPump); d.heel.heelHeight = mm * 0.001f; return FootwearFactory::solveAdaptation(d, body.renderMesh, body.rig).angle[0]; };
        CLO3D_CHECK(angleAt(40.0f) < angleAt(60.0f) && angleAt(60.0f) < angleAt(80.0f));
        FootwearDefinition plat = FootwearDefinition::make(FootwearKind::PlatformHeel);
        FootwearDefinition pump = FootwearDefinition::make(FootwearKind::StilettoPump);
        CLO3D_CHECK(plat.heel.platformHeight > 0.0f && plat.heel.heelHeight > plat.heel.platformHeight && pump.heel.platformHeight == 0.0f);
        // Heels differ from a platform in what they are measured by: the seat above the ground against the forefoot block.
        CLO3D_CHECK(plat.heel.heelHeight - plat.heel.platformHeight > 0.03f);
        // The stiletto narrows; the block keeps its width.
        const FootwearDefinition blk = FootwearDefinition::make(FootwearKind::BlockHeelPump);
        CLO3D_CHECK(pump.heel.tipWidth < 0.5f * pump.heel.topWidth && blk.heel.tipWidth > 0.5f * blk.heel.topWidth);
        // Socks are not offered on a posed foot.
        CLO3D_CHECK(!FootwearDefinition::make(FootwearKind::StilettoPump, SockStyle::Ankle).hasSock());
    }
    std::printf("test_footwear_heels OK\n");
    return 0;
}
