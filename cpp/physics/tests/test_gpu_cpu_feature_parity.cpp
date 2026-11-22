// Controlled CPU (XPBDClothSolver, Gauss-Seidel) versus GPU (GPUXPBDClothSolver, relaxed Jacobi with fixed-point
// atomic accumulation) comparison, case by case (2026-11-22). Identical meshes, masses, compliances, timestep, substeps,
// iterations, initial positions (zero initial velocities: the GPU solver has no velocity upload API) and sphere body.
//
// What is asserted, and why these bounds:
//   K1 distance kernel: one GPU iteration against an independent double-precision Jacobi oracle. A Jacobi iteration
//      reads only the predicted positions, so the oracle is exact up to (a) the shader's fixed-point quantization,
//      at most 0.5 quantum (0.5e-7 m) per accumulated contribution (round-to-nearest in atomicAddCorrection), and
//      (b) float32 rounding of the position update. The bound per particle is computed from those two terms, not
//      chosen.
//   Topology: both solvers build the same distance and bending constraints (same edge order, rest values).
//   Finiteness everywhere, and GPU repeatability (integer atomics are order-independent: bitwise identical).
//   Convergence (no-contact scenes): the GPU-CPU position difference at equal iteration counts must decrease with
//      iterations and end below the CPU's own iteration-truncation spread (CPU at 6 vs 200 iterations). This is the
//      criterion of test_gpu_cpu_parity, applied to more scenes; bitwise CPU/GPU equality is NOT expected (different
//      iteration ordering, GPU transcendental precision is implementation-defined in GLSL).
// Reported only (no assertion): the bending kernel (GPU finite-difference gradient against the analytic gradient),
// contact scenes (the GPU projects onto the sphere inside each Jacobi pass, the CPU after each Gauss-Seidel sweep, so
// they are different contact orderings), and features the GPU does not implement (self-collision, friction, seams).
#include <GLFW/glfw3.h>
#include <glad/glad.h>

#include "physics/GPUXPBDClothSolver.h"
#include "physics/XPBDClothSolver.h"
#include "core/TestCheck.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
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
    g_window = glfwCreateWindow(64, 64, "gpu_cpu_feature_parity", nullptr, nullptr);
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

static void printEnvironment() {
    auto s = [](GLenum e) { const char* p = reinterpret_cast<const char*>(glGetString(e)); return p ? p : "<null>"; };
    std::printf("ENV GL_VENDOR=\"%s\" GL_RENDERER=\"%s\" GL_VERSION=\"%s\" GLSL=\"%s\"\n", s(GL_VENDOR), s(GL_RENDERER), s(GL_VERSION),
                s(0x8B8C /* GL_SHADING_LANGUAGE_VERSION */));
    GLint wg[3] = {0, 0, 0}, inv = 0, ssbo = 0;
    for (int i = 0; i < 3; ++i) glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, i, &wg[i]);
    glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &inv);
    glGetIntegerv(0x90DD /* GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS */, &ssbo);
    std::printf("ENV compute_shader=%d max_work_group_size=%d,%d,%d max_invocations=%d max_ssbo_bindings=%d\n",
                GLAD_GL_compute_shader_available ? 1 : 0, wg[0], wg[1], wg[2], inv, ssbo);
}

static GarmentMesh gridMesh(int w, int h, float spacing, float y0 = 0.0f) {
    GarmentMesh m;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) m.vertices.push_back(Vec3(x * spacing, y0, y * spacing));
    auto id = [&](int x, int y) { return static_cast<uint32_t>(y * w + x); };
    for (int y = 0; y < h - 1; ++y)
        for (int x = 0; x < w - 1; ++x) {
            m.indices.insert(m.indices.end(), {id(x, y), id(x + 1, y), id(x + 1, y + 1)});
            m.indices.insert(m.indices.end(), {id(x, y), id(x + 1, y + 1), id(x, y + 1)});
        }
    return m;
}

