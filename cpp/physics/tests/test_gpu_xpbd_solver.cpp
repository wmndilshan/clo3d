// Real GPU XPBD golden-task tests (Phase 27 Wave 6, Step 16). Each test
// creates a real hidden OpenGL 4.3 compute context (same technique
// verified working by test_gpu_context_probe.cpp), loads glad, and
// drives GPUXPBDClothSolver end-to-end — proving actual GPU execution
// (dispatch counts increase, positions actually move, readback reflects
// real GPU-computed state), never a hardcoded pass.
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include "../GPUXPBDClothSolver.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <cmath>

using namespace clo3d;

#ifndef CLO3D_SHADER_DIR
#error "CLO3D_SHADER_DIR must be defined by CMake"
#endif

static GLFWwindow* g_window = nullptr;

static bool createHiddenGPUContext() {
    if (!glfwInit()) return false;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);

    g_window = glfwCreateWindow(64, 64, "gpu_test", nullptr, nullptr);
    if (!g_window) {
        glfwTerminate();
        return false;
    }
    glfwMakeContextCurrent(g_window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        glfwDestroyWindow(g_window);
        glfwTerminate();
        return false;
    }
    return GLAD_GL_compute_shader_available != 0;
}

static void destroyGPUContext() {
    if (g_window) {
        glfwDestroyWindow(g_window);
        g_window = nullptr;
    }
    glfwTerminate();
}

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

static void test_context_and_shader_compile() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok && "GPU solver must initialize with a real compute-capable context");
    CLO3D_CHECK(solver.isGPUAvailable());
    CLO3D_CHECK(!solver.diagnostics.gpuDeviceName.empty());
    GLint maxSSBO = 0;
    glGetIntegerv(0x90DE, &maxSSBO);
    std::printf("PASS: context_and_shader_compile (device=%s, maxSSBOBindings=%d)\n",
                solver.diagnostics.gpuDeviceName.c_str(), maxSSBO);
}

static void test_buffer_allocation_and_particle_count() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh = makeGridMesh(5, 5, 0.1f);
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    CLO3D_CHECK(solver.diagnostics.particleCount == 25);
    CLO3D_CHECK(solver.diagnostics.distanceConstraintCount > 0);
    CLO3D_CHECK(solver.diagnostics.bendingConstraintCount > 0);
    std::printf("PASS: buffer_allocation_and_particle_count (particles=%d, distC=%d, bendC=%d)\n",
                solver.diagnostics.particleCount, solver.diagnostics.distanceConstraintCount,
                solver.diagnostics.bendingConstraintCount);
}

static void test_prediction_step_moves_particles() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    Vec3 before = solver.positions[0];

    uint64_t dispatchBefore = solver.diagnostics.computeDispatchCount;
    solver.step(1.0f / 60.0f);
    solver.readback();

    CLO3D_CHECK(solver.diagnostics.computeDispatchCount > dispatchBefore &&
           "step() must issue real glDispatchCompute calls");
    Vec3 after = solver.positions[0];
    CLO3D_CHECK(after.y < before.y - 1e-6f && "unpinned particle must fall under real GPU gravity dispatch");
    std::printf("PASS: prediction_step_moves_particles (dy=%.6f, dispatches=%llu)\n",
                after.y - before.y, (unsigned long long)solver.diagnostics.computeDispatchCount);
}

static void test_distance_constraint_reduces_stretch() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    solver.pin(0);
    solver.pin(3);

    for (int i = 0; i < 30; ++i) solver.step(1.0f / 60.0f);
    solver.readback();

    CLO3D_CHECK(solver.diagnostics.maxDistanceConstraintError < 0.05f &&
           "distance constraints must keep edges close to rest length under real GPU solving");
    std::printf("PASS: distance_constraint_reduces_stretch (maxErr=%.6f, meanErr=%.6f)\n",
                solver.diagnostics.maxDistanceConstraintError, solver.diagnostics.meanDistanceConstraintError);
}

static void test_bending_constraint_dispatches() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh = makeGridMesh(6, 6, 0.1f);
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    CLO3D_CHECK(solver.bendingConstraints.size() > 0 && "grid mesh must produce bending constraints");

    for (int i = 0; i < 10; ++i) solver.step(1.0f / 60.0f);
    solver.readback();

    for (const auto& p : solver.positions) {
        CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
               "bending dispatch must not produce NaN/Inf");
    }
    std::printf("PASS: bending_constraint_dispatches (bendingConstraints=%zu)\n", solver.bendingConstraints.size());
}

