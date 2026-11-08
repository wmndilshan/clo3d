// School uniform pattern (SCHOOL_UNIFORM_PATTERN_DESIGN.md): topology, boundary continuity, winding, degenerate edges,
// seam lengths, gathering ratio and its distribution, invalid sewing relationships, determinism.
#include "MotionClothHarness.h"
#include "fitting/SchoolUniformGarments.h"
#include <cstdio>

using namespace clo3d;
using namespace clo3d::test;

namespace {
const Edge* findEdge(const Garment& g, uint64_t panel, uint64_t edge) {
    for (const Panel& p : g.panels) if (p.id.value == panel) for (const Edge& e : p.semanticEdges) if (e.id.value == edge) return &e;
    return nullptr;
}
float signedArea(const Panel& p) {
    std::vector<Vec2> pts;
    for (const Edge& e : p.semanticEdges) for (int k = 0; k < 16; ++k) pts.push_back(e.curve->evaluate(k / 16.0f));
    double a = 0.0;
    for (size_t i = 0; i < pts.size(); ++i) { const Vec2& u = pts[i]; const Vec2& v = pts[(i + 1) % pts.size()]; a += double(u.x) * v.y - double(v.x) * u.y; }
    return static_cast<float>(0.5 * a);
}
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    MotionController a;
    a.initialize(body.renderMesh, body.rig);
    a.holdClipPose(MotionController::kAPoseClip);
    const auto& J = a.evaluation().jointPositions;
    for (float gather : {1.0f, 1.6f, 2.0f, 2.6f}) {
        SchoolUniformConfig c;
        c.gather = gather;
        const SchoolUniformParameters p = SchoolUniformGarments::parameters(body.landmarks, J, c);
        const Garment g = SchoolUniformPatternGenerator::generate(p);
        CLO3D_CHECK(g.panels.size() == 12 && g.seams.size() == 22);
        // Boundary continuity, winding, degenerate edges.
        float minEdge = 1e9f, maxJump = 0.0f;
        for (const Panel& panel : g.panels) {
            CLO3D_CHECK(signedArea(panel) > 0.0f);   // counter-clockwise
            const auto& E = panel.semanticEdges;
            for (size_t k = 0; k < E.size(); ++k) {
                minEdge = std::min(minEdge, E[k].curve->length());
                maxJump = std::max(maxJump, glm::length(E[k].curve->evaluate(1.0f) - E[(k + 1) % E.size()].curve->evaluate(0.0f)));
            }
        }
        CLO3D_CHECK(minEdge > 0.005f && maxJump < 1e-4f);
        // Seam lengths: waist seams gathered by `gather`; every other new seam matched (collar neck within 3%: it is
        // sewn to a Bezier neckline of the same arc length).
        using P = SchoolUniformPatternGenerator;
        using B = BlousePatternGenerator;
        const float fl = findEdge(g, P::kSkirtFrontLeft, P::kSkirtWaist)->curve->length() / findEdge(g, B::kFrontLeft, B::kFrontHem)->curve->length();
        const float bk = findEdge(g, P::kSkirtBack, P::kSkirtWaist)->curve->length() / findEdge(g, B::kBack, B::kHem)->curve->length();
        const float side = findEdge(g, P::kSkirtFrontLeft, P::kSkirtSide)->curve->length() / findEdge(g, P::kSkirtBack, P::kSkirtSideL)->curve->length();
        const float neck = findEdge(g, P::kCollarBack, P::kCollarNeck)->curve->length() / findEdge(g, B::kBack, B::kNeck)->curve->length();
        const float neckF = findEdge(g, P::kCollarFrontLeft, P::kCollarNeck)->curve->length() / findEdge(g, B::kFrontLeft, B::kFrontNeck)->curve->length();
        std::printf("METRIC pattern gather=%.2f waist_ratio_front=%.4f back=%.4f side_ratio=%.4f collar_back=%.4f collar_front=%.4f min_edge_mm=%.1f\n",
                    gather, fl, bk, side, neck, neckF, minEdge * 1000.0f);
        CLO3D_CHECK(std::abs(fl - gather) < 1e-3f && std::abs(bk - gather) < 1e-3f);
        CLO3D_CHECK(std::abs(side - 1.0f) < 1e-4f && std::abs(neck - 1.0f) < 0.03f && std::abs(neckF - 1.0f) < 0.03f);
        // Sewn: every seam built; gathering distributed evenly: between consecutive waist sewing pairs the skirt
        // carries `gather` times the bodice length (flat pattern distances), and every skirt waist vertex is sewn.
        const AvatarGarment ag = SchoolUniformGarments::build(body.landmarks, J, c);
        CLO3D_CHECK(ag.sewn.seamsBuilt == 22 && ag.sewn.warnings.empty());
        const auto& F = ag.sewn.flatMesh.vertices;
        std::vector<char> sewnV(F.size(), 0);
        std::vector<std::pair<float, float>> st;   // (bodice x, skirt x), front left
        for (const auto& sp : ag.sewn.sewing) {
            if (sp.seam < 11 || sp.seam > 13) continue;
            sewnV[sp.a] = sewnV[sp.b] = 1;
            if (sp.seam != 11) continue;
            const bool aSkirt = ag.sewn.vertexPanel[sp.a] == 5;
            st.push_back({F[aSkirt ? sp.b : sp.a].x, F[aSkirt ? sp.a : sp.b].x});
        }
        for (size_t pan : {size_t(5), size_t(6), size_t(7)}) for (uint32_t v : ag.sewn.edgeVertices.at({pan, uint64_t(P::kSkirtWaist)})) CLO3D_CHECK(sewnV[v]);
        std::sort(st.begin(), st.end());
        float lo = 1e9f, hi = 0.0f, dxMax = 0.0f;
        for (size_t k = 1; k < st.size(); ++k) {
            const float db = st[k].first - st[k - 1].first, ds = std::abs(st[k].second - st[k - 1].second);
            lo = std::min(lo, ds / db); hi = std::max(hi, ds / db); dxMax = std::max(dxMax, db);
        }
        std::printf("METRIC gathering gather=%.2f waist_pairs_front_left=%zu interval_ratio=%.3f..%.3f max_bodice_spacing_mm=%.1f\n", gather, st.size(), lo, hi, dxMax * 1000.0f);
        CLO3D_CHECK(st.size() > 4 && std::abs(lo - gather) < 0.03f * gather && std::abs(hi - gather) < 0.03f * gather);
    }
    // Invalid sewing relationship: a seam to an edge that does not exist is reported, not silently built.
    {
        const SchoolUniformParameters p = SchoolUniformGarments::parameters(body.landmarks, J, SchoolUniformConfig{});
        Garment g = SchoolUniformPatternGenerator::generate(p);
        g.seams.push_back(Seam{SeamId{99}, PanelId{SchoolUniformPatternGenerator::kSkirtBack}, EdgeId{999}, PanelId{SchoolUniformPatternGenerator::kCollarBack},
                               EdgeId{SchoolUniformPatternGenerator::kCollarTop}});
        std::vector<PanelArrangement> arr(g.panels.size());
        const SewnGarment s = SewnGarmentBuilder::build(g, arr, 0.05f);
        std::printf("METRIC invalid_seam warnings=%zu seams_built=%zu\n", s.warnings.size(), s.seamsBuilt);
        CLO3D_CHECK(!s.warnings.empty() && s.seamsBuilt == 22);
    }
    // Deterministic construction.
    const AvatarGarment x = SchoolUniformGarments::build(body.landmarks, J), y = SchoolUniformGarments::build(body.landmarks, J);
    CLO3D_CHECK(x.sewn.placedMesh.vertices == y.sewn.placedMesh.vertices && x.sewn.flatMesh.indices == y.sewn.flatMesh.indices);
    std::printf("PASS: school uniform pattern\n");
    return 0;
}
