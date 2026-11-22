// Boxer briefs motion-strain localisation (diagnostic, NOT a CTest test; 2026-11-21 dynamic-fit investigation,
// BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 14).
//
// Plays the registered boxer briefs (fingerprint 40462b5dfd4e413a, BoxerBriefsGarments::build defaults) through the ZD_ECN
// clips with a frame loop that is a line-for-line copy of test::run() (MotionClothHarness.h), so that with no experiment key
// it reproduces the registered test's gated numbers exactly (checked: summary.csv against test_boxer_briefs_motion_cloth).
// On top of the gated metrics it records, every frame:
//   - stretch per panel (mean, median, p90, p95, p99, max, fraction of edges over the 20% limit, argmax edge);
//   - the lower-body kinematics in the pelvis frame (hip flexion / abduction, knee flexion, pelvis height, yaw, rates);
//   - stretch of the BODY SURFACE under the garment, relative to the fitting pose (render-mesh edges whose two vertices are
//     the closest body vertices of garment particles in the fitted state);
//   - the TANGENT-SPACE surface strain of the body triangles under the garment, relative to the fitting pose
//     (avatar/SurfaceDeformation.h: principal stretches lambda1 >= lambda2 and area ratio of F = Ds D0^-1; added
//     2026-11-21 for SMPL_AVATAR_DEFORMATION_VALIDATION.md). This is the deformation of the skinned SMPL mesh surface,
//     not a measured human skin strain;
//   - the XPBD distance-constraint residual |C + (alpha / h^2) lambda| / L0 at the end of the frame (last substep);
// and, at the gated (worst stretch p95) frame, every edge above the limit with its panel, pattern direction, approximate
// body region, world position, penetration and seam gap.
//
// usage: diagnostic_boxer_briefs_motion_strain out=<dir> [key=value ...]
//   exp=<name>        label written to every row (default "baseline")
//   clips=A,B,...     clip display names (default: all 11)
//   substeps=n        8 (registered Accurate) or any other value
//   iterations=n      XPBD iterations per substep in the motion run (default: the garment's setting)
//   warm=f            XPBDClothSolver::warmStartFactor in the motion run (default 0, cold start)
//   frictionRef=0|1   ClothSimSettings::bodyFrictionSubstepReference (default: the garment's setting, 1 since 2026-11-21)
//   friction=f        body friction in the motion run (diagnostic sensitivity)
//   noCollision=1     body projection disabled in the motion run (thickness -1000 m; the waistband stays bound)
//   noSeams=1         sewing constraints made inert in the motion run (compliance 1e6, no post-collision seam pass)
//   stiffness=k       stretch stiffness N/m (SYNTHETIC sensitivity; changes the fit too; never a calibration)
//   static=T          instead of the clip, crossfade from the fitting pose into the clip pose at time T, held `hold` s
//   hold=T            play the clip to time T, then freeze the body and keep simulating `holdSeconds`
//   holdSeconds=s     settling time of static= / hold= (default 3)
//   crossfade=s       crossfade from the fitting pose (default 0.5 s, registered)
//   frames=1          also write frames.csv rows (one per frame, default on)
//   envelope=1        run the controlled static pose envelope (envelope.csv lists every pose and its commanded local joint
//                     angles) instead of the ZD_ECN clips; implies static=0. Use crossfade= for the transition time.
//   poses=A,B,...     envelope pose names (default: all)
//   returnSeconds=s   after the run (or the static/hold settle), crossfade back to the fitting pose over s seconds and
//                     settle `holdSeconds`; p95_after_return / fit_rel_after_return record what is left (0 = off)
//
// Outputs (appended, header written when the file is new): <out>/summary.csv, frames.csv, panels.csv, regions.csv, hotspots.csv,
// body_regions.csv (body surface strain under the garment per SMPL segment at the gated frame), envelope.csv.
#include "MotionClothHarness.h"
#include "avatar/SurfaceDeformation.h"
#include "fitting/BoxerBriefsGarments.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

namespace {

const char* kPanelName[8] = {"front_left", "front_right", "back_left", "back_right", "gusset", "waistband", "hem_band_left", "hem_band_right"};
constexpr float kLimit = 0.20f;   // Limits{}.stretchP95, for the over-limit fraction only (no gate here)

struct Pct { float mean = 0, median = 0, p90 = 0, p95 = 0, p99 = 0, max = 0, over = 0; size_t n = 0; };

// Order statistic floor(q (n - 1)), as GarmentSimulation::strain().
Pct percentiles(std::vector<float> v) {
    Pct p;
    p.n = v.size();
    if (v.empty()) return p;
    double s = 0.0;
    size_t over = 0;
    for (float x : v) { s += x; if (x > kLimit) ++over; }
    std::sort(v.begin(), v.end());
    auto at = [&](double q) { return v[static_cast<size_t>(q * (v.size() - 1))]; };
    p.mean = static_cast<float>(s / v.size());
    p.median = at(0.5); p.p90 = at(0.90); p.p95 = at(0.95); p.p99 = at(0.99); p.max = v.back();
    p.over = static_cast<float>(over) / v.size();
    return p;
}

struct Kinematics { float flexL = 0, flexR = 0, abdL = 0, abdR = 0, kneeL = 0, kneeR = 0, pelvisY = 0, yaw = 0, worldFlexL = 0, worldFlexR = 0; Vec3 pelvis{0.0f}; };

// Lower-body angles in the pelvis frame: lateral = left hip - right hip, up = pelvis -> spine1 made orthogonal, forward = lateral x up.
using Joints = std::array<Vec3, kSmplJointCount>;
Kinematics kinematics(const Joints& J) {
    Kinematics k;
    const float deg = 57.2958f;
    Vec3 lat = glm::normalize(J[kLeftHip] - J[kRightHip]);
    Vec3 up = J[kSpine1] - J[kPelvis];
    up = glm::normalize(up - lat * glm::dot(up, lat));
    const Vec3 fwd = glm::normalize(glm::cross(lat, up));
    const Vec3 tl = J[kLeftKnee] - J[kLeftHip], tr = J[kRightKnee] - J[kRightHip];
    const Vec3 sl = J[kLeftAnkle] - J[kLeftKnee], sr = J[kRightAnkle] - J[kRightKnee];
    k.flexL = std::atan2(glm::dot(tl, fwd), -glm::dot(tl, up)) * deg;
    k.flexR = std::atan2(glm::dot(tr, fwd), -glm::dot(tr, up)) * deg;
    k.abdL = std::atan2(glm::dot(tl, lat), -glm::dot(tl, up)) * deg;
    k.abdR = std::atan2(-glm::dot(tr, lat), -glm::dot(tr, up)) * deg;
    auto angle = [&](const Vec3& a, const Vec3& b) { return std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f)) * deg; };
    k.kneeL = angle(tl, sl);
    k.kneeR = angle(tr, sr);
    k.pelvis = J[kPelvis];
    k.pelvisY = J[kPelvis].y;
    k.yaw = std::atan2(lat.z, lat.x) * deg;
    k.worldFlexL = std::atan2(tl.z, -tl.y) * deg;   // as test_new_garment_motion_cloth poseReport (world frame)
    k.worldFlexR = std::atan2(tr.z, -tr.y) * deg;
    return k;
}

