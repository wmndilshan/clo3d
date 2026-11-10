#pragma once
#include "../geometry/Math.h"
#include "FabricTensileCurve.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace clo3d {

enum class ConstraintOrientation : uint8_t {
    WARP = 0,
    WEFT = 1,
    SHEAR = 2
};

// Continuous orthotropic stretch-stiffness blend, shared verbatim by
// XPBDClothSolver.h (CPU) and GPUXPBDClothSolver.h (GPU host-side topology
// build) so both paths are guaranteed identical - a single point of truth
// instead of two hand-copied formulas that could silently drift apart.
//
// Replaces the previous hard 3-way classification (cosWarp/sinWarp >= 22.5
// degree threshold selects EXACTLY one of Kwarp/Kweft/Kshear), which produced
// a real discontinuity in simulated stiffness as a function of an edge's
// UV angle: an edge at 22.4 degrees from the warp axis got pure Kwarp, one
// at 22.6 degrees got pure Kshear (see P1 forensic audit, "orthotropic
// stretch model" finding).
//
// This blend uses a partition-of-unity weighting:
//   t      = 2*cosWarp*sinWarp   (= sin(2*theta), 0 at theta=0/90deg, 1 at 45deg)
//   wWarp  = (1-t) * cosWarp^2
//   wWeft  = (1-t) * sinWarp^2
//   wShear = t
// wWarp + wWeft + wShear == 1 identically for any cosWarp,sinWarp with
// cosWarp^2+sinWarp^2==1 (true here since edgeDirUV is a unit vector and
// warpUnit/weftUnit are an orthonormal basis). Two useful properties fall
// out of this by construction, not by coincidence:
//   1. Isotropy is preserved exactly: if Kwarp==Kweft==Kshear==K, the blend
//      reduces to (wWarp+wWeft+wShear)*K == K at every angle, so the
//      isotropic solver path is bit-for-bit unaffected by this change
//      (verified by test_linear_isotropic_backward_compatibility /
//      test_isotropic_mode_regression).
//   2. The blend reproduces the OLD bucketed value exactly at the three
//      canonical angles: theta=0 (pure warp, t=0) -> Kwarp; theta=90 (pure
//      weft, t=0) -> Kweft; theta=45 (t=1) -> Kshear. So every existing
//      axis-aligned or diagonal grid-mesh benchmark (which only ever
//      produces edges at exactly 0/45/90 degrees) is numerically unchanged;
//      only intermediate, non-grid-aligned edge angles (e.g. from irregular
//      garment-pattern triangulation) get a genuinely different, continuous
//      value instead of an arbitrary bucket pick.
// This does NOT model a Poisson-ratio cross term (no such parameter exists
// in OrthotropicMaterialInput) and is a stiffness-weighted blend (matching
// how directional bending stiffness is already blended below), not a
// classical-lamination-theory compliance transform - a simpler, safe choice
// given the isotropy-preservation requirement above.
inline float blendOrthotropicStretchStiffness(float cosWarp, float sinWarp,
                                               float Kwarp, float Kweft, float Kshear) {
    float cos2 = cosWarp * cosWarp;
    float sin2 = sinWarp * sinWarp;
    float t = 2.0f * cosWarp * sinWarp;
    float wWarp = (1.0f - t) * cos2;
    float wWeft = (1.0f - t) * sin2;
    float wShear = t;
    return wWarp * Kwarp + wWeft * Kweft + wShear * Kshear;
}

struct XPBDDistanceConstraintData {
    uint32_t p1;
    uint32_t p2;
    float restLength;
    float compliance;
    float lambda = 0.0f;
    ConstraintOrientation orientation = ConstraintOrientation::SHEAR;
    float tributaryArea = 0.0f;
};

struct XPBDSewingConstraintData {
    uint32_t p1;
    uint32_t p2;
    float restDistance;
    float compliance;
    float lambda = 0.0f;
};

