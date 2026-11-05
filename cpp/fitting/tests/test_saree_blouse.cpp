// Saree blouse: four construction styles x closures. Pattern geometry (winding, edge chaining), darts / princess
// seams / sleeve caps / closure seam-length compatibility, neckline geometry, hook positions, style differences, the
// A-pose fit on the SMPL body and render-only details.
#include "MotionClothHarness.h"
#include "fitting/SareeBlouseGarments.h"

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

static float signedArea(const Panel& p) {
    float a = 0.0f;
    const auto& v = p.boundary.points;
    for (size_t i = 0; i < v.size(); ++i) a += v[i].x * v[(i + 1) % v.size()].y - v[(i + 1) % v.size()].x * v[i].y;
    return 0.5f * a;
}
static const Edge* findEdge(const Garment& g, PanelId pid, EdgeId eid) {
    for (const Panel& p : g.panels) if (p.id == pid) for (const Edge& e : p.semanticEdges) if (e.id == eid) return &e;
    return nullptr;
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
    using G = SareeBlousePatternGenerator;

    struct Case { SareeBlouseStyle style; BlouseClosure closure; FrontNeckline fn; BackNeckline bn; size_t panels, seams; };
    const Case cases[] = {
        {SareeBlouseStyle::ClassicShortSleeve, BlouseClosure::Back, FrontNeckline::U, BackNeckline::U, 5, 15},
        {SareeBlouseStyle::ClassicShortSleeve, BlouseClosure::Front, FrontNeckline::Round, BackNeckline::DeepU, 5, 15},
        {SareeBlouseStyle::ElbowSleeve, BlouseClosure::Back, FrontNeckline::V, BackNeckline::Round, 5, 15},
        {SareeBlouseStyle::Sleeveless, BlouseClosure::Back, FrontNeckline::U, BackNeckline::DeepU, 3, 9},
        {SareeBlouseStyle::PrincessSeam, BlouseClosure::Back, FrontNeckline::U, BackNeckline::U, 7, 17},
    };
    for (const Case& cs : cases) {
        SareeBlouseConfig cfg;
        cfg.style = cs.style; cfg.closure = cs.closure; cfg.frontNeck = cs.fn; cfg.backNeck = cs.bn;
        const SareeBlouseParameters p = SareeBlouseGarments::parameters(L, cfg);
        const G::Result r = G::generate(p);
        const Garment& g = r.garment;
        const char* tag = sareeBlouseStyleName(cs.style);
        std::printf("== %s, %s closure: %zu panels, %zu seams; armpit %.3f waist %.3f suppression %.3f hem y %.3f sleeve reach %.3f\n", tag,
                    cs.closure == BlouseClosure::Back ? "back" : "front", g.panels.size(), g.seams.size(), p.base.armpitX, p.waistX,
                    p.suppression, p.base.hemY, r.capHeight + (p.sleeves() ? p.base.sleeveLength : 0.0f));
        CLO3D_CHECK(g.panels.size() == cs.panels && g.seams.size() == cs.seams);
        CLO3D_CHECK(p.sleeves() == !r.sleevePanels.empty());
        for (const Panel& panel : g.panels) {
            CLO3D_CHECK(signedArea(panel) > 0.0f);
            for (size_t e = 0; e < panel.semanticEdges.size(); ++e)
                CLO3D_CHECK(glm::length(panel.semanticEdges[e].curve->evaluate(1.0f) -
                                        panel.semanticEdges[(e + 1) % panel.semanticEdges.size()].curve->evaluate(0.0f)) < 1e-4f);
        }
        // Waist shaping: hem narrower than the armpit, darts or princess suppression present.
        CLO3D_CHECK(p.waistX < p.base.armpitX && p.suppression > 0.005f);
        // Seam lengths.
        int capPairs = 0, dartPairs = 0, princessPairs = 0;
        for (size_t k = 0; k < g.seams.size(); ++k) {
            const Seam& sm = g.seams[k];
            const Edge* a = findEdge(g, sm.panelA, sm.edgeA);
            const Edge* b = findEdge(g, sm.panelB, sm.edgeB);
            CLO3D_CHECK(a && b);
            const float la = a->curve->length(), lb = b->curve->length();
            const uint64_t eb = sm.edgeB.value;
            const bool cap = eb == G::kCapFront || eb == G::kCapBack || eb == G::kCapFrontLower || eb == G::kCapFrontUpper;
            if (cap) { ++capPairs; CLO3D_CHECK(std::abs(lb / la - (1.0f + p.base.capEase)) < 0.01f); }
            else CLO3D_CHECK(std::abs(la - lb) < 0.001f);
            if (a->name == "Dart") ++dartPairs;
            if (a->name == "Princess") ++princessPairs;
        }
        std::printf("   cap pairs %d, dart pairs %d, princess pairs %d\n", capPairs, dartPairs, princessPairs);
        CLO3D_CHECK(capPairs == (p.sleeves() ? (p.princess() ? 6 : 4) : 0));
        CLO3D_CHECK(dartPairs == (p.princess() ? 2 : 4));
        CLO3D_CHECK(princessPairs == (p.princess() ? 2 : 0));
        // Neckline: centre point at the chosen depth; V neckline is two straight lines.
        for (const Panel& panel : g.panels)
            for (const Edge& e : panel.semanticEdges)
                if (e.name == "Neckline") {
                    const Vec2 a = e.curve->evaluate(0.0f), z = e.curve->evaluate(1.0f);
                    const Vec2 centre = std::abs(a.x) < std::abs(z.x) ? a : z;
                    const bool front = panel.name.find("Back") == std::string::npos;
                    CLO3D_CHECK(std::abs(centre.x) < 1e-5f);
                    CLO3D_CHECK(std::abs((p.base.neckBaseY - centre.y) - (front ? p.frontNeckDepth : p.backNeckDepth)) < 1e-4f);
                }

        // ---- sewn garment and fit ----
        const AvatarGarment ag = SareeBlouseGarments::build(L, joints, cfg);
        const SewnGarment& s = ag.sewn;
        for (const auto& w : s.warnings) std::printf("   warning: %s\n", w.c_str());
        CLO3D_CHECK(s.seamsBuilt == cs.seams && s.warnings.empty() && s.missingBoundarySegments == 0);
        size_t hooks = 0;
        for (const auto& sp : s.sewing) if (sp.seam == r.openingSeam) ++hooks;
        CLO3D_CHECK(hooks == static_cast<size_t>(cfg.hooks));
        CLO3D_CHECK(ag.details.anchorsMissed == 0 && ag.details.discs.size() == 2u * hooks);

        DeformableBodyCollider collider;
        CLO3D_CHECK(buildBodyCollider(collider, body, true));
        poseCollider(body, collider, ag.fitPoseClip);
        GarmentSimulation fitted;
        CLO3D_CHECK(fitted.setupSewn(s, collider, ag.sim));
        const FitReport fit = fitted.fit(ag.fit);
        std::printf("METRIC fit garment=saree_blouse style=\"%s\" closure=%s particles=%zu seam_gap_max_mm=%.3f stretch_p95=%.4f penetrating=%zu/%zu "
                    "depth_mm=%.2f\n", tag, cs.closure == BlouseClosure::Back ? "back" : "front", s.flatMesh.vertices.size(), fit.maxSeamGap * 1000.0f,
                    fit.strain.p95, fit.penetration.penetrating, fit.penetration.particles, fit.penetration.maxDepth * 1000.0f);
        CLO3D_CHECK(fit.finite && fit.maxSeamGap < 0.004f && fit.penetration.penetrating == 0 && fit.strain.p95 < 0.10f);
        // Fit placement: hem near the natural waist, shoulders above the shoulder joints, closure edges at the hooks.
        float hemY = 0.0f; size_t n = 0;
        for (uint32_t v : s.verticesOfEdgeNamed("Hem")) { hemY += fitted.solver().positions[v].y; ++n; }
        hemY /= static_cast<float>(std::max<size_t>(n, 1));
        float closureGap = 0.0f;
        for (const auto& sp : s.sewing) if (sp.seam == r.openingSeam)
            closureGap = std::max(closureGap, glm::length(fitted.solver().positions[sp.a] - fitted.solver().positions[sp.b]));
        std::printf("   fitted hem y %.3f (natural waist %.3f), hook pair gap max %.2f mm\n", hemY, L.naturalWaistY, closureGap * 1000.0f);
        const float target = SareeBlouseGarments::targetHemY(L, cfg);
        std::printf("   hem vs target %+.3f m (pattern hem %.3f, target %.3f)\n", hemY - target, p.base.hemY, target);
        CLO3D_CHECK(std::abs(hemY - target) < 0.03f);   // waist-length after the fit
        CLO3D_CHECK(closureGap < 0.004f);
    }
    std::puts("PASS: saree blouse");
    return 0;
}
