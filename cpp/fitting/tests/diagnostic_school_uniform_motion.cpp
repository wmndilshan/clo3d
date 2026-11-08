// Frame-indexed diagnostic of the school uniform under one ZD_ECN clip (SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md). Not a test
// and not registered with CTest. It only reads the simulation state after each step (const queries), and it is the
// production run (MotionClothHarness run()) unless an experiment switch is given. Each switch changes one variable:
//
//   --clip NAME            ZD_ECN clip (the run fails if it does not exist: never a silent fallback)
//   --mode accurate|interactive   8 or 4 substeps
//   --out FILE             frame CSV
//   --notie                no tie
//   --open-placket         SchoolUniformConfig::closedPlacket = false
//   --cut-waist            remove the waist seam pairs: bodice and skirt no longer couple
//   --cut-armscye          remove the sleeve cap seam pairs: sleeves and bodice no longer couple
//   --friction F           ClothSimSettings::friction (fit and motion)
//   --exclude-legs         motion collider without the leg triangles (the fit keeps the whole body)
//   --exclude-arms         motion collider without the arm triangles (the fit keeps the whole body)
//   --exclude-segments a,b motion collider without the triangles of these SMPL joint segments (the fit keeps them)
//   --arm-side M           ClothSimSettings::armSideMode for the panels of --arm-side-panels (fit and motion); 0: off
//   --arm-side-panels P    bodice | skirt | both (default both)
//   --arm-side-below M     flag bodice particles only if at least M below the armpit in the pattern (default 0: all)
//   --arm-side-facing F    ClothSimSettings::armSideMinFacing
//   --arm-side-maxpush M   ClothSimSettings::armSideMaxPush (overrides the garment's own setting)
//   --no-overlap           motion collider without overlap culling (the fit keeps it)
//   --hem-length M         SchoolUniformConfig::skirtLength
//   --dump-frames a,b,c    write particle positions of these frames to <out>.frameN.csv
//
// Every length is in millimetres. Body frame: origin at the pelvis joint, "up" from the pelvis to the neck joint.
#include "SchoolUniformHarness.h"
#include "fitting/ArmClothIntersection.h"
#include <fstream>
#include <set>
#include <sstream>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

