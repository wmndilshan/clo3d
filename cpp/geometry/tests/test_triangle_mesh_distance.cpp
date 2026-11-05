// Tests for TriangleDistance.h / TriangleMeshDistance.h (Phase 7 milestone M0, design:
// audit/phase7_internal_blockers/mesh_body_collision_design.md). Every expected value comes from an INDEPENDENT oracle
// (a different algorithm) or from an analytic formula, never from the code under test:
//   * closest point on a triangle      vs  min(plane projection if inside, 3 clamped segment projections)
//   * BVH query                        vs  brute force over all triangles
//   * sign of the signed distance      vs  exact inside tests (convex: all face planes; L-prism: analytic polygon test)
// plus negative controls (open / inconsistent / flipped meshes must disable or invert the sign).
#include "../TriangleMeshDistance.h"
#include "../ObjImporter.h"
#include "../Triangulation.h"
#include "core/TestCheck.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <sstream>
#include <vector>

using namespace clo3d;

// ---------------------------------------------------------------- independent oracle
static DVec3 oracleClosest(const DVec3& p, const DVec3& a, const DVec3& b, const DVec3& c) {
    auto seg = [&](const DVec3& s0, const DVec3& s1) { DVec3 d = s1 - s0; double L = glm::dot(d, d);
        double t = L > 0 ? glm::clamp(glm::dot(p - s0, d) / L, 0.0, 1.0) : 0.0; return s0 + t * d; };
    DVec3 best = seg(a, b); double bd = glm::dot(p - best, p - best);
    for (DVec3 q : {seg(b, c), seg(c, a)}) { double d = glm::dot(p - q, p - q); if (d < bd) { bd = d; best = q; } }
    DVec3 n = glm::cross(b - a, c - a); double nn = glm::dot(n, n);
    // A triangle has a plane only if it is not degenerate; same definition as the code under test (sin(angle) > 1e-10),
    // otherwise the projection uses a rounding-noise normal (measured: 5.5% wrong oracle answers on collinear input).
    if (nn > 1e-20 * glm::dot(b - a, b - a) * glm::dot(c - a, c - a)) {   // plane projection, inside test via barycentric coordinates solved from the 2x2 normal equations
        DVec3 q = p - n * (glm::dot(p - a, n) / nn);
        DVec3 v0 = b - a, v1 = c - a, v2 = q - a;
        double d00 = glm::dot(v0, v0), d01 = glm::dot(v0, v1), d11 = glm::dot(v1, v1), d20 = glm::dot(v2, v0), d21 = glm::dot(v2, v1);
        double den = d00 * d11 - d01 * d01;
        if (den > 0) { double v = (d11 * d20 - d01 * d21) / den, w = (d00 * d21 - d01 * d20) / den;
            if (v >= 0 && w >= 0 && v + w <= 1) { double d = glm::dot(p - q, p - q); if (d < bd) { bd = d; best = q; } } }
    }
    return best;
}

