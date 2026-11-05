// ============================================================================
// PHASE 6 closure, Task B - DIAGNOSTIC (not a CTest): CPU Gauss-Seidel vs GPU (selectable Jacobi weighting mode) on the
// IRREGULAR garment meshes produced by the real GarmentMeshBuilder (parametric T-shirt, A-line skirt), with identical
// material, timestep/substeps, iterations, initial state and boundary conditions (same setup as
// test_garment_simulation_validation Case 10: collar / waist pinned, 30 frames, dt 1/60, 4 substeps).
//
//   usage: diagnostic_irregular_parity mode2|mode1   (weighting mode of the GPU solver; default 2)
//   For init in {case10 (initFromMesh, fixed compliance 1e-7/1e-5, 0.01 kg/vertex), physical (orthotropic properties,
//   density 0.225, K=650, B=5e-3)} x mesh in {tshirt, skirt} x iterations {6,20,60,200,600}:
//     position RMS / max GPU vs CPU at the SAME iterations, and vs the CPU at 600 iterations (near-converged),
//     velocity RMS, |max distance constraint error diff|, non-finite count, total energy (distance-elastic + bending-elastic +
//     gravitational potential) for both solvers, GPU bit-repeatability, and per-vertex error vs constraint valence.
// Output: one JSON object per line.
// ============================================================================
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include "../XPBDClothSolver.h"
#include "../GPUXPBDClothSolver.h"
#include "garment/Garment.h"
#include "garment/GarmentParameters.h"
#include "garment/GarmentMeshBuilder.h"
#include "pattern/BasicTShirtPatternGenerator.h"
#include "pattern/BasicSkirtPatternGenerator.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace clo3d;
using json = nlohmann::json;

#ifndef CLO3D_SHADER_DIR
#error "CLO3D_SHADER_DIR must be defined by CMake"
#endif

struct Res { std::vector<Vec3> pos, vel; float maxDist = 0; double energy = 0; size_t nonFinite = 0; };

static XPBDClothSolver::OrthotropicMaterialInput physMat() {
    XPBDClothSolver::OrthotropicMaterialInput o; o.density_kg_m2 = 0.225f;
    o.stretch_warp_N_m = o.stretch_weft_N_m = o.shear_stiffness_N_m = 650.f; o.bending_warp_Nm = o.bending_weft_Nm = 5e-3f; return o;
}

template <class S> static double energyOf(const S& s) {   // distance-elastic + bending-elastic + gravitational potential
    double E = 0;
    for (const auto& c : s.distanceConstraints) { double C = glm::length(s.positions[c.p1] - s.positions[c.p2]) - c.restLength; if (c.compliance > 0) E += 0.5 * C * C / c.compliance; }
    for (const auto& c : s.bendingConstraints) {
        double th = XPBDConstraintSolver::dihedralAngle(s.positions[c.p1], s.positions[c.p2], s.positions[c.p3], s.positions[c.p4]) - c.restAngle;
        if (c.compliance > 0) E += 0.5 * th * th / c.compliance;
    }
    for (size_t i = 0; i < s.positions.size(); ++i) if (s.invMass[i] > 0) E += (1.0 / s.invMass[i]) * 9.81 * s.positions[i].y;
    return E;
}

static Res runCpu(const GarmentMesh& m, bool phys, float pinY, int iters) {
    XPBDClothSolver s;
    if (phys) s.initFromOrthotropicPhysicalProperties(m, physMat()); else s.initFromMesh(m, 1e-7f, 1e-5f, 0.01f);
    s.selfCollisionEnabled = false;
    for (size_t i = 0; i < m.vertices.size(); ++i) if (m.vertices[i].y > pinY) s.pin((uint32_t)i);
    s.substeps = 4; s.iterationsPerSubstep = iters;
    for (int f = 0; f < 30; ++f) s.step(1.0f / 60.0f);
    Res r{s.positions, s.velocities, s.diagnostics.maxDistanceConstraintError, energyOf(s), 0};
    for (auto& p : r.pos) if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) ++r.nonFinite;
    return r;
}

