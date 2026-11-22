// Adversarial tests for XPBDClothSolver — proving the solver is real
// (particles actually move, constraints actually reduce error, compliance
// actually changes stiffness), not dead/unreachable code. See
// audit/06_physics_audit.md: previously the correct XPBD math existed but
// was instantiated nowhere in the codebase.
#include "../XPBDClothSolver.h"
#include "../FabricCalibrationBenchmarks.h"
#include "../FabricTensileCurve.h"
#include "scene/DeformableBodyCollider.h"
#include "geometry/TriangleDistance.h"
#include "core/TestCheck.h"
#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <random>
#include <vector>

using namespace clo3d;

static GarmentMesh makeGridMesh(int w, int h, float spacing) {
    GarmentMesh mesh;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            mesh.vertices.push_back(Vec3(x * spacing, 0.0f, y * spacing));
    auto idx = [&](int x, int y) { return static_cast<uint32_t>(y * w + x); };
    for (int y = 0; y < h - 1; ++y) {
        for (int x = 0; x < w - 1; ++x) {
            mesh.indices.push_back(idx(x, y));
            mesh.indices.push_back(idx(x + 1, y));
            mesh.indices.push_back(idx(x + 1, y + 1));

            mesh.indices.push_back(idx(x, y));
            mesh.indices.push_back(idx(x + 1, y + 1));
            mesh.indices.push_back(idx(x, y + 1));
        }
    }
    return mesh;
}

static void test_particles_move_under_gravity() {
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    XPBDClothSolver solver;
    solver.initFromMesh(mesh);
    Vec3 initialPos = solver.positions[0];

    for (int i = 0; i < 10; ++i) solver.step(1.0f / 60.0f);

    Vec3 finalPos = solver.positions[0];
    CLO3D_CHECK(finalPos.y < initialPos.y - 1e-5f && "unpinned particle must fall under gravity");
    CLO3D_CHECK(solver.diagnostics.stepsExecuted == 10 && "step count must be tracked accurately");
    std::printf("PASS: particles_move_under_gravity (dy=%.6f)\n", finalPos.y - initialPos.y);
}

static void test_pinned_particle_does_not_move() {
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    XPBDClothSolver solver;
    solver.initFromMesh(mesh);
    solver.pin(0);
    Vec3 initialPos = solver.positions[0];

    for (int i = 0; i < 30; ++i) solver.step(1.0f / 60.0f);

    Vec3 finalPos = solver.positions[0];
    float drift = glm::length(finalPos - initialPos);
    CLO3D_CHECK(drift < 1e-4f && "a pinned (invMass=0) particle must not move");
    std::printf("PASS: pinned_particle_does_not_move (drift=%.8f)\n", drift);
}

static void test_distance_constraint_reduces_stretch_error() {
    // Two particles connected by a distance constraint, pulled apart by an
    // initial displacement beyond rest length. After solving, the
    // constraint error (|actual dist - rest length|) must be smaller than
    // it was immediately after the stretch was introduced.
    GarmentMesh mesh;
    mesh.vertices = {Vec3(0, 0, 0), Vec3(1, 0, 0)};
    mesh.indices = {};  // no triangles; add the distance constraint manually

    XPBDClothSolver solver;
    solver.positions = mesh.vertices;
    solver.prevPositions = mesh.vertices;
    solver.velocities.assign(2, Vec3(0.0f));
    solver.invMass = {1.0f, 1.0f};
    solver.gravity = Vec3(0.0f);  // isolate the constraint effect from gravity
    solver.distanceConstraints.push_back({0, 1, 1.0f, 1e-8f, 0.0f});

    // Manually stretch the pair before stepping (simulating an external force).
    solver.positions[1] = Vec3(1.6f, 0, 0);
    float errorBefore = std::fabs(glm::length(solver.positions[0] - solver.positions[1]) - 1.0f);

    solver.step(1.0f / 60.0f);
    solver.velocities[0] = Vec3(0); solver.velocities[1] = Vec3(0);  // no residual velocity carry
    float errorAfter = std::fabs(glm::length(solver.positions[0] - solver.positions[1]) - 1.0f);

    CLO3D_CHECK(errorAfter < errorBefore * 0.5f && "XPBD solve must substantially reduce constraint error");
    std::printf("PASS: distance_constraint_reduces_stretch_error (%.4f -> %.6f)\n", errorBefore, errorAfter);
}

static void test_compliance_affects_stiffness() {
    // Same stretch scenario solved with a very compliant (soft) constraint
    // vs a near-rigid one; the soft constraint must leave MORE residual
    // error after the same number of solves, proving compliance actually
    // changes behavior (this is exactly the property plain PBD lacks and
    // XPBD's compliance term exists to provide).
    auto runOnce = [](float compliance) -> float {
        XPBDClothSolver solver;
        solver.positions = {Vec3(0, 0, 0), Vec3(1.6f, 0, 0)};
        solver.prevPositions = solver.positions;
        solver.velocities.assign(2, Vec3(0.0f));
        solver.invMass = {1.0f, 1.0f};
        solver.gravity = Vec3(0.0f);
        solver.substeps = 1;
        solver.iterationsPerSubstep = 1;  // single iteration to keep the difference visible
        solver.distanceConstraints.push_back({0, 1, 1.0f, compliance, 0.0f});
        solver.step(1.0f / 60.0f);
        return std::fabs(glm::length(solver.positions[0] - solver.positions[1]) - 1.0f);
    };

    float rigidError = runOnce(1e-9f);
    float softError = runOnce(1.0f);  // large compliance = very soft
    CLO3D_CHECK(softError > rigidError && "a soft (high-compliance) constraint must leave more residual error than a rigid one");
    std::printf("PASS: compliance_affects_stiffness (rigid=%.6f, soft=%.6f)\n", rigidError, softError);
}

static void test_sewing_constraint_pulls_separate_points_together() {
    XPBDClothSolver solver;
    solver.positions = {Vec3(0, 0, 0), Vec3(2, 0, 0)};
    solver.prevPositions = solver.positions;
    solver.velocities.assign(2, Vec3(0.0f));
    solver.invMass = {1.0f, 1.0f};
    solver.gravity = Vec3(0.0f);
    solver.addSewingConstraint(0, 1, 1e-8f);  // rest distance = current distance = 2.0

    // Now displace point 1 further away, simulating fabric pulling apart
    // at a seam, and verify the sewing constraint pulls them back toward
    // the original 2.0 separation.
    solver.positions[1] = Vec3(3.0f, 0, 0);
    solver.step(1.0f / 60.0f);
    float dist = glm::length(solver.positions[0] - solver.positions[1]);
    CLO3D_CHECK(dist < 3.0f - 1e-4f && dist >= 2.0f - 0.5f &&
           "sewing constraint must pull the displaced point back toward rest distance");
    std::printf("PASS: sewing_constraint_pulls_points_together (dist=%.4f, target=2.0)\n", dist);
}

static void test_dihedral_angle_matches_independent_geometric_computation() {
    // Two triangles folded to a known 90-degree dihedral angle:
    // shared edge along Y axis, one triangle's opposite vertex on +X, the
    // other's on +Z — independently, this is exactly a 90 degree fold.
    Vec3 p1(0, 0, 0), p2(0, 1, 0), p3(1, 0.5f, 0), p4(0, 0.5f, 1);
    float angle = XPBDConstraintSolver::dihedralAngle(p1, p2, p3, p4);
    float expected = static_cast<float>(M_PI / 2.0);
    CLO3D_CHECK(std::fabs(std::fabs(angle) - expected) < 1e-3f && "dihedral angle must match independently-reasoned geometry");
    std::printf("PASS: dihedral_angle_matches_geometry (angle=%.4f rad, expected=%.4f)\n", angle, expected);
}

static void test_mesh_topology_produces_expected_constraint_counts() {
    // A 2x2 grid of quads (3x3 vertices) triangulated as in makeGridMesh:
    // interior edges shared by 2 triangles = bending constraints;
    // total unique edges = distance constraints.
    // For a 3x3 grid: horizontal edges=6, vertical edges=6, diagonal
    // edges=4 (one per quad) => 16 unique edges total.
    GarmentMesh mesh = makeGridMesh(3, 3, 0.1f);
    XPBDClothSolver solver;
    solver.initFromMesh(mesh);
    CLO3D_CHECK(solver.distanceConstraints.size() == 16 &&
           "distance constraint count must match independently-counted mesh edges");
    // Bending constraints exist only where an edge is shared by exactly 2
    // triangles (interior diagonals + the middle shared edges).
    CLO3D_CHECK(solver.bendingConstraints.size() > 0 && "bending constraints must be generated from shared triangle edges");
    std::printf("PASS: mesh_topology_produces_expected_constraint_counts (distance=%zu, bending=%zu)\n",
                solver.distanceConstraints.size(), solver.bendingConstraints.size());
}

static void test_self_collision_prevents_particle_interpenetration() {
    // Two unrelated (not structurally connected) particles placed closer
    // than 2*particleRadius apart must be pushed apart by self-collision.
    XPBDClothSolver solver;
    solver.positions = {Vec3(0, 5, 0), Vec3(0.01f, 5, 0)};  // 1cm apart
    solver.prevPositions = solver.positions;
    solver.velocities.assign(2, Vec3(0.0f));
    solver.invMass = {1.0f, 1.0f};
    solver.gravity = Vec3(0.0f);
    solver.particleRadius = 0.02f;  // minimum separation = 4cm
    solver.substeps = 1;
    solver.iterationsPerSubstep = 1;

    float distBefore = glm::length(solver.positions[0] - solver.positions[1]);
    solver.step(1.0f / 60.0f);
    float distAfter = glm::length(solver.positions[0] - solver.positions[1]);

    CLO3D_CHECK(distAfter > distBefore && "self-collision must push interpenetrating particles apart");
    CLO3D_CHECK(distAfter >= 2.0f * solver.particleRadius - 1e-4f && "separation must reach the minimum after resolution");
    std::printf("PASS: self_collision_prevents_interpenetration (%.4f -> %.4f, min=%.4f)\n",
                distBefore, distAfter, 2.0f * solver.particleRadius);
}

static void test_self_collision_ignores_structurally_adjacent_particles() {
    // Two mesh-adjacent particles (connected by a distance constraint,
    // e.g. neighboring vertices on a fold) that are legitimately closer
    // than 2*particleRadius must NOT be forced apart by self-collision —
    // only their distance constraint should govern their separation.
    GarmentMesh mesh;
    mesh.vertices = {Vec3(0, 5, 0), Vec3(0.01f, 5, 0)};
    mesh.indices = {};
    XPBDClothSolver solver;
    solver.positions = mesh.vertices;
    solver.prevPositions = mesh.vertices;
    solver.velocities.assign(2, Vec3(0.0f));
    solver.invMass = {1.0f, 1.0f};
    solver.gravity = Vec3(0.0f);
    solver.particleRadius = 0.02f;
    solver.distanceConstraints.push_back({0, 1, 0.01f, 1e-9f, 0.0f});  // rest length = current (close) distance
    solver.structurallyAdjacent.insert(XPBDClothSolver::pairKey(0, 1));

    solver.step(1.0f / 60.0f);
    float dist = glm::length(solver.positions[0] - solver.positions[1]);
    CLO3D_CHECK(std::fabs(dist - 0.01f) < 1e-3f &&
           "structurally adjacent particles must keep their constraint's rest length, not be forced apart by self-collision");
    std::printf("PASS: self_collision_ignores_structurally_adjacent (dist=%.4f, rest=0.01)\n", dist);
}

