// Surface clearance diagnostics (fitting/SurfaceClearance.h) on constructed geometry with known answers: certified
// orientation signs, segment / triangle intersection incl. the indeterminate cases, the discrete cloth / body scan
// against a closed sphere (false-positive check at the collision offset; an interior intersection that every point
// sample misses; an edge through the body with both endpoints outside), and the swept tests (vertex / face, face /
// vertex, edge / edge, tunnelling through a thin slab, a tangential slide at the offset). No body asset, fast.
#include "core/TestCheck.h"
#include "fitting/SurfaceClearance.h"
#include <cstdio>
#include <map>

using namespace clo3d;
using namespace clo3d::clearance;

// Icosphere, outward winding (normal = (b - a) x (c - a) points out).
static GarmentMesh icosphere(const Vec3& centre, float radius, int subdivisions) {
    const float t = (1.0f + std::sqrt(5.0f)) / 2.0f;
    std::vector<Vec3> v = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    std::vector<uint32_t> f = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                               3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (Vec3& p : v) p = glm::normalize(p);
    for (int s = 0; s < subdivisions; ++s) {
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> mid;
        auto m = [&](uint32_t a, uint32_t b) {
            const auto key = std::minmax(a, b);
            auto it = mid.find(key);
            if (it != mid.end()) return it->second;
            v.push_back(glm::normalize(v[a] + v[b]));
            return mid[key] = static_cast<uint32_t>(v.size() - 1);
        };
        std::vector<uint32_t> g;
        for (size_t i = 0; i < f.size(); i += 3) {
            const uint32_t a = f[i], b = f[i + 1], c = f[i + 2], ab = m(a, b), bc = m(b, c), ca = m(c, a);
            g.insert(g.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca});
        }
        f = g;
    }
    GarmentMesh mesh;
    for (const Vec3& p : v) mesh.vertices.push_back(centre + radius * p);
    mesh.indices = f;
    mesh.computeNormals();
    for (size_t i = 0; i < f.size(); i += 3) {   // winding check: outward
        const Vec3 a = mesh.vertices[f[i]], b = mesh.vertices[f[i + 1]], c = mesh.vertices[f[i + 2]];
        CLO3D_CHECK(glm::dot(glm::cross(b - a, c - a), (a + b + c) / 3.0f - centre) > 0.0f);
    }
    return mesh;
}

// Flat sheet of (n x n) quads in the plane z = z0 over [x0, x0 + size] x [y0, y0 + size].
static void sheet(int n, float x0, float y0, float size, float z0, std::vector<Vec3>& X, std::vector<uint32_t>& I) {
    X.clear(); I.clear();
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) X.push_back(Vec3(x0 + size * i / n, y0 + size * j / n, z0));
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const uint32_t a = j * (n + 1) + i, b = a + 1, c = a + n + 1, d = c + 1;
            I.insert(I.end(), {a, b, d, a, d, c});
        }
}

