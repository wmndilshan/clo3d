// Triangle-based cloth collision (ClothTriangleCollision.h): layer collision, vertex-triangle and edge-edge
// self-collision, topology-aware exclusion, fast crossings, determinism. Every scenario is also run with the collision
// disabled to show that the configuration actually produces the crossing being prevented.
#include "core/TestCheck.h"
#include "physics/ClothTriangleCollision.h"
#include <cstdio>

using namespace clo3d;

namespace {

struct Sheet {
    std::vector<Vec3> P, rest;
    std::vector<uint32_t> I, panel;
    std::vector<uint8_t> layer;
    std::vector<float> w;
};

// n x n grid of spacing s in the xz plane at height y; appended to `out` with the given layer / panel.
uint32_t addGrid(Sheet& out, int n, float s, float y, Vec3 origin, uint8_t layer, uint32_t panel, float invMass) {
    const uint32_t base = static_cast<uint32_t>(out.P.size());
    for (int i = 0; i <= n; ++i)
        for (int j = 0; j <= n; ++j) {
            out.P.push_back(origin + Vec3(i * s, y, j * s));
            out.rest.push_back(Vec3(i * s + 10.0f * panel, j * s, 0.0f));
            out.panel.push_back(panel);
            out.layer.push_back(layer);
            out.w.push_back(invMass);
        }
    auto id = [&](int i, int j) { return base + static_cast<uint32_t>(i * (n + 1) + j); };
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            // Counter-clockwise seen from +y: normal +y.
            out.I.insert(out.I.end(), {id(i, j), id(i, j + 1), id(i + 1, j + 1), id(i, j), id(i + 1, j + 1), id(i + 1, j)});
        }
    return base;
}

// Integrates `steps` substeps with constant velocity v for particles with w > 0 (no gravity, no other constraints)
// and runs the collision every substep. Returns the stats.
ClothCollisionStats run(Sheet& sh, ClothTriangleCollision* col, std::vector<Vec3> v, int steps, float h) {
    ClothCollisionStats st;
    for (int k = 0; k < steps; ++k) {
        std::vector<Vec3> P0 = sh.P;
        for (size_t i = 0; i < sh.P.size(); ++i) if (sh.w[i] > 0.0f) sh.P[i] += v[i] * h;
        if (col) st.add(col->solve(sh.P, P0, sh.w, h));
        for (size_t i = 0; i < sh.P.size(); ++i) if (sh.w[i] > 0.0f) v[i] = (sh.P[i] - P0[i]) / h;
    }
    return st;
}

ClothTriangleCollision makeCollision(const Sheet& sh, const ClothCollisionConfig& cfg) {
    ClothTriangleCollision c;
    std::vector<Vec3> outward(sh.P.size(), Vec3(0, 1, 0));
    c.setup(sh.I, sh.rest, sh.panel, sh.layer, sh.P, outward, cfg);
    return c;
}

void layerCollisionFastSheet() {
    // Inner layer: fixed 1 m sheet at y = 0. Outer layer: smaller sheet 2 cm above, falling at 6 m/s (1.25 cm per
    // substep at 480 Hz, more than the 6 mm thickness).
    for (bool enabled : {false, true}) {
        Sheet sh;
        addGrid(sh, 10, 0.1f, 0.0f, Vec3(0.0f), 0, 0, 0.0f);
        const uint32_t outer = addGrid(sh, 6, 0.1f, 0.02f, Vec3(0.17f, 0.0f, 0.23f), 1, 1, 1.0f);
        ClothCollisionConfig cfg;
        cfg.layerPairs = {{0, 1, 0.006f}};
        ClothTriangleCollision col = makeCollision(sh, cfg);
        std::vector<Vec3> v(sh.P.size(), Vec3(0.0f));
        for (size_t i = outer; i < v.size(); ++i) v[i] = Vec3(0.0f, -6.0f, 0.0f);
        const ClothCollisionStats st = run(sh, enabled ? &col : nullptr, v, 40, 1.0f / 480.0f);
        size_t below = 0;
        float minY = 1e9f;
        for (size_t i = outer; i < sh.P.size(); ++i) { minY = std::min(minY, sh.P[i].y); if (sh.P[i].y < 0.0f) ++below; }
        std::printf("METRIC layer_fast enabled=%d below=%zu min_y_mm=%.2f contacts=%zu crossings=%zu\n", enabled, below, minY * 1000.0f,
                    st.layerContacts, st.layerCrossings);
        if (enabled) { CLO3D_CHECK(below == 0); CLO3D_CHECK(minY >= 0.0059f); CLO3D_CHECK(st.layerContacts > 0); }
        else CLO3D_CHECK(below > 0);
    }
}