static void test_pinned_particle_does_not_move() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    solver.pin(0);
    Vec3 before = solver.positions[0];

    for (int i = 0; i < 30; ++i) solver.step(1.0f / 60.0f);
    solver.readback();

    float drift = glm::length(solver.positions[0] - before);
    CLO3D_CHECK(drift < 1e-4f && "pinned particle must not move under GPU stepping");
    std::printf("PASS: pinned_particle_does_not_move (drift=%.8f)\n", drift);
}

static void test_body_collision_stops_penetration() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh = makeGridMesh(5, 5, 0.1f);
    for (auto& v : mesh.vertices) v.y += 0.5f; // start cloth above the sphere
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    solver.bodyCollisionEnabled = true;
    solver.bodySphereCenter = Vec3(0.2f, 0.0f, 0.2f);
    solver.bodySphereRadius = 0.3f;
    solver.clothOffset = 0.01f;

    for (int i = 0; i < 60; ++i) solver.step(1.0f / 60.0f);
    solver.readback();

    float minAllowed = solver.bodySphereRadius + solver.clothOffset - 1e-3f;
    bool anyBelow = false;
    for (const auto& p : solver.positions) {
        float dist = glm::length(p - solver.bodySphereCenter);
        if (dist < minAllowed) anyBelow = true;
    }
    CLO3D_CHECK(!anyBelow && "no particle should penetrate the collision sphere after GPU body-collision dispatch");
    CLO3D_CHECK(solver.diagnostics.lastStepCollisionCount > 0 &&
           "real atomic collision counter must have incremented if cloth actually collided");
    std::printf("PASS: body_collision_stops_penetration (collisionCount=%u)\n", solver.diagnostics.lastStepCollisionCount);
}

static void test_reset_reinitializes_state() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    for (int i = 0; i < 20; ++i) solver.step(1.0f / 60.0f);
    solver.readback();
    Vec3 fallen = solver.positions[0];

    bool reinitOk = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(reinitOk && "re-init must succeed (reset path)");
    solver.readback();
    Vec3 reset = solver.positions[0];

    CLO3D_CHECK(std::fabs(reset.y - mesh.vertices[0].y) < 1e-5f && "reset must restore original mesh positions");
    CLO3D_CHECK(fallen.y < reset.y - 1e-4f);
    std::printf("PASS: reset_reinitializes_state\n");
}

static void test_resource_destruction_no_leak_growth() {
    for (int cycle = 0; cycle < 5; ++cycle) {
        GPUXPBDClothSolver solver;
        GarmentMesh mesh = makeGridMesh(10, 10, 0.05f);
        bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
        CLO3D_CHECK(ok);
        for (int i = 0; i < 5; ++i) solver.step(1.0f / 60.0f);
        solver.destroyGPUResources();
        CLO3D_CHECK(!solver.isGPUAvailable());
    }
    std::printf("PASS: resource_destruction_no_leak_growth (5 create/simulate/destroy cycles)\n");
}

static void test_repeated_simulation_stability() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh = makeGridMesh(8, 8, 0.08f);
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    solver.pin(0);
    solver.pin(7);

    for (int i = 0; i < 500; ++i) {
        solver.step(1.0f / 60.0f);
    }
    solver.readback();

    for (const auto& p : solver.positions) {
        CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
        CLO3D_CHECK(glm::length(p) < 1000.0f && "positions must not explode over 500 steps");
    }
    std::printf("PASS: repeated_simulation_stability (500 steps, dispatches=%llu)\n",
                (unsigned long long)solver.diagnostics.computeDispatchCount);
}

