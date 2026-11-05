#ifndef CLO3D_SURROGATE_EVALUATOR_H
#define CLO3D_SURROGATE_EVALUATOR_H

#include <vector>
#include <cmath>

namespace clo3d {
namespace differentiable {

struct SurrogateInputs {
    float chestWidth = 480.0f;
    float garmentLength = 700.0f;
    float materialStiffness = 100.0f;
};

struct SurrogateOutputs {
    float estimatedDrapeSagMm = 0.0f;
    float estimatedStretchRatio = 1.0f;
    float uncertainty = 0.0f;
};

class FastSurrogateEvaluator {
public:
    static SurrogateOutputs evaluate(const SurrogateInputs& in) {
        SurrogateOutputs out;
        out.estimatedDrapeSagMm = (in.garmentLength / 700.0f) * (in.garmentLength / 700.0f) * (5000.0f / (in.materialStiffness + 10.0f));
        out.estimatedStretchRatio = 1.0f + (in.chestWidth / 480.0f - 1.0f) * 0.1f;
        float diff = std::abs(in.chestWidth - 480.0f) / 480.0f;
        out.uncertainty = std::min(1.0f, diff * 0.2f);
        return out;
    }
};

} // namespace differentiable
} // namespace clo3d

#endif // CLO3D_SURROGATE_EVALUATOR_H