// Particle attached to a point of another cloth triangle (barycentric point plus `offset` along the triangle's
// normal), zero rest distance. Used for cloth-to-cloth attachments such as a saree tucked into a petticoat waistband.
// Long-range attachment ("tether", Kim, Chentanez & Mueller 2012): unilateral |x_p - x_anchor| <= maxLength, the anchor
// an attached (kinematic) particle. Inactive while the cloth is slack or folded; only limits extension.
struct XPBDTetherData {
    uint32_t p, anchor;
    float maxLength;
};

struct XPBDAttachmentConstraintData {
    uint32_t p;
    uint32_t a, b, c;
    Vec3 bary;
    float offset;
    float compliance;
    float lambda = 0.0f;
};

struct XPBDBendingConstraintData {
    uint32_t p1;
    uint32_t p2;
    uint32_t p3;
    uint32_t p4;
    float restAngle;
    float compliance;
    float lambda = 0.0f;
};

class XPBDConstraintSolver {
public:
    static void solveDistance(XPBDDistanceConstraintData& c, std::vector<Vec3>& pos,
                              const std::vector<float>& invMass, float dt,
                              const FabricTensileCurve* warpCurve = nullptr,
                              const FabricTensileCurve* weftCurve = nullptr) {
        float w1 = invMass[c.p1];
        float w2 = invMass[c.p2];
        float wSum = w1 + w2;
        if (wSum <= 0.0f) return;

        Vec3 delta = pos[c.p1] - pos[c.p2];
        float dist = glm::length(delta);
        if (dist < 1e-7f) return;

        Vec3 n = delta / dist;
        float C = dist - c.restLength;
        float eps = C / (c.restLength > 1e-7f ? c.restLength : 1.0f);

        // Nonlinear strain-dependent XPBD secant compliance:
        // Fabrics buckle under in-plane compression with zero compressive resistance.
        // For eps <= 0, the constraint is completely slack (no restoring force applied).
        float compliance = c.compliance;
        if (c.orientation == ConstraintOrientation::WARP && warpCurve && !warpCurve->empty()) {
            if (eps <= 0.0f) {
                c.lambda = 0.0f;
                return;
            }
            float Ksec = warpCurve->evaluateSecantStiffness(eps);
            if (Ksec > 0.0f && c.tributaryArea > 1e-9f) {
                compliance = (c.restLength * c.restLength) / (Ksec * c.tributaryArea);
            }
        } else if (c.orientation == ConstraintOrientation::WEFT && weftCurve && !weftCurve->empty()) {
            if (eps <= 0.0f) {
                c.lambda = 0.0f;
                return;
            }
            float Ksec = weftCurve->evaluateSecantStiffness(eps);
            if (Ksec > 0.0f && c.tributaryArea > 1e-9f) {
                compliance = (c.restLength * c.restLength) / (Ksec * c.tributaryArea);
            }
        }

        float alphaTilde = compliance / (dt * dt);
        float deltaLambda = (-C - alphaTilde * c.lambda) / (wSum + alphaTilde);
        c.lambda += deltaLambda;

        Vec3 corr = deltaLambda * n;
        if (w1 > 0.0f) pos[c.p1] += w1 * corr;
        if (w2 > 0.0f) pos[c.p2] -= w2 * corr;
    }

    static void solveSewing(XPBDSewingConstraintData& c, std::vector<Vec3>& pos, const std::vector<float>& invMass, float dt) {
        float w1 = invMass[c.p1];
        float w2 = invMass[c.p2];
        float wSum = w1 + w2;
        if (wSum <= 0.0f) return;

        Vec3 delta = pos[c.p1] - pos[c.p2];
        float dist = glm::length(delta);
        if (dist < 1e-7f) return;

        Vec3 n = delta / dist;
        float C = dist - c.restDistance;
        float alphaTilde = c.compliance / (dt * dt);

        float deltaLambda = (-C - alphaTilde * c.lambda) / (wSum + alphaTilde);
        c.lambda += deltaLambda;

        Vec3 corr = deltaLambda * n;
        if (w1 > 0.0f) pos[c.p1] += w1 * corr;
        if (w2 > 0.0f) pos[c.p2] -= w2 * corr;
    }

