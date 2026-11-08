// Foot frame and measurements on the SMPL avatar: what the mesh and the joints actually support.
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include "footwear/FootMeasurement.h"
#include <cstdio>

using namespace clo3d;

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    // The skeleton provides Ankle and Foot joints per side and no toe joints (SMPL-24).
    CLO3D_CHECK(kSmplJointCount == 24);
    CLO3D_CHECK(kSmplParents[kLeftFoot] == kLeftAnkle && kSmplParents[kRightFoot] == kRightAnkle);
    for (int j = 0; j < kSmplJointCount; ++j) CLO3D_CHECK(kSmplParents[j] != kLeftFoot && kSmplParents[j] != kRightFoot);

    const FootMeasurements L = FootMeasurer::measure(body.renderMesh, body.rig, FootSide::Left);
    const FootMeasurements R = FootMeasurer::measure(body.renderMesh, body.rig, FootSide::Right);
    CLO3D_CHECK(L.valid && R.valid);
    for (const FootMeasurements* m : {&L, &R}) {
        std::printf("METRIC foot side=%s verts=%zu length_mm=%.1f max_width_mm=%.1f ball_width_mm=%.1f heel_width_mm=%.1f instep_h_mm=%.1f instep_girth_mm=%.1f "
                    "ankle_h_mm=%.1f ankle_circ_mm=%.1f ankle_circ_y_mm=%.1f calf_circ_mm=%.1f ground_y_mm=%.2f ball_z_mm=%.1f ankle_z_mm=%.1f axis=(%.3f,%.3f,%.3f)\n",
                    footSideName(m->side), m->footVertexCount, m->length * 1e3f, m->maxWidth * 1e3f, m->ballWidth * 1e3f, m->heelWidth * 1e3f, m->instepHeight * 1e3f,
                    m->instepGirth * 1e3f, m->ankleHeight * 1e3f, m->ankleCircumference * 1e3f, m->ankleCircumferenceY * 1e3f, m->calfCircumference * 1e3f, m->groundWorldY * 1e3f,
                    m->ballLocal.z * 1e3f, m->ankleLocal.z * 1e3f, m->frame.axisZ.x, m->frame.axisZ.y, m->frame.axisZ.z);
        // Frame: orthonormal and right-handed on both feet (not mirrored), no world-space constants.
        const FootFrame& f = m->frame;
        CLO3D_CHECK(std::abs(glm::dot(f.axisX, f.axisY)) < 1e-5f && std::abs(glm::dot(f.axisY, f.axisZ)) < 1e-5f && std::abs(glm::dot(f.axisX, f.axisZ)) < 1e-5f);
        CLO3D_CHECK(glm::dot(glm::cross(f.axisX, f.axisY), f.axisZ) > 0.999f);
        CLO3D_CHECK(f.axisZ.z > 0.95f);                         // the avatar faces +Z
        const Vec3 round = f.toLocal(f.toWorld(Vec3(0.03f, 0.05f, 0.1f)));
        CLO3D_CHECK(glm::length(round - Vec3(0.03f, 0.05f, 0.1f)) < 1e-5f);
        // Plausibility bands for an adult template: guards against gross measurement failures, not an accuracy claim.
        CLO3D_CHECK(m->length > 0.20f && m->length < 0.30f);
        CLO3D_CHECK(m->maxWidth > 0.07f && m->maxWidth < 0.12f);
        CLO3D_CHECK(m->ankleHeight > 0.04f && m->ankleHeight < 0.12f);
        CLO3D_CHECK(m->ankleCircumference > 0.15f && m->ankleCircumference < 0.35f);
        CLO3D_CHECK(m->calfCircumference > m->ankleCircumference);
        // The ball joint lies ahead of the ankle joint and inside the foot's length.
        CLO3D_CHECK(m->ballLocal.z > m->ankleLocal.z && m->ballLocal.z < m->length);
        for (const FootStation& s : m->stations) CLO3D_CHECK(s.valid && s.width() > 0.0f && s.topY >= s.bottomY);
    }
    // Left and right: side signs and medial direction. The medial edge of each foot faces the mid-plane.
    CLO3D_CHECK(L.frame.lateralSign() > 0.0f && R.frame.lateralSign() < 0.0f);
    CLO3D_CHECK(L.frame.origin.x > 0.0f && R.frame.origin.x < 0.0f);
    CLO3D_CHECK(L.frame.toWorld(L.toePostLocal).x < L.frame.toWorld(Vec3(L.stationAt(0.8f * L.length).centerX(), 0, 0.8f * L.length)).x);
    CLO3D_CHECK(R.frame.toWorld(R.toePostLocal).x > R.frame.toWorld(Vec3(R.stationAt(0.8f * R.length).centerX(), 0, 0.8f * R.length)).x);
    // Asymmetry of the template, reported (not assumed zero).
    std::printf("METRIC foot_asymmetry length_mm=%.2f max_width_mm=%.2f ankle_h_mm=%.2f ground_mm=%.2f\n", (L.length - R.length) * 1e3f,
                (L.maxWidth - R.maxWidth) * 1e3f, (L.ankleHeight - R.ankleHeight) * 1e3f, (L.groundWorldY - R.groundWorldY) * 1e3f);
    CLO3D_CHECK(std::abs(L.length - R.length) < 0.01f);

    // Repeatable.
    const FootMeasurements L2 = FootMeasurer::measure(body.renderMesh, body.rig, FootSide::Left);
    CLO3D_CHECK(L2.length == L.length && L2.maxWidth == L.maxWidth && L2.ankleCircumference == L.ankleCircumference);

    // What the foot joints do in the ZD_ECN clips (reported; decides the attachment design), and how far the bare foot
    // itself goes below the floor.
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    MotionController motion;
    motion.initialize(body.renderMesh, body.rig);
    GarmentMesh skinned = body.renderMesh;
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), body.rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        const int index = motion.addClip(std::move(loaded.clip));
        motion.holdClipPose(index);
        const float T = motion.clipDuration();
        float minY = 1e9f, maxBall = 0.0f, maxAnkle = 0.0f, firstMinY = 0.0f;
        int frames = 0;
        for (float t = 0.0f; t <= T; t += 1.0f / 30.0f, ++frames) {
            motion.seek(t);
            motion.deformMesh(body.renderMesh, skinned);
            const SkeletonPose pose = motion.currentPose();
            for (const FootMeasurements* m : {&L, &R}) {
                maxBall = std::max(maxBall, 2.0f * std::acos(std::min(1.0f, std::abs(glm::normalize(pose.local[m->footJoint]).w))));
                maxAnkle = std::max(maxAnkle, 2.0f * std::acos(std::min(1.0f, std::abs(glm::normalize(pose.local[m->ankleJoint]).w))));
            }
            float y = 1e9f;
            for (uint32_t i = 0; i < skinned.vertices.size(); ++i) {
                const int s = body.rig.vertexSegment[i];
                if (s == kLeftAnkle || s == kLeftFoot || s == kRightAnkle || s == kRightFoot) y = std::min(y, skinned.vertices[i].y);
            }
            if (frames == 0) firstMinY = y;
            minY = std::min(minY, y);
        }
        std::printf("METRIC clip_feet clip=%s duration_s=%.2f bare_foot_min_y_mm=%.1f first_frame_min_y_mm=%.1f max_ball_rotation_deg=%.1f max_ankle_rotation_deg=%.1f\n",
                    motion.clipName(index).c_str(), T, minY * 1e3f, firstMinY * 1e3f, glm::degrees(maxBall), glm::degrees(maxAnkle));
    }
    std::printf("test_foot_measurements OK\n");
    return 0;
}
