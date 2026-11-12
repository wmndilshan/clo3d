// Foot-outside-shell measurement, on controlled displacements of the real foot (FootwearCollision::measure).
//
// A closed shoe covers the foot below its collar line. Two controlled cases per product, from the pose the product was built for:
//   covered   a foot vertex well below the collar, moved 15 mm outward along its normal: through the shoe's wall. Must be counted, at about that depth.
//   open      a foot vertex above the collar line, moved 15 mm outward: outside the shoe by design (nothing covers it). Must not be counted.
// The second is the loafer's former Moonwalk / Toe stand failure and the pump heel above a low counter (FOOTWEAR_FINAL_VALIDATION.md, 2026-11-10).
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/FootwearCollision.h"
#include <cstdio>

using namespace clo3d;

namespace {
float collarLineAt(const FootwearFootBuild& f, const Vec3& local) {
    float best = 1e9f, y = -1e9f;
    for (const Vec3& p : f.part(FootwearRegion::Collar)->posed.vertices) {
        const Vec3 c = f.measurements.frame.toLocal(p);
        const float d = (c.x - local.x) * (c.x - local.x) + (c.z - local.z) * (c.z - local.z);
        if (d < best) { best = d; y = c.y; }
    }
    return y;
}
}

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    for (FootwearKind kind : {FootwearKind::Loafer, FootwearKind::SchoolShoe, FootwearKind::StilettoPump}) {
        FootwearAssembly a = FootwearFactory::build(FootwearDefinition::make(kind), body.renderMesh, body.rig);
        CLO3D_CHECK(a.ok);
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        if (a.adaptation.active) motion.setJointOverlay(a.adaptation.overlay());
        GarmentMesh posed = body.renderMesh;
        motion.deformMesh(body.renderMesh, posed);
        posed.computeNormals();
        a.pose(motion.evaluation(), motion.currentPose(), body.rig);
        const FootwearFootBuild& f = a.foot(FootSide::Left);
        FootwearCollision::FootQuery q;
        FootwearCollision::buildQuery(q, f, body.renderMesh, body.rig);
        const FootwearFootMetrics base = FootwearCollision::measure(q, f, posed.vertices, body.rig, motion.evaluation());
        CLO3D_CHECK(base.footOutsideShell == 0);
        // Pick the two vertices: on the heel's lateral side, low (covered), and at the back of the heel above the collar line (open).
        const FootMeasurements& m = f.measurements;
        uint32_t low = 0, high = 0;
        float lowScore = -1e9f, highScore = -1e9f;
        for (uint32_t v : FootMeasurer::footVertexIndices(body.rig, m)) {
            const Vec3 l = m.frame.toLocal(posed.vertices[v]);
            const float line = collarLineAt(f, l);
            const float lateral = l.x * m.frame.lateralSign();
            if (l.y < line - 0.025f && l.z > 0.03f && l.z < 0.08f && lateral > lowScore) { lowScore = lateral; low = v; }
            if (l.y > line + 0.004f && l.y < line + 0.03f && l.z < 0.03f && -l.z > highScore) { highScore = -l.z; high = v; }
        }
        CLO3D_CHECK(lowScore > -1e8f);
        for (int which = 0; which < 2; ++which) {
            const uint32_t v = which == 0 ? low : high;
            if (which == 1 && highScore < -1e8f) { std::printf("METRIC coverage kind=%s case=open skipped=no_vertex_above_collar\n", footwearKindKey(kind)); continue; }
            std::vector<Vec3> moved = posed.vertices;
            moved[v] += posed.normals[v] * 0.015f;
            // The shell stands off the skin: the expected depth outside is the displacement less the vertex's original distance inside the shell.
            const BodyContact inside = q.upper.closest(posed.vertices[v]);
            const float expected = 0.015f + inside.signedDistance;
            const FootwearFootMetrics mm = FootwearCollision::measure(q, f, moved, body.rig, motion.evaluation());
            const Vec3 l = m.frame.toLocal(posed.vertices[v]);
            std::printf("METRIC coverage kind=%s case=%s vertex=%u local_mm=%.0f,%.0f,%.0f collar_line_mm=%.0f outside=%zu depth_mm=%.1f expected_mm=%.1f\n", footwearKindKey(kind),
                        which == 0 ? "covered" : "open", v, l.x * 1e3f, l.y * 1e3f, l.z * 1e3f, collarLineAt(f, l) * 1e3f, mm.footOutsideShell, mm.footOutsideDepth * 1e3f, expected * 1e3f);
            std::fflush(stdout);
            // The depth is the distance to the nearest shell surface: never more than the push beyond the wall, and less where another part of a
            // thin shell is nearer (the stiletto's quarter, 2.6 of 5.7 mm). On the flat shoes it matches to 0.1 mm.
            if (which == 0) {
                CLO3D_CHECK(expected > 0.002f);
                CLO3D_CHECK(mm.footOutsideShell >= 1);
                CLO3D_CHECK(mm.footOutsideDepth > 0.001f && mm.footOutsideDepth < expected + 0.0015f);
                if (kind != FootwearKind::StilettoPump) CLO3D_CHECK(std::abs(mm.footOutsideDepth - expected) < 0.0015f);
            }
            else CLO3D_CHECK(mm.footOutsideShell == 0);
        }
    }
    std::printf("test_footwear_coverage OK\n");
    return 0;
}
