// Controlled scenes for the body collision changes of the school uniform motion work (SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md,
// SCHOOL_UNIFORM_TRIANGLE_CONTACT_IMPLEMENTATION.md, SCHOOL_UNIFORM_SPIN_ROOT_CAUSE.md):
//
//  1. Winding-number inside test and exterior hull on two overlapping closed bodies ("torso" and "arm" ellipsoids):
//     exact inside/outside, every exposed triangle on the union boundary (checked against the analytic ellipsoids),
//     buried triangles culled.
//  2. Side-keeping projection (ArmSideRule mode 4): trunk cloth inside the arm leaves on the torso side, outside the
//     whole body; the ordinary projection sends the same point over the arm (the roll-up mechanism).
//  3. Substep friction reference: cloth resting on a moving body follows it; the legacy reference drags it backwards.
//  4. Triangle-level contact (BodyClothTriangleContact): a finger crossing a cloth face between particles, fast, near
//     miss, touching, edge-edge, back of the hand, invalid start, barycentric weights, adjacent contacts, determinism.
//     Collision is checked resolved with the exact triangle-triangle measure (ArmClothIntersector), not by the pass's
//     own counters.
#include "core/TestCheck.h"
#include "fitting/ArmClothIntersection.h"
#include "fitting/BodyClothTriangleContact.h"
#include "physics/XPBDClothSolver.h"
#include <cmath>
#include <functional>
#include <cstdio>
#include <cstdlib>

using namespace clo3d;

namespace {

struct Ellipsoid { Vec3 c, r; };
// Implicit value: < 1 inside the analytic surface.
float implicit(const Ellipsoid& e, const Vec3& p) { const Vec3 q = (p - e.c) / e.r; return glm::length(q); }

// Closed UV ellipsoid, outward triangles.
void addEllipsoid(GarmentMesh& m, const Ellipsoid& e, int rings = 48, int segs = 64) {
    const uint32_t base = static_cast<uint32_t>(m.vertices.size());
    m.vertices.push_back(e.c + Vec3(0, e.r.y, 0));
    for (int i = 1; i < rings; ++i) {
        const float th = 3.14159265f * i / rings;
        for (int j = 0; j < segs; ++j) {
            const float ph = 6.2831853f * j / segs;
            m.vertices.push_back(e.c + Vec3(e.r.x * std::sin(th) * std::cos(ph), e.r.y * std::cos(th), e.r.z * std::sin(th) * std::sin(ph)));
        }
    }
    m.vertices.push_back(e.c - Vec3(0, e.r.y, 0));
    const uint32_t south = static_cast<uint32_t>(m.vertices.size() - 1);
    const auto v = [&](int ring, int j) { return base + 1 + static_cast<uint32_t>((ring - 1) * segs + ((j + segs) % segs)); };
    for (int j = 0; j < segs; ++j) { m.indices.push_back(base); m.indices.push_back(v(1, j + 1)); m.indices.push_back(v(1, j)); }
    for (int i = 1; i < rings - 1; ++i)
        for (int j = 0; j < segs; ++j) {
            const uint32_t a = v(i, j), b = v(i, j + 1), c = v(i + 1, j + 1), d = v(i + 1, j);
            for (uint32_t k : {a, b, c, a, c, d}) m.indices.push_back(k);
        }
    for (int j = 0; j < segs; ++j) { m.indices.push_back(south); m.indices.push_back(v(rings - 1, j)); m.indices.push_back(v(rings - 1, j + 1)); }
}

double signedVolume(const GarmentMesh& m) {
    double v = 0.0;
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3)
        v += glm::dot(glm::dvec3(m.vertices[m.indices[t]]), glm::cross(glm::dvec3(m.vertices[m.indices[t + 1]]), glm::dvec3(m.vertices[m.indices[t + 2]]))) / 6.0;
    return v;
}

// Body: torso + right-side arm sunk 20 mm into it (as SMPL's upper arm). Part labels 1 / 2, regions 1 / 2.
const Ellipsoid kTorso{Vec3(0.0f, 1.2f, 0.0f), Vec3(0.15f, 0.30f, 0.10f)};
const Ellipsoid kArm{Vec3(0.15f + 0.04f - 0.02f, 1.2f, 0.0f), Vec3(0.04f, 0.25f, 0.04f)};

