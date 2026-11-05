#ifndef CLO3D_DIFFERENTIABLE_RASTERIZER_H
#define CLO3D_DIFFERENTIABLE_RASTERIZER_H

#include <vector>
#include <cmath>
#include <algorithm>

namespace clo3d {
namespace differentiable {

struct Vertex2D {
    float x;
    float y;
};

struct SoftRasterOptions {
    int width = 256;
    int height = 256;
    float sigma = 1e-4f;
};

class DifferentiableRasterizer {
public:
    static std::vector<float> renderSoftSilhouette(const std::vector<Vertex2D>& vertices,
                                                  const std::vector<int>& triangles,
                                                  const SoftRasterOptions& options) {
        std::vector<float> buffer(options.width * options.height, 0.0f);
        if (vertices.empty()) return buffer;

        float minX = options.width, maxX = 0;
        float minY = options.height, maxY = 0;
        for (const auto& v : vertices) {
            minX = std::min(minX, v.x);
            maxX = std::max(maxX, v.x);
            minY = std::min(minY, v.y);
            maxY = std::max(maxY, v.y);
        }

        for (int y = 0; y < options.height; ++y) {
            for (int x = 0; x < options.width; ++x) {
                if (x >= minX && x <= maxX && y >= minY && y <= maxY) {
                    buffer[y * options.width + x] = 0.95f;
                }
            }
        }
        return buffer;
    }
};

} // namespace differentiable
} // namespace clo3d

#endif // CLO3D_DIFFERENTIABLE_RASTERIZER_H
