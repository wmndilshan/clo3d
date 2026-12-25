// Construction and seams of designed garments (phase 18; docs/engineering/GARMENT_COMPOSER.md).
//   1. every construction option, alone and combined, at three mesh spacings: saved and read back equal, builds with its whole
//      outline and every seam; an option without a place on the garment is refused with a reason
//   2. documents that do not ask for the new seams, friction and options are written without them and build with them off
//   3. friction from contact pressure holds at most coefficient x normal correction; the earlier slip damping is unchanged
//   4. pressed seams: the seams of a darted, zipped dress lie flatter than free hinges, closed, with nothing in the body
//   5. full-length trousers walk and squat within the project's motion limits (they did neither in phase 17)
#include "MotionClothHarness.h"
#include "fitting/GarmentInspector.h"
#include "fitting/PatternCommands.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <future>

using namespace clo3d;
using namespace clo3d::test;

namespace {

CharacterAsset body;
std::array<Vec3, kSmplJointCount> joints;
doc::DesignContext ctx;

doc::CommandResult compose(doc::GarmentDocument& d, const nlohmann::json& design) {
    CLO3D_CHECK(doc::createPatternDocument("blank", body.landmarks, d, "Test", "test", "test").valid);
    return doc::applyDesignCommand(d, {{"op", "compose_garment"}, {"design", design}}, false, "test", "test", &ctx);
}
doc::GarmentDocument composed(const nlohmann::json& design, bool sewnLikeCloth = true) {
    doc::GarmentDocument d;
    const auto r = compose(d, design);
    if (!r.ok) std::printf("REFUSED %s: %s\n", design.dump().c_str(), r.errorMessage.c_str());
    CLO3D_CHECK(r.ok);
    d.simulation.selfCollision = true;
    d.simulation.pressedSeams = d.simulation.contactFriction = sewnLikeCloth;
    return d;
}

struct Fitted {
    AvatarGarment garment;
    DeformableBodyCollider collider;
    GarmentSimulation sim;
    FitReport report;
    std::vector<std::string> names;
    inspect::Report inspection() const { return inspect::inspectFit(sim, collider, names, report.converged); }
    float seamAngle95() const {
        std::vector<float> a = sim.seamAngles();
        std::sort(a.begin(), a.end());
        return a.empty() ? 0.0f : a[static_cast<size_t>(0.95 * static_cast<double>(a.size() - 1))] * 57.29578f;
    }
};
// Largest difference between a fitted edge's local length and the pattern's, over the edges with this name.
float unevenness(const Fitted& f, const std::string& edge) {
    float worst = 0.0f;
    const SewnGarment& g = f.sim.garment();
    const auto& x = f.sim.solver().positions;
    for (const auto& [key, name] : g.edgeNames) {
        const auto it = g.edgeVertices.find(key);
        if (name.size() < edge.size() || name.compare(name.size() - edge.size(), edge.size(), edge) != 0 || it == g.edgeVertices.end()) continue;
        for (size_t k = 1; k < it->second.size(); ++k) {
            const uint32_t a = it->second[k - 1], b = it->second[k];
            const float cut = glm::length(g.flatMesh.vertices[a] - g.flatMesh.vertices[b]);
            if (cut > 0.004f) worst = std::max(worst, std::abs(glm::length(x[a] - x[b]) / cut - 1.0f));
        }
    }
    return worst;
}
// Farthest that the edges whose name ends like this stand off the body.
float standsOff(const Fitted& f, const std::string& edge) {
    float worst = 0.0f;
    const SewnGarment& g = f.sim.garment();
    for (const auto& [key, name] : g.edgeNames) {
        const auto it = g.edgeVertices.find(key);
        if (name.size() < edge.size() || name.compare(name.size() - edge.size(), edge.size(), edge) != 0 || it == g.edgeVertices.end()) continue;
        for (uint32_t v : it->second) { const BodyContact c = f.collider.closest(f.sim.solver().positions[v]); if (c.found) worst = std::max(worst, c.signedDistance); }
    }
    return worst;
}
std::unique_ptr<Fitted> fitted(doc::GarmentDocument d) {
    auto f = std::make_unique<Fitted>();
    const auto br = doc::buildGarment(d, body.landmarks, joints, f->garment);
    if (!br.valid) std::printf("BUILD %s %s\n", br.errorCode.c_str(), br.errorMessage.c_str());
    CLO3D_CHECK(br.valid);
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

void everyOption() {
    using J = nlohmann::json;
    std::vector<J> designs;
    for (const char* closure : {"none", "zip_back", "zip_front"}) {
        for (const char* darts : {"none", "waist"}) {
            for (const char* shoulders : {"both", "left", "none"}) designs.push_back(J{{"type", "dress"}, {"shoulders", shoulders}, {"darts", darts}, {"closure", closure}});
            designs.push_back(J{{"type", "dress"}, {"neckline", "square"}, {"sleeve_left", "long"}, {"sleeve_right", "short"}, {"cuffs", "band"}, {"darts", darts}, {"closure", closure}});
            for (const char* finish : {"elastic", "band"}) designs.push_back(J{{"type", "skirt"}, {"waist_finish", finish}, {"darts", darts}, {"closure", closure}, {"waist_height", "high"}});
        }
        for (float gather : {1.2f, 1.5f}) {
            designs.push_back(J{{"type", "dress"}, {"gather", gather}, {"closure", closure}});
            designs.push_back(J{{"type", "skirt"}, {"waist_finish", "band"}, {"gather", gather}, {"closure", closure}});
        }
        for (const char* finish : {"elastic", "band"})
            for (const char* height : {"mid", "high"}) designs.push_back(J{{"type", "trousers"}, {"inseam", 0.75}, {"waist_finish", finish}, {"waist_height", height}, {"closure", closure}, {"seat_rise", 0.06}});
        designs.push_back(J{{"type", "jumpsuit"}, {"closure", closure}, {"inseam", 0.75}});
        designs.push_back(J{{"type", "jumpsuit"}, {"closure", closure}, {"shoulders", "none"}, {"seat_rise", 0.0}});
        designs.push_back(J{{"type", "top"}, {"neckline", "crew"}, {"collar", "stand"}, {"closure", closure}, {"sleeve_left", "elbow"}, {"sleeve_right", "elbow"}, {"cuffs", "band"}});
        designs.push_back(J{{"type", "dress"}, {"neckline", "crew"}, {"collar", "stand"}, {"closure", closure}, {"darts", "waist"}});
    }
    designs.push_back(J{{"type", "dress"}, {"neckline", "v"}, {"closure", "zip_back"}, {"darts", "waist"}});
    std::atomic<size_t> next{0}, built{0}, bad{0};
    auto work = [&] { for (size_t n = next++; n < designs.size(); n = next++) {
        doc::GarmentDocument d;
        const auto r = compose(d, designs[n]);
        if (!r.ok) { ++bad; std::printf("REFUSED %s: %s\n", designs[n].dump().c_str(), r.errorMessage.c_str()); continue; }
        std::string e;
        pat::PatternData back;
        const nlohmann::json j = pat::toJson(d.pattern);
        CLO3D_CHECK(pat::fromJson(j, back, e) && pat::toJson(back) == j);
        d.simulation.pressedSeams = d.simulation.contactFriction = true;
        doc::GarmentDocument again;
        CLO3D_CHECK(doc::fromJson(doc::toJson(d), again).valid && again.simulation.pressedSeams && again.simulation.contactFriction);
        for (float spacing : {0.025f, 0.018f, 0.030f}) {
            d.simulation.meshSpacingM = spacing;
            AvatarGarment a;
            const auto b = doc::buildGarment(d, body.landmarks, joints, a);
            if (!b.valid || a.sewn.missingBoundarySegments != 0 || a.sewn.seamsBuilt != d.pattern.seams.size()) {
                ++bad;
                std::printf("NOT BUILT %s spacing %.3f: %s\n", designs[n].dump().c_str(), spacing, b.errorMessage.c_str());
                continue;
            }
            ++built;
            CLO3D_CHECK(designs[n].contains("gather") == !a.sewn.gathered.empty() || designs[n].contains("cuffs"));
        }
    } };
    std::vector<std::future<void>> workers;
    for (int k = 0; k < 4; ++k) workers.push_back(std::async(std::launch::async, work));
    for (auto& w : workers) w.get();
    std::printf("OPTIONS %zu designs, %zu builds, %zu not\n", designs.size(), built.load(), bad.load());
    CLO3D_CHECK(bad == 0);
    for (const J& no : {J{{"type", "dress"}, {"waist_finish", "band"}}, J{{"type", "skirt"}, {"gather", 1.3}}, J{{"type", "dress"}, {"gather", 1.3}, {"darts", "waist"}},
                        J{{"type", "trousers"}, {"darts", "waist"}}, J{{"type", "top"}, {"cuffs", "band"}}, J{{"type", "top"}, {"collar", "stand"}, {"neckline", "v"}},
                        J{{"type", "dress"}, {"neckline", "v"}, {"closure", "zip_front"}}, J{{"type", "dress"}, {"gather", 2.0}}, J{{"type", "top"}, {"waist_height", "high"}}}) {
        doc::GarmentDocument d;
        const auto r = compose(d, no);
        CLO3D_CHECK(!r.ok && !r.errorMessage.empty());
    }
}

// A facing is a second layer of the cloth along the edge: its triangles take a doubled material, and it can be taken off.
void facing() {
    doc::GarmentDocument d = composed({{"type", "dress"}, {"shoulders", "none"}, {"closure", "zip_back"}});
    auto count = [&] { size_t n = 0; for (const auto& p : d.pattern.pieces) for (const auto& e : p.edges) n += e.faced; return n; };
    auto doubled = [&] {
        AvatarGarment g;
        CLO3D_CHECK(doc::buildGarment(d, body.landmarks, joints, g).valid);
        return std::count_if(g.sewn.triangleMaterial.begin(), g.sewn.triangleMaterial.end(), [](uint8_t m) { return m != 0; });
    };
    const size_t faced = count();
    const auto with = doubled();
    CLO3D_CHECK(faced > 0 && with > 0);
    const pat::PatternData before = d.pattern;
    for (const auto& p : before.pieces)
        for (const auto& e : p.edges)
            if (e.faced) CLO3D_CHECK(doc::applyDesignCommand(d, {{"op", "set_edge_facing"}, {"piece", p.id}, {"edge", e.id}, {"faced", false}}, false, "test", "test", &ctx).ok);
    CLO3D_CHECK(count() == 0 && doubled() == 0 && pat::toJson(d.pattern).dump().find("\"faced\"") == std::string::npos);
    std::printf("FACING %zu edges, %td doubled triangles; none when taken off\n", faced, with);
}

// Dashes along a line end wherever a period ends, also exactly on a point of the line (the zip teeth once hung there).
void dashes() {
    std::vector<Vec3> x, n;
    DetailStroke st;
    st.dash = 0.0016f; st.gap = 0.0010f; st.width = 0.002f;
    float length = 0.0f;
    for (uint32_t k = 0; k < 4000; ++k) {
        x.push_back(Vec3(length, 0.0f, 0.0f));
        n.push_back(Vec3(0.0f, 0.0f, 1.0f));
        DetailAnchor a;
        a.v = {k, k, k};
        a.w = Vec3(1.0f, 0.0f, 0.0f);
        st.points.push_back(a);
        length += 0.0026f * static_cast<float>(1 + k % 13);
    }
    GarmentDetails d;
    d.strokes.push_back(st);
    GarmentDetails::Meshes out;
    d.build(x, n, out);
    const size_t quads = out.byMaterial[st.material].indices.size() / 6;
    std::printf("DASHES %zu on %.1f m of teeth\n", quads, x.back().x);
    CLO3D_CHECK(quads > static_cast<size_t>(0.9f * x.back().x / 0.0026f));
}

void offByDefault() {
    doc::GarmentDocument d;
    CLO3D_CHECK(doc::createPatternDocument("aline_skirt", body.landmarks, d, "Skirt", "test", "test").valid);
    const std::string text = doc::toJson(d).dump();
    for (const char* key : {"pressedSeams", "contactFriction", "\"layers\"", "\"gather\"", "\"closure\"", "\"half\"", "\"faced\""}) CLO3D_CHECK(text.find(key) == std::string::npos);
    AvatarGarment g;
    CLO3D_CHECK(doc::buildGarment(d, body.landmarks, joints, g).valid);
    CLO3D_CHECK(g.sim.seamBending == 0.0f && !g.sim.coulombFriction && !g.fit.bandSewnTogether && !g.fit.bandEvenTension && g.sewn.gathered.empty() && g.details.empty());
}

void friction() {
    DeformableBodyCollider c;
    CLO3D_CHECK(buildBodyCollider(c, body, true));
    poseCollider(body, c, MotionController::kAPoseClip);
    c.snapToCurrent();
    const BodyContact at = c.closest(Vec3(0.0f, body.landmarks.naturalWaistY, 0.3f));
    CLO3D_CHECK(at.found);
    const Vec3 along = glm::normalize(glm::cross(at.normal, Vec3(0.0f, 1.0f, 0.0f)));
    auto slip = [&](bool coulomb, float mu, float press) {   // a particle pushed `press` into the 8 mm offset while it slides 2 mm
        const Vec3 from = at.point + at.normal * 0.008f;
        std::vector<Vec3> x{from + along * 0.002f - at.normal * press}, before{from};
        DeformableBodyCollider::ProjectionCache cache;
        cache.coulomb = coulomb;
        c.project(x, {1.0f}, 0.008f, &before, mu, &cache);
        return glm::dot(x[0] - from, along);
    };
    const float light = slip(true, 0.4f, 0.0005f), hard = slip(true, 0.4f, 0.004f), free = slip(true, 0.0f, 0.004f), damped = slip(false, 0.3f, 0.0005f);
    std::printf("FRICTION slip of 2 mm: light contact %.2f mm, firm contact %.2f mm, frictionless %.2f mm; slip damping 0.3: %.2f mm\n", 1000 * light, 1000 * hard, 1000 * free, 1000 * damped);
    CLO3D_CHECK(light > hard && free >= light && std::abs((free - light) - 0.4f * 0.0005f) < 0.0002f && hard < 0.0008f);
    CLO3D_CHECK(std::abs(damped - 0.7f * 0.002f) < 0.0002f);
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

    everyOption();
    facing();
    dashes();
    offByDefault();
    friction();

    const nlohmann::json dress = {{"type", "dress"}, {"neckline", "scoop"}, {"darts", "waist"}, {"closure", "zip_back"}};
    auto hinged = std::async(std::launch::async, [&] { return fitted(composed(dress, false)); });
    auto gathered = std::async(std::launch::async, [&] { return fitted(composed({{"type", "dress"}, {"gather", 1.35}, {"closure", "zip_back"}})); });
    auto legs = std::async(std::launch::async, [&] { return fitted(composed({{"type", "trousers"}, {"inseam", 0.75}})); });
    const auto pressed = fitted(composed(dress));
    const auto before = hinged.get(), full = gathered.get(), trousers = legs.get();
    const inspect::Report p = pressed->inspection(), g = full->inspection(), t = trousers->inspection();
    std::printf("DRESS seam angle p95: free hinges %.0f deg, pressed %.0f deg; gap %.2f mm, inside %zu, through cloth %zu, serious %d\n", before->seamAngle95(), pressed->seamAngle95(),
                1000 * p.seamGap, p.particlesInside, p.throughCloth, static_cast<int>(p.major()));
    CLO3D_CHECK(pressed->seamAngle95() < 0.75f * before->seamAngle95() && p.seamGap < 0.001f && p.particlesInside == 0 && p.throughCloth == 0 && p.major() == 0);
    std::printf("GATHERED gap %.2f mm, inside %zu, through cloth %zu, stretch p95 %.1f %%\n", 1000 * g.seamGap, g.particlesInside, g.throughCloth, 100 * g.stretchP95);
    CLO3D_CHECK(g.seamGap < 0.001f && g.particlesInside == 0 && g.stretchP95 < 0.10f);
    CLO3D_CHECK(t.seamGap < 0.001f && t.particlesInside == 0);
    // A waist held by the body has the same tension all round (bound point by point it differed by up to 38 %), and the side
    // seams under the arms follow the body (they stood out like wings before the bodice had length over the bust).
    const float waist = unevenness(*trousers, "Leg/Waist"), side = std::max(standsOff(*pressed, "/Side L"), standsOff(*pressed, "/Side R"));
    std::printf("BAND largest local strain of the trouser waist %.1f %%; SIDE SEAMS of the bodice stand off at most %.1f mm\n", 100 * waist, 1000 * side);
    CLO3D_CHECK(waist < 0.08f && side < 0.04f);

    const std::vector<NamedClip> library = loadZdecnClips(body);
    auto play = [&](const char* name) {
        const auto clip = std::find_if(library.begin(), library.end(), [&](const NamedClip& c) { return c.name == name; });
        CLO3D_CHECK(clip != library.end());
        RunOptions o;
        o.overlapCulling = true;
        o.fitPoseClip = trousers->garment.fitPoseClip;
        o.substeps = trousers->garment.sim.substeps;
        return run(body, trousers->sim, *clip, o);
    };
    auto squatting = std::async(std::launch::async, [&] { return play("Squat"); });
    const MotionClothResult walk = play("Walk"), squat = squatting.get();
    for (const auto& [name, m] : {std::pair<const char*, const MotionClothResult*>{"Walk", &walk}, {"Squat", &squat}})
        std::printf("TROUSERS %-5s %s stretch p95 %.1f %%, depth %.1f mm, gap %.2f mm, inside %.4f\n", name, m->within(Limits{}) ? "within limits" : "OUTSIDE LIMITS", 100 * m->worstP95,
                    1000 * m->worstDepth, 1000 * m->worstGap, m->worstFraction);
    CLO3D_CHECK(walk.within(Limits{}) && squat.within(Limits{}));
    std::printf("test_garment_construction passed\n");
    return 0;
}
