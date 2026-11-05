#include "avatar/MotionController.h"
#include <cstdio>
#include <cmath>

int main() {
    clo3d::GarmentMesh mesh;
    mesh.vertices = {
        clo3d::Vec3(0.0f, 1.40f, 0.0f),
        clo3d::Vec3(-0.48f, 1.35f, 0.0f),
        clo3d::Vec3(0.0f, 0.86f, 0.0f)
    };
    mesh.uvs.resize(mesh.vertices.size());

    clo3d::MotionController controller;
    controller.initialize(mesh);
    clo3d::GarmentMesh rest;
    controller.deformMesh(mesh, rest);

    controller.setClip(clo3d::MotionController::Clip::ArmsUp);
    controller.setPlaying(true);
    controller.advance(0.5f);
    clo3d::GarmentMesh posed;
    controller.deformMesh(mesh, posed);

    const float shoulderMotion = glm::length(posed.vertices[1] - rest.vertices[1]);
    if (!(shoulderMotion > 1e-4f)) {
        std::fprintf(stderr, "expected arms-up deformation, got %.8f\n", shoulderMotion);
        return 1;
    }

    clo3d::GarmentMesh repeat;
    controller.deformMesh(mesh, repeat);
    for (size_t i = 0; i < posed.vertices.size(); ++i) {
        if (glm::length(posed.vertices[i] - repeat.vertices[i]) > 1e-6f) {
            std::fprintf(stderr, "motion deformation is not deterministic at vertex %zu\n", i);
            return 1;
        }
    }
    std::puts("PASS: deterministic human motion deformation");
    return 0;
}
