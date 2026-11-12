#pragma once
// SUPERSEDED (2026-11-11) straight leg-tube boxer briefs construction, kept as a comparison baseline only (diagnostic_boxer_briefs_tube; its fit fails, BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md). Boxer briefs block: the briefs body (front, back, crotch gusset,
// waistband; BriefsPatternGenerator) with a leg panel sewn around each leg opening and a hem band on each leg: eight panels,
// 19 seams.
//
//   0 Front, 1 Back, 2 Gusset, 3 Waistband   the briefs panels, unchanged (BriefsPatternGenerator).
//   4, 5 Leg (left, right)  top edge = the leg opening, split into the front leg curve, the gusset side and the back leg
//                           curve (the lengths the builder sews them at, as for the briefs bindings); it tapers to the hem
//                           width; the hem is lower at the side than at the crotch (the opening runs diagonally from the hip
//                           to the crotch, the hem is level); the two short edges are sewn together at the side seam.
//   6, 7 Hem band (left, right)  a rectangle sewn to the leg hem (length: the hem as resampled), closed at the side seam.
//
// Leg panel, pattern frame: x along the top edge from the side seam (0) through front, gusset and back to the side seam
// (top length), y = 0 on the top edge, downward negative. The point a fraction v down the column below top position x is
// (c + (x - c) (1 - (1 - w / top) taper(v)), -v depth(x)), c = top / 2, w = hem width: a symmetric taper, so the two side
// edges are mirror images and equal in length. depth(x) comes from the body (BoxerBriefsGarments).
//
// A simplified close-fit block from body measurements: no fly, no separate pouch or front panel seams, no grading.
#include "BriefsPatternGenerator.h"

namespace clo3d {

struct BoxerBriefsTubeBlock {
    std::string name = "Boxer briefs";
    BriefsBlock body;                 // front, back, gusset, waistband (its bindingHeight is unused)
    std::vector<float> legDepth;      // leg panel depth at top positions 0, top / n, ..., top (n + 1 samples)
    float hemWidth = 0.55f;           // hem edge length (the leg girth at the hem plus ease and allowance)
    float hemBandHeight = 0.02f;
    // Taper from the opening to the hem width: lateral scale 1 - (1 - r) s(v), s(v) = 1 - (1 - v)^taperPower at fraction v of
    // the way down (1: linear). Above 1 the panel narrows near the top, where the diagonal opening is longer than the thigh's
    // horizontal girth.
    float taperPower = 1.0f;
    float taper(float v) const { return 1.0f - std::pow(std::max(0.0f, 1.0f - std::clamp(v, 0.0f, 1.0f)), taperPower); }
    float topLength() const { const auto s = BriefsPatternGenerator::bindingSegments(body); return s[0] + s[1] + s[2]; }
    float depthAt(float x) const {
        if (legDepth.empty()) return 0.0f;
        const float top = topLength();
        const float f = std::clamp(x / std::max(top, 1e-6f), 0.0f, 1.0f) * static_cast<float>(legDepth.size() - 1);
        const size_t i = std::min(static_cast<size_t>(f), legDepth.size() - 1), j = std::min(i + 1, legDepth.size() - 1);
        return legDepth[i] + (legDepth[j] - legDepth[i]) * (f - static_cast<float>(i));
    }
};

class BoxerBriefsTubePatternGenerator {
public:
    enum EdgeIds : uint64_t {
        kLegTopFront = 681, kLegTopGusset, kLegTopBack, kLegClosureA, kLegHem, kLegClosureB,
        kHemBandTop = 691, kHemBandEndB, kHemBandBottom, kHemBandEndA
    };
    enum PanelIds : uint64_t { kLegLeft = 11, kLegRight, kHemBandLeft, kHemBandRight };

