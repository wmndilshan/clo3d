// The opt-in closed-form bending gradient (XPBDConstraintSolver::solveBendingAnalytic) must match the gradient of
// the same dihedral-angle constraint that the default solveBending path differentiates numerically.
// Reference: central differences of a double-precision replica of XPBDConstraintSolver::dihedralAngle (float
// differences of acos are too noisy to serve as ground truth).
#include "physics/XPBDClothSolver.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <random>

using namespace clo3d;

namespace {
double dihedralD(const glm::dvec3& p1, const glm::dvec3& p2, const glm::dvec3& p3, const glm::dvec3& p4) {
    const glm::dvec3 e = p2 - p1;
    glm::dvec3 n1 = glm::cross(p2 - p1, p3 - p1), n2 = glm::cross(p4 - p1, p2 - p1);
    n1 /= glm::length(n1); n2 /= glm::length(n2);
    const double angle = std::acos(glm::clamp(glm::dot(n1, n2), -1.0, 1.0));
    return glm::dot(glm::cross(n1, n2), e) < 0.0 ? -angle : angle;
}
} // namespace

int main() {
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> U(-1.0f, 1.0f);
    float worstGradient = 0.0f, worstUpdate = 0.0f, worstReplica = 0.0f;
    int tested = 0;
    for (int k = 0; k < 500; ++k) {
        const Vec3 p1(0.0f), p2(1.0f + 0.3f * U(rng), 0.2f * U(rng), 0.2f * U(rng));
        const Vec3 p3(U(rng), 0.4f + 0.6f * std::abs(U(rng)), U(rng)), p4(U(rng), -0.4f - 0.6f * std::abs(U(rng)), U(rng));
        const float angle = XPBDConstraintSolver::dihedralAngle(p1, p2, p3, p4);
        if (std::abs(std::abs(angle) - 3.14159265f) < 0.2f || std::abs(angle) < 0.05f) continue;   // wrap at +-pi; acos' is singular at 0
        worstReplica = std::max(worstReplica, static_cast<float>(std::abs(dihedralD(p1, p2, p3, p4) - angle)));
        Vec3 analytic[4];
        CLO3D_CHECK(XPBDConstraintSolver::bendingGradient(p1, p2, p3, p4, analytic));
        for (int i = 0; i < 4; ++i) {
            for (int axis = 0; axis < 3; ++axis) {
                glm::dvec3 Q[4] = {p1, p2, p3, p4}, M[4] = {p1, p2, p3, p4};
                const double h = 1e-6;
                Q[i][axis] += h; M[i][axis] -= h;
                const double fd = (dihedralD(Q[0], Q[1], Q[2], Q[3]) - dihedralD(M[0], M[1], M[2], M[3])) / (2.0 * h);
                const double scale = std::max(1.0, static_cast<double>(glm::length(analytic[i])));
                worstGradient = std::max(worstGradient, static_cast<float>(std::abs(fd - analytic[i][axis]) / scale));
            }
        }
        // One solve of each path from the same state produces (nearly) the same correction.
        std::vector<Vec3> a = {p1, p2, p3, p4}, b = a;
        const std::vector<float> w = {1.0f, 1.0f, 1.0f, 1.0f};
        XPBDBendingConstraintData ca{0, 1, 2, 3, 0.0f, 1e-6f, 0.0f}, cb = ca;
        XPBDConstraintSolver::solveBending(ca, a, w, 1.0f / 240.0f);
        XPBDConstraintSolver::solveBendingAnalytic(cb, b, w, 1.0f / 240.0f);
        for (int i = 0; i < 4; ++i) worstUpdate = std::max(worstUpdate, glm::length(a[i] - b[i]));
        ++tested;
    }
    std::printf("tested=%d replica_error=%.2e worst_relative_gradient_error=%.2e worst_update_difference=%.2e m\n",
                tested, worstReplica, worstGradient, worstUpdate);
    CLO3D_CHECK(tested > 300);
    CLO3D_CHECK(worstReplica < 1e-4f);
    CLO3D_CHECK(worstGradient < 1e-4f);
    CLO3D_CHECK(worstUpdate < 2e-3f);
    std::puts("PASS: analytic bending gradient matches the dihedral-angle constraint gradient");
    return 0;
}