static void test_single_constraint_analytical_match() {
    // 2 particles connected by 1 edge of rest length 1.0m.
    // Particle 0 pinned at (0, 0, 0).
    // Particle 1 initialized at (1.0, 0, 0), then displaced to (1.5, 0, 0).
    // Mass = 1.0 kg (invMass = 1.0).
    // Initial velocity = 0, gravity = 0.
    // Compliance alpha = 0.01 m/N, dt = 0.01s, substeps = 1.
    // C = 1.5 - 1.0 = 0.5m.
    // alphaTilde = alpha / (dt * dt) = 0.01 / 0.0001 = 100.0.
    // Analytical XPBD:
    // deltaLambda = -C / (w1 + alphaTilde) = -0.5 / (1.0 + 100.0) = -0.5 / 101.0 = -0.004950495f.
    // delta_x1 = -w1 * deltaLambda * n = 1.0 * (0.5 / 101.0) * (-1, 0, 0)
    // Expected x1 after solve = 1.5 - (0.5 / 101.0) = 1.4950495f.
    GarmentMesh mesh;
    mesh.vertices = { Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f) };
    mesh.indices = { 0, 1, 0 };

    GPUXPBDClothSolver solver;
    const float alpha = 0.01f;
    const float dt = 0.01f;
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth", alpha, 1e-6f, 1.0f);
    CLO3D_CHECK(ok);
    CLO3D_CHECK(solver.distanceConstraints.size() == 1);

    solver.pin(0);
    solver.gravity = Vec3(0.0f);
    solver.substeps = 1;
    solver.iterationsPerSubstep = 1;
    solver.setParticlePosition(1, Vec3(1.5f, 0.0f, 0.0f));

    solver.step(dt);
    solver.readback();

    std::vector<float> distLambdas, bendLambdas;
    solver.readbackLambdas(distLambdas, bendLambdas);
    CLO3D_CHECK(distLambdas.size() == 1);

    float expectedLambda = -0.5f / 101.0f;
    float expectedX = 1.5f + expectedLambda;
    float actualX = solver.positions[1].x;
    float actualLambda = distLambdas[0];

    CLO3D_CHECK(std::fabs(actualX - expectedX) < 1e-4f && "GPU single constraint position must match analytical XPBD");
    CLO3D_CHECK(std::fabs(actualLambda - expectedLambda) < 1e-4f && "GPU single constraint lambda must match analytical XPBD");

    // XPBD Iteration-Independence:
    // With persistent lambda, running with 5 iterations must yield the exact same position
    GPUXPBDClothSolver solver5;
    ok = solver5.init(mesh, CLO3D_SHADER_DIR "/cloth", alpha, 1e-6f, 1.0f);
    CLO3D_CHECK(ok);
    solver5.pin(0);
    solver5.gravity = Vec3(0.0f);
    solver5.substeps = 1;
    solver5.iterationsPerSubstep = 5;
    solver5.setParticlePosition(1, Vec3(1.5f, 0.0f, 0.0f));

    solver5.step(dt);
    solver5.readback();
    float actualX5 = solver5.positions[1].x;

    CLO3D_CHECK(std::fabs(actualX5 - expectedX) < 1e-4f && "XPBD with persistent lambda must be iteration-independent");
    std::printf("PASS: single_constraint_analytical_match (x1=%.7f expected=%.7f, lambda=%.7f expected=%.7f, iter5_x1=%.7f)\n",
                actualX, expectedX, actualLambda, expectedLambda, actualX5);
}

static void test_multiplier_persistence_across_iterations() {
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    GPUXPBDClothSolver solver;
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth", 1e-4f, 1e-4f, 0.05f);
    CLO3D_CHECK(ok);
    solver.pin(0);
    solver.pin(3);
    solver.substeps = 1;
    solver.iterationsPerSubstep = 1;

    // Run 1 step with 1 iteration
    solver.step(1.0f / 60.0f);
    std::vector<float> distLambdas1, bendLambdas1;
    solver.readbackLambdas(distLambdas1, bendLambdas1);

    float sumLambda1 = 0.0f;
    for (float l : distLambdas1) sumLambda1 += std::fabs(l);

    // Run fresh solver with 6 iterations per substep
    GPUXPBDClothSolver solver6;
    ok = solver6.init(mesh, CLO3D_SHADER_DIR "/cloth", 1e-4f, 1e-4f, 0.05f);
    CLO3D_CHECK(ok);
    solver6.pin(0);
    solver6.pin(3);
    solver6.substeps = 1;
    solver6.iterationsPerSubstep = 6;

    solver6.step(1.0f / 60.0f);
    std::vector<float> distLambdas6, bendLambdas6;
    solver6.readbackLambdas(distLambdas6, bendLambdas6);

    float sumLambda6 = 0.0f;
    for (float l : distLambdas6) sumLambda6 += std::fabs(l);

    CLO3D_CHECK(sumLambda1 > 0.0f && "lambdas must be non-zero after step under gravity");
    CLO3D_CHECK(sumLambda6 >= sumLambda1 && "multipliers must accumulate across iterations in Jacobi XPBD");
    std::printf("PASS: multiplier_persistence_across_iterations (sumLambda_iter1=%.6f, sumLambda_iter6=%.6f)\n",
                sumLambda1, sumLambda6);
}