static void test_physical_initialization_lumped_mass_conservation() {
    // Rectangular mesh: 1.0m x 0.5m (Area = 0.5 m^2), 4 x 2 quads (8 quads = 16 triangles)
    GarmentMesh mesh;
    int nx = 5, ny = 3;
    float dx = 1.0f / (nx - 1);
    float dy = 0.5f / (ny - 1);
    for (int y = 0; y < ny; ++y) {
        for (int x = 0; x < nx; ++x) {
            mesh.vertices.push_back(Vec3(x * dx, 0.0f, y * dy));
        }
    }
    auto idx = [&](int x, int y) { return static_cast<uint32_t>(y * nx + x); };
    for (int y = 0; y < ny - 1; ++y) {
        for (int x = 0; x < nx - 1; ++x) {
            mesh.indices.push_back(idx(x, y));
            mesh.indices.push_back(idx(x + 1, y));
            mesh.indices.push_back(idx(x + 1, y + 1));
            mesh.indices.push_back(idx(x, y));
            mesh.indices.push_back(idx(x + 1, y + 1));
            mesh.indices.push_back(idx(x, y + 1));
        }
    }
    mesh.computeNormals();

    float density = 0.20f; // 0.20 kg/m^2 (typical cotton)
    float expectedTotalMass = 0.5f * density; // 0.10 kg

    XPBDClothSolver solver;
    solver.initFromPhysicalProperties(mesh, density, 500.0f, 0.05f);

    float totalMass = solver.getTotalMass();
    CLO3D_CHECK(std::fabs(totalMass - expectedTotalMass) < 1e-4f &&
                "Lumped mass must conserve exact total fabric mass = density * total_area");
    std::printf("PASS: lumped_mass_conservation (total=%.4f kg, expected=%.4f kg)\n", totalMass, expectedTotalMass);
}

static void test_physical_initialization_resolution_invariance() {
    // The same 1.0m x 1.0m domain (1.0 m^2) at two different resolutions:
    // Coarse (3x3 grid = 4 quads = 8 tris) vs Fine (9x9 grid = 64 quads = 128 tris)
    auto makeGrid = [](int n) {
        GarmentMesh m;
        float d = 1.0f / (n - 1);
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                m.vertices.push_back(Vec3(x * d, 0.0f, y * d));
            }
        }
        for (int y = 0; y < n - 1; ++y) {
            for (int x = 0; x < n - 1; ++x) {
                uint32_t i0 = y * n + x;
                uint32_t i1 = y * n + (x + 1);
                uint32_t i2 = (y + 1) * n + (x + 1);
                uint32_t i3 = (y + 1) * n + x;
                m.indices.push_back(i0); m.indices.push_back(i1); m.indices.push_back(i2);
                m.indices.push_back(i0); m.indices.push_back(i2); m.indices.push_back(i3);
            }
        }
        m.computeNormals();
        return m;
    };

    GarmentMesh coarseMesh = makeGrid(3);
    GarmentMesh fineMesh = makeGrid(9);

    float density = 0.35f; // 0.35 kg/m^2 (denim)
    float expectedMass = 1.0f * density; // 0.35 kg

    XPBDClothSolver solverCoarse, solverFine;
    solverCoarse.initFromPhysicalProperties(coarseMesh, density, 1000.0f, 0.1f);
    solverFine.initFromPhysicalProperties(fineMesh, density, 1000.0f, 0.1f);

    float mCoarse = solverCoarse.getTotalMass();
    float mFine = solverFine.getTotalMass();

    CLO3D_CHECK(std::fabs(mCoarse - expectedMass) < 1e-4f && "Coarse mesh mass must match expected");
    CLO3D_CHECK(std::fabs(mFine - expectedMass) < 1e-4f && "Fine mesh mass must match expected");
    CLO3D_CHECK(std::fabs(mCoarse - mFine) < 1e-4f && "Total mass must be resolution-invariant");

    // Compliance check: edge compliances should not be uniform constant 1e-7, but scaled
    CLO3D_CHECK(!solverFine.distanceConstraints.empty() && "Constraints must be generated");
    CLO3D_CHECK(solverFine.distanceConstraints[0].compliance > 0.0f && "Distance compliance must be strictly positive");

    std::printf("PASS: mass_resolution_invariance (coarse=%.4f kg, fine=%.4f kg, expected=%.4f kg)\n",
                mCoarse, mFine, expectedMass);
}

static void test_nonlinear_newton_knee_and_plateau_stability() {
    auto runSingleDof = [](const char* label, const FabricTensileCurve& cv, float targetT, float dt) {
        const float L0 = 0.1f, A = 0.01f, w = 0.1f, m = 0.01f;
        const float Fext = targetT * w;
        const float invM = 1.0f / m;
        const float h = dt / 4.0f;

        XPBDDistanceConstraintData c;
        c.p1 = 0; c.p2 = 1; c.restLength = L0; c.tributaryArea = A;
        c.compliance = (L0 * L0) / (cv.fallbackLinearStiffness_N_m * A);
        c.allowNonlinearCurve = true; c.cosWarp = 1.0f;
        c.linearWarpK = cv.fallbackLinearStiffness_N_m;
        c.linearWeftK = c.linearWarpK;
        c.linearShearK = c.linearWarpK;

        std::vector<Vec3> pos = {Vec3(0.0f), Vec3(L0, 0.0f, 0.0f)};
        std::vector<Vec3> prev = pos;
        std::vector<Vec3> vel = {Vec3(0.0f), Vec3(0.0f)};
        std::vector<float> invMass = {0.0f, invM};

        float minLast = 1e9f, maxLast = -1e9f;
        for (int frame = 0; frame < 300; ++frame) {
            for (int s = 0; s < 4; ++s) {
                prev[1] = pos[1];
                vel[1].x += h * Fext * invM;
                pos[1] += h * vel[1];
                c.lambda = 0.0f;
                for (int it = 0; it < 20; ++it) {
                    XPBDConstraintSolver::solveDistance(c, pos, invMass, h, &cv, &cv);
                }
                vel[1] = (pos[1] - prev[1]) / h * 0.85f;
                if (frame == 299) {
                    minLast = std::min(minLast, pos[1].x);
                    maxLast = std::max(maxLast, pos[1].x);
                }
            }
        }
        const float epsEq = (pos[1].x - L0) / L0;
        const float Teq = cv.evaluateTension(epsEq);
        const float relErr = std::fabs(Teq - targetT) / targetT;
        const float osc = maxLast - minLast;
        if (!(relErr < 1e-3f && osc < 1e-5f)) {
            std::fprintf(stderr, "FAIL %s T=%.1f dt=%.4f relErr=%.6f osc=%.6f\n", label, targetT, dt, relErr, osc);
        }
        CLO3D_CHECK(relErr < 1e-3f && "Nonlinear 1-DOF equilibrium tension must match load");
        CLO3D_CHECK(osc < 1e-5f && "Nonlinear 1-DOF solve must not enter period-2 limit cycle");
    };

    FabricTensileCurve cJ("StrongJCurve",
        {{0.0f,0.0f},{0.05f,2.0f},{0.10f,8.0f},{0.15f,30.0f},{0.20f,100.0f},{0.30f,400.0f},{0.50f,1500.0f}},
        40.0f);
    FabricTensileCurve cKnee("PiecewiseKnee",
        {{0.0f,0.0f},{0.10f,20.0f},{0.12f,200.0f},{0.30f,2000.0f}},
        200.0f);
    FabricTensileCurve cLock("PlateauLock",
        {{0.0f,0.0f},{0.05f,50.0f},{0.10f,50.0f},{0.15f,51.0f},{0.20f,500.0f},{0.30f,2000.0f}},
        1000.0f);

    runSingleDof("StrongJ", cJ, 50.0f, 1.0f / 30.0f);
    runSingleDof("PiecewiseKnee", cKnee, 50.0f, 1.0f / 60.0f);
    runSingleDof("PlateauLock_50", cLock, 50.0f, 1.0f / 60.0f);
    runSingleDof("PlateauLock_600", cLock, 600.0f, 1.0f / 30.0f);

    // Coupled 10x4 CHEVRON strip across flat plateau + locking wall at iters=80
    // (must remain bounded without slack-overshoot explosion and return to zero force at 0%).
    SpecimenGeometry geom; geom.length_m = 0.20f; geom.width_m = 0.05f;
    geom.lengthSegments = 10; geom.widthSegments = 4;
    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(
        geom, FabricCalibrationRunner::SpecimenTriangulation::CHEVRON);
    XPBDClothSolver::OrthotropicMaterialInput mat;
    mat.density_kg_m2 = 0.16f;
    mat.stretch_warp_N_m = 1000.0f; mat.stretch_weft_N_m = 1000.0f; mat.shear_stiffness_N_m = 1000.0f;
    mat.bending_warp_Nm = 1e-4f; mat.bending_weft_Nm = 1e-4f;
    mat.warpCurve = cLock; mat.weftCurve = cLock;

    XPBDClothSolver s;
    s.initFromOrthotropicPhysicalProperties(mesh, mat, Vec2(1.0f, 0.0f));
    s.selfCollisionEnabled = false; s.gravity = Vec3(0.0f);
    s.substeps = 4; s.iterationsPerSubstep = 80;
    const int nx = 11, nz = 5;
    for (int iz = 0; iz < nz; ++iz) { s.pin(iz * nx); s.pin(iz * nx + nx - 1); }

    const std::vector<float> schedule = {0.0f, 0.10f, 0.20f, 0.10f, 0.0f};
    double maxFxL = 0.0, restFxL = 0.0;
    for (size_t st = 1; st < schedule.size(); ++st) {
        for (int f = 0; f < 30; ++f) {
            float frac = std::min(1.0f, float(f + 1) / 15.0f);
            float curEps = schedule[st - 1] + (schedule[st] - schedule[st - 1]) * frac;
            for (int iz = 0; iz < nz; ++iz) {
                uint32_t r = iz * nx + nx - 1;
                s.positions[r].x = mesh.vertices[r].x + geom.length_m * curEps;
                s.prevPositions[r] = s.positions[r];
            }
            s.step(1.0f / 60.0f);
            for (size_t i = 0; i < s.velocities.size(); ++i) {
                if (s.invMass[i] > 0.0f) s.velocities[i] *= 0.80f;
            }
        }
        double fxL = 0.0;
        for (const auto& dc : s.distanceConstraints) {
            CLO3D_CHECK(std::isfinite(dc.lambda) && "Multiplier must stay finite");
            if ((dc.p1 % nx == 0) != (dc.p2 % nx == 0)) {
                Vec3 d = s.positions[dc.p2] - s.positions[dc.p1];
                float dist = glm::length(d);
                float k = 0.0f;
                XPBDConstraintSolver::evaluateDirectionalSpringStiffness(
                    dc, std::max(0.0f, dist - dc.restLength) / dc.restLength,
                    &s.warpTensileCurve, &s.weftTensileCurve, k);
                fxL += ((dc.p1 % nx == 0) ? 1.0f : -1.0f) *
                       (k * std::max(0.0f, dist - dc.restLength)) * (d.x / dist);
            }
        }
        maxFxL = std::max(maxFxL, std::fabs(fxL));
        if (st + 1 == schedule.size()) restFxL = std::fabs(fxL);
    }
    for (const auto& p : s.positions) {
        CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
    }
    CLO3D_CHECK(maxFxL < 250.0 && "PlateauLock strip reaction must stay bounded (no phantom slack spike)");
    CLO3D_CHECK(restFxL < 1e-2 && "Unloading back to 0% must release residual reaction");
    std::printf("PASS: nonlinear_newton_knee_and_plateau_stability (maxFxL=%.3f N, restFxL=%.5f N)\n",
                maxFxL, restFxL);
}

