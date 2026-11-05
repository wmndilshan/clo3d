#include "physics/XPBDClothSolver.h"
#include "avatar/MotionController.h"
#include "garment/DefaultTShirtMesh.h"
#include "geometry/ObjImporter.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

namespace {
using namespace clo3d;

struct Metrics {
    float maxAttachmentError = 0.0f;
    float rmsAttachmentError = 0.0f;
    float maxPenetration = 0.0f;
    float maxSpeed = 0.0f;
    size_t penetratingParticles = 0;
    size_t samples = 0;
    bool finite = true;
};

struct Scenario {
    const char* name;
    std::array<MotionController::Clip, 4> clips;
    float speed;
};

Metrics runScenario(const GarmentMesh& bodyBind, const GarmentMesh& clothBind,
                   const Scenario& scenario, std::vector<Vec3>* finalPositions = nullptr) {
    GarmentMesh body = bodyBind;
    MotionController motion;
    motion.initialize(bodyBind);
    XPBDClothSolver solver;
    solver.initFromMesh(clothBind);
    solver.pinVerticesAbove(1.60f);
    BodySurfaceQuery query(body);
    Metrics result;
    float squaredAttachment = 0.0f;
    size_t attachmentSamples = 0;

    for (int frame = 0; frame < 16; ++frame) {
        if (frame == 0 || frame == 4 || frame == 8 || frame == 12) {
            motion.setClip(scenario.clips[frame / 4]);
            motion.setPlaybackSpeed(scenario.speed);
            motion.setPlaying(true);
        }
        motion.advance(1.0f / 30.0f);
        motion.deformMesh(bodyBind, body);

        for (size_t i = 0; i < solver.positions.size(); ++i) {
            if (solver.invMass[i] <= 0.0f) {
                const Vec3 target = motion.deformPoint(clothBind.vertices[i]);
                solver.positions[i] = target;
                solver.prevPositions[i] = target;
            }
        }

        solver.step(1.0f / 30.0f);
        solver.projectOutsideBody(query, 0.025f);
        for (size_t i = 0; i < solver.positions.size(); ++i) {
            const Vec3& p = solver.positions[i];
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) result.finite = false;
            if (i < solver.velocities.size()) {
                const float speed = glm::length(solver.velocities[i]);
                if (!std::isfinite(speed)) result.finite = false;
                result.maxSpeed = std::max(result.maxSpeed, speed);
            }
            if (solver.invMass[i] <= 0.0f) {
                // Measure after the complete update, not before the target is
                // applied. A non-zero value here means a pinned particle
                // detached during the solver/collision sequence.
                const float error = glm::length(solver.positions[i] - motion.deformPoint(clothBind.vertices[i]));
                result.maxAttachmentError = std::max(result.maxAttachmentError, error);
                squaredAttachment += error * error;
                ++attachmentSamples;
            }
            Vec3 normal;
            const Vec3 surface = query.closestPoint(p, normal);
            const float signedDistance = glm::dot(p - surface, normal);
            if (signedDistance < 0.0f) {
                result.maxPenetration = std::max(result.maxPenetration, -signedDistance);
                ++result.penetratingParticles;
            }
            ++result.samples;
        }
    }
    result.rmsAttachmentError = attachmentSamples == 0
        ? 0.0f : std::sqrt(squaredAttachment / static_cast<float>(attachmentSamples));
    if (finalPositions) *finalPositions = solver.positions;
    return result;
}
}

int main() {
    const auto imported = clo3d::importObjFile(
        CLO3D_ASSET_DIR "/avatars/antonia-low.obj",
        clo3d::ObjImportOptions{2.5, clo3d::UpAxis::Y, 0.0, true});
    if (!imported.ok) {
        std::fprintf(stderr, "avatar import failed: %s\n", imported.error.c_str());
        return 1;
    }
    const clo3d::GarmentMesh cloth = clo3d::DefaultTShirtMesh::create();
    const std::array<Scenario, 4> scenarios = {{
        {"idle_walk", {clo3d::MotionController::Clip::Idle, clo3d::MotionController::Clip::Idle, clo3d::MotionController::Clip::Walk, clo3d::MotionController::Clip::Walk}, 1.0f},
        {"walking", {clo3d::MotionController::Clip::Walk, clo3d::MotionController::Clip::Walk, clo3d::MotionController::Clip::Walk, clo3d::MotionController::Clip::Walk}, 1.0f},
        {"squat", {clo3d::MotionController::Clip::Squat, clo3d::MotionController::Clip::Squat, clo3d::MotionController::Clip::Squat, clo3d::MotionController::Clip::Squat}, 1.0f},
        {"arms_up_fast", {clo3d::MotionController::Clip::ArmsUp, clo3d::MotionController::Clip::ArmsUp, clo3d::MotionController::Clip::ArmsUp, clo3d::MotionController::Clip::ArmsUp}, 1.75f}
    }};

    for (const auto& scenario : scenarios) {
        std::vector<clo3d::Vec3> first, second;
        const Metrics a = runScenario(imported.mesh, cloth, scenario, &first);
        const Metrics b = runScenario(imported.mesh, cloth, scenario, &second);
        if (!a.finite || !b.finite || first.size() != second.size()) return 1;
        float repeatError = 0.0f;
        for (size_t i = 0; i < first.size(); ++i) repeatError = std::max(repeatError, glm::length(first[i] - second[i]));
        std::printf("SCENARIO %s attachment_max=%.8f attachment_rms=%.8f penetration_max=%.8f penetrating=%zu/%zu max_speed=%.8f repeat_error=%.8f\n",
                    scenario.name, a.maxAttachmentError, a.rmsAttachmentError,
                    a.maxPenetration, a.penetratingParticles, a.samples, a.maxSpeed, repeatError);
        if (repeatError > 1e-5f) return 1;
    }
    std::puts("PASS: animated CPU cloth-body validation is finite and reproducible");
    return 0;
}