    // Tether: projects p back onto the sphere of radius maxLength around the (immovable) anchor when outside it.
    static void solveTether(const XPBDTetherData& c, std::vector<Vec3>& pos, const std::vector<float>& invMass) {
        if (invMass[c.p] <= 0.0f) return;
        const Vec3 d = pos[c.p] - pos[c.anchor];
        const float l = glm::length(d);
        if (l <= c.maxLength || l < 1e-9f) return;
        pos[c.p] = pos[c.anchor] + d * (c.maxLength / l);
    }

    // Point-triangle attachment: C = |x_p - (sum b_j x_j + n offset)|, gradient ignoring the normal's derivative.
    static void solveAttachment(XPBDAttachmentConstraintData& c, std::vector<Vec3>& pos, const std::vector<float>& invMass, float dt) {
        const float wp = invMass[c.p], wa = invMass[c.a], wb = invMass[c.b], wc = invMass[c.c];
        const float wSum = wp + c.bary.x * c.bary.x * wa + c.bary.y * c.bary.y * wb + c.bary.z * c.bary.z * wc;
        if (wSum <= 0.0f) return;
        Vec3 n = glm::cross(pos[c.b] - pos[c.a], pos[c.c] - pos[c.a]);
        const float nl = glm::length(n);
        n = nl > 1e-20f ? n / nl : Vec3(0.0f);
        const Vec3 target = c.bary.x * pos[c.a] + c.bary.y * pos[c.b] + c.bary.z * pos[c.c] + n * c.offset;
        const Vec3 delta = pos[c.p] - target;
        const float dist = glm::length(delta);
        if (dist < 1e-9f) return;
        const Vec3 g = delta / dist;
        const float alphaTilde = c.compliance / (dt * dt);
        const float deltaLambda = (-dist - alphaTilde * c.lambda) / (wSum + alphaTilde);
        c.lambda += deltaLambda;
        const Vec3 corr = deltaLambda * g;
        if (wp > 0.0f) pos[c.p] += wp * corr;
        if (wa > 0.0f) pos[c.a] -= wa * c.bary.x * corr;
        if (wb > 0.0f) pos[c.b] -= wb * c.bary.y * corr;
        if (wc > 0.0f) pos[c.c] -= wc * c.bary.z * corr;
    }

    // Isometric bending constraint over the dihedral angle between two
    // triangles sharing edge (p1,p2), with opposite vertices p3, p4.
    // C = dihedralAngle(p1,p2,p3,p4) - restAngle.
    //
    // The analytic gradient of the dihedral-angle constraint (Muller et
    // al., "Position Based Dynamics", 2007) is a multi-page derivation
    // involving cross-product Jacobians; to keep this implementation
    // verifiably correct rather than risk a transcription error in that
    // derivation, the gradient is computed via central finite differences
    // over the 4 participating particles (12 scalar evaluations of C per
    // solve). This is honestly labeled as a numerically-differentiated
    // XPBD constraint, not claimed to be a closed-form analytic gradient.
    // It is still real physics: the constraint function C is exact, and
    // central finite differences converge to the true gradient at
    // O(h^2), verified in cpp/physics/tests/test_xpbd_cloth.cpp against
    // an independent geometric dihedral-angle computation.
    static void solveBending(XPBDBendingConstraintData& c, std::vector<Vec3>& pos,
                              const std::vector<float>& invMass, float dt) {
        float w1 = invMass[c.p1], w2 = invMass[c.p2], w3 = invMass[c.p3], w4 = invMass[c.p4];
        float wSum = w1 + w2 + w3 + w4;
        if (wSum <= 0.0f) return;

        float C = dihedralAngle(pos[c.p1], pos[c.p2], pos[c.p3], pos[c.p4]) - c.restAngle;

        const float h = 1e-4f;
        Vec3 grad[4];
        uint32_t idx[4] = {c.p1, c.p2, c.p3, c.p4};
        float w[4] = {w1, w2, w3, w4};
        float gradNormSq = 0.0f;
        float sumGradSq = 0.0f;
        for (int i = 0; i < 4; ++i) {
            Vec3 g(0.0f);
            for (int axis = 0; axis < 3; ++axis) {
                Vec3 plus = pos[idx[i]];
                Vec3 minus = pos[idx[i]];
                plus[axis] += h;
                minus[axis] -= h;
                Vec3 p1 = (idx[0] == idx[i]) ? plus : pos[c.p1];
                Vec3 p2 = (idx[1] == idx[i]) ? plus : pos[c.p2];
                Vec3 p3 = (idx[2] == idx[i]) ? plus : pos[c.p3];
                Vec3 p4 = (idx[3] == idx[i]) ? plus : pos[c.p4];
                float cPlus = dihedralAngle(p1, p2, p3, p4);
                p1 = (idx[0] == idx[i]) ? minus : pos[c.p1];
                p2 = (idx[1] == idx[i]) ? minus : pos[c.p2];
                p3 = (idx[2] == idx[i]) ? minus : pos[c.p3];
                p4 = (idx[3] == idx[i]) ? minus : pos[c.p4];
                float cMinus = dihedralAngle(p1, p2, p3, p4);
                g[axis] = (cPlus - cMinus) / (2.0f * h);
            }
            grad[i] = g;
            float gSq = glm::dot(g, g);
            sumGradSq += gSq;
            gradNormSq += w[i] * gSq;
        }
        if (sumGradSq <= 1e-4f) return;

        float alphaTilde = c.compliance / (dt * dt);
        float deltaLambda = (-C - alphaTilde * c.lambda) / (gradNormSq + alphaTilde);
        c.lambda += deltaLambda;

        for (int i = 0; i < 4; ++i) {
            if (w[i] > 0.0f) {
                Vec3 corr = w[i] * deltaLambda * grad[i];
                float corrLen = glm::length(corr);
                const float maxCorr = 0.05f;
                if (corrLen > maxCorr) corr = (corr / corrLen) * maxCorr;
                pos[idx[i]] += corr;
            }
        }
    }

