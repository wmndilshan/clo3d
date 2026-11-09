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
    std::unordered_map<uint64_t, std::vector<uint32_t>> edgeTris_;    // pseudo-normals: triangles of each edge
    std::unordered_map<uint32_t, std::vector<uint32_t>> vertexTris_;  // and of each vertex
    std::unordered_map<uint64_t, int> edgeUse_;
    std::unordered_map<uint32_t, uint8_t> boundaryVertex_;
};

} // namespace clo3d