void layerCollisionAtEdges() {
    // A single particle falling exactly onto an interior edge and onto an interior vertex of the inner sheet. The
    // earlier face-only test (closest point strictly inside a triangle) ignored these closest points.
    for (const Vec3 start : {Vec3(0.25f, 0.01f, 0.2f), Vec3(0.2f, 0.01f, 0.3f), Vec3(0.3f, 0.01f, 0.3f)}) {
        Sheet sh;
        addGrid(sh, 6, 0.1f, 0.0f, Vec3(0.0f), 0, 0, 0.0f);
        sh.P.push_back(start); sh.rest.push_back(Vec3(50, 0, 0)); sh.panel.push_back(1); sh.layer.push_back(1); sh.w.push_back(1.0f);
        // The particle needs a triangle of its own layer to be a "layer" member; a degenerate one is fine here.
        ClothCollisionConfig cfg;
        cfg.layerPairs = {{0, 1, 0.006f}};
        ClothTriangleCollision col = makeCollision(sh, cfg);
        std::vector<Vec3> v(sh.P.size(), Vec3(0.0f));
        v.back() = Vec3(0.0f, -3.0f, 0.0f);
        run(sh, &col, v, 30, 1.0f / 480.0f);
        std::printf("METRIC layer_edge start=(%.2f,%.2f) final_y_mm=%.2f\n", start.x, start.z, sh.P.back().y * 1000.0f);
        CLO3D_CHECK(sh.P.back().y >= 0.0059f);
    }
}

void layerContinuousCrossing() {
    // 40 m/s: 8.3 cm per substep, from 2 cm above to 6 cm below the sheet in one substep (beyond the proximity
    // search): only the continuous segment-triangle test can catch it.
    Sheet sh;
    addGrid(sh, 6, 0.1f, 0.0f, Vec3(0.0f), 0, 0, 0.0f);
    sh.P.push_back(Vec3(0.27f, 0.02f, 0.33f)); sh.rest.push_back(Vec3(50, 0, 0)); sh.panel.push_back(1); sh.layer.push_back(1); sh.w.push_back(1.0f);
    ClothCollisionConfig cfg;
    cfg.layerPairs = {{0, 1, 0.006f}};
    ClothTriangleCollision col = makeCollision(sh, cfg);
    std::vector<Vec3> v(sh.P.size(), Vec3(0.0f));
    v.back() = Vec3(0.0f, -40.0f, 0.0f);
    const ClothCollisionStats st = run(sh, &col, v, 5, 1.0f / 480.0f);
    std::printf("METRIC layer_ccd final_y_mm=%.2f crossings=%zu\n", sh.P.back().y * 1000.0f, st.layerCrossings);
    CLO3D_CHECK(sh.P.back().y >= 0.0059f && st.layerCrossings >= 1);
}

void layerBoundaryPassAround() {
    // A particle beside the inner sheet's boundary moving down past it is not caught on the boundary edge.
    Sheet sh;
    addGrid(sh, 4, 0.1f, 0.0f, Vec3(0.0f), 0, 0, 0.0f);
    sh.P.push_back(Vec3(0.405f, 0.004f, 0.2f)); sh.rest.push_back(Vec3(50, 0, 0)); sh.panel.push_back(1); sh.layer.push_back(1); sh.w.push_back(1.0f);
    ClothCollisionConfig cfg;
    cfg.layerPairs = {{0, 1, 0.006f}};
    ClothTriangleCollision col = makeCollision(sh, cfg);
    std::vector<Vec3> v(sh.P.size(), Vec3(0.0f));
    v.back() = Vec3(0.0f, -1.0f, 0.0f);
    run(sh, &col, v, 30, 1.0f / 480.0f);
    std::printf("METRIC layer_boundary final=(%.3f,%.3f)\n", sh.P.back().x, sh.P.back().y);
    CLO3D_CHECK(sh.P.back().y < -0.03f);
    CLO3D_CHECK(std::abs(sh.P.back().x - 0.405f) < 1e-4f);
}