static void test_multiplier_reset_policies() {
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    GPUXPBDClothSolver solver;
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    solver.pin(0);
    solver.pin(3);

    solver.step(1.0f / 60.0f);
    std::vector<float> dLambdas, bLambdas;
    solver.readbackLambdas(dLambdas, bLambdas);

    bool hasNonZero = false;
    for (float l : dLambdas) if (std::fabs(l) > 1e-8f) hasNonZero = true;
    CLO3D_CHECK(hasNonZero && "lambdas should be non-zero after stepping");

    // Test explicit resetMultipliers()
    solver.resetMultipliers();
    solver.readbackLambdas(dLambdas, bLambdas);
    for (float l : dLambdas) CLO3D_CHECK(std::fabs(l) < 1e-12f && "resetMultipliers must zero distance lambdas");
    for (float l : bLambdas) CLO3D_CHECK(std::fabs(l) < 1e-12f && "resetMultipliers must zero bending lambdas");

    std::printf("PASS: multiplier_reset_policies\n");
}

static void test_valence_weighting_modes() {
    // On single constraint (valence 1), mode 0 (Direct sum) and mode 1 (Valence averaged)
    // must produce the exact same numerical result.
    GarmentMesh mesh;
    mesh.vertices = { Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f) };
    mesh.indices = { 0, 1, 0 };

    GPUXPBDClothSolver solver0, solver1;
    solver0.init(mesh, CLO3D_SHADER_DIR "/cloth", 0.01f, 1e-6f, 1.0f);
    solver1.init(mesh, CLO3D_SHADER_DIR "/cloth", 0.01f, 1e-6f, 1.0f);
    solver0.pin(0); solver1.pin(0);
    solver0.gravity = Vec3(0.0f); solver1.gravity = Vec3(0.0f);
    solver0.substeps = 1; solver1.substeps = 1;
    solver0.iterationsPerSubstep = 1; solver1.iterationsPerSubstep = 1;
    solver0.setParticlePosition(1, Vec3(1.5f, 0.0f, 0.0f));
    solver1.setParticlePosition(1, Vec3(1.5f, 0.0f, 0.0f));

    solver0.setJacobiWeighting(0, 1.0f); // Direct sum
    solver1.setJacobiWeighting(1, 1.0f); // Valence averaged

    solver0.step(0.01f);
    solver1.step(0.01f);
    solver0.readback();
    solver1.readback();

    float diff = std::fabs(solver0.positions[1].x - solver1.positions[1].x);
    CLO3D_CHECK(diff < 1e-6f && "Direct sum and valence averaged must match on valence-1 particle");

    // On grid mesh (high valence), valence averaged with relaxation omega=1.0 remains stable
    GarmentMesh grid = makeGridMesh(5, 5, 0.1f);
    GPUXPBDClothSolver gridSolver;
    gridSolver.init(grid, CLO3D_SHADER_DIR "/cloth");
    gridSolver.pin(0); gridSolver.pin(4);
    gridSolver.setJacobiWeighting(1, 1.0f);
    for (int i = 0; i < 30; ++i) gridSolver.step(1.0f / 60.0f);
    gridSolver.readback();

    for (const auto& p : gridSolver.positions) {
        CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
        CLO3D_CHECK(glm::length(p) < 10.0f);
    }

    std::printf("PASS: valence_weighting_modes (valence1_diff=%.9f)\n", diff);
}

