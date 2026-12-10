#pragma once
// Cloth-to-body SURFACE clearance diagnostics (read-only; 2026-11-23,
// docs/engineering/COLLISION_OFFSET_AND_SURFACE_CLEARANCE_VALIDATION.md).
//
// Nothing here is used by a solver, a production metric or the desktop app. Every function reads positions and the body
// collider's query geometry and returns counts; no position, velocity or collider state is changed.
//
// What the production penetration metric measures (MotionClothHarness.h): for each free cloth PARTICLE, the sign of its
// distance to the nearest point of the runtime (overlap-culled) collision surface, the sign taken from the interpolated
// vertex normal there. It says nothing about the interior of a cloth triangle or edge. This header adds:
//
//  1. Point samples (SAMPLED clearance, not proof): vertices, edge midpoints, triangle centroids and three interior points
//     per triangle, each with the same closest-point query as the metric, plus an independent inside test by the
//     winding number of the full (unculled) body proxy (DeformableBodyCollider::insideBody) for samples near the surface.
//  2. Exact discrete intersection at one instant: every cloth edge against the active (non-culled) body triangles, and
//     every body edge of the active surface against the cloth triangles. Two non-coplanar triangles intersect iff an edge
//     of one crosses the other, so (1 edge set) + (2 edge set) decides cloth-triangle / body-triangle intersection.
//     Signs come from orient3d with Shewchuk's static error bound: a sign is returned only when it is certain for the
//     float input coordinates; otherwise the test reports INDETERMINATE (touching, coplanar, through an edge or vertex,
//     or simply too close to call). There is no adaptive exact stage: indeterminate results are counted, never guessed.
//  3. Continuous (swept) tests over one interval with LINEAR motion of every vertex: cloth vertex vs body triangle,
//     body vertex vs cloth triangle, cloth edge vs body edge (coplanarity cubic, roots in [0, 1], proximity check at each
//     root). Within a frame the body proxy is exactly linear between substep poses (setInterpolation lerps the same two
//     poses), so over a substep interval the body motion is exact; the cloth path between two substep states is not
//     known to the solver and is taken as a straight line. Floating point with explicit tolerances (not certified);
//     near-degenerate roots are reported INDETERMINATE.
//
// Limitations stated in the report: the body proxy is the skinned SMPL mesh, which folds (inverted / collapsing
// triangles) in deep flexion, so "crossing the surface" there need not mean "inside tissue"; seams are open gaps between
// sewn panels, not triangles; sampled clearance can miss an intersection between samples; the swept test assumes straight
// paths.
#include "../scene/DeformableBodyCollider.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

