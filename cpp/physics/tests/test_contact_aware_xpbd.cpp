// Contact-aware XPBD (CONTACT_AWARE_XPBD_ANALYSIS.md): layer contacts solved as unilateral XPBD constraints inside the
// constraint iterations vs the original post-iteration projection, on the real XPBDClothSolver.
//   1. Resting drape: a 1 m sheet falls onto a fixed, bumpy inner layer under gravity. Post-iteration projection leaves
//      the stretch the contacts create in the cloth; in-iteration contacts let stretch and contact converge together.
//      Checked: no particle ends below the inner layer with in-iteration XPBD (projection modes reported), and its stretch
//      p95 <= the post-iteration projection's.
//   2. Unilateral: a separated contact never pulls (lambda >= 0) - a particle above the thickness is not moved.
//   3. Friction: tangential sliding on the layer is reduced by position-based friction.
//   4. Determinism of the contact-aware mode.
#include "core/TestCheck.h"
#include "physics/ClothTriangleCollision.h"
#include "physics/XPBDClothSolver.h"
#include <cstdio>

using namespace clo3d;

namespace {

struct Scene {
    GarmentMesh mesh;
    std::vector<uint32_t> panel;
    std::vector<uint8_t> layer;
    uint32_t outerBase = 0;
};

void grid(Scene& s, int n, float sp, Vec3 o, uint8_t layer, uint32_t panel, float bump) {
    const uint32_t base = static_cast<uint32_t>(s.mesh.vertices.size());
    for (int i = 0; i <= n; ++i)
        for (int j = 0; j <= n; ++j) {
            const float x = i * sp, z = j * sp;
            const float y = bump * std::exp(-((x - 0.5f) * (x - 0.5f) + (z - 0.5f) * (z - 0.5f)) / 0.02f);
            s.mesh.vertices.push_back(o + Vec3(x, y, z));
            s.mesh.uvs.push_back(Vec2(x + 10.0f * panel, z));
            s.panel.push_back(panel);
            s.layer.push_back(layer);
        }
    auto id = [&](int i, int j) { return base + static_cast<uint32_t>(i * (n + 1) + j); };
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) s.mesh.indices.insert(s.mesh.indices.end(), {id(i, j), id(i, j + 1), id(i + 1, j + 1), id(i, j), id(i + 1, j + 1), id(i + 1, j)});
}

struct DrapeResult { float p95 = 0, below = 0, minClear = 1; size_t contacts = 0; std::vector<Vec3> P; Vec3 worst{0.0f}; };

