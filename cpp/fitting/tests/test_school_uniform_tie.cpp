// School tie (SCHOOL_UNIFORM_TIE_IMPLEMENTATION.md): configurable geometry (length, width, knot), attachment only at
// the knot (kinematic cloth attachments to the frock at centre front), the blade free cloth with its own woven
// physical material and collision layer, and a free-blade response test: an impulse swings the blade, the knot stays
// put, the blade comes back to hang down the centre front.
#include "SchoolUniformHarness.h"

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    MotionController a;
    a.initialize(body.renderMesh, body.rig);
    a.holdClipPose(MotionController::kAPoseClip);
    const auto& J = a.evaluation().jointPositions;

    // Geometry: the tie panel outline follows the configuration.
    for (const auto& [len, wid, knotW] : {std::tuple{0.42f, 0.075f, 0.038f}, std::tuple{0.36f, 0.090f, 0.044f}}) {
        SchoolUniformConfig c;
        c.tieLength = len; c.tieWidth = wid; c.tieKnotWidth = knotW;
        const Garment g = SchoolUniformPatternGenerator::generate(SchoolUniformGarments::parameters(body.landmarks, J, c));
        const Panel& t = g.panels[SchoolUniformPatternGenerator::kTiePanelIndex];
        CLO3D_CHECK(t.id.value == SchoolUniformPatternGenerator::kTie && t.semanticEdges.size() == 1);
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, topW = 0.0f;
        for (int k = 0; k <= 4000; ++k) {
            const Vec2 q = t.semanticEdges[0].curve->evaluate(k / 4000.0f);
            x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y);
            if (q.y > -1e-4f) topW = std::max(topW, 2.0f * std::abs(q.x));
        }
        std::printf("METRIC tie_geometry length=%.4f width=%.4f knot_width=%.4f (config %.3f %.3f %.3f)\n", y1 - y0, x1 - x0, topW, len, wid, knotW);
        CLO3D_CHECK(std::abs((y1 - y0) - len) < 1e-3f && std::abs((x1 - x0) - wid) < 1e-3f && std::abs(topW - knotW) < 1e-3f);   // sampled outline
    }
    // No tie: no tie panel, no tie particles, no cloth attachments.
    {
        SchoolUniformConfig c;
        c.tie = false;
        const AvatarGarment g = SchoolUniformGarments::build(body.landmarks, J, c);
        CLO3D_CHECK(g.pattern.panels.size() == 11 && g.sewn.clothAttachments.empty());
        CLO3D_CHECK(SchoolUniformGarments::tieVertexBegin(g.sewn) == g.sewn.flatMesh.vertices.size());
    }

    const SchoolUniformConfig c;
    const AvatarGarment g = SchoolUniformGarments::build(body.landmarks, J, c);
    // Tie angle: the knot does not move, the blade tip does, and it is the wearer's left for a positive angle. A fit from
    // the angled placement stays finite; gravity is free to bring the blade back (reported, not a claim that it holds).
    {
        SchoolUniformConfig angled;
        angled.tieAngleDeg = 15.0f;
        const AvatarGarment ga = SchoolUniformGarments::build(body.landmarks, J, angled);
        const size_t t0 = SchoolUniformGarments::tieVertexBegin(g.sewn);
        CLO3D_CHECK(ga.sewn.placedMesh.vertices.size() == g.sewn.placedMesh.vertices.size());
        float knotMove = 0.0f, tipMove = 0.0f;
        size_t tipVertex = t0;
        for (size_t i = t0; i < g.sewn.flatMesh.vertices.size(); ++i) {
            if (g.sewn.flatMesh.vertices[i].y < g.sewn.flatMesh.vertices[tipVertex].y) tipVertex = i;
            if (g.sewn.flatMesh.vertices[i].y >= -c.tieKnotLength) knotMove = std::max(knotMove, glm::length(ga.sewn.placedMesh.vertices[i] - g.sewn.placedMesh.vertices[i]));
        }
        tipMove = ga.sewn.placedMesh.vertices[tipVertex].x - g.sewn.placedMesh.vertices[tipVertex].x;
        CLO3D_CHECK(knotMove < 1e-5f && tipMove > 0.04f);
        DeformableBodyCollider ca;
        CLO3D_CHECK(buildBodyCollider(ca, body, true));
        poseCollider(body, ca, MotionController::kAPoseClip);
        GarmentSimulation sa;
        CLO3D_CHECK(sa.setupSewn(ga.sewn, ca, ga.sim));
        const FitReport fa = sa.fit(ga.fit);
        CLO3D_CHECK(fa.finite);
        const float tipFitted = sa.solver().positions[tipVertex].x;
        std::printf("METRIC tie_angle deg=15 placed_tip_dx_mm=%.1f knot_move_mm=%.4f fitted_tip_x_mm=%.1f seam_gap_mm=%.3f penetrating=%zu\n",
                    tipMove * 1000.0f, knotMove * 1000.0f, tipFitted * 1000.0f, fa.maxSeamGap * 1000.0f, fa.penetration.penetrating);
    }
    const size_t tie0 = SchoolUniformGarments::tieVertexBegin(g.sewn), nv = g.sewn.flatMesh.vertices.size();
    CLO3D_CHECK(tie0 < nv);
    // Attachments: only knot vertices (flat y >= -knot length), each to a frock triangle near the centre front.
    size_t knotVerts = 0, attached = 0;
    for (size_t i = tie0; i < nv; ++i) knotVerts += g.sewn.flatMesh.vertices[i].y >= -c.tieKnotLength;
    for (const auto& att : g.sewn.clothAttachments) {
        CLO3D_CHECK(att.particle >= tie0);
        ++attached;
        CLO3D_CHECK(g.sewn.flatMesh.vertices[att.particle].y >= -c.tieKnotLength);
        CLO3D_CHECK(att.a < tie0 && att.b < tie0 && att.c < tie0);
        const float cx = (g.sewn.placedMesh.vertices[att.a].x + g.sewn.placedMesh.vertices[att.b].x + g.sewn.placedMesh.vertices[att.c].x) / 3.0f;
        CLO3D_CHECK(std::abs(cx) < 0.06f);
    }
    std::printf("METRIC tie_attachment tie_vertices=%zu knot_vertices=%zu attached=%zu\n", nv - tie0, knotVerts, attached);
    CLO3D_CHECK(attached == knotVerts && knotVerts >= 3 && (nv - tie0) > 5 * knotVerts);
    // Layer and material.
    for (size_t i = 0; i < nv; ++i) CLO3D_CHECK(g.sewn.vertexLayer[i] == (i >= tie0 ? 1 : 0));
    for (size_t t = 0; t < g.sewn.triangleMaterial.size(); ++t) CLO3D_CHECK(g.sewn.triangleMaterial[t] == (g.sewn.flatMesh.indices[3 * t] >= tie0 ? 1 : 0));
    const auto tieMat = FabricPresets::physical(FabricPresets::get(FabricPresetId::TieWoven));
    CLO3D_CHECK(g.sim.materials.size() == 2 && g.sim.materials[1].density == tieMat.density && g.sim.materials[1].stretchStiffness == tieMat.stretchStiffness &&
                g.sim.materials[1].bendingStiffness == tieMat.bendingStiffness);
    bool pair = false;
    for (const auto& lp : g.sim.collision.layerPairs) pair = pair || (lp.inner == 0 && lp.outer == 1);
    CLO3D_CHECK(pair);

    // Free blade: fit, then swing the blade with a lateral impulse in the held A-pose.
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, MotionController::kAPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    const FitReport fr = fitted.fit(g.fit);
    CLO3D_CHECK(fr.finite);
    GarmentSimulation sim;
    sim.copyStateFrom(fitted, collider);
    TieMonitor m;
    m.init(g.sewn, fitted);
    for (size_t i : m.blade()) CLO3D_CHECK(sim.solver().invMass[i] > 0.0f);
    const std::vector<Vec3> rest = sim.solver().positions;
    for (size_t i : m.blade()) {
        const float w = std::clamp(-g.sewn.flatMesh.vertices[i].y / c.tieLength, 0.0f, 1.0f);   // more at the tip
        sim.solver().velocities[i] = Vec3(1.2f * w, 0.0f, 0.0f);
    }
    float swingRest = 0.0f;
    {
        TieMonitor rest0;
        rest0.init(g.sewn, fitted);
        rest0.frame(fitted, collider, J, 0.0f);
        swingRest = rest0.result().maxSwingDeg;
    }
    float maxBlade = 0.0f, swingEnd = 0.0f;
    for (int f = 0; f < 150; ++f) {
        const ClothFrameMetrics fm = sim.step(1.0f / 60.0f, false);
        CLO3D_CHECK(fm.finite);
        m.frame(sim, collider, J, (f + 1) / 60.0f);
        for (size_t i : m.blade()) maxBlade = std::max(maxBlade, glm::length(sim.solver().positions[i] - rest[i]));
    }
    {
        TieMonitor end;
        end.init(g.sewn, fitted);
        end.frame(sim, collider, J, 0.0f);
        swingEnd = end.result().maxSwingDeg;
    }
    const TieResult& t = m.result();
    printTie("impulse", "A-pose", t, t.within(TieLimits{}));
    std::printf("METRIC tie_impulse blade_max_displacement_mm=%.1f swing_rest_deg=%.1f swing_end_deg=%.1f\n", maxBlade * 1000.0f, swingRest, swingEnd);
    CLO3D_CHECK(t.finite && maxBlade > 0.01f);           // the blade moves (not rigid)
    CLO3D_CHECK(t.maxKnotDrift < 0.005f);                // the knot stays at the collar
    CLO3D_CHECK(swingEnd < swingRest + 5.0f);            // and the blade hangs back to its rest swing
    std::printf("PASS: school tie\n");
    return 0;
}