// ---------------------------------------------------------------------------------------------------------------
// Scene description shared by both backends.
struct Sphere { bool enabled = false; Vec3 center{0.0f}; float radius = 0.0f; Vec3 velocity{0.0f}; float offset = 0.005f; };
struct Scene {
    std::string name;
    GarmentMesh mesh;
    std::vector<Vec3> start;          // initial positions (mesh.vertices are the rest state)
    std::vector<uint32_t> pins;
    float distanceCompliance = 1e-7f, bendingCompliance = 1e-6f, massKg = 0.01f;
    float dt = 1.0f / 60.0f;
    int steps = 40, substeps = 4;
    Vec3 gravity{0.0f, -9.81f, 0.0f};
    Sphere sphere;
    bool cpuSelfCollision = false;
    float particleRadius = 0.006f;
};

struct RunResult {
    std::vector<Vec3> pos, vel;
    double ms = 0.0;
    int nonFinite = 0;
};

static RunResult runCpu(const Scene& sc, int iterations) {
    XPBDClothSolver s;
    s.initFromMesh(sc.mesh, sc.distanceCompliance, sc.bendingCompliance, sc.massKg);
    s.analyticBendingGradient = true;   // production garment setting (GarmentSimulation)
    s.selfCollisionEnabled = sc.cpuSelfCollision;
    s.particleRadius = sc.particleRadius;
    s.gravity = sc.gravity;
    s.substeps = sc.substeps;
    s.iterationsPerSubstep = iterations;
    s.positions = sc.start;
    s.prevPositions = sc.start;
    for (uint32_t p : sc.pins) s.pin(p);
    Vec3 center = sc.sphere.center;
    if (sc.sphere.enabled) {
        // Same projection as xpbd_body_collision.comp, after every Gauss-Seidel sweep (the GPU applies it inside every
        // Jacobi pass). No friction on either side.
        s.contactSolveHook = [&]() {
            const float minDist = sc.sphere.radius + sc.sphere.offset;
            for (size_t i = 0; i < s.positions.size(); ++i) {
                if (s.invMass[i] <= 0.0f) continue;
                const Vec3 d = s.positions[i] - center;
                const float dist = glm::length(d);
                if (dist < minDist && dist > 1e-7f) s.positions[i] = center + (d / dist) * minDist;
                else if (dist <= 1e-7f) s.positions[i] = center + Vec3(0.0f, minDist, 0.0f);
            }
        };
    }
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < sc.steps; ++i) {
        center = sc.sphere.center + sc.sphere.velocity * (static_cast<float>(i) * sc.dt);
        s.step(sc.dt);
    }
    RunResult r;
    r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    r.pos = s.positions;
    r.vel = s.velocities;
    return r;
}

static RunResult runGpu(const Scene& sc, int iterations, uint32_t weighting = 2) {
    GPUXPBDClothSolver s;
    CLO3D_CHECK(s.init(sc.mesh, CLO3D_SHADER_DIR "/cloth", sc.distanceCompliance, sc.bendingCompliance, sc.massKg));
    s.setJacobiWeighting(weighting, 1.0f);
    s.gravity = sc.gravity;
    s.substeps = sc.substeps;
    s.iterationsPerSubstep = iterations;
    for (size_t i = 0; i < sc.start.size(); ++i) s.setParticlePosition(static_cast<uint32_t>(i), sc.start[i]);
    for (uint32_t p : sc.pins) s.pin(p);
    s.bodyCollisionEnabled = sc.sphere.enabled;
    s.clothOffset = sc.sphere.offset;
    glFinish();
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < sc.steps; ++i) {
        if (sc.sphere.enabled) s.setBodyCollisionSphere(sc.sphere.center + sc.sphere.velocity * (static_cast<float>(i) * sc.dt), sc.sphere.radius);
        s.step(sc.dt);
    }
    s.readback();   // includes the GPU->CPU synchronisation
    RunResult r;
    r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    r.pos = s.positions;
    r.vel = s.velocities;
    for (const Vec3& p : r.pos) if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) ++r.nonFinite;
    return r;
}

// Metrics of one state, on the shared rest topology.
struct Metrics { double maxRes = 0, meanRes = 0, stretchP95 = 0, maxBendRes = 0; int penetrating = 0, contacts = 0; double maxDepth = 0; };

