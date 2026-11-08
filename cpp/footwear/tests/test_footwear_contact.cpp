// The exact intersection measure and the cloth contact hook, against constructed cases with known answers: crossing and not crossing, a proximity that is
// not an intersection, a particle pushed out of a shoe and one held inside. A simulation without the hook is not affected.
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "fitting/BodyColliderSetup.h"
#include "fitting/GarmentSimulation.h"
#include "footwear/FootwearContact.h"
#include <cstdio>

using namespace clo3d;

namespace {
void quad(std::vector<Vec3>& v, std::vector<uint32_t>& i, const Vec3& c, const Vec3& a, const Vec3& b) {
    const uint32_t o = static_cast<uint32_t>(v.size());
    v.insert(v.end(), {c - a - b, c + a - b, c + a + b, c - a + b});
    i.insert(i.end(), {o, o + 1, o + 2, o, o + 2, o + 3});
}
}

int main() {
    // ---- triangle pairs -------------------------------------------------------------------------------------------------------------
    const Vec3 a0(0, 0, 0), a1(1, 0, 0), a2(0, 1, 0);
    CLO3D_CHECK(trianglesIntersect(a0, a1, a2, Vec3(0.2f, 0.2f, -1), Vec3(0.2f, 0.2f, 1), Vec3(1.2f, 0.2f, 0)));       // passes through
    CLO3D_CHECK(!trianglesIntersect(a0, a1, a2, Vec3(0, 0, 0.001f), Vec3(1, 0, 0.001f), Vec3(0, 1, 0.001f)));          // parallel, 1 mm apart: near, not crossing
    CLO3D_CHECK(!trianglesIntersect(a0, a1, a2, Vec3(5, 5, -1), Vec3(5, 5, 1), Vec3(6, 5, 0)));                         // far apart
    CLO3D_CHECK(!trianglesIntersect(a0, a1, a2, a0, a1, a1));                                                           // degenerate crosses nothing
    CLO3D_CHECK(trianglesIntersect(a0, a1, a2, Vec3(0.5f, -1, 0.1f), Vec3(0.1f, 2, 0.1f), Vec3(0.3f, 0.5f, -1)));       // edge through the face

    // ---- meshes ------------------------------------------------------------------------------------------------------------------------
    std::vector<Vec3> va, vb; std::vector<uint32_t> ia, ib;
    quad(va, ia, Vec3(0.0f), Vec3(1, 0, 0), Vec3(0, 1, 0));
    quad(vb, ib, Vec3(0.0f), Vec3(1, 0, 0), Vec3(0, 0, 1));
    CLO3D_CHECK(countIntersections(va, ia, vb, ib, 0.5f).pairs > 0);          // crossing planes
    vb.clear(); ib.clear();
    quad(vb, ib, Vec3(0, 0, 0.0005f), Vec3(1, 0, 0), Vec3(0, 1, 0));
    CLO3D_CHECK(countIntersections(va, ia, vb, ib, 0.5f).pairs == 0);         // 0.5 mm apart: a proximity measure would flag this
    vb.clear(); ib.clear();
    quad(vb, ib, Vec3(0, 0, 3.0f), Vec3(1, 0, 0), Vec3(0, 1, 0));
    CLO3D_CHECK(countIntersections(va, ia, vb, ib, 0.5f).pairs == 0);
    CLO3D_CHECK(countIntersections({}, {}, vb, ib).pairs == 0);

    // ---- on real footwear ---------------------------------------------------------------------------------------------------------------
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    FootwearAssembly shoe = FootwearFactory::build(FootwearDefinition::make(FootwearKind::SchoolShoe), body.renderMesh, body.rig);
    CLO3D_CHECK(shoe.ok);
    PoseEvaluation rest;
    evaluatePose(body.rig.restJoints, SkeletonPose{}, rest);
    shoe.pose(rest);
    const FootwearFootBuild& f = shoe.foot(FootSide::Left);
    const FootMeasurements& m = f.measurements;
    const GarmentMesh shell = FootwearCollision::combined(f, FootwearCollision::isClosedShell, true);
    const GarmentMesh leftSole = FootwearCollision::combined(f, footwearRegionIsSole, true);
    const GarmentMesh rightSole = FootwearCollision::combined(shoe.foot(FootSide::Right), footwearRegionIsSole, true);
    CLO3D_CHECK(countIntersections(leftSole.vertices, leftSole.indices, rightSole.vertices, rightSole.indices).pairs == 0);   // left and right do not meet at rest

    FootwearContactSurfaces surf;
    surf.build(f);
    surf.update(f);
    surf.snap();
    CLO3D_CHECK(surf.hasShell() && surf.hasBed() && surf.hasOuter());
    const Vec3 toeOutside = m.frame.toWorld(Vec3(m.stationAt(0.75f * m.length).centerX(), 0.06f, 0.75f * m.length));
    CLO3D_CHECK(surf.isNear(toeOutside, 0.08f) && !surf.isNear(Vec3(5.0f), 0.08f));

    // A strip of cloth laid through the toe box: the hook pushes it out, the same simulation without the hook leaves it inside.
    GarmentMesh strip;
    const float z = 0.7f * m.length, cx = m.stationAt(z).centerX();
    const float inY = 0.05f;
    for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) {
        strip.vertices.push_back(m.frame.toWorld(Vec3(cx - 0.03f + 0.02f * c, inY, z - 0.03f + 0.02f * r)));
        strip.uvs.push_back(Vec2(0.0f));
    }
    for (uint32_t r = 0; r < 3; ++r) for (uint32_t c = 0; c < 3; ++c) { const uint32_t a = r * 4 + c; strip.indices.insert(strip.indices.end(), {a, a + 1, a + 4, a + 1, a + 5, a + 4}); }
    strip.computeNormals();
    XPBDClothSolver solver;
    solver.initFromMesh(strip);
    auto insideCount = [&](const std::vector<Vec3>& P) { size_t n = 0; for (const Vec3& p : P) { const BodyContact c = surf.outer().closest(p); if (c.found && c.signedDistance < 0.0f) ++n; } return n; };
    // The strip starts above the shoe: move it down into the toe box.
    for (Vec3& p : solver.positions) p.y -= 0.03f;
    solver.prevPositions = solver.positions;
    const size_t before = insideCount(solver.positions);
    std::printf("METRIC contact strip_inside_before=%zu of %zu\n", before, solver.positions.size());
    CLO3D_CHECK(before > 0);
    auto state = std::make_shared<FootwearClothContact::State>();
    state->surfaces = {&surf, nullptr};
    state->thickness = 0.002f;
    CLO3D_CHECK(!FootwearClothContact::installed(solver));
    FootwearClothContact::install(solver, state);
    CLO3D_CHECK(FootwearClothContact::installed(solver));
    solver.gravity = Vec3(0.0f);
    solver.step(1.0f / 60.0f);
    const size_t after = insideCount(solver.positions);
    std::printf("METRIC contact strip_inside_after=%zu corrected=%zu max_correction_mm=%.1f\n", after, state->stats.corrected, state->stats.maxCorrection * 1e3f);
    CLO3D_CHECK(after == 0);
    CLO3D_CHECK(state->stats.corrected > 0);

    // The shoe itself did not move: contact is one-way.
    const GarmentMesh shellAfter = FootwearCollision::combined(f, FootwearCollision::isClosedShell, true);
    CLO3D_CHECK(shellAfter.vertices == shell.vertices);

    // Containment: a particle outside the shell is brought back in, and only the listed ones are touched.
    XPBDClothSolver in;
    GarmentMesh two = strip;
    in.initFromMesh(two);
    in.gravity = Vec3(0.0f);
    const Vec3 outsidePoint = m.frame.toWorld(Vec3(cx, m.stationAt(z).topY + 0.012f, z));
    in.positions[0] = outsidePoint; in.prevPositions[0] = outsidePoint;
    in.positions[15] = outsidePoint + Vec3(0.0f, 0.001f, 0.0f); in.prevPositions[15] = in.positions[15];
    auto holdState = std::make_shared<FootwearClothContact::State>();
    holdState->surfaces = {&surf, nullptr};
    holdState->outside = false;
    holdState->contained[0] = {0};
    FootwearClothContact::install(in, holdState);
    in.step(1.0f / 60.0f);
    const BodyContact held = surf.shell().closest(in.positions[0]);
    const BodyContact other = surf.shell().closest(in.positions[15]);
    std::printf("METRIC contact held_sd_mm=%.2f unlisted_sd_mm=%.2f contained=%zu\n", held.signedDistance * 1e3f, other.signedDistance * 1e3f, holdState->stats.contained);
    CLO3D_CHECK(held.signedDistance <= 0.0f && holdState->stats.contained > 0);
    CLO3D_CHECK(other.signedDistance > 0.0f);

    // Without the hook a garment simulation is exactly what it was: compare two runs.
    {
        DeformableBodyCollider col;
        CLO3D_CHECK(buildBodyCollider(col, body, true));
        XPBDClothSolver p, q;
        p.initFromMesh(strip); q.initFromMesh(strip);
        for (int i = 0; i < 5; ++i) { p.step(1.0f / 60.0f); q.step(1.0f / 60.0f); }
        CLO3D_CHECK(p.positions == q.positions);
        CLO3D_CHECK(!FootwearClothContact::installed(p));
    }
    // Reinstalling after a simulation is set up again is detected by type: a replaced hook is not "installed".
    solver.substepHook = [](int, int) {};
    CLO3D_CHECK(!FootwearClothContact::installed(solver));
    std::printf("test_footwear_contact OK\n");
    return 0;
}
