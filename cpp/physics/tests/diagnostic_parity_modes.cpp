// Phase 6 diagnostic (NOT a test): what does the existing test_gpu_cpu_parity scenario measure for each GPU
// Jacobi weighting mode, as a function of solver iterations? Same mesh/topology/pins/gravity/substeps/steps as
// test_gpu_cpu_parity.cpp::test_cpu_gpu_parity_falling_cloth, no assertions.
//   columns: mode iters | posRMS/max vs CPU-GS at SAME iters (what the test measures) | posRMS/max vs CPU-GS at 200 iters
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include "../XPBDClothSolver.h"
#include "../GPUXPBDClothSolver.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <vector>

using namespace clo3d;
#ifndef CLO3D_SHADER_DIR
#error "CLO3D_SHADER_DIR must be defined by CMake"
#endif

static GarmentMesh makeGridMesh(int w, int h, float spacing) {
    GarmentMesh mesh;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) mesh.vertices.push_back(Vec3(x * spacing, 0.0f, y * spacing));
    auto idx = [&](int x, int y) { return static_cast<uint32_t>(y * w + x); };
    for (int y = 0; y < h - 1; ++y) for (int x = 0; x < w - 1; ++x) {
        mesh.indices.insert(mesh.indices.end(), {idx(x, y), idx(x + 1, y), idx(x + 1, y + 1), idx(x, y), idx(x + 1, y + 1), idx(x, y + 1)});
    }
    return mesh;
}
static std::vector<Vec3> runCpu(const GarmentMesh& mesh, int iters) {
    XPBDClothSolver s; s.initFromMesh(mesh); s.pin(0); s.pin(5); s.substeps = 4; s.iterationsPerSubstep = iters; s.selfCollisionEnabled = false;
    for (int i = 0; i < 40; ++i) s.step(1.0f / 60.0f);
    return s.positions;
}
static std::vector<Vec3> runGpu(const GarmentMesh& mesh, int iters, uint32_t mode) {
    GPUXPBDClothSolver g; if (!g.init(mesh, CLO3D_SHADER_DIR "/cloth")) { std::printf("GPU init failed\n"); std::exit(1); }
    g.pin(0); g.pin(5); g.substeps = 4; g.iterationsPerSubstep = iters; g.setJacobiWeighting(mode, 1.0f);
    for (int i = 0; i < 40; ++i) g.step(1.0f / 60.0f);
    g.readback(); return g.positions;
}
static void cmp(const std::vector<Vec3>& a, const std::vector<Vec3>& b, double* rms, double* mx) {
    double s = 0; *mx = 0; for (size_t i = 0; i < a.size(); ++i) { double e = glm::length(a[i] - b[i]); s += e * e; *mx = std::max(*mx, e); }
    *rms = std::sqrt(s / a.size());
}
// test_garment_simulation_validation Case 5 scenario (GPU body-sphere collision), per weighting mode.
static void case5(uint32_t mode) {
    GarmentMesh mesh;
    const int w = 10, h = 10; const float spacing = 0.05f, yPos = 1.5f;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
        mesh.vertices.push_back(Vec3((x - w * 0.5f) * spacing, yPos, (y - h * 0.5f) * spacing));
    auto idx = [&](int x, int y) { return static_cast<uint32_t>(y * w + x); };
    for (int y = 0; y < h - 1; ++y) for (int x = 0; x < w - 1; ++x)
        mesh.indices.insert(mesh.indices.end(), {idx(x, y), idx(x + 1, y), idx(x + 1, y + 1), idx(x, y), idx(x + 1, y + 1), idx(x, y + 1)});
    Vec3 center(0.0f, 1.2f, 0.0f); float radius = 0.35f;
    GPUXPBDClothSolver g; if (!g.init(mesh, CLO3D_SHADER_DIR "/cloth", 1e-7f, 1e-5f, 0.01f)) { std::printf("init failed\n"); return; }
    if (!std::getenv("NOCOLL")) g.setBodyCollisionSphere(center, radius);   // NOCOLL=1: negative control, collision disabled
    g.setJacobiWeighting(mode, 1.0f);
    std::printf("mode %u (substeps %d iters %d)\n step | collCount | minDist maxDist | y min/mean/max | maxCoordAbs\n", mode, g.substeps, g.iterationsPerSubstep);
    for (int step = 0; step < 50; ++step) {
        g.step(1.0f / 60.0f);
        if (true) {   // every frame
            g.readback(); double mn = 1e9, mx = 0, ymn = 1e9, ymx = -1e9, ysum = 0, ab = 0;
            for (auto& p : g.positions) { double d = glm::distance(p, center); mn = std::min(mn, d); mx = std::max(mx, d);
                ymn = std::min<double>(ymn, p.y); ymx = std::max<double>(ymx, p.y); ysum += p.y; ab = std::max<double>(ab, std::max(std::fabs(p.x), std::max(std::fabs(p.y), std::fabs(p.z)))); }
            std::printf("%4d | %9u | %.4f %.4f | %.3f %.3f %.3f | %.3f\n", step, g.diagnostics.lastStepCollisionCount, mn, mx, ymn, ysum / g.positions.size(), ymx, ab);
        }
    }
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    glfwInit(); glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* w = glfwCreateWindow(64, 64, "pm", nullptr, nullptr); if (!w) return 125;
    glfwMakeContextCurrent(w);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress) || !GLAD_GL_compute_shader_available) return 125;
    if (std::getenv("CASE5")) { case5(1); case5(2); return 0; }
    GarmentMesh mesh = makeGridMesh(6, 6, 0.1f);
    std::vector<Vec3> ref = runCpu(mesh, 200);
    std::printf("mode iters | vs CPU(same iters): rms max | vs CPU(200 it): rms max | CPU(it) vs CPU(200): rms\n");
    for (int it : {6, 20, 60, 200}) {
        std::vector<Vec3> c = runCpu(mesh, it); double r0, m0; cmp(c, ref, &r0, &m0);
        for (uint32_t mode : {1u, 0u, 2u}) {
            std::vector<Vec3> g = runGpu(mesh, it, mode); double r1, m1, r2, m2; cmp(g, c, &r1, &m1); cmp(g, ref, &r2, &m2);
            std::printf("%4u %5d | %.5f %.5f | %.5f %.5f | %.5f\n", mode, it, r1, m1, r2, m2, r0);
        }
    }
    return 0;
}
