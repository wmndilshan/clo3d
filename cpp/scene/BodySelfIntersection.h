#pragma once
// Body self-intersection measurement between two labelled triangle sets of one deformed mesh (e.g. upper arm vs
// torso). Counts mesh edges of set A that pierce triangles of set B and vice versa (Moller-Trumbore segment test);
// triangles that share a vertex are skipped (they are adjacent surface, not interpenetration). Used to diagnose
// shoulder/armpit overlap of the skinned body, independently of any cloth.
#include "../geometry/Mesh.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace clo3d {

struct SelfIntersectionReport {
    size_t piercingEdges = 0;        // edges of A crossing B plus edges of B crossing A
    size_t intersectingTrianglesA = 0;
    size_t trianglesA = 0, trianglesB = 0;
};

class BodySelfIntersection {
public:
    static SelfIntersectionReport measure(const GarmentMesh& mesh, const std::vector<char>& inA, const std::vector<char>& inB) {
        SelfIntersectionReport r;
        const size_t nt = mesh.indices.size() / 3;
        std::vector<uint32_t> A, B;
        for (size_t t = 0; t < nt; ++t) { if (inA[t]) A.push_back(static_cast<uint32_t>(t)); if (inB[t]) B.push_back(static_cast<uint32_t>(t)); }
        r.trianglesA = A.size(); r.trianglesB = B.size();
        auto box = [&](uint32_t t, Vec3& lo, Vec3& hi) {
            lo = hi = mesh.vertices[mesh.indices[3 * t]];
            for (int k = 1; k < 3; ++k) { lo = glm::min(lo, mesh.vertices[mesh.indices[3 * t + k]]); hi = glm::max(hi, mesh.vertices[mesh.indices[3 * t + k]]); }
        };
        std::vector<Vec3> loB(B.size()), hiB(B.size());
        for (size_t i = 0; i < B.size(); ++i) box(B[i], loB[i], hiB[i]);
        std::vector<char> hitA(A.size(), 0);
        for (size_t ia = 0; ia < A.size(); ++ia) {
            Vec3 lo, hi; box(A[ia], lo, hi);
            for (size_t ib = 0; ib < B.size(); ++ib) {
                if (lo.x > hiB[ib].x || hi.x < loB[ib].x || lo.y > hiB[ib].y || hi.y < loB[ib].y || lo.z > hiB[ib].z || hi.z < loB[ib].z) continue;
                if (shareVertex(mesh, A[ia], B[ib])) continue;
                const size_t n = edgesPiercing(mesh, A[ia], B[ib]) + edgesPiercing(mesh, B[ib], A[ia]);
                if (n) { r.piercingEdges += n; hitA[ia] = 1; }
            }
        }
        r.intersectingTrianglesA = static_cast<size_t>(std::count(hitA.begin(), hitA.end(), 1));
        return r;
    }

private:
    static bool shareVertex(const GarmentMesh& m, uint32_t a, uint32_t b) {
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) if (m.indices[3 * a + i] == m.indices[3 * b + j]) return true;
        return false;
    }

    // Number of edges of triangle `e` that cross triangle `t`.
    static size_t edgesPiercing(const GarmentMesh& m, uint32_t e, uint32_t t) {
        const Vec3 a = m.vertices[m.indices[3 * t]], b = m.vertices[m.indices[3 * t + 1]], c = m.vertices[m.indices[3 * t + 2]];
        size_t n = 0;
        for (int k = 0; k < 3; ++k) {
            const Vec3 p = m.vertices[m.indices[3 * e + k]], q = m.vertices[m.indices[3 * e + (k + 1) % 3]];
            if (segmentHitsTriangle(p, q, a, b, c)) ++n;
        }
        return n;
    }

    static bool segmentHitsTriangle(const Vec3& p, const Vec3& q, const Vec3& a, const Vec3& b, const Vec3& c) {
        const Vec3 d = q - p, e1 = b - a, e2 = c - a, h = glm::cross(d, e2);
        const float det = glm::dot(e1, h);
        if (std::abs(det) < 1e-14f) return false;
        const float inv = 1.0f / det;
        const Vec3 s = p - a;
        const float u = inv * glm::dot(s, h);
        if (u < 0.0f || u > 1.0f) return false;
        const Vec3 qv = glm::cross(s, e1);
        const float v = inv * glm::dot(d, qv);
        if (v < 0.0f || u + v > 1.0f) return false;
        const float t = inv * glm::dot(e2, qv);
        return t > 0.0f && t < 1.0f;
    }
};

} // namespace clo3d