namespace clo3d::clearance {

using D3 = glm::dvec3;

enum class Hit : uint8_t { None = 0, Cross = 1, Indeterminate = 2 };

// Certified sign of det[a - d, b - d, c - d]: +1 / -1 when the floating-point value exceeds Shewchuk's static error
// bound (o3derrboundA = (7 + 56 eps) eps x permanent, eps = 2^-53; J. R. Shewchuk, "Adaptive Precision Floating-Point
// Arithmetic and Fast Robust Geometric Predicates", 1997), else 0 (zero OR uncertain: the caller cannot tell which).
// Inputs are float coordinates widened to double, so they are exact doubles as the bound requires.
inline int orient3d(const D3& a, const D3& b, const D3& c, const D3& d) {
    const double adx = a.x - d.x, bdx = b.x - d.x, cdx = c.x - d.x;
    const double ady = a.y - d.y, bdy = b.y - d.y, cdy = c.y - d.y;
    const double adz = a.z - d.z, bdz = b.z - d.z, cdz = c.z - d.z;
    const double bdxcdy = bdx * cdy, cdxbdy = cdx * bdy, cdxady = cdx * ady, adxcdy = adx * cdy, adxbdy = adx * bdy, bdxady = bdx * ady;
    const double det = adz * (bdxcdy - cdxbdy) + bdz * (cdxady - adxcdy) + cdz * (adxbdy - bdxady);
    const double perm = (std::abs(bdxcdy) + std::abs(cdxbdy)) * std::abs(adz) + (std::abs(cdxady) + std::abs(adxcdy)) * std::abs(bdz) +
                        (std::abs(adxbdy) + std::abs(bdxady)) * std::abs(cdz);
    constexpr double eps = 1.1102230246251565e-16;
    const double bound = (7.0 + 56.0 * eps) * eps * perm;
    if (det > bound) return 1;
    if (-det > bound) return -1;
    return 0;
}

// Segment pq against triangle abc. Cross: the open segment passes through the open triangle (certain). None: certainly no
// common point. Indeterminate: an endpoint on the plane, the segment through an edge or vertex, coplanar, degenerate
// triangle, or a sign that could not be certified.
inline Hit segmentTriangle(const D3& p, const D3& q, const D3& a, const D3& b, const D3& c) {
    const int sp = orient3d(a, b, c, p), sq = orient3d(a, b, c, q);
    if (sp != 0 && sp == sq) return Hit::None;
    const int s1 = orient3d(p, q, a, b), s2 = orient3d(p, q, b, c), s3 = orient3d(p, q, c, a);
    if ((s1 > 0 || s2 > 0 || s3 > 0) && (s1 < 0 || s2 < 0 || s3 < 0)) return Hit::None;   // the line misses the triangle
    if (sp != 0 && sq != 0 && s1 != 0 && s2 != 0 && s3 != 0) return Hit::Cross;
    return Hit::Indeterminate;
}

// Triangle t against triangle u (no shared vertices). Non-coplanar triangles intersect iff an edge of one crosses the other.
inline Hit triangleTriangle(const D3 t[3], const D3 u[3]) {
    Hit h = Hit::None;
    for (int k = 0; k < 3; ++k) {
        const Hit e = segmentTriangle(t[k], t[(k + 1) % 3], u[0], u[1], u[2]);
        if (e == Hit::Cross) return Hit::Cross;
        if (e == Hit::Indeterminate) h = Hit::Indeterminate;
    }
    for (int k = 0; k < 3; ++k) {
        const Hit e = segmentTriangle(u[k], u[(k + 1) % 3], t[0], t[1], t[2]);
        if (e == Hit::Cross) return Hit::Cross;
        if (e == Hit::Indeterminate) h = Hit::Indeterminate;
    }
    return h;
}

// ---- Uniform hash grid (candidate generation only; every candidate goes through an exact or swept test) ----------------
class Grid {
public:
    explicit Grid(float cell = 0.02f) : cell_(cell) {}
    void clear() { cells_.clear(); }
    void insert(uint32_t id, const Vec3& lo, const Vec3& hi) {
        const auto a = key3(lo), b = key3(hi);
        for (int64_t x = a[0]; x <= b[0]; ++x)
            for (int64_t y = a[1]; y <= b[1]; ++y)
                for (int64_t z = a[2]; z <= b[2]; ++z) cells_[pack(x, y, z)].push_back(id);
    }
    // Ids whose boxes share a cell with [lo, hi], each once (stamp: one entry per id, any values; `epoch` must be new).
    void query(const Vec3& lo, const Vec3& hi, std::vector<uint32_t>& stamp, uint32_t epoch, std::vector<uint32_t>& out) const {
        out.clear();
        const auto a = key3(lo), b = key3(hi);
        for (int64_t x = a[0]; x <= b[0]; ++x)
            for (int64_t y = a[1]; y <= b[1]; ++y)
                for (int64_t z = a[2]; z <= b[2]; ++z) {
                    const auto it = cells_.find(pack(x, y, z));
                    if (it == cells_.end()) continue;
                    for (uint32_t id : it->second)
                        if (stamp[id] != epoch) { stamp[id] = epoch; out.push_back(id); }
                }
    }
    size_t cellCount() const { return cells_.size(); }
    size_t entryCount() const { size_t n = 0; for (const auto& [k, v] : cells_) n += v.size(); return n; }

private:
    std::array<int64_t, 3> key3(const Vec3& p) const {
        return {static_cast<int64_t>(std::floor(p.x / cell_)), static_cast<int64_t>(std::floor(p.y / cell_)), static_cast<int64_t>(std::floor(p.z / cell_))};
    }
    static uint64_t pack(int64_t x, int64_t y, int64_t z) {
        const uint64_t m = (1ull << 21) - 1;
        return ((static_cast<uint64_t>(x + (1 << 20)) & m) << 42) | ((static_cast<uint64_t>(y + (1 << 20)) & m) << 21) | (static_cast<uint64_t>(z + (1 << 20)) & m);
    }
    float cell_;
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells_;
};

// ---- Topology ----------------------------------------------------------------------------------------------------------
struct EdgeTopology {
    std::vector<std::array<uint32_t, 3>> tris;     // vertex ids
    std::vector<std::array<uint32_t, 2>> edges;    // unique edges (a < b)
    std::vector<std::array<uint32_t, 2>> edgeTris; // up to two adjacent triangles (UINT32_MAX: none)
    void build(const std::vector<std::array<uint32_t, 3>>& t) {
        tris = t;
        edges.clear(); edgeTris.clear();
        std::unordered_map<uint64_t, uint32_t> at;
        at.reserve(t.size() * 2);
        for (uint32_t i = 0; i < t.size(); ++i)
            for (int k = 0; k < 3; ++k) {
                uint32_t a = t[i][k], b = t[i][(k + 1) % 3];
                if (a > b) std::swap(a, b);
                const uint64_t key = (static_cast<uint64_t>(a) << 32) | b;
                const auto [it, fresh] = at.emplace(key, static_cast<uint32_t>(edges.size()));
                if (fresh) { edges.push_back({a, b}); edgeTris.push_back({i, UINT32_MAX}); }
                else if (edgeTris[it->second][1] == UINT32_MAX) edgeTris[it->second][1] = i;
            }
    }
};

inline EdgeTopology clothTopology(const std::vector<uint32_t>& indices) {
    std::vector<std::array<uint32_t, 3>> t;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) t.push_back({indices[i], indices[i + 1], indices[i + 2]});
    EdgeTopology e;
    e.build(t);
    return e;
}

inline EdgeTopology bodyTopology(const DeformableBodyCollider& col) {
    std::vector<std::array<uint32_t, 3>> t(col.triangleCount());
    for (uint32_t i = 0; i < t.size(); ++i) t[i] = {col.triangleVertex(i, 0), col.triangleVertex(i, 1), col.triangleVertex(i, 2)};
    EdgeTopology e;
    e.build(t);
    return e;
}

// ---- 1 + 2: point samples and exact discrete intersection at one instant ---------------------------------------------
enum SampleKind { kVertex = 0, kEdgeMid = 1, kCentroid = 2, kInterior = 3, kSampleKinds = 4 };