// ---------------------------------------------------------------- test meshes
struct M { std::vector<Vec3> v; std::vector<uint32_t> f; };
static M icosphere(int levels, float R) {
    const float t = (1.0f + std::sqrt(5.0f)) / 2.0f;
    M m; m.v = {{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
    m.f = {0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11, 1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8, 3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9, 4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1};
    for (auto& v : m.v) v = glm::normalize(v) * R;
    for (int l = 0; l < levels; ++l) {
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> mid; std::vector<uint32_t> nf;
        auto mp = [&](uint32_t a, uint32_t b) { auto k = std::make_pair(std::min(a, b), std::max(a, b)); auto it = mid.find(k); if (it != mid.end()) return it->second;
            m.v.push_back(glm::normalize(m.v[a] + m.v[b]) * R); return mid[k] = (uint32_t)m.v.size() - 1; };
        for (size_t i = 0; i < m.f.size(); i += 3) { uint32_t a = m.f[i], b = m.f[i + 1], c = m.f[i + 2], ab = mp(a, b), bc = mp(b, c), ca = mp(c, a);
            nf.insert(nf.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca}); }
        m.f.swap(nf);
    }
    return m;
}
static M box(float hx, float hy, float hz) {   // outward-wound, 2 triangles per face
    M m; m.v = {{-hx,-hy,-hz},{hx,-hy,-hz},{hx,hy,-hz},{-hx,hy,-hz},{-hx,-hy,hz},{hx,-hy,hz},{hx,hy,hz},{-hx,hy,hz}};
    m.f = {0,2,1, 0,3,2, 4,5,6, 4,6,7, 0,1,5, 0,5,4, 2,3,7, 2,7,6, 0,4,7, 0,7,3, 1,2,6, 1,6,5}; return m;
}
// L-shaped prism (non-convex): polygon in XY, extruded along Z in [0, H].
static const std::vector<Vec2> kL = {{0,0},{2,0},{2,1},{1,1},{1,2},{0,2}};
static bool insideL(const DVec3& p, double H) {
    if (p.z <= 0 || p.z >= H) return false;
    bool a = p.x > 0 && p.x < 2 && p.y > 0 && p.y < 1, b = p.x > 0 && p.x < 1 && p.y > 0 && p.y < 2; return a || b;
}
static M lprism(float H) {
    M m; size_t n = kL.size();
    for (auto& q : kL) m.v.push_back({q.x, q.y, 0});
    for (auto& q : kL) m.v.push_back({q.x, q.y, H});
    auto cap = Triangulation::earClipIndices(kL);   // polygon is CCW seen from +Z
    for (size_t i = 0; i < cap.size(); i += 3) {
        m.f.insert(m.f.end(), {cap[i], cap[i + 2], cap[i + 1]});                                          // bottom faces -Z
        m.f.insert(m.f.end(), {(uint32_t)(cap[i] + n), (uint32_t)(cap[i + 1] + n), (uint32_t)(cap[i + 2] + n)}); // top faces +Z
    }
    for (uint32_t i = 0; i < n; ++i) { uint32_t j = (i + 1) % n; m.f.insert(m.f.end(), {i, j, (uint32_t)(j + n), i, (uint32_t)(j + n), (uint32_t)(i + n)}); }
    return m;
}
static bool insideConvex(const M& m, const DVec3& p) {
    for (size_t i = 0; i < m.f.size(); i += 3) { DVec3 a(m.v[m.f[i]]), b(m.v[m.f[i + 1]]), c(m.v[m.f[i + 2]]);
        if (glm::dot(p - a, glm::cross(b - a, c - a)) > 0) return false; }
    return true;
}

static bool insideConvexFlipped(const M& m, const DVec3& p) {   // geometric inside test for an INWARD-wound convex mesh
    for (size_t i = 0; i < m.f.size(); i += 3) { DVec3 a(m.v[m.f[i]]), b(m.v[m.f[i + 1]]), c(m.v[m.f[i + 2]]);
        if (glm::dot(p - a, glm::cross(b - a, c - a)) < 0) return false; }
    return true;
}

// ---------------------------------------------------------------- tests
static void test_closest_point_vs_oracle() {
    std::mt19937_64 rng(12345); std::uniform_real_distribution<double> U(-1, 1);
    int hits[7] = {0}; size_t n = 0; double worst = 0;
    for (int it = 0; it < 200000; ++it) {
        double scale = std::pow(10.0, -4 + 5 * (U(rng) * 0.5 + 0.5));   // 1e-4 .. 10 m
        DVec3 a(U(rng), U(rng), U(rng)), b(U(rng), U(rng), U(rng)), c(U(rng), U(rng), U(rng));
        if (it % 10 == 1) c = a + (b - a) * (0.5 + 0.5 * U(rng)) + DVec3(1e-9 * U(rng));   // near-collinear sliver
        if (it % 10 == 2) c = a + (b - a) * (0.3 + 0.2 * U(rng));                          // exactly collinear (degenerate)
        if (it % 50 == 3) b = a;                                                            // coincident vertices
        a *= scale; b *= scale; c *= scale; DVec3 p = DVec3(U(rng), U(rng), U(rng)) * (2.0 * scale);
        TriangleClosestPoint cp = closestPointOnTriangle(p, a, b, c);
        DVec3 o = oracleClosest(p, a, b, c);
        double L = std::max({glm::length(b - a), glm::length(c - b), glm::length(a - c), glm::length(p - a)});
        double err = glm::length(cp.point - o) / L; worst = std::max(worst, err);
        CLO3D_CHECK(err <= 1e-9 && "closest point must equal the independent oracle (unique for a convex set)");
        DVec3 rec = cp.barycentric.x * a + cp.barycentric.y * b + cp.barycentric.z * c;
        CLO3D_CHECK(glm::length(rec - cp.point) <= 1e-9 * L && "barycentric coordinates must reproduce the point");
        CLO3D_CHECK(std::fabs(cp.barycentric.x + cp.barycentric.y + cp.barycentric.z - 1.0) <= 1e-12);
        if (it % 10 == 2) {   // exactly collinear, C between A and B: ground truth is the distance to SEGMENT AB (third method)
            DVec3 ab = b - a; double t = glm::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0, 1.0);
            CLO3D_CHECK(std::fabs(std::sqrt(cp.distanceSquared) - glm::length(p - (a + t * ab))) <= 1e-9 * L && "collinear: must equal point-to-segment distance");
        }
        hits[(int)cp.feature]++; ++n;
    }
    for (int k = 0; k < 7; ++k) CLO3D_CHECK(hits[k] > 100 && "every Voronoi region (3 vertices, 3 edges, face) must be exercised");
    std::printf("[PASS] closest point vs oracle: %zu cases, worst relative error %.3e, region hits V %d/%d/%d E %d/%d/%d F %d\n",
                n, worst, hits[0], hits[1], hits[2], hits[3], hits[4], hits[5], hits[6]);
}

