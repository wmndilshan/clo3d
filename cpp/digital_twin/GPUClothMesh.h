#ifndef CLO3D_GPU_CLOTH_MESH_H
#define CLO3D_GPU_CLOTH_MESH_H

#include <vector>
#include <cstdint>

namespace clo3d {
namespace digital_twin {

struct GPUVertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
};

struct GPUTriangle {
    uint32_t i0, i1, i2;
};

/**
 * GPU-Resident Cloth Mesh SSBO Layout.
 */
class GPUClothMesh {
public:
    std::vector<GPUVertex> vertices;
    std::vector<GPUTriangle> triangles;

    void update_positions(const std::vector<float>& flat_positions) {
        size_t count = flat_positions.size() / 3;
        if (vertices.size() < count) {
            vertices.resize(count);
        }
        for (size_t i = 0; i < count; ++i) {
            vertices[i].x = flat_positions[i * 3 + 0];
            vertices[i].y = flat_positions[i * 3 + 1];
            vertices[i].z = flat_positions[i * 3 + 2];
        }
    }
};

} // namespace digital_twin
} // namespace clo3d

#endif // CLO3D_GPU_CLOTH_MESH_H