struct SampleStats {
    size_t n = 0, notFound = 0;
    size_t inside = 0;            // closest-point signed distance < 0 (the production metric's test)
    size_t windingTested = 0;     // samples with signed distance < windingBand (the winding number is computed only there)
    size_t insideWinding = 0;     // winding number of the full proxy >= 1
    size_t signOnly = 0;          // inside by the signed distance, outside by the winding number
    size_t windingOnly = 0;       // outside by the signed distance, inside by the winding number
    size_t withinOffset = 0;      // signed distance < offset (inside the collision clearance band)
    float minSigned = std::numeric_limits<float>::infinity();
};

struct IntersectionRecord {
    uint32_t clothTri = 0, bodyTri = 0;
    uint8_t kind = 0;             // 0: cloth edge through a body triangle; 1: body edge through a cloth triangle
    bool hidden = false;          // every cloth vertex of the involved cloth edge / triangle has signed distance >= 0
    Vec3 where{0.0f};
};

struct DiscreteOptions {
    float cell = 0.02f;
    float offset = 0.008f;        // for SampleStats::withinOffset only
    bool winding = true;
    float windingBand = 0.02f;    // the winding number is evaluated for samples with signed distance below this
    size_t maxRecords = 256;
};

struct DiscreteResult {
    SampleStats sample[kSampleKinds];
    // Triangles (all cloth triangles, pinned particles included: they are cloth surface).
    size_t triangles = 0;
    size_t trianglesSampleInside = 0;          // any sample of the triangle inside (closest-point sign)
    size_t trianglesInteriorOnlyInside = 0;    // a non-vertex sample inside while all three vertices are outside
    std::vector<float> triangleMinSampled;     // per triangle: minimum signed distance over its samples (metres)
    // Exact.
    size_t clothEdges = 0, clothEdgesCross = 0, clothEdgesCrossHidden = 0, clothEdgesIndeterminate = 0;
    size_t bodyEdgesTested = 0, bodyEdgesCross = 0, bodyEdgesIndeterminate = 0;
    size_t clothTrisPierced = 0, clothTrisPiercedHidden = 0;       // pierced by a body edge
    size_t clothTrisIntersecting = 0, clothTrisIntersectingHidden = 0, clothTrisIndeterminateOnly = 0;
    size_t bodyTrianglesActive = 0, bodyTrianglesInBox = 0;
    size_t candidatePairs = 0, exactTests = 0;
    double milliseconds = 0.0;
    std::vector<IntersectionRecord> records;   // up to maxRecords, hidden ones first
    std::vector<uint8_t> triangleState;        // per cloth triangle: 0 clear, 1 intersecting, 2 intersecting hidden, 3 indeterminate only
};

inline D3 dv(const Vec3& v) { return D3(v); }