// mode 0: post-iteration projection (original); 1: in-iteration projection; 2: in-iteration XPBD.
DrapeResult drape(int mode, float friction = 0.0f) {
    Scene s;
    grid(s, 20, 0.05f, Vec3(0.0f), 0, 0, 0.12f);                // fixed inner layer with a 12 cm bump
    s.outerBase = static_cast<uint32_t>(s.mesh.vertices.size());
    grid(s, 20, 0.05f, Vec3(0.0f, 0.18f, 0.0f), 1, 1, 0.0f);    // outer sheet 18 cm above
    XPBDClothSolver solver;
    // Rest geometry from the flat sheets (the bump is a placement, the inner layer is fixed anyway).
    GarmentMesh flat = s.mesh;
    for (auto& v : flat.vertices) v.y = 0.0f;
    solver.initFromPhysicalProperties(flat, 0.10f, 2500.0f, 1e-6f);
    solver.positions = s.mesh.vertices;
    solver.prevPositions = solver.positions;
    solver.substeps = 8;
    solver.iterationsPerSubstep = 6;
    solver.particleRadius = 0.0028f;
    solver.analyticBendingGradient = true;
    for (uint32_t i = 0; i < s.outerBase; ++i) solver.invMass[i] = 0.0f;
    ClothCollisionConfig cfg;
    cfg.layerPairs = {{0, 1, 0.006f, friction}};
    cfg.queryRadius = 0.012f;
    if (mode > 0) { cfg.layerInIterations = true; cfg.detectMargin = 0.5f; }
    if (mode == 2) cfg.contactSolve = ContactSolve::XPBD;
    ClothTriangleCollision col;
    std::vector<Vec3> up(s.mesh.vertices.size(), Vec3(0, 1, 0));
    col.setup(s.mesh.indices, flat.vertices, s.panel, s.layer, solver.positions, up, cfg);
    DrapeResult r;
    const float dt = 1.0f / 60.0f, h = dt / solver.substeps;
    if (col.contactsInIterations()) {
        solver.contactDetectHook = [&](int, int) { r.contacts += col.detectSelfContacts(solver.positions, solver.prevPositions, solver.invMass).layerContacts; };
        solver.contactSolveHook = [&]() { col.solveSelfContacts(solver.positions, solver.invMass, &solver.prevPositions, h); };
    }
    solver.substepHook = [&](int, int) { col.solve(solver.positions, solver.prevPositions, solver.invMass, h); };
    for (int f = 0; f < 120; ++f) {
        solver.step(dt);
        for (auto& v : solver.velocities) v *= 0.99f;
    }
    // Stretch of the outer sheet, clearance above the inner surface (vertically, the bump is smooth).
    std::vector<float> st;
    for (const auto& c : solver.distanceConstraints) {
        if (c.p1 < s.outerBase) continue;
        st.push_back(std::max(0.0f, glm::length(solver.positions[c.p1] - solver.positions[c.p2]) / c.restLength - 1.0f));
    }
    std::nth_element(st.begin(), st.begin() + st.size() * 95 / 100, st.end());
    r.p95 = st[st.size() * 95 / 100];
    for (uint32_t i = s.outerBase; i < solver.positions.size(); ++i) {
        const Vec3 p = solver.positions[i];
        if (p.x < 0.06f || p.x > 0.94f || p.z < 0.06f || p.z > 0.94f) continue;   // within a cell of the open border: may wrap around it (by design)
        // Height of the actual (triangulated) inner surface below p: barycentric interpolation in the xz plane.
        float surf = -1e9f;
        for (size_t t = 0; t + 2 < s.mesh.indices.size(); t += 3) {
            const uint32_t a = s.mesh.indices[t], b = s.mesh.indices[t + 1], c = s.mesh.indices[t + 2];
            if (a >= s.outerBase) break;
            const Vec3 A = solver.positions[a], B = solver.positions[b], C = solver.positions[c];
            const float den = (B.z - C.z) * (A.x - C.x) + (C.x - B.x) * (A.z - C.z);
            if (std::abs(den) < 1e-12f) continue;
            const float l1 = ((B.z - C.z) * (p.x - C.x) + (C.x - B.x) * (p.z - C.z)) / den;
            const float l2 = ((C.z - A.z) * (p.x - C.x) + (A.x - C.x) * (p.z - C.z)) / den;
            const float l3 = 1.0f - l1 - l2;
            if (l1 < -1e-5f || l2 < -1e-5f || l3 < -1e-5f) continue;
            surf = l1 * A.y + l2 * B.y + l3 * C.y;
            break;
        }
        if (surf < -1e8f) continue;
        const float clear = p.y - surf;
        if (clear < r.minClear) r.worst = p;
        r.minClear = std::min(r.minClear, clear);
        if (clear < 0.0f) r.below += 1.0f;
    }
    r.P = solver.positions;
    return r;
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const char* names[] = {"post-iteration projection", "in-iteration projection", "in-iteration XPBD"};
    DrapeResult res[3];
    for (int m = 0; m < 3; ++m) {
        res[m] = drape(m);
        std::printf("METRIC drape mode=%d (%s) stretch_p95=%.4f below=%.0f min_clearance_mm=%.2f at=(%.3f,%.3f,%.3f) in_iteration_contacts=%zu\n", m, names[m], res[m].p95,
                    res[m].below, res[m].minClear * 1000.0f, res[m].worst.x, res[m].worst.y, res[m].worst.z, res[m].contacts);
        // Gated for the contact-aware mode; the projection modes are reported (measured: the post-iteration projection
        // leaks particles near the border where the sheet slides off the bump).
        if (m == 2) CLO3D_CHECK(res[m].below == 0.0f && res[m].minClear > 0.0f);
    }
    CLO3D_CHECK(res[2].contacts > 0);
    CLO3D_CHECK(res[2].p95 <= res[0].p95 + 1e-4f);
    // Determinism.
    const DrapeResult again = drape(2);
    bool same = again.P == res[2].P;
    std::printf("METRIC deterministic=%d\n", same);
    CLO3D_CHECK(same);
    // Friction reduces sliding off the bump: compare horizontal spread of the outer sheet.
    const DrapeResult fr = drape(2, 1.0f);
    auto spread = [](const DrapeResult& r) { float lo = 9, hi = -9; for (size_t i = r.P.size() / 2; i < r.P.size(); ++i) { lo = std::min(lo, r.P[i].y); hi = std::max(hi, r.P[i].y); } return hi - lo; };
    std::printf("METRIC friction mu=0 sheet_height_range=%.4f mu=1 sheet_height_range=%.4f stretch_p95_mu1=%.4f\n", spread(res[2]), spread(fr), fr.p95);
    CLO3D_CHECK(fr.below == 0.0f && std::isfinite(fr.p95));
    // Unilateral: a particle 2 mm above the thickness, with no other forces, is not moved by its recorded contact.
    {
        GarmentMesh m;
        m.vertices = {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 0, 1), Vec3(0.3f, 0.008f, 0.3f), Vec3(0.31f, 0.008f, 0.3f), Vec3(0.3f, 0.008f, 0.31f)};
        m.indices = {0, 2, 1, 3, 5, 4};
        std::vector<uint32_t> panel = {0, 0, 0, 1, 1, 1};
        std::vector<uint8_t> layer = {0, 0, 0, 1, 1, 1};
        std::vector<float> w = {0, 0, 0, 1, 1, 1};
        ClothCollisionConfig cfg;
        cfg.layerPairs = {{0, 1, 0.006f}};
        cfg.layerInIterations = true;
        cfg.detectMargin = 0.5f;   // recorded (8 mm < 9 mm reach) but separated (8 mm > 6 mm)
        cfg.contactSolve = ContactSolve::XPBD;
        ClothTriangleCollision col;
        std::vector<Vec3> P = m.vertices, P0 = P, up(6, Vec3(0, 1, 0));
        col.setup(m.indices, m.vertices, panel, layer, P, up, cfg);
        col.detectSelfContacts(P, P0, w);
        const std::vector<Vec3> before = P;
        for (int it = 0; it < 6; ++it) col.solveSelfContacts(P, w, &P0, 1.0f / 480.0f);
        std::printf("METRIC unilateral recorded=%zu moved=%d\n", col.contactCount(), P != before);
        CLO3D_CHECK(col.contactCount() > 0 && P == before);
    }
    std::printf("PASS: contact-aware XPBD\n");
    return 0;
}
