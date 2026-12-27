// XPBDMembrane: warp, weft and shear of a triangle as separate properties (phase 20).
//   1. pure shear, warp and weft stretch cost exactly their own stiffness, however the mesh lies in the cloth; springs do not
//   2. the force is the slope of the energy, and does not turn or push the triangle as a whole
//   3. turning the cloth costs nothing
//   4. a strip hanging from one end stretches by its weight as the closed form says: along the warp, the weft and the bias
#include "physics/XPBDClothSolver.h"
#include "core/TestCheck.h"
#include <cstdio>

using namespace clo3d;
namespace {
constexpr float Kw = 900.0f, Kf = 400.0f, G = 60.0f;

struct Sheet { std::vector<Vec2> flat; std::vector<uint32_t> I; };
Sheet sheet(int nx, int ny, float cell, bool other) {
    Sheet s;
    for (int y = 0; y <= ny; ++y) for (int x = 0; x <= nx; ++x) s.flat.push_back(Vec2(cell * x, cell * y));
    for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) {
        const uint32_t a = y * (nx + 1) + x, b = a + 1, c = a + nx + 1, d = c + 1;
        if (other) s.I.insert(s.I.end(), {a, b, d, a, d, c}); else s.I.insert(s.I.end(), {a, b, c, b, d, c});
    }
    return s;
}
std::vector<XPBDMembraneData> membranes(const Sheet& s, const Vec2& grain) {
    std::vector<XPBDMembraneData> out;
    for (size_t t = 0; t < s.I.size(); t += 3) {
        XPBDMembraneData m;
        CLO3D_CHECK(membrane::make({s.I[t], s.I[t + 1], s.I[t + 2]}, {s.flat[s.I[t]], s.flat[s.I[t + 1]], s.flat[s.I[t + 2]]}, grain, Kw, Kf, G, m));
        out.push_back(m);
    }
    return out;
}
GarmentMesh mesh(const Sheet& s) {
    GarmentMesh m;
    for (const Vec2& p : s.flat) { m.vertices.push_back(Vec3(p.x, p.y, 0)); m.uvs.push_back(p); }
    m.indices = s.I;
    return m;
}

void ownStiffness() {
    const float e = 0.02f;
    struct Case { const char* name; Vec3 x, y; float expected; };   // where the pattern directions go, warp along x
    for (const Case& c : {Case{"warp", {1 + e, 0, 0}, {0, 1, 0}, Kw}, Case{"weft", {1, 0, 0}, {0, 1 + e, 0}, Kf}, Case{"shear", {std::cos(e / 2), std::sin(e / 2), 0}, {std::sin(e / 2), std::cos(e / 2), 0}, G}}) {
        float spring[2];
        for (bool other : {false, true}) {
            const Sheet s = sheet(4, 4, 0.02f, other);
            std::vector<Vec3> x;
            for (const Vec2& p : s.flat) x.push_back(p.x * c.x + p.y * c.y);
            float energy = 0.0f, area = 0.0f;
            for (const auto& m : membranes(s, Vec2(1, 0))) { energy += membrane::energy(m, x); area += m.area; }
            const float K = 2.0f * energy / (area * e * e);
            CLO3D_CHECK(std::fabs(K / c.expected - 1.0f) < 0.02f);
            XPBDClothSolver v;
            XPBDClothSolver::OrthotropicMaterialInput mat;
            mat.stretch_warp_N_m = Kw; mat.stretch_weft_N_m = Kf; mat.shear_stiffness_N_m = G;
            v.initFromOrthotropicPhysicalProperties(mesh(s), mat);
            float sum = 0.0f;
            for (const auto& d : v.distanceConstraints) { const float dl = glm::length(x[d.p1] - x[d.p2]) - d.restLength; sum += 0.5f * dl * dl / d.compliance; }
            spring[other] = 2.0f * sum / (area * e * e);
        }
        std::printf("STIFFNESS %-5s asked %.0f N/m: per triangle exact, springs %.0f N/m\n", c.name, c.expected, spring[0]);
    }
}

void forces() {
    const Sheet s = sheet(1, 1, 0.03f, false);
    const auto ms = membranes(s, glm::normalize(Vec2(0.8f, 0.3f)));
    std::vector<Vec3> x{{0, 0, 0}, {0.031f, 0.002f, 0.004f}, {-0.003f, 0.028f, 0.006f}, {0.033f, 0.034f, -0.002f}};
    for (const auto& m : ms) {
        std::vector<Vec3> f(4, Vec3(0));
        membrane::addForce(m, x, f, false);
        Vec3 sum(0.0f), turn(0.0f);
        for (int k = 0; k < 4; ++k) { sum += f[k]; turn += glm::cross(x[k], f[k]); }
        CLO3D_CHECK(glm::length(sum) < 1e-4f && glm::length(turn) < 1e-5f);
        for (uint32_t v : m.v) for (int a = 0; a < 3; ++a) {
            auto up = x, down = x;
            up[v][a] += 1e-4f; down[v][a] -= 1e-4f;
            const float slope = (membrane::energy(m, up) - membrane::energy(m, down)) / 2e-4f;
            CLO3D_CHECK(std::fabs(f[v][a] + slope) < 0.02f * (1.0f + std::fabs(slope)));
        }
    }
    const float a = 1.1f;   // turned in space
    for (size_t i = 0; i < x.size(); ++i) x[i] = Vec3(s.flat[i].x * std::cos(a) + 0.2f, s.flat[i].y, s.flat[i].x * std::sin(a));
    for (const auto& m : ms) CLO3D_CHECK(membrane::energy(m, x) < 1e-9f);
}

// Extension of a 10 x 40 cm strip under its own (raised) weight: rho g L^2 / (2 E), E of the direction it hangs in.
// On the bias, without Poisson's effect in the thread frame: 1 / E = (1 / Kw + 1 / Kf + 1 / G) / 4.
void hanging() {
    const float L = 0.4f;
    struct Case { const char* name; Vec2 grain; float E, density; };
    for (const Case& c : {Case{"warp", {0, 1}, Kw, 4.0f}, Case{"weft", {1, 0}, Kf, 2.0f}, Case{"bias", {1, 1}, 4.0f / (1 / Kw + 1 / Kf + 1 / G), 0.8f}}) {
        const Sheet s = sheet(5, 20, 0.02f, false);
        XPBDClothSolver v;
        v.initFromPhysicalProperties(mesh(s), c.density, 1000.0f, 1e-6f);
        v.membranes = membranes(s, c.grain);
        v.springActive.assign(v.distanceConstraints.size(), 0);
        v.selfCollisionEnabled = false;
        v.analyticBendingGradient = true;
        v.substeps = 20;
        v.iterationsPerSubstep = 10;
        const uint32_t top = 20 * 6;
        for (uint32_t k = 0; k < 6; ++k) v.pin(top + k);
        for (int f = 0; f < 120; ++f) { v.step(1.0f / 60.0f); for (auto& u : v.velocities) u *= 0.9f; }
        float low = 0.0f;
        for (int k = 1; k < 5; ++k) low += v.positions[k].y / 4.0f;
        const float expected = c.density * 9.81f * L * L / (2.0f * c.E);
        std::printf("HANGING %s: %.2f mm, closed form %.2f mm\n", c.name, -1000 * low, 1000 * expected);
        CLO3D_CHECK(std::fabs(-low / expected - 1.0f) < 0.10f);   // the pinned end cannot narrow, and the strip has a width
    }
}
}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    ownStiffness(); forces(); hanging();
    std::printf("test_xpbd_membrane passed\n");
    return 0;
}