    // Problems that make the block unusable (empty when valid).
    static std::vector<std::string> validate(const BoxerBriefsTubeBlock& bb) {
        std::vector<std::string> out = BriefsPatternGenerator::validate(bb.body);
        if (bb.legDepth.size() < 2) out.push_back("empty leg depth profile");
        for (float d : bb.legDepth) if (!(d > 0.01f)) { out.push_back("leg depth not positive"); break; }
        if (!(bb.hemWidth > 0.05f) || bb.hemWidth > 1.5f * bb.topLength()) out.push_back("hem width out of range");
        if (!(bb.hemBandHeight > 0.0f)) out.push_back("non-positive hem band height");
        return out;
    }

    // Hem of a leg panel, from below the side seam (top x = 0) to below the side seam (top x = top length).
    static std::vector<Vec2> hemPoints(const BoxerBriefsTubeBlock& bb) {
        const float top = bb.topLength(), c = 0.5f * top, r = bb.hemWidth / std::max(top, 1e-6f);
        const int n = std::max(2, static_cast<int>(bb.legDepth.size()) - 1);
        std::vector<Vec2> h;
        for (int k = 0; k <= n; ++k) {
            const float x = top * static_cast<float>(k) / n;
            h.push_back(Vec2(c + (x - c) * r, -bb.depthAt(x)));
        }
        return h;
    }

    // Column below top position x, from the top edge to the hem (the leg's side edges are the columns at x = 0 and x = top).
    static std::vector<Vec2> sideColumn(const BoxerBriefsTubeBlock& bb, float x) {
        const float top = bb.topLength(), c = 0.5f * top, r = bb.hemWidth / std::max(top, 1e-6f), d = bb.depthAt(x);
        std::vector<Vec2> col;
        for (int k = 0; k <= 16; ++k) {
            const float v = static_cast<float>(k) / 16.0f;
            col.push_back(Vec2(c + (x - c) * (1.0f - (1.0f - r) * bb.taper(v)), -v * d));
        }
        return col;
    }

    static Garment generate(const BoxerBriefsTubeBlock& bb) {
        using B = BriefsPatternGenerator;
        Garment g;
        g.id = GarmentId{2701};
        g.name = bb.name;
        g.panels.push_back(B::bodyPanel(bb.body, true));
        g.panels.push_back(B::bodyPanel(bb.body, false));
        g.panels.push_back(B::gusset(bb.body));
        g.panels.push_back(B::waistband(bb.body));
        g.panels.push_back(leg(bb, true));
        g.panels.push_back(leg(bb, false));
        g.panels.push_back(hemBand(bb, true));
        g.panels.push_back(hemBand(bb, false));
        uint64_t id = 1;
        auto seam = [&](uint64_t pa, uint64_t ea, uint64_t pb, uint64_t eb) {
            g.seams.push_back(Seam{SeamId{id++}, PanelId{pa}, EdgeId{ea}, PanelId{pb}, EdgeId{eb}});
        };
        seam(B::kFront, B::kSideLeft, B::kBack, B::kSideLeft);
        seam(B::kFront, B::kSideRight, B::kBack, B::kSideRight);
        seam(B::kFront, B::kCrotch, B::kGusset, B::kGussetFront);
        seam(B::kBack, B::kCrotch, B::kGusset, B::kGussetBack);
        seam(B::kFront, B::kWaist, B::kWaistband, B::kBandFront);
        seam(B::kBack, B::kWaist, B::kWaistband, B::kBandBack);
        seam(B::kWaistband, B::kBandEndA, B::kWaistband, B::kBandEndB);
        for (bool left : {true, false}) {
            const uint64_t legP = left ? kLegLeft : kLegRight, band = left ? kHemBandLeft : kHemBandRight;
            seam(legP, kLegTopFront, B::kFront, left ? B::kLegLeft : B::kLegRight);
            seam(legP, kLegTopGusset, B::kGusset, left ? B::kGussetSideLeft : B::kGussetSideRight);
            seam(legP, kLegTopBack, B::kBack, left ? B::kLegLeft : B::kLegRight);
            seam(legP, kLegClosureA, legP, kLegClosureB);   // side seam of the leg
            seam(legP, kLegHem, band, kHemBandTop);
            seam(band, kHemBandEndA, band, kHemBandEndB);   // hem band closure at the side
        }
        return g;
    }