inline DiscreteResult discreteClearance(const DeformableBodyCollider& col, const EdgeTopology& body, const std::vector<Vec3>& X,
                                        const std::vector<float>& invMass, const EdgeTopology& cloth, const DiscreteOptions& o = {}) {
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    DiscreteResult r;
    r.triangles = cloth.tris.size();
    // Signed distance of every cloth vertex (closest-point sign, unbounded query, as the metric).
    std::vector<float> sdV(X.size(), std::numeric_limits<float>::infinity());
    std::vector<char> foundV(X.size(), 0);
    auto classify = [&](SampleKind k, const Vec3& p, float& sdOut, bool& found) {
        SampleStats& s = r.sample[k];
        ++s.n;
        const BodyContact c = col.closest(p);
        found = c.found;
        if (!c.found) { ++s.notFound; sdOut = std::numeric_limits<float>::quiet_NaN(); return; }
        sdOut = c.signedDistance;
        const bool in = c.signedDistance < 0.0f;
        if (in) ++s.inside;
        if (c.signedDistance < o.offset) ++s.withinOffset;
        s.minSigned = std::min(s.minSigned, c.signedDistance);
        if (o.winding && c.signedDistance < o.windingBand) {
            ++s.windingTested;
            const bool w = col.insideBody(p);
            if (w) ++s.insideWinding;
            if (in && !w) ++s.signOnly;
            if (!in && w) ++s.windingOnly;
        }
    };
    for (size_t i = 0; i < X.size(); ++i) {
        float sd; bool f;
        if (i < invMass.size() && invMass[i] <= 0.0f) {   // pinned: geometry only, not in the vertex sample population
            const BodyContact c = col.closest(X[i]);
            foundV[i] = c.found; sdV[i] = c.found ? c.signedDistance : std::numeric_limits<float>::quiet_NaN();
            continue;
        }
        classify(kVertex, X[i], sd, f);
        sdV[i] = sd; foundV[i] = f;
    }
    auto outside = [&](uint32_t v) { return foundV[v] && sdV[v] >= 0.0f; };
    std::vector<float> sdE(cloth.edges.size());
    for (size_t e = 0; e < cloth.edges.size(); ++e) {
        bool f;
        classify(kEdgeMid, 0.5f * (X[cloth.edges[e][0]] + X[cloth.edges[e][1]]), sdE[e], f);
    }
    r.triangleMinSampled.assign(cloth.tris.size(), std::numeric_limits<float>::infinity());
    std::vector<char> edgeSampleInside(cloth.edges.size(), 0);
    for (size_t e = 0; e < cloth.edges.size(); ++e) edgeSampleInside[e] = sdE[e] < 0.0f;   // NaN compares false
    // Per triangle: centroid + 3 interior points; the triangle's own edges' midpoints and vertices.
    std::vector<std::array<uint32_t, 3>> triEdges(cloth.tris.size(), {UINT32_MAX, UINT32_MAX, UINT32_MAX});
    for (uint32_t e = 0; e < cloth.edges.size(); ++e)
        for (uint32_t t : cloth.edgeTris[e]) {
            if (t == UINT32_MAX) continue;
            for (auto& slot : triEdges[t]) if (slot == UINT32_MAX) { slot = e; break; }
        }
    static const float kInteriorBary[3][3] = {{4.0f / 6.0f, 1.0f / 6.0f, 1.0f / 6.0f}, {1.0f / 6.0f, 4.0f / 6.0f, 1.0f / 6.0f}, {1.0f / 6.0f, 1.0f / 6.0f, 4.0f / 6.0f}};
    for (size_t t = 0; t < cloth.tris.size(); ++t) {
        const auto& T = cloth.tris[t];
        const Vec3 a = X[T[0]], b = X[T[1]], c = X[T[2]];
        float mn = std::min({sdV[T[0]], sdV[T[1]], sdV[T[2]]});
        bool anyIn = sdV[T[0]] < 0.0f || sdV[T[1]] < 0.0f || sdV[T[2]] < 0.0f;
        const bool verticesOut = outside(T[0]) && outside(T[1]) && outside(T[2]);
        bool interiorIn = false;
        for (uint32_t e : triEdges[t]) if (e != UINT32_MAX) { mn = std::min(mn, sdE[e]); if (edgeSampleInside[e]) interiorIn = true; }
        float sd; bool f;
        classify(kCentroid, (a + b + c) / 3.0f, sd, f);
        if (f) { mn = std::min(mn, sd); if (sd < 0.0f) interiorIn = true; }
        for (const auto& w : kInteriorBary) {
            classify(kInterior, w[0] * a + w[1] * b + w[2] * c, sd, f);
            if (f) { mn = std::min(mn, sd); if (sd < 0.0f) interiorIn = true; }
        }
        r.triangleMinSampled[t] = mn;
        if (anyIn || interiorIn) ++r.trianglesSampleInside;
        if (interiorIn && verticesOut) ++r.trianglesInteriorOnlyInside;
    }

    // Exact: active body triangles inside the cloth box (+ one cell), gridded.
    Vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    for (const Vec3& p : X) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
    lo -= Vec3(o.cell); hi += Vec3(o.cell);
    Grid bodyGrid(o.cell), clothGrid(o.cell);
    std::vector<char> activeTri(body.tris.size(), 0);
    for (uint32_t t = 0; t < body.tris.size(); ++t) {
        if (col.triangleCulled(t)) continue;
        ++r.bodyTrianglesActive;
        const Vec3& a = col.queryVertexPosition(body.tris[t][0]);
        const Vec3& b = col.queryVertexPosition(body.tris[t][1]);
        const Vec3& c = col.queryVertexPosition(body.tris[t][2]);
        const Vec3 tl = glm::min(glm::min(a, b), c), th = glm::max(glm::max(a, b), c);
        if (glm::any(glm::lessThan(th, lo)) || glm::any(glm::greaterThan(tl, hi))) continue;
        activeTri[t] = 1;
        ++r.bodyTrianglesInBox;
        bodyGrid.insert(t, tl, th);
    }
    for (uint32_t t = 0; t < cloth.tris.size(); ++t) {
        const Vec3 a = X[cloth.tris[t][0]], b = X[cloth.tris[t][1]], c = X[cloth.tris[t][2]];
        clothGrid.insert(t, glm::min(glm::min(a, b), c), glm::max(glm::max(a, b), c));
    }
    std::vector<uint32_t> stampB(body.tris.size(), 0), stampC(cloth.tris.size(), 0), cand;
    uint32_t epoch = 0;
    r.triangleState.assign(cloth.tris.size(), 0);
    std::vector<char> triCross(cloth.tris.size(), 0), triIndet(cloth.tris.size(), 0);
    std::vector<IntersectionRecord> hiddenRecs, otherRecs;
    auto record = [&](const IntersectionRecord& rec) {
        auto& v = rec.hidden ? hiddenRecs : otherRecs;
        if (v.size() < o.maxRecords) v.push_back(rec);
    };
    r.clothEdges = cloth.edges.size();
    for (uint32_t e = 0; e < cloth.edges.size(); ++e) {
        const Vec3 p = X[cloth.edges[e][0]], q = X[cloth.edges[e][1]];
        bodyGrid.query(glm::min(p, q), glm::max(p, q), stampB, ++epoch, cand);
        r.candidatePairs += cand.size();
        bool cross = false, indet = false;
        uint32_t hitTri = 0;
        for (uint32_t t : cand) {
            const Vec3& a = col.queryVertexPosition(body.tris[t][0]);
            const Vec3& b = col.queryVertexPosition(body.tris[t][1]);
            const Vec3& c = col.queryVertexPosition(body.tris[t][2]);
            const Vec3 tl = glm::min(glm::min(a, b), c), th = glm::max(glm::max(a, b), c);
            if (glm::any(glm::lessThan(glm::max(p, q), tl)) || glm::any(glm::greaterThan(glm::min(p, q), th))) continue;
            ++r.exactTests;
            const Hit h = segmentTriangle(dv(p), dv(q), dv(a), dv(b), dv(c));
            if (h == Hit::Cross) { cross = true; hitTri = t; break; }
            if (h == Hit::Indeterminate) { indet = true; hitTri = t; }
        }
        const bool hidden = outside(cloth.edges[e][0]) && outside(cloth.edges[e][1]);
        if (cross) {
            ++r.clothEdgesCross;
            if (hidden) ++r.clothEdgesCrossHidden;
            for (uint32_t t : cloth.edgeTris[e]) if (t != UINT32_MAX) triCross[t] = 1;
            record({cloth.edgeTris[e][0], hitTri, 0, hidden, 0.5f * (p + q)});
        } else if (indet) {
            ++r.clothEdgesIndeterminate;
            for (uint32_t t : cloth.edgeTris[e]) if (t != UINT32_MAX) triIndet[t] = 1;
        }
    }
    std::vector<char> piercedBy(cloth.tris.size(), 0);
    for (uint32_t e = 0; e < body.edges.size(); ++e) {
        const uint32_t t0b = body.edgeTris[e][0], t1b = body.edgeTris[e][1];
        const bool active = (t0b != UINT32_MAX && activeTri[t0b]) || (t1b != UINT32_MAX && activeTri[t1b]);
        if (!active) continue;
        ++r.bodyEdgesTested;
        const Vec3& p = col.queryVertexPosition(body.edges[e][0]);
        const Vec3& q = col.queryVertexPosition(body.edges[e][1]);
        clothGrid.query(glm::min(p, q), glm::max(p, q), stampC, ++epoch, cand);
        r.candidatePairs += cand.size();
        bool any = false, anyIndet = false;
        for (uint32_t t : cand) {
            const Vec3 a = X[cloth.tris[t][0]], b = X[cloth.tris[t][1]], c = X[cloth.tris[t][2]];
            const Vec3 tl = glm::min(glm::min(a, b), c), th = glm::max(glm::max(a, b), c);
            if (glm::any(glm::lessThan(glm::max(p, q), tl)) || glm::any(glm::greaterThan(glm::min(p, q), th))) continue;
            ++r.exactTests;
            const Hit h = segmentTriangle(dv(p), dv(q), dv(a), dv(b), dv(c));
            if (h == Hit::Cross) {
                any = true;
                if (!piercedBy[t]) {
                    piercedBy[t] = 1;
                    const bool hidden = outside(cloth.tris[t][0]) && outside(cloth.tris[t][1]) && outside(cloth.tris[t][2]);
                    record({t, t0b, 1, hidden, (a + b + c) / 3.0f});
                }
                triCross[t] = 1;
            } else if (h == Hit::Indeterminate) { anyIndet = true; triIndet[t] = 1; }
        }
        if (any) ++r.bodyEdgesCross;
        else if (anyIndet) ++r.bodyEdgesIndeterminate;
    }
    for (uint32_t t = 0; t < cloth.tris.size(); ++t) {
        const bool hidden = outside(cloth.tris[t][0]) && outside(cloth.tris[t][1]) && outside(cloth.tris[t][2]);
        if (piercedBy[t]) { ++r.clothTrisPierced; if (hidden) ++r.clothTrisPiercedHidden; }
        if (triCross[t]) {
            ++r.clothTrisIntersecting;
            if (hidden) ++r.clothTrisIntersectingHidden;
            r.triangleState[t] = hidden ? 2 : 1;
        } else if (triIndet[t]) { ++r.clothTrisIndeterminateOnly; r.triangleState[t] = 3; }
    }
    r.records = hiddenRecs;
    r.records.insert(r.records.end(), otherRecs.begin(), otherRecs.end());
    r.milliseconds = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    return r;
}

