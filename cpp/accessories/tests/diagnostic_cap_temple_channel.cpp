// Diagnostic utility to investigate and measure the Cap temple channel across scenarios (Stage C).
#include "accessories/AccessoryFactory.h"
#include "accessories/AccessoryLayering.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <vector>
#include <cmath>
#include <algorithm>

using namespace clo3d;
using K = AccessoryKind;

namespace {
float minMeshDistance(const GarmentMesh& a, const GarmentMesh& b) {
    float dmin = 1e9f;
    for (const Vec3& va : a.vertices) {
        for (const Vec3& vb : b.vertices) {
            dmin = std::min(dmin, glm::length(va - vb));
        }
    }
    return dmin;
}

float maxVertexDisplacement(const GarmentMesh& a, const GarmentMesh& b) {
    if (a.vertices.size() != b.vertices.size()) return -1.0f;
    float maxD = 0.0f;
    for (size_t i = 0; i < a.vertices.size(); ++i) {
        maxD = std::max(maxD, glm::length(a.vertices[i] - b.vertices[i]));
    }
    return maxD;
}
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("=== DIAGNOSTIC: Cap Temple Channel Investigation ===\n");

    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const GarmentMesh& bind = body.renderMesh;
    const CharacterRig& rig = body.rig;

    // Base definitions
    AccessoryDefinition defaultCap = AccessoryDefinition::make(K::Cap);
    AccessoryDefinition defaultSpecs = AccessoryDefinition::make(K::Spectacles);

    // Scenario 1: Cap without spectacles
    {
        std::printf("\n--- SCENARIO 1: Cap without spectacles ---\n");
        auto worn = AccessoryFactory::buildOutfit({defaultCap}, bind, rig);
        CLO3D_CHECK(worn[0].ok());
        float ease = worn[0].assembly.fitValue("temple_channel_max_extra_ease", -1.0f);
        std::printf("  Extra ease reported: %.3f mm\n", ease * 1e3f);
        std::printf("  Obstacles count: 0 (no spectacles)\n");
    }

    // Scenario 2: Default spectacles plus cap
    {
        std::printf("\n--- SCENARIO 2: Default spectacles plus default cap ---\n");
        auto worn = AccessoryFactory::buildOutfit({defaultSpecs, defaultCap}, bind, rig);
        CLO3D_CHECK(worn[0].ok() && worn[1].ok());
        float ease = worn[1].assembly.fitValue("temple_channel_max_extra_ease", -1.0f);
        std::printf("  Extra ease reported: %.3f mm\n", ease * 1e3f);

        // Check distance from spectacles temples to cap crown
        const AccessoryPart* capCrown = worn[1].assembly.part("crown");
        const AccessoryPart* specTemples = worn[0].assembly.part("temples");
        if (capCrown && specTemples) {
            float d = minMeshDistance(capCrown->bind, specTemples->bind);
            std::printf("  Min distance between spectacles temples and cap crown: %.2f mm\n", d * 1e3f);
        }

        // Compare cap geometry with vs without spectacles
        auto capAlone = AccessoryFactory::buildOutfit({defaultCap}, bind, rig);
        float disp = maxVertexDisplacement(capAlone[0].assembly.part("crown")->bind, capCrown->bind);
        std::printf("  Crown vertex displacement compared to alone: %.3f mm\n", disp * 1e3f);

        // Layering measurement
        std::vector<const WornAccessory*> ptrs = {&worn[0], &worn[1]};
        LayeringReport lr = AccessoryLayering::measure(ptrs);
        std::printf("  Layering contacts: %zu, min distance: %.2f mm, max depth: %.2f mm\n",
                    lr.contacts.size(), lr.minDistance * 1e3f, lr.maxDepth * 1e3f);
    }

    // Scenario 3: Spectacles with wider temples
    {
        std::printf("\n--- SCENARIO 3: Spectacles with wider/thicker temples (templeWidth=5mm, templeHeight=8mm) ---\n");
        AccessoryDefinition wideSpecs = defaultSpecs;
        wideSpecs.spectacles.templeWidth = 0.0050f;
        wideSpecs.spectacles.templeHeight = 0.0080f;

        auto worn = AccessoryFactory::buildOutfit({wideSpecs, defaultCap}, bind, rig);
        CLO3D_CHECK(worn[0].ok() && worn[1].ok());
        float ease = worn[1].assembly.fitValue("temple_channel_max_extra_ease", -1.0f);
        std::printf("  Extra ease reported: %.3f mm\n", ease * 1e3f);

        const AccessoryPart* capCrown = worn[1].assembly.part("crown");
        const AccessoryPart* specTemples = worn[0].assembly.part("temples");
        if (capCrown && specTemples) {
            float d = minMeshDistance(capCrown->bind, specTemples->bind);
            std::printf("  Min distance between temples and cap crown: %.2f mm\n", d * 1e3f);
        }
        std::vector<const WornAccessory*> ptrs = {&worn[0], &worn[1]};
        LayeringReport lr = AccessoryLayering::measure(ptrs);
        std::printf("  Layering contacts: %zu, min distance: %.2f mm, max depth: %.2f mm\n",
                    lr.contacts.size(), lr.minDistance * 1e3f, lr.maxDepth * 1e3f);
    }

