// Fitted-state stretch metric (MotionClothHarness.h fitStateStretchP95, reported as stretch_fit_p95_worst), on
// constructed edge sets with known answers: no motion, uniform stretch, compression, the 95th-percentile order statistic
// (what it does and does not see), and the composition with fitted pre-tension (the reason the metric exists).
#include "MotionClothHarness.h"

using namespace clo3d;
using namespace clo3d::test;

static std::vector<XPBDDistanceConstraintData> chain(size_t n) {
    std::vector<XPBDDistanceConstraintData> C;
    for (uint32_t k = 0; k < n; ++k) C.push_back({2 * k, 2 * k + 1, 1.0f, 0.0f});
    return C;
}
// Positions with edge k of length len[k] along x.
static std::vector<Vec3> withLengths(const std::vector<float>& len) {
    std::vector<Vec3> X;
    for (size_t k = 0; k < len.size(); ++k) { X.push_back(Vec3(0.0f, static_cast<float>(k), 0.0f)); X.push_back(Vec3(len[k], static_cast<float>(k), 0.0f)); }
    return X;
}

int main() {
    std::vector<float> scratch;
    const size_t n = 100;
    const auto C = chain(n);
    // 1. Unchanged from the reference: 0.
    {
        const std::vector<float> ref(n, 0.8f);
        const float p = fitStateStretchP95(withLengths(ref), C, ref, scratch);
        std::printf("unchanged: %.6f\n", p);
        CLO3D_CHECK(std::abs(p) < 1e-6f);
    }
    // 2. Every edge 10% longer than its reference: 0.10 (relative to the reference, not to the constraint rest length 1.0).
    {
        const std::vector<float> ref(n, 0.8f), now(n, 0.88f);
        const float p = fitStateStretchP95(withLengths(now), C, ref, scratch);
        std::printf("uniform +10%%: %.6f\n", p);
        CLO3D_CHECK(std::abs(p - 0.10f) < 1e-5f);
    }
    // 3. Compression counts as zero.
    {
        const std::vector<float> ref(n, 1.0f), now(n, 0.7f);
        CLO3D_CHECK(fitStateStretchP95(withLengths(now), C, ref, scratch) == 0.0f);
    }
    // 4. Order statistic: index floor(0.95 (n - 1)) = 94 of 100 sorted values. Five edges at +50% do not move it; six do.
    //    A local concentration below 5% of the edges is therefore invisible to the p95 (stretch_max_worst reports it).
    {
        const std::vector<float> ref(n, 1.0f);
        std::vector<float> now(n, 1.0f);
        for (size_t k = 0; k < 5; ++k) now[k] = 1.5f;
        const float p5 = fitStateStretchP95(withLengths(now), C, ref, scratch);
        now[5] = 1.5f;
        const float p6 = fitStateStretchP95(withLengths(now), C, ref, scratch);
        std::printf("five edges at +50%%: %.3f, six: %.3f\n", p5, p6);
        CLO3D_CHECK(p5 == 0.0f && std::abs(p6 - 0.5f) < 1e-5f);
    }
    // 5. Pre-tension: rest (flat pattern) 1.0, fitted 1.10, now 1.21. Flat-pattern stretch 21%, fitted-state stretch 10%:
    //    (1 + flat) = (1 + fitted pre-tension) (1 + fitted-state stretch).
    {
        const std::vector<float> fittedLen(n, 1.10f), now(n, 1.21f);
        const auto X = withLengths(now);
        const float pFit = fitStateStretchP95(X, C, fittedLen, scratch);
        const std::vector<float> rest(n, 1.0f);
        const float pFlat = fitStateStretchP95(X, C, rest, scratch);
        std::printf("pre-tension: flat-pattern %.4f fitted-state %.4f\n", pFlat, pFit);
        CLO3D_CHECK(std::abs(pFit - 0.10f) < 1e-5f && std::abs(pFlat - 0.21f) < 1e-5f);
        CLO3D_CHECK(std::abs((1.0f + pFlat) - 1.10f * (1.0f + pFit)) < 1e-5f);
    }
    // 6. A slack fitted edge (shorter than rest) that the motion pulls back to rest counts as fitted-state stretch although
    //    it is not stretched over the flat pattern: the metric measures change from the fitted state, not tension.
    {
        const std::vector<float> fittedLen(n, 0.9f), now(n, 1.0f), rest(n, 1.0f);
        const auto X = withLengths(now);
        const float pFit = fitStateStretchP95(X, C, fittedLen, scratch), pFlat = fitStateStretchP95(X, C, rest, scratch);
        std::printf("slack fitted edges pulled to rest: fitted-state %.4f flat-pattern %.4f\n", pFit, pFlat);
        CLO3D_CHECK(pFit > 0.11f && pFlat == 0.0f);
    }
    std::puts("PASS: motion metrics");
    return 0;
}
