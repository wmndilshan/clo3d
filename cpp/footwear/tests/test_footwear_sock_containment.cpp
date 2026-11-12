// Sock containment at the shoe opening, on the real fitted sock (2026-11-10, FOOTWEAR_SOCK_COLLAR_COLLISION_ANALYSIS.md).
//
// A sock inside a closed shoe is kept within the shoe: each particle that was inside the shell at fit, when it comes within 0.5 mm of the shell, is put
// back 0.5 mm inside along the nearest shell surface's normal (FootwearClothContact). That shell used to include the collar binding, a closed tube
// around the opening. The sock passes under the binding 1.5-2 mm off the skin; the binding is its nearest surface, and the binding's normal points
// out of the tube: the rule moved those particles up to 17 mm into the binding (438 / 489 crossing pairs per foot after one application, the 475 / 483
// seen from the first frame of every clip). The shell is now the walls (upper, toe cap, heel counter).
//
// Per foot, ankle sock in the school shoe, fitted state (no motion), one application of the rule:
//   fit          no sock / binding crossing (the fit is clean)
//   walls        the rule moves no particle more than 1 mm and leaves no crossing with the binding
//   + binding    the old shell: crossings appear (the failure is real on this geometry; kept as the known-failure case)
// And one substep of the installed hook leaves no crossing with the binding.
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/FootwearBuildJob.h"
#include "footwear/FootwearContact.h"
#include <cstdio>

using namespace clo3d;

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const FootwearDefinition def = FootwearDefinition::make(FootwearKind::SchoolShoe, SockStyle::Ankle);
    FootwearBuild build = FootwearBuilder::build(def, body);
    CLO3D_CHECK(build.ok());
    FootwearAssembly& a = build.assembly;
    PoseEvaluation rest;
    evaluatePose(body.rig.restJoints, SkeletonPose{}, rest);
    a.pose(rest);
    const SockBuild& sock = *build.sock;
    const std::vector<Vec3>& P0 = build.fittedSock->solver().positions;
    const auto& I = sock.sewn.flatMesh.indices;
    for (FootSide s : kFootSides) {
        const size_t k = static_cast<size_t>(s);
        const FootwearFootBuild& f = a.foot(s);
        const FootwearPart* binding = f.part(FootwearRegion::Collar);
        CLO3D_CHECK(binding != nullptr);
        std::vector<uint32_t> cloth;
        for (size_t t = 0; t + 2 < I.size(); t += 3) if (sock.sewn.vertexPanel[I[t]] / 2 == k) cloth.insert(cloth.end(), {I[t], I[t + 1], I[t + 2]});
        const std::vector<uint32_t> contained = particlesInsideShell(f, P0, sock.sewn.vertexPanel, k, body.renderMesh, body.rig);
        CLO3D_CHECK(contained.size() > 100);
        const size_t atFit = countIntersections(P0, cloth, binding->posed.vertices, binding->posed.indices).pairs;
        size_t crossing[2] = {0, 0};
        float maxMove[2] = {0.0f, 0.0f};
        for (int withBinding = 0; withBinding < 2; ++withBinding) {
            DeformableBodyCollider shell;
            CLO3D_CHECK(shell.build(FootwearCollision::combined(f, [&](FootwearRegion r) { return FootwearContactSurfaces::isShellWall(r) || (withBinding && r == FootwearRegion::Collar); }, true)));
            std::vector<Vec3> P = P0;
            for (uint32_t i : contained) {
                const BodyContact c = shell.closest(P[i]);
                if (!c.found || c.signedDistance <= -0.0005f) continue;
                const Vec3 to = c.point - c.normal * 0.0005f;
                maxMove[withBinding] = std::max(maxMove[withBinding], glm::length(to - P[i]));
                P[i] = to;
            }
            crossing[withBinding] = countIntersections(P, cloth, binding->posed.vertices, binding->posed.indices).pairs;
        }
        // The installed hook, one substep from the fitted state (no motion, no gravity).
        XPBDClothSolver solver = build.fittedSock->solver();
        solver.gravity = Vec3(0.0f);
        FootwearContactSurfaces surf;
        surf.build(f); surf.update(f); surf.snap();
        auto st = std::make_shared<FootwearClothContact::State>();
        st->surfaces[k] = &surf;
        st->outside = false;
        st->footbed = true;
        st->thickness = 0.001f;
        st->contained[k] = contained;
        solver.substepHook = nullptr;
        FootwearClothContact::install(solver, st);
        solver.step(1.0f / 60.0f);
        const size_t hook = countIntersections(solver.positions, cloth, binding->posed.vertices, binding->posed.indices).pairs;
        std::printf("METRIC sock_containment side=%s contained=%zu fit_crossing=%zu walls_crossing=%zu walls_max_move_mm=%.2f binding_crossing=%zu binding_max_move_mm=%.1f hook_crossing=%zu\n",
                    footSideName(s), contained.size(), atFit, crossing[0], maxMove[0] * 1e3f, crossing[1], maxMove[1] * 1e3f, hook);
        std::fflush(stdout);
        CLO3D_CHECK(atFit == 0);
        CLO3D_CHECK(crossing[0] == 0 && maxMove[0] < 0.001f);
        CLO3D_CHECK(crossing[1] > 0);   // known-failure case: the old shell
        CLO3D_CHECK(hook == 0);
    }
    std::printf("test_footwear_sock_containment OK\n");
    return 0;
}
