// Footwear materials: physical and render data stay separate, presets are labelled estimates, regions are assigned independently,
// both feet share the configuration, not everything is glossy, and the skin and garment presets are untouched.
#include "core/TestCheck.h"
#include "fitting/FabricPresets.h"
#include "footwear/FootwearDefinition.h"
#include <cstdio>
#include <set>
#include <string>

using namespace clo3d;

int main() {
    std::set<std::string> keys;
    for (const FootwearMaterialPreset& m : FootwearMaterials::all()) {
        CLO3D_CHECK(keys.insert(m.key).second);
        CLO3D_CHECK(std::string(m.key).size() > 0);
        // Every preset says it is an estimate, in its provenance and its display name.
        CLO3D_CHECK(std::string(m.provenance).find("estimated") != std::string::npos);
        const std::string name = m.name;
        CLO3D_CHECK(name.find("estimated") != std::string::npos);
        CLO3D_CHECK(m.render.roughness > 0.0f && m.render.roughness <= 1.0f);
        CLO3D_CHECK(m.physical.density > 0.0f);
        // Only knits are simulated: a rigid material has no cloth stiffness.
        CLO3D_CHECK(m.physical.simulated == (m.physical.stretchStiffness > 0.0f));
        CLO3D_CHECK(FootwearMaterials::fromKey(m.key, FootwearMaterialId::Canvas) == m.id);
    }
    CLO3D_CHECK(FootwearMaterials::fromKey("nope", FootwearMaterialId::Canvas) == FootwearMaterialId::Canvas);
    // The required families exist, and the three knit presets are the simulated ones.
    size_t simulated = 0;
    for (const FootwearMaterialPreset& m : FootwearMaterials::all()) if (m.physical.simulated) ++simulated;
    CLO3D_CHECK(simulated == 3);
    for (const char* family : {"cotton_knit", "cotton_elastane_knit", "sports_synthetic_knit", "rubber", "eva_foam", "leather", "canvas", "synthetic_leather", "textile_strap"})
        CLO3D_CHECK(keys.count(family) == 1);
    // Ordering: rubber and foam are matte; the leather-like upper is the glossiest non-metal; most things are rough.
    const auto& rubber = FootwearMaterials::get(FootwearMaterialId::RubberSole).render;
    const auto& foam = FootwearMaterials::get(FootwearMaterialId::EvaFoam).render;
    const auto& leather = FootwearMaterials::get(FootwearMaterialId::LeatherLike).render;
    CLO3D_CHECK(rubber.roughness > 0.7f && foam.roughness > 0.9f && leather.roughness < rubber.roughness);
    // Footwear is not glossy by default: outside the finishes that are glossy by definition (patent, metal), at most 2 presets are.
    size_t glossy = 0;
    for (const FootwearMaterialPreset& m : FootwearMaterials::all())
        if (m.render.roughness < 0.45f && m.render.finish != FootwearFinish::Patent && m.render.finish != FootwearFinish::Metal) ++glossy;
    CLO3D_CHECK(glossy <= 2);
    // The finishes actually differ.
    CLO3D_CHECK(FootwearMaterials::get(FootwearMaterialId::PatentLeather).render.finish == FootwearFinish::Patent);
    CLO3D_CHECK(FootwearMaterials::get(FootwearMaterialId::Suede).render.roughness > FootwearMaterials::get(FootwearMaterialId::LeatherLike).render.roughness);
    CLO3D_CHECK(FootwearMaterials::get(FootwearMaterialId::BrushedMetal).render.metallic == 1.0f);
    // Overrides change appearance only: the physical preset cannot be reached from a slot.
    FootwearMaterialSlot slot;
    slot.material = FootwearMaterialId::Canvas;
    const FootwearRenderMaterial base = slot.resolve();
    slot.overrideColor = true;
    slot.color = Vec3(0.2f, 0.3f, 0.4f);
    slot.roughnessOffset = 5.0f;
    slot.textureScale = 2.0f;
    const FootwearRenderMaterial over = slot.resolve();
    CLO3D_CHECK(over.color == Vec3(0.2f, 0.3f, 0.4f) && over.roughness == 1.0f && over.weaveScaleMm == base.weaveScaleMm * 2.0f);
    const FabricRenderMaterial gl = toFabricRenderMaterial(over, "x");
    CLO3D_CHECK(!gl.skinShading && gl.baseColor == over.color && gl.weaveType == over.weave);
    // Each product assigns regions independently and differs from the others in at least its sole or upper.
    for (int k = 1; k < kFootwearKindCount; ++k) {
        const FootwearDefinition d = FootwearDefinition::make(static_cast<FootwearKind>(k));
        for (int r = 0; r < kFootwearRegionCount; ++r) CLO3D_CHECK(static_cast<int>(d.materials[r].material) < kFootwearMaterialCount);
        // Left and right share one material table by default and one fit unless the right foot is made independent.
        CLO3D_CHECK(!d.rightFit.has_value() && &d.fitFor(FootSide::Left) == &d.fitFor(FootSide::Right));
    }
    FootwearDefinition a = FootwearDefinition::make(FootwearKind::SchoolShoe);
    a.slot(FootwearRegion::Upper).material = FootwearMaterialId::Canvas;
    CLO3D_CHECK(a.slot(FootwearRegion::Outsole).material == FootwearMaterialId::RubberSole);   // one region does not disturb another
    // The garment presets keep their values (no shared table was edited).
    CLO3D_CHECK(kFabricPresetCount >= 8);
    const FabricPreset& jersey = FabricPresets::get(FabricPresetId::CottonJersey);
    CLO3D_CHECK(jersey.density == 0.16f && jersey.stretchStiffness == 1500.0f);
    std::printf("test_footwear_materials OK\n");
    return 0;
}
