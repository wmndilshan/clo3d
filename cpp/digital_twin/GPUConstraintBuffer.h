#ifndef CLO3D_GPU_CONSTRAINT_BUFFER_H
#define CLO3D_GPU_CONSTRAINT_BUFFER_H

#include <vector>
#include <cstdint>

namespace clo3d {
namespace digital_twin {

struct GPUConstraintData {
    uint32_t p0, p1;
    float rest_length;
    float stiffness;
    uint32_t constraint_type; // 0: distance, 1: bending, 2: seam
};

/**
 * GPU Constraint SSBO Buffer.
 */
class GPUConstraintBuffer {
public:
    std::vector<GPUConstraintData> constraints;

    void add_distance_constraint(uint32_t p0, uint32_t p1, float rest_length, float stiffness) {
        constraints.push_back({p0, p1, rest_length, stiffness, 0});
    }

    void add_seam_constraint(uint32_t p0, uint32_t p1, float rest_length, float stiffness) {
        constraints.push_back({p0, p1, rest_length, stiffness, 2});
    }

    size_t count() const { return constraints.size(); }
};

} // namespace digital_twin
} // namespace clo3d

#endif // CLO3D_GPU_CONSTRAINT_BUFFER_H