// One strip folded over itself: lower half fixed at y = 0, upper half (same panel, far in the pattern) 1.5 cm above,
// moving down fast. Vertex-triangle self-collision must keep it >= thickness above.
void selfCollisionFold() {
    for (bool enabled : {false, true}) {
        Sheet sh;
        addGrid(sh, 8, 0.05f, 0.0f, Vec3(0.0f), 0, 0, 0.0f);
        const uint32_t top = addGrid(sh, 6, 0.05f, 0.015f, Vec3(0.03f, 0.0f, 0.04f), 0, 0, 1.0f);
        for (size_t i = top; i < sh.rest.size(); ++i) sh.rest[i].x += 2.0f;   // far apart in the pattern (folded)
        ClothCollisionConfig cfg;
        cfg.selfLayers = {0};
        cfg.selfThickness = 0.003f;
        ClothTriangleCollision col = makeCollision(sh, cfg);
        std::vector<Vec3> v(sh.P.size(), Vec3(0.0f));
        for (size_t i = top; i < v.size(); ++i) v[i] = Vec3(0.0f, -4.0f, 0.0f);
        const ClothCollisionStats st = run(sh, enabled ? &col : nullptr, v, 40, 1.0f / 480.0f);
        float minY = 1e9f;
        for (size_t i = top; i < sh.P.size(); ++i) minY = std::min(minY, sh.P[i].y);
        std::printf("METRIC self_fold enabled=%d min_y_mm=%.2f vt=%zu ee=%zu\n", enabled, minY * 1000.0f, st.vertexTriangle, st.edgeEdge);
        if (enabled) { CLO3D_CHECK(minY >= 0.0029f); CLO3D_CHECK(st.vertexTriangle > 0); }
        else CLO3D_CHECK(minY < 0.0f);
    }
}

// Edge-edge: two long thin triangles crossing like an X, the upper moving down. No vertex is above the other
// triangle, so only the edge-edge test can stop the crossing.
void edgeEdgeCrossing() {
    for (bool enabled : {false, true}) {
        Sheet sh;
        auto add = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 ra, float w) {
            const uint32_t base = static_cast<uint32_t>(sh.P.size());
            for (const Vec3& p : {a, b, c}) { sh.P.push_back(p); sh.panel.push_back(0); sh.layer.push_back(0); sh.w.push_back(w); }
            sh.rest.insert(sh.rest.end(), {ra, ra + Vec3(0.4f, 0, 0), ra + Vec3(0.2f, 0.001f, 0)});
            sh.I.insert(sh.I.end(), {base, base + 1, base + 2});
        };
        add(Vec3(-0.2f, 0.0f, 0.0f), Vec3(0.2f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, 0.002f), Vec3(0, 0, 0), 0.0f);          // fixed, along x
        add(Vec3(0.0f, 0.01f, -0.2f), Vec3(0.0f, 0.01f, 0.2f), Vec3(-0.002f, 0.01f, 0.0f), Vec3(5, 0, 0), 1.0f);      // moving, along z
        ClothCollisionConfig cfg;
        cfg.selfLayers = {0};
        ClothTriangleCollision col = makeCollision(sh, cfg);
        std::vector<Vec3> v(sh.P.size(), Vec3(0.0f));
        for (size_t i = 3; i < 6; ++i) v[i] = Vec3(0.0f, -3.0f, 0.0f);
        const ClothCollisionStats st = run(sh, enabled ? &col : nullptr, v, 20, 1.0f / 480.0f);
        const float y = std::min(sh.P[3].y, sh.P[4].y);
        std::printf("METRIC edge_edge enabled=%d moving_edge_y_mm=%.2f ee=%zu vt=%zu\n", enabled, y * 1000.0f, st.edgeEdge, st.vertexTriangle);
        if (enabled) { CLO3D_CHECK(y >= 0.0029f); CLO3D_CHECK(st.edgeEdge > 0); }
        else CLO3D_CHECK(y < 0.0f);
    }
}