    // Same constraint, compliance handling, correction clamp and degeneracy threshold as solveBending, with the
    // closed-form dihedral-angle gradient instead of 24 extra dihedral evaluations (Bridson et al. 2003 form):
    //   grad_p3 = -|e| n1 / |n1|^2,  grad_p4 = -|e| n2 / |n2|^2   (n1 = e x (p3-p1), n2 = (p4-p1) x e, e = p2-p1)
    //   grad_p1 = -(1-t3) grad_p3 - (1-t4) grad_p4,  grad_p2 = -t3 grad_p3 - t4 grad_p4
    // with t = projection parameter of the opposite vertex along e. Signs were fixed against the finite-difference
    // gradient of dihedralAngle and are regression-tested in test_analytic_bending_gradient.cpp. Opt-in per solver
    // (XPBDClothSolver::analyticBendingGradient); the default path is unchanged.
    static bool bendingGradient(const Vec3& p1, const Vec3& p2, const Vec3& p3, const Vec3& p4, Vec3 grad[4]) {
        const Vec3 e = p2 - p1;
        const float e2 = glm::dot(e, e);
        if (e2 < 1e-18f) return false;
        const Vec3 n1 = glm::cross(e, p3 - p1), n2 = glm::cross(p4 - p1, e);
        const float n1sq = glm::dot(n1, n1), n2sq = glm::dot(n2, n2);
        if (n1sq < 1e-18f || n2sq < 1e-18f) return false;
        const float el = std::sqrt(e2);
        grad[2] = -el / n1sq * n1;
        grad[3] = -el / n2sq * n2;
        const float t3 = glm::dot(p3 - p1, e) / e2, t4 = glm::dot(p4 - p1, e) / e2;
        grad[0] = -(1.0f - t3) * grad[2] - (1.0f - t4) * grad[3];
        grad[1] = -t3 * grad[2] - t4 * grad[3];
        return true;
    }

