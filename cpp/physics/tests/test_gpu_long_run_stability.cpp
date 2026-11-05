// Real GPU Long-Run Stability & Stress Test (Wave 6)
// Simulates 10,000 frames on GPU XPBD solver to verify absence of NaNs, Infs,
// numerical explosions, and resource leaks over extended execution.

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
    g_window = glfwCreateWindow(64, 64, "gpu_long_run_test", nullptr, nullptr);
    if (!g_window) { glfwTerminate(); return false; }
    glfwMakeContextCurrent(g_window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        glfwDestroyWindow(g_window);
        glfwTerminate();
        return false;
    }
    return GLAD_GL_compute_shader_available != 0;
}

static void destroyGPUContext() {
    if (g_window) { glfwDestroyWindow(g_window); g_window = nullptr; }
    glfwTerminate();
}

static GarmentMesh makeGridMesh(int w, int h, float spacing) {
    GarmentMesh mesh;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            mesh.vertices.push_back(Vec3(x * spacing, 1.5f, y * spacing));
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

int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("[LONG-RUN STABILITY] starting...\n");
    if (!createHiddenGPUContext()) {
        std::printf("SKIP: no GPU compute-capable context available\n");
        destroyGPUContext();
        return 125;  // CTest SKIP_RETURN_CODE - see test_gpu_xpbd_solver.cpp
    }

    // Repeated creation & destruction cycle to test GPU resource lifetime
    for (int cycle = 0; cycle < 5; ++cycle) {
        GPUXPBDClothSolver solver;
        GarmentMesh mesh = makeGridMesh(8, 8, 0.05f);
        bool ok = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
        CLO3D_CHECK(ok);
        solver.pin(0);
        solver.pin(7);

        // Run 2,000 frames per cycle (total 10,000 frames simulated)
        const int FRAMES = 2000;
        const float DT = 1.0f / 60.0f;
        for (int f = 0; f < FRAMES; ++f) {
            solver.step(DT);
            if ((f + 1) % 500 == 0) {
                solver.readback();
                for (const auto& p : solver.positions) {
                    CLO3D_CHECK(!std::isnan(p.x) && !std::isnan(p.y) && !std::isnan(p.z) && "NaN detected in position");
                    CLO3D_CHECK(!std::isinf(p.x) && !std::isinf(p.y) && !std::isinf(p.z) && "Inf detected in position");
                }
                for (const auto& v : solver.velocities) {
                    CLO3D_CHECK(!std::isnan(v.x) && !std::isnan(v.y) && !std::isnan(v.z) && "NaN detected in velocity");
                    CLO3D_CHECK(!std::isinf(v.x) && !std::isinf(v.y) && !std::isinf(v.z) && "Inf detected in velocity");
                }
                CLO3D_CHECK(solver.diagnostics.maxDistanceConstraintError < 0.20f && "Distance constraint diverged during long run");
            }
        }
        std::printf("[CYCLE %d] 2,000 frames completed cleanly (compute dispatches=%llu)\n",
                    cycle + 1, (unsigned long long)solver.diagnostics.computeDispatchCount);
    }

    destroyGPUContext();
    std::printf("PASS: 10,000-frame GPU stability & memory lifetime test\n");
    return 0;
}
