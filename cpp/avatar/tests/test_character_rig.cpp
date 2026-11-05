// Character foundation regression tests: SMPL asset (ZD_ECN export), skeleton, forward kinematics, skinning,
// deterministic clip evaluation, crossfades, BVH import/retargeting, and the segmented-OBJ rig fallback path.
#include "avatar/BvhImporter.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include <cstdio>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;

namespace {

float maxVertexDelta(const std::vector<Vec3>& a, const std::vector<Vec3>& b) {
    float m = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) m = std::max(m, glm::length(a[i] - b[i]));
    return m;
}

void testSmplAsset(const CharacterAsset& a) {
    CLO3D_CHECK(a.ok);
    CLO3D_CHECK(a.renderMesh.vertices.size() == 6890);
    CLO3D_CHECK(a.renderMesh.indices.size() == 13776 * 3);
    CLO3D_CHECK(a.topology.closed() && a.topology.consistentlyOriented() && a.topology.components == 1);
    CLO3D_CHECK(a.topology.signedVolume > 0.0);                 // outward winding
    CLO3D_CHECK(a.rig.source == CharacterRig::Source::AuthoredSkin);
    const float height = a.topology.bboxMax.y - a.topology.bboxMin.y;
    CLO3D_CHECK(height > 1.5f && height < 1.9f && std::abs(a.topology.bboxMin.y) < 1e-6f);
    // Anatomical joint ordering: head above neck above spine above pelvis above knees above ankles; left = +X.
    const auto& J = a.rig.restJoints;
    CLO3D_CHECK(J[kHead].y > J[kNeck].y && J[kNeck].y > J[kSpine3].y && J[kSpine3].y > J[kPelvis].y);
    CLO3D_CHECK(J[kPelvis].y > J[kLeftKnee].y && J[kLeftKnee].y > J[kLeftAnkle].y);
    CLO3D_CHECK(J[kLeftShoulder].x > 0.1f && J[kRightShoulder].x < -0.1f && J[kLeftWrist].x > J[kLeftElbow].x);
    for (const auto& s : a.rig.skin) {
        const float sum = s.weight[0] + s.weight[1] + s.weight[2] + s.weight[3];
        CLO3D_CHECK(std::abs(sum - 1.0f) < 1e-4f);
    }
    CLO3D_CHECK(a.landmarks.valid);
    std::puts("PASS: SMPL asset (closed manifold, authored weights, anatomical joints)");
}

void testRestPoseAndFk(const CharacterAsset& a) {
    PoseEvaluation eval;
    evaluatePose(a.rig.restJoints, SkeletonPose{}, eval);
    for (int j = 0; j < kSmplJointCount; ++j) {
        CLO3D_CHECK(glm::length(eval.jointPositions[j] - a.rig.restJoints[j]) < 1e-5f);
        CLO3D_CHECK(glm::length(Vec3(eval.skinning[j][3])) < 1e-5f);    // identity skinning in the bind pose
    }
    // Knee flexion of 90 degrees about +X swings the ankle backward (-Z) by the shin length; the hip is unaffected.
    SkeletonPose bent;
    bent.local[kLeftKnee] = glm::angleAxis(glm::half_pi<float>(), Vec3(1, 0, 0));
    evaluatePose(a.rig.restJoints, bent, eval);
    const Vec3 shin = a.rig.restJoints[kLeftAnkle] - a.rig.restJoints[kLeftKnee];
    const Vec3 expected = a.rig.restJoints[kLeftKnee] + Vec3(shin.x, -shin.z, shin.y);
    CLO3D_CHECK(glm::length(eval.jointPositions[kLeftAnkle] - expected) < 1e-4f);
    CLO3D_CHECK(eval.jointPositions[kLeftAnkle].z < a.rig.restJoints[kLeftAnkle].z - 0.3f);
    CLO3D_CHECK(glm::length(eval.jointPositions[kLeftHip] - a.rig.restJoints[kLeftHip]) < 1e-6f);
    CLO3D_CHECK(glm::length(eval.jointPositions[kRightAnkle] - a.rig.restJoints[kRightAnkle]) < 1e-6f);
    // Composition: parent rotation followed by child rotation equals the product of both.
    SkeletonPose chain;
    chain.local[kLeftHip] = glm::angleAxis(-0.6f, Vec3(1, 0, 0));
    chain.local[kLeftKnee] = glm::angleAxis(0.9f, Vec3(1, 0, 0));
    evaluatePose(a.rig.restJoints, chain, eval);
    const glm::quat total = chain.local[kLeftHip] * chain.local[kLeftKnee];
    const Vec3 knee = eval.jointPositions[kLeftKnee];
    CLO3D_CHECK(glm::length(eval.jointPositions[kLeftAnkle] - (knee + total * shin)) < 1e-4f);
    std::puts("PASS: rest pose identity skinning and forward-kinematics composition");
}