namespace {

enum BodyPart { kPartTorso = 0, kPartArm = 1, kPartLeg = 2, kPartOther = 3, kPartCount = 4 };
BodyPart partOfSegment(int s) {
    switch (s) {
        case kPelvis: case kSpine1: case kSpine2: case kSpine3: case kLeftCollar: case kRightCollar: return kPartTorso;
        case kLeftShoulder: case kLeftElbow: case kLeftWrist: case kLeftHand:
        case kRightShoulder: case kRightElbow: case kRightWrist: case kRightHand: return kPartArm;
        case kLeftHip: case kLeftKnee: case kLeftAnkle: case kLeftFoot:
        case kRightHip: case kRightKnee: case kRightAnkle: case kRightFoot: return kPartLeg;
        default: return kPartOther;
    }
}

Vec3 centreOf(const std::vector<size_t>& group, const std::vector<Vec3>& P) {
    Vec3 c(0.0f);
    for (size_t i : group) c += P[i];
    return group.empty() ? c : c / static_cast<float>(group.size());
}

struct Frame3 { Vec3 up, right, forward; };
Frame3 torsoFrame(const std::array<Vec3, kSmplJointCount>& J) {
    Frame3 f;
    f.up = glm::normalize(J[kNeck] - J[kPelvis]);
    Vec3 side = J[kLeftShoulder] - J[kRightShoulder];   // towards the wearer's left
    side -= f.up * glm::dot(side, f.up);
    f.right = glm::normalize(side);
    f.forward = glm::cross(f.right, f.up);
    return f;
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::string clipName = "Dance mandiya", mode = "accurate", outPath = "uniform_diag.csv";
    SchoolUniformConfig config;
    bool cutWaist = false, cutArmscye = false, excludeLegs = false, excludeArms = false, noOverlap = false;
    float friction = -1.0f;
    int armSide = -1;   // -1: the garment's own setting
    std::string armSidePanels = "both";
    float armSideBelow = 0.0f, armSideFacing = 0.0f, armSideMaxPush = -1.0f;
    std::set<int> dump, excludeSegments;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() { CLO3D_CHECK(i + 1 < argc); return std::string(argv[++i]); };
        if (a == "--clip") clipName = next();
        else if (a == "--mode") mode = next();
        else if (a == "--out") outPath = next();
        else if (a == "--notie") config.tie = false;
        else if (a == "--open-placket") config.closedPlacket = false;
        else if (a == "--cut-waist") cutWaist = true;
        else if (a == "--cut-armscye") cutArmscye = true;
        else if (a == "--friction") friction = std::stof(next());
        else if (a == "--exclude-legs") excludeLegs = true;
        else if (a == "--exclude-arms") excludeArms = true;
        else if (a == "--no-overlap") noOverlap = true;
        else if (a == "--arm-side") armSide = std::stoi(next());
        else if (a == "--arm-side-panels") armSidePanels = next();
        else if (a == "--arm-side-below") armSideBelow = std::stof(next());
        else if (a == "--arm-side-maxpush") armSideMaxPush = std::stof(next());
        else if (a == "--arm-side-facing") armSideFacing = std::stof(next());
        else if (a == "--exclude-segments") { std::stringstream ss(next()); std::string t; while (std::getline(ss, t, ',')) excludeSegments.insert(std::stoi(t)); }
        else if (a == "--hem-length") config.skirtLength = std::stof(next());
        else if (a == "--dump-frames") { std::stringstream ss(next()); std::string t; while (std::getline(ss, t, ',')) dump.insert(std::stoi(t)); }
        else { std::printf("unknown argument %s\n", a.c_str()); return 2; }
    }

    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    const NamedClip* clip = nullptr;
    for (const NamedClip& c : clips) if (c.name == clipName) clip = &c;
    if (!clip) { std::printf("unknown clip: %s\n", clipName.c_str()); return 2; }

    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const auto J0 = aPose.evaluation().jointPositions;
    AvatarGarment g = SchoolUniformGarments::build(body.landmarks, J0, config);
    CLO3D_CHECK(g.sewn.warnings.empty() && g.sewn.missingBoundarySegments == 0);
    if (friction >= 0.0f) g.sim.friction = friction;
    if (armSideMaxPush >= 0.0f) g.sim.armSideMaxPush = armSideMaxPush;
    if (armSide == 0) {
        g.sim.armSideMode = 0;
        g.sim.armSideTrunk.clear();
    } else if (armSide > 0) {
        g.sim.armSideMode = armSide;
        g.sim.armSideMinFacing = armSideFacing;
        g.sim.armSideTrunk.assign(g.sewn.vertexPanel.size(), 0);
        float armpitFlat = -1e9f;
        { const auto it = g.sewn.edgeVertices.find({size_t(0), BlousePatternGenerator::kFrontSide});
          if (it != g.sewn.edgeVertices.end()) for (uint32_t v : it->second) armpitFlat = std::max(armpitFlat, g.sewn.flatMesh.vertices[v].y); }
        for (size_t i = 0; i < g.sewn.vertexPanel.size(); ++i) {
            const uint32_t pan = g.sewn.vertexPanel[i];
            const bool belowArmpit = armSideBelow <= 0.0f || g.sewn.flatMesh.vertices[i].y < armpitFlat - armSideBelow;
            if ((pan <= 2 && belowArmpit && armSidePanels != "skirt") || (pan >= 5 && pan <= 7 && armSidePanels != "bodice")) g.sim.armSideTrunk[i] = 1;
        }
    }
    if (cutWaist || cutArmscye) {
        std::vector<SewingPair> kept;
        for (const SewingPair& sp : g.sewn.sewing) {
            const bool waist = sp.seam >= 11 && sp.seam <= 13, cap = sp.seam >= 4 && sp.seam <= 7;
            if ((cutWaist && waist) || (cutArmscye && cap)) continue;
            kept.push_back(sp);
        }
        g.sewn.sewing = std::move(kept);
    }

