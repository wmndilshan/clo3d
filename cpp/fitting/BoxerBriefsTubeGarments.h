#pragma once
// SUPERSEDED (2026-11-11) straight leg-tube construction, kept as a comparison baseline only. Boxer briefs sized from SMPL body measurements on BoxerBriefsTubePatternGenerator: the briefs body (BriefsGarments: sizing,
// centre path, placement, elastic waistband) with a leg panel around each leg opening and a hem band.
// BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md.
//
// Leg panel sizing: the hem is level, `inseam` below the crotch point. At each position along the leg opening, the panel's
// depth is the opening's height above the hem (bind pose) x (1 + legLengthEase); the hem width is the leg girth at the hem
// x (1 + thighEase) + collision allowance.
// Placement: a leg-panel point lies between its opening point (BriefsGarments::Placement::legOpening) and the point on an
// ellipse around the thigh at hem height in the same direction from the thigh axis; the fitting-pose rotation follows.
//
// A simplified close-fit block from body measurements, not a graded or professionally validated pattern. Fabric: the
// estimated cotton-jersey preset, not a measured textile.
#include "BriefsGarments.h"
#include "../pattern/BoxerBriefsTubePatternGenerator.h"

namespace clo3d {

struct BoxerBriefsTubeStyle {
    BriefsStyle body = bodyDefaults();   // waist, hip, rise, gusset, waistband: the briefs block's settings
    float inseam = 0.13f;                // hem this far below the crotch point
    float thighEase = 0.06f;             // hem girth over the leg girth at the hem (wearing ease, positive: see the briefs)
    float legLengthEase = 0.03f;         // leg panel depth over the vertical drop (the thigh surface is not vertical)
    float hemBandHeight = 0.02f;
    float taperPower = 1.0f;             // BoxerBriefsTubeBlock::taperPower
    static BriefsStyle bodyDefaults() { BriefsStyle s = BriefsStyle::briefs(); s.name = "Boxer briefs"; return s; }
    static BoxerBriefsTubeStyle boxerBriefs() { return BoxerBriefsTubeStyle{}; }
};

class BoxerBriefsTubeGarments {
public:
    static BoxerBriefsTubeBlock block(const BodyLandmarks& L, const BoxerBriefsTubeStyle& st, float spacing = 0.025f) {
        BoxerBriefsTubeBlock bb;
        bb.name = st.body.name;
        bb.body = BriefsGarments::block(L, st.body, spacing);
        bb.hemBandHeight = st.hemBandHeight;
        bb.taperPower = st.taperPower;
        const BriefsGarments::Placement pl = BriefsGarments::placement(L, st.body, bb.body);
        const float yHem = L.crotchY - st.inseam, top = pl.loopLength();
        constexpr int n = 32;
        for (int k = 0; k <= n; ++k) {
            const Vec3 p = pl.legOpening(1.0f, top * static_cast<float>(k) / n, 0.0f);
            bb.legDepth.push_back(std::max(0.03f, (p.y - yHem) * (1.0f + st.legLengthEase)));
        }
        // Both ends are the side seam's lower corner (front and back panel): equal depth, so the leg's side edges match.
        const float ends = 0.5f * (bb.legDepth.front() + bb.legDepth.back());
        bb.legDepth.front() = bb.legDepth.back() = ends;
        const float allowance = 2.0f * 3.14159265f * st.body.collisionOffset;
        bb.hemWidth = L.leftLeg.girthAt(yHem) * (1.0f + st.thighEase) + allowance;
        return bb;
    }

