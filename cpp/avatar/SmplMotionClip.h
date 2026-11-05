#pragma once
// Loads SMPL pose clips exported from the ZD_ECN motion generator (tools/export_zdecn_motions.py, format documented
// there) into keyframed AnimationClips for MotionController.
//
// The file holds ZD_ECN's converter output: per-frame SMPL local axis-angle rotations, with joint 0 expressed in
// ZD_ECN's right-handed Z-up world (heading 0 faces -Y), and the pelvis position in that world (feet on z = 0).
// The posed body there is   x_world = root + L0 * (v - J0)   (plus the child rotations). The ZD_ECN renderer then
// applies a fixed Z-up -> Y-up display rotation D = Rx(-90 deg): (x, y, z) -> (x, z, -y). In this engine the FK
// root is  J0' + rootOffset + R0 * (v' - J0')  with v' - J0' = v - J0 (SMPL template lifted to the floor), so
//     R0 = D * L0,   rootOffset = D * root - J0',   other joints unchanged (SMPL body frame == engine frame).
// With inPlace the horizontal root travel is removed (the pelvis keeps its rest x/z), which keeps the character
// under the camera and the cloth demo in frame; turning, bouncing and vertical motion are preserved.
#include "ProceduralClips.h"
#include <cstdio>
#include <cstring>
#include <string>

namespace clo3d {

struct SmplMotionLoadResult {
    bool ok = false;
    std::string error;
    NamedClip clip;
    int frames = 0;
    float fps = 0.0f;
};

class SmplMotionClip {
public:
    // Clip file names listed in <dir>/index.txt (one per line, written by the exporter). Empty if absent.
    static std::vector<std::string> listClips(const std::string& dir) {
        std::vector<std::string> names;
        std::FILE* f = std::fopen((dir + "/index.txt").c_str(), "rb");
        if (!f) return names;
        char line[512];
        while (std::fgets(line, sizeof(line), f)) {
            std::string s(line);
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
            if (!s.empty()) names.push_back(s);
        }
        std::fclose(f);
        return names;
    }

    // "zdecn_dance_step.smplmotion" -> "Dance step"
    static std::string displayName(std::string file) {
        const size_t dot = file.rfind('.');
        if (dot != std::string::npos) file = file.substr(0, dot);
        if (file.rfind("zdecn_", 0) == 0) file = file.substr(6);
        for (char& c : file) if (c == '_') c = ' ';
        if (!file.empty() && file[0] >= 'a' && file[0] <= 'z') file[0] = static_cast<char>(file[0] - 'a' + 'A');
        return file;
    }

    static glm::quat axisAngleToQuat(const float* aa) {
        const Vec3 v(aa[0], aa[1], aa[2]);
        const float angle = glm::length(v);
        if (angle < 1e-10f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        return glm::angleAxis(angle, v / angle);
    }

    static SmplMotionLoadResult load(const std::string& path, const std::string& name,
                                     const std::array<Vec3, kSmplJointCount>& restJoints, bool inPlace = true) {
        SmplMotionLoadResult r;
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) { r.error = "cannot open " + path; return r; }
        char magic[8];
        int32_t n = 0;
        float fps = 0.0f;
        const bool header = std::fread(magic, 1, 8, f) == 8 && std::memcmp(magic, "SMPLMOT1", 8) == 0 &&
                            std::fread(&n, 4, 1, f) == 1 && std::fread(&fps, 4, 1, f) == 1;
        if (!header || n < 2 || n > 100000 || !(fps > 0.0f)) { std::fclose(f); r.error = path + ": bad header"; return r; }
        std::vector<float> aa(static_cast<size_t>(n) * 72), root(static_cast<size_t>(n) * 3);
        const bool body = std::fread(aa.data(), 4, aa.size(), f) == aa.size() && std::fread(root.data(), 4, root.size(), f) == root.size();
        std::fclose(f);
        if (!body) { r.error = path + ": truncated"; return r; }

        const glm::quat display = glm::angleAxis(-glm::half_pi<float>(), Vec3(1.0f, 0.0f, 0.0f));
        AnimationClip clip(static_cast<float>(n - 1) / fps);
        for (int i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / fps;
            const float* frame = &aa[static_cast<size_t>(i) * 72];
            const Vec3 pelvisZUp(root[3 * i], root[3 * i + 1], root[3 * i + 2]);
            Vec3 pelvis = display * pelvisZUp;
            if (inPlace) { pelvis.x = restJoints[kPelvis].x; pelvis.z = restJoints[kPelvis].z; }
            for (int j = 0; j < kSmplJointCount; ++j) {
                AnimationTransform key;
                const glm::quat q = axisAngleToQuat(frame + 3 * j);
                key.rotation = j == kPelvis ? glm::normalize(display * q) : q;
                if (j == kPelvis) key.translation = pelvis - restJoints[kPelvis];
                clip.channel(static_cast<size_t>(j)).addKeyframe(t, key);
            }
        }
        r.clip = NamedClip{name, std::move(clip), true};
        r.frames = n;
        r.fps = fps;
        r.ok = true;
        return r;
    }
};

} // namespace clo3d