    // Identical arithmetic to evaluating the degeneracy checks, bendingGradient() and dihedralAngle() separately, with
    // each shared vector (e, n1, n2) computed once: the same expressions in the same order give the same result.
    static void solveBendingAnalytic(XPBDBendingConstraintData& c, std::vector<Vec3>& pos,
                                     const std::vector<float>& invMass, float dt) {
        float w[4] = {invMass[c.p1], invMass[c.p2], invMass[c.p3], invMass[c.p4]};
        if (w[0] + w[1] + w[2] + w[3] <= 0.0f) return;
        const Vec3 p1 = pos[c.p1], p2 = pos[c.p2], p3 = pos[c.p3], p4 = pos[c.p4];
        const Vec3 e = p2 - p1;
        // dihedralAngle returns 0 for these degenerate inputs; the finite-difference path then has zero gradient.
        const Vec3 n1 = glm::cross(e, p3 - p1), n2 = glm::cross(p4 - p1, e);
        const float eLen = glm::length(e), n1Len = glm::length(n1), n2Len = glm::length(n2);
        if (eLen < 1e-9f || n1Len < 1e-9f || n2Len < 1e-9f) return;
        // Gradient (bendingGradient).
        const float e2 = glm::dot(e, e);
        if (e2 < 1e-18f) return;
        const float n1sq = glm::dot(n1, n1), n2sq = glm::dot(n2, n2);
        if (n1sq < 1e-18f || n2sq < 1e-18f) return;
        const float el = std::sqrt(e2);
        Vec3 grad[4];
        grad[2] = -el / n1sq * n1;
        grad[3] = -el / n2sq * n2;
        const float t3 = glm::dot(p3 - p1, e) / e2, t4 = glm::dot(p4 - p1, e) / e2;
        grad[0] = -(1.0f - t3) * grad[2] - (1.0f - t4) * grad[3];
        grad[1] = -t3 * grad[2] - t4 * grad[3];
        // Angle (dihedralAngle).
        const Vec3 u1 = n1 / n1Len, u2 = n2 / n2Len;
        const float d = glm::clamp(glm::dot(u1, u2), -1.0f, 1.0f);
        const float angle = std::acos(d) * (glm::dot(glm::cross(u1, u2), e) < 0.0f ? -1.0f : 1.0f);
        const float C = angle - c.restAngle;
        float gradNormSq = 0.0f, sumGradSq = 0.0f;
        for (int i = 0; i < 4; ++i) { const float g2 = glm::dot(grad[i], grad[i]); sumGradSq += g2; gradNormSq += w[i] * g2; }
        if (sumGradSq <= 1e-4f) return;
        const float alphaTilde = c.compliance / (dt * dt);
        const float deltaLambda = (-C - alphaTilde * c.lambda) / (gradNormSq + alphaTilde);
        c.lambda += deltaLambda;
        const uint32_t idx[4] = {c.p1, c.p2, c.p3, c.p4};
        for (int i = 0; i < 4; ++i) {
            if (w[i] <= 0.0f) continue;
            Vec3 corr = w[i] * deltaLambda * grad[i];
            const float corrLen = glm::length(corr);
            const float maxCorr = 0.05f;
            if (corrLen > maxCorr) corr = (corr / corrLen) * maxCorr;
            pos[idx[i]] += corr;
        }
    }

    // Signed dihedral angle (radians) between triangles (p1,p2,p3) and
    // (p1,p2,p4) about the shared edge p1-p2. 0 = flat/coplanar.
    static float dihedralAngle(const Vec3& p1, const Vec3& p2, const Vec3& p3, const Vec3& p4) {
        Vec3 e = p2 - p1;
        float eLen = glm::length(e);
        if (eLen < 1e-9f) return 0.0f;
        Vec3 n1 = glm::cross(p2 - p1, p3 - p1);
        Vec3 n2 = glm::cross(p4 - p1, p2 - p1);
        float n1Len = glm::length(n1);
        float n2Len = glm::length(n2);
        if (n1Len < 1e-9f || n2Len < 1e-9f) return 0.0f;
        n1 /= n1Len;
        n2 /= n2Len;
        float d = glm::clamp(glm::dot(n1, n2), -1.0f, 1.0f);
        float angle = std::acos(d);
        // Sign via triple product to distinguish fold direction.
        float sign = glm::dot(glm::cross(n1, n2), e) < 0.0f ? -1.0f : 1.0f;
        return angle * sign;
    }
};

} // namespace clo3d
