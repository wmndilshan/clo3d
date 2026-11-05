// ============================================================================
// PHASE 6 closure, Tasks B/C - DIAGNOSTIC (not a CTest): stability of the consistent Jacobi relaxation r_j
// (GPU weightingMode 2) on distance + BENDING constraints, computed from the actual linearised constraint system,
// not from the unit-gradient (distance-only) Gershgorin argument.
//
// Frozen-geometry linearisation of one XPBD substep's constraint solve (rest configuration):
//     A = J M^-1 J^T + alphaTilde I,   alphaTilde_j = alpha_j / h^2,   D = diag(A)
//     Jacobi with per-constraint relaxation R = diag(r_j):   lambda <- lambda - R D^-1 (A lambda + C)
//     iteration matrix G = I - R D^-1 A.  Since R, D are diagonal positive, R D^-1 A is similar to the symmetric
//     S = W A W with W = diag(sqrt(r_j / D_j)); its eigenvalues mu are real, and
//         converges  <=>  0 < mu_min and mu_max < 2,      spectral radius rho = max(|1-mu_min|, |1-mu_max|).
//     c_crit = 2 / mu_max is the largest uniform factor by which r could be multiplied before divergence (margin).
// Constraint gradients: distance = +-n; bending = central finite differences (double) of the SAME dihedral function as
// production (sign convention identical). Compliances, masses and topology come from the production initialiser
// (XPBDClothSolver::initFromOrthotropicPhysicalProperties / initFromMesh), so the 2 mm altitude filter etc. apply.
// Relaxation rules: 1 (plain Jacobi), 1/maxValence (shipped), 1/meanValence. Valence = number of distance+bending
// constraints touching a FREE vertex (as in the shader).
//
// usage:  diagnostic_relaxation_stability mode=controlled
//         diagnostic_relaxation_stability mode=garment            (T-shirt / skirt meshes, meshes + stats + spectra)
// Output: one JSON object per line.
// ============================================================================
#include "../XPBDClothSolver.h"
#include "../FabricCalibrationBenchmarks.h"
#include "garment/Garment.h"
#include "garment/GarmentParameters.h"
#include "garment/GarmentMeshBuilder.h"
#include "pattern/BasicTShirtPatternGenerator.h"
#include "pattern/BasicSkirtPatternGenerator.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace clo3d;
using json = nlohmann::json;
using D3 = glm::dvec3;

struct Sys {
    int nc = 0;
    std::vector<std::array<int, 4>> vid;      // vertex ids per constraint (-1 unused)
    std::vector<std::array<D3, 4>> g;         // gradients
    std::vector<double> alphaT;               // alpha / h^2
    std::vector<double> w;                    // invMass per vertex
    std::vector<int> valence;                 // per vertex (free-vertex constraint touches)
    std::vector<char> isBend;
};

static double dihedralD(const D3& p1, const D3& p2, const D3& p3, const D3& p4) {
    D3 e = p2 - p1;
    D3 n1 = glm::cross(p2 - p1, p3 - p1), n2 = glm::cross(p4 - p1, p2 - p1);
    double a = glm::length(n1), b = glm::length(n2);
    if (a < 1e-15 || b < 1e-15) return 0.0;
    n1 /= a; n2 /= b;
    return std::atan2(glm::dot(glm::cross(n1, n2), e) / glm::length(e), glm::dot(n1, n2));
}