    DeformableBodyCollider fitCollider;
    CLO3D_CHECK(buildBodyCollider(fitCollider, body, true));
    poseCollider(body, fitCollider, g.fitPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, fitCollider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    std::printf("FIT steps=%d finite=%d gap_mm=%.3f p95=%.4f penetrating=%zu/%zu\n", fit.steps, fit.finite, fit.maxSeamGap * 1000.0f, fit.strain.p95,
                fit.penetration.penetrating, fit.penetration.particles);

    // Motion body: the same asset, with optional triangles removed from the collider only.
    CharacterAsset motionBody = body;
    if (excludeLegs || excludeArms || !excludeSegments.empty()) {
        const size_t nt = body.renderMesh.indices.size() / 3;
        if (motionBody.rig.collisionTriangle.empty()) motionBody.rig.collisionTriangle.assign(nt, 1);
        for (size_t t = 0; t < nt; ++t) {
            const BodyPart part = partOfSegment(body.rig.vertexSegment[body.renderMesh.indices[3 * t]]);
            const int seg = body.rig.vertexSegment[body.renderMesh.indices[3 * t]];
            if ((excludeLegs && part == kPartLeg) || (excludeArms && part == kPartArm) || excludeSegments.count(seg)) motionBody.rig.collisionTriangle[t] = 0;
        }
    }

    // ---- particle groups, from the fitted state and the pattern ----
    const size_t tie0 = SchoolUniformGarments::tieVertexBegin(g.sewn), nv = g.sewn.flatMesh.vertices.size();
    const auto& P0 = fitted.solver().positions;
    const Frame3 F0 = torsoFrame(J0);
    std::vector<size_t> waistF, waistB, waistL, waistR, bodice, skirt, hem, collar, sleeveL, sleeveR, sleeveHemL, sleeveHemR, shoulder;
    using B = BlousePatternGenerator;
    using U = SchoolUniformPatternGenerator;
    const auto edge = [&](size_t panel, uint64_t id) { const auto it = g.sewn.edgeVertices.find({panel, id}); return it == g.sewn.edgeVertices.end() ? std::vector<uint32_t>{} : it->second; };
    std::vector<std::pair<size_t, uint64_t>> waistEdges = {{0, B::kFrontHem}, {1, B::kFrontHem}, {2, B::kHem}};
    for (const auto& e : waistEdges)
        for (uint32_t v : edge(e.first, e.second)) {
            const Vec3 d = P0[v] - J0[kPelvis];
            const float fw = glm::dot(d, F0.forward), rt = glm::dot(d, F0.right);
            (std::abs(rt) > std::abs(fw) ? (rt > 0 ? waistL : waistR) : (fw > 0 ? waistF : waistB)).push_back(v);
        }
    for (size_t panel : {size_t(5), size_t(6), size_t(7)}) for (uint32_t v : edge(panel, U::kSkirtHem)) hem.push_back(v);
    for (const auto& e : {std::pair<size_t, uint64_t>{0, B::kFrontShoulder}, {1, B::kFrontShoulder}, {2, B::kShoulderL}, {2, B::kShoulderR}})
        for (uint32_t v : edge(e.first, e.second)) shoulder.push_back(v);
    for (size_t i = 0; i < tie0; ++i) {
        const uint32_t pan = g.sewn.vertexPanel[i];
        if (pan <= 2) bodice.push_back(i);
        else if (pan == 3) sleeveL.push_back(i);
        else if (pan == 4) sleeveR.push_back(i);
        else if (pan <= 7) skirt.push_back(i);
        else collar.push_back(i);
    }
    // Sleeve hem: the lowest row of each sleeve panel in the flat pattern.
    for (const auto& pr : {std::pair<const std::vector<size_t>*, std::vector<size_t>*>{&sleeveL, &sleeveHemL}, {&sleeveR, &sleeveHemR}}) {
        float lo = 1e9f;
        for (size_t i : *pr.first) lo = std::min(lo, g.sewn.flatMesh.vertices[i].y);
        for (size_t i : *pr.first) if (g.sewn.flatMesh.vertices[i].y < lo + 0.005f) pr.second->push_back(i);
    }
    std::vector<size_t> waistBand;
    {
        float hemFlat = 0.0f;
        const auto he = edge(2, B::kHem);
        for (uint32_t v : he) hemFlat += g.sewn.flatMesh.vertices[v].y;
        hemFlat /= std::max<size_t>(he.size(), 1);
        for (size_t i : bodice) if (g.sewn.flatMesh.vertices[i].y < hemFlat + 0.12f) waistBand.push_back(i);
        for (size_t i : skirt) if (g.sewn.flatMesh.vertices[i].y > hemFlat - 0.12f) waistBand.push_back(i);
    }
    std::printf("GROUPS waist F/B/L/R %zu/%zu/%zu/%zu bodice %zu skirt %zu hem %zu collar %zu sleeve %zu/%zu sleeve_hem %zu/%zu shoulder %zu tie0 %zu nv %zu\n",
                waistF.size(), waistB.size(), waistL.size(), waistR.size(), bodice.size(), skirt.size(), hem.size(), collar.size(), sleeveL.size(), sleeveR.size(),
                sleeveHemL.size(), sleeveHemR.size(), shoulder.size(), tie0, nv);

    const auto along = [](const Vec3& c, const std::array<Vec3, kSmplJointCount>& J) { return glm::dot(c - J[kPelvis], torsoFrame(J).up); };
    std::vector<size_t> waistAll = waistF;
    for (const auto* w : {&waistB, &waistL, &waistR}) waistAll.insert(waistAll.end(), w->begin(), w->end());
    const float wF0 = along(centreOf(waistF, P0), J0), wB0 = along(centreOf(waistB, P0), J0), wL0 = along(centreOf(waistL, P0), J0), wR0 = along(centreOf(waistR, P0), J0);
    const float wA0 = along(centreOf(waistAll, P0), J0), hem0 = along(centreOf(hem, P0), J0), col0 = along(centreOf(collar, P0), J0);
    const float sh0 = along(centreOf(shoulder, P0), J0), bod0 = along(centreOf(bodice, P0), J0);
    const auto sleeveAlong = [](const Vec3& c, const Vec3& shoulderJ, const Vec3& elbowJ) { return glm::dot(c - shoulderJ, glm::normalize(elbowJ - shoulderJ)); };
    const float slL0 = sleeveAlong(centreOf(sleeveHemL, P0), J0[kLeftShoulder], J0[kLeftElbow]), slR0 = sleeveAlong(centreOf(sleeveHemR, P0), J0[kRightShoulder], J0[kRightElbow]);

    std::ofstream csv(outPath);
    csv << "frame,t,pelvis_y,neck_y,pelvis_speed,torso_up_y,lwrist_along,rwrist_along,lknee_x,rknee_x,knee_span,"
           "waist_rise,waist_f,waist_b,waist_l,waist_r,bodice_rise,shoulder_rise,collar_rise,hem_rise,skirt_span,"
           "sleeve_hem_l,sleeve_hem_r,bodice_yaw_deg,waist_world_y,"
           "waist_vel_up,bodice_vel_up,hem_vel_up,sleeve_vel_up,"
           "bodice_torso,bodice_arm,bodice_leg,sleeve_torso,sleeve_arm,sleeve_leg,skirt_torso,skirt_arm,skirt_leg,collar_torso,collar_other,"
           "abd_l,abd_r,elbow_l_rel,elbow_r_rel,hand_l_rel,hand_r_rel,outside_arm_bodice,outside_arm_skirt,outside_forearm_skirt,waist_outside_arm,"
           "in_bodice,in_skirt,in_sleeve,in_collar,in_tie,depth_bodice,depth_skirt,depth_sleeve,depth_collar,depth_tie,depth_part,depth_flat_x,depth_flat_y,depth_arm,depth_nonarm,in_arm,in_nonarm,"
           "arm_skirt_pairs,arm_skirt_all,arm_skirt_upper,arm_skirt_fore,arm_skirt_hand,arm_skirt_cloth_tris,arm_skirt_inside,arm_skirt_depth,arm_bodice_pairs,arm_bodice_depth,"
           "lift_torso,lift_upperarm,lift_forearm,lift_hand,lift_thigh,band_torso,band_upperarm,band_forearm,band_hand,band_thigh,"
           "corrected,max_correction,sum_correction,gap_max,gap_seam,gap_flat_x,gap_flat_y,waist_gap,p95,max_strain,max_compress,max_speed\n";
    csv.setf(std::ios::fixed);
    csv.precision(3);

    const float reach = g.sim.thickness + 0.002f;
    ArmClothIntersector intersectSkirt, intersectBodice;
    bool intersectorsReady = false;
    {
        std::vector<std::array<uint32_t, 3>> sk, bo;
        const auto& I = g.sewn.flatMesh.indices;
        for (size_t t = 0; t + 2 < I.size(); t += 3) {
            const uint32_t pan = g.sewn.vertexPanel[I[t]];
            if (pan >= 5 && pan <= 7) sk.push_back({I[t], I[t + 1], I[t + 2]});
            else if (pan <= 2) bo.push_back({I[t], I[t + 1], I[t + 2]});
        }
        intersectSkirt.setCloth(sk);
        intersectBodice.setCloth(bo);
    }
    int frame = 0;
    RunOptions opt;
    opt.overlapCulling = !noOverlap;
    opt.substeps = mode == "interactive" ? 4 : 8;
    opt.fitPoseClip = g.fitPoseClip;
    Vec3 pelvisPrev = J0[kPelvis];
    float prevWaist = 0.0f, prevBodice = 0.0f, prevHem = 0.0f, prevSleeve = 0.0f;
    const auto wall0 = std::chrono::steady_clock::now();
    opt.onFrame = [&](const GarmentSimulation& sim, const DeformableBodyCollider& col, const MotionController& m, float t) {
        ++frame;
        const auto& P = sim.solver().positions;
        const auto& J = m.evaluation().jointPositions;
        const Frame3 F = torsoFrame(J);
        const float mm = 1000.0f;
        const float wA = along(centreOf(waistAll, P), J) - wA0;
        const float bo = along(centreOf(bodice, P), J) - bod0;
        const float he = along(centreOf(hem, P), J) - hem0;
        const float sl = 0.5f * (sleeveAlong(centreOf(sleeveHemL, P), J[kLeftShoulder], J[kLeftElbow]) - slL0 + sleeveAlong(centreOf(sleeveHemR, P), J[kRightShoulder], J[kRightElbow]) - slR0);
        // Bodice yaw about the torso axis: front waist minus back waist, against the torso's forward axis.
        Vec3 fb = centreOf(waistF, P) - centreOf(waistB, P);
        const float yaw = glm::degrees(std::atan2(glm::dot(fb, F.right), glm::dot(fb, F.forward)));
        // Contact counts by garment region and nearest body part.
        const auto contacts = [&](const std::vector<size_t>& group) {
            std::array<int, kPartCount> n{};
            for (size_t i : group) {
                const BodyContact c = col.closest(P[i], reach);
                if (!c.found || c.signedDistance >= reach) continue;
                ++n[partOfSegment(body.rig.vertexSegment[col.triangleRenderVertex(c.triangle, 0)])];
            }
            return n;
        };
        // Lower bodice and upper skirt (within 12 cm of the waist seam in the pattern): contacts by body segment, and the
        // upward component of the contact normals. lift_x sums max(0, normal . up): how much surface of x is under the cloth.
        std::array<float, 5> lift{};
        std::array<int, 5> band{};
        const auto segSlot = [](int seg) {
            switch (seg) {
                case kLeftShoulder: case kRightShoulder: return 1;
                case kLeftElbow: case kRightElbow: return 2;
                case kLeftWrist: case kRightWrist: case kLeftHand: case kRightHand: return 3;
                case kLeftHip: case kRightHip: case kLeftKnee: case kRightKnee: return 4;
                default: return 0;
            }
        };
        for (size_t i : waistBand) {
            const BodyContact c = col.closest(P[i], reach);
            if (!c.found || c.signedDistance >= reach) continue;
            const int slot = segSlot(body.rig.vertexSegment[col.triangleRenderVertex(c.triangle, 0)]);
            ++band[slot];
            lift[slot] += std::max(0.0f, glm::dot(c.normal, F.up));
        }
        // Arm capture: a garment particle lying on the far side of the arm from the torso axis, close to the arm's bone
        // (within `radius` of the segment and laterally beyond it). A garment that hangs between the arm and the torso, or
        // under the arm, has none; a garment that has passed over the arm has many.
        const auto outsideOf = [&](const std::vector<size_t>& group, const Vec3& a, const Vec3& b, const Vec3& side, float radius) {
            int n = 0;
            const Vec3 ab = b - a;
            const float len2 = std::max(glm::dot(ab, ab), 1e-9f);
            for (size_t i : group) {
                const float u = glm::dot(P[i] - a, ab) / len2;
                if (u < 0.05f || u > 0.98f) continue;
                const Vec3 q = a + ab * u;
                const Vec3 d = P[i] - q;
                if (glm::length(d) > radius) continue;
                if (glm::dot(d, side) > 0.02f) ++n;
            }
            return n;
        };
        const auto bothArms = [&](const std::vector<size_t>& group, int upperOrFore, float radius) {
            const int a0 = upperOrFore == 0 ? kLeftShoulder : kLeftElbow, b0 = upperOrFore == 0 ? kLeftElbow : kLeftWrist;
            const int a1 = upperOrFore == 0 ? kRightShoulder : kRightElbow, b1 = upperOrFore == 0 ? kRightElbow : kRightWrist;
            return outsideOf(group, J[a0], J[b0], F.right, radius) + outsideOf(group, J[a1], J[b1], -F.right, radius);
        };
        const int outBodice = bothArms(bodice, 0, 0.09f), outSkirtU = bothArms(skirt, 0, 0.09f), outSkirtF = bothArms(skirt, 1, 0.08f), outWaist = bothArms(waistAll, 0, 0.09f);
        const auto abd = [&](int sh, int el) { return glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(J[el] - J[sh]), -F.up), -1.0f, 1.0f))); };
        if (!intersectorsReady) {
            intersectSkirt.setArm(col, body.rig.vertexSegment);
            intersectBodice.setArm(col, body.rig.vertexSegment);
            intersectorsReady = true;
        }
        const ArmClothIntersection as = intersectSkirt.measure(col, P), ab = intersectBodice.measure(col, P);
        // The penetration metric, by garment region: same query as MotionClothHarness (unbounded, against the hull).
        std::array<int, 5> hullIn{};
        std::array<float, 5> hullDepth{};
        int deepPart = -1;
        Vec3 deepFlat(0.0f);
        float deepest = 0.0f, depthArm = 0.0f, depthNonArm = 0.0f;
        int inArm = 0, inNonArm = 0;
        for (size_t i = 0; i < P.size(); ++i) {
            if (sim.solver().invMass[i] <= 0.0f) continue;
            const BodyContact c = col.closest(P[i]);
            if (!c.found || c.signedDistance >= 0.0f) continue;
            const uint32_t pan = g.sewn.vertexPanel[i];
            const int slot = pan <= 2 ? 0 : pan <= 4 ? 2 : pan <= 7 ? 1 : pan <= 10 ? 3 : 4;
            ++hullIn[slot];
            hullDepth[slot] = std::max(hullDepth[slot], -c.signedDistance);
            if (partOfSegment(body.rig.vertexSegment[col.triangleRenderVertex(c.triangle, 0)]) == kPartArm) { ++inArm; depthArm = std::max(depthArm, -c.signedDistance); }
            else { ++inNonArm; depthNonArm = std::max(depthNonArm, -c.signedDistance); }
            if (-c.signedDistance > deepest) {
                deepest = -c.signedDistance;
                deepPart = static_cast<int>(partOfSegment(body.rig.vertexSegment[col.triangleRenderVertex(c.triangle, 0)]));
                deepFlat = g.sewn.flatMesh.vertices[i];
            }
        }
        std::vector<size_t> sleeves = sleeveL;
        sleeves.insert(sleeves.end(), sleeveR.begin(), sleeveR.end());
        const auto cBo = contacts(bodice), cSl = contacts(sleeves), cSk = contacts(skirt), cCo = contacts(collar);
        // Worst seam pair this frame.
        float gapMax = 0.0f, waistGap = 0.0f, gfx = 0.0f, gfy = 0.0f;
        int gapSeam = -1;
        const auto gaps = sim.seamGaps();
        for (size_t s = 0; s < gaps.size(); ++s) {
            if (s >= 11 && s <= 13) waistGap = std::max(waistGap, gaps[s].gap);
            if (gaps[s].gap > gapMax && gaps[s].pair >= 0) {
                gapMax = gaps[s].gap;
                gapSeam = static_cast<int>(s);
                const Vec3 fv = sim.garment().flatMesh.vertices[sim.garment().sewing[gaps[s].pair].a];
                gfx = fv.x; gfy = fv.y;
            }
        }
        const StrainStats st = sim.strain();
        float maxSpeed = 0.0f;
        for (const Vec3& v : sim.solver().velocities) maxSpeed = std::max(maxSpeed, glm::length(v));
        const float dtf = 1.0f / 60.0f;
        csv << frame << ',' << t << ',' << J[kPelvis].y * mm << ',' << J[kNeck].y * mm << ',' << glm::length(J[kPelvis] - pelvisPrev) / dtf * mm << ',' << F.up.y << ','
            << sleeveAlong(J[kLeftWrist], J[kLeftShoulder], J[kLeftElbow]) * mm << ',' << sleeveAlong(J[kRightWrist], J[kRightShoulder], J[kRightElbow]) * mm << ','
            << J[kLeftKnee].x * mm << ',' << J[kRightKnee].x * mm << ',' << glm::length(J[kLeftKnee] - J[kRightKnee]) * mm << ','
            << wA * mm << ',' << (along(centreOf(waistF, P), J) - wF0) * mm << ',' << (along(centreOf(waistB, P), J) - wB0) * mm << ',' << (along(centreOf(waistL, P), J) - wL0) * mm << ','
            << (along(centreOf(waistR, P), J) - wR0) * mm << ',' << bo * mm << ',' << (along(centreOf(shoulder, P), J) - sh0) * mm << ',' << (along(centreOf(collar, P), J) - col0) * mm << ','
            << he * mm << ',' << glm::length(centreOf(waistAll, P) - centreOf(hem, P)) * mm << ','
            << (sleeveAlong(centreOf(sleeveHemL, P), J[kLeftShoulder], J[kLeftElbow]) - slL0) * mm << ',' << (sleeveAlong(centreOf(sleeveHemR, P), J[kRightShoulder], J[kRightElbow]) - slR0) * mm << ','
            << yaw << ',' << centreOf(waistAll, P).y * mm << ','
            << (wA - prevWaist) / dtf * mm << ',' << (bo - prevBodice) / dtf * mm << ',' << (he - prevHem) / dtf * mm << ',' << (sl - prevSleeve) / dtf * mm << ','
            << cBo[kPartTorso] << ',' << cBo[kPartArm] << ',' << cBo[kPartLeg] << ',' << cSl[kPartTorso] << ',' << cSl[kPartArm] << ',' << cSl[kPartLeg] << ','
            << cSk[kPartTorso] << ',' << cSk[kPartArm] << ',' << cSk[kPartLeg] << ',' << cCo[kPartTorso] << ',' << cCo[kPartOther] << ','
            << abd(kLeftShoulder, kLeftElbow) << ',' << abd(kRightShoulder, kRightElbow) << ',' << glm::dot(J[kLeftElbow] - J[kPelvis], F.up) * mm << ',' << glm::dot(J[kRightElbow] - J[kPelvis], F.up) * mm << ','
            << glm::dot(J[kLeftHand] - J[kPelvis], F.up) * mm << ',' << glm::dot(J[kRightHand] - J[kPelvis], F.up) * mm << ','
            << outBodice << ',' << outSkirtU << ',' << outSkirtF << ',' << outWaist << ','
            << hullIn[0] << ',' << hullIn[1] << ',' << hullIn[2] << ',' << hullIn[3] << ',' << hullIn[4] << ','
            << hullDepth[0] * mm << ',' << hullDepth[1] * mm << ',' << hullDepth[2] * mm << ',' << hullDepth[3] * mm << ',' << hullDepth[4] * mm << ','
            << deepPart << ',' << deepFlat.x * mm << ',' << deepFlat.y * mm << ',' << depthArm * mm << ',' << depthNonArm * mm << ',' << inArm << ',' << inNonArm << ','
            << as.visiblePairs << ',' << as.pairs << ',' << as.byRegion[kArmRegionUpper] << ',' << as.byRegion[kArmRegionFore] << ',' << as.byRegion[kArmRegionHand] << ','
            << as.clothTriangles << ',' << as.clothVerticesInside << ',' << as.maxDepth * mm << ',' << ab.visiblePairs << ',' << ab.maxDepth * mm << ','
            << lift[0] << ',' << lift[1] << ',' << lift[2] << ',' << lift[3] << ',' << lift[4] << ','
            << band[0] << ',' << band[1] << ',' << band[2] << ',' << band[3] << ',' << band[4] << ','
            << sim.lastFrameProjection().corrected << ',' << sim.lastFrameProjection().maxCorrection * mm << ',' << sim.lastFrameProjection().sumCorrection * mm << ',' << gapMax * mm << ',' << gapSeam << ',' << gfx * mm << ',' << gfy * mm << ',' << waistGap * mm << ','
            << st.p95 << ',' << st.max << ',' << st.maxCompression << ',' << maxSpeed << '\n';
        pelvisPrev = J[kPelvis]; prevWaist = wA; prevBodice = bo; prevHem = he; prevSleeve = sl;
        if (dump.count(frame)) {
            std::ofstream d(outPath + ".frame" + std::to_string(frame) + ".csv");
            d << "i,panel,x,y,z\n";
            for (size_t i = 0; i < P.size(); ++i) d << i << ',' << g.sewn.vertexPanel[i] << ',' << P[i].x << ',' << P[i].y << ',' << P[i].z << '\n';
        }
    };
    const MotionClothResult r = run(motionBody, fitted, *clip, opt);
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall0).count();
    std::printf("RESULT clip=\"%s\" mode=%s frames=%d finite=%d nonfinite=%zu penetrating=%zu/%zu depth_mm=%.2f gap_mm=%.2f@%.2fs p95=%.3f max=%.2f speed=%.2f step_ms=%.1f wall_s=%.0f\n",
                clip->name.c_str(), mode.c_str(), r.frames, r.finite, r.nonFiniteParticles, r.worstPenetrating, r.particles, r.worstDepth * 1000.0f, r.worstGap * 1000.0f, r.worstGapTime,
                r.worstP95, r.worstMax, r.maxSpeed, r.stepMs, wall);
    return 0;
}