void buildBody(DeformableBodyCollider& col, GarmentMesh& mesh, std::vector<int8_t>& part) {
    mesh = GarmentMesh();
    addEllipsoid(mesh, kTorso);
    const size_t armFirst = mesh.vertices.size();
    addEllipsoid(mesh, kArm, 48, 32);
    CLO3D_CHECK(col.build(mesh));
    part.assign(mesh.vertices.size(), 1);
    for (size_t i = armFirst; i < part.size(); ++i) part[i] = 2;
    col.configureOverlapParts(part, std::vector<char>(part.size(), 0));
    col.setVertexRegions(part);
}

void testExteriorHull() {
    DeformableBodyCollider col;
    GarmentMesh mesh;
    std::vector<int8_t> part;
    buildBody(col, mesh, part);
    CLO3D_CHECK(signedVolume(mesh) > 0.0);
    // Inside test against the analytic shapes (points well away from the faceted surfaces).
    const Vec3 torsoOnly = kTorso.c, armOnly = kArm.c + Vec3(0.02f, 0, 0), overlap = Vec3(0.145f, 1.2f, 0.0f), outside = Vec3(0.30f, 1.2f, 0.0f);
    CLO3D_CHECK(col.insideBody(torsoOnly) && col.insideBody(armOnly) && col.insideBody(overlap) && !col.insideBody(outside));
    CLO3D_CHECK(col.rayWinding(overlap, Vec3(0.3f, 0.5f, 0.81f)) == 2);   // inside both parts

    col.setExteriorHull(true);
    size_t culled = 0, exposedBuried = 0, keptOutside = 0;
    for (uint32_t t = 0; t < col.triangleCount(); ++t) {
        const Vec3 c = (col.triangleQueryVertex(t, 0) + col.triangleQueryVertex(t, 1) + col.triangleQueryVertex(t, 2)) / 3.0f;
        const bool arm = part[col.triangleRenderVertex(t, 0)] == 2;
        const float other = implicit(arm ? kTorso : kArm, c);
        if (col.triangleCulled(t)) { ++culled; continue; }
        // An exposed triangle must not be inside the other body (2 mm margin for faceting).
        const Ellipsoid& o = arm ? kTorso : kArm;
        if (other < 1.0f - 0.002f / std::min(o.r.x, o.r.z)) ++exposedBuried; else ++keptOutside;
    }
    std::printf("METRIC exterior_hull triangles=%zu culled=%zu exposed_buried=%zu kept=%zu\n", col.triangleCount(), culled, exposedBuried, keptOutside);
    CLO3D_CHECK(culled > 0);
    CLO3D_CHECK(exposedBuried == 0);

    // Signs at the crease: a point inside the arm right next to where it enters the torso is inside.
    const Vec3 nearCrease(0.152f, 1.2f, 0.035f);
    CLO3D_CHECK(col.insideBody(nearCrease) == (implicit(kArm, nearCrease) < 1.0f || implicit(kTorso, nearCrease) < 1.0f));
    const BodyContact c = col.closest(nearCrease);
    CLO3D_CHECK(c.found && (c.signedDistance < 0.0f) == col.insideBody(nearCrease));
    std::printf("PASS exterior hull\n");
}

// One particle projected by the collider with the given rule; returns the result.
Vec3 projectOne(DeformableBodyCollider& col, Vec3 p, int mode) {
    std::vector<Vec3> P{p};
    std::vector<float> w{1.0f};
    DeformableBodyCollider::ArmSideRule rule;
    rule.mode = mode;
    rule.minFacing = 0.0f;
    rule.trunk = {1};
    if (mode) col.enableArmSideQueries(0.0f);
    col.project(P, w, 0.008f, nullptr, 0.0f, nullptr, mode ? &rule : nullptr);
    return P[0];
}

