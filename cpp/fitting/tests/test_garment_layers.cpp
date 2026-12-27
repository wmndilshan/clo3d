// Garments worn over one another (phase 19): a top over a skirt with a doubled, zipped waistband.
//   1. a waistband edge between the points of the top: the contact of the outer cloth with the inner garment's points keeps it
//      under the top; the contact of the top's own points alone lets it through
//   2. the outfit fits with no triangle of one garment through the other, seams closed, nothing in the body
#include "MotionClothHarness.h"
#include "fitting/GarmentInspector.h"
#include "fitting/OutfitBuilder.h"
#include "fitting/PatternCommands.h"
#include <cstdio>

using namespace clo3d;
using namespace clo3d::test;
using J = nlohmann::json;

namespace {

// Pairs of triangles of different garments that pass through each other.
size_t crossings(const std::vector<Vec3>& X, const std::vector<uint32_t>& I, const std::vector<uint8_t>& layer) {
    const size_t nt = I.size() / 3;
    size_t n = 0;
    auto lo = [&](size_t t) { return glm::min(glm::min(X[I[3 * t]], X[I[3 * t + 1]]), X[I[3 * t + 2]]); };
    auto hi = [&](size_t t) { return glm::max(glm::max(X[I[3 * t]], X[I[3 * t + 1]]), X[I[3 * t + 2]]); };
    for (size_t t = 0; t < nt; ++t)
        for (size_t u = t + 1; u < nt; ++u) {
            if (layer[I[3 * t]] == layer[I[3 * u]] || glm::any(glm::greaterThan(lo(t), hi(u))) || glm::any(glm::greaterThan(lo(u), hi(t)))) continue;
            clearance::D3 A[3], B[3];
            for (size_t k = 0; k < 3; ++k) { A[k] = clearance::dv(X[I[3 * t + k]]); B[k] = clearance::dv(X[I[3 * u + k]]); }
            n += clearance::triangleTriangle(A, B) == clearance::Hit::Cross;
        }
    return n;
}

void edgeUnderCloth() {
    // Inner: a strip whose upper edge ends at y = 0. Outer: one large triangle pair lying 2 mm behind the strip's face there.
    std::vector<Vec3> X = {{-0.02f, -0.03f, 0}, {0.02f, -0.03f, 0}, {0.02f, 0, 0}, {-0.02f, 0, 0},
                           {-0.05f, -0.05f, 0.004f}, {0.05f, -0.05f, 0.004f}, {0.05f, 0.05f, -0.008f}, {-0.05f, 0.05f, -0.008f}};
    GarmentMesh flat;
    flat.vertices = X;
    flat.indices = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
    const std::vector<uint8_t> layer = {0, 0, 0, 0, 1, 1, 1, 1};
    const std::vector<float> w = {0, 0, 0, 0, 1, 1, 1, 1};   // the inner strip is held
    auto after = [&](bool innerPoints) {
        ClothCollisionConfig cfg;
        cfg.layerPairs = {{0, 1, 0.006f}};
        cfg.layerInnerPoints = innerPoints;
        ClothTriangleCollision c;
        c.setup(flat.indices, flat.vertices, std::vector<uint32_t>(layer.begin(), layer.end()), layer, X, std::vector<Vec3>(X.size(), Vec3(0, 0, 1)), cfg);
        std::vector<Vec3> P = X, P0 = X;
        for (int k = 0; k < 20; ++k) c.solve(P, P0, w, 1.0f / 480.0f);
        return crossings(P, flat.indices, layer);
    };
    std::printf("EDGE crossings: at the start %zu, contact of the outer points only %zu, and of the inner points %zu\n", crossings(X, flat.indices, layer), after(false), after(true));
    CLO3D_CHECK(crossings(X, flat.indices, layer) > 0 && after(false) > 0 && after(true) == 0);
}

}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    edgeUnderCloth();
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    MotionController pose;
    pose.initialize(body.renderMesh, body.rig);
    pose.holdClipPose(MotionController::kAPoseClip);
    const auto joints = pose.evaluation().jointPositions;
    doc::DesignContext ctx;
    ctx.landmarks = &body.landmarks;
    ctx.aPoseJoints = &joints;
    doc::GarmentDocument d;
    const J skirt = {{"type", "skirt"}, {"waist_finish", "band"}, {"closure", "zip_back"}, {"darts", "waist"}, {"waist_ease", 0.03}, {"fabric", "denim"}};
    const J tee = {{"type", "top"}, {"sleeve_left", "short"}, {"sleeve_right", "short"}, {"fabric", "cotton_jersey"}};
    const auto made = doc::createOutfitDocument("Tee over a skirt", J::array({{{"style", "pattern"}, {"design", skirt}, {"layer", 0}}, {{"style", "pattern"}, {"design", tee}, {"layer", 1}}}), d, &ctx);
    if (!made.ok) std::printf("%s\n", made.errorMessage.c_str());
    CLO3D_CHECK(made.ok);
    d.simulation.selfCollision = d.simulation.pressedSeams = d.simulation.contactFriction = d.simulation.joinedSeams = d.simulation.movingFit = true;
    const outfit::Plan plan = outfit::plan(d, body.landmarks, joints, &body);
    CLO3D_CHECK(plan.ok);
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    outfit::poseColliderForOutfit(body, collider, plan.pose);
    const outfit::Result r = outfit::assemble(plan, collider);
    CLO3D_CHECK(r.ok && r.garment.sim.collision.layerInnerPoints && r.garment.sim.squeezedHalfway && r.garment.sim.bandRide.firmEdges.size() >= 2);
    for (const auto& e : r.garment.sim.bandRide.firmEdges) CLO3D_CHECK(e.rfind(r.parts[0].instanceId + ":", 0) == 0);
    GarmentSimulation sim;
    CLO3D_CHECK(sim.setupSewn(r.garment.sewn, collider, r.garment.sim));
    const FitReport fit = sim.fit(r.garment.fit);
    std::vector<std::string> names;
    for (const auto& p : r.parts) for (const auto& n : p.panelNames) names.push_back(n);
    const inspect::Report report = inspect::inspectFit(sim, collider, names, fit.converged);
    const size_t through = crossings(sim.solver().positions, sim.garment().flatMesh.indices, sim.garment().vertexLayer);
    std::printf("OUTFIT one garment through the other %zu, any cloth through cloth %zu, inside the body %zu, gap %.2f mm, stretch p95 %.1f %%, serious %zu\n", through, report.throughCloth,
                report.particlesInside, 1000 * report.seamGap, 100 * report.stretchP95, report.major());
    CLO3D_CHECK(through == 0 && report.particlesInside == 0 && report.seamGap < 0.004f && report.major() == 0);

    // The two settings of phase 20 reach the simulation of an outfit only when its document asks for them.
    CLO3D_CHECK(!r.garment.sim.crossingGuard && !r.garment.sim.triangleMembrane && !sim.crossingGuard().ready() && sim.solver().membranes.empty());
    for (const char* name : {"crossingGuard", "threadStretch"}) CLO3D_CHECK(doc::setParameter(d, name, true, false, "test", "test").valid);
    const outfit::Plan guardedPlan = outfit::plan(d, body.landmarks, joints, &body);
    CLO3D_CHECK(guardedPlan.ok);
    const outfit::Result guarded = outfit::assemble(guardedPlan, collider);
    CLO3D_CHECK(guarded.ok && guarded.garment.sim.crossingGuard && guarded.garment.sim.triangleMembrane);
    GarmentSimulation both;
    CLO3D_CHECK(both.setupSewn(guarded.garment.sewn, collider, guarded.garment.sim));
    CLO3D_CHECK(both.crossingGuard().ready() && !both.solver().membranes.empty());
    std::printf("test_garment_layers passed\n");
    return 0;
}