static Res runGpu(const GarmentMesh& m, bool phys, float pinY, int iters, uint32_t mode) {
    GPUXPBDClothSolver s; bool ok;
    const char* ov = std::getenv("CLO3D_SHADER_DIR_OVERRIDE");   // e.g. audit/phase6_gpu_fix/instr_fp8 (fixed-point scale study)
    std::string sdir = ov ? std::string(ov) : std::string(CLO3D_SHADER_DIR);
    if (phys) ok = s.initFromOrthotropicPhysicalProperties(m, physMat(), Vec2(1, 0), sdir + "/cloth");
    else ok = s.init(m, CLO3D_SHADER_DIR "/cloth", 1e-7f, 1e-5f, 0.01f);
    if (!ok) { std::printf("{\"error\":\"gpu init\"}\n"); std::exit(1); }
    s.setJacobiWeighting(mode, 1.0f);
    for (size_t i = 0; i < m.vertices.size(); ++i) if (m.vertices[i].y > pinY) s.pin((uint32_t)i);
    s.substeps = 4; s.iterationsPerSubstep = iters;
    for (int f = 0; f < 30; ++f) s.step(1.0f / 60.0f);
    s.readback();
    Res r{s.positions, s.velocities, s.diagnostics.maxDistanceConstraintError, energyOf(s), 0};
    for (auto& p : r.pos) if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) ++r.nonFinite;
    return r;
}

