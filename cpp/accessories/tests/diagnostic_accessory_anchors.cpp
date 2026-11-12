// Diagnostic (not a CTest test): what the SMPL avatar actually provides for each accessory family. Prints joint positions,
// skin-weight composition, face / ear / head / neck / wrist / finger geometry and the joint rotation range of every ZD_ECN clip.
// The numbers feed ACCESSORIES_ARCHITECTURE.md ("Avatar anchor availability"); nothing here is a pass/fail check.
#include "accessories/AccessoryBodyMeasure.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "avatar/SkeletalPose.h"
#include "core/TestCheck.h"
#include <cstdio>

using namespace clo3d;

namespace {
float dominantWeight(const SkinInfluences& s, int joint) {
    float w = 0.0f;
    for (int k = 0; k < 4; ++k) if (s.joint[k] == joint) w += s.weight[k];
    return w;
}
void printJoint(const CharacterRig& rig, int j) {
    const Vec3 p = rig.restJoints[j];
    std::printf("  joint %-11s (%2d)  (% .4f, % .4f, % .4f)\n", kSmplJointNames[j], j, p.x, p.y, p.z);
}
float angleDeg(const glm::quat& q) { return glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(glm::normalize(q).w)))); }
}

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const GarmentMesh& m = body.renderMesh;
    const CharacterRig& rig = body.rig;
    std::printf("SMPL: %zu vertices, %zu triangles, pose correctives %s\n", m.vertices.size(), m.indices.size() / 3, rig.hasPoseCorrectives() ? "yes" : "no");
    std::printf("Joints:\n");
    for (int j : {kSpine3, kNeck, kHead, kLeftCollar, kRightCollar, kLeftShoulder, kLeftElbow, kRightElbow, kLeftWrist, kRightWrist, kLeftHand, kRightHand}) printJoint(rig, j);

    // ---- head ----
    Vec3 lo(1e9f), hi(-1e9f);
    size_t headCount = 0;
    float minHeadW = 1.0f;
    for (size_t i = 0; i < m.vertices.size(); ++i) {
        if (rig.vertexSegment[i] != kHead) continue;
        headCount++;
        lo = glm::min(lo, m.vertices[i]); hi = glm::max(hi, m.vertices[i]);
    }
    std::printf("\nHead segment: %zu vertices, x [% .4f, % .4f] y [% .4f, % .4f] z [% .4f, % .4f]\n", headCount, lo.x, hi.x, lo.y, hi.y, lo.z, hi.z);
    // Weight composition of head-segment vertices above the head joint + 2 cm (face, ears, cranium).
    for (size_t i = 0; i < m.vertices.size(); ++i)
        if (rig.vertexSegment[i] == kHead && m.vertices[i].y > rig.restJoints[kHead].y + 0.02f) minHeadW = std::min(minHeadW, dominantWeight(rig.skin[i], kHead));
    std::printf("  min Head-joint weight of head vertices >2 cm above the Head joint: %.4f\n", minHeadW);

    // Midline profile (|x| < 6 mm): front-most z per 5 mm of height.
    std::printf("\nFace midline profile (head segment, |x|<6mm), y : front z\n");
    for (float y = hi.y; y >= rig.restJoints[kHead].y - 0.02f; y -= 0.005f) {
        float z = -1e9f;
        for (size_t i = 0; i < m.vertices.size(); ++i) {
            const Vec3& p = m.vertices[i];
            if ((rig.vertexSegment[i] == kHead || rig.vertexSegment[i] == kNeck) && std::abs(p.x) < 0.006f && std::abs(p.y - y) < 0.0025f) z = std::max(z, p.z);
        }
        if (z > -1e8f) std::printf("  y=%.4f  z=% .4f\n", y, z);
    }
    // Lateral profile (left side): max x per 5 mm, and the z at which it occurs; plus max x restricted to the back half (ear region).
    std::printf("\nLeft lateral profile, y : max x (at z) | max x for z in [-0.06, 0.02]\n");
    for (float y = hi.y; y >= rig.restJoints[kHead].y - 0.03f; y -= 0.005f) {
        float x = -1e9f, xz = 0.0f, xe = -1e9f;
        for (size_t i = 0; i < m.vertices.size(); ++i) {
            const Vec3& p = m.vertices[i];
            if (rig.vertexSegment[i] != kHead || std::abs(p.y - y) >= 0.0025f || p.x <= 0.0f) continue;
            if (p.x > x) { x = p.x; xz = p.z; }
            if (p.z > -0.06f && p.z < 0.02f) xe = std::max(xe, p.x);
        }
        if (x > -1e8f) std::printf("  y=%.4f  x=%.4f (z=% .4f) | %.4f\n", y, x, xz, xe);
    }
    // Symmetry of the template: mirrored nearest vertex distance over the head.
    {
        float worst = 0.0f, mean = 0.0f; size_t n = 0;
        for (size_t i = 0; i < m.vertices.size(); ++i) {
            if (rig.vertexSegment[i] != kHead) continue;
            const Vec3 q(-m.vertices[i].x, m.vertices[i].y, m.vertices[i].z);
            float best = 1e9f;
            for (size_t k = 0; k < m.vertices.size(); ++k) if (rig.vertexSegment[k] == kHead) best = std::min(best, glm::length(m.vertices[k] - q));
            worst = std::max(worst, best); mean += best; n++;
        }
        std::printf("\nHead left/right mirror mismatch: mean %.2f mm, max %.2f mm\n", 1e3f * mean / n, 1e3f * worst);
    }
    // Horizontal head sections: hull perimeter (head circumference candidates).
    std::printf("\nHorizontal head sections (head segment triangles), y : loops, hull perimeter, path length, x/z extent\n");
    const std::vector<char> headMask = segmentTriangleMask(m, rig, {kHead});
    for (float y = hi.y - 0.01f; y >= rig.restJoints[kHead].y; y -= 0.01f) {
        const PlaneSection s = sectionSurface(m.vertices, m.indices, Vec3(0.0f, y, rig.restJoints[kHead].z), Vec3(0, 1, 0), 0.3f, headMask);
        for (const SectionLoop& L : s.loops) {
            if (L.points.size() < 8) continue;
            Vec3 a(1e9f), b(-1e9f);
            for (const Vec3& p : L.points) { a = glm::min(a, p); b = glm::max(b, p); }
            std::printf("  y=%.3f  pts=%3zu closed=%d hull=%.4f path=%.4f  x[% .3f,% .3f] z[% .3f,% .3f]\n", y, L.points.size(), L.closed, L.hullPerimeter, L.pathLength, a.x, b.x, a.z, b.z);
        }
    }

    // ---- neck ----
    std::printf("\nNeck sections (neck+head+spine3+collar triangles), horizontal planes:\n");
    const std::vector<char> neckMask = segmentTriangleMask(m, rig, {kNeck, kHead, kSpine3, kLeftCollar, kRightCollar});
    for (float dy = 0.06f; dy >= -0.05f; dy -= 0.01f) {
        const float y = rig.restJoints[kNeck].y + dy;
        const PlaneSection s = sectionSurface(m.vertices, m.indices, Vec3(0.0f, y, rig.restJoints[kNeck].z), Vec3(0, 1, 0), 0.12f, neckMask);
        for (const SectionLoop& L : s.loops) {
            if (L.points.size() < 8) continue;
            Vec3 a(1e9f), b(-1e9f);
            for (const Vec3& p : L.points) { a = glm::min(a, p); b = glm::max(b, p); }
            std::printf("  neck%+.2f y=%.3f closed=%d hull=%.4f x[% .3f,% .3f] z[% .3f,% .3f]\n", dy, y, L.closed, L.hullPerimeter, a.x, b.x, a.z, b.z);
        }
    }
    std::printf("Front chest midline (|x|<6mm, torso), y : z\n");
    for (float y = rig.restJoints[kNeck].y; y >= rig.restJoints[kNeck].y - 0.30f; y -= 0.02f) {
        float z = -1e9f;
        for (size_t i = 0; i < m.vertices.size(); ++i) {
            const Vec3& p = m.vertices[i];
            const int s = rig.vertexSegment[i];
            if ((s == kSpine3 || s == kSpine2 || s == kNeck || s == kLeftCollar || s == kRightCollar) && std::abs(p.x) < 0.006f && std::abs(p.y - y) < 0.006f) z = std::max(z, p.z);
        }
        std::printf("  y=%.3f  z=% .4f\n", y, z);
    }

    // ---- wrists ----
    for (int side = 0; side < 2; ++side) {
        const int elbow = side == 0 ? kLeftElbow : kRightElbow, wrist = side == 0 ? kLeftWrist : kRightWrist, hand = side == 0 ? kLeftHand : kRightHand;
        const Vec3 axis = glm::normalize(rig.restJoints[wrist] - rig.restJoints[elbow]);
        std::printf("\n%s forearm axis (% .3f, % .3f, % .3f), elbow-wrist %.4f m, wrist-hand %.4f m\n", side == 0 ? "Left" : "Right", axis.x, axis.y, axis.z,
                    glm::length(rig.restJoints[wrist] - rig.restJoints[elbow]), glm::length(rig.restJoints[hand] - rig.restJoints[wrist]));
        const std::vector<char> armMask = segmentTriangleMask(m, rig, {elbow, wrist});
        for (float d = -0.06f; d <= 0.0301f; d += 0.01f) {
            const Vec3 o = rig.restJoints[wrist] + axis * d;
            const PlaneSection s = sectionSurface(m.vertices, m.indices, o, axis, 0.08f, armMask);
            const SectionLoop* L = nearestLoop(s, o);
            if (!L) continue;
            // Weight composition at the section: mean elbow / wrist / hand weights of nearby vertices.
            float we = 0, ww = 0, wh = 0; int n = 0;
            for (size_t i = 0; i < m.vertices.size(); ++i) {
                if (std::abs(glm::dot(m.vertices[i] - o, axis)) > 0.004f || glm::length(m.vertices[i] - o) > 0.06f) continue;
                we += dominantWeight(rig.skin[i], elbow); ww += dominantWeight(rig.skin[i], wrist); wh += dominantWeight(rig.skin[i], hand); n++;
            }
            std::printf("  wrist%+.2f loops=%zu closed=%d hull=%.4f path=%.4f r[%.4f, %.4f] off-axis %.4f  w(elbow,wrist,hand)=(%.2f, %.2f, %.2f) n=%d\n", d, s.loops.size(), L->closed,
                        L->hullPerimeter, L->pathLength, L->minRadius, L->maxRadius, glm::length((L->centroid - o) - axis * glm::dot(L->centroid - o, axis)),
                        n ? we / n : 0.f, n ? ww / n : 0.f, n ? wh / n : 0.f, n);
        }
    }

    // ---- hand / fingers (left) ----
    {
        const Vec3 axis = glm::normalize(rig.restJoints[kLeftHand] - rig.restJoints[kLeftWrist]);
        std::printf("\nLeft hand axis (% .3f, % .3f, % .3f). Sections perpendicular to it, distance beyond the L_Hand joint:\n", axis.x, axis.y, axis.z);
        const std::vector<char> handMask = segmentTriangleMask(m, rig, {kLeftHand, kLeftWrist});
        float xmax = -1e9f;
        for (size_t i = 0; i < m.vertices.size(); ++i) if (rig.vertexSegment[i] == kLeftHand) xmax = std::max(xmax, glm::dot(m.vertices[i] - rig.restJoints[kLeftHand], axis));
        std::printf("  hand tip at %.4f m beyond the L_Hand joint\n", xmax);
        for (float d = -0.01f; d <= xmax; d += 0.005f) {
            const Vec3 o = rig.restJoints[kLeftHand] + axis * d;
            const PlaneSection s = sectionSurface(m.vertices, m.indices, o, axis, 0.12f, handMask);
            std::printf("  d=%+.3f loops=%zu :", d, s.loops.size());
            std::vector<const SectionLoop*> ls;
            for (const SectionLoop& L : s.loops) if (L.points.size() >= 4) ls.push_back(&L);
            std::sort(ls.begin(), ls.end(), [](auto a, auto b) { return a->centroid.z > b->centroid.z; });
            for (const SectionLoop* L : ls) std::printf("  [z=% .3f y=% .3f hull=%.4f path=%.4f c=%d]", L->centroid.z, L->centroid.y, L->hullPerimeter, L->pathLength, L->closed);
            std::printf("\n");
        }
        // Skin weights of finger vertices (beyond 3 cm past the hand joint).
        std::map<int, float> w; int n = 0;
        for (size_t i = 0; i < m.vertices.size(); ++i) {
            if (glm::dot(m.vertices[i] - rig.restJoints[kLeftHand], axis) < 0.03f || rig.vertexSegment[i] != kLeftHand) continue;
            for (int k = 0; k < 4; ++k) w[rig.skin[i].joint[k]] += rig.skin[i].weight[k];
            n++;
        }
        std::printf("  finger vertices (>3 cm past L_Hand): %d; mean weight per joint:", n);
        for (auto& [j, x] : w) if (x / n > 1e-3f) std::printf(" %s=%.3f", kSmplJointNames[j], x / n);
        std::printf("\n");
    }

    // ---- motion ranges ----
    std::printf("\nClip joint rotation range (max local rotation angle, deg) and head-joint world travel:\n");
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    std::printf("  %-14s %6s %6s %6s %6s %6s %6s %6s\n", "clip", "Neck", "Head", "LWrist", "RWrist", "LHand", "RHand", "frames");
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        std::array<float, kSmplJointCount> mx{};
        for (int f = 0; f < loaded.frames; ++f) {
            const SkeletonPose p = samplePose(loaded.clip.clip, static_cast<float>(f) / loaded.fps);
            for (int j = 0; j < kSmplJointCount; ++j) mx[j] = std::max(mx[j], angleDeg(p.local[j]));
        }
        std::printf("  %-14s %6.1f %6.1f %6.1f %6.1f %6.1f %6.1f %6d\n", loaded.clip.name.c_str(), mx[kNeck], mx[kHead], mx[kLeftWrist], mx[kRightWrist], mx[kLeftHand], mx[kRightHand], loaded.frames);
    }
    return 0;
}
