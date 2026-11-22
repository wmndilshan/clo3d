// Automated headless integration test for the Accessories UI session and domain model.
// Validates:
//   1. Session initialization on the SMPL avatar.
//   2. Multi-wear accessory assembly building (all 6 kinds: spectacles, watch, ring, necklace, cap, bangle).
//   3. Layering handling (watch + bangle on same wrist; cap over spectacles).
//   4. Parameter editing, real-time appearance synchronization, and item removal.
//   5. MotionController posing and advance() loop.
//   6. Standalone JSON serialization roundtrip.
//   7. Saree outfit file embedding and legacy outfit backward compatibility.
#include "../../../apps/desktop/src/AccessoriesSession.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace clo3d;
using namespace clo3d::ui;
using K = AccessoryKind;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("=== test_accessory_ui_integration ===\n");

    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    std::printf("Loaded SMPL avatar: %zu vertices, %zu triangles\n",
                body.renderMesh.vertices.size(), body.renderMesh.indices.size() / 3);

    AccessoriesSession session;
    CLO3D_CHECK(session.initialize(body));
    CLO3D_CHECK(session.definitions().empty());
    CLO3D_CHECK(session.worn().empty());
    CLO3D_CHECK(session.selectedIndex() == -1);

    // 1. Build an outfit with all 6 wearable accessory kinds
    std::vector<AccessoryDefinition> outfit = {
        AccessoryDefinition::make(K::Spectacles),
        AccessoryDefinition::make(K::Wristwatch, AccessorySide::Left),
        AccessoryDefinition::make(K::Bangle, AccessorySide::Left),      // layered on same wrist
        AccessoryDefinition::make(K::Ring, AccessorySide::Right),
        AccessoryDefinition::make(K::Necklace),
        AccessoryDefinition::make(K::Cap)                              // layered over spectacles
    };

    session.apply(outfit);
    CLO3D_CHECK(session.definitions().size() == 6);
    CLO3D_CHECK(session.worn().size() == 6);

    for (size_t i = 0; i < session.worn().size(); ++i) {
        const auto& w = session.worn()[i];
        CLO3D_CHECK(w.ok());
        CLO3D_CHECK(!w.assembly.parts.empty());
        CLO3D_CHECK(w.assembly.vertexCount() > 0);
        CLO3D_CHECK(w.assembly.triangleCount() > 0);
        std::printf("  [%zu] %-12s: parts=%zu, vertices=%zu, triangles=%zu (OK)\n",
                    i, accessoryKindName(w.definition.kind),
                    w.assembly.parts.size(), w.assembly.vertexCount(), w.assembly.triangleCount());
    }

    // 2. Cap temple channel verification (layering with spectacles)
    const auto& capWorn = session.worn()[5];
    CLO3D_CHECK(capWorn.definition.kind == K::Cap);
    float templeChannelEase = capWorn.assembly.fitValue("temple_channel_max_extra_ease", -1.0f);
    std::printf("  Cap temple channel extra ease: %.2f mm\n", templeChannelEase * 1e3f);
    CLO3D_CHECK(templeChannelEase >= 0.0f);

    // 3. Selection and parameter updates
    session.setSelectedIndex(0); // Spectacles
    CLO3D_CHECK(session.selectedIndex() == 0);
    CLO3D_CHECK(session.workingDefinition().kind == K::Spectacles);
    session.workingDefinition().spectacles.lensWidth = 0.055f;
    session.updateSelectedItem();
    CLO3D_CHECK(session.definitions()[0].spectacles.lensWidth == 0.055f);
    CLO3D_CHECK(session.worn()[0].definition.spectacles.lensWidth == 0.055f);

    // 4. Real-time appearance synchronization (no rebuild needed)
    session.workingDefinition().primary.overrideColor = true;
    session.workingDefinition().primary.color = Vec3(0.85f, 0.15f, 0.25f);
    session.syncAppearance();
    CLO3D_CHECK(session.definitions()[0].primary.overrideColor);
    CLO3D_CHECK(session.worn()[0].definition.primary.overrideColor);
    CLO3D_CHECK(session.worn()[0].assembly.parts[0].material.overrideColor);
    CLO3D_CHECK(session.worn()[0].assembly.parts[0].material.color == Vec3(0.85f, 0.15f, 0.25f));

    // 4b. Transparency and renderability guard verification (Stage D regression)
    {
        // Spectacles lenses must be suppressed from rendering (no OIT)
        const auto* lensesPart = session.worn()[0].assembly.part("lenses");
        CLO3D_CHECK(lensesPart != nullptr);
        CLO3D_CHECK(!lensesPart->renderable); // must not be renderable
        const auto* rimsPart = session.worn()[0].assembly.part("rims");
        CLO3D_CHECK(rimsPart != nullptr && rimsPart->renderable); // opaque frame remains renderable

        // Ring with gemstone style: test gem suppression
        AccessoryDefinition stoneRing = AccessoryDefinition::make(K::Ring, AccessorySide::Left);
        stoneRing.ring.style = RingStyle::StoneSet;
        stoneRing.secondary.material = AccessoryMaterialId::Gemstone;
        auto builtRing = AccessoryFactory::build(stoneRing, body.renderMesh, body.rig);
        CLO3D_CHECK(builtRing.ok());
        const auto* gemPart = builtRing.assembly.part("stone");
        CLO3D_CHECK(gemPart != nullptr);
        CLO3D_CHECK(!gemPart->renderable); // transparent gem suppressed
        const auto* bandPart = builtRing.assembly.part("band");
        CLO3D_CHECK(bandPart != nullptr && bandPart->renderable); // opaque band remains renderable

        // Verify appearance synchronization preserves renderability guard
        session.setSelectedIndex(3); // Ring
        session.workingDefinition().secondary.material = AccessoryMaterialId::Gemstone;
        session.syncAppearance();
        CLO3D_CHECK(session.worn()[3].definition.secondary.material == AccessoryMaterialId::Gemstone);
        // Reset selection back to spectacles for subsequent steps
        session.setSelectedIndex(0);
        std::printf("  Transparency & renderability guards verified (lenses and gems suppressed from opaque draw)\n");
    }

    // 5. Motion controller advance loop
    MotionController motion;
    motion.initialize(body.renderMesh, body.rig);
    session.advance(1.0f / 30.0f, motion, body.renderMesh);
    CLO3D_CHECK(session.poseMs() >= 0.0f);
    std::printf("  Session advance: poseMs = %.2f ms\n", session.poseMs());

    // 6. Draw state querying
    AccessoryDrawState ds = session.drawState();
    CLO3D_CHECK(ds.worn != nullptr);
    CLO3D_CHECK(ds.worn->size() == 6);
    CLO3D_CHECK(!ds.wireframe);
    session.display().wireframe = true;
    session.display().showTrackers = true;
    ds = session.drawState();
    CLO3D_CHECK(ds.wireframe);
    CLO3D_CHECK(ds.showTrackers);

    // 7. Standalone save and load roundtrip
    const std::string accFile = "test_accessory_ui_temp.json";
    std::string msg;
    CLO3D_CHECK(session.saveDefinitions(accFile, msg));
    std::printf("  Save: %s\n", msg.c_str());
    CLO3D_CHECK(std::filesystem::exists(accFile));

    session.clear();
    CLO3D_CHECK(session.definitions().empty());
    CLO3D_CHECK(session.worn().empty());

    CLO3D_CHECK(session.loadDefinitions(accFile, msg));
    std::printf("  Load: %s\n", msg.c_str());
    CLO3D_CHECK(session.definitions().size() == 6);
    CLO3D_CHECK(session.worn().size() == 6);
    std::filesystem::remove(accFile);

    // 8. Outfit embedding & legacy outfit compatibility
    const std::string outfitFile = "test_accessory_outfit_temp.json";
    {
        std::ofstream out(outfitFile);
        out << "{\n  \"format\": \"clo3d.saree_outfit\",\n  \"version\": 2,\n  \"layers\": []\n}\n";
    }
    CLO3D_CHECK(session.embedInOutfit(outfitFile, msg));
    std::printf("  Embed in outfit: %s\n", msg.c_str());

    session.clear();
    CLO3D_CHECK(session.worn().empty());

    CLO3D_CHECK(session.applyFromOutfit(outfitFile, msg));
    std::printf("  Apply from outfit: %s\n", msg.c_str());
    CLO3D_CHECK(session.definitions().size() == 6);
    CLO3D_CHECK(session.worn().size() == 6);
    std::filesystem::remove(outfitFile);

    // Legacy outfit test (no "accessories" key)
    const std::string legacyFile = "test_legacy_outfit_temp.json";
    {
        std::ofstream out(legacyFile);
        out << "{\n  \"format\": \"clo3d.saree_outfit\",\n  \"version\": 1\n}\n";
    }
    const size_t beforeCount = session.definitions().size();
    CLO3D_CHECK(session.applyFromOutfit(legacyFile, msg));
    CLO3D_CHECK(session.definitions().size() == beforeCount); // remains untouched
    std::filesystem::remove(legacyFile);

    // 9. Remove item test
    session.setSelectedIndex(2); // Bangle
    session.removeSelectedItem();
    CLO3D_CHECK(session.definitions().size() == 5);
    CLO3D_CHECK(session.worn().size() == 5);
    CLO3D_CHECK(session.selectedIndex() == -1);

    std::printf("=== test_accessory_ui_integration PASSED ===\n");
    return 0;
}
