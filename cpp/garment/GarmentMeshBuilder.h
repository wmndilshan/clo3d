#pragma once
#include "Garment.h"
#include "../geometry/Triangulation.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace clo3d {

class GarmentMeshBuilder {
public:
    static GarmentMesh buildCombinedMesh(Garment& garment) {
        GarmentMesh combinedMesh;
        uint32_t vertexOffset = 0;

        for (auto& panel : garment.panels) {
            // Triangulate panel boundary if not already triangulated
            if (!panel.mesh.has_value() || panel.mesh->vertices.empty()) {
                panel.mesh = Triangulation::triangulatePolygon(panel.boundary);
            }

            const auto& pMesh = panel.mesh.value();
            if (pMesh.vertices.empty()) continue;

            // Construct 3D transformation matrix for panel placement
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, glm::vec3(panel.offset3D.x, panel.offset3D.y, panel.offset3D.z));
            model = glm::rotate(model, panel.rotation3D.x, glm::vec3(1.0f, 0.0f, 0.0f));
            model = glm::rotate(model, panel.rotation3D.y, glm::vec3(0.0f, 1.0f, 0.0f));
            model = glm::rotate(model, panel.rotation3D.z, glm::vec3(0.0f, 0.0f, 1.0f));

            for (size_t i = 0; i < pMesh.vertices.size(); ++i) {
                glm::vec4 localPos(pMesh.vertices[i].x, pMesh.vertices[i].y, pMesh.vertices[i].z, 1.0f);
                glm::vec4 worldPos = model * localPos;
                combinedMesh.vertices.push_back(Vec3(worldPos.x, worldPos.y, worldPos.z));

                if (i < pMesh.uvs.size()) {
                    combinedMesh.uvs.push_back(pMesh.uvs[i]);
                } else {
                    combinedMesh.uvs.push_back(Vec2(pMesh.vertices[i].x, pMesh.vertices[i].y));
                }
            }

            for (uint32_t idx : pMesh.indices) {
                combinedMesh.indices.push_back(vertexOffset + idx);
            }

            vertexOffset += static_cast<uint32_t>(pMesh.vertices.size());
        }

        combinedMesh.computeNormals();
        return combinedMesh;
    }
};

} // namespace clo3d
