#pragma once
#include "../geometry/Mesh.h"
#include <cmath>

namespace clo3d {

class HumanBody {
public:
    static GarmentMesh generateParametricBody(float height = 1.75f, float chest = 0.95f) {
        GarmentMesh mesh;
        // Closed ellipsoid sections form a lightweight mannequin: torso,
        // head, arms, and legs. It is used both by the viewport and by the
        // body-surface collision query.
        auto appendEllipsoid = [&](Vec3 center, Vec3 radii, int slices, int stacks) {
            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
            for (int i = 0; i <= stacks; ++i) {
                const float v = static_cast<float>(i) / stacks;
                const float phi = v * 3.14159265f;
                for (int j = 0; j <= slices; ++j) {
                    const float u = static_cast<float>(j) / slices;
                    const float theta = u * 2.0f * 3.14159265f;
                    mesh.vertices.emplace_back(
                        center.x + radii.x * std::cos(theta) * std::sin(phi),
                        center.y + radii.y * std::cos(phi),
                        center.z + radii.z * std::sin(theta) * std::sin(phi));
                    mesh.uvs.emplace_back(u, v);
                }
            }
            for (int i = 0; i < stacks; ++i) {
                for (int j = 0; j < slices; ++j) {
                    const uint32_t a = base + static_cast<uint32_t>(i * (slices + 1) + j);
                    const uint32_t b = a + static_cast<uint32_t>(slices + 1);
                    mesh.indices.insert(mesh.indices.end(), {a, b, a + 1, b, b + 1, a + 1});
                }
            }
        };

        const float torsoHeight = height * 0.72f;
        appendEllipsoid(Vec3(0.0f, torsoHeight, 0.0f),
                        Vec3(chest * 0.40f, torsoHeight * 0.66f, chest * 0.25f), 20, 18);
        appendEllipsoid(Vec3(0.0f, height + 0.16f, 0.0f), Vec3(0.17f, 0.20f, 0.17f), 16, 12);
        appendEllipsoid(Vec3(-chest * 0.78f, height * 0.70f, 0.0f),
                        Vec3(0.16f, height * 0.30f, 0.16f), 14, 12);
        appendEllipsoid(Vec3(chest * 0.78f, height * 0.70f, 0.0f),
                        Vec3(0.16f, height * 0.30f, 0.16f), 14, 12);
        appendEllipsoid(Vec3(-0.14f, height * 0.20f, 0.0f), Vec3(0.14f, height * 0.24f, 0.15f), 14, 10);
        appendEllipsoid(Vec3(0.14f, height * 0.20f, 0.0f), Vec3(0.14f, height * 0.24f, 0.15f), 14, 10);

        mesh.computeNormals();
        return mesh;
    }
};

} // namespace clo3d
