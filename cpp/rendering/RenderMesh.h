#pragma once
#include <glad/glad.h>
#include "../geometry/Mesh.h"

namespace clo3d {

class RenderMesh {
public:
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;
    GLsizei indexCount = 0;

    void upload(const GarmentMesh& mesh) {
        if (mesh.vertices.empty()) return;
        indexCount = static_cast<GLsizei>(mesh.indices.size());

        if (vao == 0) {
            glad_glEnable(GL_DEPTH_TEST);
        }
    }

    void draw() const {
        if (indexCount > 0) {
            glad_glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, 0);
        }
    }
};

} // namespace clo3d