static Metrics metrics(const Scene& sc, const RunResult& r) {
    XPBDClothSolver topo;
    topo.initFromMesh(sc.mesh, sc.distanceCompliance, sc.bendingCompliance, sc.massKg);
    Metrics m;
    std::vector<double> stretch;
    for (const auto& c : topo.distanceConstraints) {
        const double len = glm::length(r.pos[c.p1] - r.pos[c.p2]);
        const double res = std::fabs(len - c.restLength) / c.restLength;
        m.maxRes = std::max(m.maxRes, res);
        m.meanRes += res;
        stretch.push_back(std::max(0.0, (len - c.restLength) / c.restLength));
    }
    m.meanRes /= std::max<size_t>(1, topo.distanceConstraints.size());
    if (!stretch.empty()) {
        const size_t q = static_cast<size_t>(0.95 * (stretch.size() - 1));
        std::nth_element(stretch.begin(), stretch.begin() + q, stretch.end());
        m.stretchP95 = stretch[q];
    }
    for (const auto& b : topo.bendingConstraints)
        m.maxBendRes = std::max(m.maxBendRes, static_cast<double>(std::fabs(
            XPBDConstraintSolver::dihedralAngle(r.pos[b.p1], r.pos[b.p2], r.pos[b.p3], r.pos[b.p4]) - b.restAngle)));
    if (sc.sphere.enabled) {
        const Vec3 c = sc.sphere.center + sc.sphere.velocity * (static_cast<float>(sc.steps - 1) * sc.dt);
        for (const Vec3& p : r.pos) {
            const double d = glm::length(p - c);
            if (d < sc.sphere.radius) { ++m.penetrating; m.maxDepth = std::max(m.maxDepth, sc.sphere.radius - d); }
            if (d < sc.sphere.radius + sc.sphere.offset + 1e-4) ++m.contacts;
        }
    }
    return m;
}

struct Diff { double posRMS = 0, posMax = 0, velRMS = 0, velMax = 0, scale = 0; };

static Diff diff(const Scene& sc, const RunResult& a, const RunResult& b) {
    Diff d;
    const size_t n = a.pos.size();
    for (size_t i = 0; i < n; ++i) {
        const double pe = glm::length(a.pos[i] - b.pos[i]), ve = glm::length(a.vel[i] - b.vel[i]);
        d.posRMS += pe * pe; d.velRMS += ve * ve;
        d.posMax = std::max(d.posMax, pe); d.velMax = std::max(d.velMax, ve);
        const double disp = glm::length(a.pos[i] - sc.start[i]);
        d.scale += disp * disp;
    }
    d.posRMS = std::sqrt(d.posRMS / n); d.velRMS = std::sqrt(d.velRMS / n); d.scale = std::sqrt(d.scale / n);
    return d;
}

static void printCompare(const Scene& sc, int it, const RunResult& cpu, const RunResult& gpu) {
    const Diff d = diff(sc, cpu, gpu);
    const Metrics mc = metrics(sc, cpu), mg = metrics(sc, gpu);
    std::printf("CASE %s it=%d substeps=%d steps=%d dt=%.5f | pos_rms=%.3e pos_max=%.3e (ref scale: CPU rms displacement %.3e, rel %.3e) "
                "vel_rms=%.3e vel_max=%.3e | CPU max_res=%.3e mean_res=%.3e stretch_p95=%.4f bend_res=%.3e pen=%d depth_mm=%.3f contacts=%d %.1f ms | "
                "GPU max_res=%.3e mean_res=%.3e stretch_p95=%.4f bend_res=%.3e pen=%d depth_mm=%.3f contacts=%d %.1f ms nonfinite=%d\n",
                sc.name.c_str(), it, sc.substeps, sc.steps, sc.dt, d.posRMS, d.posMax, d.scale, d.scale > 0 ? d.posRMS / d.scale : 0.0,
                d.velRMS, d.velMax, mc.maxRes, mc.meanRes, mc.stretchP95, mc.maxBendRes, mc.penetrating, mc.maxDepth * 1e3, mc.contacts, cpu.ms,
                mg.maxRes, mg.meanRes, mg.stretchP95, mg.maxBendRes, mg.penetrating, mg.maxDepth * 1e3, mg.contacts, gpu.ms, gpu.nonFinite);
}