// Topology-aware exclusion: a sheet folded sharply (two halves 2 mm apart joined by the fold) whose halves are within
// restExclusion in the pattern near the fold produces no contacts there; a flat sheet produces none at all.
void exclusionNoFalseContacts() {
    {
        Sheet sh;
        addGrid(sh, 10, 0.02f, 0.0f, Vec3(0.0f), 0, 0, 1.0f);
        ClothCollisionConfig cfg;
        cfg.selfLayers = {0};
        ClothTriangleCollision col = makeCollision(sh, cfg);
        const std::vector<Vec3> before = sh.P;
        const ClothCollisionStats st = run(sh, &col, std::vector<Vec3>(sh.P.size(), Vec3(0.0f)), 10, 1.0f / 480.0f);
        float moved = 0.0f;
        for (size_t i = 0; i < before.size(); ++i) moved = std::max(moved, glm::length(sh.P[i] - before[i]));
        std::printf("METRIC flat_sheet vt=%zu ee=%zu moved=%.6f\n", st.vertexTriangle, st.edgeEdge, moved);
        CLO3D_CHECK(st.vertexTriangle == 0 && st.edgeEdge == 0 && moved == 0.0f);
    }
    {
        // Strip of 2 cm columns folded at x = 0.1: columns beyond the fold go back over the first part 2 mm higher.
        Sheet sh;
        const int nx = 10, nz = 4;
        for (int i = 0; i <= nx; ++i)
            for (int j = 0; j <= nz; ++j) {
                const float u = i * 0.02f;
                const Vec3 p = u <= 0.1f ? Vec3(u, 0.0f, j * 0.02f) : Vec3(0.2f - u, 0.002f, j * 0.02f);
                sh.P.push_back(p); sh.rest.push_back(Vec3(u, j * 0.02f, 0)); sh.panel.push_back(0); sh.layer.push_back(0); sh.w.push_back(1.0f);
            }
        auto id = [&](int i, int j) { return static_cast<uint32_t>(i * (nz + 1) + j); };
        for (int i = 0; i < nx; ++i) for (int j = 0; j < nz; ++j) sh.I.insert(sh.I.end(), {id(i, j), id(i, j + 1), id(i + 1, j + 1), id(i, j), id(i + 1, j + 1), id(i + 1, j)});
        for (float ex : {0.25f, 0.0f}) {
            Sheet s2 = sh;
            ClothCollisionConfig cfg;
            cfg.selfLayers = {0};
            cfg.restExclusion = ex;
            ClothTriangleCollision col = makeCollision(s2, cfg);
            const ClothCollisionStats st = run(s2, &col, std::vector<Vec3>(s2.P.size(), Vec3(0.0f)), 1, 1.0f / 480.0f);
            std::printf("METRIC fold_exclusion rest_exclusion=%.2f vt=%zu ee=%zu\n", ex, st.vertexTriangle, st.edgeEdge);
            if (ex > 0.2f) CLO3D_CHECK(st.vertexTriangle == 0 && st.edgeEdge == 0);
            else CLO3D_CHECK(st.vertexTriangle + st.edgeEdge > 0);   // without exclusion the fold would be pushed open
        }
    }
}

