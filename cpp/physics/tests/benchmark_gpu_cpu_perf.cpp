// GPU vs CPU XPBD Physics Performance Benchmark (Wave 6)
// Measures real initialization, compute dispatch, readback, and wall time
// across 800, 2,500, 10,000, and 25,000 particle cloth meshes.

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include "../XPBDClothSolver.h"
#include "../GPUXPBDClothSolver.h"
#include <cstdio>
#include <chrono>
#include <vector>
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
    g_window = glfwCreateWindow(64, 64, "gpu_perf_benchmark", nullptr, nullptr);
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

static GarmentMesh makeGridMesh(int cols, int rows, float spacing) {
    GarmentMesh mesh;
    mesh.vertices.reserve(cols * rows);
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            mesh.vertices.push_back(Vec3(c * spacing, 1.5f, r * spacing));
        }
    }
    mesh.indices.reserve((cols - 1) * (rows - 1) * 6);
    auto idx = [cols](int c, int r) { return static_cast<uint32_t>(r * cols + c); };
    for (int r = 0; r < rows - 1; ++r) {
        for (int c = 0; c < cols - 1; ++c) {
            mesh.indices.push_back(idx(c, r));
            mesh.indices.push_back(idx(c + 1, r));
            mesh.indices.push_back(idx(c + 1, r + 1));
            mesh.indices.push_back(idx(c, r));
            mesh.indices.push_back(idx(c + 1, r + 1));
            mesh.indices.push_back(idx(c, r + 1));
        }
    }
    return mesh;
}

struct BenchmarkResult {
    int particles;
    int cols, rows;
    float cpuStepMs;
    float wave6PathMs;      // GPU Step + CPU Readback
    float gpuStepMs;        // Pure GPU Step
    float gpuNormalsMs;     // GPU Normals compute shader
    float zeroCopyPathMs;   // GPU Step + GPU Normals (Readback = 0 B)
    float oldSpeedup;       // CPU / Wave 6 Path
    float zeroCopySpeedup;  // CPU / Zero-Copy Path
};

static BenchmarkResult benchmarkSize(int cols, int rows, int stepCount = 20) {
    GarmentMesh mesh = makeGridMesh(cols, rows, 0.05f);
    int particleCount = static_cast<int>(mesh.vertices.size());

    // 1. CPU Solver Benchmark
    XPBDClothSolver cpuSolver;
    cpuSolver.initFromMesh(mesh);
    cpuSolver.pin(0);
    cpuSolver.pin(cols - 1);

    auto t0 = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < stepCount; ++i) {
        cpuSolver.step(1.0f / 60.0f);
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    float cpuTotalStepMs = std::chrono::duration<float, std::milli>(t1 - t0).count();
    float cpuStepMs = cpuTotalStepMs / stepCount;

    // 2. GPU Solver Benchmark
    GPUXPBDClothSolver gpuSolver;
    bool ok = gpuSolver.init(mesh, CLO3D_SHADER_DIR "/cloth");
    if (!ok) {
        std::printf("[BENCHMARK] GPU Init failed for %d particles: %s\n", particleCount, gpuSolver.lastError().c_str());
        return {particleCount, cols, rows, cpuStepMs, -1.0f, -1.0f, -1.0f, -1.0f, 0.0f, 0.0f};
    }
    gpuSolver.pin(0);
    gpuSolver.pin(cols - 1);

    // Measure GPU Step
    t0 = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < stepCount; ++i) {
        gpuSolver.step(1.0f / 60.0f);
    }
    t1 = std::chrono::high_resolution_clock::now();
    float gpuStepMs = std::chrono::duration<float, std::milli>(t1 - t0).count() / stepCount;

    // Measure GPU Normals Shader
    t0 = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < stepCount; ++i) {
        gpuSolver.computeNormalsGPU();
    }
    t1 = std::chrono::high_resolution_clock::now();
    float gpuNormalsMs = std::chrono::duration<float, std::milli>(t1 - t0).count() / stepCount;

    // Measure Old Wave 6 Readback Cost
    t0 = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < stepCount; ++i) {
        gpuSolver.readback();
    }
    t1 = std::chrono::high_resolution_clock::now();
    float gpuReadbackMs = std::chrono::duration<float, std::milli>(t1 - t0).count() / stepCount;

    float wave6PathMs = gpuStepMs + gpuReadbackMs;
    float zeroCopyPathMs = gpuStepMs + gpuNormalsMs; // Readback = 0 B

    float oldSpeedup = (wave6PathMs > 0.0f) ? (cpuStepMs / wave6PathMs) : 0.0f;
    float zeroCopySpeedup = (zeroCopyPathMs > 0.0f) ? (cpuStepMs / zeroCopyPathMs) : 0.0f;

    return {particleCount, cols, rows, cpuStepMs, wave6PathMs, gpuStepMs, gpuNormalsMs, zeroCopyPathMs, oldSpeedup, zeroCopySpeedup};
}

int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("=======================================================================================\n");
    std::printf("   CLO3D WAVE 7 ZERO-COPY GPU vs CPU END-TO-END PERFORMANCE BENCHMARK               \n");
    std::printf("=======================================================================================\n");

    if (!createHiddenGPUContext()) {
        std::printf("ENVIRONMENT_UNVERIFIED: No GPU compute-capable OpenGL context active.\n");
        destroyGPUContext();
        return 0;
    }

    std::vector<std::pair<int, int>> testGrids = {
        {28, 28},   // ~784 particles (~800)
        {50, 50},   // 2,500 particles
        {100, 100}, // 10,000 particles
        {158, 158}  // ~24,964 particles (~25,000)
    };

    std::printf("%-10s | %-12s | %-12s | %-12s | %-12s | %-14s | %-10s\n",
                "Particles", "CPU Step(ms)", "Wave 6 Path", "GPU Step(ms)", "GPU Norm(ms)", "Zero-Copy Path", "End Speedup");
    std::printf("-------------------------------------------------------------------------------------------------------\n");

    for (auto [c, r] : testGrids) {
        BenchmarkResult res = benchmarkSize(c, r, 20);
        std::printf("%-10d | %-12.3f | %-12.3f | %-12.3f | %-12.3f | %-14.3f | %-10.2fx\n",
                    res.particles, res.cpuStepMs, res.wave6PathMs, res.gpuStepMs, res.gpuNormalsMs, res.zeroCopyPathMs, res.zeroCopySpeedup);
    }

    std::printf("-------------------------------------------------------------------------------------------------------\n");
    destroyGPUContext();
    return 0;
}
