// Baseball cap vertical slice: construction validity, head fit, size report, invalid input, determinism. Motion: test_accessory_motion.
#include "accessories/Cap.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <cstdio>

using namespace clo3d;
namespace g = accessory_geometry;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    {
        auto bad = [](auto mutate) { CapParams q; mutate(q); return !q.validate().empty(); };
        CLO3D_CHECK(CapParams().validate().empty());
        CLO3D_CHECK(bad([](CapParams& q) { q.brimLength = 0.3f; }));
        CLO3D_CHECK(bad([](CapParams& q) { q.shellThickness = 0.0f; }));
        CLO3D_CHECK(bad([](CapParams& q) { q.crownEase = -0.01f; }));
        CLO3D_CHECK(bad([](CapParams& q) { q.bandTiltDeg = std::nanf(""); }));
    }
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    AccessoryMaterialSlot fabric, accent;
    fabric.material = AccessoryMaterialId::CottonTwill;
    accent.material = AccessoryMaterialId::CottonTwill; accent.overrideColor = true; accent.color = Vec3(0.9f);
    const CapParams P;
    const AccessoryAssembly A = CapFactory::build(P, body.renderMesh, body.rig, fabric, accent);
    if (!A.ok) std::printf("fit error: %s\n", A.error.c_str());
    CLO3D_CHECK(A.ok);
    std::printf("cap: %zu parts, %zu vertices, %zu triangles\n", A.parts.size(), A.vertexCount(), A.triangleCount());
    for (const AccessoryFitValue& v : A.fit) std::printf("  fit %-24s %8.4f %s\n", v.name.c_str(), v.value, v.unit.c_str());
    BodyRegion head;
    CLO3D_CHECK(head.build(body.renderMesh, body.rig, A.contactJoints));
    for (const AccessoryPart& q : A.parts) {
        const g::MeshValidation v = g::validate(q.bind);
        float m = 1e9f;
        for (const Vec3& x : q.bind.vertices) m = std::min(m, head.closest(x).signedDistance);
        std::printf("  part %-9s verts=%5zu components=%zu valid=%d min clearance %.2f mm\n", q.name.c_str(), q.bind.vertices.size(), v.components, v.ok(), m * 1e3f);
        CLO3D_CHECK(v.ok());
        CLO3D_CHECK(m > -1e-4f);
    }
    CLO3D_CHECK(A.fitValue("band_head_circumference") > 0.50f && A.fitValue("band_head_circumference") < 0.64f);
    CLO3D_CHECK(A.fitValue("front_weight_head") > 0.99f);
    // Larger ease gives a taller crown; the cap is shaped from this head.
    {
        CapParams loose = P; loose.crownEase = 0.02f;
        const AccessoryAssembly B = CapFactory::build(loose, body.renderMesh, body.rig, fabric, accent);
        CLO3D_CHECK(B.ok && B.fitValue("crown_height") > A.fitValue("crown_height") + 0.008f);
        const AccessoryAssembly C = CapFactory::build(P, body.renderMesh, body.rig, fabric, accent);
        for (size_t i = 0; i < A.parts.size(); ++i) CLO3D_CHECK(A.parts[i].bind.vertices == C.parts[i].bind.vertices);
    }
    std::printf("test_cap: PASS\n");
    return 0;
}
