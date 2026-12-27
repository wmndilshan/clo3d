// ClothCrossingGuard: cloth does not pass through cloth within a substep (phase 20).
//   1. a vertex and an edge carried through a triangle / an edge are stopped on their own side
//   2. cloth carried along together is not touched, however far it moves (a standing plane would stop it)
//   3. held points keep their motion and the free side gives way; where only held points cross, it is reported
//   4. sewn points stay together; a shortened particle keeps the direction of its velocity
//   5. cloth that already crosses may separate
//   6. random crumpled sheets thrown at each other: never a new crossing, and with the guard off many
#include "physics/ClothCrossingGuard.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <random>

using namespace clo3d;
namespace {
std::vector<uint32_t> identity(size_t n) { std::vector<uint32_t> r(n); for (uint32_t i = 0; i < n; ++i) r[i] = i; return r; }
ClothCrossingGuard guard(const std::vector<uint32_t>& I, const std::vector<uint8_t>& layer, std::vector<uint8_t> self = {}, std::vector<uint32_t> weld = {}) {
    ClothCrossingGuard g;
    g.setup(I, layer, self, weld.empty() ? identity(layer.size()) : weld);
    return g;
}
size_t crossings(const std::vector<uint32_t>& I, const std::vector<uint8_t>& layer, const std::vector<Vec3>& X, std::vector<uint8_t> self = {}) {
    ClothCrossingGuard g = guard(I, layer, self);
    g.findTangles(X);
    return g.crossings();
}
// A large triangle in z = 0 (layer 0) and a small one above it (layer 1).
const std::vector<uint32_t> kTwo = {0, 1, 2, 3, 4, 5};
const std::vector<uint8_t> kLayers = {0, 0, 0, 1, 1, 1};
const std::vector<Vec3> kAbove = {{-0.05f, -0.05f, 0}, {0.05f, -0.05f, 0}, {0, 0.05f, 0}, {-0.01f, -0.01f, 0.003f}, {0.01f, -0.01f, 0.004f}, {0, 0.01f, 0.005f}};

void stops() {
    std::vector<Vec3> P = kAbove, prev = kAbove;
    for (int k = 3; k < 6; ++k) P[k].z -= 0.02f;   // right through, no triangle crosses at the end: only the path shows it
    CLO3D_CHECK(crossings(kTwo, kLayers, P) == 0);
    auto g = guard(kTwo, kLayers);
    g.findTangles(kAbove);
    const auto st = g.apply(kAbove, P, prev, std::vector<float>(6, 1.0f));
    for (int k = 3; k < 6; ++k) CLO3D_CHECK(P[k].z > 0.0f && P[k].z < kAbove[k].z);
    CLO3D_CHECK(st.shortened >= 3 && st.unresolved == 0 && st.unguarded == 0);
    // Two crossing edges, passing each other far from every vertex.
    const std::vector<Vec3> X = {{-0.05f, 0, 0}, {0.05f, 0, 0}, {0, 0.001f, -0.08f}, {0, -0.05f, 0.002f}, {0, 0.05f, 0.002f}, {0.001f, 0, 0.08f}};
    P = prev = X;
    for (int k = 3; k < 6; ++k) P[k].z -= 0.005f;
    CLO3D_CHECK(crossings(kTwo, kLayers, X) == 0 && crossings(kTwo, kLayers, P) > 0);
    g.findTangles(X);
    g.apply(X, P, prev, std::vector<float>(6, 1.0f));
    CLO3D_CHECK(crossings(kTwo, kLayers, P) == 0);
}

void together() {
    std::vector<Vec3> P = kAbove, prev = kAbove;
    for (auto& p : P) p += Vec3(0.01f, 0.02f, 0.5f);
    for (int k = 3; k < 6; ++k) P[k].z -= 0.001f;   // and 1 mm closer
    const std::vector<Vec3> before = P;
    auto g = guard(kTwo, kLayers);
    g.findTangles(kAbove);
    const auto st = g.apply(kAbove, P, prev, std::vector<float>(6, 1.0f));
    CLO3D_CHECK(P == before && prev == kAbove && st.shortened == 0 && st.pairs > 0);
    // Too close by 2 mm: the leading side is cut by that, not stopped.
    for (int k = 3; k < 6; ++k) P[k].z -= 0.005f;
    g.apply(kAbove, P, prev, std::vector<float>(6, 1.0f));
    for (int k = 0; k < 6; ++k) CLO3D_CHECK(P[k].z > 0.48f);
    CLO3D_CHECK(P[3].z > P[0].z);
}

void held() {
    std::vector<Vec3> P = kAbove, prev = kAbove;
    for (int k = 0; k < 3; ++k) P[k].z += 0.02f;   // the held triangle rises through the free one, which cannot give way
    auto g = guard(kTwo, kLayers);
    g.findTangles(kAbove);
    const auto st = g.apply(kAbove, P, prev, {0, 0, 0, 1, 1, 1});
    CLO3D_CHECK(st.unguarded > 0 && P[0].z == 0.02f && P[3] == kAbove[3]);
    P = prev = kAbove;
    g.findTangles(kAbove);   // a new frame: a pair that had to cross is left out until then
    for (int k = 3; k < 6; ++k) P[k].z -= 0.02f;
    g.apply(kAbove, P, prev, {0, 0, 0, 1, 1, 1});
    for (int k = 3; k < 6; ++k) CLO3D_CHECK(P[k].z > 0.0f);
    CLO3D_CHECK(P[0].z == 0.0f);
}

// What the body pushes keeps its motion and pushes the cloth against it ahead of it, without giving that a velocity.
void body() {
    std::vector<Vec3> P = kAbove, prev = kAbove;
    for (int k = 3; k < 6; ++k) P[k].z -= 0.02f;
    auto g = guard(kTwo, kLayers);
    g.findTangles(kAbove);
    const auto st = g.apply(kAbove, P, prev, std::vector<float>(6, 1.0f), [](size_t i, const Vec3& x) { return i == 4 && x.z > -0.015f; });
    CLO3D_CHECK(st.yielded == 1 && std::fabs(P[4].z + 0.016f) < 1e-6f && st.unresolved == 0 && st.unguarded > 0);   // 16 mm through: too far to push
    P = prev = kAbove;
    for (int k = 3; k < 6; ++k) P[k].z -= 0.008f;
    g.findTangles(kAbove);
    const auto near = g.apply(kAbove, P, prev, std::vector<float>(6, 1.0f), [](size_t i, const Vec3&) { return i >= 3; });
    for (int k = 3; k < 6; ++k) CLO3D_CHECK(std::fabs(P[k].z - (kAbove[k].z - 0.008f)) < 1e-6f);
    CLO3D_CHECK(near.yielded == 3 && near.pushed == 3 && near.unguarded == 0 && crossings(kTwo, kLayers, P) == 0);
    for (int k = 0; k < 3; ++k) CLO3D_CHECK(P[k].z < -0.005f && glm::length(P[k] - prev[k]) < 1e-6f);
}

// Cloth between the body and cloth the body pushes: it may be crossed, but the guard never puts it into the body.
void neverIntoTheBody() {
    std::vector<Vec3> P = kAbove, prev = kAbove;
    for (int k = 3; k < 6; ++k) P[k].z -= 0.008f;
    auto g = guard(kTwo, kLayers);
    g.findTangles(kAbove);
    g.apply(kAbove, P, prev, std::vector<float>(6, 1.0f), [](size_t i, const Vec3& x) { return i >= 3 || x.z < -0.001f; });
    for (int k = 0; k < 3; ++k) CLO3D_CHECK(P[k].z >= -0.001f);
    std::mt19937 rng(11);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    size_t yielded = 0;
    for (int trial = 0; trial < 2000; ++trial) {
        std::vector<Vec3> end = kAbove;
        for (Vec3& x : end) x += 0.012f * Vec3(u(rng), u(rng), u(rng));
        const auto inside = [](size_t, const Vec3& x) { return x.z < -0.002f; };
        P = end; prev = kAbove;
        auto h = guard(kTwo, kLayers);
        h.findTangles(kAbove);
        yielded += h.apply(kAbove, P, prev, std::vector<float>(6, 1.0f), inside).yielded;
        for (size_t i = 0; i < 6; ++i) CLO3D_CHECK(!inside(i, P[i]) || P[i] == end[i]);   // inside only where the solver itself put it
    }
    CLO3D_CHECK(yielded > 0);
}

void sewn() {
    // The falling triangle is sewn to a second one beside the large one: the free one follows at the stitch.
    std::vector<Vec3> X = kAbove;
    X.insert(X.end(), {X[4], {0.09f, -0.01f, 0.004f}, {0.09f, 0.01f, 0.004f}});
    const std::vector<uint32_t> I = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    const std::vector<uint8_t> layer = {0, 0, 0, 1, 1, 1, 1, 1, 1};
    std::vector<uint32_t> weld = identity(9);
    weld[6] = 4;
    std::vector<Vec3> P = X, prev = X;
    for (int k = 3; k < 9; ++k) P[k] += Vec3(0.002f, 0.0f, -0.02f);
    auto g = guard(I, layer, {}, weld);
    g.findTangles(X);
    g.apply(X, P, prev, std::vector<float>(9, 1.0f));
    CLO3D_CHECK(P[4] == P[6] && P[4].z > 0.0f);
    const Vec3 v = P[4] - prev[4];
    CLO3D_CHECK(v.z < 0.0f && glm::length(glm::cross(glm::normalize(v), glm::normalize(Vec3(0.002f, 0, -0.02f)))) < 1e-3f);
}

void untangles() {
    std::vector<Vec3> X = kAbove;
    X[5].z = -0.004f;   // one corner through the large triangle
    CLO3D_CHECK(crossings(kTwo, kLayers, X) > 0);
    std::vector<Vec3> P = X, prev = X;
    P[5].z = 0.004f;
    auto g = guard(kTwo, kLayers);
    g.findTangles(X);
    g.apply(X, P, prev, std::vector<float>(6, 1.0f));
    CLO3D_CHECK(P[5].z == 0.004f && crossings(kTwo, kLayers, P) == 0);
}

void sheets() {
    constexpr int N = 12;
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    size_t without = 0, with = 0, shortened = 0, unresolved = 0, standing = 0;
    double ms = 0.0;
    for (int trial = 0; trial < 40; ++trial) {
        std::vector<Vec3> X;
        std::vector<uint32_t> I;
        std::vector<uint8_t> layer;
        for (int s = 0; s < 3; ++s) {
            const uint32_t base = static_cast<uint32_t>(X.size());
            for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
                X.push_back(Vec3(0.02f * x, 0.02f * y, 0.012f * s + 0.004f * std::sin(0.9f * x + trial) + 0.0012f * u(rng)) + Vec3(0.3f, 1.2f, 0.1f));
                layer.push_back(static_cast<uint8_t>(s));
            }
            for (int y = 0; y + 1 < N; ++y) for (int x = 0; x + 1 < N; ++x) {
                const uint32_t a = base + y * N + x;
                I.insert(I.end(), {a, a + 1, a + N, a + 1, a + N + 1, a + N});
            }
        }
        CLO3D_CHECK(crossings(I, layer, X, {0, 1, 2}) == 0);
        auto g = guard(I, layer, {0, 1, 2});
        const std::vector<float> w(X.size(), 1.0f);
        std::vector<Vec3> free = X;
        for (int step = 0; step < 6; ++step) {   // every particle thrown up to 9 mm any way, on top of a common 20 mm
            std::vector<Vec3> P = X, prev = X;
            for (size_t i = 0; i < P.size(); ++i) { const Vec3 d = Vec3(0.02f, 0, 0.004f) + 0.009f * Vec3(u(rng), u(rng), u(rng)); P[i] += d; free[i] += d; }
            g.findTangles(X);
            CLO3D_CHECK(g.crossings() == 0);
            const auto st = g.apply(X, P, prev, w);
            shortened += st.shortened; unresolved += st.unresolved; standing += st.standing; ms += st.milliseconds;
            X = P;
            with += crossings(I, layer, X, {0, 1, 2});
        }
        without += crossings(I, layer, free, {0, 1, 2});
    }
    std::printf("SHEETS 240 substeps: crossings with the guard %zu, without it %zu; %zu particles shortened, %zu standing planes, %zu unresolved, %.2f ms per substep\n", with, without, shortened, standing, unresolved, ms / 240.0);
    CLO3D_CHECK(with == 0 && unresolved == 0 && without > 1000);
}
}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    stops(); together(); held(); body(); neverIntoTheBody(); sewn(); untangles(); sheets();
    std::printf("test_cloth_crossing_guard passed\n");
    return 0;
}
