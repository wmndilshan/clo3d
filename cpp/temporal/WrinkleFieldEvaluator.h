#ifndef CLO3D_WRINKLE_FIELD_EVALUATOR_H
#define CLO3D_WRINKLE_FIELD_EVALUATOR_H

#include <vector>
#include <cmath>
#include <algorithm>

namespace clo3d {
namespace temporal {

struct WrinkleEvaluationResult {
    float meanAmplitude = 0.0f;
    float maxAmplitude = 0.0f;
    float spatialFrequency = 12.0f;
};

class WrinkleFieldEvaluator {
public:
    static WrinkleEvaluationResult evaluateWrinkles(const std::vector<float>& positions,
                                                     const std::vector<float>& velocities) {
        WrinkleEvaluationResult res;
        if (positions.empty() || velocities.empty()) return res;

        float totalSpeed = 0.0f;
        float maxSpeed = 0.0f;
        size_t count = velocities.size() / 3;

        for (size_t i = 0; i < count; ++i) {
            float vx = velocities[i * 3 + 0];
            float vy = velocities[i * 3 + 1];
            float vz = velocities[i * 3 + 2];
            float speed = std::sqrt(vx * vx + vy * vy + vz * vz);
            totalSpeed += speed;
            maxSpeed = std::max(maxSpeed, speed);
        }

        float avgSpeed = (count > 0) ? (totalSpeed / static_cast<float>(count)) : 0.0f;
        res.meanAmplitude = avgSpeed * 0.05f;
        res.maxAmplitude = maxSpeed * 0.05f;
        res.spatialFrequency = 12.0f;

        return res;
    }
};

} // namespace temporal
} // namespace clo3d

#endif // CLO3D_WRINKLE_FIELD_EVALUATOR_H