// ---- 3: swept (continuous) tests over one interval, linear motion --------------------------------------------------------
// Roots in [0, 1] of c0 + c1 t + c2 t^2 + c3 t^3. degenerate: every coefficient within tol (identically ~0: coplanar
// throughout the interval). Monotone pieces between the critical points, bisected to 1e-13; a piece end with |f| <= tol
// counts as a root (tangency).
inline int cubicRoots01(double c0, double c1, double c2, double c3, double tol, double out[4], bool& degenerate) {
    degenerate = std::abs(c0) <= tol && std::abs(c1) <= tol && std::abs(c2) <= tol && std::abs(c3) <= tol;
    if (degenerate) return 0;
    auto f = [&](double t) { return ((c3 * t + c2) * t + c1) * t + c0; };
    double bp[4];
    int nb = 0;
    bp[nb++] = 0.0;
    {   // critical points 3 c3 t^2 + 2 c2 t + c1 = 0 inside (0, 1)
        const double A = 3.0 * c3, B = 2.0 * c2, C = c1;
        double cr[2]; int nc = 0;
        if (std::abs(A) > 1e-300) {
            const double disc = B * B - 4.0 * A * C;
            if (disc >= 0.0) {
                const double s = std::sqrt(disc);
                const double q = -0.5 * (B + (B >= 0.0 ? s : -s));
                const double r1 = q / A, r2 = std::abs(q) > 1e-300 ? C / q : r1;
                cr[nc++] = std::min(r1, r2); cr[nc++] = std::max(r1, r2);
            }
        } else if (std::abs(B) > 1e-300) cr[nc++] = -C / B;
        for (int k = 0; k < nc; ++k) if (cr[k] > 0.0 && cr[k] < 1.0) bp[nb++] = cr[k];
    }
    bp[nb++] = 1.0;
    int n = 0;
    auto add = [&](double t) { if (n == 0 || std::abs(t - out[n - 1]) > 1e-9) out[n++] = t; };
    for (int k = 0; k + 1 < nb; ++k) {
        double l = bp[k], r = bp[k + 1];
        double fl = f(l), fr = f(r);
        if (std::abs(fl) <= tol) { add(l); continue; }
        if (std::abs(fr) <= tol) continue;   // added as the next piece's left end (or below)
        if ((fl < 0.0) == (fr < 0.0)) continue;
        for (int it = 0; it < 200 && r - l > 1e-13; ++it) {
            const double m = 0.5 * (l + r), fm = f(m);
            if ((fm < 0.0) == (fl < 0.0)) { l = m; fl = fm; } else r = m;
        }
        add(0.5 * (l + r));
    }
    if (std::abs(f(1.0)) <= tol && n < 4) add(1.0);
    return n;
}