void testSideKeeping() {
    DeformableBodyCollider col;
    GarmentMesh mesh;
    std::vector<int8_t> part;
    buildBody(col, mesh, part);
    col.setExteriorHull(true);
    // Trunk cloth inside the arm where it has sunk into the torso: 35 mm from the arm's outer face and 43 mm from the
    // crease, so the nearest exterior point is over the arm.
    const Vec3 p(kArm.c.x + 0.005f, 1.2f, 0.0f);
    CLO3D_CHECK(col.insideBody(p));
    const Vec3 ordinary = projectOne(col, p, 0);
    const Vec3 kept = projectOne(col, p, 4);
    std::printf("METRIC side_keeping start_x=%.4f ordinary=(%.4f %.4f %.4f) kept=(%.4f %.4f %.4f)\n", p.x, ordinary.x, ordinary.y, ordinary.z, kept.x, kept.y, kept.z);
    CLO3D_CHECK(ordinary.x > kArm.c.x + kArm.r.x * 0.9f);        // over the arm: the capture
    CLO3D_CHECK(!col.insideBody(kept));                             // outside the whole body
    CLO3D_CHECK(kept.x < kArm.c.x);                                 // still on the torso side of the arm
    CLO3D_CHECK(implicit(kArm, kept) >= 1.0f && implicit(kTorso, kept) >= 1.0f);
    std::printf("PASS side keeping\n");
}

void testFrictionReference() {
    for (int fixed = 0; fixed < 2; ++fixed) {
        GarmentMesh mesh;
        addEllipsoid(mesh, kTorso);
        DeformableBodyCollider col;
        CLO3D_CHECK(col.build(mesh));
        col.setSubstepFrictionReference(fixed == 1);
        // Particle resting on top of the body, which then moves +x by 10 mm per frame (8 substeps).
        std::vector<Vec3> P{kTorso.c + Vec3(0.0f, kTorso.r.y + 0.008f, 0.0f)};
        std::vector<float> w{1.0f};
        const Vec3 start = P[0];
        const float step = 0.010f;
        GarmentMesh moved = mesh;
        for (int frame = 0; frame < 3; ++frame) {
            for (auto& v : moved.vertices) v.x += step;
            col.update(moved.vertices);
            for (int s = 0; s < 8; ++s) {
                std::vector<Vec3> prev = P;   // start of the substep (the particle has no velocity of its own)
                col.setInterpolation((s + 1) / 8.0f);
                P[0].y -= 0.0005f;            // a little gravity, so it is in contact
                col.project(P, w, 0.008f, &prev, 1.0f);
            }
        }
        const float dx = P[0].x - start.x;
        std::printf("METRIC friction_reference fixed=%d particle_dx_mm=%.2f body_dx_mm=%.2f\n", fixed, dx * 1000.0f, 3 * step * 1000.0f);
        if (fixed) CLO3D_CHECK(std::abs(dx - 3 * step) < 0.1f * 3 * step);   // full friction: moves with the body
        else CLO3D_CHECK(dx < 0.5f * 3 * step);                              // legacy: left behind (dragged back once a frame)
    }
    std::printf("PASS friction reference\n");
}

// One particle in contact with an animated body, run through DeformableBodyCollider::project exactly as GarmentSimulation
// does: per frame update(pose), then per substep setInterpolation, a small push towards the body (gravity-like, so the
// particle stays in contact), and the projection with friction. Returns the particle after every substep.
std::vector<Vec3> frictionRun(const GarmentMesh& rest, const std::function<void(int, GarmentMesh&)>& pose, Vec3 particle, const Vec3& towardBody,
                              float friction, bool fixed, int frames, int substeps = 8, const std::function<Vec3(int, int)>* ownMotion = nullptr) {
    DeformableBodyCollider col;
    CLO3D_CHECK(col.build(rest));
    col.setSubstepFrictionReference(fixed);
    std::vector<Vec3> P{particle}, trace;
    const std::vector<float> w{1.0f};
    GarmentMesh m = rest;
    for (int f = 0; f < frames; ++f) {
        pose(f, m);
        col.update(m.vertices);
        for (int s = 0; s < substeps; ++s) {
            const std::vector<Vec3> prev = P;
            col.setInterpolation(static_cast<float>(s + 1) / static_cast<float>(substeps));
            P[0] += towardBody * 0.0005f;
            if (ownMotion) P[0] += (*ownMotion)(f, s);
            col.project(P, w, 0.008f, &prev, friction);
            trace.push_back(P[0]);
        }
    }
    return trace;
}