// ---------------------------------------------------------------------------------------------------------------
// K1: distance kernel against a double-precision Jacobi oracle (one substep, one iteration, no gravity).
static void kernel_distance(uint32_t weighting) {
    std::mt19937 rng(7u + weighting);
    std::uniform_real_distribution<float> U(-1.0f, 1.0f);
    Scene sc;
    sc.name = "K1_distance_kernel";
    const int T = 64;   // disjoint triangles: distance constraints only (no shared edge, no bending)
    for (int t = 0; t < T; ++t) {
        const Vec3 o(0.1f * (t % 8), 0.0f, 0.1f * (t / 8));
        const uint32_t b = static_cast<uint32_t>(sc.mesh.vertices.size());
        sc.mesh.vertices.insert(sc.mesh.vertices.end(), {o, o + Vec3(0.03f, 0.0f, 0.0f), o + Vec3(0.0f, 0.0f, 0.03f)});
        sc.mesh.indices.insert(sc.mesh.indices.end(), {b, b + 1, b + 2});
    }
    sc.start = sc.mesh.vertices;
    for (auto& p : sc.start) p += 0.005f * Vec3(U(rng), U(rng), U(rng));   // up to ~20% strain
    sc.gravity = Vec3(0.0f);
    sc.dt = 1.0f / 480.0f; sc.substeps = 1; sc.steps = 1;
    const RunResult gpu = runGpu(sc, 1, weighting);

    XPBDClothSolver topo;
    topo.initFromMesh(sc.mesh, sc.distanceCompliance, sc.bendingCompliance, sc.massKg);
    const size_t n = sc.start.size();
    std::vector<int> valence(n, 0);
    for (const auto& c : topo.distanceConstraints) { ++valence[c.p1]; ++valence[c.p2]; }
    std::vector<double> dx(n * 3, 0.0), absContribution(n * 3, 0.0);
    std::vector<int> contributions(n, 0);
    const double h = sc.dt, w = 1.0 / sc.massKg, alphaTilde = sc.distanceCompliance / (h * h);
    for (const auto& c : topo.distanceConstraints) {
        const double ax = sc.start[c.p1].x - sc.start[c.p2].x, ay = sc.start[c.p1].y - sc.start[c.p2].y, az = sc.start[c.p1].z - sc.start[c.p2].z;
        const double len = std::sqrt(ax * ax + ay * ay + az * az);
        const double C = len - c.restLength;
        const double r = weighting == 2 ? 1.0 / std::max(valence[c.p1], valence[c.p2]) : 1.0;
        const double dLam = r * (-C) / (2.0 * w + alphaTilde);
        const double nrm[3] = {ax / len, ay / len, az / len};
        for (int k = 0; k < 3; ++k) {
            dx[c.p1 * 3 + k] += w * dLam * nrm[k];
            dx[c.p2 * 3 + k] -= w * dLam * nrm[k];
            absContribution[c.p1 * 3 + k] += std::fabs(w * dLam * nrm[k]);
            absContribution[c.p2 * 3 + k] += std::fabs(w * dLam * nrm[k]);
        }
        ++contributions[c.p1]; ++contributions[c.p2];
    }
    double maxErr = 0.0, maxRatio = 0.0, maxVelErr = 0.0, maxDx = 0.0;
    for (size_t i = 0; i < n; ++i)
        for (int k = 0; k < 3; ++k) {
            const double expect = sc.start[i][k] + dx[i * 3 + k];
            const double err = std::fabs(gpu.pos[i][k] - expect);
            // Derived bound: 0.5 quantum per contribution (round to nearest), the float32 evaluation error of each
            // contribution in the shader (GLSL 4.30 section 4.7.1: + - * correctly rounded, division 2.5 ULP,
            // inversesqrt 2 ULP; about ten operations, so 16 ULP of the contribution is a conservative envelope), and
            // the final float32 rounding of x + dx (one ulp of |x|, one of |dx|).
            const double ulpX = std::ldexp(1.0, std::ilogb(std::max(std::fabs(expect), 1e-30)) - 23);
            const double ulpD = std::ldexp(1.0, std::ilogb(std::max(std::fabs(dx[i * 3 + k]), 1e-30)) - 23);
            const double bound = contributions[i] * 0.5e-7 + 16.0 * std::ldexp(absContribution[i * 3 + k], -23) + ulpX + ulpD;
            maxErr = std::max(maxErr, err);
            maxRatio = std::max(maxRatio, err / bound);
            maxDx = std::max(maxDx, std::fabs(dx[i * 3 + k]));
            maxVelErr = std::max(maxVelErr, std::fabs(gpu.vel[i][k] - dx[i * 3 + k] / h));
        }
    // The CPU solves the same constraints in sequence (Gauss-Seidel): reported for context, not compared to the oracle.
    const RunResult cpu = runCpu(sc, 1);
    const Diff d = diff(sc, cpu, gpu);
    std::printf("CASE K1_distance_kernel weighting=%u constraints=%zu oracle=double Jacobi | GPU max_abs_err=%.3e m (max |dx| %.3e m, rel %.3e) "
                "err/bound max=%.3f | GPU velocity max_abs_err=%.3e m/s | CPU(Gauss-Seidel) vs GPU(Jacobi) pos_max=%.3e (ordering difference)\n",
                weighting, topo.distanceConstraints.size(), maxErr, maxDx, maxDx > 0 ? maxErr / maxDx : 0.0, maxRatio, maxVelErr, d.posMax);
    CLO3D_CHECK(gpu.nonFinite == 0);
    CLO3D_CHECK(maxRatio <= 1.0 && "GPU distance kernel must match the Jacobi oracle within the quantization + rounding bound");
}

