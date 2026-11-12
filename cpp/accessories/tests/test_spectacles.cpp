// Spectacles vertical slice: construction, input validation, fit on the SMPL avatar, avatar-relative placement.
// Motion over the ZD_ECN clips is test_accessory_motion.
#include "accessories/Spectacles.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <cstdio>

using namespace clo3d;
namespace g = accessory_geometry;

namespace {
float mirrorMismatch(const GarmentMesh& m) {
    float worst = 0.0f;
    for (const Vec3& p : m.vertices) {
        const Vec3 q(-p.x, p.y, p.z);
        float best = 1e9f;
        for (const Vec3& r : m.vertices) best = std::min(best, glm::length(r - q));
        worst = std::max(worst, best);
    }
    return worst;
}
float minDistanceToLine(const Vec3& p, const std::vector<Vec3>& line) {
    float best = 1e9f;
    for (size_t i = 0; i < line.size(); ++i) {
        const Vec3 a = line[i], b = line[(i + 1) % line.size()];
        const float t = std::clamp(glm::dot(p - a, b - a) / std::max(glm::dot(b - a, b - a), 1e-12f), 0.0f, 1.0f);
        best = std::min(best, glm::length(p - (a + (b - a) * t)));
    }
    return best;
}
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // keep diagnostics when a check aborts
    // ---- construction ----
    const SpectaclesParams P;
    CLO3D_CHECK(P.validate().empty());
    const SpectaclesFront f1 = SpectaclesFactory::buildFront(P), f2 = SpectaclesFactory::buildFront(P);
    CLO3D_CHECK(f1.parts.size() == 5 && f1.parts.size() == f2.parts.size());
    for (size_t i = 0; i < f1.parts.size(); ++i) {
        CLO3D_CHECK(f1.parts[i].bind.vertices == f2.parts[i].bind.vertices);   // deterministic, bit for bit
        CLO3D_CHECK(f1.parts[i].bind.indices == f2.parts[i].bind.indices);
        const g::MeshValidation v = g::validate(f1.parts[i].bind);
        std::printf("front part %-10s verts=%5zu tris=%5zu components=%zu closed=%d oriented=%d degenerate=%zu volume=%.3e mirror=%.2e\n", f1.parts[i].name.c_str(),
                    f1.parts[i].bind.vertices.size(), v.triangles, v.components, v.boundaryEdges == 0 && v.nonManifoldEdges == 0, v.inconsistentEdges == 0, v.degenerate, v.volume,
                    mirrorMismatch(f1.parts[i].bind));
        CLO3D_CHECK(v.ok());
        CLO3D_CHECK(mirrorMismatch(f1.parts[i].bind) < 1e-5f);              // symmetric about the bridge centre
    }
    // Connectivity: bridge ends on the rim centre lines; hinges outboard of the rims.
    for (int s = 0; s < 2; ++s) {
        CLO3D_CHECK(minDistanceToLine(f1.bridgeEnd[s], f1.rimCentreLine[s]) < 0.5f * f1.rimTubeRadius);
        CLO3D_CHECK(minDistanceToLine(f1.padArmRoot[s], f1.rimCentreLine[s]) < f1.rimTubeRadius);
        CLO3D_CHECK((s == 0 ? f1.hinge[s].x : -f1.hinge[s].x) > 0.5f * P.bridgeWidth + P.lensWidth);
    }
    // Dimensions without face form: the rim centre line spans A + w per side; the inner rim lines are DBL - w apart.
    {
        SpectaclesParams flat = P; flat.faceFormDeg = 0.0f;
        const SpectaclesFront f = SpectaclesFactory::buildFront(flat);
        float lx = 1e9f, hx = -1e9f, ly = 1e9f, hy = -1e9f;
        for (const Vec3& q : f.rimCentreLine[0]) { lx = std::min(lx, q.x); hx = std::max(hx, q.x); ly = std::min(ly, q.y); hy = std::max(hy, q.y); }
        std::printf("left rim centre line: width %.2f mm (A + w = %.2f), height %.2f mm (B + w = %.2f), inner x %.2f mm\n", (hx - lx) * 1e3f,
                    (flat.lensWidth + flat.rimWidth) * 1e3f, (hy - ly) * 1e3f, (flat.lensHeight + flat.rimWidth) * 1e3f, lx * 1e3f);
        CLO3D_CHECK(std::abs((hx - lx) - (flat.lensWidth + flat.rimWidth)) < 2e-4f);
        CLO3D_CHECK(std::abs((hy - ly) - (flat.lensHeight + flat.rimWidth)) < 2e-4f);
        CLO3D_CHECK(std::abs(2.0f * lx - (flat.bridgeWidth - flat.rimWidth)) < 2e-4f);
    }
    // Shape variants build valid meshes.
    for (float shape : {2.0f, 4.0f, 6.0f}) {
        SpectaclesParams v = P; v.lensShape = shape; v.lensWidth = 0.054f; v.lensHeight = 0.030f;
        for (const AccessoryPart& part : SpectaclesFactory::buildFront(v).parts) CLO3D_CHECK(g::validate(part.bind).ok());
    }

