// Body collision proxy tests on the SMPL body: BVH closest point vs brute force, inside/outside classification vs
// the pseudo-normal signed distance of TriangleMeshDistance (valid because SMPL is closed and consistently
// oriented), refit after skinning (no stale geometry), projection and penetration measurement.
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "geometry/TriangleMeshDistance.h"
#include "scene/DeformableBodyCollider.h"
#include "scene/BodySelfIntersection.h"
#include "fitting/BodyColliderSetup.h"
#include <cstdio>
#include <random>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;

namespace {

void compareWithReference(const DeformableBodyCollider& collider, const std::vector<Vec3>& vertices,
                          const std::vector<uint32_t>& indices, const char* label) {
    TriangleMeshDistance reference;
    CLO3D_CHECK(reference.build(vertices, indices));
    CLO3D_CHECK(reference.signedQueriesSupported());
    std::mt19937 rng(11);
    std::uniform_real_distribution<float> ux(-0.9f, 0.9f), uy(0.0f, 1.75f), uz(-0.3f, 0.3f), un(-1.0f, 1.0f);
    int nearSurface = 0, signAgree = 0, signTotal = 0;
    float worstDistance = 0.0f;
    for (int k = 0; k < 3000; ++k) {
        Vec3 p;
        if (k % 2 == 0) {
            p = Vec3(ux(rng), uy(rng), uz(rng));
        } else {   // points within a few centimetres of the surface, inside and outside
            const size_t v = static_cast<size_t>(std::abs(un(rng)) * (vertices.size() - 1));
            p = vertices[v] + 0.03f * Vec3(un(rng), un(rng), un(rng));
            ++nearSurface;
        }
        const BodyContact c = collider.closest(p);
        const MeshDistanceQuery r = reference.query(p);
        CLO3D_CHECK(c.found && r.found);
        worstDistance = std::max(worstDistance, static_cast<float>(std::abs(std::abs(c.signedDistance) - r.distance)));
        if (r.distance > 2e-3) {   // sign is ambiguous within numerical noise of the surface
            ++signTotal;
            if ((c.signedDistance < 0.0f) == (r.signedDistance < 0.0)) ++signAgree;
        }
    }
    const float agreement = static_cast<float>(signAgree) / static_cast<float>(signTotal);
    std::printf("%s: |distance| max error %.2e m, inside/outside agreement %.4f (%d/%d), near-surface samples %d\n",
                label, worstDistance, agreement, signAgree, signTotal, nearSurface);
    CLO3D_CHECK(worstDistance < 1e-5f);
    CLO3D_CHECK(agreement > 0.995f);
}

} // namespace