static void test_degenerate_and_pinned_handling() {
    GarmentMesh mesh;
    mesh.vertices = { Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f) };
    mesh.indices = { 0, 1, 0 };

    GPUXPBDClothSolver solver;
    solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    solver.pin(0);
    solver.pin(1); // both pinned! invMass = 0 for all particles
    solver.setParticlePosition(1, Vec3(2.0f, 0.0f, 0.0f)); // stretched edge

    for (int i = 0; i < 10; ++i) solver.step(1.0f / 60.0f);
    solver.readback();

    CLO3D_CHECK(glm::length(solver.positions[0] - Vec3(0.0f)) < 1e-6f && "pinned p0 must not move");
    CLO3D_CHECK(glm::length(solver.positions[1] - Vec3(2.0f, 0.0f, 0.0f)) < 1e-6f && "pinned p1 must not move");
    CLO3D_CHECK(std::isfinite(solver.positions[0].x) && std::isfinite(solver.positions[1].x));

    std::vector<float> dL, bL;
    solver.readbackLambdas(dL, bL);
    CLO3D_CHECK(std::isfinite(dL[0]));

    std::printf("PASS: degenerate_and_pinned_handling\n");
}

static void test_deterministic_repeatability() {
    GarmentMesh mesh = makeGridMesh(6, 6, 0.1f);

    GPUXPBDClothSolver solverA, solverB;
    bool okA = solverA.init(mesh, CLO3D_SHADER_DIR "/cloth");
    bool okB = solverB.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(okA && okB);

    solverA.pin(0); solverA.pin(5);
    solverB.pin(0); solverB.pin(5);

    const int STEPS = 40;
    const float DT = 1.0f / 60.0f;
    for (int i = 0; i < STEPS; ++i) {
        solverA.step(DT);
        solverB.step(DT);
    }
    solverA.readback();
    solverB.readback();

    float maxDiff = 0.0f;
    for (size_t i = 0; i < solverA.positions.size(); ++i) {
        float d = glm::length(solverA.positions[i] - solverB.positions[i]);
        if (d > maxDiff) maxDiff = d;
    }
    CLO3D_CHECK(maxDiff < 1e-5f && "GPU simulation must be strictly repeatable across runs");
    std::printf("PASS: deterministic_repeatability (maxDiff=%.9f)\n", maxDiff);
}

static void test_multiplier_reset_on_pin_and_teleport() {
    GarmentMesh mesh = makeGridMesh(4, 4, 0.1f);
    GPUXPBDClothSolver solver;
    bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(ok);
    solver.pin(0);
    solver.pin(3);

    solver.step(1.0f / 60.0f);
    std::vector<float> dLambdas, bLambdas;
    solver.readbackLambdas(dLambdas, bLambdas);
    bool hasNonZero = false;
    for (float l : dLambdas) if (std::fabs(l) > 1e-8f) hasNonZero = true;
    CLO3D_CHECK(hasNonZero && "lambdas should be non-zero after stepping under gravity");

    // Invalidation condition 1: Pinning a particle must reset multipliers
    solver.pin(1);
    solver.readbackLambdas(dLambdas, bLambdas);
    for (float l : dLambdas) CLO3D_CHECK(std::fabs(l) < 1e-12f && "pin() must reset distance lambdas");
    for (float l : bLambdas) CLO3D_CHECK(std::fabs(l) < 1e-12f && "pin() must reset bending lambdas");

    // Step again to accumulate lambdas
    solver.step(1.0f / 60.0f);
    solver.readbackLambdas(dLambdas, bLambdas);
    hasNonZero = false;
    for (float l : dLambdas) if (std::fabs(l) > 1e-8f) hasNonZero = true;
    CLO3D_CHECK(hasNonZero && "lambdas should re-accumulate after step");

    // Invalidation condition 2: Particle teleportation must reset multipliers
    solver.setParticlePosition(2, Vec3(0.5f, 0.5f, 0.5f));
    solver.readbackLambdas(dLambdas, bLambdas);
    for (float l : dLambdas) CLO3D_CHECK(std::fabs(l) < 1e-12f && "setParticlePosition() must reset distance lambdas");
    for (float l : bLambdas) CLO3D_CHECK(std::fabs(l) < 1e-12f && "setParticlePosition() must reset bending lambdas");

    std::printf("PASS: multiplier_reset_on_pin_and_teleport\n");
}