static void testPredicates() {
    const D3 a(0, 0, 0), b(1, 0, 0), c(0, 1, 0);
    CLO3D_CHECK(orient3d(a, b, c, D3(0.2, 0.2, 1.0)) == -orient3d(a, b, c, D3(0.2, 0.2, -1.0)));
    CLO3D_CHECK(orient3d(a, b, c, D3(0.2, 0.2, 1.0)) != 0);
    CLO3D_CHECK(orient3d(a, b, c, D3(5.0, -3.0, 0.0)) == 0);                     // exactly coplanar
    // A tiny but exactly computed offset is certified (no false zero).
    CLO3D_CHECK(orient3d(a, b, c, D3(0.3, 0.3, 1e-300)) == orient3d(a, b, c, D3(0.3, 0.3, 1.0)));
    // Points 2.8e-17 above / 1.3e-17 below the tilted plane z = x + y (exact values of the doubles 0.1, 0.2,
    // 0.30000000000000004 and 0.3): the answer must be the true side or 0 (uncertain), never the wrong side.
    {
        const D3 pa(0, 0, 0), pb(1, 0, 1), pc(0, 1, 1);
        const int up = orient3d(pa, pb, pc, D3(0, 0, 1));
        const int above = orient3d(pa, pb, pc, D3(0.1, 0.2, 0.1 + 0.2)), below = orient3d(pa, pb, pc, D3(0.1, 0.2, 0.3));
        CLO3D_CHECK(above == up || above == 0);
        CLO3D_CHECK(below == -up || below == 0);
        std::printf("METRIC surface_clearance_near_plane above=%d below=%d (true side or 0)\n", above * up, below * up);
    }
    // Segment / triangle.
    CLO3D_CHECK(segmentTriangle(D3(0.2, 0.2, 1), D3(0.2, 0.2, -1), a, b, c) == Hit::Cross);
    CLO3D_CHECK(segmentTriangle(D3(2, 2, 1), D3(2, 2, -1), a, b, c) == Hit::None);   // line misses the triangle
    CLO3D_CHECK(segmentTriangle(D3(0.2, 0.2, 1), D3(0.2, 0.2, 0.5), a, b, c) == Hit::None);   // one side
    CLO3D_CHECK(segmentTriangle(D3(0.2, 0.2, 1), D3(0.2, 0.2, 0), a, b, c) == Hit::Indeterminate);   // ends on the face
    CLO3D_CHECK(segmentTriangle(D3(0.5, 0.0, 1), D3(0.5, 0.0, -1), a, b, c) == Hit::Indeterminate);  // through edge ab
    CLO3D_CHECK(segmentTriangle(D3(0, 0, 1), D3(0, 0, -1), a, b, c) == Hit::Indeterminate);          // through vertex a
    CLO3D_CHECK(segmentTriangle(D3(-1, 0.3, 0), D3(2, 0.3, 0), a, b, c) == Hit::Indeterminate);      // coplanar
    CLO3D_CHECK(segmentTriangle(D3(0.2, 0.2, 1), D3(0.2, 0.2, -1), a, b, D3(2, 0, 0)) != Hit::Cross); // degenerate triangle
    // Triangle / triangle.
    const D3 T[3] = {a, b, c};
    const D3 pierce[3] = {D3(0.2, 0.2, -1), D3(0.25, 0.2, 1), D3(0.2, 0.25, 1)};   // its edges pierce T's interior
    CLO3D_CHECK(triangleTriangle(T, pierce) == Hit::Cross);
    const D3 big[3] = {D3(-5, -5, 0.55), D3(5, -5, 0.55), D3(0, 5, -0.45)};          // plane z = 0.05 - y / 10: T's edges pierce its interior
    CLO3D_CHECK(triangleTriangle(T, big) == Hit::Cross);
    const D3 onPlane[3] = {D3(-5, -5, 0.5), D3(5, -5, 0.5), D3(0, 5, -0.5)};         // plane z = -y / 10 contains T's vertices a and b
    CLO3D_CHECK(triangleTriangle(T, onPlane) == Hit::Indeterminate);
    const D3 apart[3] = {D3(0, 0, 1), D3(1, 0, 1), D3(0, 1, 1)};
    CLO3D_CHECK(triangleTriangle(T, apart) == Hit::None);
    const D3 coplanar[3] = {D3(0.1, 0.1, 0), D3(2, 0.1, 0), D3(0.1, 2, 0)};
    CLO3D_CHECK(triangleTriangle(T, coplanar) == Hit::Indeterminate);
    // Cubic roots.
    double r[4]; bool deg = false;
    CLO3D_CHECK(cubicRoots01(-0.25, 1.0, 0.0, 0.0, 1e-15, r, deg) == 1 && std::abs(r[0] - 0.25) < 1e-12);
    CLO3D_CHECK(cubicRoots01(0.0, 0.0, 0.0, 0.0, 1e-15, r, deg) == 0 && deg);
    // (t - 0.2)(t - 0.5)(t - 0.9)
    const int n3 = cubicRoots01(-0.09, 0.73, -1.6, 1.0, 1e-15, r, deg);
    CLO3D_CHECK(n3 == 3 && std::abs(r[0] - 0.2) < 1e-10 && std::abs(r[1] - 0.5) < 1e-10 && std::abs(r[2] - 0.9) < 1e-10);
    std::printf("METRIC surface_clearance_predicates ok=1\n");
}

