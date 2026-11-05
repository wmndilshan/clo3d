// test_spatial_convergence - Phase 6 regression test.
//
// Verifies NUMERICAL CONVERGENCE BEHAVIOUR of the current discretization under
// TRUE proportional refinement (constant physical domain, both directions
// refined together, square cells), NOT arbitrary displacement values. Every
// asserted quantity has either an analytical reference (derived in
// audit/phase6_spatial_convergence/final_report.md) or is a relative
// self-consistency criterion (iteration/spatial stability) stated below.
//
// It deliberately does NOT assert physical validity: no experimental data.
//
// Modes:  (no args)      CPU checks (always run)
//         gpu-parity     CPU-vs-GPU consistency of the DEFAULT GPU solver (weightingMode 2, consistent
//                        valence-relaxed Jacobi). Before the Phase 6 GPU fix (weightingMode 1 default)
//                        this mode FAILED: tensile Keff/K was 0.066 (GPU) vs 1.004 (CPU).
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include "../FabricCalibrationBenchmarks.h"
#include "../GPUXPBDClothSolver.h"
#include "core/TestCheck.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#ifndef CLO3D_SHADER_DIR
#error "CLO3D_SHADER_DIR must be defined by CMake"
#endif
using namespace clo3d;
using json = nlohmann::json;

static const double L = 0.30, W = 0.15, RHO = 0.225, K = 650.0, B = 5e-3;

static GarmentMesh mesh(double len, double wid, int nx, int nz) {
    SpecimenGeometry g; g.length_m = (float)len; g.width_m = (float)wid; g.lengthSegments = nx; g.widthSegments = nz;
    return FabricCalibrationRunner::createRectangularSpecimenMesh(g);
}
static XPBDClothSolver::OrthotropicMaterialInput mat(double k) {
    XPBDClothSolver::OrthotropicMaterialInput o; o.density_kg_m2 = (float)RHO;
    o.stretch_warp_N_m = o.stretch_weft_N_m = o.shear_stiffness_N_m = (float)k;
    o.bending_warp_Nm = o.bending_weft_Nm = (float)B; return o;
}

// ---- pure discretization checks -------------------------------------------
static double totalMassErr(int nx, int nz) {
    XPBDClothSolver s; s.initFromOrthotropicPhysicalProperties(mesh(L, W, nx, nz), mat(K));
    return (s.getTotalMass() - RHO * L * W) / (RHO * L * W);
}
// Uniform strain eps along x applied to the flat mesh; returns U / (0.5 K eps^2 Area).
static double stretchEnergyRatio(double len, double wid, int nx, int nz) {
    GarmentMesh m = mesh(len, wid, nx, nz); XPBDClothSolver s; s.initFromOrthotropicPhysicalProperties(m, mat(K));
    double eps = 1e-3, E = 0;
    for (auto& c : s.distanceConstraints) {
        Vec3 a = m.vertices[c.p1], b = m.vertices[c.p2]; a.x *= 1 + eps; b.x *= 1 + eps;
        double C = glm::length(a - b) - c.restLength; E += 0.5 * C * C / c.compliance;
    }
    return E / (0.5 * K * eps * eps * len * wid);
}
// Cylinder of curvature kappa bent along x; returns U_discrete / (0.5 B kappa^2 Area) using double dihedral.
static double bendEnergyRatio(int nx, int nz) {
    GarmentMesh m = mesh(L, W, nx, nz); XPBDClothSolver s; s.initFromOrthotropicPhysicalProperties(m, mat(K));
    double kappa = 2.0, R = 1.0 / kappa, E = 0;
    std::vector<Vec3> X; for (auto& v : m.vertices) { double a = v.x / R; X.push_back(Vec3(R * std::sin(a), R * (1 - std::cos(a)), v.z)); }
    for (auto& c : s.bendingConstraints) {
        double th = XPBDConstraintSolver::dihedralAngle(X[c.p1], X[c.p2], X[c.p3], X[c.p4]) - c.restAngle;
        E += 0.5 * th * th / c.compliance;
    }
    return E / (0.5 * B * kappa * kappa * L * W);
}
static double fitOrder(const std::vector<double>& h, const std::vector<double>& e) {   // least-squares slope of log e vs log h
    double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = (int)h.size();
    for (int i = 0; i < n; ++i) { double x = std::log(h[i]), y = std::log(e[i]); sx += x; sy += y; sxx += x * x; sxy += x * y; }
    return (n * sxy - sx * sy) / (n * sxx - sx * sx);
}