static void bvhVsBrute(const char* name, const M& m, int queries, double maxPruneFraction) {
    TriangleMeshDistance d; CLO3D_CHECK(d.build(m.v, m.f));
    DVec3 lo(m.v[0]), hi(m.v[0]); for (auto& v : m.v) { lo = glm::min(lo, DVec3(v)); hi = glm::max(hi, DVec3(v)); }
    // Query points are generated in FLOAT arithmetic only. A double->float->double round trip of a computed value
    // (Vec3 p(doubleExpr), later DVec3(p)) was observed to be partially folded away (x, y lanes left unrounded) by the
    // GCC 12.2 -O2 SLP vectorizer, so the two calls below could see different points
    // (audit/phase7_internal_blockers/src/check_partial_rounding.cpp). The code under test only widens float->double (exact).
    const Vec3 cf(0.5 * (lo + hi)), ef(0.75 * (hi - lo));
    std::mt19937_64 rng(777); std::uniform_real_distribution<float> U(-1.0f, 1.0f);
    double tested = 0, testedNear = 0; int nNear = 0;
    for (int i = 0; i < queries; ++i) {
        const Vec3 p = cf + Vec3(U(rng), U(rng), U(rng)) * ef;
        MeshDistanceQuery a = d.query(p), b = d.queryBruteForce(p);
        CLO3D_CHECK(a.found && b.found);
        CLO3D_CHECK(std::fabs(a.distance - b.distance) <= 1e-12 * (1.0 + b.distance) && "BVH distance must equal brute force");
        tested += a.trianglesTested;
        // near-surface queries (contact regime, float arithmetic): closest point of a random vertex, pushed out 1 cm radially
        const Vec3 vtx = m.v[(size_t)(i * 7919) % m.v.size()];
        const Vec3 pn = vtx + 0.01f * (vtx - cf) / std::max(glm::length(vtx - cf), 1e-6f);
        MeshDistanceQuery an = d.query(pn, 0.05); testedNear += an.trianglesTested; ++nNear;
        // bounded query must agree with the unbounded one
        MeshDistanceQuery bq = d.query(p, b.distance * 0.999), bq2 = d.query(p, b.distance * 1.001 + 1e-12);
        CLO3D_CHECK(!bq.found && "nothing may be reported beyond maxDistance");
        CLO3D_CHECK(bq2.found && std::fabs(bq2.distance - b.distance) <= 1e-12 * (1.0 + b.distance));
    }
    double frac = testedNear / nNear / d.triangleCount();
    CLO3D_CHECK(frac <= maxPruneFraction && "near-surface queries must be pruned (brute force tests 100% of triangles)");
    std::printf("[PASS] BVH == brute force on %s: %d queries, %zu tris; mean triangles tested: all %.1f, near-surface %.1f (%.2f%%)\n",
                name, queries, d.triangleCount(), tested / queries, testedNear / nNear, 100 * frac);
}

static void signCheck(const char* name, const M& m, bool (*inside)(const M&, const DVec3&), int queries, bool expectInverted = false) {
    TriangleMeshDistance d; CLO3D_CHECK(d.build(m.v, m.f)); CLO3D_CHECK(d.signedQueriesSupported());
    DVec3 lo(m.v[0]), hi(m.v[0]); for (auto& v : m.v) { lo = glm::min(lo, DVec3(v)); hi = glm::max(hi, DVec3(v)); }
    const Vec3 cf(0.5 * (lo + hi)), ef(0.7 * (hi - lo));   // float-only point generation (see bvhVsBrute)
    std::mt19937_64 rng(4242); std::uniform_real_distribution<float> U(-1.0f, 1.0f);
    int checked = 0, agree = 0;
    for (int i = 0; i < queries; ++i) {
        // half uniform in the box, half within 1e-3 m of a mesh vertex or edge midpoint (where vertex/edge
        // pseudo-normals decide the sign)
        Vec3 p = cf + Vec3(U(rng), U(rng), U(rng)) * ef;
        if (i & 1) { size_t t = (size_t)(i * 7919) % (m.f.size() / 3); const Vec3 a = m.v[m.f[3 * t]], b = m.v[m.f[3 * t + 1]];
                     p = ((i & 2) ? a : 0.5f * (a + b)) + Vec3(U(rng), U(rng), U(rng)) * 1e-3f; }
        MeshDistanceQuery q = d.query(p); CLO3D_CHECK(q.hasSign);
        if (q.distance < 1e-6) continue;   // sign is undefined on the surface; float input rounding ~1e-7 m
        bool in = inside(m, DVec3(p)); ++checked;
        if ((q.signedDistance < 0) == (in != expectInverted)) ++agree;
    }
    CLO3D_CHECK(agree == checked && "signed distance must agree with the exact inside test for every point off the surface");
    std::printf("[PASS] sign %s: %d/%d points agree with the exact inside oracle%s\n", name, agree, checked, expectInverted ? " (INVERTED as expected)" : "");
}
static bool insideLAdapter(const M&, const DVec3& p) { return insideL(p, 1.5); }