static void testDiscrete() {
    const float R = 0.10f;
    const Vec3 centre(0.0f, 0.0f, 0.0f);
    DeformableBodyCollider col;
    CLO3D_CHECK(col.build(icosphere(centre, R, 4)));
    const EdgeTopology body = bodyTopology(col);
    DiscreteOptions opt;
    opt.offset = 0.008f;

    // (a) False-positive check: a sheet 8 mm above the top of the sphere (cloth at the collision offset).
    {
        std::vector<Vec3> X; std::vector<uint32_t> I;
        sheet(16, -0.08f, -0.08f, 0.16f, R + 0.008f, X, I);
        const std::vector<float> w(X.size(), 1.0f);
        const DiscreteResult d = discreteClearance(col, body, X, w, clothTopology(I), opt);
        for (int k = 0; k < kSampleKinds; ++k) CLO3D_CHECK(d.sample[k].inside == 0 && d.sample[k].notFound == 0 && d.sample[k].insideWinding == 0);
        CLO3D_CHECK(d.clothEdgesCross == 0 && d.clothEdgesIndeterminate == 0 && d.bodyEdgesCross == 0 && d.bodyEdgesIndeterminate == 0);
        CLO3D_CHECK(d.clothTrisIntersecting == 0 && d.clothTrisIndeterminateOnly == 0);
        // Vertices exactly over the pole sit at 8.0 mm (inside the band by rounding at most); the sample minimum is ~8 mm.
        CLO3D_CHECK(d.sample[kVertex].minSigned > 0.0079f && d.sample[kVertex].minSigned < 0.0081f);
        std::printf("METRIC surface_clearance_false_positive sheet_triangles=%zu exact_tests=%zu candidate_pairs=%zu min_vertex_mm=%.3f ms=%.2f\n",
                    d.triangles, d.exactTests, d.candidatePairs, d.sample[kVertex].minSigned * 1000.0f, d.milliseconds);
    }
    // (b) Sheet cutting through the sphere 1 cm below the pole: vertices over the cap are inside; the scan must agree.
    {
        std::vector<Vec3> X; std::vector<uint32_t> I;
        sheet(16, -0.08f, -0.08f, 0.16f, R - 0.01f, X, I);
        const std::vector<float> w(X.size(), 1.0f);
        const DiscreteResult d = discreteClearance(col, body, X, w, clothTopology(I), opt);
        CLO3D_CHECK(d.sample[kVertex].inside > 0 && d.clothEdgesCross > 0 && d.bodyEdgesCross > 0);
        CLO3D_CHECK(d.sample[kVertex].signOnly == 0 && d.sample[kVertex].windingOnly == 0);   // both inside tests agree on a convex body
        std::printf("METRIC surface_clearance_cut vertices_inside=%zu edges_cross=%zu tris_intersecting=%zu hidden=%zu indeterminate_edges=%zu\n",
                    d.sample[kVertex].inside, d.clothEdgesCross, d.clothTrisIntersecting, d.clothTrisIntersectingHidden, d.clothEdgesIndeterminate);
    }
    // (c) One large cloth triangle whose three vertices, three edge midpoints, centroid and interior samples are all
    //     outside, while a 2 mm-deep cap of the sphere pokes through its interior away from every sample: invisible to
    //     particle and sampled tests, found by the body edges that pierce the triangle.
    {
        const float z0 = 0.30f;
        DeformableBodyCollider cap;
        CLO3D_CHECK(cap.build(icosphere(Vec3(0.10f, -0.25f, z0 - (R - 0.002f)), R, 5)));
        const EdgeTopology capBody = bodyTopology(cap);
        const std::vector<Vec3> X = {{-0.3f, -0.3f, z0}, {0.3f, -0.3f, z0}, {0.0f, 0.3f, z0}};
        const std::vector<uint32_t> I = {0, 1, 2};
        const std::vector<float> w(3, 1.0f);
        const DiscreteResult d = discreteClearance(cap, capBody, X, w, clothTopology(I), opt);
        for (int k = 0; k < kSampleKinds; ++k) CLO3D_CHECK(d.sample[k].inside == 0);
        CLO3D_CHECK(d.trianglesSampleInside == 0);
        CLO3D_CHECK(d.clothEdgesCross == 0);
        CLO3D_CHECK(d.clothTrisPierced == 1 && d.clothTrisPiercedHidden == 1 && d.clothTrisIntersectingHidden == 1);
        CLO3D_CHECK(!d.records.empty() && d.records[0].hidden && d.records[0].kind == 1);
        std::printf("METRIC surface_clearance_hidden_interior samples_inside=0 body_edges_through=%zu tris_intersecting_hidden=%zu min_sample_mm=%.2f\n",
                    d.bodyEdgesCross, d.clothTrisIntersectingHidden, d.triangleMinSampled[0] * 1000.0f);
    }
    // (d) A cloth edge passing straight through the sphere, both endpoints outside: a hidden edge crossing.
    {
        const std::vector<Vec3> X = {{-0.2f, 0.013f, 0.007f}, {0.2f, 0.013f, 0.007f}, {0.0f, 0.4f, 0.007f}};
        const std::vector<uint32_t> I = {0, 1, 2};
        const std::vector<float> w(3, 1.0f);
        const DiscreteResult d = discreteClearance(col, body, X, w, clothTopology(I), opt);
        CLO3D_CHECK(d.sample[kVertex].inside == 0);
        CLO3D_CHECK(d.clothEdgesCross >= 1 && d.clothEdgesCrossHidden >= 1 && d.clothTrisIntersectingHidden == 1);
        CLO3D_CHECK(d.sample[kEdgeMid].inside >= 1);   // the midpoint of the through-edge is at the centre of the sphere
        std::printf("METRIC surface_clearance_hidden_edge edges_cross=%zu hidden=%zu\n", d.clothEdgesCross, d.clothEdgesCrossHidden);
    }
}