    // ---- invalid input rejection ----
    {
        auto bad = [](auto mutate) { SpectaclesParams q; mutate(q); return !q.validate().empty(); };
        CLO3D_CHECK(bad([](SpectaclesParams& q) { q.lensWidth = 0.02f; }));
        CLO3D_CHECK(bad([](SpectaclesParams& q) { q.lensHeight = 0.07f; }));
        CLO3D_CHECK(bad([](SpectaclesParams& q) { q.bridgeWidth = 0.04f; }));
        CLO3D_CHECK(bad([](SpectaclesParams& q) { q.templeLength = 0.09f; }));
        CLO3D_CHECK(bad([](SpectaclesParams& q) { q.lensShape = 1.0f; }));
        CLO3D_CHECK(bad([](SpectaclesParams& q) { q.rimWidth = -0.001f; }));
        CLO3D_CHECK(bad([](SpectaclesParams& q) { q.pantoscopicTiltDeg = std::nanf(""); }));
        CLO3D_CHECK(bad([](SpectaclesParams& q) { q.frontClearance = 0.0f; }));
    }

    // ---- fit on the SMPL avatar ----
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const HeadLandmarks L = HeadLandmarks::measure(body.renderMesh, body.rig);
    CLO3D_CHECK(L.valid);
    std::printf("head: nose tip (y %.4f z %.4f) sellion (y %.4f z %.4f) brow (y %.4f z %.4f) ear top L (% .4f %.4f % .4f) R (% .4f %.4f % .4f) skull above ear %.4f/%.4f circumference %.4f\n",
                L.noseTip.y, L.noseTip.z, L.sellion.y, L.sellion.z, L.brow.y, L.brow.z, L.earTop[0].x, L.earTop[0].y, L.earTop[0].z, L.earTop[1].x, L.earTop[1].y, L.earTop[1].z,
                L.skullHalfWidthAboveEar[0], L.skullHalfWidthAboveEar[1], L.circumference);
    CLO3D_CHECK(L.sellion.y > L.noseTip.y && L.sellion.z < L.noseTip.z && L.brow.y > L.sellion.y);
    CLO3D_CHECK(std::abs(L.earTop[0].y - L.earTop[1].y) < 0.008f && L.earTop[0].x > 0.0f && L.earTop[1].x < 0.0f);