static void test_slack_impulse_release_and_conservation_bounds() {
    FabricTensileCurve nlCurve("NL_Test",
        {{0.0f,0.0f},{0.05f,10.0f},{0.15f,80.0f},{0.30f,400.0f}}, 500.0f);

    // 1) Free-floating slack transition preserves linear momentum internally; pinned clamp transfers impulse.
    auto probeMomentum = [&](bool pinLeft) -> double {
        XPBDClothSolver s; s.gravity = Vec3(0.0f); s.substeps = 4; s.iterationsPerSubstep = 15;
        s.warpTensileCurve = nlCurve; s.weftTensileCurve = nlCurve;
        s.positions = {Vec3(0.0f), Vec3(0.15f, 0.0f, 0.0f)};
        s.prevPositions = s.positions;
        s.velocities = {Vec3(0.0f), Vec3(0.0f)};
        s.invMass = {pinLeft ? 0.0f : 100.0f, 1.0f}; // asymmetric 1:100 when free
        XPBDDistanceConstraintData c;
        c.p1 = 0; c.p2 = 1; c.restLength = 0.10f; c.tributaryArea = 0.01f;
        c.compliance = 1.0f / 500.0f; c.allowNonlinearCurve = true; c.cosWarp = 1.0f;
        c.linearWarpK = 500.0f; c.linearWeftK = 500.0f; c.linearShearK = 500.0f;
        s.distanceConstraints.push_back(c);

        Vec3 P0(0.0f);
        double maxDP = 0.0;
        for (int f = 0; f < 40; ++f) {
            s.step(1.0f / 60.0f);
            Vec3 P(0.0f);
            for (size_t i = 0; i < 2; ++i) {
                if (s.invMass[i] > 0.0f) P += (1.0f / s.invMass[i]) * s.velocities[i];
            }
            if (f == 0 && !pinLeft) P0 = P;
            maxDP = std::max(maxDP, static_cast<double>(glm::length(P - P0)));
        }
        return maxDP;
    };
    double freeDP = probeMomentum(false);
    double pinnedDP = probeMomentum(true);
    CLO3D_CHECK(freeDP < 1e-4 && "Free asymmetric slack transition must keep internal linear momentum bounded");
    CLO3D_CHECK(pinnedDP > 0.05 && "Clamped slack transition transfers impulse to pinned support");

    // 2) Tiny compression with large negative lambda must solve KKT root instead of overshooting into tension.
    {
        std::vector<Vec3> pos = {Vec3(0.0f), Vec3(0.0199f, 0.0f, 0.0f)};
        std::vector<float> invMass = {0.0f, 25000.0f};
        XPBDDistanceConstraintData c;
        c.p1 = 0; c.p2 = 1; c.restLength = 0.02f; c.tributaryArea = 0.00025f;
        c.compliance = (0.02f * 0.02f) / (1000.0f * c.tributaryArea);
        c.allowNonlinearCurve = true; c.cosWarp = 1.0f;
        c.linearWarpK = 1000.0f; c.linearWeftK = 1000.0f; c.linearShearK = 1000.0f;
        c.lambda = -5e-7f; // wSum * (-lambda) = +12.5 mm >> 0.1 mm compression
        FabricTensileCurve stiff("Stiff", {{0.0f,0.0f},{0.10f,100.0f},{0.30f,2000.0f}}, 1000.0f);
        XPBDConstraintSolver::solveDistance(c, pos, invMass, 1.0f / 240.0f, &stiff, &stiff);
        const float epsAfter = (glm::length(pos[1] - pos[0]) - c.restLength) / c.restLength;
        CLO3D_CHECK(epsAfter < 0.05f && "Slack KKT clamp must not blast compressed spring to large positive strain");
        CLO3D_CHECK(c.lambda < 0.0f && "KKT transition back to active tension retains negative multiplier");
    }

    // 3) Unilateral multi-cycle & shared-particle order independence have zero slack residual multiplier.
    auto runShared = [](bool rev) -> float {
        XPBDClothSolver s; s.gravity = Vec3(0.0f); s.substeps = 4; s.iterationsPerSubstep = 15;
        FabricTensileCurve cv("NL", {{0.0f,0.0f},{0.05f,10.0f},{0.15f,80.0f},{0.30f,400.0f}}, 500.0f);
        s.warpTensileCurve = cv; s.weftTensileCurve = cv;
        s.positions = {Vec3(0.0f), Vec3(0.1f,0.0f,0.0f), Vec3(0.2f,0.0f,0.0f)};
        s.prevPositions = s.positions; s.velocities.assign(3, Vec3(0.0f));
        s.invMass = {0.0f, 10.0f, 0.0f};
        for (uint32_t i = 0; i < 2; ++i) {
            XPBDDistanceConstraintData c;
            c.p1 = i; c.p2 = i + 1; c.restLength = 0.1f; c.tributaryArea = 0.01f;
            c.compliance = 1.0f / 500.0f; c.allowNonlinearCurve = true; c.cosWarp = 1.0f;
            c.linearWarpK = 500.0f; c.linearWeftK = 500.0f; c.linearShearK = 500.0f;
            s.distanceConstraints.push_back(c);
        }
        if (rev) std::reverse(s.distanceConstraints.begin(), s.distanceConstraints.end());
        for (int f = 0; f < 30; ++f) {
            s.positions[2].x = 0.2f + 0.04f * float(f + 1) / 30.0f;
            s.prevPositions[2] = s.positions[2];
            s.step(1.0f / 60.0f);
            s.velocities[1] *= 0.9f;
        }
        for (int f = 0; f < 30; ++f) {
            s.positions[2].x = 0.24f - 0.09f * float(f + 1) / 30.0f;
            s.prevPositions[2] = s.positions[2];
            s.step(1.0f / 60.0f);
            s.velocities[1] *= 0.9f;
        }
        for (const auto& dc : s.distanceConstraints) {
            float d = glm::length(s.positions[dc.p2] - s.positions[dc.p1]);
            if (d <= dc.restLength + 1e-7f) CLO3D_CHECK(std::fabs(dc.lambda) < 1e-12f);
        }
        return s.positions[1].x;
    };
    float midFwd = runShared(false), midRev = runShared(true);
    CLO3D_CHECK(std::fabs(midFwd - midRev) < 1e-5f && "Shared-particle slack release order symmetric");
    std::printf("PASS: slack_impulse_release_and_conservation_bounds (freeDP=%.2e, pinnedDP=%.4f)\n",
                freeDP, pinnedDP);
}

static void test_triangulation_topology_symmetry_and_parity() {
    SpecimenGeometry geom; geom.length_m = 0.20f; geom.width_m = 0.05f;
    geom.lengthSegments = 10; geom.widthSegments = 4;
    XPBDClothSolver::OrthotropicMaterialInput mat;
    mat.density_kg_m2 = 0.16f;
    mat.stretch_warp_N_m = 600.0f; mat.stretch_weft_N_m = 300.0f; mat.shear_stiffness_N_m = 200.0f;
    mat.bending_warp_Nm = 1e-4f; mat.bending_weft_Nm = 1e-4f;

    auto evalStaticReactions = [&](GarmentMesh mesh) -> std::pair<double, double> {
        // Flip Z sign if testing mirror; caller handles geometry before passing here
        XPBDClothSolver s;
        s.initFromOrthotropicPhysicalProperties(mesh, mat, Vec2(1.0f, 0.0f));
        s.selfCollisionEnabled = false; s.gravity = Vec3(0.0f);
        s.substeps = 4; s.iterationsPerSubstep = 40;
        s.dualResidualTol = 1e-8f; s.maxIterationsPerSubstep = 300;
        const int nx = 11, nz = 5;
        for (int iz = 0; iz < nz; ++iz) {
            s.pin(iz * nx); s.pin(iz * nx + nx - 1);
            s.positions[iz * nx + nx - 1].x += 0.10f * geom.length_m;
            s.prevPositions[iz * nx + nx - 1] = s.positions[iz * nx + nx - 1];
        }
        for (int f = 0; f < 40; ++f) {
            s.step(1.0f / 60.0f);
            for (size_t i = 0; i < s.velocities.size(); ++i) {
                if (s.invMass[i] > 0.0f) s.velocities[i] *= 0.80f;
            }
        }
        double fxL = 0.0, fzL = 0.0;
        for (const auto& dc : s.distanceConstraints) {
            bool b1 = (dc.p1 % nx == 0), b2 = (dc.p2 % nx == 0);
            if (b1 != b2) {
                Vec3 d = s.positions[dc.p2] - s.positions[dc.p1];
                float dist = glm::length(d);
                float k = 0.0f;
                XPBDConstraintSolver::evaluateDirectionalSpringStiffness(
                    dc, (dist - dc.restLength) / dc.restLength, nullptr, nullptr, k);
                float fMag = k * (dist - dc.restLength);
                float sgn = b1 ? 1.0f : -1.0f;
                fxL += sgn * fMag * (d.x / dist);
                fzL += sgn * fMag * (d.z / dist);
            }
        }
        return {fxL, fzL};
    };

    GarmentMesh uniMesh = FabricCalibrationRunner::createRectangularSpecimenMesh(
        geom, FabricCalibrationRunner::SpecimenTriangulation::UNILATERAL);
    GarmentMesh revMesh = uniMesh;
    for (auto& v : revMesh.vertices) v.z = geom.width_m - v.z;
    for (size_t i = 0; i < revMesh.indices.size(); i += 3) std::swap(revMesh.indices[i + 1], revMesh.indices[i + 2]);
    GarmentMesh chevMesh = FabricCalibrationRunner::createRectangularSpecimenMesh(
        geom, FabricCalibrationRunner::SpecimenTriangulation::CHEVRON);

    auto [fxU, fzU] = evalStaticReactions(uniMesh);
    auto [fxR, fzR] = evalStaticReactions(revMesh);
    auto [fxC, fzC] = evalStaticReactions(chevMesh);

    CLO3D_CHECK(std::fabs(fxU - fxR) < 1e-2 && "Mirrored unilateral triangulations must produce identical Fx");
    CLO3D_CHECK(std::fabs(fzU + fzR) < 1e-2 && std::fabs(fzU) > 0.05 && "Chiral unilateral pair must flip Fz sign");
    CLO3D_CHECK(std::fabs(fzC) < 0.02 && "Chevron alternating diagonals cancel macroscopic Fz");
    CLO3D_CHECK(fxC > fxU && "Chevron stiffer axial response check");

    std::printf("PASS: triangulation_topology_symmetry_and_parity (UNI Fx=%.4f Fz=%.4f | REV Fz=%.4f | CHEV Fx=%.4f Fz=%.4f)\n",
                fxU, fzU, fzR, fxC, fzC);
}

