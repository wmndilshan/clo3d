// Accessory persistence: round trip of every kind, defaults for missing fields, per-item rejection of malformed data, version refusal,
// and embedding in a legacy outfit file without disturbing its other keys.
#include "accessories/AccessorySerializer.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <filesystem>

using namespace clo3d;
using nlohmann::json;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // Round trip with non-default values in every kind.
    std::vector<AccessoryDefinition> items;
    {
        auto s = AccessoryDefinition::make(AccessoryKind::Spectacles);
        s.spectacles.lensWidth = 0.052f; s.spectacles.lensShape = 4.0f; s.spectacles.lenses = false; s.placement.offset = Vec3(0.0f, 0.002f, 0.001f);
        s.primary.overrideColor = true; s.primary.color = Vec3(0.6f, 0.1f, 0.1f);
        items.push_back(s);
        auto w = AccessoryDefinition::make(AccessoryKind::Wristwatch, AccessorySide::Right);
        w.watch.caseShape = WatchCaseShape::Square; w.watch.caseDiameter = 0.034f; w.secondary.material = AccessoryMaterialId::Rubber;
        items.push_back(w);
        auto r = AccessoryDefinition::make(AccessoryKind::Ring, AccessorySide::Right);
        r.ring.style = RingStyle::Signet; r.ring.sizeOverride = 0.066f;
        items.push_back(r);
        auto n = AccessoryDefinition::make(AccessoryKind::Necklace);
        n.necklace.style = NecklaceStyle::Beaded; n.necklace.length = 0.56f; n.necklace.linkPitch = 0.008f; n.necklace.wireRadius = 0.0015f; n.necklace.pendant = false;
        items.push_back(n);
        auto c = AccessoryDefinition::make(AccessoryKind::Cap);
        c.cap.brimLength = 0.065f; c.visible = false;
        items.push_back(c);
    }
    for (const AccessoryDefinition& d : items) CLO3D_CHECK(d.validate().empty());
    const json j = AccessorySerializer::toJson(items);
    const AccessoryLoadResult back = AccessorySerializer::fromJson(json::parse(j.dump()));
    CLO3D_CHECK(back.ok && back.warnings.empty() && back.items.size() == items.size());
    for (size_t i = 0; i < items.size(); ++i) {
        const AccessoryDefinition& a = items[i];
        const AccessoryDefinition& b = back.items[i];
        CLO3D_CHECK(a.kind == b.kind && a.side == b.side && a.visible == b.visible && a.name == b.name && a.placement == b.placement);
        CLO3D_CHECK(a.primary == b.primary && a.secondary == b.secondary && a.tertiary == b.tertiary);
        CLO3D_CHECK(a.spectacles == b.spectacles && a.watch == b.watch && a.ring == b.ring && a.necklace == b.necklace && a.cap == b.cap);
    }
    std::printf("round trip: %zu items OK\n", items.size());

    // Missing fields keep product defaults.
    {
        const json minimal = {{"format", "clo3d.accessories"}, {"version", 1}, {"items", json::array({{{"kind", "spectacles"}}})}};
        const AccessoryLoadResult r = AccessorySerializer::fromJson(minimal);
        CLO3D_CHECK(r.ok && r.items.size() == 1 && r.items[0] == AccessoryDefinition::make(AccessoryKind::Spectacles));
    }
    // Malformed items are skipped one by one; valid items still load.
    {
        json bad = j;
        bad["items"].push_back({{"kind", "tiara"}});                                              // unknown kind
        bad["items"].push_back({{"kind", "ring"}, {"params", {{"band_width", "wide"}}}});          // wrong type
        bad["items"].push_back({{"kind", "wristwatch"}, {"params", {{"case_diameter", 0.5}}}});    // out of range
        bad["items"].push_back({{"kind", "cap"}, {"placement", {{"offset", {1, 2}}}}});            // malformed vector
        bad["items"].push_back(42);                                                                // not an object
        const AccessoryLoadResult r = AccessorySerializer::fromJson(bad);
        for (const std::string& w : r.warnings) std::printf("  warning: %s\n", w.c_str());
        CLO3D_CHECK(r.ok && r.items.size() == items.size() && r.warnings.size() == 5);
    }
    // Whole-object refusals.
    {
        json newer = j; newer["version"] = 99;
        CLO3D_CHECK(!AccessorySerializer::fromJson(newer).ok);
        CLO3D_CHECK(!AccessorySerializer::fromJson(json::array()).ok);
        CLO3D_CHECK(!AccessorySerializer::fromJson({{"format", "clo3d.footwear"}, {"version", 1}}).ok);
    }
    // Embedding in a legacy (v1-style) saree outfit and a footwear-bearing outfit: other keys untouched; files without the key load empty.
    {
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / "clo3d_accessory_serialization_test";
        std::filesystem::create_directories(dir);
        const std::string outfit = (dir / "outfit.json").string();
        const json legacy = {{"format", "clo3d.saree_outfit"}, {"version", 1}, {"drape", "nivi"}, {"footwear", {{"format", "clo3d.footwear"}, {"version", 2}, {"kind", "sandal"}}}};
        { std::ofstream f(outfit); f << legacy.dump(2); }
        AccessoryLoadResult none = AccessorySerializer::loadFromOutfit(outfit);
        CLO3D_CHECK(none.ok && none.items.empty());
        std::string err;
        CLO3D_CHECK(AccessorySerializer::embedInOutfit(items, outfit, err));
        json reread;
        { std::ifstream f(outfit); reread = json::parse(f); }
        json withoutAcc = reread; withoutAcc.erase("accessories");
        CLO3D_CHECK(withoutAcc == legacy);                         // legacy keys byte-for-byte equal as JSON
        const AccessoryLoadResult r = AccessorySerializer::loadFromOutfit(outfit);
        CLO3D_CHECK(r.ok && r.items.size() == items.size());
        // A broken accessories object leaves the outfit file readable and reports an error only for the accessories.
        reread["accessories"] = "garbage";
        { std::ofstream f(outfit); f << reread.dump(2); }
        const AccessoryLoadResult broken = AccessorySerializer::loadFromOutfit(outfit);
        CLO3D_CHECK(!broken.ok && broken.items.empty());
        { std::ifstream f(outfit); const json still = json::parse(f); CLO3D_CHECK(still["drape"] == "nivi" && still["footwear"]["kind"] == "sandal"); }
        std::filesystem::remove_all(dir);
    }
    std::printf("test_accessory_serialization: PASS\n");
    return 0;
}
