#ifndef CLO3D_GPU_COLLISION_BUFFER_H
#define CLO3D_GPU_COLLISION_BUFFER_H

#include <vector>

namespace clo3d {
namespace digital_twin {

struct GPUCapsulePrimitive {
    float p1_x, p1_y, p1_z;
    float p2_x, p2_y, p2_z;
    float radius;
    float padding;
};

/**
 * GPU Collision Primitive SSBO Buffer.
 */
class GPUCollisionBuffer {
public:
    std::vector<GPUCapsulePrimitive> capsules;

    void add_capsule(float p1x, float p1y, float p1z, float p2x, float p2y, float p2z, float radius) {
        capsules.push_back({p1x, p1y, p1z, p2x, p2y, p2z, radius, 0.0f});
    }

    size_t count() const { return capsules.size(); }
};

} // namespace digital_twin
} // namespace clo3d

#endif // CLO3D_GPU_COLLISION_BUFFER_H