// Approximate anatomical label of a body contact: dominant joint of the closest body vertex plus the surface normal's
// direction in the pelvis frame. APPROXIMATE (closest-surface association, not a validated correspondence).
std::string bodyRegion(const CharacterAsset& body, const DeformableBodyCollider& col, const BodyContact& c, const Joints& J) {
    if (!c.found) return "none";
    const int s = body.rig.vertexSegment[col.triangleRenderVertex(c.triangle, 0)];
    Vec3 lat = glm::normalize(J[kLeftHip] - J[kRightHip]);
    Vec3 up = J[kSpine1] - J[kPelvis];
    up = glm::normalize(up - lat * glm::dot(up, lat));
    const Vec3 fwd = glm::normalize(glm::cross(lat, up));
    const float f = glm::dot(c.normal, fwd), l = glm::dot(c.normal, lat), u = glm::dot(c.normal, up);
    const Vec3 rel = c.point - J[kPelvis];
    const float side = glm::dot(rel, lat), height = glm::dot(rel, up);
    if (s == kPelvis) {
        if (u < -0.5f || (height < -0.07f && std::abs(side) < 0.05f)) return "crotch";
        if (f > 0.5f) return "lower_abdomen_front_hip";
        if (f < -0.5f) return "seat_back_hip";
        return side > 0.0f ? "side_hip_left" : "side_hip_right";
    }
    if (s == kSpine1 || s == kSpine2 || s == kSpine3) return f >= 0.0f ? "waist_front" : "waist_back";
    if (s == kLeftHip || s == kRightHip) {
        const bool left = s == kLeftHip;
        const float out = left ? l : -l;
        const char* where = f > 0.5f ? "front" : f < -0.5f ? "back" : out > 0.0f ? "outer" : "inner";
        return std::string("upper_thigh_") + where + (left ? "_left" : "_right");
    }
    if (s == kLeftKnee || s == kRightKnee) return s == kLeftKnee ? "knee_left" : "knee_right";
    return "segment_" + std::to_string(s);
}

std::ofstream openCsv(const std::string& path, const char* header) {
    const bool fresh = !std::filesystem::exists(path);
    std::ofstream f(path, std::ios::app);
    if (fresh) f << header << "\n";
    return f;
}