// Coefficients of det(e1(t), e2(t), e3(t)) with e_i(t) = e_i0 + t v_i.
inline void detCubic(const D3& e10, const D3& v1, const D3& e20, const D3& v2, const D3& e30, const D3& v3, double c[4]) {
    auto det = [](const D3& a, const D3& b, const D3& cc) { return glm::dot(a, glm::cross(b, cc)); };
    c[0] = det(e10, e20, e30);
    c[1] = det(v1, e20, e30) + det(e10, v2, e30) + det(e10, e20, v3);
    c[2] = det(v1, v2, e30) + det(v1, e20, v3) + det(e10, v2, v3);
    c[3] = det(v1, v2, v3);
}

struct SweptOptions {
    float cell = 0.02f;
    double contactTol = 1e-6;     // metres: at a coplanarity root, a feature distance above this is a miss
    double baryMargin = 1e-6;     // a root this close to a triangle edge / segment end is indeterminate
    size_t maxRecords = 128;
};

struct SweptRecord { uint8_t kind = 0; uint32_t cloth = 0, body = 0; double t = 0; bool tunnelling = false; Vec3 where{0.0f}; };

struct SweptResult {
    size_t vfCross = 0, vfIndeterminate = 0;   // cloth vertex through a body triangle (pairs)
    size_t fvCross = 0, fvIndeterminate = 0;   // body vertex through a cloth triangle
    size_t eeCross = 0, eeIndeterminate = 0;   // cloth edge through a body edge
    size_t clothVerticesCrossing = 0;          // distinct cloth vertices with a vf crossing
    size_t clothVerticesTunnelling = 0;        // ... whose signed distance was >= 0 at both ends of the interval
    size_t clothTrianglesPierced = 0;          // distinct cloth triangles with an fv crossing
    size_t clothEdgesCrossing = 0;             // distinct cloth edges with an ee crossing
    size_t candidates = 0, cubicSolves = 0, degenerate = 0;
    float maxClothDisplacement = 0.0f, maxBodyDisplacement = 0.0f;
    double milliseconds = 0.0;
    std::vector<SweptRecord> records;
};