static void test_constraint_order_convergence_and_determinism() {
    FabricTensileCurve cJ("StrongJ",
        {{0.0f,0.0f},{0.05f,2.0f},{0.10f,8.0f},{0.15f,30.0f},{0.20f,100.0f},{0.30f,400.0f},{0.50f,1500.0f}},
        40.0f);
    XPBDClothSolver::OrthotropicMaterialInput mat;
    mat.density_kg_m2 = 1.0f; // Well-conditioned mass so convergence completes rapidly in unit test
    mat.stretch_warp_N_m = 40.0f; mat.stretch_weft_N_m = 40.0f; mat.shear_stiffness_N_m = 40.0f;
    mat.bending_warp_Nm = 1e-4f; mat.bending_weft_Nm = 1e-4f;
    mat.warpCurve = cJ; mat.weftCurve = cJ;

    SpecimenGeometry geom; geom.length_m = 0.16f; geom.width_m = 0.06f;
    geom.lengthSegments = 6; geom.widthSegments = 2;
    const int nx = 7, nz = 3;
    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(
        geom, FabricCalibrationRunner::SpecimenTriangulation::CHEVRON);

    auto runOrder = [&](int ordMode, int iters, std::vector<Vec3>* outPos = nullptr) -> std::pair<double, double> {
        XPBDClothSolver s;
        s.initFromOrthotropicPhysicalProperties(mesh, mat, Vec2(1.0f, 0.0f));
        s.selfCollisionEnabled = false; s.gravity = Vec3(0.0f);
        s.substeps = 4; s.iterationsPerSubstep = iters;
        if (ordMode == 1) std::reverse(s.distanceConstraints.begin(), s.distanceConstraints.end());
        else if (ordMode == 2) {
            std::mt19937 rng(42);
            std::shuffle(s.distanceConstraints.begin(), s.distanceConstraints.end(), rng);
        } else if (ordMode == 3) {
            std::sort(s.distanceConstraints.begin(), s.distanceConstraints.end(), [&](const auto& a, const auto& b) {
                int ax = a.p1 % nx, bx = b.p1 % nx;
                return ax != bx ? ax < bx : (a.p1 != b.p1 ? a.p1 < b.p1 : a.p2 < b.p2);
            });
        }
        for (int iz = 0; iz < nz; ++iz) { s.pin(iz * nx); s.pin(iz * nx + nx - 1); }
        for (int f = 0; f < 30; ++f) {
            float fr = std::min(1.0f, float(f + 1) / 15.0f);
            for (int iz = 0; iz < nz; ++iz) {
                uint32_t r = iz * nx + nx - 1;
                s.positions[r].x = mesh.vertices[r].x + geom.length_m * 0.20f * fr;
                s.prevPositions[r] = s.positions[r];
            }
            s.step(1.0f / 60.0f);
            for (size_t i = 0; i < s.velocities.size(); ++i) if (s.invMass[i] > 0.0f) s.velocities[i] *= 0.80f;
        }
        if (outPos) *outPos = s.positions;
        double fxL = 0.0, fxR = 0.0;
        for (const auto& c : s.distanceConstraints) {
            Vec3 d = s.positions[c.p2] - s.positions[c.p1];
            double dist = glm::length(d);
            float kS = 0.0f;
            if (!XPBDConstraintSolver::evaluateDirectionalSpringStiffness(
                    c, float((dist - c.restLength) / c.restLength), &cJ, &cJ, kS)) continue;
            double fMag = kS * (dist - c.restLength);
            int c1 = c.p1 % nx, c2 = c.p2 % nx;
            if ((c1 == 0) != (c2 == 0)) fxL += ((c1 == 0) ? 1.0 : -1.0) * fMag * (d.x / dist);
            if ((c1 == nx - 1) != (c2 == nx - 1)) fxR += ((c1 == nx - 1) ? -1.0 : 1.0) * fMag * (d.x / dist);
        }
        return {fxL, fxR};
    };

    // Bitwise determinism of Shuffled(seed=42)
    std::vector<Vec3> shPos1, shPos2;
    runOrder(2, 40, &shPos1);
    runOrder(2, 40, &shPos2);
    CLO3D_CHECK(std::memcmp(shPos1.data(), shPos2.data(), shPos1.size() * sizeof(Vec3)) == 0 &&
                "Shuffled seed-42 constraint order must be bitwise deterministic");

    // Iteration convergence sweep across all 4 orderings
    double spread15 = 0.0, spread400 = 0.0, maxImbal400 = 0.0;
    for (int B : {15, 80, 400}) {
        double minL = 1e9, maxL = -1e9, minAvg = 1e9, maxAvg = -1e9, maxImbal = 0.0;
        std::pair<double, double> origF{0, 0}, revF{0, 0};
        for (int ord = 0; ord < 4; ++ord) {
            auto [fxL, fxR] = runOrder(ord, B);
            if (ord == 0) origF = {fxL, fxR};
            if (ord == 1) revF = {fxL, fxR};
            double favg = 0.5 * (fxL + fxR);
            minL = std::min(minL, fxL); maxL = std::max(maxL, fxL);
            minAvg = std::min(minAvg, favg); maxAvg = std::max(maxAvg, favg);
            maxImbal = std::max(maxImbal, std::fabs(fxL - fxR));
        }
        // Forward/Reversed mirror symmetry check
        CLO3D_CHECK(std::fabs(origF.first - revF.second) < 1e-3 && "Original FxL must mirror Reversed FxR");
        if (B == 15) spread15 = maxL - minL;
        if (B == 400) {
            spread400 = maxL - minL;
            maxImbal400 = maxImbal;
            CLO3D_CHECK((maxAvg - minAvg) < 0.05 && "Converged Favg must agree across all 4 constraint orders");
        }
    }
    CLO3D_CHECK(spread400 < 0.1 * spread15 && spread400 < 0.05 &&
                "Cross-order FxL spread must shrink monotonically to convergence");
    CLO3D_CHECK(maxImbal400 < 0.05 && "Converged force imbalance |FxL-FxR| must vanish");
    std::printf("PASS: constraint_order_convergence_and_determinism (spread15=%.4f N -> spread400=%.4f N, |dF|400=%.4f N)\n",
                spread15, spread400, maxImbal400);
}

