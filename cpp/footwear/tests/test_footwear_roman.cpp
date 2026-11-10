// Roman and gladiator sandals through the production pipeline: strap paths, spacing, ring placement, clearance from the actual surface, attachment to the sole, ground
// contact, left and right, crossings, determinism. Motion is in test_footwear_motion.
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/FootwearContact.h"
#include "footwear/FootwearSerializer.h"
#include <cstdio>
#include <map>
#include <string>

using namespace clo3d;

namespace {
std::map<std::string, int> counts(const FootwearFootBuild& f) { std::map<std::string, int> c; for (const FootwearStrapRange& r : f.straps) c[r.name]++; return c; }
}

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    PoseEvaluation rest;
    evaluatePose(body.rig.restJoints, SkeletonPose{}, rest);
    using R = FootwearRegion;
    for (FootwearKind kind : {FootwearKind::RomanSandal, FootwearKind::GladiatorSandal, FootwearKind::RomanAnkleSandal, FootwearKind::GladiatorCalfSandal}) {
        const FootwearDefinition def = FootwearDefinition::make(kind);
        FootwearAssembly a = FootwearFactory::build(def, body.renderMesh, body.rig);
        CLO3D_CHECK(a.ok);
        a.pose(rest);
        for (FootSide s : kFootSides) {
            const FootwearFootBuild& f = a.foot(s);
            const FootMeasurements& m = f.measurements;
            const FootwearPart* strap = f.part(R::Strap);
            CLO3D_CHECK(strap && !f.straps.empty());
            const auto c = counts(f);
            const StrapDesign& d = def.straps;
            auto n = [&](const char* name) { const auto it = c.find(name); return it == c.end() ? 0 : it->second; };
            // Exactly the configured straps.
            CLO3D_CHECK(n("forefoot") == d.forefootStraps);
            if (n("cross_under") != d.crossPairs) std::printf("  built %d crossed pairs of %d\n", n("cross_under"), d.crossPairs), std::fflush(stdout);
            CLO3D_CHECK(n("cross_under") == d.crossPairs && n("cross_over") == d.crossPairs);
            CLO3D_CHECK(n("heel") == (d.heelStrap ? 1 : 0));
            CLO3D_CHECK(n("toe_loop") == (d.toeLoop ? 1 : 0));
            const int rings = n("ankle_ring") + n("calf_ring");
            CLO3D_CHECK(n("ankle_ring") == d.ankleWraps);
            CLO3D_CHECK(rings > 0 || d.ankleWraps + d.calfWraps == 0);
            if (rings > 0) CLO3D_CHECK(n("side_stay") == 2);
            if (d.backStay) CLO3D_CHECK(n("back_stay") == 1);
            // Per strap: finite, and clear of the leg surface in the bind pose.
            FootSurfaceQuery q;
            CLO3D_CHECK(q.build(body.renderMesh, body.rig, s));
            float minClear = 1e9f, maxGap = 0.0f;
            std::vector<float> ringHeights;
            float calfTop = -1e9f;
            for (const FootwearStrapRange& r : f.straps) {
                float ringY = 0.0f;
                Vec3 lo(1e9f), hi(-1e9f);
                for (uint32_t i = r.firstVertex; i < r.firstVertex + r.vertexCount; ++i) {
                    const Vec3& p = strap->bind.vertices[i];
                    CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
                    const BodyContact h = q.closest(p);
                    if (h.found) { minClear = std::min(minClear, h.signedDistance); maxGap = std::max(maxGap, h.signedDistance); }
                    const Vec3 l = m.frame.toLocal(p);
                    lo = glm::min(lo, l); hi = glm::max(hi, l);
                    ringY += l.y;
                }
                const std::string name = r.name;
                {
                    float own = 1e9f, gapOwn = -1e9f; Vec3 at(0.0f), farAt(0.0f);
                    for (uint32_t i = r.firstVertex; i < r.firstVertex + r.vertexCount; ++i) {
                        const BodyContact h = q.closest(strap->bind.vertices[i]);
                        if (h.found && h.signedDistance < own) { own = h.signedDistance; at = m.frame.toLocal(strap->bind.vertices[i]); }
                        if (h.found && h.signedDistance > gapOwn) { gapOwn = h.signedDistance; farAt = m.frame.toLocal(strap->bind.vertices[i]); }
                    }
                    std::printf("  strap_clearance %s %s %s min_mm=%.1f max_mm=%.1f at local %.1f %.1f %.1f\n", footwearKindKey(kind), footSideName(s), r.name, own * 1e3f, gapOwn * 1e3f, farAt.x * 1e3f, farAt.y * 1e3f, farAt.z * 1e3f); std::fflush(stdout);
                    if (own < -0.0005f) { std::printf("  strap %s %s %s embedded %.2f mm at local %.1f %.1f %.1f\n", footwearKindKey(kind), footSideName(s), r.name, own * 1e3f, at.x * 1e3f, at.y * 1e3f, at.z * 1e3f); std::fflush(stdout); }
                }
                if (name == "ankle_ring" || name == "calf_ring") {
                    ringHeights.push_back(ringY / static_cast<float>(r.vertexCount));
                    calfTop = std::max(calfTop, hi.y);
                    // A ring goes all the way around the leg: its plan extent covers the leg's section, and it is nearly level.
                    CLO3D_CHECK(hi.y - lo.y < 0.04f);
                    CLO3D_CHECK(hi.x - lo.x > 0.05f && hi.z - lo.z > 0.05f);
                }
                if (name == "forefoot" || name == "cross_under" || name == "cross_over") {
                    // Rim to rim: wide as the foot, and below the instep's height at its ends (attached to the sole).
                    if (!(lo.y < 0.005f)) std::printf("  strap %s floats: lowest %.1f mm above the foot's sole, plan x %.1f..%.1f z %.1f..%.1f\n", r.name, lo.y * 1e3f, lo.x * 1e3f, hi.x * 1e3f, lo.z * 1e3f, hi.z * 1e3f), std::fflush(stdout);
                    CLO3D_CHECK(hi.x - lo.x > 0.6f * m.ballWidth);
                    CLO3D_CHECK(lo.y < 0.005f);
                }
            }
            // Clear of the surface, close to it: not embedded, not floating.
            CLO3D_CHECK(minClear > -0.0005f);
            CLO3D_CHECK(maxGap < 0.03f);
            // Rings go up the leg in order with the configured spacing, and stop below the knee.
            for (size_t i = 1; i < ringHeights.size(); ++i) {
                const float gap = ringHeights[i] - ringHeights[i - 1];
                std::printf("  ring %s %s %zu y=%.1f gap=%.1f spacing=%.1f\n", footwearKindKey(kind), footSideName(s), i, ringHeights[i] * 1e3f, gap * 1e3f, d.wrapSpacing * 1e3f); std::fflush(stdout);
                CLO3D_CHECK(gap > 0.5f * d.wrapSpacing && gap < 1.5f * d.wrapSpacing);
            }
            if (!ringHeights.empty()) CLO3D_CHECK(ringHeights.front() > m.ankleHeight && calfTop < m.kneeLocal.y);
            // Straps are skin-carried per vertex, so they bend with the leg; the sole is not.
            bool varied = false;
            for (size_t i = 1; i < strap->skin.size(); ++i) if (strap->skin[i].joint != strap->skin[0].joint || strap->skin[i].weight != strap->skin[0].weight) varied = true;
            CLO3D_CHECK(varied);
            // Sole on the ground.
            const GarmentMesh sole = FootwearCollision::combined(f, footwearRegionIsSole, false);
            float minY = 1e9f;
            for (const Vec3& v : sole.vertices) { minY = std::min(minY, v.y); CLO3D_CHECK(s == FootSide::Left ? v.x > 0.0f : v.x < 0.0f); }
            CLO3D_CHECK(std::abs(minY - a.groundY) < 1e-4f);
            CLO3D_CHECK(FootwearCollision::boundaryEdges(sole) == 0);
            // Crossed straps lie on each other: exact crossings between different straps.
            size_t crossings = 0;
            for (size_t i = 0; i < f.straps.size(); ++i)
                for (size_t j = i + 1; j < f.straps.size(); ++j) {
                    const FootwearStrapRange& p = f.straps[i], &o = f.straps[j];
                    const std::vector<uint32_t> ia(strap->bind.indices.begin() + p.firstIndex, strap->bind.indices.begin() + p.firstIndex + p.indexCount);
                    const std::vector<uint32_t> ib(strap->bind.indices.begin() + o.firstIndex, strap->bind.indices.begin() + o.firstIndex + o.indexCount);
                    const size_t pairs = countIntersections(strap->bind.vertices, ia, strap->bind.vertices, ib).pairs;
                    crossings += pairs;
                    if (pairs > 0) std::printf("  crossing %s %s %s %zu - %s %zu: %zu pairs\n", footwearKindKey(kind), footSideName(s), p.name, i, o.name, j, pairs);
                }
            std::printf("METRIC roman kind=%s side=%s straps=%zu rings=%d strap_tris=%zu min_clearance_mm=%.2f max_gap_mm=%.1f crossing_pairs=%zu\n", footwearKindKey(kind), footSideName(s), f.straps.size(), rings, strap->bind.indices.size() / 3, minClear * 1e3f, maxGap * 1e3f, crossings);
            std::fflush(stdout);
            // Straps lie over each other: a crossing is a defect, not a design. (Known-intersection case: test_footwear_contact.)
            CLO3D_CHECK(crossings == 0);
        }
        // Left and right differ only by the measured asymmetry: same straps, mirrored.
        const FootwearFootBuild& L = a.foot(FootSide::Left), &Rt = a.foot(FootSide::Right);
        CLO3D_CHECK(L.straps.size() == Rt.straps.size());
        for (size_t i = 0; i < L.straps.size(); ++i) CLO3D_CHECK(std::string(L.straps[i].name) == Rt.straps[i].name);
        // Deterministic.
        FootwearAssembly b = FootwearFactory::build(def, body.renderMesh, body.rig);
        for (FootSide s : kFootSides) for (size_t p = 0; p < a.foot(s).parts.size(); ++p) CLO3D_CHECK(a.foot(s).parts[p].bind.vertices == b.foot(s).parts[p].bind.vertices);
    }
    // Parameters do what they say: more straps, wider straps, spacing, no buckle.
    {
        FootwearDefinition d = FootwearDefinition::make(FootwearKind::GladiatorSandal);
        const FootwearAssembly base = FootwearFactory::build(d, body.renderMesh, body.rig);
        const size_t baseStraps = base.foot(FootSide::Left).straps.size();
        d.straps.forefootStraps += 1; d.straps.crossPairs += 3;   // more crossed pairs than the instep holds: the count is a maximum, and they do not climb the leg
        const FootwearAssembly more = FootwearFactory::build(d, body.renderMesh, body.rig);
        CLO3D_CHECK(more.ok && more.foot(FootSide::Left).straps.size() >= baseStraps + 1);
        CLO3D_CHECK(more.foot(FootSide::Left).straps.size() < baseStraps + 1 + 2 * 3);
        d = FootwearDefinition::make(FootwearKind::GladiatorSandal);
        d.straps.buckle = false;
        CLO3D_CHECK(!FootwearFactory::build(d, body.renderMesh, body.rig).foot(FootSide::Left).part(R::Buckle));
        CLO3D_CHECK(base.foot(FootSide::Left).part(R::Buckle));
        d = FootwearDefinition::make(FootwearKind::GladiatorCalfSandal);
        const float spacing0 = d.straps.wrapSpacing;
        d.straps.wrapSpacing = spacing0 * 0.7f;
        CLO3D_CHECK(FootwearFactory::build(d, body.renderMesh, body.rig).ok);
        // Rings that would pass the knee are not built.
        d.straps.calfWraps = 12; d.straps.wrapSpacing = 0.07f;
        const FootwearAssembly tall = FootwearFactory::build(d, body.renderMesh, body.rig);
        CLO3D_CHECK(tall.ok);
        // Serialization keeps the strap system.
        FootwearDefinition e = FootwearDefinition::make(FootwearKind::GladiatorCalfSandal);
        e.straps.width = 0.017f; e.straps.calfWraps = 3;
        FootwearDefinition back;
        std::string err;
        CLO3D_CHECK(FootwearSerializer::fromJson(FootwearSerializer::toJson(e), back, err));
        CLO3D_CHECK(back.straps == e.straps);
    }
    std::printf("test_footwear_roman OK\n");
    return 0;
}
