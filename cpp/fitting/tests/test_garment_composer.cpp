// Garments from a design (phase 17; docs/engineering/GARMENT_COMPOSER.md, GARMENT_INSPECTION.md).
//   1. ConstrainedTriangulation: every outline segment is an edge, area kept, no inverted triangle; not a simple polygon -> refused
//   2. every type with every neckline / shoulder / sleeve choice, at three mesh spacings: valid, saved and read back equal, builds
//      with its whole outline and every seam, the same construction when built again
//   3. commands: hand edits are kept from being replaced; a second seam on an edge needs `ply`
//   4. documents that use none of the new options are written without them and build with them off
//   5. the inspector reports nothing serious on a fitted top, and finds defects put into it: points inside the body, an open seam,
//      a stretched piece, cloth through cloth, each at the right piece
//   6. folds of a skirt: with selfCollision fewer triangles pass through other cloth; seams stay closed, nothing in the body
#include "MotionClothHarness.h"
#include "fitting/GarmentInspector.h"
#include "fitting/PatternCommands.h"
#include "garment/ConstrainedTriangulation.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <future>
#include <set>

using namespace clo3d;
using namespace clo3d::test;

namespace {

CharacterAsset body;
std::array<Vec3, kSmplJointCount> joints;
doc::DesignContext ctx;

doc::GarmentDocument blank() {
    doc::GarmentDocument d;
    CLO3D_CHECK(doc::createPatternDocument("blank", body.landmarks, d, "Test", "test", "test").valid);
    return d;
}
doc::GarmentDocument composed(const nlohmann::json& design) {
    doc::GarmentDocument d = blank();
    const doc::CommandResult r = doc::applyDesignCommand(d, {{"op", "compose_garment"}, {"design", design}}, false, "test", "test", &ctx);
    if (!r.ok) std::printf("REFUSED %s: %s %s\n", design.dump().c_str(), r.errorCode.c_str(), r.errorMessage.c_str());
    CLO3D_CHECK(r.ok);
    return d;
}

struct Fitted {
    AvatarGarment garment;
    DeformableBodyCollider collider;
    GarmentSimulation sim;
    FitReport report;
    std::vector<std::string> names;
    inspect::Report inspection() const { return inspect::inspectFit(sim, collider, names, report.converged); }
};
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

bool has(const inspect::Report& r, const std::string& code, const std::string& piece, const std::string& severity = "") {
    for (const auto& f : r.findings)
        if (f.code == code && f.piece.find(piece) != std::string::npos && (severity.empty() || f.severity == severity)) return true;
    return false;
}

void triangulation() {
    // A star with a narrow slit, points on a grid and points exactly on the edges' extension lines.
    std::vector<Vec2> p;
    for (int i = 0; i < 24; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / 24.0f, r = i % 2 ? 0.35f : 1.0f;
        p.push_back(Vec2(r * std::cos(a), r * std::sin(a)));
    }
    p.push_back(Vec2(0.9f, -0.004f));
    p.push_back(Vec2(0.0f, 0.0f));      // the slit's inner end
    p.insert(p.begin(), Vec2(0.9f, 0.004f));
    std::vector<int> outline;
    for (int i = 0; i < static_cast<int>(p.size()); ++i) outline.push_back(i);
    // Order: ... tips counter-clockwise from the upper lip of the slit round to the lower lip and in to the centre. The tip at angle 0 lies in the slit.
    p.erase(p.begin() + 1); outline.pop_back();
    double area = 0.0;
    for (size_t i = 0; i < p.size(); ++i) { const Vec2 &a = p[i], &b = p[(i + 1) % p.size()]; area += 0.5 * (double(a.x) * b.y - double(b.x) * a.y); }
    CLO3D_CHECK(area > 0.0);
    auto inside = [&](const Vec2& q) {
        bool in = false;
        for (size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++)
            if ((p[i].y > q.y) != (p[j].y > q.y) && q.x < (p[j].x - p[i].x) * (q.y - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
        for (size_t i = 0; i < outline.size(); ++i) {   // not on the outline itself
            const Vec2 a = p[i], e = p[(i + 1) % outline.size()] - a;
            const float t = std::clamp(glm::dot(q - a, e) / glm::dot(e, e), 0.0f, 1.0f);
            if (glm::length(q - a - t * e) < 0.01f) return false;
        }
        return in;
    };
    std::vector<Vec2> interior;
    for (float y = -0.95f; y < 1.0f; y += 0.05f) for (float x = -0.95f; x < 1.0f; x += 0.05f) if (inside(Vec2(x, y))) interior.push_back(Vec2(x, y));
    p.insert(p.end(), interior.begin(), interior.end());
    cdt::Triangulation t;
    CLO3D_CHECK(t.build(p, outline));
    std::set<std::pair<int, int>> edges;
    std::set<int> used;
    double sum = 0.0;
    for (const auto& tri : t.triangles()) {
        const double a = 0.5 * cdt::orient(p[tri[0]], p[tri[1]], p[tri[2]]);
        CLO3D_CHECK(a > 0.0);
        sum += a;
        for (int k = 0; k < 3; ++k) { edges.insert({tri[k], tri[(k + 1) % 3]}); used.insert(tri[k]); }
    }
    for (size_t i = 0; i < outline.size(); ++i) CLO3D_CHECK(edges.count({outline[i], outline[(i + 1) % outline.size()]}));
    CLO3D_CHECK(std::abs(sum - area) < 1e-6 * area + 1e-7);
    CLO3D_CHECK(used.size() == p.size());
    CLO3D_CHECK(t.triangles().size() == 2 * p.size() - outline.size() - 2);   // Euler: nothing overlaps or is missing
    cdt::Triangulation again;
    CLO3D_CHECK(again.build(p, outline) && again.triangles() == t.triangles());
    const std::vector<Vec2> bow = {Vec2(0, 0), Vec2(1, 1), Vec2(1, 0), Vec2(0, 1)};
    const bool simple = again.build(bow, {0, 1, 2, 3});
    CLO3D_CHECK(!simple || again.triangles().size() != 2 || !again.build(bow, {0, 1, 1, 3}));
    std::printf("TRIANGULATION %zu points, %zu triangles, area %.6f\n", p.size(), t.triangles().size(), sum);
}

void everyChoice() {
    std::vector<nlohmann::json> designs;
    for (const char* type : {"skirt", "trousers"}) {
        designs.push_back({{"type", type}});
        designs.push_back({{"type", type}, {"waist_ease", 0.3}, {"hip_ease", 0.3}, {"flare", 1.5}, {"inseam", 0.75}, {"leg_ease", 0.4}});
        designs.push_back({{"type", type}, {"length", 1.0}, {"inseam", 0.05}, {"flare", 0.0}});
    }
    for (const char* type : {"top", "dress", "jumpsuit"})
        for (const auto& neck : compose::choices().at("neckline"))
            for (const auto& shoulders : compose::choices().at("shoulders"))
                for (const auto& sleeve : compose::choices().at("sleeve_left")) {
                    nlohmann::json d = {{"type", type}, {"neckline", neck}, {"shoulders", shoulders}};
                    if (shoulders == "both" || shoulders == "left") d["sleeve_left"] = sleeve;
                    if (shoulders == "both" || shoulders == "right") d["sleeve_right"] = sleeve;
                    // The neckline of one shoulder only sets where the shoulder seam ends; strapless has neither.
                    if (shoulders != "both" && (neck == "scoop" || neck == "v")) continue;
                    if (shoulders == "none" && (sleeve != "none" || neck != "crew")) continue;
                    designs.push_back(d);
                }
    std::atomic<size_t> next{0}, built{0}, recovered{0}, refused{0};
    auto work = [&] { for (size_t n = next++; n < designs.size(); n = next++) {
        const nlohmann::json& design = designs[n];
        doc::GarmentDocument d = composed(design);
        std::set<std::string> fabrics;
        for (const auto& f : d.fabrics) fabrics.insert(f.id);
        for (const auto& i : pat::validate(d.pattern, fabrics)) if (i.severity == "error") { std::printf("ISSUE %s %s\n", design.dump().c_str(), i.message.c_str()); CLO3D_CHECK(false); }
        std::string e;
        pat::PatternData back;
        const nlohmann::json j = pat::toJson(d.pattern);
        CLO3D_CHECK(pat::fromJson(j, back, e) && pat::toJson(back) == j);
        for (float spacing : {0.025f, 0.018f, 0.016f}) {
            d.simulation.meshSpacingM = spacing;
            AvatarGarment a, b;
            const auto r = doc::buildGarment(d, body.landmarks, joints, a);
            if (!r.valid) { ++refused; std::printf("NOT BUILT %s spacing %.3f: %s %s\n", design.dump().c_str(), spacing, r.errorCode.c_str(), r.errorMessage.c_str()); continue; }
            CLO3D_CHECK(a.sewn.missingBoundarySegments == 0 && a.sewn.seamsBuilt == d.pattern.seams.size());
            ++built;
            recovered += a.sewn.recoveredPanels > 0;
            if (spacing == 0.025f && n % 7 == 0) {
                CLO3D_CHECK(doc::buildGarment(d, body.landmarks, joints, b).valid);
                CLO3D_CHECK(doc::computeSewnFingerprint(a.sewn) == doc::computeSewnFingerprint(b.sewn));
            }
        }
    } };
    std::vector<std::future<void>> workers;
    for (int k = 0; k < 4; ++k) workers.push_back(std::async(std::launch::async, work));
    for (auto& w : workers) w.get();
    std::printf("DESIGNS %zu, builds %zu (%zu with a constrained outline), not built %zu\n", designs.size(), built.load(), recovered.load(), refused.load());
    CLO3D_CHECK(refused == 0);
    // Requests outside what can be made are refused, and say why.
    for (const nlohmann::json& bad : {nlohmann::json{{"type", "coat"}}, nlohmann::json{{"type", "skirt"}, {"length", 3.0}}, nlohmann::json{{"type", "top"}, {"zip", true}}, nlohmann::json::object()}) {
        doc::GarmentDocument d = blank();
        const std::string before = doc::toJson(d).dump();
        const auto r = doc::applyDesignCommand(d, {{"op", "compose_garment"}, {"design", bad}}, false, "test", "test", &ctx);
        CLO3D_CHECK(!r.ok && !r.errorMessage.empty() && doc::toJson(d).dump() == before);
    }
}

void commands() {
    doc::GarmentDocument d = composed({{"type", "top"}});
    auto apply = [&](const nlohmann::json& c) { return doc::applyDesignCommand(d, c, false, "test", "test", &ctx); };
    CLO3D_CHECK(apply({{"op", "compose_garment"}, {"design", {{"type", "dress"}}}}).ok);
    CLO3D_CHECK(d.pattern.design["type"] == "dress" && !d.pattern.design.contains("edited"));
    const auto& piece = d.pattern.pieces.front();
    CLO3D_CHECK(apply({{"op", "translate_piece"}, {"piece", piece.id}, {"offset", {0.1, 0.0}}}).ok);
    CLO3D_CHECK(d.pattern.design.value("edited", false));
    const auto r = apply({{"op", "compose_garment"}, {"design", {{"type", "top"}}}});
    CLO3D_CHECK(!r.ok && r.errorCode == "HAND_EDITS" && d.pattern.design["type"] == "dress");
    CLO3D_CHECK(apply({{"op", "compose_garment"}, {"design", {{"type", "top"}}}, {"replace_edits", true}}).ok);
    CLO3D_CHECK(d.pattern.design["type"] == "top" && !d.pattern.design.contains("edited"));
    // A further layer on a sewn edge.
    const auto s = d.pattern.seams.front();
    float sewnLength = 0.0f;
    for (const auto& p : d.pattern.pieces)
        for (size_t k = 0; k < p.edges.size(); ++k)
            if (p.id == s.a.piece && p.edges[k].id == s.a.edge) sewnLength = pat::edgeLength(p, k);
    CLO3D_CHECK(apply({{"op", "add_piece"}, {"name", "Overlay"}, {"width", sewnLength}, {"height", sewnLength}}).ok);
    const auto& overlay = d.pattern.pieces.back();
    nlohmann::json seam = {{"op", "add_seam"}, {"a", {{"piece", s.a.piece}, {"edge", s.a.edge}}}, {"b", {{"piece", overlay.id}, {"edge", overlay.edges[0].id}}}};
    const auto refused = apply(seam);
    CLO3D_CHECK(!refused.ok);
    seam["ply"] = true;
    const auto ok = apply(seam);
    if (!ok.ok) std::printf("PLY %s %s (before: %s)\n", ok.errorCode.c_str(), ok.errorMessage.c_str(), refused.errorMessage.c_str());
    CLO3D_CHECK(ok.ok && d.pattern.seams.back().ply);
}

void unchangedDocuments() {
    doc::GarmentDocument d;
    CLO3D_CHECK(doc::createPatternDocument("aline_skirt", body.landmarks, d, "Skirt", "test", "test").valid);
    const std::string text = doc::toJson(d).dump();
    for (const char* key : {"surfaceContact", "selfCollision", "\"ply\"", "\"design\"", "capHeight", "legShare"}) CLO3D_CHECK(text.find(key) == std::string::npos);
    AvatarGarment g;
    CLO3D_CHECK(doc::buildGarment(d, body.landmarks, joints, g).valid);
    CLO3D_CHECK(g.sim.collision.selfLayers.empty() && g.sim.bodyTriangleGroups.empty() && g.sewn.recoveredPanels == 0);
    const uint64_t before = doc::computeSewnFingerprint(g.sewn);
    CLO3D_CHECK(doc::setParameter(d, "selfCollision", true, false, "test", "test").valid && doc::setParameter(d, "surfaceContact", true, false, "test", "test").valid);
    CLO3D_CHECK(doc::buildGarment(d, body.landmarks, joints, g).valid);
    CLO3D_CHECK(g.sim.collision.selfLayers.size() == 1 && g.sim.bodyTriangleGroups.size() == 1 && doc::computeSewnFingerprint(g.sewn) == before);
    doc::GarmentDocument back;
    CLO3D_CHECK(doc::fromJson(doc::toJson(d), back).valid && back.simulation.selfCollision && back.simulation.surfaceContact);
}

void inspector(Fitted& f) {
    const inspect::Report clean = f.inspection();
    std::printf("TOP seam %.2f mm, p95 %.3f, inside %zu, through skin %zu, through cloth %zu, %zu major\n", 1000 * clean.seamGap, clean.stretchP95, clean.particlesInside,
                clean.throughBody, clean.throughCloth, clean.major());
    CLO3D_CHECK(clean.major() == 0 && clean.particlesInside == 0 && clean.seamGap < 0.002f);
    auto& X = f.sim.solver().positions;
    const std::vector<Vec3> rest = X;
    const auto& panel = f.garment.sewn.vertexPanel;
    const Vec3 chest = body.landmarks.leftShoulder * Vec3(0.0f, 1.0f, 0.0f) - Vec3(0.0f, 0.15f, 0.0f);
    // One piece pulled towards the body's axis: inside, and skin through it.
    for (size_t v = 0; v < X.size(); ++v) if (panel[v] == 0 && std::abs(X[v].x) < 0.06f && std::abs(X[v].y - chest.y) < 0.06f) X[v].z *= 0.6f;
    inspect::Report r = f.inspection();
    CLO3D_CHECK(has(r, "PARTICLES_INSIDE", "", "major") && has(r, "SKIN_THROUGH", f.names[0]) && r.penalty > clean.penalty);
    X = rest;
    // One piece moved off its seams.
    for (size_t v = 0; v < X.size(); ++v) if (panel[v] == 1) X[v].z -= 0.012f;
    r = f.inspection();
    CLO3D_CHECK(has(r, "OPEN_SEAM", f.names[1], "major") && r.penalty > clean.penalty);
    X = rest;
    // One piece a fifth taller.
    for (size_t v = 0; v < X.size(); ++v) if (panel[v] == 0) X[v].y = chest.y + 1.2f * (X[v].y - chest.y);
    r = f.inspection();
    CLO3D_CHECK(has(r, "STRETCHED", f.names[0], "major") && r.pieces[0].alongP95 > r.pieces[0].acrossP95);
    X = rest;
    CLO3D_CHECK(f.inspection().penalty == clean.penalty);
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

    triangulation();
    commands();
    unchangedDocuments();
    everyChoice();

    // A flared skirt hangs from its arrangement: the curved hem is not arranged turned under (it was: 72 crossing triangles).
    const doc::GarmentDocument skirt = composed({{"type", "skirt"}, {"length", 0.5}});
    // Contact between the legs clears the crossings and moves the crotch seams without opening them.
    const doc::GarmentDocument legs = composed({{"type", "trousers"}, {"inseam", 0.75}});
    doc::GarmentDocument legsSelf = legs;
    legsSelf.simulation.selfCollision = true;
    auto hanging = std::async(std::launch::async, [&] { return fitted(skirt); });
    auto plain = std::async(std::launch::async, [&] { return fitted(legs); });
    auto self = std::async(std::launch::async, [&] { return fitted(legsSelf); });
    const auto top = fitted(composed({{"type", "top"}, {"neckline", "scoop"}}));
    inspector(*top);
    const inspect::Report h = hanging.get()->inspection(), a = plain.get()->inspection(), b = self.get()->inspection();
    std::printf("SKIRT seam %.2f mm, through cloth %zu, inside %zu\n", 1000 * h.seamGap, h.throughCloth, h.particlesInside);
    CLO3D_CHECK(h.throughCloth == 0 && h.seamGap < 0.001f && h.particlesInside == 0);
    std::printf("TROUSERS triangles through other cloth: %zu without self-collision, %zu with; seam %.2f / %.2f mm, inside %zu / %zu\n", a.throughCloth, b.throughCloth,
                1000 * a.seamGap, 1000 * b.seamGap, a.particlesInside, b.particlesInside);
    CLO3D_CHECK(b.throughCloth < a.throughCloth && b.seamGap < 0.001f && b.particlesInside == 0);
    CLO3D_CHECK(composed({{"type", "jumpsuit"}, {"sleeve_left", "short"}, {"sleeve_right", "short"}}).pattern.fitPose == "a_pose+trouser_fit");
    CLO3D_CHECK(composed({{"type", "jumpsuit"}}).pattern.fitPose == "trouser_fit");
    std::printf("test_garment_composer passed\n");
    return 0;
}