// Body positions B0 -> B1 and cloth positions X0 -> X1 over the interval; activeTri: body triangles that are part of the
// runtime surface (non-culled); sd0 / sd1 (optional): cloth vertex signed distances at the two ends (tunnelling flag).
inline SweptResult sweptClearance(const EdgeTopology& body, const std::vector<char>& activeTri, const std::vector<Vec3>& B0, const std::vector<Vec3>& B1,
                                  const EdgeTopology& cloth, const std::vector<Vec3>& X0, const std::vector<Vec3>& X1,
                                  const std::vector<float>* sd0 = nullptr, const std::vector<float>* sd1 = nullptr, const SweptOptions& o = {}) {
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    SweptResult r;
    Vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    for (size_t i = 0; i < X0.size(); ++i) {
        lo = glm::min(lo, glm::min(X0[i], X1[i])); hi = glm::max(hi, glm::max(X0[i], X1[i]));
        r.maxClothDisplacement = std::max(r.maxClothDisplacement, glm::length(X1[i] - X0[i]));
    }
    lo -= Vec3(o.cell); hi += Vec3(o.cell);
    auto box = [](const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const Vec3& e, const Vec3& f, Vec3& l, Vec3& h) {
        l = glm::min(glm::min(glm::min(a, b), glm::min(c, d)), glm::min(e, f));
        h = glm::max(glm::max(glm::max(a, b), glm::max(c, d)), glm::max(e, f));
    };
    auto overlap = [](const Vec3& l1, const Vec3& h1, const Vec3& l2, const Vec3& h2) {
        return !(glm::any(glm::lessThan(h1, l2)) || glm::any(glm::greaterThan(l1, h2)));
    };
    // Body triangles (swept boxes) in the cloth box.
    Grid bodyTriGrid(o.cell), bodyEdgeGrid(o.cell), clothTriGrid(o.cell);
    std::vector<Vec3> btLo(body.tris.size()), btHi(body.tris.size());
    std::vector<char> bodyVertexUsed(B0.size(), 0), bodyEdgeUsed(body.edges.size(), 0);
    for (uint32_t t = 0; t < body.tris.size(); ++t) {
        if (!activeTri[t]) continue;
        const auto& T = body.tris[t];
        box(B0[T[0]], B0[T[1]], B0[T[2]], B1[T[0]], B1[T[1]], B1[T[2]], btLo[t], btHi[t]);
        if (!overlap(btLo[t], btHi[t], lo, hi)) continue;
        bodyTriGrid.insert(t, btLo[t], btHi[t]);
        for (int k = 0; k < 3; ++k) bodyVertexUsed[T[k]] = 1;
    }
    for (uint32_t e = 0; e < body.edges.size(); ++e) {
        const uint32_t a = body.edges[e][0], b = body.edges[e][1];
        if (!bodyVertexUsed[a] || !bodyVertexUsed[b]) continue;
        const uint32_t ta = body.edgeTris[e][0], tb = body.edgeTris[e][1];
        if (!((ta != UINT32_MAX && activeTri[ta]) || (tb != UINT32_MAX && activeTri[tb]))) continue;
        bodyEdgeUsed[e] = 1;
        Vec3 l, h;
        box(B0[a], B0[b], B1[a], B1[b], B0[a], B1[b], l, h);
        bodyEdgeGrid.insert(e, l, h);
    }
    std::vector<Vec3> ctLo(cloth.tris.size()), ctHi(cloth.tris.size());
    for (uint32_t t = 0; t < cloth.tris.size(); ++t) {
        const auto& T = cloth.tris[t];
        box(X0[T[0]], X0[T[1]], X0[T[2]], X1[T[0]], X1[T[1]], X1[T[2]], ctLo[t], ctHi[t]);
        clothTriGrid.insert(t, ctLo[t], ctHi[t]);
    }
    for (size_t v = 0; v < B0.size(); ++v) if (bodyVertexUsed[v]) r.maxBodyDisplacement = std::max(r.maxBodyDisplacement, glm::length(B1[v] - B0[v]));

    std::vector<uint32_t> stampBT(body.tris.size(), 0), stampBE(body.edges.size(), 0), stampCT(cloth.tris.size(), 0), cand;
    uint32_t epoch = 0;
    std::vector<char> vCross(X0.size(), 0), tPierced(cloth.tris.size(), 0), eCross(cloth.edges.size(), 0);
    auto rec = [&](const SweptRecord& s) { if (r.records.size() < o.maxRecords) r.records.push_back(s); };

    // Point (p0 -> p1) against triangle (a0,b0,c0 -> a1,b1,c1).
    auto pointTriangle = [&](const D3& p0, const D3& p1, const D3& a0, const D3& b0, const D3& c0, const D3& a1, const D3& b1, const D3& c1, double& tHit) -> Hit {
        double c[4];
        detCubic(b0 - a0, (b1 - a1) - (b0 - a0), c0 - a0, (c1 - a1) - (c0 - a0), p0 - a0, (p1 - a1) - (p0 - a0), c);
        double L = 0.0;
        for (const D3& q : {b0 - a0, c0 - a0, p0 - a0, b1 - a1, c1 - a1, p1 - a1}) L = std::max(L, glm::length(q));
        const double tol = 1e-12 * L * L * L + 1e-300;
        double roots[4]; bool deg = false;
        ++r.cubicSolves;
        const int n = cubicRoots01(c[0], c[1], c[2], c[3], tol, roots, deg);
        if (deg) { ++r.degenerate; return Hit::Indeterminate; }
        Hit best = Hit::None;
        for (int k = 0; k < n; ++k) {
            const double t = roots[k];
            const D3 p = p0 + t * (p1 - p0), a = a0 + t * (a1 - a0), b = b0 + t * (b1 - b0), cc = c0 + t * (c1 - c0);
            const TriangleClosestPoint cp = closestPointOnTriangle(p, a, b, cc);
            const double d = std::sqrt(cp.distanceSquared);
            if (d > o.contactTol) continue;
            const double m = std::min({cp.barycentric.x, cp.barycentric.y, cp.barycentric.z});
            if (cp.feature == TriangleFeature::Face && m > o.baryMargin && t > 0.0 && t < 1.0) { tHit = t; return Hit::Cross; }
            best = Hit::Indeterminate; tHit = t;
        }
        return best;
    };

    // VF: cloth vertices.
    for (uint32_t i = 0; i < X0.size(); ++i) {
        const Vec3 pl = glm::min(X0[i], X1[i]), ph = glm::max(X0[i], X1[i]);
        bodyTriGrid.query(pl, ph, stampBT, ++epoch, cand);
        for (uint32_t t : cand) {
            if (!overlap(pl, ph, btLo[t], btHi[t])) continue;
            ++r.candidates;
            const auto& T = body.tris[t];
            double th = 0.0;
            const Hit h = pointTriangle(dv(X0[i]), dv(X1[i]), dv(B0[T[0]]), dv(B0[T[1]]), dv(B0[T[2]]), dv(B1[T[0]]), dv(B1[T[1]]), dv(B1[T[2]]), th);
            if (h == Hit::Cross) {
                ++r.vfCross;
                const bool tun = sd0 && sd1 && (*sd0)[i] >= 0.0f && (*sd1)[i] >= 0.0f;
                if (!vCross[i]) { vCross[i] = 1; ++r.clothVerticesCrossing; if (tun) ++r.clothVerticesTunnelling; }
                rec({0, i, t, th, tun, glm::mix(X0[i], X1[i], static_cast<float>(th))});
            } else if (h == Hit::Indeterminate) ++r.vfIndeterminate;
        }
    }
    // FV: body vertices of the used triangles against cloth triangles.
    for (uint32_t v = 0; v < B0.size(); ++v) {
        if (!bodyVertexUsed[v]) continue;
        const Vec3 pl = glm::min(B0[v], B1[v]), ph = glm::max(B0[v], B1[v]);
        clothTriGrid.query(pl, ph, stampCT, ++epoch, cand);
        for (uint32_t t : cand) {
            if (!overlap(pl, ph, ctLo[t], ctHi[t])) continue;
            ++r.candidates;
            const auto& T = cloth.tris[t];
            double th = 0.0;
            const Hit h = pointTriangle(dv(B0[v]), dv(B1[v]), dv(X0[T[0]]), dv(X0[T[1]]), dv(X0[T[2]]), dv(X1[T[0]]), dv(X1[T[1]]), dv(X1[T[2]]), th);
            if (h == Hit::Cross) {
                ++r.fvCross;
                if (!tPierced[t]) { tPierced[t] = 1; ++r.clothTrianglesPierced; }
                rec({1, t, v, th, false, glm::mix(B0[v], B1[v], static_cast<float>(th))});
            } else if (h == Hit::Indeterminate) ++r.fvIndeterminate;
        }
    }
    // EE: cloth edges against body edges.
    for (uint32_t e = 0; e < cloth.edges.size(); ++e) {
        const uint32_t a = cloth.edges[e][0], b = cloth.edges[e][1];
        Vec3 pl, ph;
        box(X0[a], X0[b], X1[a], X1[b], X0[a], X1[b], pl, ph);
        bodyEdgeGrid.query(pl, ph, stampBE, ++epoch, cand);
        for (uint32_t be : cand) {
            const uint32_t c0i = body.edges[be][0], d0i = body.edges[be][1];
            Vec3 ql, qh;
            box(B0[c0i], B0[d0i], B1[c0i], B1[d0i], B0[c0i], B1[d0i], ql, qh);
            if (!overlap(pl, ph, ql, qh)) continue;
            ++r.candidates;
            const D3 p0 = dv(X0[a]), q0 = dv(X0[b]), p1 = dv(X1[a]), q1 = dv(X1[b]);
            const D3 r0 = dv(B0[c0i]), s0 = dv(B0[d0i]), r1 = dv(B1[c0i]), s1 = dv(B1[d0i]);
            double c[4];
            detCubic(q0 - p0, (q1 - p1) - (q0 - p0), r0 - p0, (r1 - p1) - (r0 - p0), s0 - p0, (s1 - p1) - (s0 - p0), c);
            double L = 0.0;
            for (const D3& q : {q0 - p0, r0 - p0, s0 - p0, q1 - p1, r1 - p1, s1 - p1}) L = std::max(L, glm::length(q));
            const double tol = 1e-12 * L * L * L + 1e-300;
            double roots[4]; bool deg = false;
            ++r.cubicSolves;
            const int n = cubicRoots01(c[0], c[1], c[2], c[3], tol, roots, deg);
            if (deg) { ++r.degenerate; ++r.eeIndeterminate; continue; }
            Hit best = Hit::None;
            double tHit = 0.0;
            for (int k = 0; k < n && best != Hit::Cross; ++k) {
                const double t = roots[k];
                const D3 P = p0 + t * (p1 - p0), Q = q0 + t * (q1 - q0), R = r0 + t * (r1 - r0), S = s0 + t * (s1 - s0);
                // Closest points of segments PQ and RS (Ericson 5.1.9).
                const D3 d1 = Q - P, d2 = S - R, rr = P - R;
                const double aa = glm::dot(d1, d1), ee = glm::dot(d2, d2), ff = glm::dot(d2, rr);
                if (aa < 1e-24 || ee < 1e-24) { best = Hit::Indeterminate; tHit = t; continue; }
                const double cc = glm::dot(d1, rr), bb = glm::dot(d1, d2), den = aa * ee - bb * bb;
                if (den <= 1e-18 * aa * ee) { best = Hit::Indeterminate; tHit = t; continue; }   // parallel
                double s = std::clamp((bb * ff - cc * ee) / den, 0.0, 1.0);
                double u = (bb * s + ff) / ee;
                if (u < 0.0) { u = 0.0; s = std::clamp(-cc / aa, 0.0, 1.0); }
                else if (u > 1.0) { u = 1.0; s = std::clamp((bb - cc) / aa, 0.0, 1.0); }
                const double d = glm::length((P + s * d1) - (R + u * d2));
                if (d > o.contactTol) continue;
                const double mg = o.baryMargin;
                if (s > mg && s < 1.0 - mg && u > mg && u < 1.0 - mg && t > 0.0 && t < 1.0) { best = Hit::Cross; tHit = t; }
                else { best = Hit::Indeterminate; tHit = t; }
            }
            if (best == Hit::Cross) {
                ++r.eeCross;
                if (!eCross[e]) { eCross[e] = 1; ++r.clothEdgesCrossing; }
                rec({2, e, be, tHit, false, glm::mix(0.5f * (X0[a] + X0[b]), 0.5f * (X1[a] + X1[b]), static_cast<float>(tHit))});
            } else if (best == Hit::Indeterminate) ++r.eeIndeterminate;
        }
    }
    r.milliseconds = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    return r;
}

} // namespace clo3d::clearance
