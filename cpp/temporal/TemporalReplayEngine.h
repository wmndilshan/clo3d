#ifndef CLO3D_TEMPORAL_REPLAY_ENGINE_H
#define CLO3D_TEMPORAL_REPLAY_ENGINE_H

#include <vector>
#include <cmath>
#include <string>
#include <algorithm>

namespace clo3d {
namespace temporal {

struct ParityReport {
    bool isParityValid = true;
    float maxPosError = 0.0f;
    float maxVelError = 0.0f;
    float maxStrainError = 0.0f;
    std::string status = "PARITY_VERIFIED";
};

class TemporalReplayEngine {
public:
    TemporalReplayEngine() = default;

    static ParityReport validateParity(const std::vector<float>& cpuTrajectory,
                                       const std::vector<float>& gpuTrajectory,
                                       float tolerance = 1e-3f) {
        ParityReport report;
        if (cpuTrajectory.size() != gpuTrajectory.size()) {
            report.isParityValid = false;
            report.status = "SIZE_MISMATCH";
            return report;
        }

        float maxErr = 0.0f;
        for (size_t i = 0; i < cpuTrajectory.size(); ++i) {
            float err = std::abs(cpuTrajectory[i] - gpuTrajectory[i]);
            if (err > maxErr) {
                maxErr = err;
            }
        }

        report.maxPosError = maxErr;
        if (maxErr > tolerance) {
            report.isParityValid = false;
            report.status = "TOLERANCE_EXCEEDED";
        } else {
            report.isParityValid = true;
            report.status = "PARITY_VERIFIED";
        }
        return report;
    }
};

} // namespace temporal
} // namespace clo3d

#endif // CLO3D_TEMPORAL_REPLAY_ENGINE_H
