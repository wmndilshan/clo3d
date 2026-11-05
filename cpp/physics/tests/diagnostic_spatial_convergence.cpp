// ============================================================================
// PHASE 6 (spatial convergence forensic audit) - DIAGNOSTIC STUDY HARNESS
//
// NOT a CTest. Does NOT modify any production solver code. Emits one JSON
// object per line on stdout; the orchestration script
// (audit/phase6_spatial_convergence/run_study.py) assembles them into
// deterministic artifacts.
//
// Modes (key=value CLI):
//   mode=meshstats            pure-geometry / pure-discretization tables (no
//                             time stepping): mass, alpha, energy consistency,
//                             FD-gradient accuracy, float-vs-double dihedral.
//   mode=run bench=cant|tens backend=cpu|gpu nx=.. nz=.. iters=.. sub=..
//            [wmode=0|1 omega=..] [nobend=1] [maxframes=..]
//                             one time-stepped case, iteration-converged
//                             settling, one JSON line.
//
// Access to GPUXPBDClothSolver private SSBO handles is used ONLY to scale
// velocities on the GPU (velocity damping for static settling, which the
// public GPU API lacks). Built with -fno-access-control for this target only.
// ============================================================================
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include "../FabricCalibrationBenchmarks.h"
#include "../GPUXPBDClothSolver.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>
#include <chrono>

#ifndef CLO3D_SHADER_DIR
#error "CLO3D_SHADER_DIR must be defined by CMake"
#endif

using namespace clo3d;
using json = nlohmann::json;

static const double PI = 3.14159265358979323846;

// ----------------------------------------------------------------------------
// Physical benchmark definitions (identical for every resolution)
// ----------------------------------------------------------------------------
struct Mat { double rho = 0.225, K = 650.0, B = 5e-3; };
struct Dom { double L = 0.30, W = 0.075; };   // same physical domain for all resolutions

static GarmentMesh makeMesh(const Dom& d, int nx, int nz) {
    SpecimenGeometry g;
    g.length_m = (float)d.L; g.width_m = (float)d.W;
    g.lengthSegments = nx; g.widthSegments = nz;
    return FabricCalibrationRunner::createRectangularSpecimenMesh(g);
}

// ----------------------------------------------------------------------------
// Double-precision analytical references
// ----------------------------------------------------------------------------
// Inextensible Euler-Bernoulli cantilever under uniform gravity load, exact
// large-deflection (elastica) solution by shooting:  B th'' = -q (L-s) cos(th),
// th(0)=0, th'(L)=0. q = rho*g per unit width, B per unit width.
struct Elastica { double tipDrop, tipX, tipAngle; };
static Elastica elastica(double L, double q, double B) {
    auto integ = [&](double k0, Elastica* out) {
        const int N = 20000; const double ds = L / N;
        double th = 0, k = k0, x = 0, y = 0;
        auto f = [&](double s, const double* u, double* du) {
            du[0] = u[1]; du[1] = -(q / B) * (L - s) * std::cos(u[0]);
            du[2] = std::cos(u[0]); du[3] = std::sin(u[0]);
        };
        double u[4] = {th, k, x, y};
        for (int i = 0; i < N; ++i) {
            double s = i * ds, k1[4], k2[4], k3[4], k4[4], t[4];
            f(s, u, k1);
            for (int j = 0; j < 4; ++j) t[j] = u[j] + 0.5 * ds * k1[j];
            f(s + 0.5 * ds, t, k2);
            for (int j = 0; j < 4; ++j) t[j] = u[j] + 0.5 * ds * k2[j];
            f(s + 0.5 * ds, t, k3);
            for (int j = 0; j < 4; ++j) t[j] = u[j] + ds * k3[j];
            f(s + ds, t, k4);
            for (int j = 0; j < 4; ++j) u[j] += ds / 6.0 * (k1[j] + 2 * k2[j] + 2 * k3[j] + k4[j]);
        }
        if (out) { out->tipAngle = u[0]; out->tipX = u[2]; out->tipDrop = u[3]; }
        return u[1];  // th'(L)
    };
    double lo = 0.0, hi = q * L * L / (2.0 * B);
    for (int it = 0; it < 100; ++it) {
        double mid = 0.5 * (lo + hi);
        if (integ(mid, nullptr) < 0.0) lo = mid; else hi = mid;
    }
    Elastica e; integ(0.5 * (lo + hi), &e);
    return e;
}
// Effective bending rigidity that reproduces a measured tip drop (inverse problem)
static double effectiveB(double L, double q, double tipDrop, double Bguess) {
    double lo = std::log(Bguess * 1e-2), hi = std::log(Bguess * 1e2);
    for (int it = 0; it < 60; ++it) {
        double mid = 0.5 * (lo + hi);
        double d = elastica(L, q, std::exp(mid)).tipDrop;
        if (!(d == d)) { hi = mid; continue; }
        if (d > tipDrop) lo = mid; else hi = mid;  // drop decreases with B
    }
    return std::exp(0.5 * (lo + hi));
}

