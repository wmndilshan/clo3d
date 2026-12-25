#pragma once
// The final fit of a garment on a worker thread (phase 16; docs/engineering/ASYNC_FINAL_FIT.md).
//
// The production CPU path, unchanged: GarmentSimulation::setupSewn, beginFit, advanceFit(1) until it is done, finishFit,
// i.e. exactly the calls the desktop made on its main thread before (there in 30 ms slices per frame). What is new is who
// owns the state:
//   * the garment is shared and const: neither side can change it;
//   * the body collider is the job's own copy, posed by the caller in the garment's fitting pose. The solver moves its
//     collider in every substep, so it can never be the one the avatar on screen uses;
//   * the simulation is created on the worker and handed over, together with that collider, when the fit has ended.
// The main thread installs the result as a whole or not at all. A cancelled, failed or non-finite fit produces none.
// Cancellation is checked between fitting steps, never inside one, and not during setup.
#include "../core/BackgroundJob.h"
#include "GarmentInspector.h"
#include "OutfitAnalysis.h"
#include "OutfitBuilder.h"
#include <array>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace clo3d {

// What a running fit shows: the step it is at and, if asked for, the cloth.
class GarmentFitLive {
public:
    std::atomic<int> step{0}, maxSteps{0};
    std::atomic<bool> wantCloth{false};
    // Worker.
    void publish(const GarmentMesh& cloth) {
        if (!wantCloth) return;
        std::lock_guard<std::mutex> lock(mutex_);
        vertices_ = cloth.vertices;
        normals_ = cloth.normals;
        ++serial_;
    }
    // Main thread: the newest cloth, if it is newer than `seen`.
    bool fetch(GarmentMesh& out, uint64_t& seen) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (serial_ == seen) return false;
        seen = serial_;
        out.vertices = vertices_;
        out.normals = normals_;
        return true;
    }
private:
    mutable std::mutex mutex_;
    std::vector<Vec3> vertices_, normals_;
    uint64_t serial_ = 0;
};

struct GarmentFitInput {
    std::shared_ptr<const AvatarGarment> garment;
    FitSettings fit;                                      // normally garment->fit
    std::unique_ptr<DeformableBodyCollider> collider;     // posed in the fitting pose
    std::unique_ptr<GarmentSimulation> continueFrom;      // settle this cloth further instead of sewing it (uses *collider)
    std::vector<outfit::InstancePart> parts;              // outfits: the per-garment ranges to measure
    std::array<Vec3, kSmplJointCount> joints{};           // of the fitting pose (outfit measurements)
    std::function<void(XPBDClothSolver&)> attachContact;  // wraps the solver's substep hook with further contact (footwear); owns its data
    std::shared_ptr<GarmentFitLive> live = std::make_shared<GarmentFitLive>();
};

struct GarmentFitResult {
    std::unique_ptr<DeformableBodyCollider> collider;
    std::unique_ptr<GarmentSimulation> sim;               // bound to *collider: see GarmentSimulation::rebindCollider
    FitReport report;
    std::vector<outfit::InstanceMetrics> metrics;
    std::vector<outfit::analysis::GarmentStretch> stretch;
    inspect::Report inspection;                           // what is wrong with the fitted garment, and where
    double setupMilliseconds = 0.0;
};

// Runs the fit. `keepGoing(phase, fraction)`: progress; false = stop. `point(name)`: test points. Also callable on the
// current thread, which is what the equivalence test compares the job with.
template <class KeepGoing, class Point>
bool runGarmentFit(GarmentFitInput& in, GarmentFitResult& out, std::string& error, KeepGoing&& keepGoing, Point&& point) {
    using Clock = std::chrono::steady_clock;
    const AvatarGarment& g = *in.garment;
    if (!keepGoing("setting up", 0.0f)) return false;
    const auto t0 = Clock::now();
    std::unique_ptr<GarmentSimulation> sim = std::move(in.continueFrom);
    if (!sim) {
        sim = std::make_unique<GarmentSimulation>();
        if (!sim->setupSewn(g.sewn, *in.collider, g.sim)) { error = "FIT_SETUP_FAILED: the garment has no cloth to simulate"; return false; }
    }
    out.setupMilliseconds = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    // The contact belongs to this fit: the simulation is handed over without it, and its new owner attaches the live one.
    const std::function<void(int, int)> bodyOnly = sim->solver().substepHook;
    if (in.attachContact) in.attachContact(sim->solver());
    in.live->maxSteps = in.fit.maxSteps;
    sim->beginFit(in.fit);
    for (bool more = true; more;) {
        const int step = sim->fitStepsDone();
        in.live->step = step;
        point("step");
        if (!keepGoing(step < in.fit.seamClosingSteps ? "closing the seams" : "settling", sim->fitProgress())) return false;
        more = sim->advanceFit(1);
        in.live->publish(sim->renderMesh());
    }
    in.live->step = sim->fitStepsDone();
    if (!keepGoing("measuring", sim->fitProgress())) return false;
    sim->solver().substepHook = bodyOnly;
    out.report = sim->finishFit();
    if (!out.report.finite) {
        error = "FIT_NOT_FINITE: the simulation became unstable at step " + std::to_string(out.report.steps);
        return false;
    }
    {
        std::vector<std::string> names;
        if (in.parts.empty()) for (const auto& p : g.pattern.panels) names.push_back(p.name);
        for (const auto& part : in.parts) for (const auto& n : part.panelNames) names.push_back(part.instanceId + ": " + n);
        out.inspection = inspect::inspectFit(*sim, *in.collider, names, out.report.converged);
    }
    if (!in.parts.empty()) {
        outfit::Result view;   // the per-garment ranges with the combined garment
        view.parts = std::move(in.parts);
        view.garment = g;
        out.metrics = outfit::measure(view, *sim, *in.collider);
        out.stretch = outfit::analysis::stretchAnalysis(view, *sim, in.collider.get(), &in.joints);
    }
    out.sim = std::move(sim);
    out.collider = std::move(in.collider);
    return true;
}

template <class Owner>
class GarmentFitJob : public BackgroundJob<GarmentFitResult, Owner> {
    using Base = BackgroundJob<GarmentFitResult, Owner>;
public:
    void start(GarmentFitInput input, Owner owner) {
        live_ = input.live;
        Base::start(std::move(owner), [in = std::move(input)](typename Base::Run& run, GarmentFitResult& out, std::string& error) mutable {
            return runGarmentFit(in, out, error, [&run](const char* phase, float f) { return run.report(phase, f); },
                                 [&run](const char* name) { run.point(name); });
        });
    }
    const GarmentFitLive& live() const { return *live_; }
private:
    std::shared_ptr<GarmentFitLive> live_ = std::make_shared<GarmentFitLive>();
};

}   // namespace clo3d
