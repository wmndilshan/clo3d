// Saree outfit construction: continuous fabric topology and UVs, Nivi and Kandyan-inspired drape initialisation
// (pleats in the cloth geometry, tuck, pallu folds and pin), the decorative pattern layout (regions, determinism,
// seed, repeat continuity, tucked edge), settling of the complete outfit (blouse + saree), and save / reload.
#include "SareeMotionHarness.h"
#include <cstdio>
#include <cstring>
#include <numeric>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

static size_t components(size_t n, const std::vector<uint32_t>& tri) {
    std::vector<uint32_t> parent(n);
    std::iota(parent.begin(), parent.end(), 0u);
    std::function<uint32_t(uint32_t)> find = [&](uint32_t x) { return parent[x] == x ? x : parent[x] = find(parent[x]); };
    for (size_t t = 0; t + 2 < tri.size(); t += 3) { parent[find(tri[t])] = find(tri[t + 1]); parent[find(tri[t + 1])] = find(tri[t + 2]); }
    size_t c = 0;
    for (uint32_t i = 0; i < n; ++i) if (find(i) == i) ++c;
    return c;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const BodyLandmarks& L = body.landmarks;
    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const auto& joints = aPose.evaluation().jointPositions;
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, MotionController::kAPoseClip);

    // ---- continuous fabric panel ----
    {
        SareeDefinition d;
        const SareeFabricPanel p = SareeFabricPanel::build(d, {1.0f, 1.11f}, {0.4f});
        CLO3D_CHECK(p.flat.vertices.size() == p.columns() * p.rows());
        CLO3D_CHECK(p.flat.indices.size() == 6 * (p.columns() - 1) * (p.rows() - 1));
        CLO3D_CHECK(components(p.flat.vertices.size(), p.flat.indices) == 1);   // one continuous textile
        CLO3D_CHECK(p.us.front() == 0.0f && p.us.back() == d.length && p.vs.front() == 0.0f && p.vs.back() == d.width);
        for (size_t i = 1; i < p.us.size(); ++i) CLO3D_CHECK(p.us[i] > p.us[i - 1]);
        for (size_t i = 0; i < p.flat.vertices.size(); ++i)   // UV = (u, v) metres: warp along u, weft along v
            CLO3D_CHECK(p.flat.uvs[i].x == p.flat.vertices[i].x && p.flat.uvs[i].y == p.flat.vertices[i].y);
        for (float f : {1.0f, 1.11f}) CLO3D_CHECK(std::find(p.us.begin(), p.us.end(), f) != p.us.end());   // fold lines resolved
        std::printf("fabric: %zu columns x %zu rows, %zu triangles, 1 component\n", p.columns(), p.rows(), p.flat.indices.size() / 3);
    }

    // ---- pattern layout (CPU reference of the shader) ----
    {
        SareeDesign d = SareeDesign::preset(SareePatternFamily::ZariBorder);
        d.length = 5.0f; d.width = 0.95f; d.palluStart = 4.1f; d.tuckedTopUntil = 3.0f;
        using P = SareePatternLayout;
        CLO3D_CHECK(P::region(d, 1.0f, 0.5f * d.borderWidth) == SareeRegionMask::Border);              // lower border
        CLO3D_CHECK(P::region(d, 1.0f, d.width - 0.5f * d.borderWidth) == SareeRegionMask::Body);      // tucked: hidden
        CLO3D_CHECK(P::region(d, 3.5f, d.width - 0.5f * d.borderWidth) == SareeRegionMask::Border);    // visible upper edge
        CLO3D_CHECK(P::region(d, 1.0f, d.borderWidth + d.innerBorderGap + 0.5f * d.innerBorderWidth) == SareeRegionMask::InnerBorder);
        CLO3D_CHECK(P::region(d, 4.3f, 0.5f) == SareeRegionMask::Pallu);
        CLO3D_CHECK(P::region(d, d.length - 0.5f * d.palluEndBorder, 0.5f) == SareeRegionMask::PalluEndBorder);
        SareeDesign nb = d; nb.showBorders = false;
        CLO3D_CHECK(P::region(nb, 1.0f, 0.01f) == SareeRegionMask::Body);
        // Deterministic motif grid, repeat continuity, seed dependence.
        int cx, cy, cx2, cy2; float h, h2;
        P::motifCell(d, 1.234f, 0.456f, d.motifSpacing, cx, cy, h);
        P::motifCell(d, 1.234f, 0.456f, d.motifSpacing, cx2, cy2, h2);
        CLO3D_CHECK(cx == cx2 && cy == cy2 && h == h2);
        P::motifCell(d, 1.234f + d.motifSpacing, 0.456f, d.motifSpacing, cx2, cy2, h2);
        CLO3D_CHECK(cx2 == cx + 1);                                                                     // one pitch = one cell
        int differ = 0;
        SareeDesign d2 = d; d2.seed = 7;
        for (int i = 0; i < 100; ++i) {
            const float u = 0.05f + 0.031f * i, v = 0.3f + 0.003f * i;
            P::motifCell(d, u, v, d.motifSpacing, cx, cy, h);
            P::motifCell(d2, u, v, d.motifSpacing, cx2, cy2, h2);
            if (h != h2) ++differ;
        }
        std::printf("pattern: seed 1 vs 7 change %d / 100 motif-cell hashes\n", differ);
        CLO3D_CHECK(differ > 80);
    }

    // ---- drape initialisation ----
    for (const char* style : {"nivi", "kandyan"}) {
        const bool kandyan = std::strcmp(style, "kandyan") == 0;
        SareeDrapeConfiguration cfg = kandyan ? SareeDrapeConfiguration::kandyan() : SareeDrapeConfiguration::nivi();
        const SareeDrapeResult r = SareeDrapeInitializer::initialize(cfg, L, collider);
        CLO3D_CHECK(r.ok());
        const SareeFabricPanel& p = r.panel;
        const size_t n = p.flat.vertices.size();
        std::array<size_t, 6> regions{};
        for (uint8_t g : r.region) ++regions[g];
        std::printf("drape %s: %zu particles; inner %zu pleats %zu outer %zu rise %zu hang %zu frill %zu; tuck %zu pin %zu; phases",
                    style, n, regions[0], regions[1], regions[2], regions[3], regions[4], regions[5], r.tuck.size(), r.pin.size());
        for (float u : r.phaseStartU) std::printf(" %.2f", u);
        std::printf("\n");
        // Not pinned: the tuck and pin hold a small fraction of the fabric.
        CLO3D_CHECK(r.tuck.size() + r.pin.size() < n / 8);
        for (uint32_t t : r.tuck) CLO3D_CHECK(std::abs(r.placed[t].y - r.tuckY) < 0.25f);
        // Pallu: pinned at the chosen shoulder, folded into a band narrower than the fabric width there.
        Vec3 pinC(0.0f);
        for (uint32_t i : r.pin) pinC += r.placed[i];
        pinC /= static_cast<float>(std::max<size_t>(1, r.pin.size()));
        std::printf("   pin centroid (%.3f %.3f %.3f), shoulder joint (%.3f %.3f)\n", pinC.x, pinC.y, pinC.z, L.leftShoulder.x, L.leftShoulder.y);
        CLO3D_CHECK(pinC.x > 0.0f && pinC.y > L.leftShoulder.y - 0.05f);
        float lo = 1e9f, hi = -1e9f;
        for (uint32_t i : r.pin) { lo = std::min(lo, r.placed[i].z); hi = std::max(hi, r.placed[i].z); }
        CLO3D_CHECK(hi - lo < 0.6f * cfg.fabric.width);
        // Decorative pallu lies on the pallu part of the drape.
        CLO3D_CHECK(r.palluStartU > r.phaseStartU[3]);
        if (!kandyan) {
            // Pleats are in the cloth: along a mid-height row of the pleat region, x reverses direction at every fold.
            const size_t row = p.rows() / 2;
            int reversals = 0; float prev = 0.0f;
            for (size_t c = 1; c < p.columns(); ++c) {
                const uint32_t a = p.index(c - 1, row), b = p.index(c, row);
                if (r.region[a] != static_cast<uint8_t>(SareeRegion::Pleats) || r.region[b] != static_cast<uint8_t>(SareeRegion::Pleats)) continue;
                const float dx = r.placed[b].x - r.placed[a].x;
                if (std::abs(dx) < 1e-4f) continue;
                if (prev != 0.0f && (dx > 0.0f) != (prev > 0.0f)) ++reversals;
                prev = dx;
            }
            std::printf("   pleat folds in the placed cloth: %d direction reversals (pleats %d)\n", reversals, cfg.pleats.count);
            CLO3D_CHECK(reversals >= 2 * cfg.pleats.count - 1);
            CLO3D_CHECK(regions[1] > 0 && regions[5] == 0);
        } else {
            CLO3D_CHECK(regions[1] == 0 && regions[5] > 0);   // own construction: no front pleat stack, waist frill
            CLO3D_CHECK(cfg.pallu.hangFront);
        }
    }

    // ---- complete outfit: build, settle, attachments, collision ----
    // Layered engine (default, format v2) for both drapes, and the legacy engine (format v1) for regression coverage.
    for (const char* style : {"nivi", "kandyan", "nivi_legacy"}) {
        OutfitDefinition def;
        if (std::strcmp(style, "kandyan") == 0) def.drape = SareeDrapeConfiguration::kandyan();
        const bool legacy = std::strcmp(style, "nivi_legacy") == 0;
        if (legacy) { def.engine = OutfitEngine::Legacy; def.drape.tuck.holdFoldRows = false; def.drape.palluOverWrap = 0.0f; }
        SareeOutfit::syncDesign(def);
        const OutfitBuild ob = SareeOutfit::build(L, joints, collider, def);
        CLO3D_CHECK(ob.ok());
        CLO3D_CHECK(ob.blouseFit.finite && ob.blouseFit.maxSeamGap < 0.004f && ob.blouseFit.penetration.penetrating == 0);
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(ob.garment.sewn, collider, ob.garment.sim));
        const std::vector<Vec2> uv0 = sim.renderMesh().uvs;
        const FitReport fr = sim.fit(ob.garment.fit);
        SareeMotionResult m;
        SareeMetrics metrics(ob, sim.solver());
        metrics.measure(sim, collider, joints, def.drape.pallu.shoulder, 0.0f, m);
        std::printf("METRIC outfit_settle style=%s particles=%zu steps=%d finite=%d attachments=%zu (tuck %zu + pin %zu) blouse_gap_mm=%.3f "
                    "saree_p95=%.3f penetrating=%zu under_blouse=%zu pallu_to_shoulder_m=%.3f\n", style, sim.solver().positions.size(), fr.steps, fr.finite,
                    fr.attachments, ob.drape.tuck.size(), ob.drape.pin.size(), fr.maxSeamGap * 1000.0f, m.sareeP95, m.penetrating, m.underBlouse, m.palluDistance);
        CLO3D_CHECK(fr.finite && m.nonFinite == 0);
        // Only the tuck, the pallu pin and (layered) the petticoat waistband top are attached: body attachments plus
        // kinematic cloth attachments (tuck on the petticoat).
        const size_t band = ob.garment.sewn.verticesOfEdgeNamed("Waistband Top").size();
        CLO3D_CHECK(fr.attachments + ob.clothAttachments == ob.drape.tuck.size() + ob.drape.pin.size() + band);
        CLO3D_CHECK(legacy ? ob.petticoatVertices == 0 : ob.petticoatVertices > 0 && band > 20);
        CLO3D_CHECK(fr.maxSeamGap < 0.004f && fr.penetration.penetrating == 0);
        CLO3D_CHECK(m.sareeP95 < 0.20f);
        CLO3D_CHECK(m.underBlouse <= ob.sareeVertices / 50);
        CLO3D_CHECK(m.palluDistance < 0.15f);
        CLO3D_CHECK(sim.renderMesh().uvs == uv0);   // UVs never change: decoration is attached to the cloth (no swimming)
    }

    // ---- save / reload ----
    {
        OutfitDefinition d;
        d.blouse.style = SareeBlouseStyle::PrincessSeam;
        d.drape.pleats.count = 6;
        d.drape.pallu.shoulder = -1;
        d.design = SareeDesign::preset(SareePatternFamily::Floral);
        d.design.seed = 42;
        d.fabric = FabricPresetId::CottonSaree;
        SareeOutfit::syncDesign(d);
        const std::string path = "test_saree_outfit_roundtrip.json";
        std::string err;
        CLO3D_CHECK(SareeOutfit::save(d, path, err));
        OutfitDefinition back;
        CLO3D_CHECK(SareeOutfit::load(path, back, err));
        CLO3D_CHECK(SareeOutfit::toJson(back).dump() == SareeOutfit::toJson(d).dump());
        std::remove(path.c_str());
        // Reproducible from the design configuration: the same drape bitwise.
        const SareeDrapeResult a = SareeDrapeInitializer::initialize(d.drape, L, collider);
        const SareeDrapeResult b = SareeDrapeInitializer::initialize(back.drape, L, collider);
        CLO3D_CHECK(a.ok() && a.placed.size() == b.placed.size());
        CLO3D_CHECK(std::memcmp(a.placed.data(), b.placed.data(), a.placed.size() * sizeof(Vec3)) == 0);
        for (const Vec3& x : a.placed) CLO3D_CHECK(std::isfinite(x.x));
        // Right-shoulder pallu: the pin is on the right.
        Vec3 c(0.0f);
        for (uint32_t i : a.pin) c += a.placed[i];
        CLO3D_CHECK(c.x < 0.0f);
        std::string bad;
        OutfitDefinition x;
        CLO3D_CHECK(!SareeOutfit::fromJson(nlohmann::json{{"format", "other"}}, x, bad) && !bad.empty());
        std::printf("save/load: round trip identical, rebuild bitwise identical, invalid file rejected (%s)\n", bad.c_str());
    }
    std::puts("PASS: saree outfit construction");
    return 0;
}