// ----------------------------------------------------------------------------
// Double-precision dihedral (same sign/normal convention as production code)
// ----------------------------------------------------------------------------
using D3 = std::array<double, 3>;
static D3 sub(const D3& a, const D3& b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
static D3 crs(const D3& a, const D3& b) { return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]}; }
static double dot(const D3& a, const D3& b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
static double nrm(const D3& a) { return std::sqrt(dot(a, a)); }
static double dihedralD(const D3& p1, const D3& p2, const D3& p3, const D3& p4) {
    D3 e = sub(p2, p1);
    D3 n1 = crs(sub(p2, p1), sub(p3, p1));
    D3 n2 = crs(sub(p4, p1), sub(p2, p1));
    double a = nrm(n1), b = nrm(n2);
    if (a < 1e-15 || b < 1e-15) return 0;
    for (int i = 0; i < 3; ++i) { n1[i] /= a; n2[i] /= b; }
    double d = std::max(-1.0, std::min(1.0, dot(n1, n2)));
    // atan2 form: numerically exact near 0 (reference; production uses acos)
    D3 c = crs(n1, n2);
    double s = dot(c, e) / nrm(e);
    return std::atan2(s, d);
}
static D3 toD(const Vec3& v) { return {v.x, v.y, v.z}; }

// ----------------------------------------------------------------------------
// Solver abstraction (CPU XPBD / GPU XPBD) for time-stepped cases
// ----------------------------------------------------------------------------
struct Runner {
    bool gpu = false;
    XPBDClothSolver cpu;
    std::unique_ptr<GPUXPBDClothSolver> g;
    std::string err;

    XPBDClothSolver::OrthotropicMaterialInput mat(const Mat& m) const {
        XPBDClothSolver::OrthotropicMaterialInput o;
        o.density_kg_m2 = (float)m.rho;
        o.stretch_warp_N_m = o.stretch_weft_N_m = o.shear_stiffness_N_m = (float)m.K;
        o.bending_warp_Nm = o.bending_weft_Nm = (float)m.B;
        return o;
    }
    bool init(bool useGpu, const GarmentMesh& mesh, const Mat& m, int sub, int iters, Vec3 gravity, bool nobend) {
        gpu = useGpu;
        if (!gpu) {
            cpu.initFromOrthotropicPhysicalProperties(mesh, mat(m));
            cpu.selfCollisionEnabled = false;
            cpu.gravity = gravity; cpu.substeps = sub; cpu.iterationsPerSubstep = iters;
            if (nobend) cpu.bendingConstraints.clear();
            if (noFloor) {   // A/B harness: recompute lumped mass WITHOUT the production 1e-6 kg floor
                std::vector<double> vm(mesh.vertices.size(), 0.0);
                for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
                    Vec3 a = mesh.vertices[mesh.indices[i]], b = mesh.vertices[mesh.indices[i+1]], c = mesh.vertices[mesh.indices[i+2]];
                    double A = 0.5 * glm::length(glm::cross(b - a, c - a));
                    for (int q = 0; q < 3; ++q) vm[mesh.indices[i+q]] += m.rho * A / 3.0;
                }
                for (size_t i = 0; i < vm.size(); ++i) cpu.invMass[i] = (float)(1.0 / vm[i]);
            }
            if (noFilter) {  // A/B harness: rebuild bending constraints WITHOUT the 2 mm altitude filter (same compliance formula)
                cpu.bendingConstraints.clear();
                std::map<std::pair<uint32_t,uint32_t>, std::vector<uint32_t>> em;
                for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) for (int q = 0; q < 3; ++q) {
                    uint32_t a = mesh.indices[i+q], b = mesh.indices[i+(q+1)%3], o = mesh.indices[i+(q+2)%3];
                    em[{std::min(a,b), std::max(a,b)}].push_back(o); }
                for (auto& kv : em) if (kv.second.size() == 2) {
                    uint32_t a = kv.first.first, b = kv.first.second;
                    Vec3 e = mesh.vertices[b] - mesh.vertices[a]; float eL = glm::length(e);
                    float a1 = glm::length(glm::cross(e, mesh.vertices[kv.second[0]] - mesh.vertices[a])) / eL;
                    float a2 = glm::length(glm::cross(mesh.vertices[kv.second[1]] - mesh.vertices[a], e)) / eL;
                    float rest = XPBDConstraintSolver::dihedralAngle(mesh.vertices[a], mesh.vertices[b], mesh.vertices[kv.second[0]], mesh.vertices[kv.second[1]]);
                    float comp = (a1 + a2) / (2.0f * (float)m.B * eL);   // identical to production formula (isotropic B)
                    cpu.bendingConstraints.push_back({a, b, kv.second[0], kv.second[1], rest, comp, 0.0f});
                }
            }
            return true;
        }
        g = std::make_unique<GPUXPBDClothSolver>();
        if (!g->initFromOrthotropicPhysicalProperties(mesh, mat(m), Vec2(1, 0), shaderRoot + "/cloth")) {
            err = g->lastError(); return false;
        }
        g->gravity = gravity; g->substeps = sub; g->iterationsPerSubstep = iters;
        return true;
    }
    void pin(uint32_t i) { if (gpu) g->pin(i); else cpu.pin(i); }
    // CPU emulation of the GPU Jacobi scheme built from the PRODUCTION per-constraint
    // functions. emul: 0 = normal Gauss-Seidel, 1 = "gpu_like" (positions averaged
    // by touch-count, multiplier gets full delta-lambda, exactly as the shaders do),
    // 2 = "consistent" (multiplier increment scaled by the fraction of the correction
    // actually applied), 3 = direct-sum with relaxation omega.
    int emul = 0; float emulOmega = 1.0f; bool noFloor = false, noFilter = false;
    std::string shaderRoot = CLO3D_SHADER_DIR; GLuint valenceSSBO = 0;
    // ---- Task D scratch prototype: coloured Gauss-Seidel on the GPU (harness only; production untouched) ----
    bool colored = false; ComputeShaderProgram cDist, cBend; GLuint ssboColor = 0;
    std::vector<uint32_t> dOff, dCnt, bOff, bCnt; bool colorValid = true; size_t colorBytes = 0;
    template <class Get> static void colorPhase(size_t n, const std::vector<float>& invMass, Get get, std::vector<uint32_t>& order,
                                                 std::vector<uint32_t>& off, std::vector<uint32_t>& cnt, bool& valid) {
        std::vector<uint64_t> mask(invMass.size(), 0ull); std::vector<int> color(n, -1); int nc = 0;
        for (size_t k = 0; k < n; ++k) {
            uint32_t v[4]; int nv = get(k, v); uint64_t used = 0;
            for (int q = 0; q < nv; ++q) if (invMass[v[q]] > 0.0f) used |= mask[v[q]];   // conflicts only through FREE vertices
            int c = 0; while (c < 63 && ((used >> c) & 1ull)) ++c;
            if (c >= 63) { valid = false; c = 62; }
            color[k] = c; nc = std::max(nc, c + 1);
            for (int q = 0; q < nv; ++q) if (invMass[v[q]] > 0.0f) mask[v[q]] |= (1ull << c);
        }
        off.assign(nc, 0); cnt.assign(nc, 0);
        for (size_t k = 0; k < n; ++k) ++cnt[color[k]];
        uint32_t acc = (uint32_t)order.size(); for (int c = 0; c < nc; ++c) { off[c] = acc; acc += cnt[c]; }
        order.resize(order.size() + n); std::vector<uint32_t> fill(nc, 0);
        for (size_t k = 0; k < n; ++k) order[off[color[k]] + fill[color[k]]++] = (uint32_t)k;
        // validity: no free vertex appears twice within one colour
        for (int c = 0; c < nc; ++c) { std::set<uint32_t> seen;
            for (uint32_t q = 0; q < cnt[c]; ++q) { uint32_t v[4]; int nv = get(order[off[c] + q], v);
                for (int t = 0; t < nv; ++t) if (invMass[v[t]] > 0.0f && !seen.insert(v[t]).second) valid = false; } }
    }
    bool setupColored(const std::string& dir) {
        if (!cDist.loadFromFile(dir + "/cloth/xpbd_color_distance.comp")) { std::fprintf(stderr, "coloured distance shader: %s\n", cDist.lastError().c_str()); return false; }
        if (!cBend.loadFromFile(dir + "/cloth/xpbd_color_bending.comp")) { std::fprintf(stderr, "coloured bending shader: %s\n", cBend.lastError().c_str()); return false; }
        std::vector<uint32_t> order;
        colorPhase(g->distanceConstraints.size(), g->invMass, [&](size_t k, uint32_t* v) { v[0] = g->distanceConstraints[k].p1; v[1] = g->distanceConstraints[k].p2; return 2; }, order, dOff, dCnt, colorValid);
        colorPhase(g->bendingConstraints.size(), g->invMass, [&](size_t k, uint32_t* v) { auto& c = g->bendingConstraints[k]; v[0] = c.p1; v[1] = c.p2; v[2] = c.p3; v[3] = c.p4; return 4; }, order, bOff, bCnt, colorValid);
        colorBytes = std::max<size_t>(order.size(), 1) * sizeof(uint32_t);
        glGenBuffers(1, &ssboColor); glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssboColor);
        glBufferData(GL_SHADER_STORAGE_BUFFER, colorBytes, order.empty() ? nullptr : order.data(), GL_STATIC_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 15, ssboColor);
        colored = true; return true;
    }
    void coloredStep(float dt) {
        float h = dt / (float)g->substeps; unsigned n = (unsigned)g->positions.size();
        g->bindBuffers(); glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 15, ssboColor);
        for (int sIdx = 0; sIdx < g->substeps; ++sIdx) {
            g->resetMultipliers();
            g->m_predictShader.use(); g->m_predictShader.setUniformFloat("uSubstepDt", h);
            g->m_predictShader.setUniformVec3("uGravity", g->gravity.x, g->gravity.y, g->gravity.z);
            g->m_predictShader.setUniformUint("uParticleCount", n); g->m_predictShader.dispatch(n);
            glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
            for (int it = 0; it < g->iterationsPerSubstep; ++it) {
                cDist.use(); cDist.setUniformFloat("uSubstepDt", h);
                for (size_t c = 0; c < dCnt.size(); ++c) { cDist.setUniformUint("uColorOffset", dOff[c]); cDist.setUniformUint("uColorCount", dCnt[c]); cDist.dispatch(dCnt[c]); glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT); }
                cBend.use(); cBend.setUniformFloat("uSubstepDt", h);
                for (size_t c = 0; c < bCnt.size(); ++c) { cBend.setUniformUint("uColorOffset", bOff[c]); cBend.setUniformUint("uColorCount", bCnt[c]); cBend.dispatch(bCnt[c]); glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT); }
            }
            g->m_integrateShader.use(); g->m_integrateShader.setUniformFloat("uSubstepDt", h);
            g->m_integrateShader.setUniformUint("uParticleCount", n); g->m_integrateShader.dispatch(n);
            glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        }
        glMemoryBarrier(GL_ALL_BARRIER_BITS);
    }
    // emul modes: 1 gpu_like, 2 lambda-fraction-consistent (per-vertex avg), 3 uniform r=omega on BOTH,
    // 4 r_j = 1/max valence of its unpinned vertices on BOTH, 5 r_j = 1/mean valence on BOTH,
    // 6 r=omega on POSITIONS ONLY (current GPU mode 0 with omega<1).
    double lamConsistency = 0;   // sum|applied displacement| / sum|multiplier-implied displacement| over last substep (1 = consistent)
    void emulStep(float dt) {
        auto& s = cpu; float h = dt / (float)s.substeps; size_t n = s.positions.size();
        std::vector<int> val(n, 0);
        for (auto& c : s.distanceConstraints) for (uint32_t v : {c.p1, c.p2}) if (s.invMass[v] > 0) val[v]++;
        for (auto& c : s.bendingConstraints) for (uint32_t v : {c.p1, c.p2, c.p3, c.p4}) if (s.invMass[v] > 0) val[v]++;
        auto rOf = [&](std::initializer_list<uint32_t> vs) -> float {
            if (emul == 3 || emul == 6) return emulOmega;
            if (emul != 4 && emul != 5) return 1.0f;
            double mx = 1, sum = 0; int m = 0;
            for (uint32_t v : vs) if (s.invMass[v] > 0) { mx = std::max<double>(mx, val[v]); sum += val[v]; ++m; }
            return (float)(emulOmega * (emul == 4 ? 1.0 / mx : (m ? m / sum : 1.0)));   // omega = uniform scale c on the valence rule (c=1: shipped rule)
        };
        std::vector<float> rD(s.distanceConstraints.size()), rB(s.bendingConstraints.size());
        for (size_t k = 0; k < rD.size(); ++k) rD[k] = rOf({s.distanceConstraints[k].p1, s.distanceConstraints[k].p2});
        for (size_t k = 0; k < rB.size(); ++k) { auto& c = s.bendingConstraints[k]; rB[k] = rOf({c.p1, c.p2, c.p3, c.p4}); }
        bool avg = (emul == 1 || emul == 2);
        for (int sIdx = 0; sIdx < s.substeps; ++sIdx) {
            for (size_t i = 0; i < n; ++i) {
                s.prevPositions[i] = s.positions[i];
                if (s.invMass[i] <= 0.0f) continue;
                s.velocities[i] += s.gravity * h; s.positions[i] += s.velocities[i] * h;
            }
            for (auto& c : s.distanceConstraints) c.lambda = 0; for (auto& c : s.bendingConstraints) c.lambda = 0;
            std::vector<Vec3> acc(n), applied(n), implied(n); std::vector<int> cnt(n);
            std::vector<float> dL(s.distanceConstraints.size()), dB(s.bendingConstraints.size());
            for (int it = 0; it < s.iterationsPerSubstep; ++it) {
                std::fill(acc.begin(), acc.end(), Vec3(0.0f)); std::fill(cnt.begin(), cnt.end(), 0);
                std::vector<Vec3> raw(n, Vec3(0.0f));   // sum of raw (r=1) corrections, i.e. what the full multiplier implies
                for (size_t k = 0; k < s.distanceConstraints.size(); ++k) {
                    auto c = s.distanceConstraints[k]; uint32_t id[2] = {c.p1, c.p2};
                    static thread_local std::vector<Vec3> P; static thread_local std::vector<float> W;
                    P.assign({s.positions[id[0]], s.positions[id[1]]}); W.assign({s.invMass[id[0]], s.invMass[id[1]]});
                    XPBDDistanceConstraintData l = c; l.p1 = 0; l.p2 = 1;
                    float l0 = l.lambda; XPBDConstraintSolver::solveDistance(l, P, W, h, &s.warpTensileCurve, &s.weftTensileCurve);
                    dL[k] = l.lambda - l0;
                    for (int q = 0; q < 2; ++q) if (W[q] > 0.0f) { Vec3 d = P[q] - s.positions[id[q]];
                        acc[id[q]] += (emul == 6 ? d : d * rD[k]); raw[id[q]] += d; cnt[id[q]]++; }
                }
                for (size_t k = 0; k < s.bendingConstraints.size(); ++k) {
                    auto c = s.bendingConstraints[k]; uint32_t id[4] = {c.p1, c.p2, c.p3, c.p4};
                    static thread_local std::vector<Vec3> P; static thread_local std::vector<float> W;
                    P.resize(4); W.resize(4);
                    for (int q = 0; q < 4; ++q) { P[q] = s.positions[id[q]]; W[q] = s.invMass[id[q]]; }
                    XPBDBendingConstraintData l = c; l.p1 = 0; l.p2 = 1; l.p3 = 2; l.p4 = 3;
                    float l0 = l.lambda; XPBDConstraintSolver::solveBending(l, P, W, h);
                    dB[k] = l.lambda - l0;
                    for (int q = 0; q < 4; ++q) if (W[q] > 0.0f) { Vec3 d = P[q] - s.positions[id[q]];
                        acc[id[q]] += (emul == 6 ? d : d * rB[k]); raw[id[q]] += d; cnt[id[q]]++; }
                }
                for (size_t k = 0; k < s.distanceConstraints.size(); ++k) {
                    auto& c = s.distanceConstraints[k]; float f = 1.0f;
                    if (emul == 2) { double sum = 0; int m = 0; for (uint32_t v : {c.p1, c.p2}) if (s.invMass[v] > 0 && cnt[v] > 0) { sum += 1.0 / cnt[v]; ++m; } f = m ? (float)(sum / m) : 1.0f; }
                    else if (emul >= 3 && emul <= 5) f = rD[k];
                    c.lambda += f * dL[k];
                }
                for (size_t k = 0; k < s.bendingConstraints.size(); ++k) {
                    auto& c = s.bendingConstraints[k]; float f = 1.0f;
                    if (emul == 2) { double sum = 0; int m = 0; for (uint32_t v : {c.p1, c.p2, c.p3, c.p4}) if (s.invMass[v] > 0 && cnt[v] > 0) { sum += 1.0 / cnt[v]; ++m; } f = m ? (float)(sum / m) : 1.0f; }
                    else if (emul >= 3 && emul <= 5) f = rB[k];
                    c.lambda += f * dB[k];
                }
                for (size_t i = 0; i < n; ++i) if (s.invMass[i] > 0 && cnt[i] > 0) {
                    Vec3 d = avg ? acc[i] / (float)cnt[i] : (emul == 6 ? acc[i] * emulOmega : acc[i]);   // mode 6: omega on positions only
                    s.positions[i] += d; applied[i] += d;
                    // what the multipliers claim was applied: full raw for gpu_like(1)/pos-only(6); r-scaled for 3,4,5 (== applied); frac for 2
                    implied[i] += (emul == 1 || emul == 6) ? raw[i] : (emul == 2 ? acc[i] : d);
                }
            }
            double sa = 0, si = 0; for (size_t i = 0; i < n; ++i) { sa += glm::length(applied[i]); si += glm::length(implied[i]); }
            lamConsistency = si > 0 ? sa / si : 1.0;
            for (size_t i = 0; i < n; ++i) if (s.invMass[i] > 0) s.velocities[i] = (s.positions[i] - s.prevPositions[i]) / h;
        }
    }
    void step(float dt) { if (gpu) { if (colored) coloredStep(dt); else g->step(dt); } else if (emul) emulStep(dt); else cpu.step(dt); }
    void damp(float f) {
        if (!gpu) { for (auto& v : cpu.velocities) v *= f; return; }
        size_t n = g->positions.size();
        std::vector<Vec4> v(n);
        glMemoryBarrier(GL_ALL_BARRIER_BITS);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, g->m_ssboVelocities);
        glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(Vec4), v.data());
        for (auto& x : v) { x.x *= f; x.y *= f; x.z *= f; }
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(Vec4), v.data());
    }
    const std::vector<Vec3>& P() { if (gpu) g->readback(); return gpu ? g->positions : cpu.positions; }
    const std::vector<XPBDDistanceConstraintData>& dc() const { return gpu ? g->distanceConstraints : cpu.distanceConstraints; }
    const std::vector<XPBDBendingConstraintData>& bc() const { return gpu ? g->bendingConstraints : cpu.bendingConstraints; }
};