int main() {
    const CharacterAsset smpl = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(smpl.ok);
    DeformableBodyCollider collider;
    CLO3D_CHECK(collider.build(smpl.renderMesh, smpl.rig.collisionTriangle));
    CLO3D_CHECK(collider.triangleCount() == 13776);
    compareWithReference(collider, smpl.renderMesh.vertices, smpl.renderMesh.indices, "bind pose");

    // Animated body: after update() the proxy must answer for the NEW pose (no stale BVH).
    MotionController motion;
    motion.initialize(smpl.renderMesh, smpl.rig);
    motion.setClip(MotionController::Clip::Squat);
    motion.setCrossfadeSeconds(0.0f);
    motion.setPlaying(true);
    motion.advance(0.1f); for (int i = 0; i < 12; ++i) motion.advance(0.1f);
    GarmentMesh posed;
    motion.deformMesh(smpl.renderMesh, posed);
    collider.update(posed.vertices);
    compareWithReference(collider, posed.vertices, posed.indices, "squat pose (refit)");

    // Interpolation: alpha = 0 reproduces the previous pose, alpha = 1 the current one.
    collider.setInterpolation(0.0f);
    const BodyContact atBind = collider.closest(smpl.renderMesh.vertices[100] + Vec3(0.0f, 0.0f, 0.001f));
    CLO3D_CHECK(atBind.found && std::abs(atBind.signedDistance) < 2e-3f);
    collider.setInterpolation(1.0f);

    // Projection: particles placed 5 mm inside the body (shallow enough not to exit thin parts such as fingers)
    // end at the requested thickness outside.
    std::vector<Vec3> particles;
    for (size_t v = 0; v < posed.vertices.size(); v += 97) particles.push_back(posed.vertices[v] - posed.normals[v] * 0.005f);
    const std::vector<float> invMass(particles.size(), 1.0f);
    const PenetrationStats before = collider.measure(particles);
    CLO3D_CHECK(before.penetrating > particles.size() * 9 / 10);
    // One pass can push a particle out of one surface into an adjacent one in concave regions (armpit, between
    // fingers); the cloth solver projects once per substep (4 per frame), so convergence within 4 passes is required.
    PenetrationStats after;
    for (int pass = 1; pass <= 4; ++pass) {
        const ProjectionStats ps = collider.project(particles, invMass, 0.005f);
        after = collider.measure(particles, 0.0f);
        std::printf("projection pass %d: corrected %zu/%zu, max correction %.4f m, penetrating before %zu after %zu\n",
                    pass, ps.corrected, particles.size(), ps.maxCorrection, before.penetrating, after.penetrating);
        if (after.penetrating == 0) break;
    }
    CLO3D_CHECK(after.penetrating == 0 && after.finite);
    std::puts("PASS: deformable body collider (BVH, sign, refit, interpolation, projection)");

    // ---- Shoulder/armpit: upper-arm/torso overlap and the overlap-aware outer hull ------------------------------
    {
        const size_t nt = smpl.renderMesh.indices.size() / 3;
        std::vector<char> arm(nt), torso(nt);
        for (size_t t = 0; t < nt; ++t) {
            const int s = smpl.rig.vertexSegment[smpl.renderMesh.indices[3 * t]];
            arm[t] = bodyPartOfJoint(s) >= 2 && (s == kLeftShoulder || s == kRightShoulder || s == kLeftElbow || s == kRightElbow);
            torso[t] = bodyPartOfJoint(s) == 1;
        }
        auto posedArms = [&](float lower) {
            SkeletonPose p;
            p.local[kLeftShoulder] = rotZ(-lower);
            p.local[kRightShoulder] = rotZ(lower);
            AnimationClip c(1.0f);
            for (int j = 0; j < kSmplJointCount; ++j) { AnimationTransform k; k.rotation = p.local[j]; c.channel(j).addKeyframe(0, k); c.channel(j).addKeyframe(1, k); }
            MotionController m;
            m.initialize(smpl.renderMesh, smpl.rig);
            m.holdClipPose(m.addClip({"pose", c, false}));
            GarmentMesh out;
            m.deformMesh(smpl.renderMesh, out);
            return out;
        };
        const GarmentMesh tpose = posedArms(0.0f), apose = posedArms(0.785398f), down = posedArms(1.40f);
        const auto sT = BodySelfIntersection::measure(tpose, arm, torso);
        const auto sA = BodySelfIntersection::measure(apose, arm, torso);
        const auto sD = BodySelfIntersection::measure(down, arm, torso);
        std::printf("arm/torso piercing edges: T-pose %zu, A-pose 45deg %zu, arms 80deg %zu\n", sT.piercingEdges, sA.piercingEdges, sD.piercingEdges);
        CLO3D_CHECK(sT.piercingEdges == 0 && sA.piercingEdges == 0);   // the A-pose fitting pose is overlap-free
        CLO3D_CHECK(sD.piercingEdges > 50);                             // arms down: the skinned body self-intersects

        DeformableBodyCollider hull;
        CLO3D_CHECK(buildBodyCollider(hull, smpl, true));
        CLO3D_CHECK(hull.culledTriangles() == 0);                       // bind pose: nothing buried
        hull.update(down.vertices);
        const size_t culled = hull.culledTriangles();
        std::printf("overlap culling (arms 80deg): %zu of %zu triangles buried\n", culled, hull.triangleCount());
        CLO3D_CHECK(culled > 0 && culled < hull.triangleCount() / 10);
        // Every culled triangle belongs to the torso or an arm part (never legs, head or the junction band), and a
        // point on a buried torso triangle lies inside an arm part although the full-mesh proxy reports it ON the
        // surface. When the hull's nearest surface is that arm, the point is classified inside (negative); near the
        // edge of a buried patch the nearest hull surface can be an adjacent kept torso triangle, where the sign is
        // legitimately ambiguous. Projection always ends outside the hull.
        DeformableBodyCollider plain;
        plain.build(smpl.renderMesh, smpl.rig.collisionTriangle);
        plain.update(down.vertices);
        size_t checked = 0, nearestIsArm = 0;
        for (uint32_t t = 0; t < hull.triangleCount(); ++t) {
            if (!hull.triangleCulled(t)) continue;
            const int part = bodyPartOfJoint(smpl.rig.vertexSegment[hull.triangleRenderVertex(t, 0)]);
            CLO3D_CHECK(part >= 1 && part <= 3);
            if (part != 1) continue;
            Vec3 c(0.0f);
            for (int k = 0; k < 3; ++k) c += down.vertices[hull.triangleRenderVertex(t, k)] / 3.0f;
            CLO3D_CHECK(std::abs(plain.closest(c).signedDistance) < 1e-4f);
            const float armDepth = std::min(hull.closestInPart(c, 0.2f, 2).signedDistance, hull.closestInPart(c, 0.2f, 3).signedDistance);
            CLO3D_CHECK(armDepth < -0.001f);                                // buried = more than 1 mm inside an arm
            const BodyContact h = hull.closest(c);
            if (bodyPartOfJoint(smpl.rig.vertexSegment[hull.triangleRenderVertex(h.triangle, 0)]) >= 2) {
                CLO3D_CHECK(h.signedDistance < 0.0f);
                ++nearestIsArm;
            }
            std::vector<Vec3> pts = {c};
            const std::vector<float> w = {1.0f};
            for (int pass = 0; pass < 4; ++pass) hull.project(pts, w, 0.005f);
            CLO3D_CHECK(hull.closest(pts[0]).signedDistance > 0.0f);
            ++checked;
        }
        CLO3D_CHECK(checked > 0 && nearestIsArm > 0);
        hull.setOverlapCulling(false);
        CLO3D_CHECK(hull.culledTriangles() == 0);
        std::printf("buried torso points checked: %zu (nearest hull surface is the arm for %zu)\n", checked, nearestIsArm);
        std::puts("PASS: shoulder/armpit overlap measurement and overlap-aware outer hull");
    }
    return 0;
}