    static Panel leg(const BoxerBriefsTubeBlock& bb, bool left) {
        const auto s = BriefsPatternGenerator::bindingSegments(bb.body);
        const float lf = s[0], lg = s[1], top = s[0] + s[1] + s[2];
        const std::vector<Vec2> hem = hemPoints(bb);
        const std::string side = left ? "Left" : "Right";
        Panel panel;
        panel.id = PanelId{left ? kLegLeft : kLegRight};
        panel.name = "Leg " + side;
        auto line = [](Vec2 a, Vec2 b) { return std::make_shared<LineSegment2D>(a, b); };
        // Counter-clockwise: the top edge from right to left (back, gusset, front), down the side, along the hem, up the side.
        panel.semanticEdges.push_back(Edge{EdgeId{kLegTopBack}, "Leg " + side + " Top Back", EdgeType::GENERIC, line(Vec2(top, 0.0f), Vec2(lf + lg, 0.0f))});
        panel.semanticEdges.push_back(Edge{EdgeId{kLegTopGusset}, "Leg " + side + " Top Gusset", EdgeType::GENERIC, line(Vec2(lf + lg, 0.0f), Vec2(lf, 0.0f))});
        panel.semanticEdges.push_back(Edge{EdgeId{kLegTopFront}, "Leg " + side + " Top Front", EdgeType::GENERIC, line(Vec2(lf, 0.0f), Vec2(0.0f, 0.0f))});
        std::vector<Vec2> sideA = sideColumn(bb, 0.0f), sideB = sideColumn(bb, top);   // top -> hem
        std::reverse(sideB.begin(), sideB.end());                                     // hem -> top
        panel.semanticEdges.push_back(Edge{EdgeId{kLegClosureA}, "Leg " + side + " Side A", EdgeType::SIDE, std::make_shared<PolylineCurve2D>(sideA)});
        panel.semanticEdges.push_back(Edge{EdgeId{kLegHem}, "Leg " + side + " Hem", EdgeType::HEM, std::make_shared<PolylineCurve2D>(hem)});
        panel.semanticEdges.push_back(Edge{EdgeId{kLegClosureB}, "Leg " + side + " Side B", EdgeType::SIDE, std::make_shared<PolylineCurve2D>(sideB)});
        panel.updateBoundaryFromEdges();
        return panel;
    }

    // Hem band: its top edge is the hem as the builder resamples it; the bottom edge is the free leg opening.
    static Panel hemBand(const BoxerBriefsTubeBlock& bb, bool left) {
        const float len = BriefsPatternGenerator::resampledLength(hemPoints(bb), bb.body.meshSpacing), h = bb.hemBandHeight;
        const std::string side = left ? "Left" : "Right";
        Panel panel;
        panel.id = PanelId{left ? kHemBandLeft : kHemBandRight};
        panel.name = "Hem Band " + side;
        auto add = [&](uint64_t e, const std::string& n, Vec2 a, Vec2 c) {
            panel.semanticEdges.push_back(Edge{EdgeId{e}, n, EdgeType::GENERIC, std::make_shared<LineSegment2D>(a, c)});
        };
        add(kHemBandBottom, "Hem Band " + side + " Bottom", Vec2(0.0f, 0.0f), Vec2(len, 0.0f));
        add(kHemBandEndB, "Hem Band " + side + " End B", Vec2(len, 0.0f), Vec2(len, h));
        add(kHemBandTop, "Hem Band " + side + " Top", Vec2(len, h), Vec2(0.0f, h));
        add(kHemBandEndA, "Hem Band " + side + " End A", Vec2(0.0f, h), Vec2(0.0f, 0.0f));
        panel.updateBoundaryFromEdges();
        return panel;
    }
};

} // namespace clo3d
