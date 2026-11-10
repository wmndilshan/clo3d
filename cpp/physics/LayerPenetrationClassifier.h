#pragma once
// Supplemental classification of outer-layer particles relative to an inner cloth layer
// (docs/engineering/UNDER_BLOUSE_CLASSIFICATION_ANALYSIS.md).
//
// Used alongside, never instead of, the saree acceptance metric "saree under the blouse". That metric counts saree
// particles within 3 cm of a blouse PARTICLE and more than 5 mm beneath it along that particle's body normal. It is a
// proximity test and is kept unchanged. This classifier answers a different, geometric question for each such
// particle: where is it relative to the blouse SURFACE?
//
//   closest point q on the inner layer (exact point-triangle distance over all inner triangles), its region (face,
//   edge, vertex), the triangle's face normal oriented outward by the caller's outward reference at q (the body normal
//   there), signed distance side = dot(p - q, n_out).
//
//   Opening    q lies on an open boundary of the inner layer (boundary edge, or a vertex of one): the particle is at a
//              neckline / armhole / hem, where cloth may pass legitimately.
//   Crossing   q is interior (face, interior edge or interior vertex) and side < -epsilon: the particle is on the body
//              side of the closed surface, i.e. a genuine penetration.
//   Outside    q is interior and side > +epsilon: the particle is outside the surface; it was counted by the
//              proximity metric only because of the blouse geometry (e.g. the blouse standing off the body).
//   Ambiguous  |side| <= epsilon, or the oriented face normal disagrees with the outward reference (dot < cosLimit,
//              folded or inverted blouse triangle), or no triangle was found: not forced into a category.
#include "ClothTriangleCollision.h"
#include <functional>
#include <vector>

namespace clo3d {

enum class LayerRelation : uint8_t { Opening = 0, Crossing = 1, Outside = 2, Ambiguous = 3 };
inline const char* layerRelationName(LayerRelation r) {
    switch (r) { case LayerRelation::Opening: return "opening"; case LayerRelation::Crossing: return "crossing";
                 case LayerRelation::Outside: return "outside"; default: return "ambiguous"; }
}

struct LayerClassification {
    LayerRelation relation = LayerRelation::Ambiguous;
    int triangle = -1;            // index into the triangle list given to the classifier
    int region = -1;              // 0 face, 1..3 edge ab/bc/ca, 4..6 vertex a/b/c (closestOnTriangle)
    Vec3 closest{0.0f}, normal{0.0f};
    float signedDistance = 0.0f;  // along the outward-oriented face normal (< 0: body side)
    float distance = 0.0f;        // |p - q|
    float normalAgreement = 0.0f; // dot(oriented face normal, outward reference)
};

class LayerPenetrationClassifier {
public:
    using Tri = std::array<uint32_t, 3>;
    float epsilon = 0.001f;   // 1 mm: sides closer than this are ambiguous
    float cosLimit = 0.3f;    // face normal vs outward reference agreement below this: ambiguous
    // Side at an edge or vertex closest point (region 1-6). false (default, the original definition): the normal of the
    // one triangle the search found. true: the pseudo-normal (Baerentzen & Aanaes), the sum of the outward-oriented normals
    // of the triangles sharing that edge, angle-weighted at a vertex. A particle beside a fold of the inner layer has its
    // closest point on the fold's crest edge; the crest's far face can then put it "behind" a surface it is in front of
    // (measured on the school uniform tie: SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md; test_layer_penetration_classifier).
    bool pseudoNormals = false;