void testFrictionReferenceMotion() {
    GarmentMesh body;
    addEllipsoid(body, kTorso);
    const Vec3 top = kTorso.c + Vec3(0.0f, kTorso.r.y + 0.008f, 0.0f);
    // 1. Rotation about the body's vertical axis, 3 deg per frame: a particle on the side (+x) must turn with the body
    //    (full friction). Angle measured about the axis.
    {
        const float step = glm::radians(3.0f);
        const auto rotate = [&](int f, GarmentMesh& m) {
            const float a = step * (f + 1);
            for (size_t i = 0; i < m.vertices.size(); ++i) {
                const Vec3 q = body.vertices[i] - kTorso.c;
                m.vertices[i] = kTorso.c + Vec3(q.x * std::cos(a) + q.z * std::sin(a), q.y, -q.x * std::sin(a) + q.z * std::cos(a));
            }
        };
        const Vec3 side = kTorso.c + Vec3(kTorso.r.x + 0.008f, 0.0f, 0.0f);
        for (int fixed = 0; fixed < 2; ++fixed) {
            const auto t = frictionRun(body, rotate, side, Vec3(-1, 0, 0), 1.0f, fixed == 1, 4);
            const Vec3 q = t.back() - kTorso.c;
            const float angle = std::atan2(-q.z, q.x);   // same sense as the body rotation
            std::printf("METRIC friction_rotation fixed=%d particle_deg=%.2f body_deg=%.2f\n", fixed, glm::degrees(angle), glm::degrees(4 * step));
            if (fixed) CLO3D_CHECK(std::abs(angle - 4 * step) < 0.15f * 4 * step);
            else CLO3D_CHECK(angle < 0.5f * 4 * step);
        }
    }
    // 2. A limb swinging about a pivot at its end (a forearm about the elbow), 2 deg per frame about z: a particle resting
    //    on top near the far end must follow the arc.
    {
        GarmentMesh limb;
        const Ellipsoid arm{Vec3(0.15f, 1.0f, 0.0f), Vec3(0.15f, 0.03f, 0.03f)};
        addEllipsoid(limb, arm, 24, 24);
        const Vec3 pivot(0.0f, 1.0f, 0.0f);
        const float step = glm::radians(2.0f);
        const auto swing = [&](int f, GarmentMesh& m) {
            const float a = step * (f + 1);
            for (size_t i = 0; i < m.vertices.size(); ++i) {
                const Vec3 q = limb.vertices[i] - pivot;
                m.vertices[i] = pivot + Vec3(q.x * std::cos(a) - q.y * std::sin(a), q.x * std::sin(a) + q.y * std::cos(a), q.z);
            }
        };
        const Vec3 onTop = Vec3(0.24f, 1.0f + 0.03f * std::sqrt(1.0f - 0.36f) + 0.008f, 0.0f);
        for (int fixed = 0; fixed < 2; ++fixed) {
            const auto t = frictionRun(limb, swing, onTop, Vec3(0, -1, 0), 1.0f, fixed == 1, 4);
            const Vec3 q = t.back() - pivot, q0 = onTop - pivot;
            const float angle = std::atan2(q.y, q.x) - std::atan2(q0.y, q0.x);
            std::printf("METRIC friction_limb fixed=%d particle_deg=%.2f limb_deg=%.2f\n", fixed, glm::degrees(angle), glm::degrees(4 * step));
            if (fixed) CLO3D_CHECK(std::abs(angle - 4 * step) < 0.15f * 4 * step);
        }
    }
    // 3. The body reverses: +10 mm in frame 1, -10 mm in frame 2. Back where it started, and so must the particle be.
    {
        const auto back = [&](int f, GarmentMesh& m) { for (size_t i = 0; i < m.vertices.size(); ++i) m.vertices[i] = body.vertices[i] + Vec3(f == 0 ? 0.010f : 0.0f, 0.0f, 0.0f); };
        for (int fixed = 0; fixed < 2; ++fixed) {
            const auto t = frictionRun(body, back, top, Vec3(0, -1, 0), 1.0f, fixed == 1, 2);
            std::printf("METRIC friction_reversal fixed=%d after_frame1_mm=%.2f after_frame2_mm=%.2f\n", fixed, (t[7].x - top.x) * 1000.0f, (t.back().x - top.x) * 1000.0f);
            if (fixed) CLO3D_CHECK(std::abs(t[7].x - top.x - 0.010f) < 0.001f && std::abs(t.back().x - top.x) < 0.001f);
        }
    }
    // 4. Substep timing: within one frame of +16 mm, every substep moves the particle by 2 mm (corrected), never backwards.
    {
        const auto move = [&](int, GarmentMesh& m) { for (size_t i = 0; i < m.vertices.size(); ++i) m.vertices[i] = body.vertices[i] + Vec3(0.016f, 0.0f, 0.0f); };
        for (int fixed = 0; fixed < 2; ++fixed) {
            const auto t = frictionRun(body, move, top, Vec3(0, -1, 0), 1.0f, fixed == 1, 1);
            float worst = 0.0f, prevX = top.x, minStep = 1.0f;
            for (const Vec3& p : t) { worst = std::max(worst, std::abs((p.x - prevX) - 0.002f)); minStep = std::min(minStep, p.x - prevX); prevX = p.x; }
            std::printf("METRIC friction_substeps fixed=%d first_substep_mm=%.3f worst_substep_error_mm=%.3f smallest_step_mm=%.3f\n", fixed, (t[0].x - top.x) * 1000.0f, worst * 1000.0f, minStep * 1000.0f);
            if (fixed) CLO3D_CHECK(worst < 0.0002f && minStep > 0.0f);
            else CLO3D_CHECK(t[0].x - top.x < 0.0f);   // the legacy defect: substep 1 moves it backwards
        }
    }
    // 5. No spurious displacement: the body does not move; a resting particle stays where it is (both references).
    {
        const auto still = [&](int, GarmentMesh& m) { m.vertices = body.vertices; };
        for (int fixed = 0; fixed < 2; ++fixed) {
            const auto t = frictionRun(body, still, top, Vec3(0, -1, 0), 1.0f, fixed == 1, 3);
            const float d = glm::length(Vec3(t.back().x - top.x, 0.0f, t.back().z - top.z));
            std::printf("METRIC friction_static fixed=%d tangential_drift_mm=%.4f\n", fixed, d * 1000.0f);
            CLO3D_CHECK(d < 1e-5f);
        }
    }
    // 6. Friction still acts: static body, the particle slides 2 mm per substep along +x with friction 0.5; half of each
    //    slide is removed, the same with either reference (the body does not move, so they must agree).
    {
        const auto still = [&](int, GarmentMesh& m) { m.vertices = body.vertices; };
        const std::function<Vec3(int, int)> slide = [](int, int) { return Vec3(0.002f, 0.0f, 0.0f); };
        float result[2];
        for (int fixed = 0; fixed < 2; ++fixed) {
            const auto t = frictionRun(body, still, top, Vec3(0, -1, 0), 0.5f, fixed == 1, 1, 8, &slide);
            result[fixed] = t.back().x - top.x;
            std::printf("METRIC friction_slide fixed=%d moved_mm=%.3f pushed_mm=16.000 (half kept: 8)\n", fixed, result[fixed] * 1000.0f);
            CLO3D_CHECK(std::abs(result[fixed] - 0.008f) < 0.0012f);   // curvature of the top cap: within 15%
        }
        CLO3D_CHECK(std::abs(result[0] - result[1]) < 1e-6f);
    }
    std::printf("PASS friction reference motion\n");
}

