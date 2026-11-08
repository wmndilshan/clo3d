// Footwear persistence: round trips for every product, independent right fit, tolerance of old and partial files, refusal of newer
// versions, embedding in an outfit file without disturbing the outfit format.
#include "core/TestCheck.h"
#include "fitting/SareeOutfit.h"
#include "footwear/FootwearSerializer.h"
#include <cstdio>
#include <fstream>

using namespace clo3d;

namespace {
bool same(const FootwearDefinition& a, const FootwearDefinition& b) {
    return a.name == b.name && a.kind == b.kind && a.sock == b.sock && a.showLeft == b.showLeft && a.showRight == b.showRight && a.fit == b.fit && a.rightFit == b.rightFit &&
           a.sockFit == b.sockFit && a.sockDesign == b.sockDesign && a.design == b.design && a.heel == b.heel && a.straps == b.straps && a.poseFoot == b.poseFoot && a.materials == b.materials;
}
}

int main() {
    std::string error;
    // Every product and sock style survives a round trip through text.
    for (int k = 0; k < kFootwearKindCount; ++k)
        for (int s = 0; s < kSockStyleCount; ++s) {
            FootwearDefinition d = FootwearDefinition::make(static_cast<FootwearKind>(k), static_cast<SockStyle>(s));
            const std::string text = FootwearSerializer::toJson(d).dump();
            FootwearDefinition back;
            CLO3D_CHECK(FootwearSerializer::fromJson(nlohmann::json::parse(text), back, error));
            CLO3D_CHECK(same(d, back));
        }
    // Every field that can be edited.
    FootwearDefinition d = FootwearDefinition::make(FootwearKind::Sandal, SockStyle::Crew);
    d.name = "Edited";
    d.showRight = false;
    d.fit.sizeDelta = 2; d.fit.lengthAdjust = 0.003f; d.fit.widthAdjust = -0.002f; d.fit.soleThickness = 0.031f; d.fit.positionOffset = Vec3(0.001f, 0.002f, -0.003f);
    FootwearFit right = d.fit;
    right.toeClearance = 0.021f;
    d.rightFit = right;
    d.sockFit.ease = -0.04f; d.sockFit.cuffHeightOffset = 0.012f;
    d.sockDesign.material = FootwearMaterialId::SportsSyntheticKnit; d.sockDesign.stripeCount = 3; d.sockDesign.stripeColor = Vec3(0.1f, 0.2f, 0.3f);
    d.design.laceRows = 3; d.design.buckle = false; d.design.strapWidth = 0.022f;
    d.slot(FootwearRegion::Strap).material = FootwearMaterialId::Canvas;
    d.slot(FootwearRegion::Strap).overrideColor = true;
    d.slot(FootwearRegion::Strap).color = Vec3(0.4f, 0.5f, 0.6f);
    d.slot(FootwearRegion::Outsole).roughnessOffset = 0.1f;
    d.slot(FootwearRegion::Outsole).textureScale = 2.0f;
    {
        FootwearDefinition back;
        CLO3D_CHECK(FootwearSerializer::fromJson(FootwearSerializer::toJson(d), back, error));
        CLO3D_CHECK(same(d, back));
        CLO3D_CHECK(back.rightFit.has_value() && back.fitFor(FootSide::Right).toeClearance == 0.021f && back.fitFor(FootSide::Left).toeClearance == d.fit.toeClearance);
    }
    // Version 2 fields: heel, straps, sole shape.
    {
        FootwearDefinition h = FootwearDefinition::make(FootwearKind::PlatformHeel);
        h.heel.heelHeight = 0.092f; h.heel.platformHeight = 0.031f; h.heel.boxiness = 0.6f; h.heel.vampFront = 0.61f; h.poseFoot = false;
        h.straps.calfWraps = 2; h.straps.frontLacing = true;
        h.design.heelBevelDeg = 7.0f; h.design.toeSpring = 0.004f;
        h.slot(FootwearRegion::Heel).material = FootwearMaterialId::BrushedMetal;
        h.slot(FootwearRegion::HeelTip).overrideColor = true; h.slot(FootwearRegion::HeelTip).color = Vec3(0.3f, 0.1f, 0.2f);
        FootwearDefinition back;
        CLO3D_CHECK(FootwearSerializer::fromJson(FootwearSerializer::toJson(h), back, error));
        CLO3D_CHECK(same(h, back));
        // Deterministic: saving what was loaded writes the same text.
        CLO3D_CHECK(FootwearSerializer::toJson(back).dump() == FootwearSerializer::toJson(h).dump());
        // A version 1 file (no heel, no straps) loads with the product's defaults.
        nlohmann::json v1 = FootwearSerializer::toJson(FootwearDefinition::make(FootwearKind::SchoolShoe, SockStyle::Crew));
        v1["version"] = 1;
        v1.erase("heel"); v1.erase("straps"); v1.erase("pose_foot");
        v1["design"].erase("heel_bevel_deg"); v1["design"].erase("toe_spring");
        v1["fit"].erase("footbed_window");
        CLO3D_CHECK(FootwearSerializer::fromJson(v1, back, error));
        CLO3D_CHECK(same(back, FootwearDefinition::make(FootwearKind::SchoolShoe, SockStyle::Crew)));
        // Invalid values are refused and leave the output alone.
        for (auto corrupt : {+[](nlohmann::json& j) { j["heel"]["heel_height"] = -1.0; }, +[](nlohmann::json& j) { j["heel"]["platform_height"] = 0.5; }, +[](nlohmann::json& j) { j["straps"]["cross_pairs"] = 99; },
                             +[](nlohmann::json& j) { j["straps"]["width"] = 0.0; }, +[](nlohmann::json& j) { j["fit"]["sole_thickness"] = 5.0; }, +[](nlohmann::json& j) { j["heel"] = "garbage"; }}) {
            nlohmann::json bad = FootwearSerializer::toJson(h);
            corrupt(bad);
            FootwearDefinition untouched = FootwearDefinition::make(FootwearKind::Sandal);
            CLO3D_CHECK(!FootwearSerializer::fromJson(bad, untouched, error));
            CLO3D_CHECK(same(untouched, FootwearDefinition::make(FootwearKind::Sandal)));
        }
    }
    // Files.
    const std::string path = "test_footwear_roundtrip.json";
    CLO3D_CHECK(FootwearSerializer::save(d, path, error));
    {
        FootwearDefinition back;
        CLO3D_CHECK(FootwearSerializer::load(path, back, error));
        CLO3D_CHECK(same(d, back));
    }
    // A partial file: missing fields keep the product defaults.
    {
        const nlohmann::json j = {{"format", "clo3d.footwear"}, {"version", 1}, {"kind", "sneaker"}};
        FootwearDefinition back;
        CLO3D_CHECK(FootwearSerializer::fromJson(j, back, error));
        CLO3D_CHECK(same(back, FootwearDefinition::make(FootwearKind::Sneaker)));
    }
    // Unknown keys fall back rather than fail; a future version and a wrong format are refused.
    {
        nlohmann::json j = FootwearSerializer::toJson(d);
        j["materials"]["strap"]["material"] = "unobtainium";
        j["unknown_future_field"] = 3;
        FootwearDefinition back;
        CLO3D_CHECK(FootwearSerializer::fromJson(j, back, error));
        j = FootwearSerializer::toJson(d);
        j["version"] = 99;
        CLO3D_CHECK(!FootwearSerializer::fromJson(j, back, error));
        CLO3D_CHECK(error.find("newer") != std::string::npos);
        j = FootwearSerializer::toJson(d);
        j["format"] = "something else";
        CLO3D_CHECK(!FootwearSerializer::fromJson(j, back, error));
    }
    CLO3D_CHECK(!FootwearSerializer::load("no_such_footwear_file.json", d, error));

    // In an outfit file: the outfit loader is untouched, an outfit without footwear stays valid, and an outfit with footwear loads
    // both ways.
    OutfitDefinition outfit;
    const std::string outfitPath = "test_footwear_outfit.json";
    CLO3D_CHECK(SareeOutfit::save(outfit, outfitPath, error));
    bool has = true;
    FootwearDefinition fromOutfit;
    CLO3D_CHECK(FootwearSerializer::loadFromOutfit(outfitPath, fromOutfit, has, error));
    CLO3D_CHECK(!has);
    std::string before;
    { std::ifstream f(outfitPath); before.assign(std::istreambuf_iterator<char>(f), {}); }
    CLO3D_CHECK(FootwearSerializer::embedInOutfit(d, outfitPath, error));
    CLO3D_CHECK(FootwearSerializer::loadFromOutfit(outfitPath, fromOutfit, has, error));
    CLO3D_CHECK(has && same(fromOutfit, d));
    OutfitDefinition reloaded;
    CLO3D_CHECK(SareeOutfit::load(outfitPath, reloaded, error));
    CLO3D_CHECK(reloaded.name == outfit.name && reloaded.includeSaree == outfit.includeSaree);
    // Every key of the outfit is preserved as it was.
    {
        std::ifstream a(outfitPath);
        const nlohmann::json withFootwear = nlohmann::json::parse(a);
        const nlohmann::json original = nlohmann::json::parse(before);
        nlohmann::json stripped = withFootwear;
        stripped.erase("footwear");
        CLO3D_CHECK(stripped == original);
    }
    std::printf("test_footwear_serialization OK\n");
    return 0;
}