    // triangles: the inner layer's triangles; boundaryVertex: per particle index, 1 on open boundaries; boundary edges
    // are derived from the triangle list (edges used by one triangle), sewn seams must be merged by the caller (pass
    // seam vertices as non-boundary and the seam edges via seamEdges).
    void setup(const std::vector<Tri>& triangles, std::vector<std::pair<uint32_t, uint32_t>> seamEdges = {}) {
        tris_ = triangles;
        sign_.clear();
        edgeUse_.clear();
        edgeTris_.clear();
        vertexTris_.clear();
        for (uint32_t ti = 0; ti < tris_.size(); ++ti) {
            const Tri& t = tris_[ti];
            for (int k = 0; k < 3; ++k) {
                edgeUse_[key(t[k], t[(k + 1) % 3])]++;
                edgeTris_[key(t[k], t[(k + 1) % 3])].push_back(ti);
                vertexTris_[t[k]].push_back(ti);
            }
        }
        for (const auto& e : seamEdges) edgeUse_[key(e.first, e.second)] += 2;   // sewn: interior
        boundaryVertex_.clear();
        for (const auto& [k, n] : edgeUse_) if (n == 1) { boundaryVertex_[k >> 32] = 1; boundaryVertex_[k & 0xffffffffu] = 1; }
    }
    // Number of layer triangles crossed by the segment a -> b. With b the particle's nearest body point: a particle behind
    // the layer (on the body side) crosses none (or an even number, through a fold); one in front crosses an odd number.
    // A geometric side test that does not depend on any normal (SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md).
    int layersBetween(const Vec3& a, const Vec3& b, const std::vector<Vec3>& P) const {
        int n = 0;
        for (const Tri& t : tris_) if (clothcollision::segmentTriangle(a, b, P[t[0]], P[t[1]], P[t[2]]) >= 0.0f) ++n;
        return n;
    }
    // Number of layer triangles crossed by the ray from a along dir, up to maxDistance. With dir pointing away from the
    // body: a particle covered by the layer (the layer is outside it) crosses an odd number; a particle beside or beyond
    // the layer, e.g. resting on skin the layer does not cover, crosses none.
    int layersAlongRay(const Vec3& a, const Vec3& dir, float maxDistance, const std::vector<Vec3>& P) const {
        const float l = glm::length(dir);
        if (l < 1e-12f) return 0;
        return layersBetween(a, a + dir * (maxDistance / l), P);
    }
    // Generalized winding number of the layer at p (Jacobson, Kavan & Sorkine-Hornung 2013): the signed solid angle the
    // oriented layer subtends at p, over 4 pi. For a closed outward-oriented surface it is 1 inside and 0 outside; for an
    // open one (a frock: open at the hem, neckline, armholes) it varies smoothly, about 1 well inside the shell, about 0.5
    // across an opening and about 0 beside or in front of the garment. Unlike ray parity it does not depend on a ray
    // direction, so a ray entering a flared skirt and leaving through the open hem cannot flip it, and with a topological
    // orientation (orientComponents) a fold's reversed middle layer counts with its true sign. Requires orientComponents.
    double windingNumber(const Vec3& p, const std::vector<Vec3>& P) const {
        double sum = 0.0;
        for (size_t t = 0; t < tris_.size(); ++t) {
            const Tri& tr = tris_[t];
            const glm::dvec3 a = glm::dvec3(P[tr[0]]) - glm::dvec3(p), b = glm::dvec3(P[tr[1]]) - glm::dvec3(p), c = glm::dvec3(P[tr[2]]) - glm::dvec3(p);
            const double la = glm::length(a), lb = glm::length(b), lc = glm::length(c);
            // Van Oosterom & Strackee: tan(omega / 2) = det[a b c] / (|a||b||c| + (a.b)|c| + (a.c)|b| + (b.c)|a|).
            const double num = glm::dot(a, glm::cross(b, c));
            const double den = la * lb * lc + glm::dot(a, b) * lc + glm::dot(a, c) * lb + glm::dot(b, c) * la;
            const double omega = 2.0 * std::atan2(num, den);
            sum += (t < sign_.size() ? sign_[t] : 1) * omega;
        }
        return sum / (4.0 * 3.14159265358979323846);
    }
    // Consistent orientation for windingNumber: within each edge-connected component, every triangle is made to agree with
    // its neighbours across shared edges (a shared edge traversed in opposite directions); then each component is flipped
    // as a whole so that its area-weighted normal agrees with outward(centroid) (the body normal, at a rest state). The
    // orientation is topological: through a fold the reversed layer keeps its true (inward-facing) sign.
    void orientComponents(const std::vector<Vec3>& P, const std::function<Vec3(const Vec3&)>& outward) {
        const size_t n = tris_.size();
        sign_.assign(n, 0);
        std::vector<uint32_t> queue, comp;
        const auto dirOf = [&](uint32_t t, uint32_t a, uint32_t b) {   // +1: t traverses a -> b, -1: b -> a
            const Tri& q = tris_[t];
            for (int k = 0; k < 3; ++k) { if (q[k] == a && q[(k + 1) % 3] == b) return 1; if (q[k] == b && q[(k + 1) % 3] == a) return -1; }
            return 0;
        };
        for (uint32_t seed = 0; seed < n; ++seed) {
            if (sign_[seed] != 0) continue;
            sign_[seed] = 1;
            queue.assign(1, seed);
            comp.clear();
            while (!queue.empty()) {
                const uint32_t t = queue.back(); queue.pop_back();
                comp.push_back(t);
                const Tri& q = tris_[t];
                for (int k = 0; k < 3; ++k) {
                    const uint32_t a = q[k], b = q[(k + 1) % 3];
                    const auto it = edgeTris_.find(key(a, b));
                    if (it == edgeTris_.end()) continue;
                    for (uint32_t u : it->second) {
                        if (u == t || sign_[u] != 0) continue;
                        // Consistent: u traverses the edge opposite to t (after both signs are applied).
                        sign_[u] = static_cast<int8_t>(-dirOf(u, a, b) * dirOf(t, a, b) * sign_[t]);
                        if (sign_[u] == 0) sign_[u] = 1;
                        queue.push_back(u);
                    }
                }
            }
            double vote = 0.0;
            for (uint32_t t : comp) {
                const Tri& q = tris_[t];
                const Vec3 nrm = glm::cross(P[q[1]] - P[q[0]], P[q[2]] - P[q[0]]) * static_cast<float>(sign_[t]);   // area-weighted
                vote += glm::dot(nrm, outward((P[q[0]] + P[q[1]] + P[q[2]]) / 3.0f));
            }
            if (vote < 0.0) for (uint32_t t : comp) sign_[t] = static_cast<int8_t>(-sign_[t]);
        }
    }
    bool oriented() const { return sign_.size() == tris_.size() && !tris_.empty(); }
    // Vertices merged by sewing are interior even if each panel's edge is open on its own.
    void markInterior(const std::vector<uint32_t>& verts) { for (uint32_t v : verts) boundaryVertex_.erase(v); }