static void test_plateau_lock_equivalent_equilibria_and_cycles() {
    FabricTensileCurve cLock("PlateauLock",
        {{0.0f,0.0f},{0.05f,50.0f},{0.10f,50.0f},{0.15f,51.0f},{0.20f,500.0f},{0.30f,2000.0f}},
        1000.0f);

    // 1) 1D 6-edge chain on flat plateau [0.05, 0.10] (T = 50 N/m, W = 0.05 m -> F_exact = 2.5000 N, E_exact = 0.037500 J)
    const int ne = 6;
    const float L0 = 0.05f, A = L0 * 0.05f;
    std::vector<std::vector<double>> orderStrains;
    for (int ord = 0; ord < 3; ++ord) {
        XPBDClothSolver s; s.gravity = Vec3(0.0f); s.substeps = 4; s.iterationsPerSubstep = 200;
        s.warpTensileCurve = cLock; s.weftTensileCurve = cLock;
        for (int i = 0; i <= ne; ++i) {
            s.positions.push_back(Vec3(i * L0, 0.0f, 0.0f));
            s.prevPositions.push_back(s.positions.back());
            s.velocities.push_back(Vec3(0.0f));
            s.invMass.push_back((i == 0 || i == ne) ? 0.0f : (1.0f / 0.0004f));
        }
        for (int i = 0; i < ne; ++i) {
            XPBDDistanceConstraintData c;
            c.p1 = i; c.p2 = i + 1; c.restLength = L0; c.tributaryArea = A;
            c.compliance = (L0 * L0) / (1000.0f * A);
            c.allowNonlinearCurve = true; c.cosWarp = 1.0f;
            c.linearWarpK = 1000.0f; c.linearWeftK = 1000.0f; c.linearShearK = 1000.0f;
            s.distanceConstraints.push_back(c);
        }
        if (ord == 1) std::reverse(s.distanceConstraints.begin(), s.distanceConstraints.end());
        else if (ord == 2) { std::mt19937 rng(42); std::shuffle(s.distanceConstraints.begin(), s.distanceConstraints.end(), rng); }

        for (int f = 0; f < 150; ++f) {
            float fr = std::min(1.0f, float(f + 1) / 30.0f);
            s.positions[ne].x = ne * L0 * (1.0f + 0.075f * fr);
            s.prevPositions[ne] = s.positions[ne];
            s.step(1.0f / 60.0f);
            for (size_t i = 0; i < s.velocities.size(); ++i) if (s.invMass[i] > 0.0f) s.velocities[i] *= 0.85f;
        }
        double epot = 0.0, sumEps = 0.0, maxNetF = 0.0, maxV = 0.0;
        std::vector<double> epsVec(ne), fVec(ne);
        for (int i = 0; i < ne; ++i) {
            double e = (glm::length(s.positions[i + 1] - s.positions[i]) - L0) / L0;
            epsVec[i] = e; sumEps += e;
            fVec[i] = cLock.evaluateTension(static_cast<float>(e)) * 0.05;
            // Exact piecewise integral on [0, 0.10]: 0.5*50*0.05 + 50*(e - 0.05) for e in [0.05, 0.10]
            double eArea = (e <= 0.05) ? (0.5 * 1000.0 * e * e) : (1.25 + 50.0 * (e - 0.05));
            epot += A * eArea;
        }
        for (int i = 1; i < ne; ++i) maxNetF = std::max(maxNetF, std::fabs(fVec[i] - fVec[i - 1]));
        for (size_t i = 0; i < s.velocities.size(); ++i)
            if (s.invMass[i] > 0.0f) maxV = std::max(maxV, static_cast<double>(glm::length(s.velocities[i])));

        CLO3D_CHECK(std::fabs(fVec[0] - 2.5) < 1e-3 && std::fabs(fVec[ne - 1] - 2.5) < 1e-3 &&
                    "Plateau equilibrium force must match exact 2.5000 N");
        CLO3D_CHECK(maxNetF < 1e-3 && "Plateau internal nodal force balance must hold");
        CLO3D_CHECK(std::fabs(epot - 0.0375) < 1e-4 && "Plateau constitutive energy must match 0.037500 J");
        CLO3D_CHECK(std::fabs(sumEps - 6.0 * 0.075) < 1e-4 && "Total extension must match prescribed 7.5%");
        CLO3D_CHECK(maxV < 5e-3 && "1D plateau chain must settle cleanly");
        orderStrains.push_back(epsVec);
    }
    // Confirm distinct strain distributions exist among equivalent equilibria
    double strainDiff = 0.0;
    for (int i = 0; i < ne; ++i) strainDiff = std::max(strainDiff, std::fabs(orderStrains[0][i] - orderStrains[2][i]));
    CLO3D_CHECK(strainDiff > 0.005 && "Flat plateau admits distinct valid strain distributions with identical energy");

    // 2) Cross-interaction: PlateauLock + Shuffled42 + 5x repeated loading/unloading cycles (0 -> 20% -> 0)
    SpecimenGeometry geom; geom.length_m = 0.16f; geom.width_m = 0.06f;
    geom.lengthSegments = 6; geom.widthSegments = 2;
    const int nx = 7, nz = 3;
    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(
        geom, FabricCalibrationRunner::SpecimenTriangulation::UNILATERAL);
    XPBDClothSolver::OrthotropicMaterialInput mat;
    mat.density_kg_m2 = 0.5f;
    mat.stretch_warp_N_m = 1000.0f; mat.stretch_weft_N_m = 1000.0f; mat.shear_stiffness_N_m = 1000.0f;
    mat.bending_warp_Nm = 1e-4f; mat.bending_weft_Nm = 1e-4f;
    mat.warpCurve = cLock; mat.weftCurve = cLock;
    XPBDClothSolver s; s.initFromOrthotropicPhysicalProperties(mesh, mat, Vec2(1.0f, 0.0f));
    s.selfCollisionEnabled = false; s.gravity = Vec3(0.0f); s.substeps = 4; s.iterationsPerSubstep = 80;
    { std::mt19937 rng(42); std::shuffle(s.distanceConstraints.begin(), s.distanceConstraints.end(), rng); }
    for (int iz = 0; iz < nz; ++iz) { s.pin(iz * nx); s.pin(iz * nx + nx - 1); }

    const std::vector<float> cyc = {0.0f, 0.20f, 0.0f, 0.20f, 0.0f, 0.20f, 0.0f, 0.20f, 0.0f, 0.20f, 0.0f};
    for (size_t st = 1; st < cyc.size(); ++st) {
        for (int f = 0; f < 16; ++f) {
            float fr = std::min(1.0f, float(f + 1) / 8.0f);
            float e = cyc[st - 1] + (cyc[st] - cyc[st - 1]) * fr;
            for (int iz = 0; iz < nz; ++iz) {
                uint32_t r = iz * nx + nx - 1;
                s.positions[r].x = mesh.vertices[r].x + geom.length_m * e;
                s.prevPositions[r] = s.positions[r];
            }
            s.step(1.0f / 60.0f);
            for (size_t i = 0; i < s.velocities.size(); ++i) if (s.invMass[i] > 0.0f) s.velocities[i] *= 0.80f;
        }
    }
    double restFx = 0.0;
    for (const auto& c : s.distanceConstraints) {
        CLO3D_CHECK(std::isfinite(c.lambda));
        if ((c.p1 % nx == 0) != (c.p2 % nx == 0)) {
            Vec3 d = s.positions[c.p2] - s.positions[c.p1];
            float dist = glm::length(d);
            float kS = 0.0f;
            if (XPBDConstraintSolver::evaluateDirectionalSpringStiffness(
                    c, (dist - c.restLength) / c.restLength, &cLock, &cLock, kS))
                restFx += ((c.p1 % nx == 0) ? 1.0f : -1.0f) * (kS * (dist - c.restLength)) * (d.x / dist);
        }
    }
    CLO3D_CHECK(std::fabs(restFx) < 1e-2 && "PlateauLock shuffled 5-cycle unload must return to zero force");
    std::printf("PASS: plateau_lock_equivalent_equilibria_and_cycles (strainDiff=%.4f, 5cycRestFx=%.5f N)\n",
                strainDiff, restFx);
}

static void test_nonlinear_cross_interactions_slack_grainline_and_dt() {
    FabricTensileCurve cJ("StrongJ",
        {{0.0f,0.0f},{0.05f,2.0f},{0.10f,8.0f},{0.15f,30.0f},{0.20f,100.0f},{0.30f,400.0f},{0.50f,1500.0f}},
        40.0f);
    FabricTensileCurve cWeft("SoftWeft",
        {{0.0f,0.0f},{0.10f,5.0f},{0.20f,25.0f},{0.40f,150.0f}}, 50.0f);

    // 1) StrongJ + Reversed order + tiny-compression slack (-0.2%) + reload (15%) + grainline switch during unload
    SpecimenGeometry geom; geom.length_m = 0.16f; geom.width_m = 0.06f;
    geom.lengthSegments = 6; geom.widthSegments = 2;
    const int nx = 7, nz = 3;
    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(
        geom, FabricCalibrationRunner::SpecimenTriangulation::UNILATERAL);
    XPBDClothSolver::OrthotropicMaterialInput mat;
    mat.density_kg_m2 = 0.5f;
    mat.stretch_warp_N_m = 40.0f; mat.stretch_weft_N_m = 50.0f; mat.shear_stiffness_N_m = 40.0f;
    mat.bending_warp_Nm = 1e-4f; mat.bending_weft_Nm = 1e-4f;
    mat.warpCurve = cJ; mat.weftCurve = cWeft;

    XPBDClothSolver s; s.initFromOrthotropicPhysicalProperties(mesh, mat, Vec2(1.0f, 0.0f));
    std::reverse(s.distanceConstraints.begin(), s.distanceConstraints.end());
    s.selfCollisionEnabled = false; s.gravity = Vec3(0.0f); s.substeps = 4; s.iterationsPerSubstep = 80;
    for (int iz = 0; iz < nz; ++iz) { s.pin(iz * nx); s.pin(iz * nx + nx - 1); }

    auto driveTo = [&](float e0, float e1, int nF) {
        for (int f = 0; f < nF; ++f) {
            float fr = std::min(1.0f, float(f + 1) / float(std::max(1, nF / 2)));
            float e = e0 + (e1 - e0) * fr;
            for (int iz = 0; iz < nz; ++iz) {
                uint32_t r = iz * nx + nx - 1;
                s.positions[r].x = mesh.vertices[r].x + geom.length_m * e;
                s.prevPositions[r] = s.positions[r];
            }
            s.step(1.0f / 60.0f);
            for (size_t i = 0; i < s.velocities.size(); ++i) if (s.invMass[i] > 0.0f) s.velocities[i] *= 0.80f;
        }
    };
    driveTo(0.0f, 0.20f, 20);
    driveTo(0.20f, -0.002f, 20);
    for (const auto& c : s.distanceConstraints) {
        float d = glm::length(s.positions[c.p2] - s.positions[c.p1]);
        float kS = 0.0f;
        if (!XPBDConstraintSolver::evaluateDirectionalSpringStiffness(
                c, (d - c.restLength) / c.restLength, &cJ, &cWeft, kS)) {
            CLO3D_CHECK(std::fabs(c.lambda) < 1e-12f && "Slack constraint after tiny compression must have zero lambda");
        }
    }
    driveTo(-0.002f, 0.15f, 20);
    // Rotate grainline 0 deg -> 45 deg during nonlinear unloading back to 0%
    const float invS2 = 0.70710678f;
    for (auto& c : s.distanceConstraints) {
        float cw = std::fabs(c.cosWarp * invS2 - c.sinWarp * invS2);
        float sw = std::fabs(c.cosWarp * invS2 + c.sinWarp * invS2);
        c.cosWarp = cw; c.sinWarp = sw;
    }
    driveTo(0.15f, 0.0f, 20);
    double restFx = 0.0;
    for (const auto& c : s.distanceConstraints) {
        if ((c.p1 % nx == 0) != (c.p2 % nx == 0)) {
            Vec3 d = s.positions[c.p2] - s.positions[c.p1];
            float dist = glm::length(d);
            float kS = 0.0f;
            if (XPBDConstraintSolver::evaluateDirectionalSpringStiffness(
                    c, (dist - c.restLength) / c.restLength, &cJ, &cWeft, kS))
                restFx += ((c.p1 % nx == 0) ? 1.0f : -1.0f) * (kS * (dist - c.restLength)) * (d.x / dist);
        }
    }
    CLO3D_CHECK(std::fabs(restFx) < 1e-2 && "Grainline-rotated nonlinear unload must settle to zero force");

    // 2) Shared-particle 5-spring simultaneous slack enter/leave across dt in {1/120, 1/60, 1/30}
    for (float dt : {1.0f / 120.0f, 1.0f / 60.0f, 1.0f / 30.0f}) {
        XPBDClothSolver ch; ch.gravity = Vec3(0.0f); ch.substeps = 4; ch.iterationsPerSubstep = 20;
        ch.warpTensileCurve = cJ; ch.weftTensileCurve = cJ;
        for (int i = 0; i < 6; ++i) {
            ch.positions.push_back(Vec3(i * 0.1f, 0.0f, 0.0f));
            ch.prevPositions.push_back(ch.positions.back());
            ch.velocities.push_back(Vec3(0.0f));
            ch.invMass.push_back((i == 0 || i == 5) ? 0.0f : 10.0f);
        }
        for (uint32_t i = 0; i < 5; ++i) {
            XPBDDistanceConstraintData c; c.p1 = i; c.p2 = i + 1; c.restLength = 0.1f; c.tributaryArea = 0.01f;
            c.compliance = 1.0f / 40.0f; c.allowNonlinearCurve = true; c.cosWarp = 1.0f;
            c.linearWarpK = 40.0f; c.linearWeftK = 40.0f; c.linearShearK = 40.0f;
            ch.distanceConstraints.push_back(c);
        }
        for (int cyc = 0; cyc < 5; ++cyc) {
            for (int f = 0; f < 10; ++f) {
                ch.positions[5].x = 0.58f; ch.prevPositions[5] = ch.positions[5];
                ch.step(dt); for (auto& v : ch.velocities) v *= 0.85f;
            }
            for (int f = 0; f < 10; ++f) {
                ch.positions[5].x = 0.44f; ch.prevPositions[5] = ch.positions[5];
                ch.step(dt); for (auto& v : ch.velocities) v *= 0.85f;
            }
            for (const auto& c : ch.distanceConstraints) {
                float d = glm::length(ch.positions[c.p2] - ch.positions[c.p1]);
                if (d <= c.restLength + 1e-7f) CLO3D_CHECK(std::fabs(c.lambda) < 1e-12f);
            }
        }
    }
    std::printf("PASS: nonlinear_cross_interactions_slack_grainline_and_dt (restFx=%.6f N)\n", restFx);
}