void testSkinningAndClips(const CharacterAsset& a) {
    MotionController m;
    m.initialize(a.renderMesh, a.rig);
    GarmentMesh rest, posed, repeat;
    m.deformMesh(a.renderMesh, rest);
    CLO3D_CHECK(maxVertexDelta(rest.vertices, a.renderMesh.vertices) < 1e-5f);     // bind pose reproduces the mesh
    CLO3D_CHECK(m.clipCount() >= 4 && m.clipName(1) == "Walk" && m.clipName(2) == "Squat");
    for (int clip = 0; clip < 4; ++clip) {
        m.resetToRestPose();
        m.setClipIndex(clip);
        m.setCrossfadeSeconds(0.0f);
        m.setPlaying(true);
        for (int i = 0; i < 6; ++i) m.advance(0.1f);     // advance() clamps a single step to 0.1 s
        m.deformMesh(a.renderMesh, posed);
        m.deformMesh(a.renderMesh, repeat);
        CLO3D_CHECK(maxVertexDelta(posed.vertices, repeat.vertices) == 0.0f);         // pure function of state
        CLO3D_CHECK(maxVertexDelta(posed.vertices, rest.vertices) > 0.02f);           // the clip moves the body
        for (const Vec3& p : posed.vertices) CLO3D_CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
        // Arbitrary-time evaluation is independent of the step sequence that reached it.
        MotionController other;
        other.initialize(a.renderMesh, a.rig);
        other.setClipIndex(clip);
        other.setCrossfadeSeconds(0.0f);
        other.setPlaying(true);
        other.seek(0.6f);
        GarmentMesh seeked;
        other.deformMesh(a.renderMesh, seeked);
        CLO3D_CHECK(maxVertexDelta(seeked.vertices, posed.vertices) < 1e-5f);
    }
    // Looping walk: the pose at t = 0 and t = period coincide.
    const AnimationClip& walk = m.clipData(1);
    const SkeletonPose p0 = samplePose(walk, 0.0f), p1 = samplePose(walk, walk.durationSeconds());
    for (int j = 0; j < kSmplJointCount; ++j) CLO3D_CHECK(std::abs(std::abs(glm::dot(p0.local[j], p1.local[j])) - 1.0f) < 1e-5f);
    // Squat ground contact: the lower ankle stays at its bind height (foot planting).
    PoseEvaluation eval;
    const SkeletonPose deep = samplePose(m.clipData(2), 1.5f);
    evaluatePose(a.rig.restJoints, deep, eval);
    const float ankle = std::min(eval.jointPositions[kLeftAnkle].y, eval.jointPositions[kRightAnkle].y);
    CLO3D_CHECK(std::abs(ankle - std::min(a.rig.restJoints[kLeftAnkle].y, a.rig.restJoints[kRightAnkle].y)) < 2e-3f);
    CLO3D_CHECK(eval.jointPositions[kPelvis].y < a.rig.restJoints[kPelvis].y - 0.25f);
    std::puts("PASS: LBS bind identity, deterministic clip evaluation, looping, foot planting");
}

void testCrossfade(const CharacterAsset& a) {
    MotionController m;
    m.initialize(a.renderMesh, a.rig);
    m.setCrossfadeSeconds(0.4f);
    m.setClipIndex(1);
    m.setPlaying(true);
    for (int i = 0; i < 30; ++i) m.advance(1.0f / 60.0f);
    const SkeletonPose before = m.currentPose();
    m.setClipIndex(2);                                      // walk -> squat
    const SkeletonPose atSwitch = m.currentPose();
    for (int j = 0; j < kSmplJointCount; ++j) CLO3D_CHECK(std::abs(std::abs(glm::dot(before.local[j], atSwitch.local[j])) - 1.0f) < 1e-5f);
    // During the fade, consecutive frames change smoothly (no pose pop larger than a few degrees per frame).
    SkeletonPose prev = atSwitch;
    for (int i = 0; i < 30; ++i) {
        m.advance(1.0f / 60.0f);
        const SkeletonPose cur = m.currentPose();
        for (int j = 0; j < kSmplJointCount; ++j) {
            const float angle = 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(prev.local[j], cur.local[j]))));
            CLO3D_CHECK(angle < glm::radians(8.0f));
        }
        prev = cur;
    }
    std::puts("PASS: walk-to-squat crossfade is continuous");
}