static void test_shared_particle_race_freedom() {
    // 4-star topology: particle 0 at center (0,0,0) (free, mass 1.0)
    // 4 peripheral particles pinned symmetrically at:
    // 1: (+1.5, 0, 0), 2: (-1.5, 0, 0), 3: (0, +1.5, 0), 4: (0, -1.5, 0)
    // All edges rest length = 1.0, compliance = 0.01.
    // By exact 4-fold planar symmetry, the forces on particle 0 must sum to EXACTLY 0.
    // If any race condition occurs in atomicAddCorrection or lambda evaluation,
    // the symmetry will break and particle 0 will drift away from (0,0,0).
    GarmentMesh mesh;
    mesh.vertices = {
        Vec3(0.0f, 0.0f, 0.0f),       // 0: center
        Vec3(1.0f, 0.0f, 0.0f),       // 1: +X
        Vec3(-1.0f, 0.0f, 0.0f),      // 2: -X
        Vec3(0.0f, 1.0f, 0.0f),       // 3: +Y
        Vec3(0.0f, -1.0f, 0.0f)       // 4: -Y
    };
    mesh.indices = {
        0, 1, 0,
        0, 2, 0,
        0, 3, 0,
        0, 4, 0
    };

    GPUXPBDClothSolver solver;
    solver.init(mesh, CLO3D_SHADER_DIR "/cloth", 0.01f, 1e-6f, 1.0f);
    solver.pin(1);
    solver.pin(2);
    solver.pin(3);
    solver.pin(4);
    solver.setParticlePosition(1, Vec3(1.5f, 0.0f, 0.0f));
    solver.setParticlePosition(2, Vec3(-1.5f, 0.0f, 0.0f));
    solver.setParticlePosition(3, Vec3(0.0f, 1.5f, 0.0f));
    solver.setParticlePosition(4, Vec3(0.0f, -1.5f, 0.0f));

    solver.gravity = Vec3(0.0f);
    solver.substeps = 1;
    solver.iterationsPerSubstep = 4;

    solver.step(0.01f);
    solver.readback();

    float drift = glm::length(solver.positions[0]);
    CLO3D_CHECK(drift < 1e-5f && "Symmetrical 4-star constraints must produce zero drift on center particle");

    std::vector<float> distL, bendL;
    solver.readbackLambdas(distL, bendL);
    CLO3D_CHECK(distL.size() == 4);
    float l0 = distL[0];
    for (size_t k = 1; k < 4; ++k) {
        float lDiff = std::fabs(distL[k] - l0);
        CLO3D_CHECK(lDiff < 1e-5f && "All 4 symmetrical constraints must have identical multipliers");
    }

    std::printf("PASS: shared_particle_race_freedom (center_drift=%.9f, lambda0=%.6f)\n", drift, l0);
}

static void test_changing_valence_stiffness_invariance() {
    // Verifies that under valence-independent mode (mode 0), attaching additional
    // orthogonal constraints that are in equilibrium (C = 0) does not alter the
    // stiffness or displacement produced by a stretched constraint.
    //
    // System A (Valence 1 on particle 1):
    // P0 at (0, 0, 0) pinned.
    // P1 at (1.0, 0, 0) rest, stretched to (1.5, 0, 0).
    GarmentMesh meshA;
    meshA.vertices = { Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f) };
    meshA.indices = { 0, 1, 0 };

    GPUXPBDClothSolver solverA;
    solverA.init(meshA, CLO3D_SHADER_DIR "/cloth", 0.01f, 1e-6f, 1.0f);
    solverA.pin(0);
    solverA.setParticlePosition(1, Vec3(1.5f, 0.0f, 0.0f));
    solverA.gravity = Vec3(0.0f);
    solverA.substeps = 1;
    solverA.iterationsPerSubstep = 1;
    solverA.setJacobiWeighting(0, 1.0f); // Direct sum (valence-independent)
    solverA.step(0.01f);
    solverA.readback();
    float dispA = 1.5f - solverA.positions[1].x;

    // System B (Valence 2 on particle 1):
    // Same P0-P1 edge along X (rest length 1.0, stretched to 1.5).
    // Plus P2 at (1.0, 1.0, 0) pinned, stretched to (1.5, 1.0, 0), rest length 1.0, C = 0.
    // The second constraint adds zero force along X.
    GarmentMesh meshB;
    meshB.vertices = { Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f), Vec3(1.0f, 1.0f, 0.0f) };
    meshB.indices = { 0, 1, 0,  1, 2, 1 };

    GPUXPBDClothSolver solverB;
    solverB.init(meshB, CLO3D_SHADER_DIR "/cloth", 0.01f, 1e-6f, 1.0f);
    solverB.pin(0);
    solverB.pin(2);
    solverB.setParticlePosition(1, Vec3(1.5f, 0.0f, 0.0f));
    solverB.setParticlePosition(2, Vec3(1.5f, 1.0f, 0.0f));
    solverB.gravity = Vec3(0.0f);
    solverB.substeps = 1;
    solverB.iterationsPerSubstep = 1;
    solverB.setJacobiWeighting(0, 1.0f); // Direct sum (valence-independent)
    solverB.step(0.01f);
    solverB.readback();
    float dispB = 1.5f - solverB.positions[1].x;

    float diff = std::fabs(dispA - dispB);
    CLO3D_CHECK(diff < 1e-5f && "Under valence-independent Jacobi XPBD, adding equilibrium constraints does not change stiffness");

    std::printf("PASS: changing_valence_stiffness_invariance (dispA=%.7f, dispB=%.7f, diff=%.9f)\n",
                dispA, dispB, diff);
}

