// Ground-contact diagnostic (not a CTest test): where the sole goes below its ground plane, and why. For every product and clip it finds the
// frame with the largest ground excess and reports which vertex did it, in the foot's bind frame, with the foot's orientation at that frame.
// Usage: diagnostic_footwear_ground [kind] [clip]
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include "footwear/FootwearCollision.h"
#include <cstdio>
#include <string>

using namespace clo3d;

int main(int argc, char** argv) {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    const std::string onlyKind = argc > 1 ? argv[1] : "", onlyClip = argc > 2 ? argv[2] : "";
    std::vector<NamedClip> clips;
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), body.rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        if (onlyClip.empty() || loaded.clip.name == onlyClip) clips.push_back(std::move(loaded.clip));
    }
    for (int k = 1; k < kFootwearKindCount; ++k) {
        const FootwearKind kind = static_cast<FootwearKind>(k);
        if (!onlyKind.empty() && onlyKind != footwearKindKey(kind)) continue;
        FootwearAssembly a = FootwearFactory::build(FootwearDefinition::make(kind), body.renderMesh, body.rig);
        CLO3D_CHECK(a.ok);
        const float thickness = a.foot(FootSide::Left).measurements.groundWorldY - a.groundY;
        for (const NamedClip& clip : clips) {
            MotionController motion;
            motion.initialize(body.renderMesh, body.rig);
            GarmentMesh skinned = body.renderMesh;
            const int index = motion.addClip(clip);
            motion.setCrossfadeSeconds(0.5f);
            motion.setClipIndex(index);
            motion.setPlaying(true);
            const float dt = 1.0f / 60.0f;
            const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
            float worst = -1e9f;
            std::string line;
            for (int f = 0; f < frames; ++f) {
                motion.advance(dt);
                motion.deformMesh(body.renderMesh, skinned);
                const PoseEvaluation& eval = motion.evaluation();
                a.pose(eval, motion.currentPose(), body.rig);
                float bare = 1e9f, sole = 1e9f;
                FootSide soleSide = FootSide::Left;
                Vec3 soleLocal(0.0f);
                for (FootSide s : kFootSides) {
                    const FootwearFootBuild& fb = a.foot(s);
                    for (uint32_t v : FootMeasurer::footVertexIndices(body.rig, fb.measurements)) bare = std::min(bare, skinned.vertices[v].y);
                    for (const FootwearPart& p : fb.parts) {
                        if (!footwearRegionIsSole(p.region)) continue;
                        for (size_t i = 0; i < p.posed.vertices.size(); ++i)
                            if (p.posed.vertices[i].y < sole) { sole = p.posed.vertices[i].y; soleSide = s; soleLocal = fb.measurements.frame.toLocal(p.bind.vertices[i]); }
                    }
                }
                const float solePen = std::max(0.0f, a.groundY - sole), barePen = std::max(0.0f, -bare);
                const float excess = solePen - barePen;
                if (excess > worst) {
                    worst = excess;
                    const FootMeasurements& m = a.foot(soleSide).measurements;
                    // Orientation of the rear of the foot: how far its longitudinal and transverse axes leave the horizontal.
                    const glm::mat3 R(eval.global[m.ankleJoint]);
                    const Vec3 z = R * m.frame.axisZ, x = R * m.frame.axisX;
                    const float pitch = glm::degrees(std::asin(std::clamp(z.y, -1.0f, 1.0f))), roll = glm::degrees(std::asin(std::clamp(x.y, -1.0f, 1.0f)));
                    const float along = soleLocal.z < 0.5f * m.length ? -soleLocal.z : soleLocal.z - m.length;      // beyond the foot's end (+)
                    char buf[320];
                    std::snprintf(buf, sizeof buf, "t=%.2f side=%s sole_vertex_local=(%.1f %.1f %.1f)mm beyond_foot_end_mm=%.1f pitch_deg=%.1f roll_deg=%.1f sole_pen_mm=%.2f bare_pen_mm=%.2f",
                                  (f + 1) * dt, footSideName(soleSide), soleLocal.x * 1e3f, soleLocal.y * 1e3f, soleLocal.z * 1e3f, along * 1e3f, pitch, roll, solePen * 1e3f, barePen * 1e3f);
                    line = buf;
                }
            }
            std::printf("GROUND kind=%s thickness_mm=%.1f clip=\"%s\" excess_mm=%.2f %s\n", footwearKindKey(kind), thickness * 1e3f, clip.name.c_str(), worst * 1e3f, line.c_str());
            std::fflush(stdout);
        }
    }
    return 0;
}