// ---- Triangle contacts ----
struct ContactScene {
    GarmentMesh body;
    DeformableBodyCollider col;
    std::vector<int8_t> segment;   // per render vertex (forearm)
    std::vector<uint32_t> armVerts, armTris;
    std::vector<Vec3> P;
    std::vector<float> w;
    std::vector<uint32_t> clothTris;
    ArmClothIntersector meter;
    BodyClothTriangleContact contact;
    void finish() {
        CLO3D_CHECK(col.build(body));
        segment.assign(body.vertices.size(), static_cast<int8_t>(kLeftElbow));
        std::vector<int8_t> part(body.vertices.size(), 2);
        col.configureOverlapParts(part, std::vector<char>(part.size(), 0));
        armVerts.clear(); armTris.clear();
        for (uint32_t v = 0; v < col.vertexCount(); ++v) armVerts.push_back(v);
        for (uint32_t t = 0; t < col.triangleCount(); ++t) for (int k = 0; k < 3; ++k) armTris.push_back(col.triangleVertex(t, k));
        contact.configure(armVerts, armTris, clothTris);
        meter.setArm(col, segment);
        std::vector<std::array<uint32_t, 3>> t3;
        for (size_t k = 0; k + 2 < clothTris.size(); k += 3) t3.push_back({clothTris[k], clothTris[k + 1], clothTris[k + 2]});
        meter.setCloth(t3);
    }
    void moveBody(const Vec3& d) {
        for (auto& v : body.vertices) v += d;
        col.update(body.vertices);
        col.snapToCurrent();
    }
    size_t pairs() const { return meter.measure(col, P).pairs; }
};