static void test_warm_start_convergence_and_validation() {
    // 1) Verify combined evaluateSecantAndTangent matches separate calls across knots, knees, plateaus & slack
    FabricTensileCurve cJ("StrongJ",
        {{0.0f, 0.0f}, {0.05f, 2.0f}, {0.10f, 8.0f}, {0.15f, 30.0f},
         {0.20f, 100.0f}, {0.30f, 400.0f}, {0.50f, 1500.0f}}, 40.0f);
    for (float e : {-0.05f, 0.0f, 1e-5f, 0.05f, 0.125f, 0.20f, 0.35f, 0.65f}) {
        float sec = -1.0f, tan = -1.0f;
        cJ.evaluateSecantAndTangent(e, sec, tan);
        CLO3D_CHECK(std::fabs(sec - cJ.evaluateSecantStiffness(e)) <= 1e-6f * std::max(1.0f, sec));
        CLO3D_CHECK(std::fabs(tan - cJ.evaluateTangentStiffness(e)) <= 1e-6f * std::max(1.0f, tan));
    }

    // 2) Matched-initial-state 10x4 CHEVRON StrongJ convergence across all 4 constraint orderings
    SpecimenGeometry geom; geom.length_m = 0.20f; geom.width_m = 0.05f;
    geom.lengthSegments = 10; geom.widthSegments = 4;
    const int nx = 11, nz = 5;
    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(
        geom, FabricCalibrationRunner::SpecimenTriangulation::CHEVRON);
    // Use chevron pattern matching FabricCalibrationRunner via deterministic diagonal swap on odd columns
    XPBDClothSolver::OrthotropicMaterialInput ortho;
    ortho.density_kg_m2 = 0.16f;
    ortho.stretch_warp_N_m = 40.0f; ortho.stretch_weft_N_m = 40.0f; ortho.shear_stiffness_N_m = 40.0f;
    ortho.bending_warp_Nm = 1e-4f; ortho.bending_weft_Nm = 1e-4f;
    ortho.warpCurve = cJ; ortho.weftCurve = cJ;

    XPBDClothSolver tmpl; tmpl.initFromOrthotropicPhysicalProperties(mesh, ortho, Vec2(1, 0));
    for (int iz = 0; iz < nz; ++iz) { tmpl.pin(iz * nx); tmpl.pin(iz * nx + nx - 1); }
    for (size_t i = 0; i < tmpl.positions.size(); ++i) {
        tmpl.positions[i].x = mesh.vertices[i].x * 1.20f;
        tmpl.prevPositions[i] = tmpl.positions[i];
    }

    std::vector<double> orderFavg;
    for (int ord = 0; ord < 4; ++ord) {
        XPBDClothSolver s = tmpl;
        s.selfCollisionEnabled = false; s.gravity = Vec3(0.0f);
        s.substeps = 4; s.iterationsPerSubstep = 80;
        s.analyticBendingGradient = true; s.warmStartFactor = 0.99f;
        if (ord == 1) std::reverse(s.distanceConstraints.begin(), s.distanceConstraints.end());
        else if (ord == 2) { std::mt19937 rng(42); std::shuffle(s.distanceConstraints.begin(), s.distanceConstraints.end(), rng); }
        else if (ord == 3) {
            std::sort(s.distanceConstraints.begin(), s.distanceConstraints.end(), [&](const auto& a, const auto& b) {
                int ax = a.p1 % nx, bx = b.p1 % nx;
                return ax != bx ? ax < bx : (a.p1 != b.p1 ? a.p1 < b.p1 : a.p2 < b.p2);
            });
        }
        for (int f = 0; f < 30; ++f) {
            s.step(1.0f / 60.0f);
            for (auto& v : s.velocities) v *= 0.80f;
        }
        double fxL = 0.0, fxR = 0.0;
        for (const auto& c : s.distanceConstraints) {
            Vec3 d = s.positions[c.p2] - s.positions[c.p1];
            double dist = glm::length(d);
            float kS = 0.0f;
            if (XPBDConstraintSolver::evaluateDirectionalSpringStiffness(
                    c, float((dist - c.restLength) / c.restLength), &cJ, &cJ, kS)) {
                double fMag = double(kS) * (dist - c.restLength);
                int c1 = c.p1 % nx, c2 = c.p2 % nx;
                if (c1 == 0 && c2 != 0) fxL += fMag * (d.x / dist);
                if (c2 == 0 && c1 != 0) fxL -= fMag * (d.x / dist);
                if (c1 == nx - 1 && c2 != nx - 1) fxR -= fMag * (d.x / dist);
                if (c2 == nx - 1 && c1 != nx - 1) fxR += fMag * (d.x / dist);
            }
        }
        CLO3D_CHECK(std::fabs(fxL - fxR) < 0.5 && "Warm-started 4-order sweep must achieve < 0.5 N end-to-end balance at B=80");
        orderFavg.push_back(0.5 * (fxL + fxR));
    }
    const double fMin = *std::min_element(orderFavg.begin(), orderFavg.end());
    const double fMax = *std::max_element(orderFavg.begin(), orderFavg.end());
    CLO3D_CHECK((fMax - fMin) < 0.15 && "Warm-started 4-order mean tension spread must be < 0.15 N");

    // 3) Validation guards: dt change rescales lambda cleanly; rest-length mutation invalidates stale lambda
    XPBDClothSolver gCheck = tmpl;
    gCheck.selfCollisionEnabled = false; gCheck.gravity = Vec3(0.0f);
    gCheck.substeps = 4; gCheck.iterationsPerSubstep = 40;
    gCheck.analyticBendingGradient = true; gCheck.warmStartFactor = 1.0f;
    gCheck.step(1.0f / 60.0f);
    float lamBefore = gCheck.distanceConstraints[0].lambda;
    CLO3D_CHECK(std::fabs(lamBefore) > 1e-9f);
    // Double substep count (halve h -> quarter h^2) and mutate restLength -> fingerprint invalidation must reset to 0 before solving
    gCheck.substeps = 8;
    gCheck.distanceConstraints[0].restLength *= 1.01f;
    gCheck.iterationsPerSubstep = 1;
    gCheck.step(1.0f / 60.0f);
    // Verify finite & clean without instability
    for (const auto& p : gCheck.positions) CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
    std::printf("PASS: warm_start_convergence_and_validation (spread=%.4f N)\n", fMax - fMin);
}

