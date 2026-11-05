#pragma once
// BVH (Biovision hierarchy) motion import and retargeting onto the SMPL-24 CharacterRig.
//
// Parsing: HIERARCHY (ROOT/JOINT/End Site, OFFSET, CHANNELS) and MOTION (Frames, Frame Time, one row per frame).
// Rotation channels are applied in the order listed (intrinsic), i.e. R = R(c0) * R(c1) * R(c2), the standard BVH
// convention. Units are converted with `unitScale` (BVH files are commonly in centimetres -> 0.01).
//
// Retargeting (no dependency on the source skeleton matching SMPL):
//   1. BVH joints are mapped to SMPL joints by name (common Mixamo/CMU/SMPL aliases, case-insensitive).
//   2. Source global rotations G_src(j, t) are computed by forward kinematics over the FULL source hierarchy, so
//      unmapped intermediate joints (extra spine/neck segments) still contribute.
//   3. Rest-pose alignment: for each mapped joint with a mapped child, A_j rotates the target rest bone direction
//      onto the source rest bone direction; G_tgt(j, t) = G_src(j, t) * A_j. This absorbs differences such as an
//      A-pose source against the T-pose target (bone twist is not corrected).
//   4. Target locals: L(j) = inverse(G_tgt(parent)) * G_tgt(j). Root translation is scaled by the hip-height ratio
//      and expressed relative to the first frame (vertical motion is kept, horizontal drift is kept as root offset).
// Joints without a source counterpart keep the bind rotation.
#include "ProceduralClips.h"
#include <cctype>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace clo3d {

struct BvhJoint {
    std::string name;
    int parent = -1;
    Vec3 offset{0.0f};                 // metres
    std::vector<std::string> channels; // e.g. Xposition Yposition Zposition Zrotation Xrotation Yrotation
    int channelOffset = 0;             // index of this joint's first channel in a frame row
    bool endSite = false;
};

struct BvhMotion {
    std::vector<BvhJoint> joints;
    int channelCount = 0;
    int frameCount = 0;
    float frameTime = 1.0f / 30.0f;
    float unitScale = 1.0f;            // file units -> metres (applied to offsets and position channels)
    std::vector<std::vector<float>> frames;  // raw channel values (positions in file units, rotations in degrees)
};

struct BvhImportResult {
    bool ok = false;
    std::string error;
    BvhMotion motion;
    NamedClip clip;
    std::array<int, kSmplJointCount> sourceJointForTarget{};  // -1: unmapped
    int mappedJoints = 0;
};

namespace bvh_detail {

inline std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline int smplJointForBvhName(const std::string& rawName) {
    std::string n = lower(rawName);
    const size_t colon = n.find(':');                 // strip namespaces such as "mixamorig:"
    if (colon != std::string::npos) n = n.substr(colon + 1);
    static const std::vector<std::pair<std::vector<std::string>, int>> table = {
        {{"hips", "hip", "pelvis", "root"}, kPelvis},
        {{"leftupleg", "lefthip", "lthigh", "l_hip", "leftthigh"}, kLeftHip},
        {{"rightupleg", "righthip", "rthigh", "r_hip", "rightthigh"}, kRightHip},
        {{"spine", "spine1_smpl", "abdomen", "lowerback"}, kSpine1},
        {{"leftleg", "leftknee", "lshin", "l_knee", "leftshin"}, kLeftKnee},
        {{"rightleg", "rightknee", "rshin", "r_knee", "rightshin"}, kRightKnee},
        {{"spine1", "spine2_smpl", "chest"}, kSpine2},
        {{"leftfoot", "leftankle", "lfoot", "l_ankle"}, kLeftAnkle},
        {{"rightfoot", "rightankle", "rfoot", "r_ankle"}, kRightAnkle},
        {{"spine2", "spine3", "chest2", "upperchest"}, kSpine3},
        {{"lefttoebase", "lefttoe", "ltoe", "l_foot"}, kLeftFoot},
        {{"righttoebase", "righttoe", "rtoe", "r_foot"}, kRightFoot},
        {{"neck", "neck1"}, kNeck},
        {{"leftshoulder", "leftcollar", "lcollar", "l_collar"}, kLeftCollar},
        {{"rightshoulder", "rightcollar", "rcollar", "r_collar"}, kRightCollar},
        {{"head"}, kHead},
        {{"leftarm", "leftuparm", "lshldr", "l_shoulder", "leftupperarm"}, kLeftShoulder},
        {{"rightarm", "rightuparm", "rshldr", "r_shoulder", "rightupperarm"}, kRightShoulder},
        {{"leftforearm", "leftelbow", "lforearm", "l_elbow", "leftlowarm"}, kLeftElbow},
        {{"rightforearm", "rightelbow", "rforearm", "r_elbow", "rightlowarm"}, kRightElbow},
        {{"lefthand", "leftwrist", "lhand", "l_wrist"}, kLeftWrist},
        {{"righthand", "rightwrist", "rhand", "r_wrist"}, kRightWrist},
    };
    for (const auto& [names, joint] : table)
        for (const auto& alias : names) if (n == alias) return joint;
    return -1;
}

inline glm::quat rotationBetween(Vec3 from, Vec3 to) {
    const float lf = glm::length(from), lt = glm::length(to);
    if (lf < 1e-8f || lt < 1e-8f) return glm::quat(1, 0, 0, 0);
    from /= lf; to /= lt;
    const float d = glm::dot(from, to);
    if (d > 0.999999f) return glm::quat(1, 0, 0, 0);
    if (d < -0.999999f) {
        Vec3 axis = glm::cross(Vec3(1, 0, 0), from);
        if (glm::length(axis) < 1e-4f) axis = glm::cross(Vec3(0, 1, 0), from);
        return glm::angleAxis(3.14159265f, glm::normalize(axis));
    }
    const Vec3 axis = glm::cross(from, to);
    return glm::normalize(glm::quat(1.0f + d, axis.x, axis.y, axis.z));
}

} // namespace bvh_detail

