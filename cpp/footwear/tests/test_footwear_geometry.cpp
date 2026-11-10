// Rigid and hybrid footwear geometry on the SMPL avatar, bind pose: validity, watertight soles, left/right placement,
// clearance from the actual foot, ground contact, determinism.
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/FootwearCollision.h"
#include <cstdio>

using namespace clo3d;

namespace {
PoseEvaluation restPose(const CharacterAsset& body) { PoseEvaluation e; evaluatePose(body.rig.restJoints, SkeletonPose{}, e); return e; }
}

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const PoseEvaluation rest = restPose(body);
    for (int k = 1; k < kFootwearKindCount; ++k) {
        const FootwearKind kind = static_cast<FootwearKind>(k);
        if (footwearIsHeeled(kind)) continue;   // built for a posed foot: test_footwear_heels
        const FootwearDefinition def = FootwearDefinition::make(kind);
        FootwearAssembly a = FootwearFactory::build(def, body.renderMesh, body.rig);
        CLO3D_CHECK(a.ok);
        CLO3D_CHECK(a.groundY < 0.0f);
        a.pose(rest);
        for (FootSide side : kFootSides) {
            const FootwearFootBuild& f = a.foot(side);
            const FootMeasurements& m = f.measurements;
            CLO3D_CHECK(f.part(FootwearRegion::Outsole) && f.part(FootwearRegion::Footbed) && f.part(FootwearRegion::Midsole));
            size_t tris = 0;
            for (const FootwearPart& p : f.parts) {
                CLO3D_CHECK(!p.bind.indices.empty());
                CLO3D_CHECK(p.skin.size() == p.bind.vertices.size());
                tris += p.bind.indices.size() / 3;
                for (uint32_t i : p.bind.indices) CLO3D_CHECK(i < p.bind.vertices.size());
                for (const Vec3& v : p.bind.vertices) CLO3D_CHECK(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z));
                for (const SkinInfluences& s : p.skin) {
                    float w = 0.0f;
                    for (float x : s.weight) w += x;
                    CLO3D_CHECK(std::abs(w - 1.0f) < 1e-3f);
                }
                // At rest skinning is the identity: posed == bind.
                for (size_t i = 0; i < p.bind.vertices.size(); ++i) CLO3D_CHECK(glm::length(p.posed.vertices[i] - p.bind.vertices[i]) < 1e-4f);
            }
            // The sole is a closed solid.
            const GarmentMesh sole = FootwearCollision::combined(f, footwearRegionIsSole, false);
            const size_t open = FootwearCollision::boundaryEdges(sole);
            // Soles are never bound to the skin: only the two foot joints move them.
            for (FootwearRegion r : {FootwearRegion::Outsole, FootwearRegion::Midsole, FootwearRegion::Footbed}) {
                for (const SkinInfluences& s : f.part(r)->skin)
                    for (int q = 0; q < 4; ++q) if (s.weight[q] > 0.0f) CLO3D_CHECK(s.joint[q] == m.ankleJoint || s.joint[q] == m.footJoint);
            }
            // Ground and sole extents.
            float minY = 1e9f, maxZ = -1e9f, minZ = 1e9f;
            for (const Vec3& v : sole.vertices) { minY = std::min(minY, v.y); const Vec3 l = m.frame.toLocal(v); maxZ = std::max(maxZ, l.z); minZ = std::min(minZ, l.z); }
            // Fit metrics in the bind pose.
            FootwearCollision::FootQuery q;
            FootwearCollision::buildQuery(q, f, body.renderMesh, body.rig);
            const FootwearFootMetrics met = FootwearCollision::measure(q, f, body.renderMesh.vertices, body.rig, rest);
            std::printf("METRIC fit kind=%s side=%s parts=%zu tris=%zu sole_open_edges=%zu ground_mm=%.2f sole_min_mm=%.2f toe_clear_mm=%.1f heel_clear_mm=%.1f "
                        "shell_inside=%zu/%zu shell_inside_depth_mm=%.2f foot_through_sole=%zu depth_mm=%.2f foot_outside_shell=%zu depth_mm=%.2f toe_post_inside_mm=%.1f\n",
                        footwearKindKey(kind), footSideName(side), f.parts.size(), tris, open, a.groundY * 1e3f, minY * 1e3f, (maxZ - m.length) * 1e3f, -minZ * 1e3f,
                        met.shellInsideFoot, met.shellVertices, met.shellInsideDepth * 1e3f, met.footThroughSole, met.footThroughSoleDepth * 1e3f,
                        met.footOutsideShell, met.footOutsideDepth * 1e3f, met.toePostInside * 1e3f, footwearRegionKey(met.shellInsideRegion));
            std::fflush(stdout);
            CLO3D_CHECK(open == 0);
            CLO3D_CHECK(std::abs(minY - a.groundY) < 1e-4f);                  // touches the ground: no floating, no penetration
            CLO3D_CHECK(maxZ > m.length && minZ < 0.0f);                       // toe and heel are inside the sole's length
            CLO3D_CHECK(met.footThroughSole == 0);
            CLO3D_CHECK(met.shellInsideFoot == 0);
            CLO3D_CHECK(met.footOutsideShell == 0);
        }
        // The two feet do not overlap and sit on their own sides.
        const GarmentMesh soleL = FootwearCollision::combined(a.foot(FootSide::Left), footwearRegionIsSole, false);
        const GarmentMesh soleR = FootwearCollision::combined(a.foot(FootSide::Right), footwearRegionIsSole, false);
        for (const Vec3& v : soleL.vertices) CLO3D_CHECK(v.x > 0.0f);
        for (const Vec3& v : soleR.vertices) CLO3D_CHECK(v.x < 0.0f);
        // Deterministic.
        FootwearAssembly b = FootwearFactory::build(def, body.renderMesh, body.rig);
        for (FootSide side : kFootSides)
            for (size_t p = 0; p < a.foot(side).parts.size(); ++p)
                CLO3D_CHECK(a.foot(side).parts[p].bind.vertices == b.foot(side).parts[p].bind.vertices);
    }
    std::printf("test_footwear_geometry OK\n");
    return 0;
}
