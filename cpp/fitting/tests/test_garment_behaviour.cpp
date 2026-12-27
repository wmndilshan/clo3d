// How designed garments sit and move on the body, and measured cloth (phase 19; docs/engineering/PHASE_19_IMPLEMENTATION_REPORT.md).
//   1. documents that do not ask for joined seams and moving on the body are written without them and build with them off
//   2. bust darts and slim legs: every option builds whole at three mesh spacings; what has no place on a garment is refused
//   3. friction against tension: cloth pulled harder than mu x normal force slips; cloth that is not pulled is held as before
//      squeezed between an arm and the trunk it rests halfway, outside both, instead of inside one of them
//   4. a laboratory record: measured, derived and estimated values are told apart, bad records are refused, taking it off
//      gives the earlier garment again
//   5. a woven dress: bust darts take the lengthwise strain out of the front; seams closed, nothing in the body, no serious finding
//   6. slim trousers squat within the project's motion limits, their waist slides down at the back and stays on the body
#include "MotionClothHarness.h"
#include "fitting/GarmentInspector.h"
#include "fitting/PatternCommands.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <future>

using namespace clo3d;
using namespace clo3d::test;
using J = nlohmann::json;

namespace {

CharacterAsset body;
std::array<Vec3, kSmplJointCount> joints;
doc::DesignContext ctx;

doc::CommandResult apply(doc::GarmentDocument& d, const J& c) { return doc::applyDesignCommand(d, c, false, "test", "test", &ctx); }
doc::CommandResult compose(doc::GarmentDocument& d, const J& design) {
    CLO3D_CHECK(doc::createPatternDocument("blank", body.landmarks, d, "Test", "test", "test").valid);
    return apply(d, {{"op", "compose_garment"}, {"design", design}});
}
doc::GarmentDocument composed(const J& design) {
    doc::GarmentDocument d;
    const auto r = compose(d, design);
    if (!r.ok) std::printf("REFUSED %s: %s\n", design.dump().c_str(), r.errorMessage.c_str());
    CLO3D_CHECK(r.ok);
    d.simulation.selfCollision = d.simulation.pressedSeams = d.simulation.contactFriction = d.simulation.joinedSeams = d.simulation.movingFit = true;
    return d;
}
AvatarGarment built(doc::GarmentDocument d) {
    AvatarGarment g;
    const auto r = doc::buildGarment(d, body.landmarks, joints, g);
    if (!r.valid) std::printf("BUILD %s %s\n", r.errorCode.c_str(), r.errorMessage.c_str());
    CLO3D_CHECK(r.valid);
    return g;
}

struct Fitted {
    AvatarGarment garment;
    DeformableBodyCollider collider;
    GarmentSimulation sim;
    FitReport report;
    std::vector<std::string> names;
    inspect::Report inspection() const { return inspect::inspectFit(sim, collider, names, report.converged); }
};
std::unique_ptr<Fitted> fitted(const doc::GarmentDocument& d) {
    auto f = std::make_unique<Fitted>();
    f->garment = built(d);
    CLO3D_CHECK(buildBodyCollider(f->collider, body, true));
    poseCollider(body, f->collider, f->garment.fitPoseClip);
    f->collider.snapToCurrent();
    CLO3D_CHECK(f->sim.setupSewn(f->garment.sewn, f->collider, f->garment.sim));
    f->sim.beginFit(f->garment.fit);
    while (f->sim.advanceFit(10)) {}
    f->report = f->sim.finishFit();
    for (const auto& p : f->garment.pattern.panels) f->names.push_back(p.name);
    return f;
}
// Mean strain of the front bodice along its length, over the bust: how much longer a line up the piece became, by area.
float overBust(const Fitted& f) {
    const SewnGarment& g = f.sim.garment();
    const auto& x = f.sim.solver().positions;
    const auto& I = g.flatMesh.indices;
    float sum = 0.0f, area = 0.0f;
    for (size_t t = 0; t + 2 < I.size(); t += 3) {
        if (f.names[g.vertexPanel[I[t]]] != "Bodice Front") continue;
        const Vec3 a = g.flatMesh.vertices[I[t + 1]] - g.flatMesh.vertices[I[t]], b = g.flatMesh.vertices[I[t + 2]] - g.flatMesh.vertices[I[t]];
        const Vec3 u = x[I[t + 1]] - x[I[t]], v = x[I[t + 2]] - x[I[t]], at = (x[I[t]] + x[I[t + 1]] + x[I[t + 2]]) / 3.0f;
        const float det = a.x * b.y - a.y * b.x;
        if (std::fabs(at.y - body.landmarks.bustPoint.y) > 0.05f || std::fabs(at.x) > 0.12f || std::fabs(det) < 1e-9f) continue;
        const float stretched = glm::length((a.x * v - b.x * u) / det);   // where the pattern direction (0, 1) goes
        sum += (stretched - 1.0f) * std::fabs(det);
        area += std::fabs(det);
    }
    CLO3D_CHECK(area > 0.02f);   // twice the area: a hundred square centimetres of cloth
    return sum / area;
}

void offByDefault() {
    doc::GarmentDocument d;
    CLO3D_CHECK(doc::createPatternDocument("aline_skirt", body.landmarks, d, "Skirt", "test", "test").valid);
    const std::string text = doc::toJson(d).dump();
    for (const char* key : {"joinedSeams", "movingFit", "crossingGuard", "threadStretch", "\"measurement\""}) CLO3D_CHECK(text.find(key) == std::string::npos);
    auto off = [](const AvatarGarment& g) { return !g.sim.weldSeamContact && !g.sim.bandRide.enabled && !g.sim.frictionAgainstTension && !g.sim.squeezedHalfway && !g.sim.collision.layerInnerPoints && !g.sim.bodyFrictionSubstepReference && !g.sim.crossingGuard && !g.sim.triangleMembrane; };
    CLO3D_CHECK(off(built(d)));
    // A garment designed in phase 18 keeps the settings it was saved with.
    d.simulation.pressedSeams = d.simulation.contactFriction = d.simulation.selfCollision = true;
    CLO3D_CHECK(off(built(d)) && built(d).sim.postCollisionSeamPasses == 1);
    d.simulation.joinedSeams = d.simulation.movingFit = true;
    doc::GarmentDocument again;
    CLO3D_CHECK(doc::fromJson(doc::toJson(d), again).valid && again.simulation.joinedSeams && again.simulation.movingFit);
    const AvatarGarment on = built(again);
    CLO3D_CHECK(on.sim.weldSeamContact && on.sim.postCollisionSeamPasses == 0 && on.sim.bandRide.enabled && on.sim.frictionAgainstTension && on.sim.thickness == 0.008f);
    CLO3D_CHECK(!on.sim.crossingGuard && !on.sim.triangleMembrane);   // neither option brings the phase 20 ones with it
    d.simulation.crossingGuard = d.simulation.threadStretch = true;
    CLO3D_CHECK(doc::fromJson(doc::toJson(d), again).valid && again.simulation.crossingGuard && again.simulation.threadStretch);
    const AvatarGarment threads = built(again);
    CLO3D_CHECK(threads.sim.crossingGuard && threads.sim.triangleMembrane);
}

void everyOption() {
    std::vector<J> designs;
    for (const char* dart : {"auto", "none", "side"})
        for (const char* shoulders : {"both", "left", "none"})
            for (const char* closure : {"none", "zip_front"}) {
                designs.push_back(J{{"type", "dress"}, {"bust_dart", dart}, {"shoulders", shoulders}, {"closure", closure}, {"darts", "waist"}});
                designs.push_back(J{{"type", "jumpsuit"}, {"bust_dart", dart}, {"shoulders", shoulders}, {"closure", closure}});
            }
    for (const char* sleeve : {"cap", "long"}) for (const char* fabric : {"cotton_jersey", "denim"})
        designs.push_back(J{{"type", "top"}, {"bust_dart", "side"}, {"sleeve_left", sleeve}, {"sleeve_right", sleeve}, {"fabric", fabric}});
    for (float ease : {0.0f, 0.2f, 0.4f}) for (float length : {0.10f, 0.35f}) designs.push_back(J{{"type", "top"}, {"bust_dart", "side"}, {"chest_ease", ease}, {"length", length}});
    for (const char* finish : {"elastic", "band"}) for (const char* height : {"mid", "high"})
        designs.push_back(J{{"type", "trousers"}, {"inseam", 0.75}, {"leg_shape", "slim"}, {"waist_finish", finish}, {"waist_height", height}});
    designs.push_back(J{{"type", "jumpsuit"}, {"inseam", 0.75}, {"leg_shape", "slim"}, {"sleeve_left", "long"}, {"sleeve_right", "long"}});
    std::atomic<size_t> next{0}, bad{0};
    auto work = [&] { for (size_t n = next++; n < designs.size(); n = next++) {
        doc::GarmentDocument d;
        const auto r = compose(d, designs[n]);
        if (!r.ok) { ++bad; std::printf("REFUSED %s: %s\n", designs[n].dump().c_str(), r.errorMessage.c_str()); continue; }
        for (float spacing : {0.025f, 0.018f, 0.030f}) {
            d.simulation.meshSpacingM = spacing;
            AvatarGarment a;
            const auto b = doc::buildGarment(d, body.landmarks, joints, a);
            if (b.valid && a.sewn.missingBoundarySegments == 0 && a.sewn.seamsBuilt == d.pattern.seams.size()) continue;
            ++bad;
            std::printf("NOT BUILT %s spacing %.3f: %s\n", designs[n].dump().c_str(), spacing, b.errorMessage.c_str());
        }
    } };
    std::vector<std::future<void>> workers;
    for (int k = 0; k < 4; ++k) workers.push_back(std::async(std::launch::async, work));
    for (auto& w : workers) w.get();
    std::printf("OPTIONS %zu designs at 3 spacings, %zu not built\n", designs.size(), bad.load());
    CLO3D_CHECK(bad == 0);
    for (const J& no : {J{{"type", "skirt"}, {"bust_dart", "side"}}, J{{"type", "skirt"}, {"leg_shape", "slim"}}, J{{"type", "trousers"}, {"leg_shape", "slim"}, {"inseam", 0.10}}, J{{"type", "top"}, {"bust_dart", "deep"}}}) {
        doc::GarmentDocument d;
        const auto r = compose(d, no);
        CLO3D_CHECK(!r.ok && !r.errorMessage.empty());
    }
}

void friction() {
    DeformableBodyCollider c;
    CLO3D_CHECK(buildBodyCollider(c, body, true));
    poseCollider(body, c, MotionController::kAPoseClip);
    c.snapToCurrent();
    const BodyContact at = c.closest(Vec3(0.0f, body.landmarks.naturalWaistY, 0.3f));
    CLO3D_CHECK(at.found);
    const Vec3 along = glm::normalize(glm::cross(at.normal, Vec3(0.0f, 1.0f, 0.0f)));
    auto slip = [&](const Vec3* pull, float pressure) {   // slides 2 mm while pressed 5 mm into the offset; mu 0.4 can hold all 2 mm
        const Vec3 from = at.point + at.normal * 0.008f;
        std::vector<Vec3> x{from + along * 0.002f - at.normal * 0.005f}, before{from}, f{pull ? *pull : Vec3(0.0f)};
        const std::vector<float> inertia{1000.0f}, most{pressure};
        DeformableBodyCollider::ProjectionCache cache;
        cache.coulomb = true;
        if (pull) { cache.pull = &f; cache.inertia = &inertia; cache.pressure = &most; }
        c.project(x, {1.0f}, 0.008f, &before, 0.4f, &cache);
        return 1000.0f * glm::dot(x[0] - from, along);
    };
    const Vec3 none(0.0f), strong = along * 10.0f, wrapped = along * 10.0f - at.normal * 50.0f;
    const float plain = slip(nullptr, 0.0f), idle = slip(&none, 1.0f), pulled = slip(&strong, 1.0f), taut = slip(&wrapped, 1.0f);
    std::printf("FRICTION slip of 2 mm: before %.2f, not pulled %.2f, pulled along by 10 N %.2f, and pressed on by 50 N of its own tension %.2f mm\n", plain, idle, pulled, taut);
    CLO3D_CHECK(std::fabs(plain - idle) < 1e-4f && plain < 0.1f);
    CLO3D_CHECK(pulled > 1.8f && std::fabs(taut - plain) < 1e-3f);   // holds 0.4 x 1 N of 10 N; and all of it when 0.4 x 51 N > 10 N
}

// A pose with the elbows against the waist leaves less than two contact offsets between arm and trunk. Points in that gap end
// inside one of the two without `halfway`, and outside both with it.
void squeezed() {
    DeformableBodyCollider c;
    CLO3D_CHECK(buildBodyCollider(c, body, true));
    const std::vector<NamedClip> library = loadZdecnClips(body);
    MotionController m;
    m.initialize(body.renderMesh, body.rig);
    m.setPoseCorrectives(RunOptions{}.poseCorrectives);
    m.holdClipPose(MotionController::kAPoseClip);
    for (const NamedClip& n : library) if (n.name == "Squat") m.setClipIndex(m.addClip(n));
    m.setPlaying(true);
    GarmentMesh skin = body.renderMesh;
    size_t plainInside = 0, halfInside = 0, points = 0;
    for (int f = 0; f < 170; ++f) {
        m.advance(1.0f / 60.0f);
        if (f < 50 || f % 10) continue;
        m.deformMesh(body.renderMesh, skin);
        c.update(skin.vertices);
        c.snapToCurrent();
        std::vector<Vec3> start;   // half an offset off the skin of the forearms, on the side of the trunk
        for (size_t v = 0; v < skin.vertices.size(); ++v) {
            const int s = body.rig.vertexSegment[v];
            const float side = skin.vertices[v].x > 0.0f ? 1.0f : -1.0f;
            if (s >= kLeftElbow && s <= kRightElbow && skin.normals[v].x * side < -0.6f) start.push_back(skin.vertices[v] + 0.004f * skin.normals[v]);
        }
        const std::vector<float> w(start.size(), 1.0f);
        auto inside = [&](bool halfway) {
            std::vector<Vec3> x = start;
            DeformableBodyCollider::ProjectionCache cache;
            cache.halfway = halfway;
            for (int k = 0; k < 8; ++k) c.project(x, w, 0.008f, nullptr, 0.0f, &cache);
            return c.measure(x).penetrating;
        };
        points += start.size();
        plainInside += inside(false);
        halfInside += inside(true);
    }
    std::printf("SQUEEZED %zu points beside the forearms: inside the body %zu, halfway %zu\n", points, plainInside, halfInside);
    CLO3D_CHECK(plainInside > 0 && 2 * halfInside < plainInside);
}

J record(const char* file) { std::ifstream in(std::string(CLO3D_ASSET_DIR "/fabrics/") + file); J j; in >> j; return j; }

void measuredCloth() {
    doc::GarmentDocument d = composed({{"type", "skirt"}, {"fabric", "denim"}});
    const std::string id = d.pattern.pieces.front().fabricId;   // the cloth it is cut from, not the first in the library
    auto cloth = [&](doc::GarmentDocument& x) -> doc::FabricEntry& { return *std::find_if(x.fabrics.begin(), x.fabrics.end(), [&](const doc::FabricEntry& f) { return f.id == id; }); };
    const AvatarGarment preset = built(d);
    auto set = [&](const J& r) { return apply(d, {{"op", "set_fabric_measurement"}, {"fabric", id}, {"record", r}}); };
    const J twill = record("TRI_KES_COTTON_TWILL_79.json");
    const auto r = set(twill);
    CLO3D_CHECK(r.ok && cloth(d).physical.provenanceStatus == doc::MaterialProvenanceStatus::MeasuredUnverified);
    std::map<std::string, J> p;
    for (const auto& x : r.created["properties"]) { p[x["name"]] = x; std::printf("CLOTH %-13s %10.4g %-7s %s\n", x["name"].get<std::string>().c_str(), x["value"].get<double>(), x["unit"].get<std::string>().c_str(), x["source"].get<std::string>().c_str()); }
    auto is = [&](const char* name, float v, const char* source) { return std::fabs(p[name]["value"].get<float>() / v - 1.0f) < 0.01f && p[name]["source"] == source; };
    CLO3D_CHECK(is("density", 0.176f, "measured") && is("stretch_warp", 2840.0f, "derived") && is("stretch_weft", 1780.0f, "derived"));
    CLO3D_CHECK(is("bending_warp", 5.099e-6f, "measured") && p["shear"]["source"] == "estimated" && p["skin_friction"]["source"] == "estimated");
    CLO3D_CHECK(r.created["warnings"].size() == 3);   // both stated secants contradict their curves; shear is missing
    const AvatarGarment g = built(d);
    for (const auto& m : g.sim.materials) std::printf("MATERIAL %.4f kg/m^2 warp %.1f weft %.1f orthotropic %d\n", m.density, m.stretchWale, m.stretchCourse, m.orthotropic);
    CLO3D_CHECK(!g.sim.materials.empty() && g.sim.materials[0].orthotropic && std::fabs(g.sim.materials[0].stretchWale - 2840.0f) < 1.0f && g.sim.materials[0].density < 0.2f);
    CLO3D_CHECK(g.sim.panelGrainDirUV.size() == d.pattern.pieces.size());
    doc::GarmentDocument again;
    CLO3D_CHECK(doc::fromJson(doc::toJson(d), again).valid && cloth(again).physical.measurement == cloth(d).physical.measurement);
    cloth(again).physical.provenanceStatus = doc::MaterialProvenanceStatus::Estimated;
    CLO3D_CHECK(!doc::validate(again).valid);   // the status has to say what the numbers are
    cloth(again).physical.provenanceStatus = doc::MaterialProvenanceStatus::PhysicalDataVerified;
    CLO3D_CHECK(!doc::validate(again).valid);

    J more = twill;   // shear, friction and a cantilever reading instead of the bending meter
    more["shear_measurement"] = {{"test_method", "KES_FB3_SHEAR"}, {"shear_rigidity", {{"value", 60.0}, {"unit", "N/m"}}}};
    more["friction_measurements"] = {{{"against", "skin"}, {"test_method", "sled"}, {"coefficient", 0.33}}};
    more["bending_measurements"] = {{{"direction", "warp"}, {"test_method", "ASTM_D1388_OPTION_A"}, {"raw_overhang_readings_mm", {40.0, 44.0, 42.0}}}};
    FabricSpecimenRecord rec;
    ValidationResult issues;
    CLO3D_CHECK(FabricMeasurementParser::parseJSON(more.dump(), rec, issues));
    const measured::Fabric m = measured::resolve(rec, FabricPresets::get(FabricPresetId::Denim));
    CLO3D_CHECK(m.material.shearStiffness == 60.0f && std::fabs(m.skinFriction - 0.33f) < 1e-6f && std::fabs(m.material.bendingWale / (0.176f * 9.81f * 0.021f * 0.021f * 0.021f) - 1.0f) < 1e-3f);
    CLO3D_CHECK(m.material.bendingCourse == FabricPresets::get(FabricPresetId::Denim).bendingStiffness);
    const J c = measured::check(rec, m);
    std::printf("CHECK %zu readings, worst error %.0f %%\n", c["compared"].get<size_t>(), 100.0 * c["worst_relative_error"].get<double>());
    CLO3D_CHECK(c["compared"] == 6);
    for (const auto& row : c["readings"]) {
        std::printf("  %s %.0f %%: measured %.1f N/m, simulated %.1f N/m\n", row["direction"].get<std::string>().c_str(), 100 * row["strain"].get<double>(), row["measured_N_m"].get<double>(), row["simulated_N_m"].get<double>());
        CLO3D_CHECK(row["strain"].get<float>() < 0.049f || std::fabs(row["relative_error"].get<float>()) < 0.15f);   // at the strain the stiffness is taken from
    }

    J bad = twill;
    bad["areal_density"]["value"] = -5.0;
    CLO3D_CHECK(!set(bad).ok && !set(J("text")).ok);
    CLO3D_CHECK(set(record("SYNTHETIC_ORTHOTROPIC_FIXTURE_O1.json")).ok && cloth(d).physical.provenanceStatus == doc::MaterialProvenanceStatus::Synthetic);
    CLO3D_CHECK(set(J("CSIRO_FAST_WOOL_SUITING_W01")).ok && cloth(d).physical.measurement["specimen_id"] == "CSIRO_FAST_WOOL_SUITING_W01");   // by its id in the library
    CLO3D_CHECK(set(nullptr).ok && cloth(d).physical.provenanceStatus == doc::MaterialProvenanceStatus::Estimated);
    const AvatarGarment back = built(d);
    CLO3D_CHECK(back.sim.density == preset.sim.density && back.sim.stretchStiffness == preset.sim.stretchStiffness && back.sim.friction == preset.sim.friction &&
                back.sim.materials.size() == preset.sim.materials.size() && doc::computeSewnFingerprint(back.sewn) == doc::computeSewnFingerprint(preset.sewn));
}

}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    MotionController pose;
    pose.initialize(body.renderMesh, body.rig);
    pose.holdClipPose(MotionController::kAPoseClip);
    joints = pose.evaluation().jointPositions;
    ctx.landmarks = &body.landmarks;
    ctx.aPoseJoints = &joints;

    offByDefault();
    everyOption();
    friction();
    squeezed();
    measuredCloth();

    const J dress = {{"type", "dress"}, {"neckline", "scoop"}, {"darts", "waist"}, {"closure", "zip_back"}};
    doc::GarmentDocument before = composed(dress);   // the same pattern, sewn and held as in phase 18
    before.simulation.joinedSeams = before.simulation.movingFit = false;
    auto old = std::async(std::launch::async, [&] { return fitted(before); });
    auto legs = std::async(std::launch::async, [&] { return fitted(composed({{"type", "trousers"}, {"inseam", 0.75}, {"leg_shape", "slim"}})); });
    const auto now = fitted(composed(dress));
    const auto then = old.get(), slim = legs.get();
    const inspect::Report p = now->inspection(), q = then->inspection(), t = slim->inspection();
    std::printf("DRESS stretch p95 %.1f %% (phase 18: %.1f %%), along the front over the bust %.1f %% (%.1f %%), gap %.2f mm, inside %zu, through cloth %zu, serious %zu (%zu)\n", 100 * p.stretchP95,
                100 * q.stretchP95, 100 * overBust(*now), 100 * overBust(*then), 1000 * p.seamGap, p.particlesInside, p.throughCloth, p.major(), q.major());
    CLO3D_CHECK(p.stretchP95 < 0.75f * q.stretchP95 && overBust(*now) < 0.03f);
    CLO3D_CHECK(p.major() == 0 && p.seamGap < 0.001f && p.particlesInside == 0 && p.throughCloth == 0);
    CLO3D_CHECK(t.seamGap < 0.001f && t.particlesInside == 0 && t.major() == 0);

    const std::vector<NamedClip> library = loadZdecnClips(body);
    const auto clip = std::find_if(library.begin(), library.end(), [](const NamedClip& c) { return c.name == "Squat"; });
    CLO3D_CHECK(clip != library.end());
    CLO3D_CHECK(slim->sim.bandDrops().size() == 1 && slim->sim.bandDrops()[0].second == 0.0f);   // at rest the waist is where it was fitted
    float mean = 0.0f, most = 0.0f;
    RunOptions o;
    o.overlapCulling = true;
    o.fitPoseClip = slim->garment.fitPoseClip;
    o.substeps = slim->garment.sim.substeps;
    o.onFrame = [&](const GarmentSimulation& s, const DeformableBodyCollider&, const MotionController&, float) {
        const auto d = s.bandDrops();
        mean = std::max(mean, d[0].first);
        most = std::max(most, d[0].second);
    };
    const MotionClothResult squat = run(body, slim->sim, *clip, o);
    std::printf("SLIM TROUSERS Squat %s stretch p95 %.1f %%, depth %.1f mm, gap %.2f mm, inside %.4f; the waist slid %.0f mm on average, %.0f mm at most\n", squat.within(Limits{}) ? "within limits" : "OUTSIDE LIMITS",
                100 * squat.worstP95, 1000 * squat.worstDepth, 1000 * squat.worstGap, squat.worstFraction, 1000 * mean, 1000 * most);
    CLO3D_CHECK(squat.within(Limits{}));
    CLO3D_CHECK(most > 0.01f && most < 0.08f && mean < 0.75f * most);   // it moves, short of its stop, and tilts: more at the back
    std::printf("test_garment_behaviour passed\n");
    return 0;
}
