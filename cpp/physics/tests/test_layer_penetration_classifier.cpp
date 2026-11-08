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
    std::printf("PASS: layer penetration classifier\n");
    return 0;
}