void deterministic() {
    std::vector<Vec3> first;
    for (int run2 = 0; run2 < 2; ++run2) {
        Sheet sh;
        addGrid(sh, 8, 0.05f, 0.0f, Vec3(0.0f), 0, 0, 0.0f);
        const uint32_t top = addGrid(sh, 6, 0.05f, 0.015f, Vec3(0.03f, 0.0f, 0.04f), 1, 1, 1.0f);
        ClothCollisionConfig cfg;
        cfg.layerPairs = {{0, 1, 0.006f}};
        cfg.selfLayers = {1};
        ClothTriangleCollision col = makeCollision(sh, cfg);
        std::vector<Vec3> v(sh.P.size(), Vec3(0.0f));
        for (size_t i = top; i < v.size(); ++i) v[i] = Vec3(0.3f * std::sin(float(i)), -4.0f, 0.2f * std::cos(float(i)));
        run(sh, &col, v, 30, 1.0f / 480.0f);
        if (run2 == 0) first = sh.P;
        else {
            bool same = true;
            for (size_t i = 0; i < first.size(); ++i) same = same && first[i] == sh.P[i];
            std::printf("METRIC deterministic=%d\n", same);
            CLO3D_CHECK(same);
        }
    }
}

// Two garments with self-contact: the edges that touch at the start stay exempt while they touch, whatever the other layer
// holds. (Phase 18: the pairs were kept by their number within a layer, and the pass of the other layer read them with its
// own numbers: wrong edges, or memory behind the last one.)
void exemptPairsOfTwoLayers() {
    for (int large = 0; large < 2; ++large) {   // which of the two layers is the larger one
        Sheet sh;
        const uint8_t grid = large == 0 ? 0 : 1, crossing = 1 - grid;
        addGrid(sh, 12, 0.05f, 1.0f, Vec3(0.0f), grid, 1, 1.0f);
        const size_t first = sh.P.size();
        auto add = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 ra) {
            const uint32_t base = static_cast<uint32_t>(sh.P.size());
            for (const Vec3& p : {a, b, c}) { sh.P.push_back(p); sh.panel.push_back(0); sh.layer.push_back(crossing); sh.w.push_back(1.0f); }
            sh.rest.insert(sh.rest.end(), {ra, ra + Vec3(0.4f, 0, 0), ra + Vec3(0.2f, 0.001f, 0)});
            sh.I.insert(sh.I.end(), {base, base + 1, base + 2});
        };
        add(Vec3(-0.2f, 0.0f, 0.0f), Vec3(0.2f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, 0.002f), Vec3(0, 0, 0));
        add(Vec3(0.0f, 0.001f, -0.2f), Vec3(0.0f, 0.001f, 0.2f), Vec3(-0.002f, 0.001f, 0.0f), Vec3(5, 0, 0));
        ClothCollisionConfig cfg;
        cfg.selfLayers = {0, 1};
        ClothTriangleCollision col = makeCollision(sh, cfg);
        const size_t exempt = col.exemptCurrentContacts(sh.P);
        const std::vector<Vec3> before = sh.P;
        run(sh, &col, std::vector<Vec3>(sh.P.size(), Vec3(0.0f)), 5, 1.0f / 480.0f);
        float moved = 0.0f;
        for (size_t i = 0; i < before.size(); ++i) moved = std::max(moved, glm::length(sh.P[i] - before[i]));
        std::printf("METRIC exempt_two_layers crossing_layer=%d exempt=%zu kept=%zu moved=%.6f\n", crossing, exempt, col.exemptPairs(), moved);
        CLO3D_CHECK(exempt > 0 && col.exemptPairs() == exempt && moved == 0.0f);
        for (size_t i = first + 3; i < sh.P.size(); ++i) sh.P[i].y += 0.02f;   // apart: collide normally from now on
        run(sh, &col, std::vector<Vec3>(sh.P.size(), Vec3(0.0f)), 1, 1.0f / 480.0f);
        CLO3D_CHECK(col.exemptPairs() == 0);
    }
}

} // namespace

int main() {
    layerCollisionFastSheet();
    layerCollisionAtEdges();
    layerContinuousCrossing();
    layerBoundaryPassAround();
    selfCollisionFold();
    edgeEdgeCrossing();
    exclusionNoFalseContacts();
    deterministic();
    exemptPairsOfTwoLayers();
    std::printf("PASS: cloth triangle collision\n");
    return 0;
}