// K2: bending kernel. One hinge (two triangles), wing rotated by theta about the hinge edge (edge lengths preserved,
// so the distance constraints are idle). One substep, one iteration, no gravity. Displacement of the free wing tip:
// GPU (finite-difference gradient, h = 1e-4 m), CPU analytic (production), CPU finite difference, and a double
// precision analytic oracle of the same XPBD update with the GPU's relaxation r.
static void kernel_bending() {
    for (double theta : {0.001, 0.01, 0.05, 0.2, 0.5, 1.0, 2.0, 3.0}) {
        Scene sc;
        sc.name = "K2_bending_kernel";
        sc.mesh.vertices = {Vec3(0.0f), Vec3(0.03f, 0.0f, 0.0f), Vec3(0.015f, 0.0f, 0.02f), Vec3(0.015f, 0.0f, -0.02f)};
        sc.mesh.indices = {0, 1, 2, 1, 0, 3};
        sc.start = sc.mesh.vertices;
        sc.start[3] = Vec3(0.015f, static_cast<float>(0.02 * std::sin(theta)), static_cast<float>(-0.02 * std::cos(theta)));
        sc.pins = {0, 1, 2};   // only the wing tip moves: a single-particle, single-hinge update
        sc.gravity = Vec3(0.0f);
        sc.dt = 1.0f / 480.0f; sc.substeps = 1; sc.steps = 1;
        const RunResult gpu = runGpu(sc, 1);
        const RunResult cpu = runCpu(sc, 1);

        XPBDClothSolver topo;
        topo.initFromMesh(sc.mesh, sc.distanceCompliance, sc.bendingCompliance, sc.massKg);
        CLO3D_CHECK(topo.bendingConstraints.size() == 1);
        const auto& b = topo.bendingConstraints[0];
        std::vector<Vec3> fdPos = sc.start;
        std::vector<float> invMass(4, 0.0f);
        invMass[3] = 1.0f / sc.massKg;
        XPBDBendingConstraintData fd = b;
        XPBDConstraintSolver::solveBending(fd, fdPos, invMass, sc.dt);   // CPU finite-difference variant, same hinge alone

        // Oracle (double): only p4 free -> grad4 = -|e| n2 / |n2|^2 ; dLam = -C / (w |grad4|^2 + alphaTilde).
        auto P = [&](uint32_t i) { return std::array<double, 3>{sc.start[i].x, sc.start[i].y, sc.start[i].z}; };
        auto sub = [](std::array<double, 3> a, std::array<double, 3> c) { return std::array<double, 3>{a[0] - c[0], a[1] - c[1], a[2] - c[2]}; };
        auto cross = [](std::array<double, 3> a, std::array<double, 3> c) {
            return std::array<double, 3>{a[1] * c[2] - a[2] * c[1], a[2] * c[0] - a[0] * c[2], a[0] * c[1] - a[1] * c[0]}; };
        auto dot = [](std::array<double, 3> a, std::array<double, 3> c) { return a[0] * c[0] + a[1] * c[1] + a[2] * c[2]; };
        const auto p1 = P(b.p1), p2 = P(b.p2), p3 = P(b.p3), p4 = P(b.p4);
        const auto e = sub(p2, p1);
        const auto n1 = cross(e, sub(p3, p1)), n2 = cross(sub(p4, p1), e);
        const double eLen = std::sqrt(dot(e, e)), n1L = std::sqrt(dot(n1, n1)), n2L = std::sqrt(dot(n2, n2));
        const auto u1 = std::array<double, 3>{n1[0] / n1L, n1[1] / n1L, n1[2] / n1L}, u2 = std::array<double, 3>{n2[0] / n2L, n2[1] / n2L, n2[2] / n2L};
        const double angle = std::acos(std::clamp(dot(u1, u2), -1.0, 1.0)) * (dot(cross(u1, u2), e) < 0.0 ? -1.0 : 1.0);
        const double C = angle - b.restAngle;
        // Which of p3/p4 is the free wing tip depends on the hinge's vertex order.
        const bool tipIsP4 = (b.p4 == 3);
        const auto& nTip = tipIsP4 ? n2 : n1;
        const double nTipSq = dot(nTip, nTip);
        const std::array<double, 3> g = {-eLen / nTipSq * nTip[0], -eLen / nTipSq * nTip[1], -eLen / nTipSq * nTip[2]};
        const double w = 1.0 / sc.massKg, alphaTilde = sc.bendingCompliance / (static_cast<double>(sc.dt) * sc.dt);
        const double dLam = -C / (w * dot(g, g) + alphaTilde);
        // The GPU applies r = 1 / max valence of the constraint's free vertices; the tip has 2 distance + 1 bending.
        const double rGpu = 1.0 / 3.0;
        double oracle[3], oracleGpu[3];
        for (int k = 0; k < 3; ++k) oracle[k] = w * dLam * g[k];
        // Both solvers clamp a vertex correction to 0.05 m before applying it (the GPU before multiplying by r).
        const double oLen = std::sqrt(oracle[0] * oracle[0] + oracle[1] * oracle[1] + oracle[2] * oracle[2]);
        if (oLen > 0.05) for (double& o : oracle) o *= 0.05 / oLen;
        for (int k = 0; k < 3; ++k) oracleGpu[k] = rGpu * oracle[k];
        // GPU: the free tip's distance constraints are idle (lengths preserved), so its displacement is the bending one.
        // Compare directions and magnitudes separately: |dx| and the angle between dx and the oracle.
        auto stats = [&](const Vec3& got, const double* ref) {
            const double gl = glm::length(got), rl = std::sqrt(ref[0] * ref[0] + ref[1] * ref[1] + ref[2] * ref[2]);
            const double cosA = rl > 0 && gl > 0 ? (got.x * ref[0] + got.y * ref[1] + got.z * ref[2]) / (gl * rl) : 0.0;
            return std::array<double, 2>{rl > 0 ? gl / rl - 1.0 : 0.0, std::acos(std::clamp(cosA, -1.0, 1.0))};
        };
        const auto sG = stats(gpu.pos[3] - sc.start[3], oracleGpu);
        const auto sC = stats(cpu.pos[3] - sc.start[3], oracle);
        const auto sF = stats(fdPos[3] - sc.start[3], oracle);
        std::printf("CASE K2_bending_kernel theta=%.3f rad C=%.4e | oracle |dx|=%.3e m | GPU(FD, r=1/3) mag_rel_err=%+.3e dir_err=%.2e rad | "
                    "CPU analytic mag_rel_err=%+.3e dir_err=%.2e rad | CPU FD mag_rel_err=%+.3e dir_err=%.2e rad\n",
                    theta, C, std::sqrt(oracle[0] * oracle[0] + oracle[1] * oracle[1] + oracle[2] * oracle[2]), sG[0], sG[1], sC[0], sC[1], sF[0], sF[1]);
        CLO3D_CHECK(gpu.nonFinite == 0);
    }
}