class BvhImporter {
public:
    static BvhImportResult parse(const std::string& text, float unitScale) {
        BvhImportResult R;
        auto fail = [&](const std::string& m) { R.ok = false; R.error = m; return R; };
        if (!(unitScale > 0.0f)) return fail("unitScale must be > 0");
        std::istringstream in(text);
        std::string tok;
        if (!(in >> tok) || tok != "HIERARCHY") return fail("missing HIERARCHY");
        std::vector<int> stack;
        int pendingParent = -1;
        BvhMotion& M = R.motion;
        M.unitScale = unitScale;
        while (in >> tok) {
            if (tok == "ROOT" || tok == "JOINT") {
                BvhJoint j; in >> j.name; j.parent = pendingParent;
                M.joints.push_back(j);
                pendingParent = static_cast<int>(M.joints.size()) - 1;
            } else if (tok == "End") {
                std::string site; in >> site;
                BvhJoint j; j.name = M.joints.empty() ? "End" : M.joints[pendingParent].name + "_End";
                j.parent = pendingParent; j.endSite = true;
                M.joints.push_back(j);
                pendingParent = static_cast<int>(M.joints.size()) - 1;
            } else if (tok == "{") {
                stack.push_back(pendingParent);
            } else if (tok == "}") {
                if (stack.empty()) return fail("unbalanced braces");
                stack.pop_back();
                // After closing a joint block the next sibling's parent is the enclosing joint.
                pendingParent = stack.empty() ? -1 : stack.back();
            } else if (tok == "OFFSET") {
                if (M.joints.empty()) return fail("OFFSET outside a joint");
                float x, y, z; if (!(in >> x >> y >> z)) return fail("bad OFFSET");
                M.joints[pendingParent].offset = Vec3(x, y, z) * unitScale;
            } else if (tok == "CHANNELS") {
                int n = 0; if (!(in >> n) || n < 0 || n > 6) return fail("bad CHANNELS count");
                auto& j = M.joints[pendingParent];
                j.channelOffset = M.channelCount;
                for (int k = 0; k < n; ++k) { std::string c; in >> c; j.channels.push_back(c); }
                M.channelCount += n;
            } else if (tok == "MOTION") {
                break;
            } else {
                return fail("unexpected token '" + tok + "' in HIERARCHY");
            }
        }
        if (M.joints.empty()) return fail("no joints");
        if (!stack.empty()) return fail("unterminated joint block");
        std::string w1, w2;
        if (!(in >> w1 >> M.frameCount) || w1 != "Frames:" || M.frameCount <= 0) return fail("bad Frames line");
        if (!(in >> w1 >> w2 >> M.frameTime) || w1 != "Frame" || w2 != "Time:" || !(M.frameTime > 0.0f)) return fail("bad Frame Time line");
        M.frames.assign(M.frameCount, std::vector<float>(M.channelCount, 0.0f));
        for (int f = 0; f < M.frameCount; ++f)
            for (int c = 0; c < M.channelCount; ++c)
                if (!(in >> M.frames[f][c])) return fail("motion data truncated at frame " + std::to_string(f));
        R.ok = true;
        return R;
    }

    static BvhImportResult loadFile(const std::string& path, float unitScale) {
        std::ifstream f(path, std::ios::binary);
        if (!f) { BvhImportResult r; r.error = "cannot open BVH file: " + path; return r; }
        std::stringstream ss; ss << f.rdbuf();
        return parse(ss.str(), unitScale);
    }

    // Parses and retargets onto `rig`, producing a keyframed clip named `clipName`.
    static BvhImportResult importForRig(const std::string& text, float unitScale, const CharacterRig& rig,
                                        const std::string& clipName) {
        BvhImportResult R = parse(text, unitScale);
        if (!R.ok) return R;
        retarget(R, rig, clipName);
        return R;
    }

