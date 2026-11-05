#pragma once
#include "Skeleton.h"
#include <vector>
#include <string>
#include <algorithm>

namespace clo3d {

struct SkinWeight {
    std::string jointId;
    float weight = 0.0f;
};

struct AvatarVertex {
    Vec3 bindPosition;
    Vec3 normal;
    Vec2 uv;
    std::vector<SkinWeight> skinWeights;
};

class BodyDeformer {
public:
    BodyDeformer() = default;

    static void applyLBS(
        const std::vector<AvatarVertex>& bindVertices,
        Skeleton& skeleton,
        std::vector<Vec3>& outDeformedPositions
    ) {
        skeleton.updateGlobalTransforms();
        outDeformedPositions.resize(bindVertices.size());

        for (size_t i = 0; i < bindVertices.size(); ++i) {
            const auto& v = bindVertices[i];
            Vec3 accumulatedPos(0.0f, 0.0f, 0.0f);
            float totalWeight = 0.0f;

            for (const auto& sw : v.skinWeights) {
                JointNode* j = skeleton.getJoint(sw.jointId);
                if (j && sw.weight > 0.0f) {
                    Vec3 transformed = j->worldMatrix * v.bindPosition;
                    accumulatedPos += transformed * sw.weight;
                    totalWeight += sw.weight;
                }
            }

            if (totalWeight > 0.0001f) {
                outDeformedPositions[i] = accumulatedPos * (1.0f / totalWeight);
            } else {
                outDeformedPositions[i] = v.bindPosition;
            }
        }
    }
};

} // namespace clo3d