// keep: 0 = all constraints, 1 = distance only, 2 = bending only.  Constraints with NO free vertex are excluded because
// the solver never executes them (wSum <= 0 -> return); including them creates a spurious mu = 1 mode.
static Sys buildSys(const XPBDClothSolver& s, const GarmentMesh& mesh, double h, int keep) {
    Sys S; S.w.assign(s.invMass.begin(), s.invMass.end());
    auto P = [&](uint32_t i) { return D3(mesh.vertices[i]); };
    if (keep != 2)
        for (const auto& c : s.distanceConstraints) {
            if (s.invMass[c.p1] + s.invMass[c.p2] <= 0.0f) continue;   // fully pinned: the solver skips it (wSum <= 0)
            D3 d = P(c.p1) - P(c.p2); double L = glm::length(d); if (L < 1e-12) continue;
            D3 n = d / L;
            S.vid.push_back({(int)c.p1, (int)c.p2, -1, -1});
            S.g.push_back({n, -n, D3(0), D3(0)}); S.alphaT.push_back((double)c.compliance / (h * h)); S.isBend.push_back(0);
        }
    if (keep != 1)
        for (const auto& c : s.bendingConstraints) {
            uint32_t id[4] = {c.p1, c.p2, c.p3, c.p4};
            if (s.invMass[id[0]] + s.invMass[id[1]] + s.invMass[id[2]] + s.invMass[id[3]] <= 0.0f) continue;   // fully pinned: skipped by the solver
            std::array<D3, 4> g{D3(0), D3(0), D3(0), D3(0)};
            double eL = glm::length(P(c.p2) - P(c.p1)); double dh = 1e-6 * std::max(eL, 1e-9);
            for (int i = 0; i < 4; ++i) for (int ax = 0; ax < 3; ++ax) {
                D3 q[4] = {P(id[0]), P(id[1]), P(id[2]), P(id[3])};
                q[i][ax] += dh; double cp = dihedralD(q[0], q[1], q[2], q[3]);
                q[i][ax] -= 2 * dh; double cm = dihedralD(q[0], q[1], q[2], q[3]);
                g[i][ax] = (cp - cm) / (2 * dh);
            }
            S.vid.push_back({(int)id[0], (int)id[1], (int)id[2], (int)id[3]});
            S.g.push_back(g); S.alphaT.push_back((double)c.compliance / (h * h)); S.isBend.push_back(1);
        }
    S.nc = (int)S.vid.size();
    S.valence.assign(s.invMass.size(), 0);
    for (int j = 0; j < S.nc; ++j) for (int k = 0; k < 4; ++k) if (S.vid[j][k] >= 0) ++S.valence[S.vid[j][k]];
    return S;
}

static std::vector<double> relaxation(const Sys& S, int rule) {   // 0: r=1, 1: 1/max valence, 2: 1/mean valence
    std::vector<double> r(S.nc, 1.0);
    if (rule == 0) return r;
    for (int j = 0; j < S.nc; ++j) {
        double mx = 1, sum = 0; int m = 0;
        for (int k = 0; k < 4; ++k) { int v = S.vid[j][k]; if (v < 0 || S.w[v] <= 0) continue; mx = std::max(mx, (double)S.valence[v]); sum += S.valence[v]; ++m; }
        r[j] = (rule == 1) ? 1.0 / mx : (m ? m / sum : 1.0);
    }
    return r;
}

// symmetric operator S = W A W applied to x (matrix-free)
static void applyS(const Sys& S, const std::vector<double>& Wd, const std::vector<double>& x, std::vector<double>& out,
                   std::vector<D3>& t) {
    std::fill(t.begin(), t.end(), D3(0));
    for (int j = 0; j < S.nc; ++j) { double y = Wd[j] * x[j]; for (int k = 0; k < 4; ++k) if (S.vid[j][k] >= 0) t[S.vid[j][k]] += S.g[j][k] * y; }
    for (size_t v = 0; v < t.size(); ++v) t[v] *= S.w[v];
    for (int j = 0; j < S.nc; ++j) {
        double a = 0; for (int k = 0; k < 4; ++k) if (S.vid[j][k] >= 0) a += glm::dot(S.g[j][k], t[S.vid[j][k]]);
        out[j] = Wd[j] * (a + S.alphaT[j] * Wd[j] * x[j]);
    }
}

struct Spec { double muMax, muMin, rho, cCrit; bool dense; int iters; };

