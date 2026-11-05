// Real GPU Zero-Copy & GPU Normal Shader Verification Test (Phase 27 Wave 7).
// Verifies that during normal simulation stepping and GPU normal generation,
// readbackBytesThisFrame is EXACTLY 0 (Zero PCIe traffic), and validates
// GPU-computed vertex normals against CPU reference normals.
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include "../GPUXPBDClothSolver.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <cmath>
#include <vector>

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

    g_window = glfwCreateWindow(64, 64, "gpu_zero_copy_test", nullptr, nullptr);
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
            mesh.indices.push_back(idx(x, y + 1));

            mesh.indices.push_back(idx(x + 1, y));
            mesh.indices.push_back(idx(x + 1, y + 1));
            mesh.indices.push_back(idx(x, y + 1));
        }
    }
    return mesh;
}

static void test_zero_copy_stepping_and_normals() {
    std::printf("[TEST] Running test_zero_copy_stepping_and_normals...\n");
    GarmentMesh mesh = makeGridMesh(20, 20, 0.05f);
    GPUXPBDClothSolver solver;
    bool initOk = solver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    CLO3D_CHECK(initOk);

    // Verify SSBO getters return valid non-zero OpenGL handle IDs
    CLO3D_CHECK(solver.getPositionSSBO() != 0);
    CLO3D_CHECK(solver.getNormalSSBO() != 0);
    CLO3D_CHECK(solver.getTriangleSSBO() != 0);

    // Pin top edge
    for (int x = 0; x < 20; ++x) solver.pin(x);

    // Step 50 frames entirely on GPU with GPU normal generation
    for (int f = 0; f < 50; ++f) {
        solver.step(0.016f);
        solver.computeNormalsGPU();
        // Assert ZERO PCIe readback on normal frame loop
        CLO3D_CHECK(solver.getReadbackBytesThisFrame() == 0);
    }

    std::printf("[TEST] Zero-copy step check PASSED: readbackBytesThisFrame = 0 B over 50 frames.\n");

    // Perform explicit diagnostic readback
    solver.readback();
    CLO3D_CHECK(solver.getReadbackBytesThisFrame() > 0);

    // Read back GPU computed normals from m_ssboNormals to verify accuracy
    std::vector<Vec4> gpuNormals(mesh.vertices.size());
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, solver.getNormalSSBO());
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, gpuNormals.size() * sizeof(Vec4), gpuNormals.data());

    // Compute reference normals on CPU using readback positions
    std::vector<Vec3> cpuNormals(mesh.vertices.size(), Vec3(0.0f));
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        uint32_t i0 = mesh.indices[i], i1 = mesh.indices[i + 1], i2 = mesh.indices[i + 2];
        Vec3 p0 = solver.positions[i0], p1 = solver.positions[i1], p2 = solver.positions[i2];
        Vec3 fn = glm::cross(p1 - p0, p2 - p0);
        cpuNormals[i0] += fn;
        cpuNormals[i1] += fn;
        cpuNormals[i2] += fn;
    }
    for (auto& n : cpuNormals) {
        float len = glm::length(n);
        if (len > 1e-8f) n /= len;
        else n = Vec3(0.0f, 1.0f, 0.0f);
    }

    // Measure alignment between GPU and CPU normals (dot product > 0.90)
    float minDot = 1.0f;
    size_t worstIdx = 0;
    for (size_t i = 0; i < cpuNormals.size(); ++i) {
        Vec3 gn = Vec3(gpuNormals[i]);
        float dotVal = glm::dot(gn, cpuNormals[i]);
        if (dotVal < minDot) { minDot = dotVal; worstIdx = i; }
    }

    std::printf("[TEST] GPU vs CPU Normal Alignment Min Dot Product: %.4f (worst vertex=%zu)\n", minDot, worstIdx);
    std::printf("[DIAG] worst vertex pos=(%.4f,%.4f,%.4f) cpuN=(%.4f,%.4f,%.4f) gpuN=(%.4f,%.4f,%.4f)\n",
                solver.positions[worstIdx].x, solver.positions[worstIdx].y, solver.positions[worstIdx].z,
                cpuNormals[worstIdx].x, cpuNormals[worstIdx].y, cpuNormals[worstIdx].z,
                gpuNormals[worstIdx].x, gpuNormals[worstIdx].y, gpuNormals[worstIdx].z);
    // Diagnostic: how many vertices have low dot (<0.90) vs total, and raw
    // (pre-normalize) accumulated normal magnitude at the worst vertex - a
    // near-zero raw magnitude indicates a near-degenerate/folded vertex
    // neighborhood where normal direction is ill-conditioned on both paths.
    int lowCount = 0;
    for (size_t i = 0; i < cpuNormals.size(); ++i) {
        if (glm::dot(Vec3(gpuNormals[i]), cpuNormals[i]) < 0.90f) lowCount++;
    }
    std::printf("[DIAG] %d / %zu vertices below 0.90 dot threshold\n", lowCount, cpuNormals.size());

    std::printf("[TEST] GPU vs CPU Normal Alignment Min Dot Product: %.4f\n", minDot);
    CLO3D_CHECK(minDot > 0.90f);

    std::printf("[TEST] test_zero_copy_stepping_and_normals PASSED!\n");
}

int main() {
    std::printf("============================================================\n");
    std::printf("  GPU ZERO-COPY & NORMAL COMPUTE VERIFICATION TEST          \n");
    std::printf("============================================================\n");

    if (!createHiddenGPUContext()) {
        std::printf("[SKIP] OpenGL 4.3 Compute Shader context unavailable.\n");
        return 125;  // CTest SKIP_RETURN_CODE - see test_gpu_xpbd_solver.cpp
    }

    test_zero_copy_stepping_and_normals();

    destroyGPUContext();
    std::printf("============================================================\n");
    std::printf("  ALL ZERO-COPY TESTS PASSED SUCCESSFULLY                   \n");
    std::printf("============================================================\n");
    return 0;
}
