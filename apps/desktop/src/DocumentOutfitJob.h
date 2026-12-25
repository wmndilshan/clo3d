#pragma once
// Background assembly of a multi-garment outfit DOCUMENT (Phase 12; garmentKind "outfit").
//
// outfit::assemble fits every inner garment alone (layer order) before the outer ones are added: tens of seconds of
// CPU work. This job runs it on a worker thread with the same ownership rules as OutfitBuildJob (saree outfit):
//   * the worker owns copies of everything it reads (the plan, i.e. each garment as its document builds it with
//     placement applied, and a copy of the collider posed in the outfit's fit pose);
//   * progress (phase "fit g1", fraction) and cancellation go through atomics / a mutex; outfit::assemble checks the
//     cancel flag between fitting chunks;
//   * the result is taken once, on the main thread, which then sets up the final fit as for any garment. The worker
//     never touches OpenGL or the live simulation.
// The arithmetic is outfit::assemble's, unchanged: the desktop, the engine CLI and the agent tools build the same
// combined garment from the same document.
//
// Ownership (phase 14): every job carries the Owner it was started for (the document generation and the build key of
// the document state it builds). The session installs a result only if that owner is still the open document's state;
// otherwise the result is discarded as stale. The job itself never touches the document.
// Test hook (phase 14): an optional callback runs on the worker at "begin" and "publish" (before the result
// becomes Ready), so tests can hold a build at a known point and interleave UI actions deterministically. Unset in
// the application.
// Failure containment: an exception on the worker (out of memory, a defect in a builder) ends the job as Failed
// (BUILD_EXCEPTION). Escaping the thread it would terminate the application, and with it the user's unsaved edits.
// Cancellation does not wait (phase 15): outfit::assemble notices a cancel only between fitting chunks and not while it
// sets a garment up, so joining the worker held the main thread for up to half a second whenever a running build was
// replaced (edit, undo, New, Open). Every build is a Run of its own, shared with its worker; a cancelled worker finishes
// by itself and its result dies with its Run: nothing it does can reach a later build. At most kMaxRetired such workers
// exist (then the oldest is waited for), and the destructor joins all of them.
#include "cpp/fitting/OutfitBuilder.h"
#include "cpp/core/BackgroundJob.h"
#include <string>
#include <utility>

namespace clo3d::ui {

// The document state a build or fit belongs to.
struct DocumentOwner {
    uint64_t generation = 0;   // SimulationSession document generation (changes on every replacement)
    std::string buildKey;      // doc::lifecycle::buildKey of the document state that was planned; empty: no document
    uint64_t revision = 0;     // for messages
};

// The lifecycle (retired workers, states, test hook) is BackgroundJob's since phase 16.
class DocumentOutfitJob : public BackgroundJob<outfit::Result, DocumentOwner> {
public:
    // `collider` is copied: pose it in plan.fitPoseClip first.
    void start(outfit::Plan plan, const DeformableBodyCollider& collider, Owner owner) {
        BackgroundJob::start(std::move(owner), [p = std::move(plan), col = collider](Run& run, outfit::Result& r, std::string& error) mutable {
            r = outfit::assemble(std::move(p), col, [&run](const char* phase, float f) { return run.report(phase, f); });
            if (!r.ok) error = r.errorCode + ": " + r.errorMessage;
            return r.ok;
        });
    }
};

}   // namespace clo3d::ui