// Cloth grid in the plane y = planeY (normal +y), 25 mm spacing, offset so a finger at x = z = 0 is inside a triangle.
void clothGrid(ContactScene& s, float planeY, float half = 0.05f, float spacing = 0.025f) {
    const int n = static_cast<int>(2.0f * half / spacing + 0.5f) + 1;
    const float off = 0.0083f;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) { s.P.push_back(Vec3(-half + i * spacing + off, planeY, -half + j * spacing + off)); s.w.push_back(1.0f); }
    for (int j = 0; j + 1 < n; ++j)
        for (int i = 0; i + 1 < n; ++i) {
            const uint32_t a = j * n + i, b = a + 1, c = a + n + 1, d = a + n;
            for (uint32_t k : {a, d, c, a, c, b}) s.clothTris.push_back(k);
        }
}

// Finger: an ellipsoid 6 mm in radius, 60 mm long along +y, tip at tipY.
void finger(ContactScene& s, float tipY) { addEllipsoid(s.body, {Vec3(0.0f, tipY - 0.030f, 0.0f), Vec3(0.006f, 0.030f, 0.006f)}, 24, 16); }

// Moves the finger up through a cloth sheet at y = 0 (no gravity, edges free), through the real XPBD solver: per frame
// the body pose advances by stepMm x 8 substeps (stepMm per substep), interpolated per substep, and the contact pass runs
// in the substep hook as in GarmentSimulation. Returns the worst intersection count after each frame.
size_t sweepFinger(float stepMm, std::vector<Vec3>* finalP = nullptr) {
    ContactScene s;
    finger(s, -0.010f);
    clothGrid(s, 0.0f, 0.10f);
    s.finish();
    CLO3D_CHECK(s.pairs() == 0);
    GarmentMesh clothMesh;
    clothMesh.vertices = s.P;
    clothMesh.indices = s.clothTris;
    XPBDClothSolver solver;
    solver.initFromMesh(clothMesh);
    solver.gravity = Vec3(0.0f);
    solver.substeps = 8;
    solver.iterationsPerSubstep = 12;
    // As GarmentSimulation: the body pose of the substep is set after prediction, predictive candidates are found then,
    // re-solved after every constraint iteration, and a full solve ends the substep.
    solver.contactDetectHook = [&](int sub, int n) {
        s.col.setInterpolation(static_cast<float>(sub + 1) / static_cast<float>(n));
        s.contact.detect(s.col, solver.positions, 0.005f);
    };
    solver.contactSolveHook = [&]() { s.contact.iterate(s.col, solver.positions, solver.invMass); };
    solver.substepHook = [&](int sub, int) {
        const size_t before = std::getenv("CLO3D_TRACE_SWEEP") ? s.meter.measure(s.col, solver.positions).pairs : 0;
        const auto st = s.contact.solve(s.col, solver.positions, solver.invMass);
        if (std::getenv("CLO3D_TRACE_SWEEP"))
            std::printf("    sub=%d pairs_before=%zu after=%zu vf=%zu ee=%zu maxc=%.2fmm\n", sub, before, s.meter.measure(s.col, solver.positions).pairs, st.vertexFace, st.edgeEdge, st.maxCorrection * 1000.0f);
    };
    size_t worst = 0;
    const float perFrame = 8.0f * stepMm / 1000.0f;
    for (float tip = -0.010f; tip < 0.020f; tip += perFrame) {
        for (auto& v : s.body.vertices) v.y += perFrame;
        s.col.update(s.body.vertices);
        solver.step(1.0f / 60.0f);
        s.P = solver.positions;
        worst = std::max(worst, s.pairs());
        if (std::getenv("CLO3D_TRACE_SWEEP")) std::printf("  step=%.1fmm tip=%.4f pairs=%zu\n", stepMm, tip + perFrame, s.pairs());
    }
    if (finalP) *finalP = s.P;
    return worst;
}