static void test_topology_gating() {
    M s = icosphere(2, 1.0f);
    { M o = s; o.f.resize(o.f.size() - 3); TriangleMeshDistance d; d.build(o.v, o.f);
      CLO3D_CHECK(!d.signedQueriesSupported() && !d.query(Vec3(0)).hasSign && "open mesh: sign must be disabled"); }
    { M o = s; std::swap(o.f[0], o.f[1]); TriangleMeshDistance d; d.build(o.v, o.f);
      CLO3D_CHECK(d.report().inconsistentEdges > 0 && !d.signedQueriesSupported() && "one flipped triangle: sign must be disabled"); }
    { M o = s; o.f.push_back(o.f[0]); o.f.push_back(o.f[1]); o.f.push_back(o.f[2]); TriangleMeshDistance d; d.build(o.v, o.f);
      CLO3D_CHECK(d.report().nonManifoldEdges > 0 && !d.signedQueriesSupported() && "duplicated triangle: non-manifold, sign disabled"); }
    { M o = s; o.v.push_back(o.v[o.f[0]]); o.v.push_back(o.v[o.f[0]]); uint32_t k = (uint32_t)o.v.size();
      o.f.insert(o.f.end(), {o.f[0], k - 2, k - 1});   // zero-area triangle hanging off a vertex
      TriangleMeshDistance d; d.build(o.v, o.f); CLO3D_CHECK(d.degenerateTrianglesExcluded() == 1); }
    std::printf("[PASS] topology gating: open / inconsistent / non-manifold meshes disable the sign; degenerate triangle excluded\n");
}

static void test_scale_invariance() {   // the D5 defect class: small triangles must not be skipped
    M a = icosphere(2, 1.0f), b = a; for (auto& v : b.v) v *= 1e-3f;
    TriangleMeshDistance da, db; da.build(a.v, a.f); db.build(b.v, b.f);
    CLO3D_CHECK(db.degenerateTrianglesExcluded() == 0 && "mm-scale triangles must not be treated as degenerate");
    std::mt19937_64 rng(9); std::uniform_real_distribution<float> U(-1.5f, 1.5f);
    for (int i = 0; i < 2000; ++i) { const Vec3 p(U(rng), U(rng), U(rng));
        MeshDistanceQuery qa = da.query(p), qb = db.query(p * 1e-3f);
        // Bound from float storage: every coordinate of the 1 mm mesh and point is (x * 1e-3f) rounded to float, i.e.
        // perturbed by <= 2^-24 relative; a distance can move by at most the coordinate perturbation, so the bound is
        // absolute in the coordinate magnitude (|p| + R), not relative to the (possibly tiny) distance itself.
        const double coordBound = 4.0 * std::ldexp(1.0, -24) * 1e-3 * (glm::length(DVec3(p)) + 1.0);
        if (!(std::fabs(qb.distance - 1e-3 * qa.distance) <= coordBound))
            std::fprintf(stderr, "scale mismatch: d1m*1e-3=%.17g d1mm=%.17g diff=%.3e bound=%.3e\n", 1e-3 * qa.distance, qb.distance, std::fabs(qb.distance - 1e-3 * qa.distance), coordBound);
        CLO3D_CHECK(std::fabs(qb.distance - 1e-3 * qa.distance) <= coordBound);
        CLO3D_CHECK(qa.signedDistance * qb.signedDistance >= 0 || qa.distance < 1e-6); }
    std::printf("[PASS] scale invariance 1 m vs 1 mm sphere: distances scale by 1e-3, signs equal\n");
}