// ----------------------------------------------------------------------------
// Time-stepped case
// ----------------------------------------------------------------------------
static json runCase(const std::map<std::string, std::string>& a) {
    auto gs = [&](const char* k, const char* d) { auto it = a.find(k); return it == a.end() ? std::string(d) : it->second; };
    std::string bench = gs("bench", "cant"), backend = gs("backend", "cpu");
    int nx = std::stoi(gs("nx", "16")), nz = std::stoi(gs("nz", "0"));
    int iters = std::stoi(gs("iters", "40")), sub = std::stoi(gs("sub", "4"));
    int maxFrames = std::stoi(gs("maxframes", "600")), minFrames = std::stoi(gs("minframes", "60"));
    bool nobend = gs("nobend", "0") == "1";
    double damping = std::stod(gs("damping", "0.8"));
    double settleTol = std::stod(gs("tol", "5e-7"));
    Mat m;
    if (a.count("B")) m.B = std::stod(a.at("B"));
    if (a.count("K")) m.K = std::stod(a.at("K"));
    Dom d;
    if (bench == "tens") { d.L = 0.5; d.W = 0.125; if (a.count("K") == 0) m.K = 50.0; }
    if (a.count("L")) d.L = std::stod(a.at("L"));
    if (a.count("W")) d.W = std::stod(a.at("W"));
    if (nz <= 0) nz = std::max(1, (int)std::lround(nx * d.W / d.L));   // square cells
    bool useGpu = backend == "gpu";

    GLFWwindow* win = nullptr;
    if (useGpu) {
        if (!glfwInit()) return {{"error", "glfwInit"}};
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        win = glfwCreateWindow(64, 64, "spatial", nullptr, nullptr);
        if (!win) return {{"error", "no GL context"}};
        glfwMakeContextCurrent(win);
        if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress) || !GLAD_GL_compute_shader_available)
            return {{"error", "no compute"}};
    }

    GarmentMesh mesh = makeMesh(d, nx, nz);
    Vec3 grav = bench == "tens" ? Vec3(9.81f, 0, 0) : Vec3(0, -9.81f, 0);
    Runner r; if (a.count("shaderdir")) r.shaderRoot = a.at("shaderdir");
    r.noFloor = gs("nofloor","0")=="1"; r.noFilter = gs("nofilter","0")=="1";
    if (!r.init(useGpu, mesh, m, sub, iters, grav, nobend)) return {{"error", r.err}};
    r.emul = std::stoi(gs("emul", "0")); r.emulOmega = std::stof(gs("omega", "1.0"));
    if (useGpu) {
        r.g->setJacobiWeighting((uint32_t)std::stoi(gs("wmode", "1")), std::stof(gs("omega", "1.0")));
    }
    int nxv = nx + 1, nzv = nz + 1;
    int clampCols = 2;
    for (int iz = 0; iz < nzv; ++iz)
        for (int ix = 0; ix < clampCols; ++ix) r.pin((uint32_t)(iz * nxv + ix));
    if (useGpu && gs("colored", "0") == "1") {
        if (!r.setupColored(gs("cdir", "D:/clo3d/audit/phase6_gpu_fix/colored_gs_shaders"))) return {{"error", "coloured shader load"}};
    }
    GLuint statsSSBO = 0;   // Task A: saturation instrumentation (needs the instrumented scratch shaders; binding 15)
    if (useGpu && gs("stats", "0") == "1") {
        uint32_t zero[4] = {0, 0, 0, 0};
        glGenBuffers(1, &statsSSBO); glBindBuffer(GL_SHADER_STORAGE_BUFFER, statsSSBO);
        glBufferData(GL_SHADER_STORAGE_BUFFER, sizeof(zero), zero, GL_DYNAMIC_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 15, statsSSBO);
    }
    if (useGpu && gs("valence", "0") == "1") {   // scratch prototype: static per-vertex count of free-vertex constraint touches
        std::vector<uint32_t> val(r.g->positions.size(), 0);
        for (auto& c : r.g->distanceConstraints) for (uint32_t v : {c.p1, c.p2}) if (r.g->invMass[v] > 0) val[v]++;
        for (auto& c : r.g->bendingConstraints) for (uint32_t v : {c.p1, c.p2, c.p3, c.p4}) if (r.g->invMass[v] > 0) val[v]++;
        glGenBuffers(1, &r.valenceSSBO); glBindBuffer(GL_SHADER_STORAGE_BUFFER, r.valenceSSBO);
        glBufferData(GL_SHADER_STORAGE_BUFFER, val.size() * sizeof(uint32_t), val.data(), GL_STATIC_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 14, r.valenceSSBO);
    }

    const float dt = 1.0f / 60.0f;
    auto tipMetric = [&](double* tx, double* ty) {
        const auto& P = r.P();
        double sx = 0, sy = 0;
        for (int iz = 0; iz < nzv; ++iz) { const Vec3& p = P[iz * nxv + nx]; sx += p.x; sy += p.y; }
        *tx = sx / nzv; *ty = sy / nzv;
    };
    auto t0 = std::chrono::high_resolution_clock::now();
    int frames = 0; bool converged = false; double prevMetric = 1e30, lastDelta = 1e30;
    for (frames = 1; frames <= maxFrames; ++frames) {
        r.step(dt);
        r.damp((float)damping);
        if (frames % 10 == 0 && frames >= minFrames) {
            double tx, ty; tipMetric(&tx, &ty);
            double metric = bench == "tens" ? tx : ty;
            lastDelta = std::fabs(metric - prevMetric);
            if (lastDelta < settleTol) { converged = true; break; }
            prevMetric = metric;
        }
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    const auto& P = r.P();
    // Gauss-Seidel CPU twin (same mesh/material/pins/schedule) for position-error metrics
    double posRms = -1, posMax = -1;
    if (gs("reftwin", "0") == "1") {
        Runner t; t.noFloor = r.noFloor; t.noFilter = r.noFilter;
        t.init(false, mesh, m, sub, iters, grav, nobend);
        for (int iz = 0; iz < nzv; ++iz) for (int ix = 0; ix < clampCols; ++ix) t.pin((uint32_t)(iz * nxv + ix));
        double prevT = 1e30;
        for (int f = 1; f <= maxFrames; ++f) {
            t.step(dt); t.damp((float)damping);
            if (f % 10 == 0 && f >= minFrames) {
                const auto& Q = t.P(); double sx = 0, sy = 0;
                for (int iz = 0; iz < nzv; ++iz) { sx += Q[iz * nxv + nx].x; sy += Q[iz * nxv + nx].y; }
                double mt = bench == "tens" ? sx / nzv : sy / nzv;
                if (std::fabs(mt - prevT) < settleTol) break; prevT = mt;
            }
        }
        const auto& Q = t.P(); double s2 = 0; posMax = 0;
        for (size_t i = 0; i < P.size(); ++i) { double e = glm::length(P[i] - Q[i]); s2 += e * e; posMax = std::max(posMax, e); }
        posRms = std::sqrt(s2 / P.size());
    }
    double tx, ty; tipMetric(&tx, &ty);

    // Mass statistics from the solver actually used
    const std::vector<float>& invM = r.gpu ? r.g->invMass : r.cpu.invMass;
    double totMass = 0;
    for (size_t i = 0; i < invM.size(); ++i) {
        int ix = (int)(i % nxv);
        if (ix < clampCols) continue;   // pinned: excluded from free mass
        totMass += 1.0 / invM[i];
    }
    // Residuals
    double maxDist = 0;
    for (const auto& c : r.dc()) maxDist = std::max(maxDist, (double)std::fabs(glm::length(P[c.p1] - P[c.p2]) - c.restLength));
    double maxBendRes = 0;
    for (const auto& c : r.bc()) {
        double th = dihedralD(toD(P[c.p1]), toD(P[c.p2]), toD(P[c.p3]), toD(P[c.p4]));
        maxBendRes = std::max(maxBendRes, std::fabs(th - c.restAngle));
    }
    double maxDisp = 0;
    for (size_t i = 0; i < P.size(); ++i) maxDisp = std::max(maxDisp, (double)glm::length(P[i] - mesh.vertices[i]));

    json j;
    j["bench"] = bench; j["backend"] = backend; j["nx"] = nx; j["nz"] = nz;
    j["dx"] = d.L / nx; j["dz"] = d.W / nz;
    j["L"] = d.L; j["W"] = d.W; j["rho"] = m.rho; j["K"] = m.K; j["B"] = m.B;
    j["substeps"] = sub; j["iters"] = iters; j["damping"] = damping;
    j["vertices"] = mesh.vertices.size(); j["triangles"] = mesh.indices.size() / 3;
    j["distance_constraints"] = r.dc().size(); j["bending_constraints"] = r.bc().size();
    j["frames"] = std::min(frames, maxFrames); j["settled"] = converged; j["last_delta_10f"] = lastDelta;
    j["free_mass_kg"] = totMass; j["tipX"] = tx; j["tipY"] = ty; j["maxDisp"] = maxDisp;
    j["maxDistErr"] = maxDist; j["maxBendRes_rad"] = maxBendRes;
    j["runtime_ms"] = std::chrono::duration<double, std::milli>(t1 - t0).count();
    { size_t nf = 0; for (auto& q : P) if (!std::isfinite(q.x) || !std::isfinite(q.y) || !std::isfinite(q.z)) ++nf; j["nonfinite_positions"] = nf; }
    if (statsSSBO) {
        uint32_t st[4] = {0, 0, 0, 0}; glMemoryBarrier(GL_ALL_BARRIER_BITS);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, statsSSBO); glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, sizeof(st), st);
        j["stat_clamp_events"] = st[0]; j["stat_max_delta_quanta"] = st[1]; j["stat_max_accum_quanta"] = st[2];
    }
    if (useGpu) {
        size_t nP = r.g->positions.size();
        j["colored"] = r.colored;
        if (r.colored) { j["n_colors_distance"] = r.dCnt.size(); j["n_colors_bending"] = r.bCnt.size(); j["coloring_valid"] = r.colorValid;
                         j["dispatches_per_iteration"] = r.dCnt.size() + r.bCnt.size(); j["aux_buffer_bytes"] = r.colorBytes;
                         size_t mx = 0; for (auto c : r.dCnt) mx = std::max<size_t>(mx, c); for (auto c : r.bCnt) mx = std::max<size_t>(mx, c); j["largest_color_size"] = mx; }
        else { j["dispatches_per_iteration"] = (r.g->distanceConstraints.empty() ? 0 : 1) + (r.g->bendingConstraints.empty() ? 0 : 1) + 1;   // distance + bending + apply
               j["aux_buffer_bytes"] = nP * 3 * 4 + nP * 4 + nP * 4; /* correction accum + count + valence */ }
    }
    j["pos_rms_vs_gs"] = posRms; j["pos_max_vs_gs"] = posMax; j["lambda_consistency"] = (r.emul == 0 || useGpu) ? -1.0 : r.lamConsistency;
    j["nofloor"] = r.noFloor; j["nofilter"] = r.noFilter; j["nobend"] = nobend; j["emul"] = r.emul; j["emul_omega"] = r.emulOmega;
    if (useGpu) { j["wmode"] = std::stoi(gs("wmode", "1")); j["omega"] = std::stod(gs("omega", "1.0"));
                  j["gpu"] = reinterpret_cast<const char*>(glGetString(GL_RENDERER)); }

    if (bench == "cant") {
        double dx = d.L / nx;
        double Leff = d.L - (clampCols - 1) * dx;
        double q = m.rho * 9.81;
        Elastica e = elastica(Leff, q, m.B);
        double drop = -ty;
        j["Leff"] = Leff; j["ref_tipDrop_nominalB"] = e.tipDrop; j["ref_tipX_nominalB"] = e.tipX + (clampCols - 1) * dx;
        j["tipDrop"] = drop; j["tipDrop_relerr"] = (drop - e.tipDrop) / e.tipDrop;
        j["B_eff"] = effectiveB(Leff, q, drop, m.B); j["B_eff_over_B"] = j["B_eff"].get<double>() / m.B;
        j["linear_ref_tipDrop"] = q * std::pow(Leff, 4) / (8 * m.B);
    } else {
        double dx = d.L / nx;
        double q = m.rho * 9.81;
        double Ku = m.K;
        // continuum 1D bar: u(L)=q L^2/(2K); local modulus from central-row strain at mid-length
        double uTip = tx - d.L;
        j["tipDisp"] = uTip; j["ref_tipDisp_K"] = q * d.L * d.L / (2 * Ku);
        j["Keff_global_over_K"] = j["ref_tipDisp_K"].get<double>() / uTip;
        // local strain on the central row between columns nx*0.4 .. nx*0.6
        int i0 = (int)std::lround(nx * 0.4), i1 = (int)std::lround(nx * 0.6);
        int izc = nz / 2;
        double xa = P[izc * nxv + i0].x, xb = P[izc * nxv + i1].x;
        double eps = ((xb - xa) - (i1 - i0) * dx) / ((i1 - i0) * dx);
        double xm = 0.5 * (i0 + i1) * dx;
        double T = q * (d.L - xm);
        j["local_strain_mid"] = eps; j["Keff_local_over_K"] = eps > 0 ? T / eps / Ku : 0.0;
    }
    if (win) glfwDestroyWindow(win);
    if (useGpu) glfwTerminate();
    return j;
}

