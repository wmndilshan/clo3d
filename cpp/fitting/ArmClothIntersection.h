#pragma once
// Arm-cloth intersection measure (SCHOOL_UNIFORM_ARM_SKIRT_COLLISION.md).
//
// Definition: a pair (arm surface triangle, cloth triangle) intersects if the two triangles share a point in world space,
// tested exactly (geometry/TriangleIntersection.h). There is no distance threshold, so a cloth resting on the arm at any
// positive gap does not count, and a thin limb passing between cloth vertices does.
//
// Reference surface: the triangles of the SMPL arm segments in the cloth collision proxy, at the end-of-frame pose. Regions
// are the segments: upper arm, forearm, hand. SMPL has one segment per hand; its fingers are not separately identified.
// Depth: for the cloth vertices of intersecting triangles, the largest distance inside the arm surface (nearest arm
// surface point, sign from interpolated normals). A cloth triangle can cross a thin finger with every vertex outside it,
// which gives an intersection with depth 0.
// Buried: arm triangles the overlap mask reports as inside the torso cannot be seen, so they are counted separately.
//
// Known failure modes: the cloth is taken as its triangles, with no thickness. Arm surface that self-intersects is not
// treated specially. The measure is per frame; nothing is swept between frames.
#include "../avatar/CharacterRig.h"
#include "../geometry/TriangleIntersection.h"
#include "../scene/DeformableBodyCollider.h"
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace clo3d {

enum ArmRegion { kArmRegionUpper = 0, kArmRegionFore = 1, kArmRegionHand = 2, kArmRegionCount = 3 };

inline int armRegionOfSegment(int s) {
    switch (s) {
        case kLeftShoulder: case kRightShoulder: return kArmRegionUpper;
        case kLeftElbow: case kRightElbow: return kArmRegionFore;
        case kLeftWrist: case kRightWrist: case kLeftHand: case kRightHand: return kArmRegionHand;
        default: return -1;
    }
}

struct ArmClothIntersection {
    size_t pairs = 0, visiblePairs = 0;          // intersecting triangle pairs; visible = the arm triangle is not buried
    size_t armTriangles = 0, clothTriangles = 0; // distinct triangles taking part (visible pairs only)
    size_t clothVerticesInside = 0;              // distinct cloth vertices of those triangles inside the arm surface
    float maxDepth = 0.0f;                       // metres
    std::array<size_t, kArmRegionCount> byRegion{};   // visible pairs per arm region
};

// Simple uniform grid over one set of triangles: a measurement, so clarity over speed.
class ArmClothIntersector {
public:
    // armTriangles: proxy triangle index and region. Built once: topology does not change.
    void setArm(const DeformableBodyCollider& collider, const std::vector<int8_t>& vertexSegment) {
        arm_.clear();
        for (uint32_t t = 0; t < collider.triangleCount(); ++t) {
            const int r = armRegionOfSegment(vertexSegment[collider.triangleRenderVertex(t, 0)]);
            if (r >= 0) arm_.push_back({t, r});
        }
    }
    void setCloth(std::vector<std::array<uint32_t, 3>> triangles) { cloth_ = std::move(triangles); }

    ArmClothIntersection measure(const DeformableBodyCollider& collider, const std::vector<Vec3>& P) const {
        ArmClothIntersection out;
        constexpr float kCell = 0.05f;
        const auto cell = [](float v) { return static_cast<int64_t>(std::floor(v / kCell)); };
        const auto key = [](int64_t x, int64_t y, int64_t z) { return (x + 4096) | ((y + 4096) << 21) | ((z + 4096) << 42); };
        std::unordered_map<int64_t, std::vector<uint32_t>> grid;
        for (uint32_t c = 0; c < cloth_.size(); ++c) {
            const auto& t = cloth_[c];
            const Vec3 lo = glm::min(glm::min(P[t[0]], P[t[1]]), P[t[2]]), hi = glm::max(glm::max(P[t[0]], P[t[1]]), P[t[2]]);
            for (int64_t x = cell(lo.x); x <= cell(hi.x); ++x)
                for (int64_t y = cell(lo.y); y <= cell(hi.y); ++y)
                    for (int64_t z = cell(lo.z); z <= cell(hi.z); ++z) grid[key(x, y, z)].push_back(c);
        }
        std::vector<char> armHit(arm_.size(), 0), clothHit(cloth_.size(), 0);
        std::vector<uint32_t> stamp(cloth_.size(), UINT32_MAX);
        for (uint32_t k = 0; k < arm_.size(); ++k) {
            const uint32_t at = arm_[k].triangle;
            const Vec3 a0 = collider.triangleQueryVertex(at, 0), a1 = collider.triangleQueryVertex(at, 1), a2 = collider.triangleQueryVertex(at, 2);
            const Vec3 lo = glm::min(glm::min(a0, a1), a2), hi = glm::max(glm::max(a0, a1), a2);
            const bool visible = !collider.triangleCulled(at);
            for (int64_t x = cell(lo.x); x <= cell(hi.x); ++x)
                for (int64_t y = cell(lo.y); y <= cell(hi.y); ++y)
                    for (int64_t z = cell(lo.z); z <= cell(hi.z); ++z) {
                        const auto it = grid.find(key(x, y, z));
                        if (it == grid.end()) continue;
                        for (uint32_t c : it->second) {
                            if (stamp[c] == k) continue;
                            stamp[c] = k;
                            const auto& t = cloth_[c];
                            if (!trianglesIntersect(a0, a1, a2, P[t[0]], P[t[1]], P[t[2]])) continue;
                            ++out.pairs;
                            if (!visible) continue;
                            ++out.visiblePairs;
                            ++out.byRegion[arm_[k].region];
                            armHit[k] = 1;
                            clothHit[c] = 1;
                        }
                    }
        }
        for (char h : armHit) out.armTriangles += h != 0;
        std::unordered_map<uint32_t, char> seen;
        for (uint32_t c = 0; c < cloth_.size(); ++c) {
            if (!clothHit[c]) continue;
            ++out.clothTriangles;
            for (uint32_t v : cloth_[c]) {
                if (seen.count(v)) continue;
                seen[v] = 1;
                float depth = 0.0f;
                for (int8_t part : {int8_t(2), int8_t(3)}) {
                    const BodyContact b = collider.closestInPart(P[v], 0.1f, part);
                    if (b.found && b.signedDistance < 0.0f) depth = std::max(depth, -b.signedDistance);
                }
                if (depth > 0.0f) ++out.clothVerticesInside;
                out.maxDepth = std::max(out.maxDepth, depth);
            }
        }
        return out;
    }

private:
    struct ArmTri { uint32_t triangle; int region; };
    std::vector<ArmTri> arm_;
    std::vector<std::array<uint32_t, 3>> cloth_;
};

} // namespace clo3d