// ---- time-stepped hanging strip (force-controlled, gravity along +x) -------
struct Tens { double keffOverK; double maxDist; };
struct Runner {
    XPBDClothSolver cpu; std::unique_ptr<GPUXPBDClothSolver> gpu;
    void step(float dt) { if (gpu) gpu->step(dt); else cpu.step(dt); }
    const std::vector<Vec3>& pos() { if (gpu) { gpu->readback(); return gpu->positions; } return cpu.positions; }
    void damp(float f) {
        if (!gpu) { for (auto& v : cpu.velocities) v *= f; return; }
        size_t n = gpu->positions.size(); std::vector<Vec4> v(n);
        glMemoryBarrier(GL_ALL_BARRIER_BITS); glBindBuffer(GL_SHADER_STORAGE_BUFFER, gpu->m_ssboVelocities);
        glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(Vec4), v.data());
        for (auto& x : v) { x.x *= f; x.y *= f; x.z *= f; }
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(Vec4), v.data());
    }
};
static Tens tensile(int nx, int nz, int iters, bool useGpu, uint32_t wmode = 2 /* solver default */, float omega = 1.0f) {
    const double len = 0.5, wid = 0.15, k = 50.0; GarmentMesh m = mesh(len, wid, nx, nz);
    Runner r; auto mt = mat(k);
    if (useGpu) {
        r.gpu = std::make_unique<GPUXPBDClothSolver>();
        CLO3D_CHECK(r.gpu->initFromOrthotropicPhysicalProperties(m, mt, Vec2(1, 0), std::string(CLO3D_SHADER_DIR) + "/cloth"));
        r.gpu->gravity = Vec3(9.81f, 0, 0); r.gpu->substeps = 4; r.gpu->iterationsPerSubstep = iters; r.gpu->setJacobiWeighting(wmode, omega);
        // Test-only negative-control hook (default OFF): CLO3D_TEST_FORCE_WEIGHTING=1 selects the legacy inconsistent mode.
        if (const char* w = std::getenv("CLO3D_TEST_FORCE_WEIGHTING")) r.gpu->setJacobiWeighting(static_cast<uint32_t>(std::atoi(w)), omega);
    } else {
        r.cpu.initFromOrthotropicPhysicalProperties(m, mt); r.cpu.selfCollisionEnabled = false;
        r.cpu.gravity = Vec3(9.81f, 0, 0); r.cpu.substeps = 4; r.cpu.iterationsPerSubstep = iters;
    }
    int nxv = nx + 1, nzv = nz + 1;
    for (int iz = 0; iz < nzv; ++iz) for (int ix = 0; ix < 2; ++ix) { uint32_t i = (uint32_t)(iz * nxv + ix); if (useGpu) r.gpu->pin(i); else r.cpu.pin(i); }
    double prev = 1e30;
    for (int f = 1; f <= 400; ++f) {
        r.step(1.0f / 60.0f); r.damp(0.8f);
        if (f % 10 == 0 && f >= 60) {
            const auto& P = r.pos(); double sx = 0; for (int iz = 0; iz < nzv; ++iz) sx += P[iz * nxv + nx].x;
            sx /= nzv; if (std::fabs(sx - prev) < 5e-7) break; prev = sx;
        }
    }
    const auto& P = r.pos(); double dx = len / nx; int i0 = (int)std::lround(nx * 0.4), i1 = (int)std::lround(nx * 0.6), izc = nz / 2;
    double eps = ((P[izc * nxv + i1].x - P[izc * nxv + i0].x) - (i1 - i0) * dx) / ((i1 - i0) * dx);
    double T = RHO * 9.81 * (len - 0.5 * (i0 + i1) * dx);
    Tens t; t.keffOverK = eps > 0 ? T / eps / k : 0.0; t.maxDist = 0;
    for (auto& c : (useGpu ? r.gpu->distanceConstraints : r.cpu.distanceConstraints)) t.maxDist = std::max(t.maxDist, (double)std::fabs(glm::length(P[c.p1] - P[c.p2]) - c.restLength));
    return t;
}

