// Necklace vertical slice: settling on the bind pose, link integrity, contact, determinism, variants, invalid input.
// Motion: test_accessory_motion.
#include "accessories/Necklace.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <chrono>
#include <cstdio>

using namespace clo3d;
namespace g = accessory_geometry;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    {
        auto bad = [](auto mutate) { NecklaceParams q; mutate(q); return !q.validate().empty(); };
        CLO3D_CHECK(NecklaceParams().validate().empty());
        CLO3D_CHECK(bad([](NecklaceParams& q) { q.length = 0.2f; }));
        CLO3D_CHECK(bad([](NecklaceParams& q) { q.linkPitch = 0.0f; }));
        CLO3D_CHECK(bad([](NecklaceParams& q) { q.wireRadius = 0.004f; }));
        CLO3D_CHECK(bad([](NecklaceParams& q) { q.substeps = 0; }));
        CLO3D_CHECK(bad([](NecklaceParams& q) { q.friction = std::nanf(""); }));
    }
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    AccessoryMaterialSlot metal, pend;
    metal.material = AccessoryMaterialId::YellowGold; pend.material = AccessoryMaterialId::YellowGold;
    struct Case { const char* name; NecklaceParams p; };
    std::vector<Case> cases;
    { NecklaceParams p; cases.push_back({"chain+pendant 18in", p}); }
    { NecklaceParams p; p.pendant = false; p.length = 0.40f; cases.push_back({"chain 16in", p}); }
    { NecklaceParams p; p.style = NecklaceStyle::Beaded; p.pendant = false; p.length = 0.56f; p.linkPitch = 0.008f; p.wireRadius = 0.0015f; cases.push_back({"beaded 22in", p}); }
    for (const Case& c : cases) {
        NecklaceChain chain;
        const auto t0 = std::chrono::steady_clock::now();
        const AccessoryAssembly A = NecklaceFactory::build(c.p, body.renderMesh, body.rig, chain, metal, pend);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (!A.ok) std::printf("build error: %s\n", A.error.c_str());
        CLO3D_CHECK(A.ok);
        std::printf("%-20s build+settle %.0f ms, %zu vertices, %zu triangles:", c.name, ms, A.vertexCount(), A.triangleCount());
        for (const AccessoryFitValue& v : A.fit) std::printf(" %s=%.4f", v.name.c_str(), v.value);
        std::printf("\n");
        CLO3D_CHECK(chain.finite());
        CLO3D_CHECK(A.fitValue("settled_strain") < 0.01f);                 // links keep their length (< 1%)
        CLO3D_CHECK(A.fitValue("settled_min_clearance") > -0.001f);         // no link more than 1 mm into the body
        CLO3D_CHECK(A.fitValue("drop_below_neck_joint") > 0.0f);            // hangs below the neck joint
        // Every link is a valid closed mesh: the chain mesh has one component per link.
        const g::MeshValidation v = g::validate(A.part("chain")->posed);
        CLO3D_CHECK(v.ok() && v.components == chain.links);
        if (const AccessoryPart* pp = A.part("pendant")) CLO3D_CHECK(g::validate(pp->posed).ok());
        // Deterministic settling.
        NecklaceChain again;
        NecklaceFactory::build(c.p, body.renderMesh, body.rig, again, metal, pend);
        CLO3D_CHECK(again.x == chain.x);
    }
    // A longer chain hangs lower.
    {
        NecklaceChain a, b;
        NecklaceParams s; s.pendant = false; s.length = 0.42f;
        NecklaceParams l = s; l.length = 0.60f;
        const float da = NecklaceFactory::build(s, body.renderMesh, body.rig, a, metal, pend).fitValue("drop_below_neck_joint");
        const float db = NecklaceFactory::build(l, body.renderMesh, body.rig, b, metal, pend).fitValue("drop_below_neck_joint");
        std::printf("drop: 42 cm %.1f mm, 60 cm %.1f mm\n", da * 1e3f, db * 1e3f);
        CLO3D_CHECK(db > da + 0.03f);
    }
    std::printf("test_necklace: PASS\n");
    return 0;
}