    static AvatarGarment build(const BodyLandmarks& L, const BoxerBriefsTubeStyle& st, float spacing = 0.025f) {
        AvatarGarment g;
        const BoxerBriefsTubeBlock bb = block(L, st, spacing);
        const BriefsBlock& b = bb.body;
        g.pattern = BoxerBriefsTubePatternGenerator::generate(bb);
        const BriefsGarments::Placement pl = BriefsGarments::placement(L, st.body, b);
        const auto toFitPose = pl.toFitPose;
        const auto frontPlace = pl.front, backPlace = pl.back, gussetPlace = pl.gusset;
        const float crotchY = L.crotchY, clr = st.body.clearance;

        PanelArrangement front, back, gus, band, legL, legR, hemL, hemR;
        front.mapping = [=](const Vec2& q) { return toFitPose(frontPlace(q)); };
        back.mapping = [=](const Vec2& q) { return toFitPose(backPlace(q)); };
        gus.mapping = [=](const Vec2& q) { return toFitPose(gussetPlace(q)); };
        front.outwardHint = back.outwardHint = gus.outwardHint = band.outwardHint = pl.trunkOutward;
        {
            const float x1 = b.waistEdgeLength(true), wf0 = b.sideWidth(true, 0.0f), wb0 = b.sideWidth(false, 0.0f);
            band.mapping = [=](const Vec2& q) {
                if (q.x <= x1) return toFitPose(frontPlace(Vec2(wf0 - q.x, q.y)));
                return toFitPose(backPlace(Vec2(wb0 - (q.x - x1), q.y)));
            };
        }
        // Leg panels. Pattern point q -> top position x and fraction v of the way down (v > 1: below the hem, for the band).
        {
            const GirthProfile& G = L.leftLeg;
            const float top = bb.topLength(), c = 0.5f * top, r = bb.hemWidth / std::max(top, 1e-6f);
            const float yHem = crotchY - st.inseam;
            const float yy = std::clamp(yHem, G.bottomY(), G.topY);
            const float cx = G.sample(G.cx, yy), cz = G.sample(G.cz, yy);
            const float hx = G.sample(G.halfX, yy) + clr, hz = G.sample(G.halfZ, yy) + clr;
            const float R = bb.hemWidth / (2.0f * 3.14159265f);
            const float rx = std::max(hx, std::min(R, 2.0f * R - hz)), rz = std::max(hz, 2.0f * R - rx);   // as TrouserGarments
            const auto opening = pl.legOpening;
            const auto toFitPoseLeg = pl.toFitPoseLeg;
            const BoxerBriefsTubeBlock blk = bb;
            auto legMap = [=](float side) {
                return [=](const Vec2& q) {
                    // Invert q = (c + (x - c) (1 - (1 - r) taper(v)), -v depth(x)) for x and v (fixed point; taper is constant in x).
                    float x = q.x, v = 0.0f;
                    for (int it = 0; it < 8; ++it) {
                        v = -q.y / std::max(blk.depthAt(std::clamp(x, 0.0f, top)), 1e-3f);
                        const float sv = v <= 1.0f ? blk.taper(v) : 1.0f + (v - 1.0f) * (blk.taperPower > 1.0f ? 0.0f : 1.0f);
                        x = c + (q.x - c) / std::max(1e-3f, 1.0f - (1.0f - r) * sv);
                    }
                    x = std::clamp(x, 0.0f, top);
                    const Vec3 t = opening(side, x, 0.0f);
                    const float phi = std::atan2(t.z - cz, side * t.x - cx);   // direction from the thigh axis (left-leg frame)
                    const Vec3 h(side * (cx + rx * std::cos(phi)), yHem, cz + rz * std::sin(phi));
                    // The leg turns with its thigh: from the opening's own weight at the top to fully at the hem.
                    return toFitPoseLeg(t * (1.0f - v) + h * v, side, std::clamp(v, 0.0f, 1.0f));
                };
            };
            legL.mapping = legMap(1.0f);
            legR.mapping = legMap(-1.0f);
            // Hem band: along the hem (as resampled: arc fraction), extending below it in the leg panel's pattern plane.
            const std::vector<Vec2> hem = BoxerBriefsTubePatternGenerator::hemPoints(bb);
            const float bandLen = BriefsPatternGenerator::resampledLength(hem, b.meshSpacing), bandH = bb.hemBandHeight;
            auto hemAt = [hem](float t) {
                const float total = BriefsPatternGenerator::polylineLength(hem);
                float target = std::clamp(t, 0.0f, 1.0f) * total, acc = 0.0f;
                for (size_t i = 1; i < hem.size(); ++i) {
                    const float l = glm::length(hem[i] - hem[i - 1]);
                    if (acc + l >= target || i + 1 == hem.size()) return hem[i - 1] + (hem[i] - hem[i - 1]) * std::clamp((target - acc) / std::max(l, 1e-9f), 0.0f, 1.0f);
                    acc += l;
                }
                return hem.back();
            };
            const auto mapL = legL.mapping, mapR = legR.mapping;
            hemL.mapping = [=](const Vec2& q) { const Vec2 p = hemAt(q.x / bandLen); return mapL(Vec2(p.x, p.y - (bandH - q.y))); };
            hemR.mapping = [=](const Vec2& q) { const Vec2 p = hemAt(q.x / bandLen); return mapR(Vec2(p.x, p.y - (bandH - q.y))); };
            legL.outwardHint = legR.outwardHint = hemL.outwardHint = hemR.outwardHint = pl.legOutward;
        }
        // Panel order matches BoxerBriefsTubePatternGenerator::generate.
        g.sewn = SewnGarmentBuilder::build(g.pattern, {front, back, gus, band, legL, legR, hemL, hemR}, spacing);
        // Under the crotch the setup march goes down (as the briefs and trousers).
        for (size_t i = 0; i < g.sewn.placedMesh.vertices.size() && i < g.sewn.placedMesh.normals.size(); ++i) {
            const Vec3& p = g.sewn.placedMesh.vertices[i];
            if (std::abs(p.x) < 0.03f && p.y < crotchY + 0.005f) g.sewn.placedMesh.normals[i] = Vec3(0.0f, -1.0f, 0.0f);
        }
        addDetails(g);
        FabricPresets::apply(FabricPresets::get(st.body.fabric), g.sim);
        g.sim.postCollisionSeamPasses = 1;
        g.sim.bodyFrictionSubstepReference = false;   // not evaluated
        g.fit.bandEdges = {"Waistband Top"};
        g.fit.bindBandAtStart = st.body.bindBandAtStart;
        g.fit.bandMaxOffset = st.body.bandOnBody ? g.sim.thickness : 0.03f;
        g.fitPoseClip = MotionController::kTrouserFitClip;
        return g;
    }

    static AvatarGarment boxerBriefs(const BodyLandmarks& L, float spacing = 0.025f) { return build(L, BoxerBriefsTubeStyle::boxerBriefs(), spacing); }

    // Render-only details: seam lines, waistband casing rows, a twin-needle row on each hem band. Not simulated.
    static void addDetails(AvatarGarment& g) {
        GarmentDetails& D = g.details;
        const SewnGarment& s = g.sewn;
        D.addSeamLines(s, g.pattern);
        auto all = [](size_t) { return true; };
        for (const char* e : {"Waistband Top", "Band Front", "Band Back"}) D.addEdgeOffset(s, e, 0.005f, all, 0.004f);
        for (const char* e : {"Hem Band Left Top", "Hem Band Right Top"}) D.addEdgeOffset(s, e, 0.005f, all, 0.004f);
    }
};

} // namespace clo3d