    static void retarget(BvhImportResult& R, const CharacterRig& rig, const std::string& clipName) {
        const BvhMotion& M = R.motion;
        const size_t nj = M.joints.size();
        R.sourceJointForTarget.fill(-1);
        for (size_t j = 0; j < nj; ++j) {
            if (M.joints[j].endSite) continue;
            const int t = bvh_detail::smplJointForBvhName(M.joints[j].name);
            if (t >= 0 && R.sourceJointForTarget[t] < 0) R.sourceJointForTarget[t] = static_cast<int>(j);
        }
        R.mappedJoints = 0;
        for (int t = 0; t < kSmplJointCount; ++t) if (R.sourceJointForTarget[t] >= 0) R.mappedJoints++;
        if (R.sourceJointForTarget[kPelvis] < 0) { R.ok = false; R.error = "no root/hips joint could be mapped"; return; }

        // Source rest positions (global) from offsets.
        std::vector<Vec3> srcRest(nj);
        for (size_t j = 0; j < nj; ++j) srcRest[j] = (M.joints[j].parent < 0 ? Vec3(0.0f) : srcRest[M.joints[j].parent]) + M.joints[j].offset;

        // Rest alignment per mapped target joint, using the first mapped child joint as bone direction.
        std::array<glm::quat, kSmplJointCount> align;
        align.fill(glm::quat(1, 0, 0, 0));
        for (int t = 0; t < kSmplJointCount; ++t) {
            const int s = R.sourceJointForTarget[t];
            if (s < 0 || t == kPelvis) continue;
            for (int c = 0; c < kSmplJointCount; ++c) {
                if (kSmplParents[c] != t || R.sourceJointForTarget[c] < 0) continue;
                const Vec3 tgtBone = rig.restJoints[c] - rig.restJoints[t];
                const Vec3 srcBone = srcRest[R.sourceJointForTarget[c]] - srcRest[s];
                align[t] = bvh_detail::rotationBetween(tgtBone, srcBone);
                break;
            }
        }

        const int rootSrc = R.sourceJointForTarget[kPelvis];
        const float srcHip = std::max(srcRest[rootSrc].y - minFootHeight(srcRest), 1e-3f);
        const float tgtHip = std::max(rig.restJoints[kPelvis].y - std::min(rig.restJoints[kLeftAnkle].y, rig.restJoints[kRightAnkle].y), 1e-3f);
        const float rootScale = tgtHip / srcHip;

        const float duration = M.frameTime * static_cast<float>(std::max(1, M.frameCount - 1));
        AnimationClip clip(duration);
        std::vector<glm::quat> global(nj);
        Vec3 rootStart(0.0f);
        for (int f = 0; f < M.frameCount; ++f) {
            Vec3 rootPos = srcRest[0];
            for (size_t j = 0; j < nj; ++j) {
                const BvhJoint& bj = M.joints[j];
                glm::quat local(1, 0, 0, 0);
                Vec3 translation = bj.offset;
                bool hasPosition = false;
                for (size_t c = 0; c < bj.channels.size(); ++c) {
                    const float v = M.frames[f][bj.channelOffset + static_cast<int>(c)];
                    const std::string& ch = bj.channels[c];
                    if (ch == "Xrotation") local = local * rotX(glm::radians(v));
                    else if (ch == "Yrotation") local = local * rotY(glm::radians(v));
                    else if (ch == "Zrotation") local = local * rotZ(glm::radians(v));
                    else if (ch == "Xposition") { translation.x = v * M.unitScale; hasPosition = true; }
                    else if (ch == "Yposition") { translation.y = v * M.unitScale; hasPosition = true; }
                    else if (ch == "Zposition") { translation.z = v * M.unitScale; hasPosition = true; }
                }
                global[j] = bj.parent < 0 ? local : global[bj.parent] * local;
                if (static_cast<int>(j) == rootSrc && hasPosition) rootPos = translation;
            }
            if (f == 0) rootStart = rootPos;
            const float t = M.frameTime * static_cast<float>(f);
            std::array<glm::quat, kSmplJointCount> tgtGlobal;
            for (int tj = 0; tj < kSmplJointCount; ++tj) {
                const int s = R.sourceJointForTarget[tj];
                if (s >= 0) tgtGlobal[tj] = global[s] * align[tj];
                else tgtGlobal[tj] = kSmplParents[tj] < 0 ? glm::quat(1, 0, 0, 0) : tgtGlobal[kSmplParents[tj]];
            }
            for (int tj = 0; tj < kSmplJointCount; ++tj) {
                AnimationTransform key;
                const int p = kSmplParents[tj];
                key.rotation = glm::normalize(p < 0 ? tgtGlobal[tj] : glm::inverse(tgtGlobal[p]) * tgtGlobal[tj]);
                if (tj == kPelvis) {
                    const Vec3 delta = (rootPos - rootStart) * rootScale;
                    key.translation = Vec3(delta.x, delta.y, delta.z);
                }
                clip.channel(static_cast<size_t>(tj)).addKeyframe(t, key);
            }
        }
        R.clip = NamedClip{clipName, std::move(clip), true};
    }

private:
    static float minFootHeight(const std::vector<Vec3>& rest) {
        float lo = std::numeric_limits<float>::max();
        for (const Vec3& p : rest) lo = std::min(lo, p.y);
        return lo;
    }
};

} // namespace clo3d