std::string bvhFixture(bool aPoseRest) {
    // Minimal Mixamo-style skeleton. The left arm rest bone points along +X (T-pose) or 45 degrees down (A-pose);
    // frame 1 lowers the arm to point straight down in both variants.
    const float c = 0.70710678f;
    char forearm[64], lowered[64];
    if (aPoseRest) { std::snprintf(forearm, sizeof(forearm), "%.4f %.4f 0", 26.0f * c, -26.0f * c); std::snprintf(lowered, sizeof(lowered), "-45"); }
    else { std::snprintf(forearm, sizeof(forearm), "26 0 0"); std::snprintf(lowered, sizeof(lowered), "-90"); }
    std::string s =
        "HIERARCHY\nROOT Hips\n{\n OFFSET 0 95 0\n CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation\n"
        " JOINT LeftUpLeg\n {\n  OFFSET 8 -5 0\n  CHANNELS 3 Zrotation Xrotation Yrotation\n"
        "  JOINT LeftLeg\n  {\n   OFFSET 0 -42 0\n   CHANNELS 3 Zrotation Xrotation Yrotation\n"
        "   End Site\n   {\n    OFFSET 0 -42 0\n   }\n  }\n }\n"
        " JOINT Spine\n {\n  OFFSET 0 10 0\n  CHANNELS 3 Zrotation Xrotation Yrotation\n"
        "  JOINT LeftArm\n  {\n   OFFSET 18 30 0\n   CHANNELS 3 Zrotation Xrotation Yrotation\n"
        "   JOINT LeftForeArm\n   {\n    OFFSET " + std::string(forearm) + "\n    CHANNELS 3 Zrotation Xrotation Yrotation\n"
        "    End Site\n    {\n     OFFSET 24 0 0\n    }\n   }\n  }\n }\n}\n"
        "MOTION\nFrames: 2\nFrame Time: 0.5\n"
        "0 95 0 0 0 0  0 0 0  0 0 0  0 0 0  0 0 0  0 0 0\n"
        "0 95 0 0 0 0  0 0 0  0 0 0  0 0 0  " + std::string(lowered) + " 0 0  0 0 0\n";
    return s;
}

void testBvhImport(const CharacterAsset& a) {
    for (bool aPose : {false, true}) {
        BvhImportResult r = BvhImporter::importForRig(bvhFixture(aPose), 0.01f, a.rig, aPose ? "apose" : "tpose");
        CLO3D_CHECK(r.ok);
        CLO3D_CHECK(r.motion.frameCount == 2 && r.motion.joints.size() == 8);
        CLO3D_CHECK(r.sourceJointForTarget[kLeftShoulder] >= 0 && r.sourceJointForTarget[kLeftElbow] >= 0);
        CLO3D_CHECK(r.clip.clip.durationSeconds() == 0.5f);
        PoseEvaluation eval;
        evaluatePose(a.rig.restJoints, samplePose(r.clip.clip, 0.0f), eval);
        const Vec3 restDir = glm::normalize(eval.jointPositions[kLeftElbow] - eval.jointPositions[kLeftShoulder]);
        // Retargeting preserves the source's global bone directions: frame 0 shows the source rest arm direction.
        const Vec3 srcRest = aPose ? glm::normalize(Vec3(1.0f, -1.0f, 0.0f)) : Vec3(1.0f, 0.0f, 0.0f);
        CLO3D_CHECK(glm::dot(restDir, srcRest) > 0.999f);
        evaluatePose(a.rig.restJoints, samplePose(r.clip.clip, 0.5f), eval);
        const Vec3 armDir = glm::normalize(eval.jointPositions[kLeftElbow] - eval.jointPositions[kLeftShoulder]);
        CLO3D_CHECK(armDir.y < -0.99f);                                      // arm lowered, both rest conventions
        // The imported clip drives mesh deformation through the same controller path as built-in clips.
        MotionController m;
        m.initialize(a.renderMesh, a.rig);
        const int index = m.addClip(r.clip);
        m.setClipIndex(index);
        m.setLooping(false);
        m.setCrossfadeSeconds(0.0f);
        m.setPlaying(true);
        m.seek(0.5f);
        GarmentMesh posed;
        m.deformMesh(a.renderMesh, posed);
        size_t wrist = 0; float best = 1e9f;
        for (size_t v = 0; v < a.renderMesh.vertices.size(); ++v) {
            const float d = glm::length(a.renderMesh.vertices[v] - a.rig.restJoints[kLeftWrist]);
            if (d < best) { best = d; wrist = v; }
        }
        CLO3D_CHECK(posed.vertices[wrist].y < a.renderMesh.vertices[wrist].y - 0.4f);
    }
    CLO3D_CHECK(!BvhImporter::parse("HIERARCHY\nROOT Hips\n{\n OFFSET 0 0 0\n", 0.01f).ok);   // truncated input
    std::puts("PASS: BVH import, name mapping, rest-pose retargeting (T and A pose), mesh playback");
}