void testTriangleContacts() {
    // Without the pass the finger goes through the cloth between particles: the scene is a real crossing.
    {
        ContactScene s;
        finger(s, 0.010f);
        clothGrid(s, 0.0f);
        s.finish();
        std::printf("METRIC tri_contact finger_through_without_pass pairs=%zu\n", s.pairs());
        CLO3D_CHECK(s.pairs() > 0);
    }
    // 1. Slow and fast fingers (3 and 6 mm per substep; a hand at 3 m/s moves 6 mm per Accurate substep).
    std::vector<Vec3> a, b;
    const size_t slow = sweepFinger(3.0f, &a), fast = sweepFinger(6.0f);
    std::printf("METRIC tri_contact slow_worst_pairs=%zu fast_worst_pairs=%zu\n", slow, fast);
    CLO3D_CHECK(slow == 0 && fast == 0);
    // Deterministic.
    sweepFinger(3.0f, &b);
    CLO3D_CHECK(a == b);
    // 2. Near miss: tip 5 mm below the cloth, nothing moves.
    {
        ContactScene s;
        finger(s, -0.005f);
        clothGrid(s, 0.0f);
        s.finish();
        const auto before = s.P;
        const auto st = s.contact.solve(s.col, s.P, s.w);
        CLO3D_CHECK(st.vertexFace == 0 && st.edgeEdge == 0 && s.P == before);
    }
    // 3. Touching: tip 1 mm below the cloth (inside the 3 mm clearance): pushed to the clearance, not further.
    {
        ContactScene s;
        finger(s, -0.001f);
        clothGrid(s, 0.0f);
        s.finish();
        s.contact.passes = 1;
        s.contact.solve(s.col, s.P, s.w);
        float maxMove = 0.0f;
        for (const Vec3& p : s.P) maxMove = std::max(maxMove, p.y);
        std::printf("METRIC tri_contact touching max_move_mm=%.3f\n", maxMove * 1000.0f);
        CLO3D_CHECK(maxMove > 0.0f && maxMove <= 0.0025f);   // 2 mm deficit; a corner may take ~1.2x the point correction
        CLO3D_CHECK(s.pairs() == 0);
    }
    // 4. Barycentric weights: one body vertex 1 mm under one cloth triangle (body normal +y, the other two body vertices
    //    outside the cloth), equal masses. Expected: corner k moves by C b_k / sum(b^2) along +y, and the triangle point under
    //    the vertex by exactly C = 3 - 1 = 2 mm. Foot (0.004, 0, 0.003): b = (0.06, 0.46, 0.48).
    {
        ContactScene s;
        s.body.vertices = {Vec3(0.004f, -0.001f, 0.003f), Vec3(0.004f, -0.001f, 0.5f), Vec3(0.5f, -0.001f, 0.003f)};
        s.body.indices = {0, 1, 2};
        s.P = {Vec3(-0.02f, 0, -0.02f), Vec3(-0.02f, 0, 0.03f), Vec3(0.03f, 0, -0.02f)};
        s.w = {1.0f, 1.0f, 1.0f};
        s.clothTris = {0, 1, 2};
        s.finish();
        s.contact.configure(s.armVerts, {}, s.clothTris);   // vertices only: this case checks one vertex-face contact
        s.contact.passes = 1;
        const auto before = s.P;
        const auto st = s.contact.solve(s.col, s.P, s.w);
        const float b[3] = {0.06f, 0.46f, 0.48f};
        const float b2 = b[0] * b[0] + b[1] * b[1] + b[2] * b[2];
        float point = 0.0f;
        for (int k = 0; k < 3; ++k) {
            const Vec3 d = s.P[k] - before[k];
            point += b[k] * d.y;
            CLO3D_CHECK(std::abs(d.x) < 1e-7f && std::abs(d.z) < 1e-7f);
            CLO3D_CHECK(std::abs(d.y - 0.002f * b[k] / b2) < 1e-6f);
        }
        std::printf("METRIC tri_contact barycentric contacts=%zu point_move_mm=%.4f (expected 2.0000)\n", st.vertexFace, point * 1000.0f);
        CLO3D_CHECK(st.vertexFace == 1 && std::abs(point - 0.002f) < 1e-6f);
    }
    // 5. Edge-edge: a horizontal rod (along x) rising into the lower boundary edge of a vertical cloth strip (plane x = 0).
    //    No rod vertex faces the cloth (rod normals are perpendicular to the cloth normal), so only edge-edge can act.
    {
        ContactScene s;
        addEllipsoid(s.body, {Vec3(0.0f, -0.010f, 0.0f), Vec3(0.050f, 0.005f, 0.005f)}, 16, 24);
        s.P = {Vec3(0, 0, -0.03f), Vec3(0, 0, 0.03f), Vec3(0, 0.05f, 0.03f), Vec3(0, 0.05f, -0.03f)};
        s.w.assign(4, 1.0f);
        s.clothTris = {0, 1, 2, 0, 2, 3};
        s.finish();
        size_t worst = 0, ee = 0;
        for (int k = 0; k < 6; ++k) {
            s.moveBody(Vec3(0.0f, 0.002f, 0.0f));
            const auto st = s.contact.solve(s.col, s.P, s.w);
            ee += st.edgeEdge;
            worst = std::max(worst, s.pairs());
        }
        std::printf("METRIC tri_contact edge_edge contacts=%zu worst_pairs=%zu bottom_y_mm=%.2f\n", ee, worst, s.P[0].y * 1000.0f);
        CLO3D_CHECK(ee > 0 && worst == 0);
    }
    // 6. Back of the hand: a hand slab, cloth 2 mm off the palm on the far side (valid). The back of the hand sees the
    //    cloth 22 mm "inside": it must not be pulled through the hand.
    {
        ContactScene s;
        addEllipsoid(s.body, {Vec3(0.0f, 0.010f, 0.0f), Vec3(0.040f, 0.010f, 0.040f)}, 24, 32);   // palm side y = 0, back y = 0.02
        clothGrid(s, -0.002f);
        s.finish();
        const auto st = s.contact.solve(s.col, s.P, s.w);
        float lowest = 1.0f, highest = -1.0f;
        for (const Vec3& p : s.P) { lowest = std::min(lowest, p.y); highest = std::max(highest, p.y); }
        std::printf("METRIC tri_contact back_of_hand vertex_face=%zu cloth_y_mm=[%.2f %.2f]\n", st.vertexFace, lowest * 1000.0f, highest * 1000.0f);
        CLO3D_CHECK(highest < 0.0f);   // still on the palm side
        CLO3D_CHECK(s.pairs() == 0);
    }
    // 7. Invalid start: the finger already 20 mm through. The pass does not drag the cloth through the finger or over its
    //    tip (deeper than maxDepth): the crossing stays and is reported (a limitation, measured in the motion tests).
    {
        ContactScene s;
        finger(s, 0.020f);
        clothGrid(s, 0.0f);
        s.finish();
        const size_t before = s.pairs();
        const auto st = s.contact.solve(s.col, s.P, s.w);
        std::printf("METRIC tri_contact invalid_start pairs_before=%zu after=%zu max_correction_mm=%.2f\n", before, s.pairs(), st.maxCorrection * 1000.0f);
        float top = -1.0f;
        for (const Vec3& q : s.P) top = std::max(top, q.y);
        std::printf("METRIC tri_contact invalid_start highest_cloth_mm=%.2f tip_mm=20.00\n", top * 1000.0f);
        CLO3D_CHECK(before > 0);
        CLO3D_CHECK(top < 0.020f);   // not lifted over the tip: the finger stays through the cloth (reported, not hidden)
    }
    // 8. Adjacent contacts: a flat-tipped body (wide ellipsoid) pressing 2 mm into the clearance under many vertices of one
    //    cloth triangle: averaged per particle, no particle moves more than the largest single correction.
    {
        ContactScene s;
        addEllipsoid(s.body, {Vec3(0.008f, -0.012f, 0.008f), Vec3(0.012f, 0.011f, 0.012f)}, 24, 32);   // top at y = -0.001
        clothGrid(s, 0.0f);
        s.finish();
        s.contact.passes = 1;
        const auto before = s.P;
        const auto st = s.contact.solve(s.col, s.P, s.w);
        float maxMove = 0.0f;
        for (size_t i = 0; i < s.P.size(); ++i) maxMove = std::max(maxMove, glm::length(s.P[i] - before[i]));
        std::printf("METRIC tri_contact adjacent contacts=%zu max_move_mm=%.3f\n", st.vertexFace, maxMove * 1000.0f);
        CLO3D_CHECK(st.vertexFace > 1);
        CLO3D_CHECK(maxMove <= 0.0021f * 3.0f);   // at most the clearance deficit divided by the smallest barycentric share in play
    }
    std::printf("PASS triangle contacts\n");
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    testExteriorHull();
    testSideKeeping();
    testFrictionReference();
    testFrictionReferenceMotion();
    testTriangleContacts();
    std::printf("PASS: body collision contacts\n");
    return 0;
}