// Cantilever (2 pinned root columns, gravity -y): returns the mean tip drop in metres. L=0.30, W=0.15, B=5e-3.
static double cantileverDrop(int nx, int nz, int iters, bool useGpu) {
    GarmentMesh m = mesh(L, W, nx, nz); Runner r; auto mt = mat(K);
    if (useGpu) {
        r.gpu = std::make_unique<GPUXPBDClothSolver>();
        CLO3D_CHECK(r.gpu->initFromOrthotropicPhysicalProperties(m, mt, Vec2(1, 0), std::string(CLO3D_SHADER_DIR) + "/cloth"));
        r.gpu->gravity = Vec3(0, -9.81f, 0); r.gpu->substeps = 4; r.gpu->iterationsPerSubstep = iters;   // default weighting
        if (const char* w = std::getenv("CLO3D_TEST_FORCE_WEIGHTING")) r.gpu->setJacobiWeighting(static_cast<uint32_t>(std::atoi(w)), 1.0f);   // negative-control hook (default OFF)
    } else {
        r.cpu.initFromOrthotropicPhysicalProperties(m, mt); r.cpu.selfCollisionEnabled = false;
        r.cpu.gravity = Vec3(0, -9.81f, 0); r.cpu.substeps = 4; r.cpu.iterationsPerSubstep = iters;
    }
    int nxv = nx + 1, nzv = nz + 1;
    for (int iz = 0; iz < nzv; ++iz) for (int ix = 0; ix < 2; ++ix) { uint32_t i = (uint32_t)(iz * nxv + ix); if (useGpu) r.gpu->pin(i); else r.cpu.pin(i); }
    double prev = 1e30;
    for (int f = 1; f <= 600; ++f) {
        r.step(1.0f / 60.0f); r.damp(0.8f);
        if (f % 10 == 0 && f >= 60) {
            const auto& P = r.pos(); double sy = 0; for (int iz = 0; iz < nzv; ++iz) sy += P[iz * nxv + nx].y;
            sy /= nzv; if (std::fabs(sy - prev) < 5e-7) break; prev = sy;
        }
    }
    const auto& P = r.pos(); double sy = 0; for (int iz = 0; iz < nzv; ++iz) sy += P[iz * nxv + nx].y;
    return -sy / nzv;
}

static int runCpu() {
    json out; out["domain"] = {{"L", L}, {"W", W}}; out["params"] = {{"rho", RHO}, {"K", K}, {"B", B}};
    // 1. Mass conservation under proportional refinement. Asserted only where the absolute 1e-6 kg vertex-mass floor is
    //    inactive (smallest vertex mass = rho*dx^2/6 > 1e-6 kg, i.e. dx > ~5.2 mm for rho=0.225); float32 summation error ~1e-6.
    std::printf("[1] mass conservation\n");
    for (int nx : {8, 16, 32}) {
        double e = totalMassErr(nx, nx / 2); std::printf("    nx=%3d dx=%.2f mm  mass relerr=%+.2e\n", nx, 1e3 * L / nx, e);
        out["mass"].push_back({{"nx", nx}, {"nz", nx / 2}, {"dx_mm", 1e3 * L / nx}, {"relerr", e}});
        CLO3D_CHECK(std::fabs(e) < 1e-5);     // float32 rounding only
    }
    // Informational (NOT asserted): absolute 1e-6 kg mass floor activates below ~5 mm corner cells.
    for (int nxi : {64, 128}) { double e = totalMassErr(nxi, nxi / 2); std::printf("    [info] nx=%d dx=%.2f mm mass relerr=%+.2e (absolute mass floor active)\n", nxi, 1e3 * L / nxi, e);
      out["mass_floor_info"].push_back({{"nx", nxi}, {"relerr", e}}); }

    // 2. Bending energy: cylinder along x -> continuum as n grows with O(h) deficit (n-1)/n.
    std::printf("[2] bending energy ratio (bend along x), analytical deficit 1/n\n");
    std::vector<double> hs, defs;
    for (int nx : {8, 16, 32, 64}) {
        double r = bendEnergyRatio(nx, nx / 2), pred = 1.0 - 1.0 / nx;
        std::printf("    nx=%3d ratio=%.6f  predicted (n-1)/n=%.6f\n", nx, r, pred);
        out["bending"].push_back({{"nx", nx}, {"ratio", r}, {"predicted", pred}});
        CLO3D_CHECK(std::fabs(r - pred) < 2e-3);
        hs.push_back(L / nx); defs.push_back(1.0 - r);
    }
    double pB = fitOrder(hs, defs); std::printf("    fitted order of bending-energy deficit p=%.3f\n", pB);
    out["bending_order"] = pB; CLO3D_CHECK(pB > 0.9 && pB < 1.1);   // first order, measured (not assumed)

    // 3. Stretch energy vs analytic diagonal-spring formula 1 + cos^4(phi); aspect-ratio dependence.
    std::printf("[3] stretch energy ratio vs 1+cos^4(phi)  (uniform x-strain)\n");
    struct A { int nx, nz; } as[] = {{16, 4}, {16, 8}, {16, 16}, {16, 32}, {32, 8}};
    for (auto a : as) {
        double len = 0.30, wid = 0.075, dx = len / a.nx, dz = wid / a.nz, c2 = dx * dx / (dx * dx + dz * dz);
        double pred = 1.0 + c2 * c2, r = stretchEnergyRatio(len, wid, a.nx, a.nz);
        std::printf("    %2dx%-2d dx/dz=%.2f measured=%.4f predicted=%.4f\n", a.nx, a.nz, dx / dz, r, pred);
        out["stretch"].push_back({{"nx", a.nx}, {"nz", a.nz}, {"dx_over_dz", dx / dz}, {"measured", r}, {"predicted", pred}});
        CLO3D_CHECK(std::fabs(r - pred) / pred < 0.03);   // boundary edges (half tributary area) contribute O(1/n)
    }

    // 4. CPU tensile response: iteration- and spatial-stability (relative criteria; no absolute reference value).
    std::printf("[4] CPU hanging strip: Keff/K vs iterations and proportional refinement\n");
    for (int nx : {8, 16}) {
        Tens a = tensile(nx, nx / 3 > 0 ? std::max(2, (int)std::lround(nx * 0.3)) : 2, 80, false);
        Tens b = tensile(nx, std::max(2, (int)std::lround(nx * 0.3)), 160, false);
        std::printf("    nx=%2d Keff/K: it80=%.4f it160=%.4f  maxDist=%.1e\n", nx, a.keffOverK, b.keffOverK, b.maxDist);
        out["cpu_tensile"].push_back({{"nx", nx}, {"it80", a.keffOverK}, {"it160", b.keffOverK}, {"maxDist", b.maxDist}});
        CLO3D_CHECK(std::fabs(a.keffOverK - b.keffOverK) < 0.02);     // iteration-converged
        CLO3D_CHECK(b.keffOverK > 0.9 && b.keffOverK < 1.3);          // bounded by analytic lattice range 1..(1+cos^4)
    }
    std::ofstream("artifacts/spatial_convergence_test.json") << out.dump(2);
    std::printf("PASS: test_spatial_convergence (CPU)\n");
    return 0;
}