static void testSwept() {
    // Static body: one big triangle in z = 0 (two copies, for the slab, at z = 0 and z = -0.002 facing opposite ways).
    std::vector<std::array<uint32_t, 3>> bt = {{0, 1, 2}};
    EdgeTopology body;
    body.build(bt);
    const std::vector<Vec3> B = {{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}};
    const std::vector<char> active = {1};
    std::vector<std::array<uint32_t, 3>> ct = {{0, 1, 2}};
    EdgeTopology cloth;
    cloth.build(ct);
    // (a) Cloth triangle moving through the body plane: its vertices cross the face (vf), its edges the body edges? no:
    //     the body triangle is large, so only vf crossings.
    {
        const std::vector<Vec3> X0 = {{0.1f, 0.1f, 0.01f}, {0.12f, 0.1f, 0.01f}, {0.1f, 0.12f, 0.01f}};
        std::vector<Vec3> X1 = X0;
        for (Vec3& p : X1) p.z = -0.01f;
        const SweptResult s = sweptClearance(body, active, B, B, cloth, X0, X1);
        CLO3D_CHECK(s.vfCross == 3 && s.clothVerticesCrossing == 3 && s.fvCross == 0 && s.eeCross == 0);
        CLO3D_CHECK(!s.records.empty() && std::abs(s.records[0].t - 0.5) < 1e-6);
    }
    // (b) Tangential slide 8 mm above the plane: nothing.
    {
        const std::vector<Vec3> X0 = {{0.1f, 0.1f, 0.008f}, {0.12f, 0.1f, 0.008f}, {0.1f, 0.12f, 0.008f}};
        std::vector<Vec3> X1 = X0;
        for (Vec3& p : X1) p.x += 0.05f;
        const SweptResult s = sweptClearance(body, active, B, B, cloth, X0, X1);
        CLO3D_CHECK(s.vfCross == 0 && s.vfIndeterminate == 0 && s.fvCross == 0 && s.eeCross == 0 && s.eeIndeterminate == 0);
    }
    // (c) Body triangle moving up through a static small cloth triangle that lies inside it: the body sweeps through
    //     the cloth's vertices (vf, moving face).
    {
        const std::vector<Vec3> X = {{0.1f, 0.1f, 0.0f}, {0.12f, 0.1f, 0.0f}, {0.1f, 0.12f, 0.0f}};
        std::vector<Vec3> B0 = B, B1 = B;
        for (Vec3& p : B0) p.z = -0.01f;
        for (Vec3& p : B1) p.z = 0.02f;
        const SweptResult s = sweptClearance(body, active, B0, B1, cloth, X, X);
        CLO3D_CHECK(s.vfCross == 3);
    }
    // (d) Body vertex (a spike) moving through a static cloth triangle (fv) and edge / edge.
    {
        const std::vector<std::array<uint32_t, 3>> spikeT = {{0, 1, 2}};
        EdgeTopology spike;
        spike.build(spikeT);
        // Thin body triangle whose apex 2 passes through the cloth triangle's interior; its edges then cross the cloth
        // triangle's... no: the cloth triangle is large, the spike small and inside it, so only fv.
        const std::vector<Vec3> S0 = {{0.30f, 0.30f, -0.05f}, {0.31f, 0.30f, -0.05f}, {0.30f, 0.30f, -0.01f}};
        std::vector<Vec3> S1 = S0;
        for (Vec3& p : S1) p.z += 0.03f;   // apex ends at z = +0.02
        const std::vector<Vec3> X = {{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
        const SweptResult s = sweptClearance(spike, active, S0, S1, cloth, X, X);
        CLO3D_CHECK(s.fvCross == 1 && s.clothTrianglesPierced == 1 && s.vfCross == 0);
        // Edge / edge: cloth edge along x at z = 0.01 moving to z = -0.01 across a body edge along y at z = 0.
        const std::vector<std::array<uint32_t, 3>> one = {{0, 1, 2}};
        EdgeTopology ce, be;
        ce.build(one); be.build(one);
        const std::vector<Vec3> C0 = {{-0.1f, 0.0f, 0.01f}, {0.1f, 0.0f, 0.01f}, {0.0f, 0.5f, 0.3f}};
        std::vector<Vec3> C1 = C0;
        C1[0].z = C1[1].z = -0.01f;
        const std::vector<Vec3> E = {{0.0f, -0.1f, 0.0f}, {0.0f, 0.1f, 0.0f}, {-0.6f, 0.6f, -0.3f}};
        const SweptResult e = sweptClearance(be, active, E, E, ce, C0, C1);
        CLO3D_CHECK(e.eeCross >= 1 && e.clothEdgesCrossing >= 1);
    }
    // (e) Tunnelling: a vertex passing through a 2 mm slab (two faces) within one interval, outside at both ends.
    {
        std::vector<std::array<uint32_t, 3>> st = {{0, 1, 2}, {3, 5, 4}};
        EdgeTopology slab;
        slab.build(st);
        const std::vector<Vec3> S = {{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}, {-1, -1, -0.002f}, {1, -1, -0.002f}, {0, 1, -0.002f}};
        const std::vector<char> both = {1, 1};
        const std::vector<Vec3> X0 = {{0.1f, 0.1f, 0.01f}, {5.0f, 5.0f, 1.0f}, {5.1f, 5.0f, 1.0f}};
        std::vector<Vec3> X1 = X0;
        X1[0].z = -0.012f;
        const std::vector<float> sd0 = {0.01f, 1.0f, 1.0f}, sd1 = {0.01f, 1.0f, 1.0f};
        const SweptResult s = sweptClearance(slab, both, S, S, cloth, X0, X1, &sd0, &sd1);
        CLO3D_CHECK(s.vfCross == 2 && s.clothVerticesCrossing == 1 && s.clothVerticesTunnelling == 1);
    }
    std::printf("METRIC surface_clearance_swept ok=1\n");
}

int main() {
    testPredicates();
    testDiscrete();
    testSwept();
    std::printf("test_surface_clearance: all checks passed\n");
    return 0;
}