    // outward(q): outward reference direction at a surface point (the body normal there).
    LayerClassification classify(const Vec3& p, const std::vector<Vec3>& P, const std::function<Vec3(const Vec3&)>& outward) const {
        LayerClassification c;
        float best = 1e30f;
        for (size_t t = 0; t < tris_.size(); ++t) {
            const Tri& tr = tris_[t];
            const clothcollision::TriPoint cp = clothcollision::closestOnTriangle(p, P[tr[0]], P[tr[1]], P[tr[2]]);
            const float d = glm::length(p - cp.q);
            if (d >= best) continue;
            best = d; c.triangle = static_cast<int>(t); c.region = cp.region; c.closest = cp.q;
        }
        if (c.triangle < 0) return c;
        const Tri& tr = tris_[c.triangle];
        c.distance = best;
        Vec3 n = glm::cross(P[tr[1]] - P[tr[0]], P[tr[2]] - P[tr[0]]);
        const float nl = glm::length(n);
        if (nl < 1e-20f) return c;
        n /= nl;
        const Vec3 ref = outward(c.closest);
        if (glm::dot(n, ref) < 0.0f) n = -n;
        if (pseudoNormals && c.region >= 1) {
            // Outward-oriented normal of triangle ti, weighted (vertex: by its angle at vertex v).
            const auto oriented = [&](uint32_t ti) {
                const Tri& q = tris_[ti];
                Vec3 m = glm::cross(P[q[1]] - P[q[0]], P[q[2]] - P[q[0]]);
                const float ml = glm::length(m);
                if (ml < 1e-20f) return Vec3(0.0f);
                m /= ml;
                return glm::dot(m, ref) < 0.0f ? -m : m;
            };
            Vec3 sum(0.0f);
            if (c.region <= 3) {
                const auto it = edgeTris_.find(key(tr[c.region - 1], tr[c.region % 3]));
                if (it != edgeTris_.end()) for (uint32_t ti : it->second) sum += oriented(ti);
            } else {
                const uint32_t v = tr[c.region - 4];
                const auto it = vertexTris_.find(v);
                if (it != vertexTris_.end())
                    for (uint32_t ti : it->second) {
                        const Tri& q = tris_[ti];
                        const int k = q[0] == v ? 0 : (q[1] == v ? 1 : 2);
                        const Vec3 e1 = P[q[(k + 1) % 3]] - P[v], e2 = P[q[(k + 2) % 3]] - P[v];
                        const float l1 = glm::length(e1), l2 = glm::length(e2);
                        if (l1 < 1e-12f || l2 < 1e-12f) continue;
                        sum += oriented(ti) * std::acos(std::clamp(glm::dot(e1, e2) / (l1 * l2), -1.0f, 1.0f));
                    }
            }
            const float sl = glm::length(sum);
            if (sl > 1e-12f) n = sum / sl;
        }
        c.normal = n;
        c.normalAgreement = glm::length(ref) > 1e-12f ? glm::dot(n, glm::normalize(ref)) : 0.0f;
        c.signedDistance = glm::dot(p - c.closest, n);
        bool open = false;
        if (c.region >= 1 && c.region <= 3) {
            const uint32_t a = tr[c.region - 1], b = tr[c.region % 3];
            const auto it = edgeUse_.find(key(a, b));
            // Open: used by one triangle, and both ends still boundary vertices (a sewn seam edge is used once per
            // panel but its vertices are marked interior by markInterior).
            open = it != edgeUse_.end() && it->second == 1 && boundaryVertex_.count(a) && boundaryVertex_.count(b);
        } else if (c.region >= 4) {
            open = boundaryVertex_.count(tr[c.region - 4]) != 0;
        }
        if (open) c.relation = LayerRelation::Opening;
        else if (c.normalAgreement < cosLimit || std::abs(c.signedDistance) <= epsilon) c.relation = LayerRelation::Ambiguous;
        else c.relation = c.signedDistance < 0.0f ? LayerRelation::Crossing : LayerRelation::Outside;
        return c;
    }

private:
    static uint64_t key(uint32_t a, uint32_t b) { if (a > b) std::swap(a, b); return (static_cast<uint64_t>(a) << 32) | b; }
    std::vector<Tri> tris_;
    std::vector<int8_t> sign_;   // orientComponents: +1 / -1 per triangle (windingNumber)
    std::unordered_map<uint64_t, std::vector<uint32_t>> edgeTris_;   // pseudo-normals: triangles of each edge
    std::unordered_map<uint32_t, std::vector<uint32_t>> vertexTris_;  // and of each vertex
    std::unordered_map<uint64_t, int> edgeUse_;
    std::unordered_map<uint32_t, uint8_t> boundaryVertex_;
};

} // namespace clo3d