static Spec spectrum(const Sys& S, const std::vector<double>& r) {
    // W_j = sqrt(r_j / D_j), D_j = sum_v w_v |g_jv|^2 + alphaT_j
    std::vector<double> Wd(S.nc);
    for (int j = 0; j < S.nc; ++j) {
        double D = S.alphaT[j]; for (int k = 0; k < 4; ++k) if (S.vid[j][k] >= 0) D += S.w[S.vid[j][k]] * glm::dot(S.g[j][k], S.g[j][k]);
        Wd[j] = std::sqrt(r[j] / D);
    }
    Spec sp{0, 0, 0, 0, false, 0};
    std::vector<D3> t(S.w.size());
    if (S.nc <= 500) {   // dense symmetric eigenvalues by cyclic Jacobi rotations
        int n = S.nc; std::vector<std::vector<double>> A(n, std::vector<double>(n, 0.0));
        std::vector<double> e(n, 0.0), out(n);
        for (int j = 0; j < n; ++j) { std::fill(e.begin(), e.end(), 0.0); e[j] = 1.0; applyS(S, Wd, e, out, t); for (int i = 0; i < n; ++i) A[i][j] = out[i]; }
        for (int sweep = 0; sweep < 60; ++sweep) {
            double off = 0; for (int i = 0; i < n; ++i) for (int j = i + 1; j < n; ++j) off += A[i][j] * A[i][j];
            if (off < 1e-22) break;
            for (int p = 0; p < n; ++p) for (int q = p + 1; q < n; ++q) {
                if (std::fabs(A[p][q]) < 1e-300) continue;
                double th = 0.5 * std::atan2(2 * A[p][q], A[q][q] - A[p][p]), c = std::cos(th), s = std::sin(th);
                for (int k = 0; k < n; ++k) { double akp = A[k][p], akq = A[k][q]; A[k][p] = c * akp - s * akq; A[k][q] = s * akp + c * akq; }
                for (int k = 0; k < n; ++k) { double apk = A[p][k], aqk = A[q][k]; A[p][k] = c * apk - s * aqk; A[q][k] = s * apk + c * aqk; }
            }
        }
        sp.muMax = -1e300; sp.muMin = 1e300; for (int i = 0; i < n; ++i) { sp.muMax = std::max(sp.muMax, A[i][i]); sp.muMin = std::min(sp.muMin, A[i][i]); }
        sp.dense = true;
    } else {             // power iteration for mu_max only (symmetric PSD operator)
        std::vector<double> x(S.nc), y(S.nc); for (int j = 0; j < S.nc; ++j) x[j] = 1.0 + 0.37 * std::sin(j * 12.9898);
        double lam = 0, prev = 0; int it = 0;
        for (; it < 4000; ++it) {
            applyS(S, Wd, x, y, t); double nx = 0, xy = 0, yy = 0;
            for (int j = 0; j < S.nc; ++j) { nx += x[j] * x[j]; xy += x[j] * y[j]; yy += y[j] * y[j]; }
            lam = xy / nx; double ny = std::sqrt(yy); for (int j = 0; j < S.nc; ++j) x[j] = y[j] / ny;
            if (it > 50 && std::fabs(lam - prev) < 1e-10 * std::fabs(lam)) break; prev = lam;
        }
        sp.muMax = lam; sp.muMin = std::nan(""); sp.iters = it;
    }
    sp.cCrit = 2.0 / sp.muMax;
    sp.rho = sp.dense ? std::max(std::fabs(1 - sp.muMin), std::fabs(1 - sp.muMax)) : std::fabs(1 - sp.muMax);
    return sp;
}

static json meshStats(const GarmentMesh& m, const XPBDClothSolver& s) {
    std::map<std::pair<uint32_t, uint32_t>, int> ec; std::vector<int> nb(m.vertices.size(), 0);
    double minAlt = 1e30; size_t nearDeg = 0, tri = m.indices.size() / 3, deg2mm = 0;
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        uint32_t a = m.indices[i], b = m.indices[i + 1], c = m.indices[i + 2];
        D3 A(m.vertices[a]), B(m.vertices[b]), C(m.vertices[c]);
        double area2 = glm::length(glm::cross(B - A, C - A)), lmax = std::max({glm::length(B - A), glm::length(C - B), glm::length(A - C)});
        double alt = lmax > 0 ? area2 / lmax : 0; minAlt = std::min(minAlt, alt);
        if (alt < 1e-4) ++nearDeg; if (alt < 0.002) ++deg2mm;
        for (auto e : {std::pair<uint32_t, uint32_t>{a, b}, {b, c}, {c, a}}) ec[{std::min(e.first, e.second), std::max(e.first, e.second)}]++;
    }
    for (auto& kv : ec) { nb[kv.first.first]++; nb[kv.first.second]++; }
    int vmin = 1 << 30, vmax = 0; double vsum = 0; for (int v : nb) { vmin = std::min(vmin, v); vmax = std::max(vmax, v); vsum += v; }
    size_t interior = 0; for (auto& kv : ec) if (kv.second == 2) ++interior;
    return {{"vertices", m.vertices.size()}, {"triangles", tri}, {"edges", ec.size()}, {"vertex_valence_min", vmin}, {"vertex_valence_max", vmax},
            {"vertex_valence_mean", vsum / nb.size()}, {"min_triangle_altitude_m", minAlt}, {"triangles_altitude_lt_2mm", deg2mm},
            {"triangles_altitude_lt_0p1mm", nearDeg}, {"interior_edges", interior}, {"bending_constraints_kept", s.bendingConstraints.size()},
            {"bending_constraints_dropped_by_filter", (long)interior - (long)s.bendingConstraints.size()}};
}