// SMPL pose blend shapes. Reference values were computed by an independent numpy implementation of the SMPL
// equations (Rodrigues, pose feature (R - I) rows, posedirs, rigid joint transforms, LBS) from the same binaries, using
// the float32 posedirs from ZD_ECN (the engine loads the float16 copy). Pose: ZD_ECN Mandiya dance, frame 60, root
// rotation zeroed. Columns: vertex, posed x/y/z (y relative to the floor-lifted template), corrective dx/dy/dz.
void testPoseCorrectives(const CharacterAsset& a) {
    CLO3D_CHECK(a.rig.hasPoseCorrectives());
    // Feature layout: joint j block (j - 1) * 9, row-major (R - I).
    SkeletonPose p;
    const float angle = 0.4f;
    p.local[kLeftShoulder] = rotZ(angle);
    std::array<float, kSmplPoseFeatureCount> f{};
    poseCorrectiveFeatures(p, f);
    const int b = (kLeftShoulder - 1) * 9;
    CLO3D_CHECK(std::abs(f[b + 0] - (std::cos(angle) - 1.0f)) < 1e-6f && std::abs(f[b + 1] + std::sin(angle)) < 1e-6f);
    CLO3D_CHECK(std::abs(f[b + 3] - std::sin(angle)) < 1e-6f && std::abs(f[b + 8]) < 1e-6f);
    for (int k = 0; k < kSmplPoseFeatureCount; ++k) if (k < b || k >= b + 9) CLO3D_CHECK(f[k] == 0.0f);

    const float aa[72] = {1.5970963f,0,0,-0.7301127f,1.1064016f,0.5683392f,-0.7263890f,-1.1063243f,-0.5653401f,0.035f,0,0,
        1.1591876f,0.0444842f,-0.0443958f,1.1686541f,-0.0384487f,0.0377996f,-0.0263f,0,0,-0.2938111f,-0.5059096f,0.0502893f,
        -0.3095057f,0.5025670f,-0.0454180f,-0.0219f,0,0,0,0,0,0,0,0,0.0175f,0,0,0,0,0,0,0,0,0.0281f,0,0,
        0,-0.5989473f,-1.2483215f,0,0.5989473f,1.2483215f,0,-1.0825f,0,0,1.0825f,0,0,0,0,0,0,0,0,0,0,0,0,0};
    AnimationClip clip(1.0f);
    for (int j = 0; j < kSmplJointCount; ++j) {
        AnimationTransform key;
        if (j > 0) key.rotation = SmplMotionClip::axisAngleToQuat(aa + 3 * j);
        clip.channel(static_cast<size_t>(j)).addKeyframe(0.0f, key);
        clip.channel(static_cast<size_t>(j)).addKeyframe(1.0f, key);
    }
    MotionController m;
    m.initialize(a.renderMesh, a.rig);
    m.holdClipPose(m.addClip({"fixture", clip, false}));
    GarmentMesh withC, without;
    m.deformMesh(a.renderMesh, withC);
    m.setPoseCorrectives(false);
    m.deformMesh(a.renderMesh, without);
    struct Ref { int v; float x, y, z, dx, dy, dz; };
    const Ref refs[] = {
        {0, 0.044893f, 1.653880f, 0.097195f, -0.000890f, 0.000817f, 0.000119f},
        {1500, 0.202792f, 0.878195f, 0.039464f, 0.008301f, -0.019378f, 0.005174f},
        {3000, 0.178347f, 1.346153f, -0.075944f, 0.002685f, -0.004133f, -0.000750f},
        {4500, -0.308411f, 0.589478f, 0.144436f, 0.002722f, -0.011437f, -0.006007f},
        {6000, -0.123513f, 1.060135f, 0.461240f, 0.002588f, 0.000682f, -0.000387f},
        {1862, 0.173050f, 1.440875f, 0.006385f, 0.016762f, -0.000816f, 0.003108f},
        {5321, -0.204044f, 1.379321f, 0.029225f, -0.005549f, -0.010628f, -0.000352f},
    };
    std::array<float, kSmplPoseFeatureCount> feat{};
    poseCorrectiveFeatures(m.currentPose(), feat);
    std::vector<Vec3> corrected;
    applyPoseCorrectives(a.renderMesh.vertices, a.rig.poseDirs, feat, corrected);
    float worst = 0.0f, worstOffset = 0.0f;
    for (const Ref& r : refs) {
        worst = std::max(worst, glm::length(withC.vertices[r.v] - Vec3(r.x, r.y, r.z)));
        worstOffset = std::max(worstOffset, glm::length((corrected[r.v] - a.renderMesh.vertices[r.v]) - Vec3(r.dx, r.dy, r.dz)));
    }
    float maxEffect = 0.0f;
    for (size_t v = 0; v < withC.vertices.size(); ++v) maxEffect = std::max(maxEffect, glm::length(withC.vertices[v] - without.vertices[v]));
    std::printf("pose correctives: max |engine - numpy SMPL| = %.2e m, offsets %.2e m, max corrective effect %.4f m\n", worst, worstOffset, maxEffect);
    CLO3D_CHECK(worst < 2e-5f);
    CLO3D_CHECK(worstOffset < 2e-5f);
    CLO3D_CHECK(maxEffect > 0.01f);
    // Deterministic, and the bind pose is unaffected (all features zero).
    GarmentMesh again;
    m.setPoseCorrectives(true);
    m.deformMesh(a.renderMesh, again);
    CLO3D_CHECK(maxVertexDelta(again.vertices, withC.vertices) == 0.0f);
    m.resetToRestPose();
    m.deformMesh(a.renderMesh, again);
    CLO3D_CHECK(maxVertexDelta(again.vertices, a.renderMesh.vertices) < 1e-5f);
    // Shoulder: in the A-pose and in arms-up the correctives move shoulder vertices by more than 1 mm.
    for (int clipIndex : {MotionController::kAPoseClip, 3}) {
        m.holdClipPose(clipIndex);
        if (clipIndex == 3) m.seek(1.5f);
        GarmentMesh on, off;
        m.setPoseCorrectives(true);  m.deformMesh(a.renderMesh, on);
        m.setPoseCorrectives(false); m.deformMesh(a.renderMesh, off);
        float shoulder = 0.0f;
        for (size_t v = 0; v < on.vertices.size(); ++v) {
            const int s = a.rig.vertexSegment[v];
            if (s == kLeftShoulder || s == kRightShoulder || s == kLeftCollar || s == kRightCollar)
                shoulder = std::max(shoulder, glm::length(on.vertices[v] - off.vertices[v]));
            CLO3D_CHECK(std::isfinite(on.vertices[v].x) && std::isfinite(on.vertices[v].y) && std::isfinite(on.vertices[v].z));
        }
        CLO3D_CHECK(shoulder > 0.001f);
    }
    std::puts("PASS: SMPL pose correctives (feature layout, numpy parity, determinism, rest pose, shoulder effect)");
}

void testSegmentedObjFallback() {
    const auto antonia = CharacterAsset::loadObj(CLO3D_ASSET_DIR "/avatars/antonia-low.obj", 2.5, UpAxis::Y, "Antonia");
    CLO3D_CHECK(antonia.ok && antonia.groupCount == 65);
    CLO3D_CHECK(antonia.rig.source == CharacterRig::Source::SegmentedAsset);
    for (int j = 0; j < kSmplJointCount; ++j) CLO3D_CHECK(antonia.rig.jointFromAsset[j]);
    CLO3D_CHECK(antonia.rig.verticesWithoutSegment == 0);
    std::puts("PASS: segmented OBJ (Antonia) rig derived from authored groups");
}

} // namespace

int main() {
    const CharacterAsset smpl = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    if (!smpl.ok) { std::fprintf(stderr, "SMPL load failed: %s\n", smpl.error.c_str()); return 1; }
    testSmplAsset(smpl);
    testRestPoseAndFk(smpl);
    testSkinningAndClips(smpl);
    testCrossfade(smpl);
    testBvhImport(smpl);
    testPoseCorrectives(smpl);
    testSegmentedObjFallback();
    std::puts("PASS: character rig suite");
    return 0;
}