// Controlled static pose envelope (2026-11-21). Commanded LOCAL joint rotations in the engine frame (+Y up, +Z forward,
// +X = body left; bind orientations are identity): hip flexion (thigh forward) = rotation about -X, knee flexion about +X,
// abduction = rotZ(+a) left / rotZ(-a) right, internal thigh rotation = rotY(-r) left / rotY(+r) right. Every pose keeps the
// trouser fitting abduction (14.3 deg) unless it sets its own. Pelvic tilt and yaw rotate the pelvis with the legs and the
// trunk counter-rotated (legs and trunk keep their world orientation), so only the pelvis-to-thigh and pelvis-to-spine
// configuration changes. Angle ranges come from the ZD_ECN clips (start stance 17 deg hip / 58 deg knee in the pelvis frame;
// worst frames up to about 90 deg hip flexion) and are not anatomical limits.
struct EnvelopePose {
    const char* name;
    float flexL, flexR, abdL, abdR, rotL, rotR, kneeL, kneeR, tilt, yaw, drop;   // degrees; drop in metres
};
constexpr float kFitAbdDeg = 14.3239f;   // ProceduralClipLibrary::kTrouserFitAbduction (0.25 rad)
const std::vector<EnvelopePose>& envelopePoses() {
    static const std::vector<EnvelopePose> poses = {
        {"control_fit_pose", 0, 0, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, 0, 0, 0},
        {"control_translated_0.2m", 0, 0, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, 0, 0, 0.2f},
        {"neutral_bind_legs", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {"hip_flex_15", 15, 15, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, 0, 0, 0},
        {"hip_flex_30", 30, 30, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, 0, 0, 0},
        {"hip_flex_45", 45, 45, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, 0, 0, 0},
        {"hip_flex_60", 60, 60, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, 0, 0, 0},
        {"hip_flex_90", 90, 90, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, 0, 0, 0},
        {"knee_flex_30", 0, 0, kFitAbdDeg, kFitAbdDeg, 0, 0, 30, 30, 0, 0, 0},
        {"knee_flex_60", 0, 0, kFitAbdDeg, kFitAbdDeg, 0, 0, 60, 60, 0, 0, 0},
        {"knee_flex_90", 0, 0, kFitAbdDeg, kFitAbdDeg, 0, 0, 90, 90, 0, 0, 0},
        {"start_stance_17_58", 17, 17, kFitAbdDeg, kFitAbdDeg, 0, 0, 58, 58, 0, 0, 0},
        {"hip45_knee90", 45, 45, kFitAbdDeg, kFitAbdDeg, 0, 0, 90, 90, 0, 0, 0},
        {"squat_hip90_knee110", 90, 90, kFitAbdDeg, kFitAbdDeg, 0, 0, 110, 110, 0, 0, 0},
        {"abduction_25", 0, 0, 25, 25, 0, 0, 0, 0, 0, 0, 0},
        {"abduction_35", 0, 0, 35, 35, 0, 0, 0, 0, 0, 0, 0},
        {"internal_rotation_20", 0, 0, kFitAbdDeg, kFitAbdDeg, 20, 20, 0, 0, 0, 0, 0},
        {"external_rotation_20", 0, 0, kFitAbdDeg, kFitAbdDeg, -20, -20, 0, 0, 0, 0, 0},
        {"pelvic_tilt_anterior_15", 0, 0, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, 15, 0, 0},
        {"pelvic_tilt_posterior_15", 0, 0, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, -15, 0, 0},
        {"pelvic_yaw_20", 0, 0, kFitAbdDeg, kFitAbdDeg, 0, 0, 0, 0, 0, 20, 0},
        {"stride_L30_R-15", 30, -15, kFitAbdDeg, kFitAbdDeg, 0, 0, 10, 5, 0, 0, 0},
        {"stride_L60_R-20", 60, -20, kFitAbdDeg, kFitAbdDeg, 0, 0, 30, 10, 0, 0, 0},
        {"single_leg_L90_knee90", 90, 0, kFitAbdDeg, kFitAbdDeg, 0, 0, 90, 0, 0, 0, 0},
    };
    return poses;
}

NamedClip envelopeClip(const CharacterAsset& body, const EnvelopePose& e) {
    const float r = glm::pi<float>() / 180.0f;
    SkeletonPose p;
    const glm::quat tilt = rotX(e.tilt * r), yaw = rotY(e.yaw * r);
    const glm::quat pelvisInv = glm::inverse(yaw * tilt);
    p.local[kPelvis] = yaw * tilt;
    p.local[kSpine1] = pelvisInv;
    p.local[kLeftHip] = pelvisInv * rotZ(e.abdL * r) * rotX(-e.flexL * r) * rotY(-e.rotL * r);
    p.local[kRightHip] = pelvisInv * rotZ(-e.abdR * r) * rotX(-e.flexR * r) * rotY(e.rotR * r);
    p.local[kLeftKnee] = rotX(e.kneeL * r);
    p.local[kRightKnee] = rotX(e.kneeR * r);
    p.rootOffset = Vec3(0.0f, -e.drop, 0.0f);
    return {e.name, ProceduralClipLibrary::bake(body.rig.restJoints, 1.0f, 2.0f, [p](float) { return p; }, false), false};
}

} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::map<std::string, std::string> kv;
    for (int a = 1; a < argc; ++a) {
        const std::string s = argv[a];
        const size_t eq = s.find('=');
        if (eq == std::string::npos) { std::printf("expected key=value, got %s\n", s.c_str()); return 2; }
        kv[s.substr(0, eq)] = s.substr(eq + 1);
    }
    auto num = [&](const char* k, float d) { return kv.count(k) ? std::stof(kv[k]) : d; };
    const std::string outDir = kv.count("out") ? kv["out"] : ".";
    const std::string exp = kv.count("exp") ? kv["exp"] : "baseline";
    std::filesystem::create_directories(outDir);
    std::vector<std::string> clipFilter;
    if (kv.count("clips")) { std::stringstream ss(kv["clips"]); std::string c; while (std::getline(ss, c, ',')) clipFilter.push_back(c); }
    const int substeps = static_cast<int>(num("substeps", 8));
    const int iterations = static_cast<int>(num("iterations", -1));
    const float warm = num("warm", 0.0f);
    const int frictionRef = static_cast<int>(num("frictionRef", -1));
    const float frictionOverride = num("friction", -1.0f);
    const bool noCollision = num("noCollision", 0) != 0.0f, noSeams = num("noSeams", 0) != 0.0f;
    const float stiffness = num("stiffness", -1.0f);
    const bool envelope = num("envelope", 0) != 0.0f;
    const float staticT = envelope ? 0.0f : num("static", -1.0f), holdT = envelope ? -1.0f : num("hold", -1.0f), holdSeconds = num("holdSeconds", 3.0f);
    const float returnSeconds = num("returnSeconds", 0.0f);
    std::vector<std::string> poseFilter;
    if (kv.count("poses")) { std::stringstream ss(kv["poses"]); std::string c; while (std::getline(ss, c, ',')) poseFilter.push_back(c); }
    const float crossfade = num("crossfade", 0.5f);
    const bool writeFrames = num("frames", 1) != 0.0f;

    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);
    if (envelope) {
        clips.clear();
        std::filesystem::create_directories(outDir);
        const bool fresh = !std::filesystem::exists(outDir + "/envelope.csv");
        std::ofstream env(outDir + "/envelope.csv", std::ios::app);
        if (fresh) env << "pose,hip_flex_l_deg,hip_flex_r_deg,hip_abd_l_deg,hip_abd_r_deg,hip_int_rot_l_deg,hip_int_rot_r_deg,knee_flex_l_deg,knee_flex_r_deg,pelvic_tilt_anterior_deg,pelvic_yaw_deg,pelvis_drop_m\n";
        for (const EnvelopePose& e : envelopePoses()) {
            if (!poseFilter.empty() && std::find(poseFilter.begin(), poseFilter.end(), e.name) == poseFilter.end()) continue;
            env << e.name << "," << e.flexL << "," << e.flexR << "," << e.abdL << "," << e.abdR << "," << e.rotL << "," << e.rotR << "," << e.kneeL << ","
                << e.kneeR << "," << e.tilt << "," << e.yaw << "," << e.drop << "\n";
            clips.push_back(envelopeClip(body, e));
        }
    }

    AvatarGarment g = BoxerBriefsGarments::build(body.landmarks, BoxerBriefsStyle::boxerBriefs());
    const float riseDepth = BoxerBriefsGarments::block(body.landmarks, BoxerBriefsStyle::boxerBriefs()).trouser.riseDepth;
    if (stiffness > 0.0f) { g.sim.stretchStiffness = stiffness; std::printf("SYNTHETIC stretchStiffness=%.1f N/m (sensitivity only)\n", stiffness); }
    if (frictionRef >= 0) g.sim.bodyFrictionSubstepReference = frictionRef == 1;
    CLO3D_CHECK(g.sewn.warnings.empty() && g.sewn.missingBoundarySegments == 0);

    DeformableBodyCollider fitCollider;
    CLO3D_CHECK(buildBodyCollider(fitCollider, body, true));
    poseCollider(body, fitCollider, g.fitPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, fitCollider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    const size_t nTri = g.sewn.flatMesh.indices.size() / 3;
    std::printf("FIT exp=%s particles=%zu triangles=%zu seams=%zu sewing_pairs=%zu mass_kg=%.4f steps=%d seam_gap_mm=%.3f stretch_p95=%.4f penetrating=%zu/%zu "
                "density=%.3f stretch=%.1f bending=%.2e friction=%.2f thickness=%.4f substeps=%d iterations=%d frictionRef=%d self_collision=%d attachments=%zu\n",
                exp.c_str(), fitted.solver().positions.size(), nTri, g.sewn.seamsBuilt, g.sewn.sewing.size(), fitted.solver().getTotalMass(), fit.steps,
                fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.penetration.penetrating, fit.penetration.particles, g.sim.density, g.sim.stretchStiffness,
                g.sim.bendingStiffness, g.sim.friction, g.sim.thickness, g.sim.substeps, g.sim.iterations, g.sim.bodyFrictionSubstepReference ? 1 : 0,
                g.sim.collision.selfLayers.empty() ? 0 : 1, fitted.attachments().size());

    const auto& C0 = fitted.solver().distanceConstraints;
    const auto& F = fitted.garment().flatMesh.vertices;
    const auto& panel = fitted.garment().vertexPanel;
    std::vector<float> fitLength, fitStrain;
    for (const auto& c : C0) {
        const float l = glm::length(fitted.solver().positions[c.p1] - fitted.solver().positions[c.p2]);
        fitLength.push_back(l);
        fitStrain.push_back(std::max(0.0f, (l - c.restLength) / std::max(c.restLength, 1e-9f)));
    }
    // Edge metadata: panel (both ends in one panel, else the first end's), pattern direction class, leg depth band.
    std::vector<int> edgePanel(C0.size());
    std::vector<const char*> edgeDir(C0.size());
    std::vector<const char*> edgeBand(C0.size());
    for (size_t k = 0; k < C0.size(); ++k) {
        const auto& c = C0[k];
        edgePanel[k] = static_cast<int>(panel[c.p1]);
        const Vec3 d = F[c.p2] - F[c.p1];
        const float len = std::max(1e-9f, std::sqrt(d.x * d.x + d.y * d.y));
        const float v = std::abs(d.y) / len, h = std::abs(d.x) / len;
        edgeDir[k] = v >= 0.92388f ? "vertical" : h >= 0.92388f ? "horizontal" : "diagonal";
        edgeBand[k] = "-";
        if (panel[c.p1] < 4) {
            const float depth = -0.5f * (F[c.p1].y + F[c.p2].y);
            edgeBand[k] = depth < riseDepth - 0.06f ? "hip_waist" : depth < riseDepth + 0.05f ? "crotch_band" : "thigh";
        }
    }
    // Sewing pairs per particle (seam gap at an edge = largest gap of the sewing pairs touching its two particles).
    std::vector<std::vector<size_t>> sewnAt(fitted.solver().positions.size());
    for (size_t s = 0; s < fitted.solver().sewingConstraints.size(); ++s) {
        sewnAt[fitted.solver().sewingConstraints[s].p1].push_back(s);
        sewnAt[fitted.solver().sewingConstraints[s].p2].push_back(s);
    }

    // Body surface under the garment, fitting pose: render vertices of the closest body triangles of the fitted particles.
    MotionController fitMotion;
    fitMotion.initialize(body.renderMesh, body.rig);
    holdFitPose(fitMotion, g.fitPoseClip, nullptr);
    GarmentMesh fitBody = body.renderMesh;
    fitMotion.deformMesh(body.renderMesh, fitBody);
    std::vector<char> covered(body.renderMesh.vertices.size(), 0);
    for (const Vec3& p : fitted.solver().positions) {
        const BodyContact c = fitCollider.closest(p);
        if (!c.found || c.signedDistance > 0.03f) continue;
        for (int k = 0; k < 3; ++k) covered[fitCollider.triangleRenderVertex(c.triangle, k)] = 1;
    }
    std::vector<std::pair<uint32_t, uint32_t>> bodyEdges;
    {
        std::set<std::pair<uint32_t, uint32_t>> seen;
        const auto& I = body.renderMesh.indices;
        for (size_t t = 0; t + 2 < I.size(); t += 3)
            for (int k = 0; k < 3; ++k) {
                uint32_t a = I[t + k], b = I[t + (k + 1) % 3];
                if (a > b) std::swap(a, b);
                if (covered[a] && covered[b] && seen.insert({a, b}).second) bodyEdges.push_back({a, b});
            }
    }
    std::vector<float> bodyFitLen;
    for (const auto& e : bodyEdges) bodyFitLen.push_back(glm::length(fitBody.vertices[e.first] - fitBody.vertices[e.second]));
    // Body triangles under the garment (all three vertices covered), for the tangent-space surface strain.
    std::vector<size_t> coveredTris;
    {
        const auto& I = body.renderMesh.indices;
        for (size_t t = 0; t < I.size() / 3; ++t)
            if (covered[I[3 * t]] && covered[I[3 * t + 1]] && covered[I[3 * t + 2]]) coveredTris.push_back(t);
    }
    struct SurfPct { float majorP50 = 0, majorP95 = 0, majorMax = 0, minorP05 = 0, areaP05 = 1, areaP95 = 1; size_t degenerate = 0, n = 0; };
    auto surfaceStats = [&](const std::vector<Vec3>& current, int segment, std::vector<float>* majorOut) {
        const auto& I = body.renderMesh.indices;
        std::vector<float> l1, l2, ar;
        SurfPct s;
        for (size_t t : coveredTris) {
            if (segment >= 0 && body.rig.vertexSegment[I[3 * t]] != segment) continue;
            const SurfaceStrain ss = triangleSurfaceStrain(fitBody.vertices[I[3 * t]], fitBody.vertices[I[3 * t + 1]], fitBody.vertices[I[3 * t + 2]],
                                                           current[I[3 * t]], current[I[3 * t + 1]], current[I[3 * t + 2]]);
            if (ss.degenerate) { ++s.degenerate; continue; }
            l1.push_back(ss.lambda1 - 1.0f); l2.push_back(ss.lambda2 - 1.0f); ar.push_back(ss.areaRatio);
        }
        s.n = l1.size();
        if (l1.empty()) return s;
        const Pct a = percentiles(l1);
        s.majorP50 = a.median; s.majorP95 = a.p95; s.majorMax = a.max;
        std::vector<float> l2s = l2, ars = ar;
        std::sort(l2s.begin(), l2s.end()); std::sort(ars.begin(), ars.end());
        s.minorP05 = l2s[static_cast<size_t>(0.05 * (l2s.size() - 1))];
        s.areaP05 = ars[static_cast<size_t>(0.05 * (ars.size() - 1))];
        s.areaP95 = ars[static_cast<size_t>(0.95 * (ars.size() - 1))];
        if (majorOut) *majorOut = l1;
        return s;
    };
    std::printf("BODY covered_vertices=%zu covered_edges=%zu covered_triangles=%zu\n", static_cast<size_t>(std::count(covered.begin(), covered.end(), 1)),
                bodyEdges.size(), coveredTris.size());

    auto summary = openCsv(outDir + "/summary.csv",
        "exp,clip,substeps,iterations,warm,friction_ref,friction,no_collision,no_seams,stiffness,mode,frames,finite,stretch_p95_worst,stretch_p95_time,stretch_max_worst,stretch_max_time,"
        "stretch_fit_p95_worst,penetrating_worst,particles,penetrating_fraction_worst,penetrating_time,depth_max_mm,depth_time,seam_gap_max_mm,seam_gap_time,"
        "first_frame_p95_over_20,first_time_p95_over_20,first_frame_fraction_over_2pct,within_limits,p95_at_crossfade_end,p95_final,body_strain_p95_at_worst,body_strain_p95_max,"
        "residual_rms_at_worst,residual_rms_max,step_ms_mean,step_ms_max,fit_stretch_p95,body_surf_major_p95_at_worst,body_surf_major_p95_max,body_surf_minor_p05_at_worst,"
        "body_surf_area_p05_at_worst,body_surf_area_p95_at_worst,body_surf_degenerate_max,return_seconds,p95_after_return,fit_rel_after_return,gap_after_return_mm");
    auto frames = writeFrames ? openCsv(outDir + "/frames.csv",
        "exp,clip,frame,t,phase,p95,max,fit_rel_p95,front,back,gusset,band,hem_l,hem_r,hip_waist,crotch_band,thigh,gap_mm,inside,frac,depth_mm,"
        "body_p50,body_p95,residual_rms,hip_flex_l,hip_flex_r,hip_abd_l,hip_abd_r,knee_flex_l,knee_flex_r,pelvis_y,pelvis_yaw,world_flex_l,world_flex_r,"
        "hip_flex_rate_l,hip_flex_rate_r,pelvis_speed,yaw_rate,step_ms,body_surf_major_p50,body_surf_major_p95,body_surf_minor_p05,body_surf_area_p05,body_surf_area_p95") : std::ofstream();
    auto bodyRegions = openCsv(outDir + "/body_regions.csv", "exp,clip,frame,t,segment,n,major_p50,major_p95,major_max,minor_p05,area_p05,area_p95,degenerate");
    auto panels = openCsv(outDir + "/panels.csv",
        "exp,clip,scope,panel_id,panel_name,frame,t,n,mean,median,p90,p95,p99,max,frac_over_20,max_edge_id,max_edge_strain_run,max_edge_time_run,fit_p95");
    auto regions = openCsv(outDir + "/regions.csv", "exp,clip,frame,t,region,n,mean,median,p95,max,frac_over_20,fit_p95");
    auto hotspots = openCsv(outDir + "/hotspots.csv",
        "exp,clip,frame,t,panel_id,panel_name,element_id,p1,p2,strain,fit_strain,direction,leg_band,world_x,world_y,world_z,body_region,signed_distance_mm,seam_gap_mm,flat_x,flat_y");

    // Fitted-state per-panel table (scope=fitted).
    {
        std::vector<std::vector<float>> by(8);
        for (size_t k = 0; k < C0.size(); ++k) if (edgePanel[k] < 8) by[edgePanel[k]].push_back(fitStrain[k]);
        for (int p = 0; p < 8; ++p) {
            const Pct s = percentiles(by[p]);
            panels << exp << ",-,fitted," << p << "," << kPanelName[p] << ",0,0," << s.n << "," << s.mean << "," << s.median << "," << s.p90 << ","
                   << s.p95 << "," << s.p99 << "," << s.max << "," << s.over << ",-1,0,0," << s.p95 << "\n";
        }
    }

    const Limits limits;
    int clipsRun = 0, outOfLimits = 0;
    for (const NamedClip& sourceClip : clips) {
        if (!clipFilter.empty() && std::find(clipFilter.begin(), clipFilter.end(), sourceClip.name) == clipFilter.end()) continue;
        ++clipsRun;
        NamedClip clip = sourceClip;
        std::string mode = "dynamic";
        if (staticT >= 0.0f) {   // the clip pose at time staticT, held: crossfade from the fitting pose into it
            AnimationClip held(holdSeconds);
            for (size_t j = 0; j < kSmplJointCount + 1; ++j)
                if (const AnimationChannel* ch = sourceClip.clip.channel(j); ch && !ch->keyframes().empty()) held.channel(j).addKeyframe(0.0f, ch->evaluate(staticT));
            clip = {sourceClip.name, held, false};
            char b[64]; std::snprintf(b, sizeof(b), "static@%.2f", staticT); mode = b;
        } else if (holdT >= 0.0f) {
            char b[64]; std::snprintf(b, sizeof(b), "hold@%.2f+%.1f", holdT, holdSeconds); mode = b;
        }

        // ---- test::run(), copied; additions are marked DIAG ----
        MotionClothResult r;
        DeformableBodyCollider collider;
        buildBodyCollider(collider, body, true);
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        motion.setPoseCorrectives(true);
        holdFitPose(motion, g.fitPoseClip, nullptr);
        GarmentMesh skinned = body.renderMesh;
        motion.deformMesh(body.renderMesh, skinned);
        collider.update(skinned.vertices);
        collider.snapToCurrent();
        GarmentSimulation sim;
        sim.copyStateFrom(fitted, collider);
        sim.setSubsteps(substeps);
        // DIAG: experiment switches (motion run only; the fit above is the registered one unless stiffness= is given).
        ClothSimSettings& live = const_cast<ClothSimSettings&>(sim.settings());   // sim is non-const: well-defined
        if (iterations > 0) { live.iterations = iterations; sim.solver().iterationsPerSubstep = iterations; }
        sim.solver().warmStartFactor = warm;
        if (frictionOverride >= 0.0f) live.friction = frictionOverride;
        if (noCollision) live.thickness = -1000.0f;
        if (noSeams) { live.postCollisionSeamPasses = 0; for (auto& c : sim.solver().sewingConstraints) c.compliance = 1e6f; }
        std::vector<float> fitLen;
        for (const auto& c : sim.solver().distanceConstraints) fitLen.push_back(glm::length(sim.solver().positions[c.p1] - sim.solver().positions[c.p2]));
        std::vector<float> fitStretch;
        const int index = motion.addClip(clip);
        motion.setCrossfadeSeconds(crossfade);
        motion.setClipIndex(index);
        motion.setPlaying(true);
        const float dt = 1.0f / 60.0f;
        const float playSeconds = holdT >= 0.0f ? std::min(holdT, clip.clip.durationSeconds()) : clip.clip.durationSeconds();
        const int playFrames = static_cast<int>((playSeconds + crossfade) / dt);
        const int baseFrames = playFrames + (holdT >= 0.0f ? static_cast<int>(holdSeconds / dt) : 0);
        const int returnFrames = returnSeconds > 0.0f ? static_cast<int>((returnSeconds + holdSeconds) / dt) : 0;
        const int nFrames = baseFrames + returnFrames;
        double ms = 0;
        // DIAG state
        int firstOver = -1, firstFrac = -1;
        float p95AtCrossfadeEnd = 0.0f, bodyAtWorst = 0.0f, bodyMax = 0.0f, resAtWorst = 0.0f, resMax = 0.0f;
        SurfPct surfAtWorst;
        float surfMax = 0.0f, fitRelFinal = 0.0f;
        size_t surfDegenerateMax = 0;
        int worstFrame = 0;
        std::vector<Vec3> worstPositions, worstBody;
        Joints worstJ{};
        struct PanelBest { Pct s; int frame = -1; float t = 0; size_t argmax = 0; float runMax = 0; float runMaxT = 0; };
        std::vector<PanelBest> best(8);
        Kinematics prevK;
        bool havePrev = false;
        std::vector<float> e(sim.solver().distanceConstraints.size());
        const float h = dt / static_cast<float>(substeps);
        for (int f = 0; f < nFrames; ++f) {
            if (f == baseFrames && returnFrames > 0) {   // DIAG: slow return to the fitting pose
                motion.setCrossfadeSeconds(returnSeconds);
                motion.setClipIndex(g.fitPoseClip);
                motion.setPlaying(true);
            }
            if (f < playFrames || f >= baseFrames) motion.advance(dt);
            motion.deformMesh(body.renderMesh, skinned);
            collider.update(skinned.vertices);
            const ClothFrameMetrics m = sim.step(dt, false);
            ms += m.stepMilliseconds;
            const float t = (f + 1) * dt;
            r.finite = r.finite && m.finite;
            r.maxCorrection = std::max(r.maxCorrection, m.projection.maxCorrection);
            const float gapNow = sim.maxSeamGap();
            if (gapNow > r.worstGap) { r.worstGap = gapNow; r.worstGapTime = t; }
            const StrainStats st = sim.strain();
            const bool newWorst = st.p95 > r.worstP95;
            if (st.p95 > r.worstP95) { r.worstP95 = st.p95; r.worstP95Time = t; }
            if (st.max > r.worstMax) { r.worstMax = st.max; r.worstMaxTime = t; }
            float fitRel = 0.0f;
            if (!fitLen.empty()) { fitRel = fitStateStretchP95(sim.solver().positions, sim.solver().distanceConstraints, fitLen, fitStretch); r.worstFitP95 = std::max(r.worstFitP95, fitRel); }
            r.worstStepMs = std::max(r.worstStepMs, static_cast<double>(m.stepMilliseconds));
            r.finalGap = gapNow;
            r.finalP95 = st.p95;
            const auto& J = motion.evaluation().jointPositions;
            const auto& P = sim.solver().positions;
            const auto& w = sim.solver().invMass;
            size_t inside = 0, counted = 0;
            float depth = 0.0f;
            for (size_t i = 0; i < P.size(); ++i) {
                if (w[i] <= 0.0f) continue;
                if (!std::isfinite(P[i].x) || !std::isfinite(P[i].y) || !std::isfinite(P[i].z)) { r.finite = false; ++r.nonFiniteParticles; continue; }
                ++counted;
                const BodyContact c = collider.closest(P[i]);
                if (!c.found || c.signedDistance >= 0.0f) continue;
                ++inside;
                depth = std::max(depth, -c.signedDistance);
            }
            r.particles = counted;
            if (inside > r.worstPenetrating) { r.worstPenetrating = inside; r.worstPenetratingTime = t; }
            const float frac = counted ? static_cast<float>(inside) / static_cast<float>(counted) : 0.0f;
            r.worstFraction = std::max(r.worstFraction, frac);
            if (depth > r.worstDepth) { r.worstDepth = depth; r.worstDepthTime = t; }
            r.frames = f + 1;

            // ---- DIAG measurements ----
            const auto& C = sim.solver().distanceConstraints;
            std::vector<std::vector<float>> grp(9), by(8);
            double resSq = 0.0;
            for (size_t k = 0; k < C.size(); ++k) {
                const float len = glm::length(P[C[k].p1] - P[C[k].p2]);
                e[k] = std::max(0.0f, (len - C[k].restLength) / std::max(C[k].restLength, 1e-9f));
                const float res = ((len - C[k].restLength) + C[k].compliance / (h * h) * C[k].lambda) / std::max(C[k].restLength, 1e-9f);
                resSq += double(res) * res;
                const int pn = edgePanel[k];
                if (pn < 8) by[pn].push_back(e[k]);
                if (pn < 4) {
                    grp[pn < 2 ? 0 : 1].push_back(e[k]);
                    grp[edgeBand[k][0] == 'h' ? 6 : edgeBand[k][0] == 'c' ? 7 : 8].push_back(e[k]);
                } else if (pn < 8) grp[pn - 2].push_back(e[k]);
            }
            const float resRms = C.empty() ? 0.0f : static_cast<float>(std::sqrt(resSq / C.size()));
            resMax = std::max(resMax, resRms);
            std::vector<float> bstr;
            bstr.reserve(bodyEdges.size());
            for (size_t k = 0; k < bodyEdges.size(); ++k)
                bstr.push_back(std::max(0.0f, glm::length(skinned.vertices[bodyEdges[k].first] - skinned.vertices[bodyEdges[k].second]) / std::max(bodyFitLen[k], 1e-9f) - 1.0f));
            const Pct bp = percentiles(bstr);
            bodyMax = std::max(bodyMax, bp.p95);
            for (int p = 0; p < 8; ++p) {
                const Pct s = percentiles(by[p]);
                if (best[p].frame < 0 || s.p95 > best[p].s.p95) {
                    best[p].s = s; best[p].frame = f + 1; best[p].t = t;
                    float mx = -1.0f;
                    for (size_t k = 0; k < C.size(); ++k) if (edgePanel[k] == p && e[k] > mx) { mx = e[k]; best[p].argmax = k; }
                }
                if (s.max > best[p].runMax) { best[p].runMax = s.max; best[p].runMaxT = t; }
            }
            if (firstOver < 0 && st.p95 > kLimit) firstOver = f + 1;
            if (firstFrac < 0 && frac > limits.fraction) firstFrac = f + 1;
            if (std::abs(t - crossfade) < 0.5f * dt) p95AtCrossfadeEnd = st.p95;
            const SurfPct sp = surfaceStats(skinned.vertices, -1, nullptr);
            surfMax = std::max(surfMax, sp.majorP95);
            surfDegenerateMax = std::max(surfDegenerateMax, sp.degenerate);
            fitRelFinal = fitRel;
            if (newWorst) {
                surfAtWorst = sp;
                worstFrame = f + 1; bodyAtWorst = bp.p95; resAtWorst = resRms;
                worstPositions = P; worstBody = skinned.vertices; worstJ = J;
            }
            const Kinematics K = kinematics(J);
            if (writeFrames) {
                auto p95 = [](const std::vector<float>& v) { return percentiles(v).p95; };
                const float rate = 1.0f / dt;
                float dyaw = K.yaw - prevK.yaw;
                while (dyaw > 180.0f) dyaw -= 360.0f;
                while (dyaw < -180.0f) dyaw += 360.0f;
                frames << exp << ",\"" << clip.name << "\"," << f + 1 << "," << t << "," << (t <= crossfade + 1e-4f ? "crossfade" : f < playFrames ? "clip" : f < baseFrames ? "hold" : "return") << ","
                       << st.p95 << "," << st.max << "," << fitRel << "," << p95(grp[0]) << "," << p95(grp[1]) << "," << p95(grp[2]) << "," << p95(grp[3]) << ","
                       << p95(grp[4]) << "," << p95(grp[5]) << "," << p95(grp[6]) << "," << p95(grp[7]) << "," << p95(grp[8]) << "," << gapNow * 1000.0f << ","
                       << inside << "," << frac << "," << depth * 1000.0f << "," << bp.median << "," << bp.p95 << "," << resRms << ","
                       << K.flexL << "," << K.flexR << "," << K.abdL << "," << K.abdR << "," << K.kneeL << "," << K.kneeR << "," << K.pelvisY << "," << K.yaw << ","
                       << K.worldFlexL << "," << K.worldFlexR << ","
                       << (havePrev ? (K.flexL - prevK.flexL) * rate : 0.0f) << "," << (havePrev ? (K.flexR - prevK.flexR) * rate : 0.0f) << ","
                       << (havePrev ? glm::length(K.pelvis - prevK.pelvis) * rate : 0.0f) << "," << (havePrev ? dyaw * rate : 0.0f) << "," << m.stepMilliseconds << ","
                       << sp.majorP50 << "," << sp.majorP95 << "," << sp.minorP05 << "," << sp.areaP05 << "," << sp.areaP95 << "\n";
            }
            prevK = K;
            havePrev = true;
        }
        r.stepMs = ms / std::max(nFrames, 1);
        const bool within = r.within(limits);
        if (!within) ++outOfLimits;

        // Per-panel rows: each panel at its own worst-p95 frame, and every panel at the gated (global worst) frame.
        std::vector<std::vector<float>> fitBy(8);
        for (size_t k = 0; k < C0.size(); ++k) if (edgePanel[k] < 8) fitBy[edgePanel[k]].push_back(fitStrain[k]);
        for (int p = 0; p < 8; ++p) {
            const PanelBest& b = best[p];
            panels << exp << ",\"" << clip.name << "\",panel_worst_frame," << p << "," << kPanelName[p] << "," << b.frame << "," << b.t << "," << b.s.n << ","
                   << b.s.mean << "," << b.s.median << "," << b.s.p90 << "," << b.s.p95 << "," << b.s.p99 << "," << b.s.max << "," << b.s.over << ","
                   << b.argmax << "," << b.runMax << "," << b.runMaxT << "," << percentiles(fitBy[p]).p95 << "\n";
        }
        if (!worstPositions.empty()) {
            DeformableBodyCollider at;   // the body at the gated frame, for contact and region queries
            buildBodyCollider(at, body, true);
            at.update(worstBody);
            at.snapToCurrent();
            const auto& C = fitted.solver().distanceConstraints;
            std::vector<float> ew(C.size());
            std::vector<std::vector<float>> by(8);
            std::map<std::string, std::vector<float>> reg, regFit;
            for (size_t k = 0; k < C.size(); ++k) {
                ew[k] = std::max(0.0f, (glm::length(worstPositions[C[k].p1] - worstPositions[C[k].p2]) - C[k].restLength) / std::max(C[k].restLength, 1e-9f));
                if (edgePanel[k] < 8) by[edgePanel[k]].push_back(ew[k]);
            }
            for (int p = 0; p < 8; ++p) {
                const Pct s = percentiles(by[p]);
                size_t am = 0; float mx = -1.0f;
                for (size_t k = 0; k < C.size(); ++k) if (edgePanel[k] == p && ew[k] > mx) { mx = ew[k]; am = k; }
                panels << exp << ",\"" << clip.name << "\",gated_frame," << p << "," << kPanelName[p] << "," << worstFrame << "," << r.worstP95Time << "," << s.n << ","
                       << s.mean << "," << s.median << "," << s.p90 << "," << s.p95 << "," << s.p99 << "," << s.max << "," << s.over << "," << am << ","
                       << best[p].runMax << "," << best[p].runMaxT << "," << percentiles(fitBy[p]).p95 << "\n";
            }
            for (size_t k = 0; k < C.size(); ++k) {
                const Vec3 mid = 0.5f * (worstPositions[C[k].p1] + worstPositions[C[k].p2]);
                const BodyContact bc = at.closest(mid);
                const std::string region = bodyRegion(body, at, bc, worstJ);
                reg[region].push_back(ew[k]);
                regFit[region].push_back(fitStrain[k]);
                if (ew[k] <= kLimit) continue;
                float gap = 0.0f;
                for (uint32_t pi : {C[k].p1, C[k].p2})
                    for (size_t s : sewnAt[pi]) {
                        const auto& sc = fitted.solver().sewingConstraints[s];
                        gap = std::max(gap, glm::length(worstPositions[sc.p1] - worstPositions[sc.p2]));
                    }
                const Vec3 fm = 0.5f * (F[C[k].p1] + F[C[k].p2]);
                hotspots << exp << ",\"" << clip.name << "\"," << worstFrame << "," << r.worstP95Time << "," << edgePanel[k] << "," << (edgePanel[k] < 8 ? kPanelName[edgePanel[k]] : "?") << ","
                         << k << "," << C[k].p1 << "," << C[k].p2 << "," << ew[k] << "," << fitStrain[k] << "," << edgeDir[k] << "," << edgeBand[k] << ","
                         << mid.x << "," << mid.y << "," << mid.z << "," << region << "," << (bc.found ? bc.signedDistance * 1000.0f : 0.0f) << "," << gap * 1000.0f << ","
                         << fm.x << "," << fm.y << "\n";
            }
            for (int seg = 0; seg < kSmplJointCount; ++seg) {   // body surface under the garment per SMPL segment
                const SurfPct b = surfaceStats(worstBody, seg, nullptr);
                if (b.n == 0 && b.degenerate == 0) continue;
                bodyRegions << exp << ",\"" << clip.name << "\"," << worstFrame << "," << r.worstP95Time << "," << kSmplJointNames[seg] << "," << b.n << ","
                            << b.majorP50 << "," << b.majorP95 << "," << b.majorMax << "," << b.minorP05 << "," << b.areaP05 << "," << b.areaP95 << "," << b.degenerate << "\n";
            }
            for (const auto& [name, v] : reg) {
                const Pct s = percentiles(v);
                regions << exp << ",\"" << clip.name << "\"," << worstFrame << "," << r.worstP95Time << "," << name << "," << s.n << "," << s.mean << "," << s.median << ","
                        << s.p95 << "," << s.max << "," << s.over << "," << percentiles(regFit[name]).p95 << "\n";
            }
        }
        summary << exp << ",\"" << clip.name << "\"," << substeps << "," << (iterations > 0 ? iterations : g.sim.iterations) << "," << warm << ","
                << (g.sim.bodyFrictionSubstepReference ? 1 : 0) << "," << (frictionOverride >= 0.0f ? frictionOverride : g.sim.friction) << "," << noCollision << "," << noSeams << ","
                << g.sim.stretchStiffness << "," << mode << "," << r.frames << "," << (r.finite && r.nonFiniteParticles == 0) << "," << r.worstP95 << "," << r.worstP95Time << ","
                << r.worstMax << "," << r.worstMaxTime << "," << r.worstFitP95 << "," << r.worstPenetrating << "," << r.particles << "," << r.worstFraction << ","
                << r.worstPenetratingTime << "," << r.worstDepth * 1000.0f << "," << r.worstDepthTime << "," << r.worstGap * 1000.0f << "," << r.worstGapTime << ","
                << firstOver << "," << (firstOver > 0 ? firstOver * dt : -1.0f) << "," << firstFrac << "," << within << "," << p95AtCrossfadeEnd << "," << r.finalP95 << ","
                << bodyAtWorst << "," << bodyMax << "," << resAtWorst << "," << resMax << "," << r.stepMs << "," << r.worstStepMs << "," << fit.strain.p95 << ","
                << surfAtWorst.majorP95 << "," << surfMax << "," << surfAtWorst.minorP05 << "," << surfAtWorst.areaP05 << "," << surfAtWorst.areaP95 << ","
                << surfDegenerateMax << "," << returnSeconds << "," << (returnFrames > 0 ? r.finalP95 : -1.0f) << "," << (returnFrames > 0 ? fitRelFinal : -1.0f) << ","
                << (returnFrames > 0 ? r.finalGap * 1000.0f : -1.0f) << "\n";
        summary.flush(); frames.flush(); panels.flush(); regions.flush(); hotspots.flush(); bodyRegions.flush();
        std::printf("RUN exp=%s clip=\"%s\" mode=%s stretch_p95_worst=%.4f@%.2fs fit_rel=%.4f penetrating=%zu/%zu (%.4f) depth_mm=%.2f gap_mm=%.2f first_over_20=%d "
                    "body_p95_at_worst=%.4f body_surf_major_p95_at_worst=%.4f residual_rms_at_worst=%.5f within=%d step_ms=%.1f p95_after_return=%.4f\n",
                    exp.c_str(), clip.name.c_str(), mode.c_str(), r.worstP95, r.worstP95Time, r.worstFitP95, r.worstPenetrating, r.particles, r.worstFraction,
                    r.worstDepth * 1000.0f, r.worstGap * 1000.0f, firstOver, bodyAtWorst, surfAtWorst.majorP95, resAtWorst, within, r.stepMs,
                    returnFrames > 0 ? r.finalP95 : -1.0f);
    }
    std::printf("DONE exp=%s clips=%d out_of_limits=%d (diagnostic: no gate)\n", exp.c_str(), clipsRun, outOfLimits);
    return 0;
}