// ---------------------------------------------------------------------------------------------------------------
static bool sameTopology(const GarmentMesh& mesh) {
    XPBDClothSolver c;
    c.initFromMesh(mesh);
    GPUXPBDClothSolver g;
    if (!g.init(mesh, CLO3D_SHADER_DIR "/cloth")) return false;
    if (c.distanceConstraints.size() != g.distanceConstraints.size() || c.bendingConstraints.size() != g.bendingConstraints.size()) return false;
    for (size_t i = 0; i < c.distanceConstraints.size(); ++i) {
        const auto &a = c.distanceConstraints[i], &b = g.distanceConstraints[i];
        if (a.p1 != b.p1 || a.p2 != b.p2 || a.restLength != b.restLength || a.compliance != b.compliance) return false;
    }
    for (size_t i = 0; i < c.bendingConstraints.size(); ++i) {
        const auto &a = c.bendingConstraints[i], &b = g.bendingConstraints[i];
        if (a.p1 != b.p1 || a.p2 != b.p2 || a.p3 != b.p3 || a.p4 != b.p4 || a.restAngle != b.restAngle || a.compliance != b.compliance) return false;
    }
    return c.invMass == g.invMass;
}

// Convergence series. Asserted only for scenes without contact.
static void series(const Scene& sc, bool assertConvergence) {
    const int its[4] = {6, 20, 60, 200};
    RunResult cpu[4], gpu[4];
    double e[4];
    for (int k = 0; k < 4; ++k) {
        cpu[k] = runCpu(sc, its[k]);
        gpu[k] = runGpu(sc, its[k]);
        CLO3D_CHECK(gpu[k].nonFinite == 0);
        for (const Vec3& p : cpu[k].pos) CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
        printCompare(sc, its[k], cpu[k], gpu[k]);
        e[k] = diff(sc, cpu[k], gpu[k]).posRMS;
    }
    const double cpuSpread = diff(sc, cpu[0], cpu[3]).posRMS;
    const bool monotone = e[0] > e[1] && e[1] > e[2] && e[2] > e[3];
    const bool converged = e[3] < cpuSpread;
    const bool endpointDecrease = e[3] < e[0];
    std::printf("SERIES %s pos_rms(6,20,60,200)=%.3e,%.3e,%.3e,%.3e cpu_self_spread(6 vs 200)=%.3e monotone=%d below_cpu_spread=%d -> %s\n",
                sc.name.c_str(), e[0], e[1], e[2], e[3], cpuSpread, monotone, converged,
                !(converged && endpointDecrease) ? "DOES_NOT_CONVERGE_TO_CPU" : monotone ? "CONVERGES_TO_CPU" : "CONVERGES_TO_CPU_NON_MONOTONE");
    // Asserted: the iteration limit (200) agrees with the CPU better than the CPU agrees with itself, and better than at
    // 6 iterations. Strict monotonicity at the intermediate counts is reported, not asserted: in a swinging scene the
    // end-of-run difference also depends on the swing phase reached, which changes with the iteration count (measured:
    // ribbon 20 -> 60 iterations +8%, 2026-11-22).
    if (assertConvergence) CLO3D_CHECK(converged && endpointDecrease && "no-contact scene: GPU must converge toward the CPU solution");
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!createHiddenGPUContext()) {
        std::printf("SKIP: no GPU compute-capable context available in this environment\n");
        destroyGPUContext();
        return 125;
    }
    printEnvironment();

    // Topology identity on the scenes used below.
    CLO3D_CHECK(sameTopology(gridMesh(10, 10, 0.05f)) && sameTopology(gridMesh(2, 16, 0.03f)));
    std::printf("PASS: identical topology, rest values, compliances and inverse masses on both backends\n");

    kernel_distance(0);
    kernel_distance(2);
    kernel_bending();

    {   // 3/4. Connected chain (ribbon 2 x 16, top edge pinned) and small cloth patch (10 x 10, two corners pinned).
        Scene ribbon;
        ribbon.name = "C3_chain_ribbon";
        ribbon.mesh = gridMesh(2, 16, 0.03f);
        ribbon.start = ribbon.mesh.vertices;
        ribbon.pins = {0, 1};
        series(ribbon, true);

        Scene patch;
        patch.name = "C4_cloth_patch";
        patch.mesh = gridMesh(10, 10, 0.05f);
        patch.start = patch.mesh.vertices;
        patch.pins = {0, 9};
        series(patch, true);

        // Repeatability: identical GPU runs bitwise identical; identical CPU runs bitwise identical.
        const RunResult g1 = runGpu(patch, 20), g2 = runGpu(patch, 20);
        const RunResult c1 = runCpu(patch, 20), c2 = runCpu(patch, 20);
        CLO3D_CHECK(std::memcmp(g1.pos.data(), g2.pos.data(), g1.pos.size() * sizeof(Vec3)) == 0 && "GPU must be repeatable");
        CLO3D_CHECK(std::memcmp(c1.pos.data(), c2.pos.data(), c1.pos.size() * sizeof(Vec3)) == 0 && "CPU must be repeatable");
        std::printf("PASS: repeatability (GPU and CPU each bitwise identical over two runs)\n");
    }

    {   // 6. Self-collision: a patch folded over itself (3 mm gap) falling flat. GPU: not implemented.
        Scene fold;
        fold.name = "C6_self_collision_fold";
        fold.mesh = gridMesh(12, 12, 0.01f);
        fold.start = fold.mesh.vertices;
        for (auto& p : fold.start) if (p.x > 0.055f) p = Vec3(0.11f - p.x, 0.003f, p.z);
        fold.gravity = Vec3(0.0f, -9.81f, 0.0f);
        fold.cpuSelfCollision = true;
        fold.particleRadius = 0.004f;
        fold.steps = 20;
        const RunResult cpu = runCpu(fold, 6), gpu = runGpu(fold, 6);
        XPBDClothSolver topo;
        topo.initFromMesh(fold.mesh);
        auto closePairs = [&](const RunResult& r) {
            int n = 0;
            double minSep = 1e9;
            for (uint32_t i = 0; i < r.pos.size(); ++i)
                for (uint32_t j = i + 1; j < r.pos.size(); ++j) {
                    if (topo.structurallyAdjacent.count(XPBDClothSolver::pairKey(i, j))) continue;
                    const double d = glm::length(r.pos[i] - r.pos[j]);
                    minSep = std::min(minSep, d);
                    if (d < 2.0 * fold.particleRadius) ++n;
                }
            return std::pair<int, double>{n, minSep};
        };
        const auto pc = closePairs(cpu), pg = closePairs(gpu);
        std::printf("CASE C6_self_collision_fold it=6 | CPU (self-collision on) non-adjacent pairs closer than 2r=%.0f mm: %d, min separation %.3f mm | "
                    "GPU (self-collision NOT_IMPLEMENTED) pairs: %d, min separation %.3f mm\n",
                    2e3 * fold.particleRadius, pc.first, pc.second * 1e3, pg.first, pg.second * 1e3);
    }

    {   // 7. Static quasi-plane: a 5 m sphere below a falling 10 x 10 patch (sagitta over 0.45 m: 5 mm). The GPU has
        //    no plane primitive; a sphere is its only body.
        Scene plane;
        plane.name = "C7_static_quasi_plane";
        plane.mesh = gridMesh(10, 10, 0.05f);
        plane.start = plane.mesh.vertices;
        plane.sphere = {true, Vec3(0.225f, -5.03f, 0.225f), 5.0f, Vec3(0.0f), 0.005f};
        plane.steps = 60;
        series(plane, false);
    }

    {   // 8. Moving body: a 0.12 m sphere rising at 0.5 m/s into a patch pinned at its four corners.
        Scene moving;
        moving.name = "C8_moving_sphere";
        moving.mesh = gridMesh(10, 10, 0.05f);
        moving.start = moving.mesh.vertices;
        moving.pins = {0, 9, 90, 99};
        moving.sphere = {true, Vec3(0.225f, -0.20f, 0.225f), 0.12f, Vec3(0.0f, 0.5f, 0.0f), 0.005f};
        moving.steps = 30;
        series(moving, false);
        const RunResult g1 = runGpu(moving, 20), g2 = runGpu(moving, 20);
        CLO3D_CHECK(std::memcmp(g1.pos.data(), g2.pos.data(), g1.pos.size() * sizeof(Vec3)) == 0 && "GPU contact scene must be repeatable");
        std::printf("PASS: GPU contact-scene repeatability (bitwise)\n");
    }

    // 9/10. Friction and seams: the GPU solver has no friction (the sphere projection is purely normal) and does not
    // dispatch sewing constraints, so there is nothing to compare numerically.
    std::printf("CASE C9_friction GPU=NOT_IMPLEMENTED (xpbd_body_collision.comp projects along the normal only; CPU friction lives in "
                "DeformableBodyCollider, used through GarmentSimulation's substep hook)\n");
    std::printf("CASE C10_seams GPU=NOT_IMPLEMENTED (no sewing-constraint buffer or shader; CPU solveSewing)\n");

    destroyGPUContext();
    std::printf("ALL GPU/CPU FEATURE PARITY CHECKS PASSED\n");
    return 0;
}