    // Scenario 4: Spectacles with larger frame size (lensWidth=60mm, templeLength=155mm)
    {
        std::printf("\n--- SCENARIO 4: Spectacles with larger frame size ---\n");
        AccessoryDefinition largeSpecs = defaultSpecs;
        largeSpecs.spectacles.lensWidth = 0.060f;
        largeSpecs.spectacles.lensHeight = 0.045f;
        largeSpecs.spectacles.templeLength = 0.155f;

        auto worn = AccessoryFactory::buildOutfit({largeSpecs, defaultCap}, bind, rig);
        CLO3D_CHECK(worn[0].ok() && worn[1].ok());
        float ease = worn[1].assembly.fitValue("temple_channel_max_extra_ease", -1.0f);
        std::printf("  Extra ease reported: %.3f mm\n", ease * 1e3f);

        const AccessoryPart* capCrown = worn[1].assembly.part("crown");
        const AccessoryPart* specTemples = worn[0].assembly.part("temples");
        if (capCrown && specTemples) {
            float d = minMeshDistance(capCrown->bind, specTemples->bind);
            std::printf("  Min distance between temples and cap crown: %.2f mm\n", d * 1e3f);
        }
        std::vector<const WornAccessory*> ptrs = {&worn[0], &worn[1]};
        LayeringReport lr = AccessoryLayering::measure(ptrs);
        std::printf("  Layering contacts: %zu, min distance: %.2f mm, max depth: %.2f mm\n",
                    lr.contacts.size(), lr.minDistance * 1e3f, lr.maxDepth * 1e3f);
    }

    // Scenario 5: Constrained cap fit (lower band height and tilted back)
    {
        std::printf("\n--- SCENARIO 5: Constrained cap fit (bandHeightAboveBrow=10mm, bandTiltDeg=24 deg) ---\n");
        AccessoryDefinition lowCap = defaultCap;
        lowCap.cap.bandHeightAboveBrow = 0.010f;
        lowCap.cap.bandTiltDeg = 24.0f;

        // Baseline: low cap built without spectacles fit priority
        auto separateCap = AccessoryFactory::build(lowCap, bind, rig);
        auto separateSpecs = AccessoryFactory::build(defaultSpecs, bind, rig);
        std::vector<const WornAccessory*> sepPtrs = {&separateSpecs, &separateCap};
        LayeringReport sepLR = AccessoryLayering::measure(sepPtrs);
        std::printf("  [Separate/No channel] Layering contacts: %zu, max depth: %.2f mm\n",
                    sepLR.contacts.size(), sepLR.maxDepth * 1e3f);

        // With outfit layering (spectacles obstacles passed to cap)
        auto worn = AccessoryFactory::buildOutfit({defaultSpecs, lowCap}, bind, rig);
        CLO3D_CHECK(worn[0].ok() && worn[1].ok());
        float ease = worn[1].assembly.fitValue("temple_channel_max_extra_ease", -1.0f);
        std::printf("  [Outfit/With channel] Extra ease reported: %.3f mm\n", ease * 1e3f);

        const AccessoryPart* capCrown = worn[1].assembly.part("crown");
        const AccessoryPart* specTemples = worn[0].assembly.part("temples");
        if (capCrown && specTemples) {
            float d = minMeshDistance(capCrown->bind, specTemples->bind);
            std::printf("  Min distance between temples and cap crown: %.2f mm\n", d * 1e3f);
        }

        float disp = maxVertexDisplacement(separateCap.assembly.part("crown")->bind, capCrown->bind);
        std::printf("  Crown max vertex displacement due to channel: %.3f mm\n", disp * 1e3f);

        std::vector<const WornAccessory*> wornPtrs = {&worn[0], &worn[1]};
        LayeringReport wornLR = AccessoryLayering::measure(wornPtrs);
        std::printf("  [Outfit/With channel] Layering contacts: %zu, min distance: %.2f mm, max depth: %.2f mm\n",
                    wornLR.contacts.size(), wornLR.minDistance * 1e3f, wornLR.maxDepth * 1e3f);
    }

    return 0;
}
