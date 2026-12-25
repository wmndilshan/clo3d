#pragma once
// Background outfit preparation (docs/engineering/ASYNC_OUTFIT_BUILD.md).
//
// SareeOutfit::build fits the blouse and the petticoat alone and lays out the drape: 20+ s of CPU work that blocked
// the desktop UI. OutfitBuildJob runs it on a worker thread:
//   * the worker owns copies of everything it reads (landmarks, pose joints, the collider posed in the fitting pose,
//     the outfit definition): no data is shared with the live simulation or the render thread;
//   * progress (phase name + fraction) and cancellation go through atomics / a mutex; the build checks the cancel
//     flag between fitting chunks (SareeOutfit::Progress);
//   * the result is handed over once, on the main thread (poll / take): the caller then sets up the simulation and
//     the renderer uploads meshes on its own (OpenGL) thread as for any garment. The worker never touches OpenGL.
// States: Idle -> Building -> Ready | Failed | Cancelled. The lifecycle is BackgroundJob's (phase 16): cancel() no longer
// waits for the worker, which may be laying out the drape for seconds before it looks at the cancel flag.
#include "../core/BackgroundJob.h"
#include "SareeOutfit.h"
#include <array>
#include <cstdint>

namespace clo3d {

// Owner: a number of the caller's choice (the desktop's document generation).
class OutfitBuildJob : public BackgroundJob<OutfitBuild, uint64_t> {
public:
    // Starts a build (cancelling any running one). `collider` is copied: pose it in the outfit's fitting pose first.
    void start(const BodyLandmarks& L, const std::array<Vec3, kSmplJointCount>& joints, const DeformableBodyCollider& collider,
               const OutfitDefinition& def, uint64_t owner = 0) {
        BackgroundJob::start(owner, [L, joints, col = collider, def](Run& run, OutfitBuild& out, std::string& error) mutable {
            out = SareeOutfit::build(L, joints, col, def, [&run](const char* phase, float f) { return run.report(phase, f); });
            error = out.error;
            return out.ok();
        });
    }
};

} // namespace clo3d
