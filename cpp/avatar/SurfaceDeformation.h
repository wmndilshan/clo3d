#pragma once
// Tangent-space (membrane) deformation of a triangulated surface between a reference and a current configuration.
//
// For a triangle with reference vertices A0, B0, C0 and current vertices A, B, C:
//   reference basis: e1 = (B0 - A0) / |B0 - A0|, n0 = unit normal, e2 = n0 x e1 (orthonormal, in the triangle plane);
//   D0 = [ (B0-A0).e1  (C0-A0).e1 ; (B0-A0).e2  (C0-A0).e2 ]   (2 x 2, reference edges in the tangent basis);
//   Ds = [ B - A, C - A ]                                        (3 x 2, current edges in world coordinates);
//   F  = Ds D0^-1                                                (3 x 2 surface deformation gradient);
//   C  = F^T F                                                   (2 x 2 right Cauchy-Green tensor of the surface).
// The eigenvalues of C are the squared principal stretches lambda1^2 >= lambda2^2; the area ratio is lambda1 * lambda2;
// the Green-Lagrange membrane strain is E = (C - I) / 2 with principal values (lambda^2 - 1) / 2. The engineering
// principal strain lambda - 1 is directly comparable with the cloth solver's edge strain (len - rest) / rest.
//
// What this is NOT: a 3D tissue strain. A triangle surface gives only the in-plane (membrane) state of the mesh
// surface; thickness change, through-thickness shear and sliding of skin over underlying tissue are not represented.
// Applied to an animated SMPL body it measures how the skinned mesh surface deforms, not how human skin deforms.
//
// Degeneracy: a reference triangle with area below `minReferenceArea` or a sliver (height / longest edge below
// `minReferenceShape`), or a current triangle whose area ratio falls
// below `minAreaRatio`, is reported as degenerate (no stretches are produced) instead of returning extreme values.
// Orientation flips cannot be detected from one triangle in 3D (any orientation is a rotation away), so they are not
// classified here.
#include "../geometry/Mesh.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace clo3d {

struct SurfaceStrain {
    bool degenerate = true;
    float lambda1 = 1.0f;       // major principal stretch (current length / reference length)
    float lambda2 = 1.0f;       // minor principal stretch
    float areaRatio = 1.0f;     // current area / reference area (= lambda1 * lambda2)
    Vec3 majorDirectionReference{0.0f};   // unit major principal direction in the reference configuration
    Vec3 majorDirectionCurrent{0.0f};     // the same material direction in the current configuration (unit)
    float greenMajor() const { return 0.5f * (lambda1 * lambda1 - 1.0f); }
    float greenMinor() const { return 0.5f * (lambda2 * lambda2 - 1.0f); }
    float anisotropy() const { return lambda2 > 0.0f ? lambda1 / lambda2 : 0.0f; }
};

struct SurfaceStrainOptions {
    float minReferenceArea = 1e-12f;   // m^2
    float minReferenceShape = 1e-4f;   // minimum height / longest edge of the reference triangle
    float minAreaRatio = 1e-3f;
};

inline SurfaceStrain triangleSurfaceStrain(const Vec3& A0, const Vec3& B0, const Vec3& C0, const Vec3& A, const Vec3& B, const Vec3& C,
                                           const SurfaceStrainOptions& opt = {}) {
    SurfaceStrain s;
    const Vec3 u0 = B0 - A0, v0 = C0 - A0;
    const Vec3 n0raw = glm::cross(u0, v0);
    const float area0 = 0.5f * glm::length(n0raw);
    const float lu = glm::length(u0);
    const float longest = std::max({lu, glm::length(v0), glm::length(C0 - B0)});
    // Absolute floor, and a scale-free sliver test (2 area / longest edge^2 is the height-to-length ratio).
    if (!(area0 > opt.minReferenceArea) || !(lu > 0.0f) || !(2.0f * area0 > opt.minReferenceShape * longest * longest)) return s;
    const Vec3 e1 = u0 / lu;
    const Vec3 n0 = n0raw / (2.0f * area0);
    const Vec3 e2 = glm::cross(n0, e1);
    // D0 = [a b; c d] with columns = reference edges u0, v0 in (e1, e2).
    const double a = glm::dot(u0, e1), b = glm::dot(v0, e1), c = glm::dot(u0, e2), d = glm::dot(v0, e2);
    const double det = a * d - b * c;   // = 2 * area0 > 0
    if (!(det > 0.0)) return s;
    const double ia = d / det, ib = -b / det, ic = -c / det, id = a / det;   // D0^-1
    const Vec3 u = B - A, v = C - A;
    // F columns: F = [u v] D0^-1  ->  f1 = u*ia + v*ic, f2 = u*ib + v*id
    const glm::dvec3 du(u), dv(v);
    const glm::dvec3 f1 = du * ia + dv * ic, f2 = du * ib + dv * id;
    const double c11 = glm::dot(f1, f1), c12 = glm::dot(f1, f2), c22 = glm::dot(f2, f2);
    const double tr = c11 + c22, dt = c11 * c22 - c12 * c12;
    const double disc = std::sqrt(std::max(0.0, 0.25 * tr * tr - dt));
    const double l1sq = 0.5 * tr + disc, l2sq = std::max(0.0, 0.5 * tr - disc);
    const double area = std::sqrt(std::max(0.0, dt));   // = lambda1 * lambda2
    if (!(area > opt.minAreaRatio)) { s.areaRatio = static_cast<float>(area); return s; }
    s.degenerate = false;
    s.lambda1 = static_cast<float>(std::sqrt(l1sq));
    s.lambda2 = static_cast<float>(std::sqrt(l2sq));
    s.areaRatio = static_cast<float>(area);
    // Major eigenvector of C in the (e1, e2) basis.
    double x, y;
    if (std::abs(c12) > 1e-15 * std::max(1.0, tr)) { x = l1sq - c22; y = c12; }
    else if (c11 >= c22) { x = 1.0; y = 0.0; }
    else { x = 0.0; y = 1.0; }
    const double nrm = std::sqrt(x * x + y * y);
    x /= nrm; y /= nrm;
    s.majorDirectionReference = glm::normalize(static_cast<float>(x) * e1 + static_cast<float>(y) * e2);
    const glm::dvec3 cur = f1 * x + f2 * y;
    const double lc = glm::length(cur);
    s.majorDirectionCurrent = lc > 0.0 ? Vec3(cur / lc) : Vec3(0.0f);
    return s;
}

// Per-triangle surface strain of a whole mesh (same topology and vertex order in both configurations).
inline std::vector<SurfaceStrain> meshSurfaceStrain(const std::vector<Vec3>& reference, const std::vector<Vec3>& current,
                                                    const std::vector<uint32_t>& indices, const SurfaceStrainOptions& opt = {}) {
    std::vector<SurfaceStrain> out(indices.size() / 3);
    if (reference.size() != current.size()) return out;   // every entry stays degenerate
    for (size_t t = 0; t < out.size(); ++t) {
        const uint32_t i = indices[3 * t], j = indices[3 * t + 1], k = indices[3 * t + 2];
        if (i >= reference.size() || j >= reference.size() || k >= reference.size()) continue;
        out[t] = triangleSurfaceStrain(reference[i], reference[j], reference[k], current[i], current[j], current[k], opt);
    }
    return out;
}

} // namespace clo3d