static int runGpuParity() {
    glfwInit(); glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* w = glfwCreateWindow(64, 64, "sc", nullptr, nullptr);
    if (!w) { std::printf("SKIP: no GL context\n"); return 125; }
    glfwMakeContextCurrent(w);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress) || !GLAD_GL_compute_shader_available) { std::printf("SKIP: no compute\n"); return 125; }
    // ---- tensile (force-controlled hanging strip), nx=8 x nz=4 ----
    // Reference: CPU Gauss-Seidel static solution (iteration-independent for converged CPU).
    const int nx = 8, nz = 4;
    Tens c = tensile(nx, nz, 160, false);
    double e[3]; int its[3] = {40, 160, 320};
    for (int i = 0; i < 3; ++i) {
        Tens g = tensile(nx, nz, its[i], true);            // default weighting
        e[i] = std::fabs(g.keffOverK - c.keffOverK) / c.keffOverK;
        std::printf("tensile nx=%d it=%3d  CPU Keff/K=%.4f  GPU Keff/K=%.4f  rel diff=%.4f\n", nx, its[i], c.keffOverK, g.keffOverK, e[i]);
    }
    // (1) Jacobi iteration convergence: error must fall monotonically toward the CPU solution.
    CLO3D_CHECK(e[0] > e[1] && e[1] > e[2] && "GPU tensile error must decrease monotonically with iterations");
    // (2) At 320 iterations the corrected scheme agrees with CPU Gauss-Seidel to 3 % (measured ~1 %; the pre-fix GPU
    //     was off by 93 % and did not improve with iterations).
    CLO3D_CHECK(e[2] < 0.03 && "GPU (default weighting) must converge to the CPU tensile stiffness");

    // (3) Determinism: identical repeated GPU runs must be bit-identical (integer fixed-point atomics).
    Tens g1 = tensile(nx, nz, 160, true), g2 = tensile(nx, nz, 160, true);
    CLO3D_CHECK(g1.keffOverK == g2.keffOverK && g1.maxDist == g2.maxDist && "GPU results must be exactly repeatable");

    // ---- cantilever (bending path, gravity -y), nx=8 x nz=4 ----
    double dc = cantileverDrop(8, 4, 160, false), dg = cantileverDrop(8, 4, 160, true);
    double rel = std::fabs(dg - dc) / dc;
    std::printf("cantilever nx=8 it=160  CPU tip drop=%.5f m  GPU tip drop=%.5f m  rel diff=%.4f\n", dc, dg, rel);
    // Measured 0.5 % with fixed-point scale 1e7; 25 % with the previous 1e6 (bending corrections lost in the dead-band).
    CLO3D_CHECK(rel < 0.02 && "GPU cantilever (bending) tip drop must match CPU to 2 %");
    std::printf("PASS: gpu tensile+cantilever CPU/GPU consistency\n");
    return 0;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 1 && std::string(argv[1]) == "gpu-parity") return runGpuParity();
    return runCpu();
}
