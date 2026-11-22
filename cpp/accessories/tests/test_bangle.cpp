// Rigid bangle vertical slice: hand passage, wrist containment, hang, geometry, both wrists, invalid input, persistence round trip.
// Motion: test_accessory_motion bangle_left / bangle_right. Layering with the watch: test_accessory_layering.
#include "accessories/AccessoryFactory.h"
#include "accessories/AccessorySerializer.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <cstdio>

using namespace clo3d;
namespace g = accessory_geometry;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    {
        auto bad = [](auto mutate) { BangleParams q; mutate(q); return !q.validate().empty(); };
        CLO3D_CHECK(BangleParams().validate().empty());
        CLO3D_CHECK(bad([](BangleParams& q) { q.bandWidth = 0.05f; }));
        CLO3D_CHECK(bad([](BangleParams& q) { q.bandThickness = 0.0f; }));
        CLO3D_CHECK(bad([](BangleParams& q) { q.clearance = -0.001f; }));
        CLO3D_CHECK(bad([](BangleParams& q) { q.crown = std::nanf(""); }));
    }
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    for (AccessorySide side : {AccessorySide::Left, AccessorySide::Right}) {
        const WornAccessory w = AccessoryFactory::build(AccessoryDefinition::make(AccessoryKind::Bangle, side), body.renderMesh, body.rig);
        if (!w.ok()) std::printf("build error: %s\n", w.assembly.error.c_str());
        CLO3D_CHECK(w.ok());
        const AccessoryAssembly& A = w.assembly;
        std::printf("%s bangle: %zu vertices, %zu triangles:", accessorySideKey(side), A.vertexCount(), A.triangleCount());
        for (const AccessoryFitValue& v : A.fit) std::printf(" %s=%.4f", v.name.c_str(), v.value);
        std::printf("\n");
        const AccessoryPart& band = *A.part("band");
        CLO3D_CHECK(g::validate(band.bind).ok());
        // The opening passes the hand (thumb excluded) and contains the wrist.
        const float inner = A.fitValue("inner_radius");
        CLO3D_CHECK(inner >= A.fitValue("hand_passage_radius") && inner >= A.fitValue("wrist_containment_radius"));
        const Vec3 c = A.bindPoint("centre"), ax = A.bindPoint("axis");
        float rmin = 1e9f;
        for (const Vec3& v : band.bind.vertices) { const Vec3 d = v - c; rmin = std::min(rmin, glm::length(d - ax * glm::dot(d, ax))); }
        CLO3D_CHECK(std::abs(rmin - inner) < 3e-4f);
        // Hanging: rests on the wrist top with the requested clearance, nothing inside the body.
        float m = 1e9f;
        for (const Vec3& v : band.bind.vertices) m = std::min(m, w.region.closest(v).signedDistance);
        std::printf("  band min clearance to the arm %.2f mm, hang drop %.1f mm\n", m * 1e3f, A.fitValue("hang_drop") * 1e3f);
        CLO3D_CHECK(m > -1e-4f);
        CLO3D_CHECK(A.fitValue("hang_drop") > 0.0f);
    }
    // Persistence round trip of a non-default bangle.
    {
        AccessoryDefinition d = AccessoryDefinition::make(AccessoryKind::Bangle, AccessorySide::Right);
        d.bangle.bandWidth = 0.012f; d.bangle.crown = 0.2f; d.primary.material = AccessoryMaterialId::RoseGold;
        const AccessoryLoadResult r = AccessorySerializer::fromJson(nlohmann::json::parse(AccessorySerializer::toJson({d}).dump()));
        CLO3D_CHECK(r.ok && r.items.size() == 1 && r.items[0] == d);
    }
    std::printf("test_bangle: PASS\n");
    return 0;
}
