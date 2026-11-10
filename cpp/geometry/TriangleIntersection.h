#pragma once
// Exact triangle-triangle intersection test by the separating axis theorem, in double precision. Used by measurements
// (ArmClothIntersection.h), where proximity must not count as intersection. Triangles that only touch at a point or edge
// count as intersecting; a positive gap, however small, does not.
#include "Mesh.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <limits>

namespace clo3d {

inline bool trianglesIntersect(const Vec3& a0f, const Vec3& a1f, const Vec3& a2f, const Vec3& b0f, const Vec3& b1f, const Vec3& b2f) {
    using D = glm::dvec3;
    const std::array<D, 3> A = {D(a0f), D(a1f), D(a2f)}, B = {D(b0f), D(b1f), D(b2f)};
    const auto separated = [&](const D& axis) {
        double minA = std::numeric_limits<double>::max(), maxA = -minA, minB = minA, maxB = -minA;
        for (const D& p : A) { const double d = glm::dot(p, axis); minA = std::min(minA, d); maxA = std::max(maxA, d); }
        for (const D& p : B) { const double d = glm::dot(p, axis); minB = std::min(minB, d); maxB = std::max(maxB, d); }
        return maxA < minB || maxB < minA;
    };
    const std::array<D, 3> ea = {A[1] - A[0], A[2] - A[1], A[0] - A[2]}, eb = {B[1] - B[0], B[2] - B[1], B[0] - B[2]};
    const D na = glm::cross(ea[0], ea[1]), nb = glm::cross(eb[0], eb[1]);
    const double la = glm::dot(na, na), lb = glm::dot(nb, nb);
    if (la < 1e-30 || lb < 1e-30) return false;   // a degenerate triangle has no surface to intersect
    if (separated(na) || separated(nb)) return false;
    const D cn = glm::cross(na, nb);
    if (glm::dot(cn, cn) < 1e-24 * la * lb) {
        // Coplanar: 2D separating axes, the in-plane normals of the edges of both triangles.
        for (const D& e : ea) if (separated(glm::cross(na, e))) return false;
        for (const D& e : eb) if (separated(glm::cross(nb, e))) return false;
        return true;
    }
    for (const D& e : ea)
        for (const D& f : eb) {
            const D axis = glm::cross(e, f);
            if (glm::dot(axis, axis) < 1e-30) continue;
            if (separated(axis)) return false;
        }
    return true;
}

} // namespace clo3d