// ---- controlled meshes ----
static GarmentMesh grid(int nx, int nz, double dx, double dz) {
    SpecimenGeometry g; g.length_m = (float)(nx * dx); g.width_m = (float)(nz * dz); g.lengthSegments = nx; g.widthSegments = nz;
    return FabricCalibrationRunner::createRectangularSpecimenMesh(g);
}
static GarmentMesh fan(int m, double R) {      // regular polygon fan: centre vertex (valence m) + ring
    GarmentMesh g; g.vertices.push_back(Vec3(0, 0, 0));
    for (int i = 0; i < m; ++i) { double a = 2 * 3.14159265358979323846 * i / m; g.vertices.push_back(Vec3((float)(R * std::cos(a)), 0.0f, (float)(R * std::sin(a)))); }
    for (int i = 0; i < m; ++i) { g.indices.push_back(0); g.indices.push_back(1 + i); g.indices.push_back(1 + (i + 1) % m); }
    return g;
}

struct Case { std::string label; GarmentMesh mesh; std::vector<uint32_t> pins; };

static void emitRow(json& out, const std::string& label, const GarmentMesh& mesh, const XPBDClothSolver& s, double h, int keep,
                    const json& extra) {
    Sys S = buildSys(s, mesh, h, keep);
    int maxVal = 0; for (int v : S.valence) maxVal = std::max(maxVal, v);
    json row = extra; row["mesh"] = label; row["system"] = keep == 0 ? "distance+bending" : (keep == 1 ? "distance_only" : "bending_only");
    row["constraints"] = S.nc; row["max_constraint_valence"] = maxVal; row["substep_h"] = h;
    const char* names[3] = {"r_1_plain_jacobi", "r_1_over_max_valence", "r_1_over_mean_valence"};
    for (int rule = 0; rule < 3; ++rule) {
        Spec sp = spectrum(S, relaxation(S, rule));
        row[names[rule]] = {{"mu_max", sp.muMax}, {"mu_min", sp.dense ? json(sp.muMin) : json(nullptr)}, {"spectral_radius", sp.rho},
                            {"c_crit_margin", sp.cCrit}, {"converges", sp.dense ? (sp.muMin > 0 && sp.muMax < 2) : (sp.muMax < 2)},
                            {"exact_dense", sp.dense}};
    }
    out.push_back(row);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::string mode = "controlled";
    for (int i = 1; i < argc; ++i) { std::string a = argv[i]; if (a.rfind("mode=", 0) == 0) mode = a.substr(5); }
    json out = json::array();

    if (mode == "controlled") {
        std::vector<Case> cases;
        auto pinCols = [](const GarmentMesh& m, int nx) { std::vector<uint32_t> p; int nxv = nx + 1; for (size_t i = 0; i < m.vertices.size(); ++i) if ((int)(i % nxv) < 2) p.push_back((uint32_t)i); return p; };
        for (int n : {8, 16}) { GarmentMesh m = grid(n, n, 0.05, 0.05); cases.push_back({"grid_" + std::to_string(n) + "x" + std::to_string(n) + "_square_5cm", m, pinCols(m, n)}); }
        for (double k : {2.0, 4.0, 8.0, 20.0}) { GarmentMesh m = grid(8, 8, 0.05, 0.05 / k); cases.push_back({"grid_8x8_dz=dx/" + std::to_string((int)k) + (k >= 20 ? "_sliver_alt2.5mm" : ""), m, pinCols(m, 8)}); }
        for (int m : {6, 12, 24}) {
            GarmentMesh g = fan(m, 0.1); std::vector<uint32_t> ring; for (int i = 1; i <= m; ++i) ring.push_back(i);
            cases.push_back({"fan_valence" + std::to_string(m) + "_ring_pinned", g, ring});
            cases.push_back({"fan_valence" + std::to_string(m) + "_free", g, {}});
        }
        struct Mat { double K, B; } mats[] = {{650, 1e-6}, {650, 5e-3}, {650, 1.0}, {1e5, 5e-3}, {10, 1e-4}};
        for (auto& c : cases) for (auto& mt : mats) for (double h : {1.0 / 240, 1.0 / 3840}) {
            XPBDClothSolver s; XPBDClothSolver::OrthotropicMaterialInput o; o.density_kg_m2 = 0.225f;
            o.stretch_warp_N_m = o.stretch_weft_N_m = o.shear_stiffness_N_m = (float)mt.K; o.bending_warp_Nm = o.bending_weft_Nm = (float)mt.B;
            s.initFromOrthotropicPhysicalProperties(c.mesh, o); for (uint32_t p : c.pins) s.pin(p);
            json extra = {{"K", mt.K}, {"B", mt.B}, {"init", "orthotropic_physical"}, {"min_altitude_m", meshStats(c.mesh, s)["min_triangle_altitude_m"]},
                          {"bending_constraints", s.bendingConstraints.size()}};
            for (int keep : {0, 1, 2}) { if (keep != 0 && !(mt.K == 650 && mt.B == 5e-3)) continue; emitRow(out, c.label, c.mesh, s, h, keep, extra); }
        }
    } else if (mode == "cantilever") {   // the EXACT meshes/material/substep of the empirical divergence-boundary runs
        for (int nx : {8, 16}) {
            int nz = nx / 2; SpecimenGeometry g; g.length_m = 0.30f; g.width_m = 0.15f; g.lengthSegments = nx; g.widthSegments = nz;
            GarmentMesh m = FabricCalibrationRunner::createRectangularSpecimenMesh(g);
            XPBDClothSolver s; XPBDClothSolver::OrthotropicMaterialInput o; o.density_kg_m2 = 0.225f;
            o.stretch_warp_N_m = o.stretch_weft_N_m = o.shear_stiffness_N_m = 650.f; o.bending_warp_Nm = o.bending_weft_Nm = 5e-3f;
            s.initFromOrthotropicPhysicalProperties(m, o);
            for (size_t i = 0; i < m.vertices.size(); ++i) if ((int)(i % (nx + 1)) < 2) s.pin((uint32_t)i);
            for (int keep : {0, 1, 2}) emitRow(out, "cantilever_nx" + std::to_string(nx) + "_0.30x0.15", m, s, 1.0 / 240, keep, {{"K", 650.0}, {"B", 5e-3}, {"init", "orthotropic_physical"}});
        }
    } else if (mode == "garment") {
        BasicTShirtPatternGenerator tg; GarmentParameters tp; Garment tshirt = tg.generate(tp); GarmentMesh tm = GarmentMeshBuilder::buildCombinedMesh(tshirt);
        BasicSkirtPatternGenerator sg; SkirtParameters sp; Garment skirt = sg.generate(sp); GarmentMesh sm = GarmentMeshBuilder::buildCombinedMesh(skirt);
        for (int which = 0; which < 2; ++which) {
            const GarmentMesh& m = which == 0 ? tm : sm; std::string name = which == 0 ? "tshirt" : "skirt";
            float pinY = which == 0 ? 1.60f : 0.90f;
            for (int init = 0; init < 2; ++init) {     // 0: test_garment Case-10 initialiser (fixed compliance, 0.01 kg/vertex); 1: physical properties
                XPBDClothSolver s;
                if (init == 0) s.initFromMesh(m, 1e-7f, 1e-5f, 0.01f);
                else { XPBDClothSolver::OrthotropicMaterialInput o; o.density_kg_m2 = 0.225f; o.stretch_warp_N_m = o.stretch_weft_N_m = o.shear_stiffness_N_m = 650.f; o.bending_warp_Nm = o.bending_weft_Nm = 5e-3f; s.initFromOrthotropicPhysicalProperties(m, o); }
                for (size_t i = 0; i < m.vertices.size(); ++i) if (m.vertices[i].y > pinY) s.pin((uint32_t)i);
                json extra = {{"init", init == 0 ? "initFromMesh_case10" : "orthotropic_physical"}, {"stats", meshStats(m, s)}};
                for (double h : {1.0 / 240, 1.0 / 960}) emitRow(out, name, m, s, h, 0, extra);
            }
        }
    }
    std::printf("%s\n", out.dump(1).c_str());
    return 0;
}
