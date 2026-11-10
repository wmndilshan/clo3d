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
        // Inward parity cannot tell "behind the cloth" from "beside the garment". The sheet ends at x = 0.4 on a sewn edge
        // (interior: all its vertices are marked interior above, as at a frock seam). A particle at x = 0.45, 5 mm below
        // the sheet's plane, over a body part the sheet does not cover, has its closest point on that edge with the side
        // negative: the classifier says Crossing. No cloth lies between it and its nearest body point (inward 0), so the
        // parity test confirms it, yet no cloth is outside it either: it is not behind the sheet. Measured on the uniform
        // tie (SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md). The outward ray separates the cases: behind the sheet 1, beside 0.
        const Vec3 behind(0.30f, -0.005f, 0.1f), besideEdge(0.45f, -0.005f, 0.1f);
        const Vec3 behindBody(0.30f, -0.02f, 0.1f), besideBody(0.45f, -0.012f, 0.1f);   // nearest body points
        expect(legacy, F, besideEdge, LayerRelation::Crossing, "beside the sheet's sewn edge, over uncovered body (classifier)");
        const int inBehind = legacy.layersBetween(behind, behindBody, F), inBeside = legacy.layersBetween(besideEdge, besideBody, F);
        const int outBehind = legacy.layersAlongRay(behind, behind - behindBody, 0.5f, F), outBeside = legacy.layersAlongRay(besideEdge, besideEdge - besideBody, 0.5f, F);
        std::printf("METRIC case=\"covered vs beside\" behind: inward=%d outward=%d  beside: inward=%d outward=%d\n", inBehind, outBehind, inBeside, outBeside);
        CLO3D_CHECK(inBehind == 0 && inBeside == 0);        // inward parity confirms both: the beside case is a false crossing
        CLO3D_CHECK(outBehind % 2 == 1 && outBeside == 0);  // the outward ray separates them
    }
    // Open garment shell: a surface of revolution about the y axis, a bodice cylinder (r = 0.15, y 0..0.3) over a skirt
    // flaring to r = 0.35 at the open hem (y = -0.3); open at the top and at the hem. Every other triangle is wound the
    // wrong way, so the winding number depends on orientComponents. Body: the cylinder r = 0.12 (outward: radial).
    {
        const float ys[] = {0.30f, 0.20f, 0.10f, 0.0f, -0.10f, -0.20f, -0.30f};
        const auto radius = [](float y) { return y >= 0.0f ? 0.15f : 0.15f - y * (0.20f / 0.30f); };
        const int nt = 64, nr = 7;
        std::vector<Vec3> S;
        std::vector<LayerPenetrationClassifier::Tri> ST;
        for (int j = 0; j < nr; ++j)
            for (int i = 0; i < nt; ++i) { const float a = 6.2831853f * i / nt; S.push_back(Vec3(radius(ys[j]) * std::cos(a), ys[j], radius(ys[j]) * std::sin(a))); }
        for (int j = 0; j + 1 < nr; ++j)
            for (int i = 0; i < nt; ++i) {
                const uint32_t a = j * nt + i, b = j * nt + (i + 1) % nt, c = (j + 1) * nt + (i + 1) % nt, d = (j + 1) * nt + i;
                const bool flip = ((i + j) % 2) == 1;
                ST.push_back(flip ? LayerPenetrationClassifier::Tri{a, c, b} : LayerPenetrationClassifier::Tri{a, b, c});
                ST.push_back(flip ? LayerPenetrationClassifier::Tri{a, d, c} : LayerPenetrationClassifier::Tri{a, c, d});
            }
        LayerPenetrationClassifier shell;
        shell.setup(ST);
        const auto radial = [](const Vec3& q) { const Vec3 r(q.x, 0.0f, q.z); const float l = glm::length(r); return l > 1e-9f ? r / l : Vec3(1, 0, 0); };
        shell.orientComponents(S, radial);
        CLO3D_CHECK(shell.oriented());
        const auto at = [](float r, float y) { return Vec3(r, y, 0.0f); };   // in the x-y half plane
        const double wBodice = shell.windingNumber(at(0.13f, 0.15f), S), wSkirt = shell.windingNumber(at(0.20f, -0.15f), S);
        const double wFront = shell.windingNumber(at(0.25f, 0.15f), S), wAboveFlare = shell.windingNumber(at(0.25f, -0.02f), S);
        const double wBelowHem = shell.windingNumber(at(0.20f, -0.40f), S), wAtHem = shell.windingNumber(at(0.20f, -0.30f), S);
        std::printf("METRIC case=\"open shell winding\" under_bodice=%.3f under_skirt=%.3f in_front_of_bodice=%.3f above_flare_outside=%.3f below_hem=%.3f hem_plane=%.3f\n",
                    wBodice, wSkirt, wFront, wAboveFlare, wBelowHem, wAtHem);
        CLO3D_CHECK(wBodice > 0.5 && wSkirt > 0.5);                         // covered by the garment
        CLO3D_CHECK(wFront < 0.5 && wAboveFlare < 0.5 && wBelowHem < 0.5);  // in front of it, beside the flare, below the hem
        CLO3D_CHECK(wAtHem > 0.2 && wAtHem < 0.8);                          // across the opening: about one half
        // The open-hem artifact of outward ray parity (measured on the uniform, Spin: SCHOOL_UNIFORM_RELIABILITY_FINAL.md):
        // from a point outside the skirt, just above its flare, a ray going down and out enters the skirt once through its
        // outer face and leaves through the open hem. Parity 1 reads "covered"; the winding number says outside.
        const Vec3 p = at(0.25f, -0.02f);
        const int rayCount = shell.layersAlongRay(p, Vec3(0.1f, -1.0f, 0.0f), 0.6f, S);
        std::printf("METRIC case=\"open hem ray artifact\" outward_ray_layers=%d winding=%.3f\n", rayCount, wAboveFlare);
        CLO3D_CHECK(rayCount == 1 && wAboveFlare < 0.5);
        // Orientation is topological: the result does not depend on the triangles' input winding.
        std::vector<LayerPenetrationClassifier::Tri> ST2 = ST;
        for (size_t t = 0; t < ST2.size(); t += 3) std::swap(ST2[t][1], ST2[t][2]);
        LayerPenetrationClassifier shell2;
        shell2.setup(ST2);
        shell2.orientComponents(S, radial);
        CLO3D_CHECK(std::abs(shell2.windingNumber(at(0.13f, 0.15f), S) - wBodice) < 1e-6);
    }
    // Folds in an open shell: a cylinder (r = 0.15, y -0.15..0.15, open at both ends) whose cross-section has a narrow
    // pleat at angle 0, 10 mm wide and 60 mm deep. Inward pleat (dips to r = 0.09): its pocket opens to the OUTSIDE and is
    // lined by the cloth's outer face, so a particle in it is on the exterior side, though cloth lies on both sides of it
    // and between it and the body. Outward pleat (rises to r = 0.21): its pocket opens to the INSIDE (the body side). With
    // a topological orientation the winding number separates them (measured on the uniform: Dance mandiya's two
    // "covered" tie particles sat in an inward fold of the bodice, winding -1.03; SCHOOL_UNIFORM_RELIABILITY_FINAL.md).
    for (int pleat = -1; pleat <= 1; pleat += 2) {
        const float r0 = 0.15f, rp = r0 + pleat * 0.06f, half = 0.005f / r0;   // half-angle of the 10 mm pleat
        std::vector<std::pair<float, float>> sec;   // (radius, angle) around the section, counter-clockwise
        const int nc = 96;
        for (int i = 0; i <= nc; ++i) sec.push_back({r0, half + (6.2831853f - 2.0f * half) * i / nc});
        for (int k = 1; k <= 6; ++k) sec.push_back({r0 + (rp - r0) * k / 6.0f, 6.2831853f - half});   // down / up the pleat's first wall
        for (int k = 5; k >= 1; --k) sec.push_back({r0 + (rp - r0) * k / 6.0f, half});                 // and back along the second
        const float ys[] = {-0.15f, -0.05f, 0.05f, 0.15f};
        std::vector<Vec3> S;
        std::vector<LayerPenetrationClassifier::Tri> ST;
        const int ns = static_cast<int>(sec.size());
        for (float y : ys) for (const auto& [r, a] : sec) S.push_back(Vec3(r * std::cos(a), y, r * std::sin(a)));
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < ns; ++i) {   // closed section: the last point joins the first (both at angle `half`)
                const uint32_t a = j * ns + i, b = j * ns + (i + 1) % ns, c = (j + 1) * ns + (i + 1) % ns, d = (j + 1) * ns + i;
                ST.push_back({a, b, c}); ST.push_back({a, c, d});
            }
        LayerPenetrationClassifier shell;
        shell.setup(ST);
        const auto radial = [](const Vec3& q) { const Vec3 r(q.x, 0.0f, q.z); const float l = glm::length(r); return l > 1e-9f ? r / l : Vec3(1, 0, 0); };
        shell.orientComponents(S, radial);   // the cylinder's main surface dominates the vote
        const float rIn = r0 + pleat * 0.035f;                                   // in the pocket, between its walls
        const double wPocket = shell.windingNumber(Vec3(rIn, 0.0f, 0.0f), S);
        const double wInside = shell.windingNumber(Vec3(-0.12f, 0.0f, 0.0f), S), wOutside = shell.windingNumber(Vec3(-0.19f, 0.0f, 0.0f), S);
        std::printf("METRIC case=\"%s pleat\" pocket=%.3f inside_shell=%.3f outside_shell=%.3f\n", pleat < 0 ? "inward" : "outward", wPocket, wInside, wOutside);
        CLO3D_CHECK(wInside > 0.5 && wOutside < 0.5);
        CLO3D_CHECK(pleat < 0 ? wPocket < 0.5 : wPocket > 0.5);   // inward pleat: exterior; outward pleat: the body side
    }
    std::printf("PASS: layer penetration classifier\n");
    return 0;
}