static void cmp(const Res& a, const Res& b, double* rms, double* mx, double* vrms) {
    double s = 0, v = 0; *mx = 0; size_t n = a.pos.size();
    for (size_t i = 0; i < n; ++i) { double e = glm::length(a.pos[i] - b.pos[i]); s += e * e; *mx = std::max(*mx, e); double d = glm::length(a.vel[i] - b.vel[i]); v += d * d; }
    *rms = std::sqrt(s / n); *vrms = std::sqrt(v / n);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    uint32_t mode = 2; for (int i = 1; i < argc; ++i) if (!std::strcmp(argv[i], "mode1")) mode = 1;
    glfwInit(); glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3); glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* w = glfwCreateWindow(64, 64, "irr", nullptr, nullptr); if (!w) return 125;
    glfwMakeContextCurrent(w);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress) || !GLAD_GL_compute_shader_available) return 125;

    BasicTShirtPatternGenerator tg; GarmentParameters tp; Garment tshirt = tg.generate(tp); GarmentMesh tm = GarmentMeshBuilder::buildCombinedMesh(tshirt);
    BasicSkirtPatternGenerator sg; SkirtParameters sp; Garment skirt = sg.generate(sp); GarmentMesh sm = GarmentMeshBuilder::buildCombinedMesh(skirt);

    json out = json::array();
    bool hi = false; for (int i = 1; i < argc; ++i) if (!std::strcmp(argv[i], "hi")) hi = true;
    if (hi) {   // high-iteration study (physical init): slow convergence vs different fixed point; localisation of the error
        std::string only; for (int i = 1; i < argc; ++i) { if (!std::strcmp(argv[i], "tshirt")) only = "tshirt"; if (!std::strcmp(argv[i], "skirt")) only = "skirt"; }
        std::vector<int> gits = {600, 1200, 2500, 5000, 10000};
        for (int which = 0; which < 2; ++which) {
            const GarmentMesh& m = which ? sm : tm; const char* name = which ? "skirt" : "tshirt"; float pinY = which ? 0.90f : 1.60f;
            if (!only.empty() && only != name) continue;
            // cached CPU Gauss-Seidel reference (3000 iterations/substep)
            std::string cache = std::string("D:/clo3d/audit/phase6_gpu_fix/cache_") + name + "_cpu3000.bin";
            Res ref; { FILE* f = std::fopen(cache.c_str(), "rb"); size_t n = m.vertices.size();
                if (f) { ref.pos.resize(n); ref.vel.resize(n); bool ok = std::fread(ref.pos.data(), sizeof(Vec3), n, f) == n && std::fread(ref.vel.data(), sizeof(Vec3), n, f) == n && std::fread(&ref.energy, sizeof(double), 1, f) == 1; std::fclose(f); if (!ok) ref.pos.clear(); }
                if (ref.pos.empty()) { ref = runCpu(m, true, pinY, 3000); f = std::fopen(cache.c_str(), "wb");
                    if (f) { std::fwrite(ref.pos.data(), sizeof(Vec3), n, f); std::fwrite(ref.vel.data(), sizeof(Vec3), n, f); std::fwrite(&ref.energy, sizeof(double), 1, f); std::fclose(f); } } }
            // vertex classification for error localisation (no constraint is changed)
            std::vector<char> sliver2mm(m.vertices.size(), 0), sliver01mm(m.vertices.size(), 0); std::vector<int> nbr(m.vertices.size(), 0);
            for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
                uint32_t id[3] = {m.indices[i], m.indices[i + 1], m.indices[i + 2]};
                glm::dvec3 A(m.vertices[id[0]]), B(m.vertices[id[1]]), C(m.vertices[id[2]]);
                double a2 = glm::length(glm::cross(B - A, C - A)), lm = std::max({glm::length(B - A), glm::length(C - B), glm::length(A - C)}); double alt = lm > 0 ? a2 / lm : 0;
                for (int q = 0; q < 3; ++q) { nbr[id[q]]++; if (alt < 0.002) sliver2mm[id[q]] = 1; if (alt < 1e-4) sliver01mm[id[q]] = 1; }
            }
            XPBDClothSolver cs; cs.initFromOrthotropicPhysicalProperties(m, physMat()); std::vector<int> cval(m.vertices.size(), 0);
            for (auto& c : cs.distanceConstraints) { ++cval[c.p1]; ++cval[c.p2]; }
            for (auto& c : cs.bendingConstraints) { ++cval[c.p1]; ++cval[c.p2]; ++cval[c.p3]; ++cval[c.p4]; }
            for (int it : gits) {
                auto t0 = std::chrono::high_resolution_clock::now(); Res g = runGpu(m, true, pinY, it, mode);
                double ms = std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - t0).count();
                double r, mx, v; cmp(g, ref, &r, &mx, &v);
                // localisation
                double sumFlag = 0, sumOther = 0, sumHub = 0, sumNonHub = 0; int nFlag = 0, nOther = 0, nHub = 0, nNon = 0;
                std::vector<std::pair<double, size_t>> errs;
                for (size_t k = 0; k < m.vertices.size(); ++k) { if (cs.invMass[k] <= 0) continue; double e = glm::length(g.pos[k] - ref.pos[k]); errs.push_back({e, k});
                    if (sliver2mm[k]) { sumFlag += e * e; ++nFlag; } else { sumOther += e * e; ++nOther; }
                    if (cval[k] > 20) { sumHub += e * e; ++nHub; } else { sumNonHub += e * e; ++nNon; } }
                std::sort(errs.rbegin(), errs.rend()); json top = json::array();
                for (int q = 0; q < 8 && q < (int)errs.size(); ++q) { size_t k = errs[q].second; top.push_back({{"vertex", k}, {"err_m", errs[q].first}, {"constraint_valence", cval[k]}, {"adjacent_to_sliver_lt_2mm", (bool)sliver2mm[k]}, {"adjacent_to_sliver_lt_0p1mm", (bool)sliver01mm[k]}, {"y_m", m.vertices[k].y}}); }
                out.push_back({{"mesh", name}, {"solver", "gpu"}, {"gpu_weighting_mode", mode}, {"shader_dir_override", std::getenv("CLO3D_SHADER_DIR_OVERRIDE") ? std::getenv("CLO3D_SHADER_DIR_OVERRIDE") : ""},
                               {"iterations", it}, {"pos_rms_vs_cpu3000", r}, {"pos_max_vs_cpu3000", mx}, {"vel_rms_vs_cpu3000", v}, {"energy_gpu_J", g.energy}, {"energy_cpu3000_J", ref.energy},
                               {"max_dist_err", g.maxDist}, {"nonfinite", g.nonFinite}, {"runtime_ms", ms},
                               {"rms_err_vertices_adjacent_to_sliver_lt_2mm", nFlag ? std::sqrt(sumFlag / nFlag) : -1.0}, {"n_sliver_adjacent", nFlag},
                               {"rms_err_other_vertices", nOther ? std::sqrt(sumOther / nOther) : -1.0}, {"n_other", nOther},
                               {"rms_err_hub_vertices_valence_gt20", nHub ? std::sqrt(sumHub / nHub) : -1.0}, {"n_hub", nHub},
                               {"rms_err_non_hub", nNon ? std::sqrt(sumNonHub / nNon) : -1.0}, {"top8_error_vertices", top}});
            }
        }
        std::printf("%s\n", out.dump(1).c_str());
        return 0;
    }
    const int its[5] = {6, 20, 60, 200, 600};
    for (int which = 0; which < 2; ++which) {
        const GarmentMesh& m = which ? sm : tm; const char* name = which ? "skirt" : "tshirt"; float pinY = which ? 0.90f : 1.60f;
        for (int phys = 0; phys < 2; ++phys) {
            Res cpu[5], gpu[5];
            for (int i = 0; i < 5; ++i) { cpu[i] = runCpu(m, phys, pinY, its[i]); gpu[i] = runGpu(m, phys, pinY, its[i], mode); }
            // constraint valence per vertex (distance + bending touches), for per-vertex error analysis
            XPBDClothSolver ref; if (phys) ref.initFromOrthotropicPhysicalProperties(m, physMat()); else ref.initFromMesh(m, 1e-7f, 1e-5f, 0.01f);
            std::vector<int> val(m.vertices.size(), 0);
            for (auto& c : ref.distanceConstraints) { ++val[c.p1]; ++val[c.p2]; }
            for (auto& c : ref.bendingConstraints) { ++val[c.p1]; ++val[c.p2]; ++val[c.p3]; ++val[c.p4]; }
            // vertex mass statistics (production lumped mass incl. the 1e-6 kg floor)
            size_t floorHits = 0; double mmin = 1e30, mmax = 0, msum = 0; size_t nfree = 0;
            for (float im : ref.invMass) { if (im <= 0) continue; double mass = 1.0 / im; ++nfree; mmin = std::min(mmin, mass); mmax = std::max(mmax, mass); msum += mass; if (mass <= 1.0000001e-6) ++floorHits; }
            // repeatability
            Res g1 = runGpu(m, phys, pinY, 60, mode), g2 = runGpu(m, phys, pinY, 60, mode);
            bool repeat = true; for (size_t i = 0; i < g1.pos.size(); ++i) if (!(g1.pos[i] == g2.pos[i])) repeat = false;
            for (int i = 0; i < 5; ++i) {
                double r1, m1, v1, r2, m2, v2; cmp(gpu[i], cpu[i], &r1, &m1, &v1); cmp(gpu[i], cpu[4], &r2, &m2, &v2);
                double cr, cm, cv; cmp(cpu[i], cpu[4], &cr, &cm, &cv);
                // per-vertex error (GPU vs CPU-600) binned by valence
                double bin[3] = {0, 0, 0}; int cnt[3] = {0, 0, 0};
                for (size_t v = 0; v < m.vertices.size(); ++v) { if (ref.invMass[v] <= 0) continue; double e = glm::length(gpu[i].pos[v] - cpu[4].pos[v]); int b = val[v] <= 6 ? 0 : (val[v] <= 20 ? 1 : 2); bin[b] += e * e; ++cnt[b]; }
                json row = {{"mesh", name}, {"init", phys ? "physical_orthotropic" : "case10_initFromMesh"}, {"gpu_weighting_mode", mode}, {"iterations", its[i]},
                            {"vertices", m.vertices.size()}, {"pos_rms_vs_cpu_same_it", r1}, {"pos_max_vs_cpu_same_it", m1}, {"vel_rms_vs_cpu_same_it", v1},
                            {"pos_rms_vs_cpu600", r2}, {"pos_max_vs_cpu600", m2}, {"cpu_self_rms_vs_cpu600", cr},
                            {"max_dist_err_cpu", cpu[i].maxDist}, {"max_dist_err_gpu", gpu[i].maxDist}, {"nonfinite_gpu", gpu[i].nonFinite}, {"nonfinite_cpu", cpu[i].nonFinite},
                            {"energy_cpu_J", cpu[i].energy}, {"energy_gpu_J", gpu[i].energy},
                            {"per_vertex_rms_vs_cpu600_by_valence", {{"le6", cnt[0] ? std::sqrt(bin[0] / cnt[0]) : -1.0}, {"7to20", cnt[1] ? std::sqrt(bin[1] / cnt[1]) : -1.0}, {"gt20", cnt[2] ? std::sqrt(bin[2] / cnt[2]) : -1.0}}},
                            {"vertices_per_valence_bin", {cnt[0], cnt[1], cnt[2]}}, {"gpu_bit_repeatable_60it", repeat},
                            {"free_vertex_mass_kg", {{"min", mmin}, {"max", mmax}, {"mean", nfree ? msum / nfree : 0}, {"floor_1e-6_active_count", floorHits}}}};
                out.push_back(row);
            }
        }
    }
    std::printf("%s\n", out.dump(1).c_str());
    return 0;
}