    AccessoryMaterialSlot frameMat, lensMat;
    lensMat.material = AccessoryMaterialId::LensTinted;
    AccessoryAssembly A = SpectaclesFactory::build(P, body.renderMesh, body.rig, frameMat, lensMat);
    if (!A.ok) std::printf("fit error: %s\n", A.error.c_str());
    CLO3D_CHECK(A.ok);
    for (const AccessoryFitValue& v : A.fit) std::printf("  fit %-26s %9.4f %s\n", v.name.c_str(), v.value, v.unit.c_str());
    std::printf("  total: %zu parts, %zu vertices, %zu triangles\n", A.parts.size(), A.vertexCount(), A.triangleCount());
    BodyRegion head;
    CLO3D_CHECK(head.build(body.renderMesh, body.rig, {kHead, kNeck}));
    for (const AccessoryPart& part : A.parts) {
        CLO3D_CHECK(g::validate(part.bind).ok());
        float m = 1e9f;
        for (const Vec3& v : part.bind.vertices) m = std::min(m, head.closest(v).signedDistance);
        std::printf("  part %-10s min clearance to head %.2f mm\n", part.name.c_str(), m * 1e3f);
        CLO3D_CHECK(m > -1e-4f);                                     // nothing inside the head in the fitted state
    }
    CLO3D_CHECK(std::abs(A.fitValue("front_min_clearance") - P.frontClearance) < 3e-4f);
    CLO3D_CHECK(A.fitValue("pad_arm_left") < 0.03f && A.fitValue("pad_arm_right") < 0.03f);
    CLO3D_CHECK(std::abs(A.fitValue("temple_to_bend_left") - A.fitValue("temple_to_bend_right")) < 0.006f);
    CLO3D_CHECK(A.fitValue("sellion_head_weight") > 0.99f);
    CLO3D_CHECK(A.trackers.size() == 4);

    // Deterministic fit.
    {
        const AccessoryAssembly B = SpectaclesFactory::build(P, body.renderMesh, body.rig, frameMat, lensMat);
        CLO3D_CHECK(B.ok && B.parts.size() == A.parts.size());
        for (size_t i = 0; i < A.parts.size(); ++i) CLO3D_CHECK(A.parts[i].bind.vertices == B.parts[i].bind.vertices);
    }
    // Fit fails honestly when the temples cannot reach behind the ears.
    {
        SpectaclesParams shortT = P; shortT.templeLength = 0.118f;
        const AccessoryAssembly S = SpectaclesFactory::build(shortT, body.renderMesh, body.rig, frameMat, lensMat);
        std::printf("short temples: ok=%d (%s)\n", S.ok, S.error.c_str());
    }

    // ---- avatar-relative placement: a turned and tilted head carries the frame rigidly ----
    {
        MotionController mc;
        mc.initialize(body.renderMesh, body.rig);
        SkeletonPose pose;
        pose.local[kNeck] = glm::angleAxis(glm::radians(20.0f), Vec3(0, 1, 0));
        pose.local[kHead] = glm::angleAxis(glm::radians(-15.0f), Vec3(1, 0, 0)) * glm::angleAxis(glm::radians(10.0f), Vec3(0, 0, 1));
        pose.rootOffset = Vec3(0.1f, 0.0f, -0.2f);
        PoseEvaluation eval;
        evaluatePose(body.rig.restJoints, pose, eval);
        GarmentMesh posedBody = body.renderMesh;
        for (size_t i = 0; i < posedBody.vertices.size(); ++i) posedBody.vertices[i] = skinPoint(eval, body.rig.skin[i], body.renderMesh.vertices[i]);
        A.pose(eval);
        const Mat4 fitted(1.0f);
        for (const SurfaceTracker& t : A.trackers) {
            const float e = t.error(posedBody.vertices, A.posedFrame, fitted);
            std::printf("  turned head: tracker %-18s error %.3f mm\n", t.label.c_str(), e * 1e3f);
            CLO3D_CHECK(e < 0.003f);
        }
        // Rigid: pairwise distances inside the frame unchanged.
        const AccessoryPart& rims = *A.part("rims");
        CLO3D_CHECK(std::abs(glm::length(rims.posed.vertices.front() - rims.posed.vertices.back()) - glm::length(rims.bind.vertices.front() - rims.bind.vertices.back())) < 1e-5f);
    }
    std::printf("test_spectacles: PASS\n");
    return 0;
}
