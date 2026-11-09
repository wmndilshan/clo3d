// LayerPenetrationClassifier on controlled geometry with known answers (UNDER_BLOUSE_CLASSIFICATION_ANALYSIS.md).
#include "core/TestCheck.h"
#include "physics/LayerPenetrationClassifier.h"
#include <cstdio>

using namespace clo3d;

namespace {

// n x n grid (spacing s) in the xz plane at y = 0, vertices appended to P, triangles to T; returns the base index.
uint32_t grid(std::vector<Vec3>& P, std::vector<LayerPenetrationClassifier::Tri>& T, int n, float s, Vec3 o) {
    const uint32_t base = static_cast<uint32_t>(P.size());
    for (int i = 0; i <= n; ++i) for (int j = 0; j <= n; ++j) P.push_back(o + Vec3(i * s, 0.0f, j * s));
    auto id = [&](int i, int j) { return base + static_cast<uint32_t>(i * (n + 1) + j); };
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) { T.push_back({id(i, j), id(i, j + 1), id(i + 1, j + 1)}); T.push_back({id(i, j), id(i + 1, j + 1), id(i + 1, j)}); }
    return base;
}

const auto up = [](const Vec3&) { return Vec3(0, 1, 0); };

void expect(const LayerPenetrationClassifier& c, const std::vector<Vec3>& P, const Vec3& p, LayerRelation want, const char* what,
            const std::function<Vec3(const Vec3&)>& out = up) {
    const LayerClassification r = c.classify(p, P, out);
    std::printf("METRIC case=\"%s\" relation=%s region=%d side_mm=%.2f\n", what, layerRelationName(r.relation), r.region, r.signedDistance * 1000.0f);
    CLO3D_CHECK(r.relation == want);
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::vector<Vec3> P;
    std::vector<LayerPenetrationClassifier::Tri> T;
    grid(P, T, 10, 0.05f, Vec3(0.0f));   // 0.5 m square, open boundary at x, z = 0 and 0.5
    LayerPenetrationClassifier c;
    c.setup(T);
    // Faces, interior edge, interior vertex.
    expect(c, P, Vec3(0.21f, 0.004f, 0.13f), LayerRelation::Outside, "above an interior face");
    expect(c, P, Vec3(0.21f, -0.005f, 0.13f), LayerRelation::Crossing, "below an interior face");
    expect(c, P, Vec3(0.20f, -0.005f, 0.125f), LayerRelation::Crossing, "below an interior edge");
    expect(c, P, Vec3(0.20f, -0.005f, 0.20f), LayerRelation::Crossing, "below an interior vertex");
    // Open boundary: beyond the sheet's border (closest point on the boundary edge / corner).
    expect(c, P, Vec3(0.53f, -0.005f, 0.25f), LayerRelation::Opening, "beside the open boundary edge");
    expect(c, P, Vec3(-0.02f, -0.01f, -0.02f), LayerRelation::Opening, "beyond the open corner");
    // Within 1 mm of the surface: ambiguous, not forced into a category.
    expect(c, P, Vec3(0.21f, -0.0005f, 0.13f), LayerRelation::Ambiguous, "0.5 mm below a face");
    // Outward reference nearly tangent to the triangle (folded / inverted region): ambiguous.
    expect(c, P, Vec3(0.21f, -0.005f, 0.13f), LayerRelation::Ambiguous, "reference tangent to the surface",
           [](const Vec3&) { return Vec3(1.0f, 0.1f, 0.0f); });
    // Sewn seam: two sheets meeting along x = 0.5 with separate vertices; unsewn the seam line is an open boundary,
    // marked interior it is a closed surface.
    std::vector<Vec3> Q;
    std::vector<LayerPenetrationClassifier::Tri> U;
    grid(Q, U, 10, 0.05f, Vec3(0.0f));
    const uint32_t b2 = grid(Q, U, 10, 0.05f, Vec3(0.5f, 0.0f, 0.0f));
    LayerPenetrationClassifier open, sewn;
    open.setup(U);
    sewn.setup(U);
    std::vector<uint32_t> seam;
    for (int j = 0; j <= 10; ++j) { seam.push_back(static_cast<uint32_t>(10 * 11 + j)); seam.push_back(b2 + static_cast<uint32_t>(j)); }
    sewn.markInterior(seam);
    const Vec3 underSeam(0.5f, -0.005f, 0.225f);
    expect(open, Q, underSeam, LayerRelation::Opening, "below an unsewn panel edge");
    expect(sewn, Q, underSeam, LayerRelation::Crossing, "below a sewn seam");
    // Deformed layer: the same particle relative to a bent sheet (classification follows the current positions).
    std::vector<Vec3> D = P;
    for (Vec3& v : D) v.y = 0.3f * (v.x - 0.25f) * (v.x - 0.25f);
    expect(c, D, Vec3(0.25f, 0.004f, 0.25f), LayerRelation::Outside, "above a bent sheet");
    expect(c, D, Vec3(0.40f, 0.0f, 0.25f), LayerRelation::Crossing, "below a bent sheet (the sheet rose 6.75 mm there)");
    // Determinism.
    const LayerClassification a1 = c.classify(Vec3(0.33f, -0.004f, 0.27f), P, up), a2 = c.classify(Vec3(0.33f, -0.004f, 0.27f), P, up);
    CLO3D_CHECK(a1.triangle == a2.triangle && a1.signedDistance == a2.signedDistance && a1.relation == a2.relation);

    // Sharp fold crest (a gather): the sheet at y = 0 rises at 70 degrees to a crest at x = 0.21, y = 0.0275 and falls back
    // to y = 0 at x = 0.22. The two crest faces' outward normals are 140 degrees apart. A particle beside the crest, in
    // front of the cloth (one cloth layer between it and the body below), has its closest point on the crest edge.
    // With one face's normal (the original definition, and the rising face is found first) it reads as behind the cloth;
    // with the pseudo-normal it is outside. Points truly behind the cloth stay Crossing with both definitions.
    {
        const float xs[] = {0.0f, 0.20f, 0.21f, 0.22f, 0.40f}, ys[] = {0.0f, 0.0f, 0.0275f, 0.0f, 0.0f};
        std::vector<Vec3> F;
        std::vector<LayerPenetrationClassifier::Tri> FT;
        for (int i = 0; i < 5; ++i) { F.push_back(Vec3(xs[i], ys[i], 0.0f)); F.push_back(Vec3(xs[i], ys[i], 0.2f)); }
        // Strips in order: base, rising face, falling face, base (the rising face precedes the falling one).
        for (int i = 0; i < 4; ++i) {
            const uint32_t a = 2 * i, b = 2 * i + 1, c2 = 2 * i + 3, d = 2 * i + 2;
            FT.push_back({a, b, c2}); FT.push_back({a, c2, d});
        }
        LayerPenetrationClassifier legacy, pseudo;
        legacy.setup(FT); pseudo.setup(FT);
        pseudo.pseudoNormals = true;
        std::vector<uint32_t> all;
        for (uint32_t v = 0; v < F.size(); ++v) all.push_back(v);
        legacy.markInterior(all); pseudo.markInterior(all);   // no open boundary near the cases
        const Vec3 crest(0.21f, 0.0275f, 0.1f);
        const Vec3 beside = crest + Vec3(0.6f, 0.8f, 0.0f) * 0.02f;      // in front: straight below it is the base sheet only
        expect(legacy, F, beside, LayerRelation::Crossing, "beside a sharp fold crest, original definition (false crossing)");
        expect(pseudo, F, beside, LayerRelation::Outside, "beside a sharp fold crest, pseudo-normal");
        expect(legacy, F, Vec3(0.30f, -0.005f, 0.1f), LayerRelation::Crossing, "below the sheet next to the fold, original");
        expect(pseudo, F, Vec3(0.30f, -0.005f, 0.1f), LayerRelation::Crossing, "below the sheet next to the fold, pseudo-normal");
        expect(legacy, F, Vec3(0.21f, 0.008f, 0.1f), LayerRelation::Crossing, "inside the fold, under the crest, original");
        expect(pseudo, F, Vec3(0.21f, 0.008f, 0.1f), LayerRelation::Crossing, "inside the fold, under the crest, pseudo-normal");
        expect(pseudo, F, Vec3(0.30f, 0.005f, 0.1f), LayerRelation::Outside, "above the sheet next to the fold, pseudo-normal");
        // Layer parity against a body below (y = -0.02): the false crossing beside the crest has the sheet between it
        // and the body (1 layer); the true crossings below the sheet and inside the fold have none.
        const auto below = [](const Vec3& p) { return Vec3(p.x, -0.02f, p.z); };
        const int lb = legacy.layersBetween(beside, below(beside), F), ls = legacy.layersBetween(Vec3(0.30f, -0.005f, 0.1f), below(Vec3(0.30f, -0.005f, 0.1f)), F),
                  lf = legacy.layersBetween(Vec3(0.21f, 0.008f, 0.1f), below(Vec3(0.21f, 0.008f, 0.1f)), F);
        std::printf("METRIC case=\"layer parity\" beside_crest=%d below_sheet=%d inside_fold=%d\n", lb, ls, lf);
        CLO3D_CHECK(lb == 1 && ls == 0 && lf == 0);
        // A particle above the falling face of the fold (in front of the cloth): the segment down crosses that face once.
        const Vec3 above(0.215f, 0.05f, 0.1f);
        const int la = legacy.layersBetween(above, below(above), F);
        std::printf("METRIC case=\"layer parity above the falling face\" layers=%d (expected odd)\n", la);
        CLO3D_CHECK(la % 2 == 1);
    }
    std::printf("PASS: layer penetration classifier\n");
    return 0;
}
