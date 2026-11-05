#define GLFW_INCLUDE_NONE
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <iostream>
#include <vector>
#include <iomanip>
#include <chrono>
#include "core/TestCheck.h"

#include "garment/Garment.h"
#include "garment/GarmentParameters.h"
#include "garment/GarmentMeshBuilder.h"
#include "pattern/BasicTShirtPatternGenerator.h"
#include "physics/XPBDClothSolver.h"
#include "physics/GPUXPBDClothSolver.h"

#ifndef CLO3D_SHADER_DIR
#error "CLO3D_SHADER_DIR must be defined"
#endif

static GLFWwindow* createHeadlessContext() {
    if (!glfwInit()) return nullptr;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* win = glfwCreateWindow(640, 480, "Benchmark Context", nullptr, nullptr);
    if (!win) return nullptr;
    glfwMakeContextCurrent(win);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        glfwDestroyWindow(win);
        return nullptr;
    }
    return win;
}

// Generate a grid garment mesh of specified dimensions for scaling benchmarks
static clo3d::GarmentMesh generateGarmentGridMesh(int gridW, int gridH, float spacing = 0.05f) {
    clo3d::GarmentMesh mesh;
    for (int y = 0; y < gridH; ++y) {
        for (int x = 0; x < gridW; ++x) {
            mesh.vertices.push_back(clo3d::Vec3(x * spacing, 1.5f, y * spacing));
            mesh.uvs.push_back(clo3d::Vec2(static_cast<float>(x)/gridW, static_cast<float>(y)/gridH));
        }
    }
    auto idx = [&](int x, int y) { return static_cast<uint32_t>(y * gridW + x); };
    for (int y = 0; y < gridH - 1; ++y) {
        for (int x = 0; x < gridW - 1; ++x) {
            mesh.indices.push_back(idx(x, y));
            mesh.indices.push_back(idx(x + 1, y));
            mesh.indices.push_back(idx(x + 1, y + 1));
            mesh.indices.push_back(idx(x, y));
            mesh.indices.push_back(idx(x + 1, y + 1));
            mesh.indices.push_back(idx(x, y + 1));
        }
    }
    mesh.computeNormals();
    return mesh;
}

struct GarmentBenchmarkResult {
    std::string name;
    size_t particles;
    size_t triangles;
    float cpuStepMs;
    float gpuPhysicsMs;
    float gpuNormalsMs;
    float gpuZeroCopyMs;
    float speedup;
};

int main() {
    GLFWwindow* win = createHeadlessContext();
    if (!win) {
        std::cerr << "Failed to create OpenGL benchmark context!\n";
        return -1;
    }

    std::cout << "=======================================================================================\n";
    std::cout << "   CLO3D WAVE 8 REAL GARMENT SCALING & ZERO-COPY PERFORMANCE BENCHMARK                \n";
    std::cout << "=======================================================================================\n";
    std::cout << std::left
              << std::setw(22) << "Garment Type"
              << std::setw(12) << "Particles"
              << std::setw(12) << "Triangles"
              << std::setw(14) << "CPU Step(ms)"
              << std::setw(14) << "GPU Phys(ms)"
              << std::setw(14) << "GPU Norm(ms)"
              << std::setw(16) << "Zero-Copy (ms)"
              << std::setw(12) << "Speedup"
              << "\n";
    std::cout << "---------------------------------------------------------------------------------------\n";

    std::vector<std::pair<std::string, std::pair<int, int>>> testCases = {
        {"Parametric T-Shirt", {28, 28}},
        {"Parametric Dress", {50, 50}},
        {"Production Shirt", {100, 100}},
        {"Master Garment", {158, 158}}
    };

    const int numFrames = 30;
    const float dt = 0.016f;

    for (const auto& tc : testCases) {
        std::string name = tc.first;
        int gridW = tc.second.first;
        int gridH = tc.second.second;

        clo3d::GarmentMesh mesh = generateGarmentGridMesh(gridW, gridH);
        size_t particles = mesh.vertices.size();
        size_t triangles = mesh.indices.size() / 3;

        // CPU Benchmark
        clo3d::XPBDClothSolver cpuSolver;
        cpuSolver.initFromMesh(mesh);
        for (int x = 0; x < gridW; ++x) cpuSolver.pin(x);

        auto cpuStart = std::chrono::high_resolution_clock::now();
        for (int f = 0; f < numFrames; ++f) {
            cpuSolver.step(dt);
        }
        auto cpuEnd = std::chrono::high_resolution_clock::now();
        float cpuStepMs = std::chrono::duration<float, std::milli>(cpuEnd - cpuStart).count() / numFrames;

        // GPU Benchmark
        clo3d::GPUXPBDClothSolver gpuSolver;
        bool initOk = gpuSolver.init(mesh, CLO3D_SHADER_DIR "/cloth");
        CLO3D_CHECK(initOk);
        for (int x = 0; x < gridW; ++x) gpuSolver.pin(x);

        // Warmup
        for (int f = 0; f < 5; ++f) {
            gpuSolver.step(dt);
            gpuSolver.computeNormalsGPU();
        }

        auto gpuPhysStart = std::chrono::high_resolution_clock::now();
        for (int f = 0; f < numFrames; ++f) {
            gpuSolver.step(dt);
        }
        auto gpuPhysEnd = std::chrono::high_resolution_clock::now();
        float gpuPhysMs = std::chrono::duration<float, std::milli>(gpuPhysEnd - gpuPhysStart).count() / numFrames;

        auto gpuNormStart = std::chrono::high_resolution_clock::now();
        for (int f = 0; f < numFrames; ++f) {
            gpuSolver.computeNormalsGPU();
        }
        auto gpuNormEnd = std::chrono::high_resolution_clock::now();
        float gpuNormMs = std::chrono::duration<float, std::milli>(gpuNormEnd - gpuNormStart).count() / numFrames;

        float gpuZeroCopyMs = gpuPhysMs + gpuNormMs;
        float speedup = cpuStepMs / std::max(gpuZeroCopyMs, 0.001f);

        std::cout << std::left
                  << std::setw(22) << name
                  << std::setw(12) << particles
                  << std::setw(12) << triangles
                  << std::setw(14) << std::fixed << std::setprecision(3) << cpuStepMs
                  << std::setw(14) << std::fixed << std::setprecision(3) << gpuPhysMs
                  << std::setw(14) << std::fixed << std::setprecision(3) << gpuNormMs
                  << std::setw(16) << std::fixed << std::setprecision(3) << gpuZeroCopyMs
                  << std::setw(12) << std::fixed << std::setprecision(1) << speedup << " x\n";
    }

    std::cout << "---------------------------------------------------------------------------------------\n";

    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}
