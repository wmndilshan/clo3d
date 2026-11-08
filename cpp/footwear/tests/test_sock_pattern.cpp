// Sock pattern and fit on the SMPL avatar: real panels and seams, L-shaped development at the heel, seam compatibility,
// elastic fit through the ordinary cloth pipeline, cuff binding, no global setting touched.
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/SockGarments.h"
#include <chrono>
#include <cstdio>

using namespace clo3d;

namespace {
float polylineLength(const std::vector<Vec2>& p) {
    float l = 0.0f;
    for (size_t k = 1; k < p.size(); ++k) l += glm::length(p[k] - p[k - 1]);
    return l;
}
}

int main() {
    // The generator alone: an isolated, purely geometric check of the development.
    {
        // A developable half cylinder flattens into a rectangle.
        std::vector<std::vector<Vec3>> cyl;
        for (int r = 0; r < 8; ++r) {
            cyl.emplace_back();
            for (int c = 0; c < 7; ++c) { const float a = 3.14159265f * static_cast<float>(c) / 6.0f; cyl.back().push_back(Vec3(0.05f * std::cos(a), -0.02f * static_cast<float>(r), 0.05f * std::sin(a))); }
        }
        SockDevelopment d = SockPatternGenerator::develop(cyl, std::vector<float>(8, 1.0f), 1.0f);
        std::printf("METRIC develop_cylinder flips=%zu strain_rms=%.4f strain_max=%.4f\n", d.flippedTriangles, d.strainRms, d.strainMax);
        CLO3D_CHECK(d.flippedTriangles == 0 && d.strainMax < 0.03f);   // 30-degree chords on the diagonals: not zero
        CLO3D_CHECK(std::abs(polylineLength(d.outline().front) - 0.14f) < 0.002f);
        // A negative ease narrows the panel, not its length.
        SockDevelopment e = SockPatternGenerator::develop(cyl, std::vector<float>(8, 0.9f), 1.0f);
        CLO3D_CHECK(glm::length(e.at(0, 6) - e.at(0, 0)) < 0.93f * glm::length(d.at(0, 6) - d.at(0, 0)));
        CLO3D_CHECK(std::abs(polylineLength(e.outline().front) - 0.14f) < 0.01f);
        Garment g;
        SockPatternGenerator::appendSock(g, d.outline(), d.outline(), "test");
        CLO3D_CHECK(g.panels.size() == 2 && g.seams.size() == 3);
    }

    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));

    for (SockStyle style : {SockStyle::Ankle, SockStyle::Crew, SockStyle::KneeHigh, SockStyle::NoShow}) {
        const SockFit fit = SockFit::forStyle(style);
        const SockDesign design;
        const auto t0 = std::chrono::steady_clock::now();
        SockBuild b = SockGarments::build(style, fit, design, body.renderMesh, body.rig);
        const double buildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (!b.ok) std::printf("build error: %s\n", b.error.c_str());
        CLO3D_CHECK(b.ok);
        // Topology: 4 panels (2 per foot), 6 seams; every seam paired, no missing boundary segment.
        CLO3D_CHECK(b.pattern.panels.size() == 4 && b.pattern.seams.size() == 6);
        CLO3D_CHECK(b.sewn.seamsBuilt == 6 && b.sewn.missingBoundarySegments == 0);
        CLO3D_CHECK(b.sewn.warnings.empty());
        CLO3D_CHECK(!b.sewn.sewing.empty());
        // A real L-shaped panel: the back edge (with the heel) is longer than the front edge, and nothing folded.
        float devRms = 0.0f, devMax = 0.0f;
        for (const SockFootBuild& f : b.feet)
            for (int h = 0; h < 2; ++h) {
                CLO3D_CHECK(polylineLength(f.outline[h].back) > polylineLength(f.outline[h].front));
                CLO3D_CHECK(f.development[h].flippedTriangles == 0);
                devRms = std::max(devRms, f.development[h].strainRms);
                devMax = std::max(devMax, f.development[h].strainMax);
            }
        // Flat seam partners: reported. The heel has no exact development, so they differ by its residual; the flat layout
        // is the cut outline, and the rest state is the shaped knit.
        float worstMismatch = 0.0f;
        for (const SockFootBuild& f : b.feet) {
            const float fa = polylineLength(f.outline[0].front), fb = polylineLength(f.outline[1].front);
            const float ba = polylineLength(f.outline[0].back), bb = polylineLength(f.outline[1].back);
            worstMismatch = std::max({worstMismatch, std::abs(fa - fb) / std::max(fa, fb), std::abs(ba - bb) / std::max(ba, bb)});
        }
        // The rest state is not the flat layout, and its ease shortens it against the placement.
        CLO3D_CHECK(b.planarPattern.vertices.size() == b.sewn.flatMesh.vertices.size());
        for (const Vec3& v : b.planarPattern.vertices) CLO3D_CHECK(v.z == 0.0f);
        // Arrangement: the seams start closed, on the ring.
        float maxPlacedGap = 0.0f;
        for (const SewingPair& s : b.sewn.sewing) if (s.seam % 3 != 2) maxPlacedGap = std::max(maxPlacedGap, glm::length(b.sewn.placedMesh.vertices[s.a] - b.sewn.placedMesh.vertices[s.b]));
        // Regions: toe, heel and cuff exist on both feet; each triangle in exactly one list.
        size_t listed = 0;
        for (const auto& foot : b.regionIndices) {
            for (SockRegion r : {SockRegion::Main, SockRegion::Cuff, SockRegion::Heel, SockRegion::Toe}) CLO3D_CHECK(!foot[static_cast<size_t>(r)].empty());
            for (const auto& list : foot) listed += list.size();
        }
        CLO3D_CHECK(listed == b.sewn.flatMesh.indices.size());
        // Left sock on the left foot, right on the right, particle by particle.
        for (size_t i = 0; i < b.sewn.placedMesh.vertices.size(); ++i) {
            const size_t foot = b.sewn.vertexPanel[i] / 2;
            CLO3D_CHECK(foot == 0 ? b.sewn.placedMesh.vertices[i].x > 0.0f : b.sewn.placedMesh.vertices[i].x < 0.0f);
        }

        // Fit through the existing simulation.
        GarmentSimulation sim;
        collider.snapToCurrent();
        CLO3D_CHECK(sim.setupSewn(b.sewn, collider, b.sim));
        const FitReport r = sim.fit(b.fit);
        const StrainStats st = r.strain;
        std::printf("METRIC sock_fit style=%s particles=%zu tris=%zu sewing=%zu build_ms=%.0f fit_ms=%.0f fit_steps=%d converged=%d seam_gap_mm=%.2f placed_gap_mm=%.2f seam_mismatch_pct=%.2f dev_strain_rms=%.3f dev_strain_max=%.3f "
                    "inside=%zu/%zu depth_mm=%.2f stretch_p95=%.3f stretch_max=%.3f compression_max=%.3f attachments=%zu initial_resolved=%zu\n",
                    sockStyleKey(style), b.particleCount(), b.sewn.flatMesh.indices.size() / 3, b.sewn.sewing.size(), buildMs, r.milliseconds, r.steps, r.converged, r.maxSeamGap * 1e3f,
                    maxPlacedGap * 1e3f, worstMismatch * 100.0f, devRms, devMax, r.penetration.penetrating, r.penetration.particles, r.penetration.maxDepth * 1e3f, st.p95, st.max, st.maxCompression, r.attachments, r.initialPenetrationsResolved);
        std::fflush(stdout);
        CLO3D_CHECK(r.finite);
        CLO3D_CHECK(maxPlacedGap < 1e-5f);        // front and back seam partners start together (the toe seam closes in the fit)
        CLO3D_CHECK(r.maxSeamGap < 0.004f);
        CLO3D_CHECK(r.penetration.penetratingFraction() <= 0.02f);
        CLO3D_CHECK(r.penetration.maxDepth < 0.008f);
        CLO3D_CHECK(st.p95 < 0.20f);
        // The sock holds at the cuff only: free cloth everywhere else.
        CLO3D_CHECK(r.attachments > 0 && r.attachments < b.particleCount() / 4);
        size_t free = 0;
        for (float w : sim.solver().invMass) if (w > 0.0f) ++free;
        CLO3D_CHECK(free + r.attachments == b.particleCount());
        // The sock actually covers the foot: toe within 3 cm of the tip and heel behind the ankle.
        for (const SockFootBuild& f : b.feet) {
            float maxZ = -1e9f, minZ = 1e9f;
            const FootFrame& fr = f.measurements.frame;
            for (size_t i = 0; i < sim.solver().positions.size(); ++i) {
                if (b.sewn.vertexPanel[i] / 2 != static_cast<size_t>(fr.side)) continue;
                const Vec3 l = fr.toLocal(sim.solver().positions[i]);
                maxZ = std::max(maxZ, l.z); minZ = std::min(minZ, l.z);
            }
            CLO3D_CHECK(maxZ > f.measurements.length - 0.03f);
            CLO3D_CHECK(minZ < 0.02f);
        }
        // Heights ordered by style.
    }
    // Deterministic construction.
    const SockFit fit;
    const SockDesign design;
    const SockBuild x = SockGarments::build(SockStyle::Ankle, fit, design, body.renderMesh, body.rig);
    const SockBuild y = SockGarments::build(SockStyle::Ankle, fit, design, body.renderMesh, body.rig);
    CLO3D_CHECK(x.sewn.placedMesh.vertices == y.sewn.placedMesh.vertices && x.sewn.flatMesh.indices == y.sewn.flatMesh.indices);
    // Heights ordered by style.
    const FootMeasurements& m = x.feet[0].measurements;
    CLO3D_CHECK(SockGarments::cuffHeight(SockStyle::Ankle, m, fit) < SockGarments::cuffHeight(SockStyle::Crew, m, fit));
    CLO3D_CHECK(SockGarments::cuffHeight(SockStyle::Crew, m, fit) < SockGarments::cuffHeight(SockStyle::KneeHigh, m, fit));
    CLO3D_CHECK(SockGarments::cuffHeight(SockStyle::KneeHigh, m, fit) < m.kneeLocal.y);
    std::printf("test_sock_pattern OK\n");
    return 0;
}
