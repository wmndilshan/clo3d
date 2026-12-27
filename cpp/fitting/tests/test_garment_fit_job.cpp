// The final fit on a worker thread (phase 16; docs/engineering/ASYNC_FINAL_FIT.md): the same numbers as on the main thread.
//
// The reference is the desktop's code before phase 16, repeated here as it was: one GarmentSimulation and one collider that stay for
// the whole session, setupSewn, beginFit, then 30 ms slices of advanceFit(1) per frame, finishFit, outfit measurements. It is compared with
// GarmentFitJob for identical inputs. "Equal" below means every bit of every position, velocity and reported number.
//   1. set-in tee, jeans, boxer briefs, tee + jeans outfit: reference == job, while the main thread runs another simulation
//   2. the job repeated: equal
//   3. cancelled at a step, then started again: equal; the cancelled run leaves no result
//   4. failures: an exception, a garment that cannot be set up, a simulation that becomes non-finite: no result, each with its reason
//   5. settling an installed cloth further: equal to doing it in place, and the installed cloth is not touched
//   6. cancel / replace repeatedly: bounded workers
//   7. the outfit with crossingGuard and threadStretch on: reference == job, and still equal after moving on for a second
#include "MotionClothHarness.h"
#include "fitting/BoxerBriefsGarments.h"
#include "fitting/GarmentFitJob.h"
#include "fitting/OutfitBuilder.h"
#include "fitting/PatternCommands.h"
#include "fitting/TrouserGarments.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <thread>

using namespace clo3d;
using namespace clo3d::test;

