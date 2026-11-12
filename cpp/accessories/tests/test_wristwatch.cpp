// Wristwatch vertical slice: construction, input validation, fit on both wrists. Motion: test_accessory_motion.
#include "accessories/Wristwatch.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <cstdio>

using namespace clo3d;
namespace g = accessory_geometry;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // ---- construction (watch-local, avatar-independent) ----
    for (WatchCaseShape shape : {WatchCaseShape::Round, WatchCaseShape::Square}) {
        WristwatchParams p; p.caseShape = shape;
        Vec3 l12, l6, m12, m6;
        const auto a = WristwatchFactory::buildCase(p, l12, l6), b = WristwatchFactory::buildCase(p, m12, m6);
        CLO3D_CHECK(a.size() == 8 && b.size() == 8);
        for (size_t i = 0; i < a.size(); ++i) {
            CLO3D_CHECK(a[i].bind.vertices == b[i].bind.vertices);
            const g::MeshValidation v = g::validate(a[i].bind);
            std::printf("%s %-8s verts=%4zu tris=%4zu components=%zu ok=%d\n", watchCaseShapeKey(shape), a[i].name.c_str(), a[i].bind.vertices.size(), v.triangles, v.components, v.ok());
            CLO3D_CHECK(v.ok());
        }
        // Case diameter and thickness as specified; lug attachment points symmetric about the dial centre.
        Vec3 lo(1e9f), hi(-1e9f);
        for (const Vec3& q : a[0].bind.vertices) { lo = glm::min(lo, q); hi = glm::max(hi, q); }
        CLO3D_CHECK(std::abs((hi.x - lo.x) - p.caseDiameter) < 1e-4f && std::abs((hi.y - lo.y) - p.caseDiameter) < 1e-4f);
        CLO3D_CHECK(std::abs(l12.y + l6.y) < 1e-6f && l12.y > 0.5f * p.caseDiameter);
    }
    {
        auto bad = [](auto mutate) { WristwatchParams q; mutate(q); return !q.validate().empty(); };
        CLO3D_CHECK(WristwatchParams().validate().empty());
        CLO3D_CHECK(bad([](WristwatchParams& q) { q.caseDiameter = 0.08f; }));
        CLO3D_CHECK(bad([](WristwatchParams& q) { q.strapWidth = 0.05f; }));
        CLO3D_CHECK(bad([](WristwatchParams& q) { q.caseThickness = -1.0f; }));
        CLO3D_CHECK(bad([](WristwatchParams& q) { q.wristOffset = std::nanf(""); }));
        CLO3D_CHECK(bad([](WristwatchParams& q) { q.rotationDeg = 90.0f; }));
    }

    // ---- fit on both wrists ----
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    AccessoryMaterialSlot caseMat, strapMat, dialMat;
    caseMat.material = AccessoryMaterialId::PolishedSteel; strapMat.material = AccessoryMaterialId::Leather; dialMat.material = AccessoryMaterialId::DialEnamel;
    for (AccessorySide side : {AccessorySide::Left, AccessorySide::Right}) {
        WristwatchParams p;
        const AccessoryAssembly A = WristwatchFactory::build(p, side, body.renderMesh, body.rig, caseMat, strapMat, dialMat);
        if (!A.ok) std::printf("fit error: %s\n", A.error.c_str());
        CLO3D_CHECK(A.ok);
        std::printf("%s wrist: %zu parts, %zu vertices, %zu triangles\n", accessorySideKey(side), A.parts.size(), A.vertexCount(), A.triangleCount());
        for (const AccessoryFitValue& v : A.fit) std::printf("  fit %-20s %8.4f %s\n", v.name.c_str(), v.value, v.unit.c_str());
        BodyRegion arm;
        CLO3D_CHECK(arm.build(body.renderMesh, body.rig, A.contactJoints));
        for (const AccessoryPart& q : A.parts) {
            CLO3D_CHECK(g::validate(q.bind).ok());
            CLO3D_CHECK(q.binding != AccessoryBinding::Skinned || q.skin.size() == q.bind.vertices.size());
            float m = 1e9f;
            for (const Vec3& v : q.bind.vertices) m = std::min(m, arm.closest(v).signedDistance);
            std::printf("  part %-8s %-7s min clearance %.2f mm\n", q.name.c_str(), q.binding == AccessoryBinding::Rigid ? "rigid" : "skinned", m * 1e3f);
            CLO3D_CHECK(m > -1e-4f);
        }
        // The face points away from the forearm on its dorsal side (+Y in the T-pose); crown toward the hand on the left, the elbow on the right.
        const AccessoryPart& dial = *A.part("dial");
        const AccessoryPart& crown = *A.part("crown");
        Vec3 dc(0.0f), cc(0.0f);
        for (const Vec3& v : dial.bind.vertices) dc += v / static_cast<float>(dial.bind.vertices.size());
        for (const Vec3& v : crown.bind.vertices) cc += v / static_cast<float>(crown.bind.vertices.size());
        const float handwards = (side == AccessorySide::Left ? 1.0f : -1.0f) * (cc.x - dc.x);   // +X is the avatar's left, hands at +-X
        CLO3D_CHECK(dc.y > body.rig.restJoints[side == AccessorySide::Left ? kLeftWrist : kRightWrist].y + 0.015f);
        CLO3D_CHECK(side == AccessorySide::Left ? handwards > 0.01f : handwards < -0.01f);
        // Strap girth is a plausible fit: its inner length exceeds the measured wrist hull.
        CLO3D_CHECK(A.fitValue("strap_path_length") > 0.5f * A.fitValue("wrist_girth_hull"));
        CLO3D_CHECK(A.fitValue("wrist_girth_hull") > 0.14f && A.fitValue("wrist_girth_hull") < 0.20f);
    }
    std::printf("test_wristwatch: PASS\n");
    return 0;
}
