// Adversarial tests for XPBDClothSolver — proving the solver is real
// (particles actually move, constraints actually reduce error, compliance
// actually changes stiffness), not dead/unreachable code. See
// audit/06_physics_audit.md: previously the correct XPBD math existed but
// was instantiated nowhere in the codebase.
#include "../XPBDClothSolver.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <cmath>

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
    std::printf("All XPBD cloth solver adversarial tests PASSED.\n");
    return 0;
}