static void test_warm_start_invalidation_matrix() {
    FabricTensileCurve cJ("StrongJ",
        {{0.0f, 0.0f}, {0.05f, 2.0f}, {0.10f, 8.0f}, {0.15f, 30.0f},
         {0.20f, 100.0f}, {0.30f, 400.0f}, {0.50f, 1500.0f}}, 40.0f);
    SpecimenGeometry geom; geom.length_m = 0.20f; geom.width_m = 0.08f;
    geom.lengthSegments = 6; geom.widthSegments = 3;
    const int nx = geom.lengthSegments + 1, nz = geom.widthSegments + 1;
    GarmentMesh mesh = FabricCalibrationRunner::createRectangularSpecimenMesh(
        geom, FabricCalibrationRunner::SpecimenTriangulation::UNILATERAL);

    XPBDClothSolver::OrthotropicMaterialInput ortho;
    ortho.density_kg_m2 = 0.25f; ortho.stretch_warp_N_m = 40.0f; ortho.stretch_weft_N_m = 40.0f;
    ortho.shear_stiffness_N_m = 10.0f; ortho.bending_warp_Nm = 1e-4f; ortho.bending_weft_Nm = 1e-4f;
    ortho.warpCurve = cJ; ortho.weftCurve = cJ;

    auto makeStretchSolver = [&](float wf, int iters) {
        XPBDClothSolver s;
        s.initFromOrthotropicPhysicalProperties(mesh, ortho, Vec2(1.0f, 0.0f));
        s.selfCollisionEnabled = false; s.gravity = Vec3(0.0f);
        s.substeps = 4; s.iterationsPerSubstep = iters;
        s.analyticBendingGradient = true; s.warmStartFactor = wf;
        for (int iz = 0; iz < nz; ++iz) { s.pin(iz * nx); s.pin(iz * nx + nx - 1); }
        for (size_t i = 0; i < s.positions.size(); ++i) {
            s.positions[i].x = mesh.vertices[i].x * 1.15f;
            s.prevPositions[i] = s.positions[i];
        }
        return s;
    };

    auto sumNonZeroLambda = [](const XPBDClothSolver& s) {
        double sum = 0.0;
        for (const auto& c : s.distanceConstraints) sum += std::fabs(c.lambda);
        return sum;
    };

    // Case 1: Repeated valid frames reuse warm-start (reuses > 0, resets == 0)
    // and improve residual compared to cold start (wf=0).
    XPBDClothSolver cold = makeStretchSolver(0.0f, 15);
    XPBDClothSolver warm = makeStretchSolver(0.95f, 15);
    for (int f = 0; f < 10; ++f) {
        cold.step(1.0f / 60.0f);
        warm.step(1.0f / 60.0f);
    }
    CLO3D_CHECK(cold.diagnostics.warmStartReuses == 0);
    CLO3D_CHECK(warm.diagnostics.warmStartReuses > 0 && warm.diagnostics.warmStartResets == 0);
    CLO3D_CHECK(warm.diagnostics.meanDistanceConstraintError <= cold.diagnostics.meanDistanceConstraintError);

    // Case 2: Timestep shift (1/60 -> 1/120 -> 1/30) rescales cleanly (<= 25x ratio)
    const uint64_t reusesBeforeDt = warm.diagnostics.warmStartReuses;
    warm.step(1.0f / 120.0f);
    warm.step(1.0f / 30.0f); // 1/120 -> 1/30 is 16x h^2 scale (within 25x cap)
    CLO3D_CHECK(warm.diagnostics.warmStartReuses == reusesBeforeDt + 2 * static_cast<uint64_t>(warm.substeps));
    CLO3D_CHECK(warm.diagnostics.warmStartResets == 0);
    for (const auto& p : warm.positions) CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));

    // Case 3: Linear / orthotropic stiffness change invalidates warm-start
    {
        XPBDClothSolver s = makeStretchSolver(0.95f, 10);
        s.step(1.0f / 60.0f);
        uint64_t r0 = s.diagnostics.warmStartResets;
        s.distanceConstraints[0].compliance *= 0.25f;
        s.step(1.0f / 60.0f);
        CLO3D_CHECK(s.diagnostics.warmStartResets == r0 + 1);
    }

    // Case 4: Nonlinear curve knot mutation, clearing curves, and setNonlinearTensileCurves() invalidate
    {
        XPBDClothSolver s = makeStretchSolver(0.95f, 10);
        s.step(1.0f / 60.0f);
        uint64_t r0 = s.diagnostics.warmStartResets;
        s.warpTensileCurve.knots[1].tension_N_m *= 2.0f;
        s.step(1.0f / 60.0f);
        CLO3D_CHECK(s.diagnostics.warmStartResets == r0 + 1);

        r0 = s.diagnostics.warmStartResets;
        s.setNonlinearTensileCurves(FabricTensileCurve{}, FabricTensileCurve{});
        CLO3D_CHECK(sumNonZeroLambda(s) == 0.0);
        s.step(1.0f / 60.0f);
        s.step(1.0f / 60.0f);
        CLO3D_CHECK(s.diagnostics.warmStartReuses > 0);
    }

    // Case 5: Rest-length or grainline change invalidates warm-start
    {
        XPBDClothSolver s = makeStretchSolver(0.95f, 10);
        s.step(1.0f / 60.0f);
        uint64_t r0 = s.diagnostics.warmStartResets;
        s.distanceConstraints[0].restLength *= 1.05f;
        s.step(1.0f / 60.0f);
        CLO3D_CHECK(s.diagnostics.warmStartResets == r0 + 1);

        r0 = s.diagnostics.warmStartResets;
        s.distanceConstraints[0].cosWarp = 0.0f;
        s.distanceConstraints[0].sinWarp = 1.0f;
        s.step(1.0f / 60.0f);
        CLO3D_CHECK(s.diagnostics.warmStartResets == r0 + 1);
    }

    // Case 6: Constraint permutation preserves valid warm-start (resets == 0); topology add invalidates
    {
        XPBDClothSolver s = makeStretchSolver(0.95f, 15);
        s.step(1.0f / 60.0f);
        uint64_t re0 = s.diagnostics.warmStartReuses;
        std::mt19937 rng(123);
        std::shuffle(s.distanceConstraints.begin(), s.distanceConstraints.end(), rng);
        s.step(1.0f / 60.0f);
        CLO3D_CHECK(s.diagnostics.warmStartResets == 0);
        CLO3D_CHECK(s.diagnostics.warmStartReuses == re0 + static_cast<uint64_t>(s.substeps));

        s.addSewingConstraint(1, 2);
        CLO3D_CHECK(sumNonZeroLambda(s) == 0.0);
        s.step(1.0f / 60.0f);
    }

    // Case 7: Pinning / unpinning (invMass mutation) invalidates warm-start
    {
        XPBDClothSolver s = makeStretchSolver(0.95f, 10);
        s.step(1.0f / 60.0f);
        s.pin(1); // free interior particle -> pinned
        CLO3D_CHECK(sumNonZeroLambda(s) == 0.0);
        s.step(1.0f / 60.0f);
        uint64_t r0 = s.diagnostics.warmStartResets;
        s.invMass[1] = 1.0f; // unpin directly
        s.step(1.0f / 60.0f);
        CLO3D_CHECK(s.diagnostics.warmStartResets == r0 + 1);
    }

    // Case 8: Explicit resetWarmStart() / re-init clears multipliers
    {
        XPBDClothSolver s = makeStretchSolver(0.95f, 10);
        s.step(1.0f / 60.0f);
        CLO3D_CHECK(sumNonZeroLambda(s) > 0.0);
        s.resetWarmStart();
        CLO3D_CHECK(sumNonZeroLambda(s) == 0.0);
        s.initFromMesh(mesh, 1.0f, 1e-5f, 1e-4f);
        CLO3D_CHECK(sumNonZeroLambda(s) == 0.0);
    }

    // Case 9: Repeated slack/reload cycles (+15% -> -5% -> +15%): no ghost force on slack & tight reload match
    {
        XPBDClothSolver ref = makeStretchSolver(0.0f, 400);
        XPBDClothSolver wrm = makeStretchSolver(0.95f, 80);
        auto setEndX = [&](XPBDClothSolver& s, float strain) {
            for (int iz = 0; iz < nz; ++iz) {
                uint32_t r = iz * nx + nx - 1;
                s.positions[r].x = mesh.vertices[r].x + geom.length_m * strain;
                s.prevPositions[r] = s.positions[r];
            }
            std::fill(s.velocities.begin(), s.velocities.end(), Vec3(0.0f));
        };
        const float sched[] = {0.15f, -0.05f, 0.15f, -0.05f, 0.15f};
        for (int cyc = 0; cyc < 5; ++cyc) {
            setEndX(ref, sched[cyc]);
            setEndX(wrm, sched[cyc]);
            for (int f = 0; f < 15; ++f) {
                ref.step(1.0f / 60.0f);
                wrm.step(1.0f / 60.0f);
                std::fill(ref.velocities.begin(), ref.velocities.end(), Vec3(0.0f));
                std::fill(wrm.velocities.begin(), wrm.velocities.end(), Vec3(0.0f));
            }
            if (sched[cyc] < 0.0f) {
                for (const auto& c : wrm.distanceConstraints) {
                    const bool pureWarpOrWeft = c.allowNonlinearCurve && (c.tributaryArea > 1e-9f) &&
                        (c.cosWarp < 0.0f ? (c.orientation != ConstraintOrientation::SHEAR)
                                          : (2.0f * c.cosWarp * c.sinWarp < 1e-3f));
                    if (pureWarpOrWeft && glm::length(wrm.positions[c.p2] - wrm.positions[c.p1]) <= c.restLength) {
                        CLO3D_CHECK(std::fabs(c.lambda) < 1e-12f && "Pure warp/weft slack constraint must release lambda to 0");
                    }
                }
            }
        }
        double rms = 0.0;
        for (size_t i = 0; i < ref.positions.size(); ++i) {
            Vec3 d = wrm.positions[i] - ref.positions[i];
            rms += glm::dot(d, d);
        }
        rms = std::sqrt(rms / ref.positions.size());
        CLO3D_CHECK(rms < 5e-4 && "Slack/reload warm-started solver must match cold 400-iter ref");
    }

    std::printf("PASS: warm_start_invalidation_matrix (9 cases)\n");
}

static void test_self_collision_and_bvh_parity() {
    // 1) Self-collision flat hash & adjacency lookup + cache invalidation on addSewingConstraint
    GarmentMesh mesh = makeGridMesh(6, 6, 0.02f);
    XPBDClothSolver solver;
    solver.initFromMesh(mesh, 0.2f, 1e-4f, 1e-4f);
    solver.selfCollisionEnabled = true;
    solver.particleRadius = 0.01f; // minDist = 0.02m

    // Displace particle 0 close to non-adjacent particle 35 (0.004m apart)
    solver.positions[35] = solver.positions[0] + Vec3(0.004f, 0.0f, 0.0f);
    // Also place structurally adjacent particle 1 closer than minDist (must NOT push apart)
    const Vec3 p0Start = solver.positions[0], p1Start = solver.positions[0] + Vec3(0.004f, 0.0f, 0.0f);
    solver.positions[1] = p1Start;
    solver.resolveSelfCollisions();
    CLO3D_CHECK(glm::length(solver.positions[35] - solver.positions[0]) >= 0.02f - 1e-4f);

    // Add sewing constraint between 0 and 30 (isolated at y=10m from other grid vertices)
    // -> adjacency cache must invalidate & ignore (0, 30)
    solver.addSewingConstraint(0, 30);
    solver.positions[0] += Vec3(0.0f, 10.0f, 0.0f);
    solver.positions[30] = solver.positions[0] + Vec3(0.003f, 0.0f, 0.0f);
    const Vec3 p30Before = solver.positions[30];
    solver.resolveSelfCollisions();
    CLO3D_CHECK(glm::length(solver.positions[30] - p30Before) < 1e-6f && "New sewing pair must be skipped by adjacency table");

    // 2) BVH closestFiltered() parity against brute-force closestPointOnTriangle
    std::vector<Vec3> boxV = {
        {0,0,0}, {1,0,0}, {1,1,0}, {0,1,0},
        {0,0,1}, {1,0,1}, {1,1,1}, {0,1,1}
    };
    std::vector<uint32_t> boxI = {
        0,2,1, 0,3,2,  4,5,6, 4,6,7,
        0,1,5, 0,5,4,  2,3,7, 2,7,6,
        0,4,7, 0,7,3,  1,2,6, 1,6,5
    };
    GarmentMesh boxMesh;
    boxMesh.vertices = boxV;
    boxMesh.indices = boxI;
    DeformableBodyCollider col;
    CLO3D_CHECK(col.build(boxMesh));
    std::vector<Vec3> movedV = boxV;
    for (auto& v : movedV) v = v * 0.9f + Vec3(0.1f, -0.05f, 0.02f);
    col.update(movedV);
    col.setInterpolation(0.6f);
    std::mt19937 rng(77);
    std::uniform_real_distribution<float> dist(-0.4f, 1.4f);
    for (int k = 0; k < 50; ++k) {
        Vec3 q(dist(rng), dist(rng), dist(rng));
        BodyContact bvh = col.closest(q, 2.0f);
        double bruteBest2 = 4.0;
        for (uint32_t t = 0; t < col.triangleCount(); ++t) {
            const glm::dvec3 a(col.triangleQueryVertex(t, 0));
            const glm::dvec3 b(col.triangleQueryVertex(t, 1));
            const glm::dvec3 c(col.triangleQueryVertex(t, 2));
            double d2 = closestPointOnTriangle(glm::dvec3(q), a, b, c).distanceSquared;
            if (d2 < bruteBest2) bruteBest2 = d2;
        }
        CLO3D_CHECK(bvh.found);
        CLO3D_CHECK(std::fabs(double(std::fabs(bvh.signedDistance)) - std::sqrt(bruteBest2)) < 1e-5);
    }
    std::printf("PASS: self_collision_and_bvh_parity\n");
}

// 2026-11-22 regression attribution: three optimisations (flat-hash self-collision,
// reciprocal-form analytic bending, 1/(1/compliance) in the linear distance path) were
// documented as result-preserving but changed float rounding, which flipped the pass/fail
// outcome of five garment motion tests. The garment motion tests are sensitive to rounding,
// so these optimised paths must stay bit-identical to their references. This test pins that.
static bool bitwiseEqual(const std::vector<Vec3>& a, const std::vector<Vec3>& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(Vec3)) == 0;
}

