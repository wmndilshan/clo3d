// Diagnostic (not a CTest test): per strap of a product, the distance from the skin along the strap, in the pose the product was built for.
//   diagnostic_strap_fit <kind> [heel_mm]
// Per strap: min, mean and max skin distance of its vertices, and where the largest gap is (foot-local mm).
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/FootwearCollision.h"
#include <cstdio>
#include <string>

using namespace clo3d;

int main(int argc, char** argv) {
    CLO3D_CHECK(argc >= 2);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    FootwearDefinition def = FootwearDefinition::make(footwearKindFromKey(argv[1]));
    if (argc > 2) def.heel.heelHeight = std::stof(argv[2]) * 0.001f;
    FootwearAssembly a = FootwearFactory::build(def, body.renderMesh, body.rig);
    CLO3D_CHECK(a.ok);
    MotionController motion;
    motion.initialize(body.renderMesh, body.rig);
    if (a.adaptation.active) motion.setJointOverlay(a.adaptation.overlay());
    GarmentMesh posed = body.renderMesh;
    motion.deformMesh(body.renderMesh, posed);
    a.pose(motion.evaluation(), motion.currentPose(), body.rig);
    for (FootSide s : kFootSides) {
        const FootwearFootBuild& f = a.foot(s);
        const FootwearPart* st = f.part(FootwearRegion::Strap);
        if (!st) { std::printf("no straps\n"); return 0; }
        DeformableBodyCollider leg;
        CLO3D_CHECK(leg.build(posed));
        for (const FootwearStrapRange& r : f.straps) {
            float lo = 1e9f, hi = -1e9f, sum = 0.0f;
            Vec3 at(0.0f);
            for (uint32_t i = r.firstVertex; i < r.firstVertex + r.vertexCount; ++i) {
                const BodyContact c = leg.closest(st->posed.vertices[i]);
                if (!c.found) continue;
                lo = std::min(lo, c.signedDistance); sum += c.signedDistance;
                if (c.signedDistance > hi) { hi = c.signedDistance; at = f.measurements.frame.toLocal(st->posed.vertices[i]); }
            }
            std::printf("STRAP side=%s name=%s verts=%u min_mm=%.1f mean_mm=%.1f max_mm=%.1f max_at_local_mm=%.0f,%.0f,%.0f\n", footSideName(s), r.name, r.vertexCount, lo * 1e3f,
                        sum / static_cast<float>(r.vertexCount) * 1e3f, hi * 1e3f, at.x * 1e3f, at.y * 1e3f, at.z * 1e3f);
        }
    }
    return 0;
}