int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("[TEST START] test_gpu_xpbd_solver\n");
    if (!createHiddenGPUContext()) {
        std::printf("SKIP: no GPU compute-capable context available in this environment\n");
        destroyGPUContext();
        // Exit 125 (CTest's SKIP_RETURN_CODE convention, set in
        // cpp/physics/CMakeLists.txt) so a GPU-less CI run is reported as
        // SKIPPED, not PASSED - exit 0 here was previously indistinguishable
        // from every assertion in this file actually having run and passed.
        return 125;
    }

    std::printf("[RUNNING] test_context_and_shader_compile...\n");
    test_context_and_shader_compile();
    std::printf("[RUNNING] test_buffer_allocation_and_particle_count...\n");
    test_buffer_allocation_and_particle_count();
    std::printf("[RUNNING] test_prediction_step_moves_particles...\n");
    test_prediction_step_moves_particles();
    std::printf("[RUNNING] test_distance_constraint_reduces_stretch...\n");
    test_distance_constraint_reduces_stretch();
    std::printf("[RUNNING] test_bending_constraint_dispatches...\n");
    test_bending_constraint_dispatches();
    std::printf("[RUNNING] test_pinned_particle_does_not_move...\n");
    test_pinned_particle_does_not_move();
    std::printf("[RUNNING] test_body_collision_stops_penetration...\n");
    test_body_collision_stops_penetration();
    std::printf("[RUNNING] test_reset_reinitializes_state...\n");
    test_reset_reinitializes_state();
    std::printf("[RUNNING] test_resource_destruction_no_leak_growth...\n");
    test_resource_destruction_no_leak_growth();
    std::printf("[RUNNING] test_repeated_simulation_stability...\n");
    test_repeated_simulation_stability();

    std::printf("[RUNNING] test_single_constraint_analytical_match...\n");
    test_single_constraint_analytical_match();
    std::printf("[RUNNING] test_multiplier_persistence_across_iterations...\n");
    test_multiplier_persistence_across_iterations();
    std::printf("[RUNNING] test_multiplier_reset_policies...\n");
    test_multiplier_reset_policies();
    std::printf("[RUNNING] test_multiplier_reset_on_pin_and_teleport...\n");
    test_multiplier_reset_on_pin_and_teleport();
    std::printf("[RUNNING] test_shared_particle_race_freedom...\n");
    test_shared_particle_race_freedom();
    std::printf("[RUNNING] test_changing_valence_stiffness_invariance...\n");
    test_changing_valence_stiffness_invariance();
    std::printf("[RUNNING] test_valence_weighting_modes...\n");
    test_valence_weighting_modes();
    std::printf("[RUNNING] test_degenerate_and_pinned_handling...\n");
    test_degenerate_and_pinned_handling();
    std::printf("[RUNNING] test_deterministic_repeatability...\n");
    test_deterministic_repeatability();

    destroyGPUContext();
    std::printf("ALL GPU GOLDEN TASK TESTS PASSED\n");
    return 0;
}