// Reference self-collision: the original unordered_map grid of XPBDClothSolver (before the
// flat-hash optimisation), over the solver's public state.
static void referenceResolveSelfCollisions(XPBDClothSolver& s) {
    auto& positions = s.positions;
    const auto& invMass = s.invMass;
    if (!s.selfCollisionEnabled || positions.size() < 2) return;
    float cellSize = std::max(s.particleRadius * 2.0f, 1e-4f);
    auto cellOf = [&](const Vec3& p) {
        return std::array<int, 3>{static_cast<int>(std::floor(p.x / cellSize)), static_cast<int>(std::floor(p.y / cellSize)),
                                  static_cast<int>(std::floor(p.z / cellSize))};
    };
    auto hashCell = [](const std::array<int, 3>& c) {
        uint64_t h = static_cast<uint64_t>(static_cast<int64_t>(c[0]) & 0x1FFFFF);
        h = (h << 21) | static_cast<uint64_t>(static_cast<int64_t>(c[1]) & 0x1FFFFF);
        h = (h << 21) | static_cast<uint64_t>(static_cast<int64_t>(c[2]) & 0x1FFFFF);
        return h;
    };
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
    for (uint32_t i = 0; i < positions.size(); ++i) grid[hashCell(cellOf(positions[i]))].push_back(i);
    float minDist = 2.0f * s.particleRadius;
    for (uint32_t i = 0; i < positions.size(); ++i) {
        auto c = cellOf(positions[i]);
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dz = -1; dz <= 1; ++dz) {
                    auto it = grid.find(hashCell(std::array<int, 3>{c[0] + dx, c[1] + dy, c[2] + dz}));
                    if (it == grid.end()) continue;
                    for (uint32_t j : it->second) {
                        if (j <= i) continue;
                        if (s.structurallyAdjacent.count(XPBDClothSolver::pairKey(i, j)) != 0) continue;
                        float w1 = invMass[i], w2 = invMass[j];
                        float wSum = w1 + w2;
                        if (wSum <= 0.0f) continue;
                        Vec3 delta = positions[i] - positions[j];
                        float dist = glm::length(delta);
                        if (dist >= minDist || dist < 1e-9f) continue;
                        Vec3 n = delta / dist;
                        float correction = (minDist - dist);
                        if (w1 > 0.0f) positions[i] += n * (correction * (w1 / wSum));
                        if (w2 > 0.0f) positions[j] -= n * (correction * (w2 / wSum));
                    }
                }
    }
}

static void test_optimised_paths_bitwise_match_reference() {
    std::mt19937 rng(20261122u);
    std::uniform_real_distribution<float> U(-1.0f, 1.0f);

    // 1) Self-collision: a crumpled grid (many contacts, chains where particles are moved as
    //    the j of an earlier pair, some near cell boundaries) plus pinned particles.
    for (int trial = 0; trial < 20; ++trial) {
        GarmentMesh mesh = makeGridMesh(12, 12, 0.01f);
        XPBDClothSolver a;
        a.initFromMesh(mesh, 1e-7f, 1e-6f, 1e-3f);
        a.particleRadius = 0.006f;   // minDist 12 mm > spacing: dense contact
        for (auto& p : a.positions) p = Vec3(p.x, 0.002f * U(rng), p.z) + 0.004f * Vec3(U(rng), U(rng), U(rng));
        // Fold: lay the far half of the grid back over the near half, 3 mm above it.
        for (auto& p : a.positions) if (p.x > 0.06f) p = Vec3(0.12f - p.x, p.y + 0.003f, p.z);
        // Some particles exactly on (or within an ulp of) a cell boundary.
        const float cell = 2.0f * a.particleRadius;
        for (size_t i = 0; i < a.positions.size(); i += 7) a.positions[i].x = std::nextafter(cell * std::round(a.positions[i].x / cell), trial % 2 ? 1.0f : -1.0f);
        a.pin(0); a.pin(11);
        // Degenerate contacts: two non-adjacent particles exactly coincident (dist == 0: skipped by both) and one pair
        // closer than 1e-9 m apart.
        a.positions[30] = a.positions[100];
        a.positions[45] = a.positions[120] + Vec3(1e-10f, 0.0f, 0.0f);
        XPBDClothSolver b = a;
        for (int pass = 0; pass < 3; ++pass) {
            a.resolveSelfCollisions();
            referenceResolveSelfCollisions(b);
            // Compared after every pass (intermediate states), not only at the end.
            CLO3D_CHECK(bitwiseEqual(a.positions, b.positions) && "flat-hash self-collision must be bit-identical to the reference grid");
        }
    }

    // 2) Analytic bending: optimised solver against the reference expressions (divisions).
    auto referenceBend = [](XPBDBendingConstraintData& c, std::vector<Vec3>& pos, const std::vector<float>& invMass, float dt) {
        float w[4] = {invMass[c.p1], invMass[c.p2], invMass[c.p3], invMass[c.p4]};
        if (w[0] + w[1] + w[2] + w[3] <= 0.0f) return;
        const Vec3 p1 = pos[c.p1], p2 = pos[c.p2], p3 = pos[c.p3], p4 = pos[c.p4];
        const Vec3 e = p2 - p1;
        const Vec3 n1 = glm::cross(e, p3 - p1), n2 = glm::cross(p4 - p1, e);
        const float eLen = glm::length(e), n1Len = glm::length(n1), n2Len = glm::length(n2);
        if (eLen < 1e-9f || n1Len < 1e-9f || n2Len < 1e-9f) return;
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
            if (corrLen > 0.05f) corr = (corr / corrLen) * 0.05f;
            pos[idx[i]] += corr;
        }
    };
    for (int trial = 0; trial < 2000; ++trial) {
        std::vector<Vec3> pa(4);
        for (auto& p : pa) p = 0.02f * Vec3(U(rng), U(rng), U(rng));
        // Degenerate hinges: a wing collinear with the hinge edge (zero normal), a near-flat hinge (acos near 1) and a
        // near-closed hinge (acos near -1).
        if (trial % 50 == 1) pa[2] = pa[0] + 0.5f * (pa[1] - pa[0]);
        if (trial % 50 == 2) pa[3] = pa[0] + pa[1] - pa[2] + Vec3(0.0f, 1e-6f, 0.0f);
        if (trial % 50 == 3) pa[3] = pa[2] + Vec3(1e-6f, 0.0f, 0.0f);
        std::vector<float> invMass = {1.0f + U(rng), trial % 5 ? 2.0f : 0.0f, 1.5f, 0.5f + 0.4f * U(rng)};
        std::vector<Vec3> pb = pa;
        XPBDBendingConstraintData ca{0, 1, 2, 3, 0.3f * U(rng), trial % 3 ? 1e-6f : 1e-9f, 0.0f};
        XPBDBendingConstraintData cb = ca;
        for (int it = 0; it < 4; ++it) {
            XPBDConstraintSolver::solveBendingAnalytic(ca, pa, invMass, 1.0f / 480.0f);
            referenceBend(cb, pb, invMass, 1.0f / 480.0f);
            CLO3D_CHECK(bitwiseEqual(pa, pb) && std::memcmp(&ca.lambda, &cb.lambda, sizeof(float)) == 0 &&
                        "analytic bending must be bit-identical to the reference expressions (every iteration)");
        }
    }

    // 3) Linear distance path: the textbook XPBD update with the constraint's own compliance,
    //    over compliances where 1 / (1 / x) != x in float.
    int roundTripDiffers = 0;
    for (int trial = 0; trial < 5000; ++trial) {
        const float compliance = std::ldexp(1.0f + 0.5f * (U(rng) + 1.0f), -20 - (trial % 12));
        if (1.0f / (1.0f / compliance) != compliance) ++roundTripDiffers;
        std::vector<Vec3> pa = {0.01f * Vec3(U(rng), U(rng), U(rng)), Vec3(0.012f, 0.0f, 0.0f) + 0.002f * Vec3(U(rng), U(rng), U(rng))};
        std::vector<Vec3> pb = pa;
        const std::vector<float> invMass = {1.0f, trial % 4 ? 0.7f : 0.0f};
        XPBDDistanceConstraintData c{0, 1, 0.01f, compliance, 0.0f};
        const float dt = 1.0f / 480.0f;
        float lambdaRef = 0.0f;
        for (int it = 0; it < 3; ++it) {
            XPBDConstraintSolver::solveDistance(c, pa, invMass, dt);
            const float w1 = invMass[0], w2 = invMass[1], wSum = w1 + w2;
            const Vec3 delta = pb[0] - pb[1];
            const float dist = glm::length(delta);
            const Vec3 n = delta / dist;
            const float C = dist - c.restLength;
            const float alphaTilde = compliance / (dt * dt);
            const float dLambda = (-C - alphaTilde * lambdaRef) / (wSum + alphaTilde);
            lambdaRef += dLambda;
            const Vec3 corr = dLambda * n;
            if (w1 > 0.0f) pb[0] += w1 * corr;
            if (w2 > 0.0f) pb[1] -= w2 * corr;
            CLO3D_CHECK(bitwiseEqual(pa, pb) && std::memcmp(&c.lambda, &lambdaRef, sizeof(float)) == 0 &&
                        "linear distance constraint must use its compliance exactly (every iteration)");
        }
    }
    CLO3D_CHECK(roundTripDiffers > 0 && "the compliance sample must include values where 1/(1/x) != x");
    // Bit-identity is a same-toolchain property: record the toolchain and the floating-point-relevant settings.
#if defined(__VERSION__)
    const char* compiler = __VERSION__;
#else
    const char* compiler = "unknown";
#endif
#if defined(__FMA__)
    const int fma = 1;
#else
    const int fma = 0;
#endif
#if defined(__OPTIMIZE__)
    const int optimize = 1;
#else
    const int optimize = 0;
#endif
#if defined(__FAST_MATH__)
    const int fastMath = 1;
#else
    const int fastMath = 0;
#endif
    std::printf("BUILD compiler=\"%s\" optimize=%d fma_isa=%d fast_math=%d flt_eval_method=%d sse_math=%d\n", compiler, optimize, fma,
                fastMath, static_cast<int>(FLT_EVAL_METHOD),
#if defined(__SSE_MATH__)
                1
#else
                0
#endif
    );
    std::printf("PASS: optimised_paths_bitwise_match_reference (1/(1/x) != x for %d of 5000 compliances)\n", roundTripDiffers);
}

int main() {
    test_particles_move_under_gravity();
    test_pinned_particle_does_not_move();
    test_distance_constraint_reduces_stretch_error();
    test_compliance_affects_stiffness();
    test_sewing_constraint_pulls_separate_points_together();
    test_dihedral_angle_matches_independent_geometric_computation();
    test_mesh_topology_produces_expected_constraint_counts();
    test_self_collision_prevents_particle_interpenetration();
    test_self_collision_ignores_structurally_adjacent_particles();
    test_physical_initialization_lumped_mass_conservation();
    test_physical_initialization_resolution_invariance();
    test_nonlinear_newton_knee_and_plateau_stability();
    test_slack_impulse_release_and_conservation_bounds();
    test_triangulation_topology_symmetry_and_parity();
    test_constraint_order_convergence_and_determinism();
    test_plateau_lock_equivalent_equilibria_and_cycles();
    test_nonlinear_cross_interactions_slack_grainline_and_dt();
    test_warm_start_convergence_and_validation();
    test_warm_start_invalidation_matrix();
    test_self_collision_and_bvh_parity();
    test_optimised_paths_bitwise_match_reference();
    std::printf("All XPBD cloth solver adversarial tests PASSED.\n");
    return 0;
}