// ----------------------------------------------------------------------------
// Pure-discretization tables (no time stepping)
// ----------------------------------------------------------------------------
struct Stat { double mn = 1e300, mx = -1e300, sum = 0, sum2 = 0; size_t n = 0;
    void add(double v) { mn = std::min(mn, v); mx = std::max(mx, v); sum += v; sum2 += v * v; ++n; }
    double mean() const { return n ? sum / n : 0; }
    double cv() const { double m = mean(); return (n && m != 0) ? std::sqrt(std::max(0.0, sum2 / n - m * m)) / std::fabs(m) : 0; }
    json J() const { return {{"min", mn}, {"max", mx}, {"mean", mean()}, {"cv", cv()}, {"n", n}}; } };

// Apply a cylindrical bend of curvature kappa about an axis to a flat XZ mesh.
// axis 0: bends along x (crease lines parallel to z); axis 1: along z.
static std::vector<D3> cylinder(const GarmentMesh& m, double kappa, int axis) {
    std::vector<D3> out;
    double R = 1.0 / kappa;
    for (auto& v : m.vertices) {
        double s = axis == 0 ? v.x : v.z;
        double a = s / R;
        double along = R * std::sin(a), lift = R * (1 - std::cos(a));
        if (axis == 0) out.push_back({along, lift, (double)v.z});
        else out.push_back({(double)v.x, lift, along});
    }
    return out;
}