// 16x16 UV ellipsoid with a duplicated seam column and per-vertex poles (the layout HumanBody used when this test was
// written; HumanBody now builds a six-ellipsoid mannequin, so the importer-weld test owns its fixture).
static GarmentMesh uvEllipsoid16(float rx, float ry, float rz) {
    GarmentMesh mesh;
    const int slices = 16, stacks = 16;
    for (int i = 0; i <= stacks; ++i) {
        const float phi = 3.14159265f * static_cast<float>(i) / stacks;
        for (int j = 0; j <= slices; ++j) {
            const float theta = 2.0f * 3.14159265f * static_cast<float>(j) / slices;
            mesh.vertices.emplace_back(rx * std::cos(theta) * std::sin(phi), ry * std::cos(phi), rz * std::sin(theta) * std::sin(phi));
        }
    }
    for (int i = 0; i < stacks; ++i)
        for (int j = 0; j < slices; ++j) {
            const uint32_t a = static_cast<uint32_t>(i * (slices + 1) + j), b = a + static_cast<uint32_t>(slices + 1);
            mesh.indices.insert(mesh.indices.end(), {a, b, a + 1, b, b + 1, a + 1});
        }
    return mesh;
}

static void test_humanbody_weld() {
    const float rr = 0.95f / (2.0f * 3.14159f);
    GarmentMesh body = uvEllipsoid16(rr, 1.75f / 2.0f, rr);
    std::ostringstream os; for (auto& v : body.vertices) os << "v " << v.x << ' ' << v.y << ' ' << v.z << '\n';
    for (size_t i = 0; i < body.indices.size(); i += 3) os << "f " << body.indices[i] + 1 << ' ' << body.indices[i + 1] + 1 << ' ' << body.indices[i + 2] + 1 << '\n';
    ObjImportOptions o; o.unitScale = 1.0; o.upAxis = UpAxis::Y;
    ObjImportResult raw = importObjFromString(os.str(), o);
    CLO3D_CHECK(raw.ok && !raw.report.closed() && "unwelded UV-sphere has a seam column and pole fans: open");
    o.weldTolerance = 1e-5; ObjImportResult w = importObjFromString(os.str(), o);
    // 16x16 UV sphere: (stacks-1)*slices + 2 poles = 242 vertices; 2*16*16 - 2*16 pole-collapsed = 480 triangles.
    CLO3D_CHECK(w.ok && w.report.vertices == 242 && w.report.triangles == 480 && w.collapsedTrianglesRemoved == 32);
    CLO3D_CHECK(w.report.closed() && w.report.consistentlyOriented() && w.report.components == 1);
    double r = 0.95 / (2.0 * 3.14159), ell = 4.0 / 3.0 * 3.14159265 * r * r * (1.75 / 2);
    CLO3D_CHECK(std::fabs(std::fabs(w.report.signedVolume) / ell - 1.0) < 0.05 && "inscribed polyhedron volume within 5% of the ellipsoid");
    std::printf("[PASS] HumanBody import+weld: %zu V, %zu T, closed, consistently oriented, signed volume %.5f m^3 (ellipsoid %.5f)\n",
                w.report.vertices, w.report.triangles, w.report.signedVolume, ell);
}

int main() {
    test_closest_point_vs_oracle();
    bvhVsBrute("icosphere L4", icosphere(4, 0.3f), 5000, 0.05);
    bvhVsBrute("box", box(0.4f, 0.2f, 0.1f), 5000, 1.0);   // 12 triangles: pruning not meaningful, equality still checked
    bvhVsBrute("L-prism", lprism(1.5f), 5000, 1.0);
    signCheck("icosphere L3 (convex)", icosphere(3, 0.5f), insideConvex, 20000);
    signCheck("box (convex)", box(0.4f, 0.2f, 0.1f), insideConvex, 20000);
    { M L = lprism(1.5f); TriangleMeshDistance d; d.build(L.v, L.f);
      CLO3D_CHECK(std::fabs(d.report().signedVolume - 3.0 * 1.5) < 1e-5 && "L-prism outward winding: volume = area 3 x height 1.5");
      signCheck("L-prism (non-convex)", L, insideLAdapter, 20000); }
    { M f = icosphere(3, 0.5f); for (size_t i = 0; i < f.f.size(); i += 3) std::swap(f.f[i + 1], f.f[i + 2]);
      signCheck("icosphere flipped winding [negative control]", f, insideConvexFlipped, 4000, true); }
    test_topology_gating();
    test_scale_invariance();
    test_humanbody_weld();
    std::printf("ALL TRIANGLE MESH DISTANCE TESTS PASSED\n");
    return 0;
}
