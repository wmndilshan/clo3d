// Adversarial tests for ear-clipping triangulation (Triangulation.h).
// No external test framework is vendored in this repo yet, so this is a
// plain CLO3D_CHECK()-based executable, registered with CTest below. It is the
// first real C++ test in the repository (audit/01_repository_inventory.md
// found zero C++ test files existed before Phase 27).
#include "../Triangulation.h"
#include "core/TestCheck.h"
#include <cmath>
#include <cstdio>
#include <set>

using namespace clo3d;

static float triangleArea(const Vec2& a, const Vec2& b, const Vec2& c) {
    return 0.5f * std::fabs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y));
}

static bool pointInTriangleStrict(const Vec2& p, const Vec2& a, const Vec2& b, const Vec2& c) {
    // Strict interior test (no epsilon) used to check triangles don't
    // contain OTHER polygon vertices, which would indicate an invalid ear.
    float d1 = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
    float d2 = (c.x - b.x) * (p.y - b.y) - (c.y - b.y) * (p.x - b.x);
    float d3 = (a.x - c.x) * (p.y - c.y) - (a.y - c.y) * (p.x - c.x);
    bool hasNeg = (d1 < -1e-6f) || (d2 < -1e-6f) || (d3 < -1e-6f);
    bool hasPos = (d1 > 1e-6f) || (d2 > 1e-6f) || (d3 > 1e-6f);
    return !(hasNeg && hasPos);
}

static void checkTriangulation(const std::vector<Vec2>& poly, float expectedArea, const char* name) {
    Polygon2D p; p.points = poly;
    auto tris = Triangulation::earClipIndices(poly);
    size_t n = poly.size();
    CLO3D_CHECK(tris.size() == (n - 2) * 3 && "ear clipping must produce exactly n-2 triangles");

    float sumArea = 0.0f;
    for (size_t i = 0; i < tris.size(); i += 3) {
        Vec2 a = poly[tris[i]], b = poly[tris[i + 1]], c = poly[tris[i + 2]];
        float area = triangleArea(a, b, c);
        CLO3D_CHECK(area > 1e-8f && "no zero-area (degenerate/inverted) triangle");
        sumArea += area;
    }
    CLO3D_CHECK(std::fabs(sumArea - expectedArea) < 1e-3f && "triangle areas must sum to polygon area (area conservation)");

    // No triangle should strictly contain another polygon vertex not its own.
    for (size_t i = 0; i < tris.size(); i += 3) {
        Vec2 a = poly[tris[i]], b = poly[tris[i + 1]], c = poly[tris[i + 2]];
        for (size_t k = 0; k < n; ++k) {
            if (k == tris[i] || k == tris[i + 1] || k == tris[i + 2]) continue;
            CLO3D_CHECK(!pointInTriangleStrict(poly[k], a, b, c) &&
                   "triangle must not contain another polygon vertex (invalid ear)");
        }
    }

    // Boundary preservation: every original vertex index must appear in
    // the output at least once.
    std::set<uint32_t> usedIndices(tris.begin(), tris.end());
    CLO3D_CHECK(usedIndices.size() == n && "every polygon vertex must appear in the triangulation");

    std::printf("PASS: %s (area=%.4f, triangles=%zu)\n", name, sumArea, tris.size() / 3);
}

int main() {
    // 1. Convex square, area = 4.
    checkTriangulation({Vec2(0,0), Vec2(2,0), Vec2(2,2), Vec2(0,2)}, 4.0f, "convex_square");

    // 2. Concave L-shape (the exact case fan triangulation gets wrong):
    // R1=[0,2]x[0,1] union R2=[0,1]x[0,2] as one polygon, area = 3.
    checkTriangulation(
        {Vec2(0,0), Vec2(2,0), Vec2(2,1), Vec2(1,1), Vec2(1,2), Vec2(0,2)},
        3.0f, "concave_L_shape");

    // 3. Deep concave "comb"/star-like shape, area computed via shoelace
    // independently below (not via the triangulator) as the golden value.
    std::vector<Vec2> comb = {
        Vec2(0,0), Vec2(1,0), Vec2(1,3), Vec2(2,3), Vec2(2,0),
        Vec2(3,0), Vec2(3,4), Vec2(0,4)
    };
    float shoelace = 0.0f;
    for (size_t i = 0; i < comb.size(); ++i) {
        size_t j = (i + 1) % comb.size();
        shoelace += comb[i].x * comb[j].y - comb[j].x * comb[i].y;
    }
    shoelace = std::fabs(shoelace) * 0.5f;
    checkTriangulation(comb, shoelace, "concave_comb_shape");

    // 4. Fan triangulation would fail this: a narrow concave notch near
    // vertex 0 (simulating a garment neckline cut). Vertex 0 is reflex.
    checkTriangulation(
        {Vec2(1,0.1f), Vec2(2,0), Vec2(4,0), Vec2(4,2), Vec2(0,2), Vec2(0,0)},
        7.9f, "reflex_vertex_near_origin");

    std::printf("All triangulation adversarial tests PASSED.\n");
    return 0;
}
