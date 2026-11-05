// Layered saree outfit (PETTICOAT_AND_SAREE_TUCK.md, PER_GARMENT_MATERIALS.md, SAREE_LAYER_COLLISION.md,
// ASYNC_OUTFIT_BUILD.md): petticoat construction and fit, saree tuck on the petticoat, per-garment / per-panel
// materials, collision matrix, outfit format v2 + v1 compatibility, background build job (progress, cancellation,
// failure, equality with the synchronous build).
#include "MotionClothHarness.h"
#include "fitting/OutfitBuildJob.h"
#include "fitting/PetticoatGarments.h"
#include "fitting/SareeOutfit.h"
#include <cstdio>
#include <set>
#include <thread>

using namespace clo3d;
using namespace clo3d::test;

namespace {

struct Fixture {
    CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    MotionController aPose;
    DeformableBodyCollider collider;
    std::array<Vec3, kSmplJointCount> joints{};
    Fixture() {
        aPose.initialize(body.renderMesh, body.rig);
        aPose.holdClipPose(MotionController::kAPoseClip);
        joints = aPose.evaluation().jointPositions;
        buildBodyCollider(collider, body, true);
        poseCollider(body, collider, MotionController::kAPoseClip);
    }
};

void petticoatConstruction(Fixture& fx) {
    const BodyLandmarks& L = fx.body.landmarks;
    const float tuckY = L.waistBandY, hemY = tuckY - 0.95f;
    AvatarGarment g = PetticoatGarments::build(L, tuckY, hemY);
    CLO3D_CHECK(g.pattern.panels.size() == 4 && g.pattern.seams.size() == 6);
    CLO3D_CHECK(g.sewn.seamsBuilt == 6 && g.sewn.warnings.empty());
    // Waistband girth = column girth at the tuck (front + back band panels), skirt follows the column.
    const drape::BodyColumn col(L, tuckY, hemY + 0.04f, PetticoatConfig{}.clearance);
    float placedGap = 0.0f;
    for (const auto& sp : g.sewn.sewing) placedGap = std::max(placedGap, glm::length(g.sewn.placedMesh.vertices[sp.a] - g.sewn.placedMesh.vertices[sp.b]));
    std::printf("METRIC petticoat verts=%zu seams=%zu sewing=%zu placed_seam_gap_mm=%.3f column_girth_m=%.3f\n", g.sewn.flatMesh.vertices.size(),
                g.sewn.seamsBuilt, g.sewn.sewing.size(), placedGap * 1000.0f, col.section(tuckY).perimeter);
    CLO3D_CHECK(placedGap < 0.002f);   // placement is exact at the seams
    GarmentSimulation sim;
    CLO3D_CHECK(sim.setupSewn(g.sewn, fx.collider, g.sim));
    const FitReport r = sim.fit(g.fit);
    std::printf("METRIC petticoat_fit finite=%d steps=%d seam_gap_mm=%.2f stretch_p95=%.3f attachments=%zu penetrating=%zu\n", r.finite, r.steps,
                r.maxSeamGap * 1000.0f, r.strain.p95, r.attachments, r.penetration.penetrating);
    CLO3D_CHECK(r.finite && r.maxSeamGap < 0.004f && r.penetration.penetrating == 0 && r.attachments > 20 && r.strain.p95 < 0.10f);
    // Every band attachment is framed: its target reproduces the particle position exactly at the end of the fit.
    float err = 0.0f;
    for (const auto& a : sim.attachments()) { CLO3D_CHECK(a.framed); err = std::max(err, glm::length(sim.attachmentTarget(a) - sim.solver().positions[a.particle])); }
    CLO3D_CHECK(err < 1e-5f);
}

void layeredBuild(Fixture& fx) {
    for (const bool kandyan : {false, true}) {
        OutfitDefinition def;
        if (kandyan) def.drape = SareeDrapeConfiguration::kandyan();
        SareeOutfit::syncDesign(def);
        const OutfitBuild ob = SareeOutfit::build(fx.body.landmarks, fx.joints, fx.collider, def);
        CLO3D_CHECK(ob.ok());
        const SewnGarment& s = ob.garment.sewn;
        const size_t n = s.flatMesh.vertices.size(), nt = s.flatMesh.indices.size() / 3;
        CLO3D_CHECK(ob.petticoatVertices > 0 && n == ob.blouseVertices + ob.petticoatVertices + ob.sareeVertices);
        CLO3D_CHECK(s.vertexLayer.size() == n && s.triangleMaterial.size() == nt);
        CLO3D_CHECK(s.vertexLayer[0] == 0 && s.vertexLayer[ob.blouseVertices] == 1 && s.vertexLayer[ob.sareeBase()] == 2);
        // Collision matrix: blouse -> saree, petticoat -> saree layer pairs; saree self-collision; blouse / petticoat off.
        const ClothCollisionConfig& cc = ob.garment.sim.collision;
        bool bs = false, ps = false, bp = false;
        for (const auto& p : cc.layerPairs) { bs |= p.inner == 0 && p.outer == 2; ps |= p.inner == 1 && p.outer == 2; bp |= (p.inner == 0 && p.outer == 1) || (p.inner == 1 && p.outer == 0); }
        CLO3D_CHECK(bs && ps && !bp);
        CLO3D_CHECK((std::find(cc.selfLayers.begin(), cc.selfLayers.end(), 2) != cc.selfLayers.end()) == def.sareeSelfCollision);
        // Tuck: every tuck vertex attached (no attachment filter) - to the petticoat for Nivi, to the body (framed) for
        // the Kandyan-inspired drape (SareeTuckConfiguration::anchorToPetticoat) - the rest of the saree free.
        size_t tuckAtt = 0;
        for (const auto& a : s.clothAttachments) {
            CLO3D_CHECK(a.a >= ob.blouseVertices && a.a < ob.sareeBase());   // petticoat triangle
            CLO3D_CHECK(a.particle >= ob.sareeBase());
            ++tuckAtt;
        }
        std::printf("METRIC layered style=%s particles=%zu blouse=%zu petticoat=%zu saree=%zu tuck=%zu cloth_attachments=%zu materials=%zu\n",
                    kandyan ? "kandyan" : "nivi", n, ob.blouseVertices, ob.petticoatVertices, ob.sareeVertices, ob.drape.tuck.size(), tuckAtt,
                    ob.garment.sim.materials.size());
        if (def.drape.tuck.anchorToPetticoat) CLO3D_CHECK(tuckAtt == ob.drape.tuck.size());
        else CLO3D_CHECK(tuckAtt == 0 && std::find(ob.garment.fit.bandEdges.begin(), ob.garment.fit.bandEdges.end(), "Saree Tuck") != ob.garment.fit.bandEdges.end());
        CLO3D_CHECK(ob.drape.tuck.size() < ob.sareeVertices / 4);
        // Kinematic attachments reproduce the drape exactly at setup.
        GarmentSimulation sim;
        CLO3D_CHECK(sim.setupSewn(s, fx.collider, ob.garment.sim));
        float move = 0.0f;
        for (const auto& a : s.clothAttachments) move = std::max(move, glm::length(sim.solver().positions[a.particle] - s.placedMesh.vertices[a.particle]));
        CLO3D_CHECK(move < 1e-6f && sim.kinematicClothAttachments() == s.clothAttachments.size());
        if (!def.drape.tuck.anchorToPetticoat) continue;
        if (!kandyan) {
            const FitReport r = sim.fit(ob.garment.fit);
            std::printf("METRIC layered_settle finite=%d steps=%d blouse_gap_mm=%.2f stretch_p95=%.3f penetrating=%zu/%zu exempt_pairs_at_setup=%zu\n",
                        r.finite, r.steps, r.maxSeamGap * 1000.0f, r.strain.p95, r.penetration.penetrating, r.penetration.particles,
                        sim.collisionExemptAtSetup());
            CLO3D_CHECK(r.finite && r.maxSeamGap < 0.004f && r.penetration.penetrating == 0 && r.strain.p95 < 0.20f);
        }
    }
}

void materials(Fixture& fx) {
    OutfitDefinition def;
    SareeOutfit::syncDesign(def);
    const OutfitBuild ob = SareeOutfit::build(fx.body.landmarks, fx.joints, fx.collider, def);
    CLO3D_CHECK(ob.ok());
    const SewnGarment& s = ob.garment.sewn;
    GarmentSimulation sim;
    CLO3D_CHECK(sim.setupSewn(s, fx.collider, ob.garment.sim));
    // Mass per layer = density x flat area of its triangles (per-triangle materials).
    const auto& I = s.flatMesh.indices;
    const auto& V = s.flatMesh.vertices;
    const auto& M = ob.garment.sim.materials;
    std::vector<double> expected(4, 0.0), measured(4, 0.0);
    std::vector<double> vmass(V.size(), 0.0);
    for (size_t t = 0; t < I.size() / 3; ++t) {
        const float A = 0.5f * glm::length(glm::cross(V[I[3 * t + 1]] - V[I[3 * t]], V[I[3 * t + 2]] - V[I[3 * t]]));
        expected[s.vertexLayer[I[3 * t]]] += M[s.triangleMaterial[t]].density * A;
    }
    for (size_t t = 0; t < I.size() / 3; ++t) {
        const float A = 0.5f * glm::length(glm::cross(V[I[3 * t + 1]] - V[I[3 * t]], V[I[3 * t + 2]] - V[I[3 * t]]));
        for (int k = 0; k < 3; ++k) vmass[I[3 * t + k]] += M[s.triangleMaterial[t]].density * A / 3.0;
    }
    for (size_t i = 0; i < V.size(); ++i) {
        const float w = sim.solver().invMass[i];
        if (w > 0.0f) {
            CLO3D_CHECK(std::abs(1.0 / w - vmass[i]) <= 1e-3 * vmass[i] + 1e-9);
            measured[s.vertexLayer[i]] += 1.0 / w;
        } else {
            measured[s.vertexLayer[i]] += vmass[i];
        }
    }
    const char* names[] = {"blouse", "petticoat", "saree", "accessory"};
    for (int l = 0; l < 3; ++l) {
        std::printf("METRIC material_mass layer=%s expected_kg=%.4f measured_kg=%.4f\n", names[l], expected[l], measured[l]);
        CLO3D_CHECK(std::abs(expected[l] - measured[l]) <= 1e-3 * expected[l]);
    }
    // Border triangles use the zari preset (heavier, stiffer): compliance of an edge inside the border vs the body.
    const float W = def.drape.fabric.width, bw = def.design.borderWidth;
    const ClothSimSettings::PhysicalMaterial zari = FabricPresets::physical(FabricPresets::get(def.borderFabric));
    const ClothSimSettings::PhysicalMaterial silk = FabricPresets::physical(FabricPresets::get(def.fabric));
    size_t checked = 0;
    for (const auto& c : sim.solver().distanceConstraints) {
        if (c.p1 < ob.sareeBase() || c.p2 < ob.sareeBase()) continue;
        const Vec2 a = s.flatMesh.uvs[c.p1], b = s.flatMesh.uvs[c.p2];
        const bool inBorder = a.y < bw - 0.03f && b.y < bw - 0.03f, inBody = std::min(a.y, b.y) > bw + 0.06f && std::max(a.y, b.y) < W - bw - 0.06f;
        if (!(inBorder || inBody) || std::abs(a.x - b.x) < 1e-4f || std::abs(a.y - b.y) > 1e-4f) continue;   // horizontal edges away from region edges
        // c.compliance = L^2 / (K * A_tributary): K * compliance * A / L^2 == 1 with the region's stiffness.
        const float K = inBorder ? zari.stretchStiffness : silk.stretchStiffness;
        const float ratio = K * c.compliance * c.tributaryArea / (c.restLength * c.restLength);
        CLO3D_CHECK(std::abs(ratio - 1.0f) < 0.02f);
        ++checked;
    }
    std::printf("METRIC material_edges_checked=%zu border_stiffness=%.0f body_stiffness=%.0f\n", checked, zari.stretchStiffness, silk.stretchStiffness);
    CLO3D_CHECK(checked > 50);
    // Physical and render materials are independent: the render material (colour, roughness, weave) does not feed the
    // solver, and the physical preset does not change the render roughness chosen in the UI.
    const FabricRenderMaterial rm = FabricPresets::renderMaterial(FabricPresets::get(def.fabric), Vec3(0.2f, 0.4f, 0.6f), 0.33f);
    CLO3D_CHECK(rm.roughness == 0.33f && rm.baseColor == Vec3(0.2f, 0.4f, 0.6f));
    // Backwards compatibility: a single-material garment (no material list) is unchanged by the per-triangle path.
    AvatarGarment pc = PetticoatGarments::build(fx.body.landmarks, fx.body.landmarks.waistBandY, fx.body.landmarks.waistBandY - 0.95f);
    GarmentSimulation a, b;
    CLO3D_CHECK(a.setupSewn(pc.sewn, fx.collider, pc.sim));
    ClothSimSettings one = pc.sim;
    one.materials = {{pc.sim.density, pc.sim.stretchStiffness, pc.sim.bendingStiffness}};
    pc.sewn.triangleMaterial.assign(pc.sewn.flatMesh.indices.size() / 3, 0);
    CLO3D_CHECK(b.setupSewn(pc.sewn, fx.collider, one));
    float dm = 0.0f, dc = 0.0f;
    for (size_t i = 0; i < a.solver().invMass.size(); ++i) dm = std::max(dm, std::abs(a.solver().invMass[i] - b.solver().invMass[i]) / a.solver().invMass[i]);
    for (size_t k = 0; k < a.solver().distanceConstraints.size(); ++k)
        dc = std::max(dc, std::abs(a.solver().distanceConstraints[k].compliance - b.solver().distanceConstraints[k].compliance) /
                              std::max(1e-12f, a.solver().distanceConstraints[k].compliance));
    std::printf("METRIC material_backcompat max_rel_mass_diff=%.2e max_rel_compliance_diff=%.2e\n", dm, dc);
    CLO3D_CHECK(dm < 1e-5f && dc < 1e-5f);
}

void formatCompatibility() {
    OutfitDefinition d;
    d.accessory = TextileKind::Dupatta;
    d.blouseFabric = FabricPresetId::CottonSaree;
    d.drape.pleats.type = drape::PleatType::Knife;
    nlohmann::json j = SareeOutfit::toJson(d);
    CLO3D_CHECK(j["version"] == 2);
    OutfitDefinition r;
    std::string err;
    CLO3D_CHECK(SareeOutfit::fromJson(j, r, err));
    CLO3D_CHECK(r.engine == OutfitEngine::Layered && r.includePetticoat && r.accessory == TextileKind::Dupatta &&
                r.blouseFabric == FabricPresetId::CottonSaree && r.drape.pleats.type == drape::PleatType::Knife);
    CLO3D_CHECK(SareeOutfit::toJson(r) == j);
    // A version 1 file (no layered section) loads as the legacy single-material outfit.
    j.erase("layered");
    j["version"] = 1;
    OutfitDefinition v1;
    CLO3D_CHECK(SareeOutfit::fromJson(j, v1, err));
    CLO3D_CHECK(v1.engine == OutfitEngine::Legacy && !v1.includePetticoat && !v1.drape.tuck.holdFoldRows && v1.drape.palluOverWrap == 0.0f &&
                v1.blouseFabric == v1.fabric);
    std::printf("METRIC format v2_roundtrip=1 v1_legacy=1\n");
}

void asyncJob(Fixture& fx) {
    OutfitDefinition def;
    SareeOutfit::syncDesign(def);
    // 1. Completes with progress, identical to the synchronous build.
    OutfitBuildJob job;
    const auto t0 = std::chrono::steady_clock::now();
    job.start(fx.body.landmarks, fx.joints, fx.collider, def);
    float lastProgress = 0.0f;
    size_t polls = 0;
    std::set<std::string> phases;
    while (job.busy()) {
        lastProgress = job.progress();
        phases.insert(job.phase());
        ++polls;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));   // the "UI thread" stays free
    }
    CLO3D_CHECK(job.state() == OutfitBuildJob::State::Ready);
    OutfitBuild async;
    CLO3D_CHECK(job.take(async) && job.state() == OutfitBuildJob::State::Idle);
    const double asyncMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const OutfitBuild sync = SareeOutfit::build(fx.body.landmarks, fx.joints, fx.collider, def);
    bool same = async.garment.sewn.placedMesh.vertices.size() == sync.garment.sewn.placedMesh.vertices.size();
    for (size_t i = 0; same && i < sync.garment.sewn.placedMesh.vertices.size(); ++i)
        same = async.garment.sewn.placedMesh.vertices[i] == sync.garment.sewn.placedMesh.vertices[i];
    std::printf("METRIC async_build ms=%.0f polls=%zu phases=%zu last_progress=%.2f identical_to_sync=%d\n", asyncMs, polls, phases.size(), lastProgress, same);
    for (const auto& [ph, t] : job.phaseTimes()) std::printf("METRIC async_phase %s ended_at_s=%.1f\n", ph.c_str(), t);
    CLO3D_CHECK(same && polls > 10 && phases.size() >= 3);
    // 2. Cancellation stops the build quickly (at the next fitting chunk).
    job.start(fx.body.landmarks, fx.joints, fx.collider, def);
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    const auto c0 = std::chrono::steady_clock::now();
    job.requestCancel();
    while (job.busy()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    const double cancelMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count();
    std::printf("METRIC async_cancel state=%d latency_ms=%.0f\n", static_cast<int>(job.state()), cancelMs);
    CLO3D_CHECK(job.state() == OutfitBuildJob::State::Cancelled && cancelMs < 3000.0);
    OutfitBuild none;
    CLO3D_CHECK(!job.take(none));
    CLO3D_CHECK(job.acknowledge() == "cancelled" && job.state() == OutfitBuildJob::State::Idle);
    // 3. Failure: a saree too short for the drape fails with an error, no result.
    OutfitDefinition bad = def;
    bad.drape.fabric.length = 2.0f;
    SareeOutfit::syncDesign(bad);
    job.start(fx.body.landmarks, fx.joints, fx.collider, bad);
    while (job.busy()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const std::string err = job.error();
    std::printf("METRIC async_failure state=%d error=\"%s\"\n", static_cast<int>(job.state()), err.c_str());
    CLO3D_CHECK(job.state() == OutfitBuildJob::State::Failed && err.find("too short") != std::string::npos);
    job.acknowledge();
    // 4. Destroying a running job cancels and joins it (no dangling worker).
    {
        OutfitBuildJob temp;
        temp.start(fx.body.landmarks, fx.joints, fx.collider, def);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }
    std::printf("METRIC async_destroy_running=ok\n");
}

} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string only = argc > 1 ? argv[1] : "";
    Fixture fx;
    CLO3D_CHECK(fx.body.ok);
    if (only.empty() || only == "petticoat") petticoatConstruction(fx);
    if (only.empty() || only == "format") formatCompatibility();
    if (only.empty() || only == "materials") materials(fx);
    if (only.empty() || only == "layered") layeredBuild(fx);
    if (only.empty() || only == "async") asyncJob(fx);
    std::printf("PASS: layered saree outfit\n");
    return 0;
}
