// Ring vertical slice: finger measurement, construction for the three styles, size handling, invalid input, both hands.
#include "accessories/Ring.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <cstdio>

using namespace clo3d;
namespace g = accessory_geometry;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    {
        auto bad = [](auto mutate) { RingParams q; mutate(q); return !q.validate().empty(); };
        CLO3D_CHECK(RingParams().validate().empty());
        CLO3D_CHECK(bad([](RingParams& q) { q.bandWidth = 0.0f; }));
        CLO3D_CHECK(bad([](RingParams& q) { q.bandThickness = 0.01f; }));
        CLO3D_CHECK(bad([](RingParams& q) { q.sizeOverride = 0.020f; }));
        CLO3D_CHECK(bad([](RingParams& q) { q.positionAlongFinger = 0.10f; }));
        CLO3D_CHECK(bad([](RingParams& q) { q.clearance = std::nanf(""); }));
    }
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    AccessoryMaterialSlot metal, stone;
    metal.material = AccessoryMaterialId::YellowGold; stone.material = AccessoryMaterialId::Gemstone;
    for (AccessorySide side : {AccessorySide::Left, AccessorySide::Right}) {
        for (RingStyle style : {RingStyle::Plain, RingStyle::Signet, RingStyle::StoneSet}) {
            RingParams p; p.style = style;
            const AccessoryAssembly A = RingFactory::build(p, side, body.renderMesh, body.rig, metal, stone);
            if (!A.ok) std::printf("fit error: %s\n", A.error.c_str());
            CLO3D_CHECK(A.ok);
            std::printf("%s %-9s parts=%zu verts=%zu tris=%zu", accessorySideKey(side), ringStyleKey(style), A.parts.size(), A.vertexCount(), A.triangleCount());
            for (const AccessoryFitValue& v : A.fit) std::printf(" %s=%.4f", v.name.c_str(), v.value);
            std::printf("\n");
            CLO3D_CHECK(A.parts.size() == (style == RingStyle::Plain ? 1u : style == RingStyle::Signet ? 2u : 3u));
            BodyRegion hand;
            CLO3D_CHECK(hand.build(body.renderMesh, body.rig, A.contactJoints));
            const AccessoryPart& band = *A.part("band");
            // Inner surface radius about the ring axis equals the fitted inner radius (to the profile's tessellation).
            const Vec3 c = A.bindPoint("ring_centre"), ax = A.bindPoint("ring_axis");
            float rmin = 1e9f;
            for (const Vec3& v : band.bind.vertices) { const Vec3 d = v - c; rmin = std::min(rmin, glm::length(d - ax * glm::dot(d, ax))); }
            CLO3D_CHECK(std::abs(rmin - A.fitValue("inner_radius")) < 2e-4f);
            for (const AccessoryPart& q : A.parts) {
                CLO3D_CHECK(g::validate(q.bind).ok());
                float m = 1e9f;
                for (const Vec3& v : q.bind.vertices) m = std::min(m, hand.closest(v).signedDistance);
                CLO3D_CHECK(m > -1e-4f);   // nothing inside the finger (or a neighbouring finger)
                if (q.name == "band") std::printf("  band min clearance to the hand surface %.3f mm\n", m * 1e3f);
            }
            CLO3D_CHECK(A.fitValue("frame_weight_hand_wrist") > 0.99f);
            CLO3D_CHECK(A.fitValue("iso8653_size_mm") >= 44.0f && A.fitValue("iso8653_size_mm") <= 70.0f);
        }
        // A size smaller than the finger is refused; a larger one builds.
        RingParams small; small.sizeOverride = 0.040f;
        CLO3D_CHECK(!RingFactory::build(small, side, body.renderMesh, body.rig, metal, stone).ok);
        RingParams big; big.sizeOverride = 0.070f;
        const AccessoryAssembly B = RingFactory::build(big, side, body.renderMesh, body.rig, metal, stone);
        CLO3D_CHECK(B.ok && std::abs(B.fitValue("iso8653_size_mm") - 70.0f) < 0.5f);
    }
    // A position where the fingers are not separated fails instead of guessing.
    {
        RingParams p; p.positionAlongFinger = 0.027f;
        const FingerSection F = RingFactory::measureRingFinger(body.renderMesh, body.rig, AccessorySide::Left, 0.020f, 0.002f);
        std::printf("at 20 mm past the hand joint: valid=%d loops=%d (%s)\n", F.valid, F.loops, F.error.c_str());
        CLO3D_CHECK(!F.valid);
    }
    std::printf("test_ring: PASS\n");
    return 0;
}