static json meshStats(const Dom& d, int nx, int nz, const Mat& m) {
    GarmentMesh mesh = makeMesh(d, nx, nz);
    XPBDClothSolver s;
    XPBDClothSolver::OrthotropicMaterialInput o;
    o.density_kg_m2 = (float)m.rho; o.stretch_warp_N_m = o.stretch_weft_N_m = o.shear_stiffness_N_m = (float)m.K;
    o.bending_warp_Nm = o.bending_weft_Nm = (float)m.B;
    s.initFromOrthotropicPhysicalProperties(mesh, o);

    json j;
    j["nx"] = nx; j["nz"] = nz; j["dx"] = d.L / nx; j["dz"] = d.W / nz;
    j["vertices"] = mesh.vertices.size(); j["triangles"] = mesh.indices.size() / 3;
    j["edges"] = s.distanceConstraints.size(); j["bending_constraints"] = s.bendingConstraints.size();
    // Interior (2-triangle) edge count expected from topology: how many bending constraints did the 2 mm filter drop?
    size_t interior = 0;
    { std::map<std::pair<uint32_t,uint32_t>, int> cnt;
      for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
          for (int k = 0; k < 3; ++k) { uint32_t a = mesh.indices[i+k], b = mesh.indices[i+(k+1)%3];
              cnt[{std::min(a,b), std::max(a,b)}]++; }
      for (auto& kv : cnt) if (kv.second == 2) ++interior; }
    j["interior_edges"] = interior;
    j["bending_dropped_by_altitude_filter"] = (long)interior - (long)s.bendingConstraints.size();

    // --- mass ---
    double area = d.L * d.W;
    Stat vm, vmB, vmI; double tot = 0;
    int nxv = nx + 1, nzv = nz + 1;
    for (size_t i = 0; i < s.invMass.size(); ++i) {
        double mass = 1.0 / s.invMass[i]; tot += mass; vm.add(mass);
        int ix = (int)(i % nxv), iz = (int)(i / nxv);
        bool bnd = ix == 0 || ix == nx || iz == 0 || iz == nz;
        (bnd ? vmB : vmI).add(mass);
    }
    j["total_mass"] = tot; j["expected_mass_rhoA"] = m.rho * area; j["mass_relerr"] = (tot - m.rho * area) / (m.rho * area);
    j["vertex_mass"] = vm.J(); j["vertex_mass_boundary"] = vmB.J(); j["vertex_mass_interior"] = vmI.J();

    // --- distance constraints ---
    Stat el, al, kEdgeOverK, trib;
    for (auto& c : s.distanceConstraints) {
        el.add(c.restLength); al.add(c.compliance); trib.add(c.tributaryArea);
        kEdgeOverK.add((double)c.restLength * c.restLength / (c.compliance * c.tributaryArea) / m.K);  // = K_used/K
    }
    j["edge_length"] = el.J(); j["alpha_dist"] = al.J(); j["tributary_area"] = trib.J();
    j["stiffness_used_over_K"] = kEdgeOverK.J();
    double sumTrib = 0; for (auto& c : s.distanceConstraints) sumTrib += c.tributaryArea;
    j["sum_tributary_over_total_area"] = sumTrib / area;   // = 3 (each triangle counted at each of its 3 edges)

    // --- bending constraints ---
    Stat ab, Brec, kb;
    for (auto& c : s.bendingConstraints) {
        auto P = [&](uint32_t i) { return toD(mesh.vertices[i]); };
        D3 p1 = P(c.p1), p2 = P(c.p2), p3 = P(c.p3), p4 = P(c.p4);
        double l = nrm(sub(p2, p1));
        double alt1 = nrm(crs(sub(p2, p1), sub(p3, p1))) / l, alt2 = nrm(crs(sub(p4, p1), sub(p2, p1))) / l;
        ab.add(c.compliance); kb.add(1.0 / c.compliance);
        Brec.add((alt1 + alt2) / (2.0 * c.compliance * l) / m.B);   // should be 1: B recovered from alpha
    }
    j["alpha_bend"] = ab.J(); j["k_bend_1_over_alpha"] = kb.J(); j["B_recovered_over_B"] = Brec.J();

    // --- stretch energy consistency: uniaxial strain field eps=1e-3 along x ---
    for (int axis = 0; axis < 2; ++axis) {
        double eps = 1e-3, E = 0;
        for (auto& c : s.distanceConstraints) {
            D3 a = toD(mesh.vertices[c.p1]), b = toD(mesh.vertices[c.p2]);
            if (axis == 0) { a[0] *= 1 + eps; b[0] *= 1 + eps; } else { a[2] *= 1 + eps; b[2] *= 1 + eps; }
            double l = nrm(sub(a, b)); double C = l - (double)c.restLength;
            E += 0.5 * C * C / (double)c.compliance;
        }
        j[axis == 0 ? "stretch_energy_ratio_uniaxial_x" : "stretch_energy_ratio_uniaxial_z"] = E / (0.5 * m.K * eps * eps * area);
    }

    // --- bending energy consistency: cylinder of curvature kappa ---
    for (int axis = 0; axis < 2; ++axis) {
        double kappa = 2.0;
        auto X = cylinder(mesh, kappa, axis);
        double Ed = 0, Ef = 0, worstAngleRel = 0;
        for (auto& c : s.bendingConstraints) {
            double th = dihedralD(X[c.p1], X[c.p2], X[c.p3], X[c.p4]) - (double)c.restAngle;
            Ed += 0.5 * th * th / (double)c.compliance;
            auto F = [&](uint32_t i) { return Vec3((float)X[i][0], (float)X[i][1], (float)X[i][2]); };
            double thf = XPBDConstraintSolver::dihedralAngle(F(c.p1), F(c.p2), F(c.p3), F(c.p4)) - c.restAngle;
            Ef += 0.5 * thf * thf / (double)c.compliance;
            if (std::fabs(th) > 1e-6) worstAngleRel = std::max(worstAngleRel, std::fabs(thf - th) / std::fabs(th));
        }
        double ref = 0.5 * m.B * kappa * kappa * area;
        std::string ax = axis == 0 ? "x" : "z";
        j["bend_energy_ratio_double_bend_along_" + ax] = Ed / ref;
        j["bend_energy_ratio_float_bend_along_" + ax] = Ef / ref;
        j["bend_float_angle_worst_rel_err_bend_along_" + ax] = worstAngleRel;
    }

    // --- FD gradient accuracy (production FD replica vs double, dh=1e-7 m) on a bent configuration ---
    {
        auto X = cylinder(mesh, 2.0, 0);
        Stat gerr;
        for (auto& c : s.bendingConstraints) {
            uint32_t idx[4] = {c.p1, c.p2, c.p3, c.p4};
            auto ang = [&](std::array<D3, 4>& q) { return dihedralD(q[0], q[1], q[2], q[3]); };
            std::array<D3, 4> base = {X[idx[0]], X[idx[1]], X[idx[2]], X[idx[3]]};
            // production float FD (h=1e-4), positions rounded to float as the solver holds them
            Vec3 fp[4]; for (int i = 0; i < 4; ++i) fp[i] = Vec3((float)base[i][0], (float)base[i][1], (float)base[i][2]);
            double num = 0, den = 0;
            for (int i = 0; i < 4; ++i) for (int ax = 0; ax < 3; ++ax) {
                Vec3 q[4] = {fp[0], fp[1], fp[2], fp[3]};
                q[i][ax] += 1e-4f; float cp = XPBDConstraintSolver::dihedralAngle(q[0], q[1], q[2], q[3]);
                q[i][ax] -= 2e-4f; float cm = XPBDConstraintSolver::dihedralAngle(q[0], q[1], q[2], q[3]);
                double gf = (cp - cm) / (2e-4f);
                auto b1 = base, b2 = base; b1[i][ax] += 1e-7; b2[i][ax] -= 1e-7;
                double gd = (ang(b1) - ang(b2)) / 2e-7;
                num += (gf - gd) * (gf - gd); den += gd * gd;
            }
            gerr.add(den > 0 ? std::sqrt(num / den) : 0);
        }
        j["fd_gradient_rel_err"] = gerr.J();
    }
    return j;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::map<std::string, std::string> a;
    for (int i = 1; i < argc; ++i) { std::string s = argv[i]; auto p = s.find('='); if (p != std::string::npos) a[s.substr(0, p)] = s.substr(p + 1); }
    std::string mode = a.count("mode") ? a["mode"] : "meshstats";
    if (mode == "run") { std::printf("%s\n", runCase(a).dump().c_str()); return 0; }
    if (mode == "meshstats") {
        Mat m; Dom d;
        json out = json::array();
        // self-similar refinement (square cells, same domain)
        for (int nx : {8, 16, 32, 64, 128}) {
            int nz = std::max(1, (int)std::lround(nx * d.W / d.L));
            json j = meshStats(d, nx, nz, m); j["family"] = "self_similar"; out.push_back(j);
        }
        // Phase-6 style width sweep: FIXED lengthSegments, only widthSegments varied (cell aspect ratio changes)
        for (int nz : {1, 2, 4, 8, 16, 32}) {
            json j = meshStats(d, 16, nz, m); j["family"] = "fixed_nx16_width_sweep"; out.push_back(j);
        }
        std::printf("%s\n", out.dump(1).c_str());
        return 0;
    }
    if (mode == "elastica") {
        double L = std::stod(a["L"]), q = std::stod(a["q"]), B = std::stod(a["B"]);
        Elastica e = elastica(L, q, B);
        std::printf("%.10f %.10f %.10f\n", e.tipDrop, e.tipX, e.tipAngle);
        return 0;
    }
    return 1;
}
