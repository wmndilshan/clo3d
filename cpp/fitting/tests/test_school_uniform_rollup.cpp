// Regression test of the bodice roll-up through the real path: fit, ZD_ECN clip, XPBD (SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md).
//
// Accurate, Dance mandiya, Jump and Spin, default garment, with the same garment and the arm-side rule off as the control
// on Dance mandiya: the failure must still reproduce without the correction, so this test cannot pass for the wrong reason.
// A deterministic repeat of Dance mandiya must match exactly.
//
// kRiseGuard is a regression guard of this test, not a project limit: see the measured distribution in
// SCHOOL_UNIFORM_MOTION_VALIDATION.md. The general limits are not checked here; test_school_uniform_motion_cloth does.
// Spin is expected to fail this guard: its rise comes from the bodice winding around the spinning torso, not from arm
// capture, and it has no fix yet (SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md). It is reported as a failure, and not skipped.
#include "SchoolUniformHarness.h"

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

namespace {

constexpr float kRiseGuard = 0.100f;       // the fixed garment must stay under this (metres)
constexpr float kControlRise = 0.180f;     // the control must exceed this: the failure is still there without the rule

struct Rise { float max = 0.0f, time = 0.0f; std::vector<Vec3> finalPositions; bool finite = true; };

Rise runClip(const CharacterAsset& body, const std::array<Vec3, kSmplJointCount>& J0, const NamedClip& clip, bool rule) {
    SchoolUniformConfig c;
    c.armSideRule = rule;
    CLO3D_CHECK(c.closedPlacket);   // the closed placket stays the default
    const AvatarGarment g = SchoolUniformGarments::build(body.landmarks, J0, c);
    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    poseCollider(body, collider, g.fitPoseClip);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    CLO3D_CHECK(fit.finite);
    std::vector<size_t> waist;
    using B = BlousePatternGenerator;
    const std::pair<size_t, uint64_t> hems[] = {{0, B::kFrontHem}, {1, B::kFrontHem}, {2, B::kHem}};
    for (const auto& e : hems) { const auto it = g.sewn.edgeVertices.find(e); if (it != g.sewn.edgeVertices.end()) waist.insert(waist.end(), it->second.begin(), it->second.end()); }
    CLO3D_CHECK(!waist.empty());
    const auto along = [&](const std::vector<Vec3>& P, const std::array<Vec3, kSmplJointCount>& J) {
        Vec3 m(0.0f);
        for (size_t i : waist) m += P[i];
        m /= static_cast<float>(waist.size());
        return glm::dot(m - J[kPelvis], glm::normalize(J[kNeck] - J[kPelvis]));
    };
    const float fittedAlong = along(fitted.solver().positions, J0);
    Rise out;
    RunOptions opt;
    opt.overlapCulling = true;
    opt.substeps = 8;
    opt.fitPoseClip = g.fitPoseClip;
    opt.onFrame = [&](const GarmentSimulation& sim, const DeformableBodyCollider&, const MotionController& m, float t) {
        const float r = along(sim.solver().positions, m.evaluation().jointPositions) - fittedAlong;
        if (r > out.max) { out.max = r; out.time = t; }
    };
    const MotionClothResult r = run(body, fitted, clip, opt);
    CLO3D_CHECK(r.frames > 0);
    out.finite = r.finite && r.nonFiniteParticles == 0;
    out.finalPositions = r.finalPositions;
    return out;
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);
    const auto find = [&](const char* name) -> const NamedClip& {
        for (const NamedClip& c : clips) if (c.name == name) return c;
        std::printf("clip not found: %s\n", name);
        std::exit(1);
    };
    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const auto J0 = aPose.evaluation().jointPositions;

    const Rise control = runClip(body, J0, find("Dance mandiya"), false);
    std::printf("METRIC rollup clip=\"Dance mandiya\" rule=0 max_rise_mm=%.1f@%.2fs finite=%d\n", control.max * 1000.0f, control.time, control.finite);
    CLO3D_CHECK(control.finite);
    CLO3D_CHECK(control.max > kControlRise);

    Rise mandiya;
    int failures = 0;
    for (const char* name : {"Dance mandiya", "Jump", "Spin"}) {
        const Rise r = runClip(body, J0, find(name), true);
        std::printf("METRIC rollup clip=\"%s\" rule=1 max_rise_mm=%.1f@%.2fs finite=%d\n", name, r.max * 1000.0f, r.time, r.finite);
        CLO3D_CHECK(r.finite);
        if (r.max >= kRiseGuard) { ++failures; std::printf("FAIL rollup %s: rise %.1f mm over the %.0f mm guard\n", name, r.max * 1000.0f, kRiseGuard * 1000.0f); }
        if (std::string(name) == "Dance mandiya") mandiya = r;
    }
    // Deterministic: the same run gives exactly the same particles.
    const Rise repeat = runClip(body, J0, find("Dance mandiya"), true);
    CLO3D_CHECK(repeat.finalPositions.size() == mandiya.finalPositions.size());
    size_t different = 0;
    for (size_t i = 0; i < repeat.finalPositions.size(); ++i) different += repeat.finalPositions[i] != mandiya.finalPositions[i];
    std::printf("METRIC repeat different_particles=%zu of %zu\n", different, repeat.finalPositions.size());
    CLO3D_CHECK(different == 0);
    CLO3D_CHECK(failures == 0);
    std::printf("PASS: school uniform roll-up\n");
    return 0;
}