namespace {

using Job = GarmentFitJob<int>;

struct Case {
    std::string name;
    std::shared_ptr<const AvatarGarment> garment;
    DeformableBodyCollider posed;
    std::array<Vec3, kSmplJointCount> joints{};
    std::vector<outfit::InstancePart> parts;
};
struct Numbers {
    std::vector<Vec3> positions, velocities;
    FitReport report;
    std::vector<outfit::InstanceMetrics> metrics;
    std::vector<outfit::analysis::GarmentStretch> stretch;
};

CharacterAsset body;

bool sameBits(const std::vector<Vec3>& a, const std::vector<Vec3>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(Vec3)) == 0);
}
template <class T>
bool same(const T& a, const T& b) { return std::memcmp(&a, &b, sizeof(T)) == 0; }
bool same(const outfit::analysis::Distribution& a, const outfit::analysis::Distribution& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// The first difference, or "" when all numbers are equal (times excepted).
std::string difference(const Numbers& a, const Numbers& b) {
    if (!sameBits(a.positions, b.positions)) return "positions";
    if (!sameBits(a.velocities, b.velocities)) return "velocities";
    const FitReport &x = a.report, &y = b.report;
    if (x.finite != y.finite || x.converged != y.converged || x.steps != y.steps || x.attachments != y.attachments || x.sewingPairs != y.sewingPairs ||
        x.initialPenetrationsResolved != y.initialPenetrationsResolved) return "fit report counts";
    if (!same(x.maxSeamGap, y.maxSeamGap) || !same(x.meanSeamGap, y.meanSeamGap) || !same(x.maxSpeed, y.maxSpeed)) return "seam gap / speed";
    if (!same(x.strain.p95, y.strain.p95) || !same(x.strain.max, y.strain.max)) return "stretch";
    if (x.penetration.penetrating != y.penetration.penetrating || x.penetration.particles != y.penetration.particles ||
        !same(x.penetration.maxDepth, y.penetration.maxDepth)) return "penetration";
    if (a.metrics.size() != b.metrics.size() || a.stretch.size() != b.stretch.size()) return "number of per-garment reports";
    for (size_t i = 0; i < a.metrics.size(); ++i) {
        const auto &m = a.metrics[i], &n = b.metrics[i];
        if (m.instanceId != n.instanceId || m.particles != n.particles || m.bodyPenetrating != n.bodyPenetrating || m.behindInnerLayer != n.behindInnerLayer ||
            !same(m.stretchP95, n.stretchP95) || !same(m.stretchMax, n.stretchMax) || !same(m.maxSeamGap, n.maxSeamGap) || !same(m.bodyMaxDepth, n.bodyMaxDepth) ||
            !same(m.outwardTriangleFraction, n.outwardTriangleFraction)) return "per-garment metrics";
    }
    for (size_t i = 0; i < a.stretch.size(); ++i)
        if (!same(a.stretch[i].strain, b.stretch[i].strain) || !same(a.stretch[i].clearanceM, b.stretch[i].clearanceM)) return "stretch distribution";
    return "";
}

Numbers numbers(const GarmentSimulation& sim, const FitReport& r) { return {sim.solver().positions, sim.solver().velocities, r, {}, {}}; }

// The main-thread fit as it was. `sim` and `collider` belong to the session and are used for one garment after the other.
Numbers reference(const Case& c, GarmentSimulation& sim, DeformableBodyCollider& collider, int extraSettles = 0) {
    collider = c.posed;
    CLO3D_CHECK(sim.setupSewn(c.garment->sewn, collider, c.garment->sim));
    FitReport r;
    for (int k = 0; k <= extraSettles; ++k) {
        sim.beginFit(c.garment->fit);
        for (bool more = true; more;) {
            const auto start = std::chrono::steady_clock::now();
            while (more && std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() < 30.0f) more = sim.advanceFit(1);
        }
        r = sim.finishFit();
    }
    Numbers n = numbers(sim, r);
    if (!c.parts.empty()) {
        outfit::Result view;
        view.parts = c.parts;
        view.garment = *c.garment;
        n.metrics = outfit::measure(view, sim, collider);
        n.stretch = outfit::analysis::stretchAnalysis(view, sim, &collider, &c.joints);
    }
    return n;
}

GarmentFitInput input(const Case& c) {
    GarmentFitInput in;
    in.garment = c.garment;
    in.fit = c.garment->fit;
    in.collider = std::make_unique<DeformableBodyCollider>(c.posed);
    in.parts = c.parts;
    in.joints = c.joints;
    return in;
}
void waitFor(const Job& job) { while (job.busy()) std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
Numbers taken(Job& job) {
    if (job.state() != BackgroundJobState::Ready) std::printf("JOB error: %s\n", job.error().c_str());
    CLO3D_CHECK(job.state() == BackgroundJobState::Ready);
    GarmentFitResult r;
    CLO3D_CHECK(job.take(r) && r.sim && r.collider && job.state() == BackgroundJobState::Idle);
    Numbers n = numbers(*r.sim, r.report);
    n.metrics = r.metrics;
    n.stretch = r.stretch;
    // Handed over: the simulation runs on with the collider moved into the caller's own.
    DeformableBodyCollider mine = std::move(*r.collider);
    r.collider.reset();
    r.sim->rebindCollider(mine);
    CLO3D_CHECK(r.sim->step(1.0f / 60.0f, false).finite);
    return n;
}

Case make(const std::string& name, AvatarGarment g, int clip) {
    Case c;
    c.name = name;
    c.garment = std::make_shared<const AvatarGarment>(std::move(g));
    CLO3D_CHECK(buildBodyCollider(c.posed, body, true));
    poseCollider(body, c.posed, clip);
    c.posed.snapToCurrent();
    return c;
}
std::array<Vec3, kSmplJointCount> aPoseJoints() {
    MotionController m;
    m.initialize(body.renderMesh, body.rig);
    m.holdClipPose(MotionController::kAPoseClip);
    return m.evaluation().jointPositions;
}
// Tee over jeans, assembled as the document outfit job does it.
Case makeOutfit() {
    const auto joints = aPoseJoints();
    doc::GarmentDocument d;
    const doc::DesignContext ctx{&body.landmarks, &joints};
    CLO3D_CHECK(doc::createOutfitDocument("Tee and jeans", nlohmann::json::array({{{"style", "jeans"}, {"layer", 0}}, {{"style", "fitted_tee"}, {"layer", 1}}}), d, &ctx, "test", "test").ok);
    outfit::Plan plan = outfit::plan(d, body.landmarks, joints, &body);
    CLO3D_CHECK(plan.ok);
    MotionController m;
    m.initialize(body.renderMesh, body.rig);
    if (plan.pose.composite) m.holdClipPose(m.addClip(outfit::compositePoseClip(plan.pose, body.rig.restJoints)));
    else if (plan.fitPoseClip >= 0) m.holdClipPose(plan.fitPoseClip);
    Case c;
    c.name = "outfit: tee + jeans";
    CLO3D_CHECK(buildBodyCollider(c.posed, body, true));
    GarmentMesh posed;
    m.deformMesh(body.renderMesh, posed);
    c.posed.update(posed.vertices);
    c.posed.snapToCurrent();
    c.joints = m.evaluation().jointPositions;
    DeformableBodyCollider assembling = c.posed;
    outfit::Result r = outfit::assemble(std::move(plan), assembling);
    CLO3D_CHECK(r.ok);
    c.garment = std::make_shared<const AvatarGarment>(r.garment);
    for (auto& p : r.parts) p.garment = AvatarGarment{};
    c.parts = r.parts;
    return c;
}

void compare(const Case& c, GarmentSimulation& sessionSim, DeformableBodyCollider& sessionCollider, int repeats) {
    const auto t0 = std::chrono::steady_clock::now();
    const Numbers ref = reference(c, sessionSim, sessionCollider);
    const double refMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    CLO3D_CHECK(ref.report.finite && ref.report.steps > 0);
    Job job;
    for (int k = 0; k < repeats; ++k) {
        job.start(input(c), k);
        size_t frames = 0;
        while (job.busy()) { sessionSim.step(1.0f / 60.0f, false); ++frames; }   // the installed garment keeps moving
        const double ms = job.buildMilliseconds();
        CLO3D_CHECK(job.owner() == k);
        const std::string diff = difference(ref, taken(job));
        std::printf("EQUAL %-22s run=%d particles=%zu steps=%d seam_gap_mm=%.4f stretch_p95=%.6f inside=%zu main_thread_ms=%.0f worker_ms=%.0f frames_meanwhile=%zu difference=%s\n",
                    c.name.c_str(), k + 1, ref.positions.size(), ref.report.steps, ref.report.maxSeamGap * 1000.0f, ref.report.strain.p95,
                    ref.report.penetration.penetrating, refMs, ms, frames, diff.empty() ? "none" : diff.c_str());
        CLO3D_CHECK(diff.empty());
    }
}

// The guard acts only when the garment is fitted, so both cloths are moved on after the fit.
void optionsOn(const Case& plain) {
    Case c = plain;
    AvatarGarment g = *plain.garment;
    g.sim.crossingGuard = g.sim.triangleMembrane = true;
    c.name += ", options on";
    c.garment = std::make_shared<const AvatarGarment>(std::move(g));
    GarmentSimulation sim;
    DeformableBodyCollider collider;
    const Numbers ref = reference(c, sim, collider);
    Job job;
    job.start(input(c), 0);
    waitFor(job);
    GarmentFitResult r;
    CLO3D_CHECK(job.take(r) && r.sim && r.collider);
    CLO3D_CHECK(sameBits(ref.positions, r.sim->solver().positions) && sameBits(ref.velocities, r.sim->solver().velocities));
    DeformableBodyCollider mine = std::move(*r.collider);
    r.collider.reset();
    r.sim->rebindCollider(mine);
    sim.resetCrossingGuardStats();
    r.sim->resetCrossingGuardStats();
    for (int frame = 0; frame < 60; ++frame) CLO3D_CHECK(sim.step(1.0f / 60.0f, false).finite && r.sim->step(1.0f / 60.0f, false).finite);
    const size_t near = sim.crossingGuardStats().pairs;
    std::printf("OPTIONS on: %zu membranes, guard looked at %zu pairs, equal after 60 frames=%d\n", sim.solver().membranes.size(), near,
                sameBits(sim.solver().positions, r.sim->solver().positions) ? 1 : 0);
    CLO3D_CHECK(!sim.solver().membranes.empty() && near > 0 && near == r.sim->crossingGuardStats().pairs);
    CLO3D_CHECK(sameBits(sim.solver().positions, r.sim->solver().positions) && sameBits(sim.solver().velocities, r.sim->solver().velocities));
}

void cancelAndRestart(const Case& c, const Numbers& ref) {
    Job job;
    // Where the cancel arrives: during the second step, while the seams close, and with the result finished but not published.
    for (const int at : {1, 60, -1}) {
        std::atomic<bool> there{false}, go{false};
        job.setTestHook([&, at](const char* point, const Job::Run& run) {
            const bool here = at < 0 ? std::strcmp(point, "publish") == 0 : std::strcmp(point, "step") == 0 && run.pointCount("step") == at + 1;
            if (!here) return;
            there = true;
            while (!go) std::this_thread::yield();
        });
        job.start(input(c), 1);
        while (!there) std::this_thread::yield();
        CLO3D_CHECK(at < 0 || job.live().step == at);
        job.requestCancel();
        CLO3D_CHECK(job.busy());   // not over until the worker has stopped
        const auto t0 = std::chrono::steady_clock::now();
        go = true;
        waitFor(job);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        GarmentFitResult none;
        CLO3D_CHECK(job.state() == BackgroundJobState::Cancelled && !job.take(none) && !none.sim && job.acknowledge() == "cancelled");
        job.setTestHook({});
        job.start(input(c), 2);
        waitFor(job);
        const std::string diff = difference(ref, taken(job));
        std::printf("CANCEL at=%s stopped_after_ms=%.2f restarted: difference=%s\n", at < 0 ? "result finished" : ("step " + std::to_string(at)).c_str(), ms, diff.empty() ? "none" : diff.c_str());
        CLO3D_CHECK(diff.empty());
    }
    // A cancel that comes when the result is there but has not been taken: there is no result any more.
    job.start(input(c), 3);
    waitFor(job);
    CLO3D_CHECK(job.state() == BackgroundJobState::Ready);
    job.requestCancel();
    GarmentFitResult none;
    CLO3D_CHECK(job.state() == BackgroundJobState::Cancelled && !job.take(none) && !none.sim && job.acknowledge() == "cancelled");
}

void failures(const Case& c) {
    Job job;
    auto expect = [&](GarmentFitInput in, const char* error) {
        job.start(std::move(in), 0);
        waitFor(job);
        GarmentFitResult none;
        CLO3D_CHECK(job.state() == BackgroundJobState::Failed && !job.take(none) && !none.sim);
        const std::string e = job.acknowledge();
        std::printf("FAILS with \"%s\"\n", e.c_str());
        CLO3D_CHECK(e.rfind(error, 0) == 0 && job.state() == BackgroundJobState::Idle);
    };
    job.setTestHook([](const char* p, const Job::Run& run) { if (std::strcmp(p, "step") == 0 && run.pointCount("step") == 3) throw std::runtime_error("injected"); });
    expect(input(c), "BUILD_EXCEPTION: injected");
    job.setTestHook({});
    GarmentFitInput empty = input(c);
    empty.garment = std::make_shared<const AvatarGarment>();
    expect(std::move(empty), "FIT_SETUP_FAILED");
    GarmentFitInput broken = input(c);
    AvatarGarment nan = *c.garment;
    nan.sewn.placedMesh.vertices[0].x = std::numeric_limits<float>::quiet_NaN();
    broken.garment = std::make_shared<const AvatarGarment>(std::move(nan));
    broken.fit.maxSteps = 3;
    expect(std::move(broken), "FIT_NOT_FINITE");
}

void settleFurther(const Case& c) {
    GarmentSimulation inPlace, installed;
    DeformableBodyCollider a, b;
    const Numbers ref = reference(c, inPlace, a, 1);
    const Numbers before = reference(c, installed, b);
    GarmentFitInput in = input(c);
    in.continueFrom = std::make_unique<GarmentSimulation>();
    in.continueFrom->copyStateFrom(installed, *in.collider);
    Job job;
    job.start(std::move(in), 0);
    waitFor(job);
    const std::string diff = difference(ref, taken(job));
    std::printf("SETTLE again: difference to settling in place=%s, installed cloth untouched=%d\n", diff.empty() ? "none" : diff.c_str(),
                sameBits(before.positions, installed.solver().positions) ? 1 : 0);
    CLO3D_CHECK(diff.empty() && sameBits(before.positions, installed.solver().positions) && sameBits(before.velocities, installed.solver().velocities));
}

void replaceRepeatedly(const Case& c) {
    size_t most = 0;
    double longest = 0.0;
    {
        Job job;
        for (int i = 0; i < 60; ++i) {
            GarmentFitInput in = input(c);
            const auto t1 = std::chrono::steady_clock::now();
            job.start(std::move(in), i);   // replaces the one before
            longest = std::max(longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count());
            most = std::max(most, job.workers());
            CLO3D_CHECK(job.busy() && job.owner() == i);
            if (i % 3 == 0) while (job.busy() && job.live().step < 2) std::this_thread::yield();
        }
        CLO3D_CHECK(most <= 1 + Job::kMaxRetired);
    }   // the destructor waits for all of them: nothing runs after this line
    std::printf("REPLACE 60 fits: most workers at once=%zu, longest replacement=%.1f ms\n", most, longest);
}

}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    GarmentSimulation sessionSim;
    DeformableBodyCollider sessionCollider;
    const Case tee = make("set-in tee", AvatarGarments::setInSleeveTee(body.landmarks, aPoseJoints()), MotionController::kAPoseClip);
    compare(tee, sessionSim, sessionCollider, 3);
    {
        GarmentSimulation sim;
        DeformableBodyCollider collider;
        cancelAndRestart(tee, reference(tee, sim, collider));
    }
    failures(tee);
    settleFurther(tee);
    replaceRepeatedly(tee);
    compare(make("jeans", TrouserGarments::jeans(body.landmarks), MotionController::kTrouserFitClip), sessionSim, sessionCollider, 1);
    const Case briefs = make("boxer briefs", BoxerBriefsGarments::boxerBriefs(body.landmarks), MotionController::kTrouserFitClip);
    std::printf("BOXER_BRIEFS fingerprint=%s\n", doc::hex64(doc::computeSewnFingerprint(briefs.garment->sewn)).c_str());
    CLO3D_CHECK(doc::computeSewnFingerprint(briefs.garment->sewn) == 0x40462b5dfd4e413aull);
    compare(briefs, sessionSim, sessionCollider, 1);
    const Case both = makeOutfit();
    compare(both, sessionSim, sessionCollider, 1);
    optionsOn(both);
    std::printf("test_garment_fit_job PASSED\n");
    return 0;
}
