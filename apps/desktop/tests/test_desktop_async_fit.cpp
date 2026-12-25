// The final fit in the background of the real desktop session (phase 16; docs/engineering/ASYNC_FINAL_FIT.md). No window, no GL context.
// Fits are held at a chosen step by the job's test hook, so every interleaving happens exactly there: no sleeps, no races on machine speed.
//   1. everything the user may do meanwhile (motion, simulation, camera-independent state, rename) leaves the result unchanged, bit for bit
//   2. cancel, failure: the garment on the avatar stays, bit for bit, and the next fit gives the same numbers as an undisturbed one
//   3. what makes a fit obsolete: edit (discarded; kept if undone), garment switch, New document, undo to the fitted state
//   4. what restarts it: pose correctives, collision hull, quality, footwear; the result equals a fit that had them from the start
//   5. settling again: in the present pose, deferred while the avatar changes pose
//   6. the first garment: cancelled and fitted again
//   7. seeded stress: bounded workers, the worn garment changes only by an installation of the open document's state
#include <glad/glad.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <iostream>
#include <random>
#include <stdexcept>
#include <thread>
#include "FootwearSession.h"
#include "GarmentWorkUi.h"
#include "SimulationSession.h"
#include "cpp/core/TestCheck.h"
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

using namespace clo3d;
using namespace clo3d::ui;
using nlohmann::json;
using Choice = clo3d::doc::lifecycle::Choice;

namespace {

constexpr float kFrame = 1.0f / 60.0f;
SimulationSession* S = nullptr;
FootwearSession* F = nullptr;
int fitSteps = 40;
std::atomic<int> holdAt{-1}, failAt{-1}, arrivals{0};

void hook(const char* point, const SimulationSession::FitJob::Run& run) {
    if (std::strcmp(point, "step") != 0) return;
    const int step = run.pointCount("step");
    if (step == failAt) throw std::runtime_error("injected fitting failure");
    if (step != holdAt) return;
    ++arrivals;
    while (step == holdAt && !run.cancelRequested()) std::this_thread::yield();
}
void frame() {
    F->attachGarment(S->cpuSolver(), S->motion());
    S->advance(kFrame);
    F->advance(kFrame, S->motion(), S->bodyMesh());
}
void finish() {
    holdAt = -1;
    while (S->garmentWorkPending() || F->busy()) {
        frame();
        std::this_thread::yield();
    }
}
// Starts something that fits, and returns when that fit stands at `step`.
template <class Op>
void held(int step, Op op) {
    const int before = arrivals;
    holdAt = step;
    op();
    while (arrivals == before) { frame(); std::this_thread::yield(); }
    CLO3D_CHECK(S->fitJob().busy() && !S->fitJob().cancelRequested());
}
struct Worn {
    std::vector<Vec3> positions;
    FitReport report;
    uint64_t installs = 0;
};
Worn worn() { return {S->garmentSimulation().solver().positions, S->fitReport(), S->garmentInstalls()}; }
bool sameCloth(const Worn& a, const Worn& b) {
    return a.positions.size() == b.positions.size() && !a.positions.empty() &&
           std::memcmp(a.positions.data(), b.positions.data(), a.positions.size() * sizeof(Vec3)) == 0;
}
bool sameFit(const Worn& a, const Worn& b) {
    return sameCloth(a, b) && a.report.steps == b.report.steps && a.report.maxSeamGap == b.report.maxSeamGap && a.report.strain.p95 == b.report.strain.p95 &&
           a.report.penetration.penetrating == b.report.penetration.penetrating;
}
bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
void refit() { S->resetGarment(); }
void open(GarmentKind k) {
    std::string left;
    if (S->replacementPending()) S->resolvePendingReplacement(Choice::Cancel, left);   // an unanswered question, possibly out of date by now
    if (!S->selectGarment(k, true)) { std::string m; CLO3D_CHECK(S->resolvePendingReplacement(Choice::Discard, m)); }
}

void userActivityMeanwhile() {
    open(GarmentKind::SetInSleeveTee);
    finish();
    CLO3D_CHECK(S->garmentInstalled() && S->installedForDocument() && S->hasFitReport() && !S->patternBuildStale());
    refit();
    finish();
    const Worn quiet = worn();   // the avatar did nothing during this one
    std::string m;
    refit();
    while (S->fitJob().live().step < 2) frame();
    S->isSimulating() = true;
    S->motion().setClipIndex(1);
    S->motion().setPlaying(true);
    const uint64_t installs = S->garmentInstalls();
    size_t frames = 0;
    const Worn start = worn();
    while (S->fitJob().busy()) {
        frame();
        if (++frames == 5) S->motion().seek(0.4f);
        if (frames == 8) S->motion().setPlaybackSpeed(0.5f);
        CLO3D_CHECK(S->garmentInstalled());
    }
    CLO3D_CHECK(frames > 8 && S->garmentInstalls() == installs && !sameCloth(start, worn()));   // the worn garment was simulated meanwhile
    S->advance(kFrame);                      // installs: this frame shows the fit
    CLO3D_CHECK(S->garmentInstalls() == installs + 1);
    const Worn disturbed = worn();
    std::printf("ISOLATION frames=%zu difference to an undisturbed fit=%s\n", frames, sameFit(quiet, disturbed) ? "none" : "YES");
    CLO3D_CHECK(sameFit(quiet, disturbed));
    CLO3D_CHECK(S->motion().clipIndex() == 1 && S->motion().playing() && S->isSimulating());   // and what the user started goes on
    for (int i = 0; i < 30; ++i) frame();
    CLO3D_CHECK(!sameCloth(worn(), disturbed) && S->lastMeasuredFrame().finite);
    S->isSimulating() = false;
    S->motion().setPlaybackSpeed(1.0f);
    S->motion().setPlaying(false);
    std::printf("SCENARIO 1 motion, simulation and seeking during a fit: PASS\n");
}

void cancelAndFailure() {
    refit();
    finish();
    const Worn good = worn();
    auto unchanged = [&](const char* what) {
        CLO3D_CHECK(S->garmentInstalls() == good.installs && sameFit(good, worn()) && S->hasFitReport() && !S->patternBuildStale());
        CLO3D_CHECK(has(S->status(), what) && has(S->status(), "still wears"));
        std::printf("STATUS %s\n", S->status().c_str());
    };
    for (const int at : {1, 7, 30}) {
        held(at, refit);
        CLO3D_CHECK(S->fitting() && !S->hasFitReport());
        const auto t0 = std::chrono::steady_clock::now();
        S->cancelGarmentWork();
        CLO3D_CHECK(S->status() == "Cancelling the fit" && has(garmentWork(*S).text, "Stopping"));
        while (S->garmentWorkPending()) frame();
        std::printf("CANCEL at step %d: over after %.2f ms\n", at, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        unchanged("cancelled");
    }
    failAt = 5;
    refit();
    finish();
    failAt = -1;
    unchanged("failed: BUILD_EXCEPTION: injected fitting failure");
    // A result that was finished but not installed yet can still be refused.
    refit();
    while (S->fitJob().busy()) std::this_thread::yield();
    CLO3D_CHECK(S->fitting());
    S->cancelGarmentWork();
    frame();
    unchanged("cancelled");
    refit();
    finish();
    CLO3D_CHECK(S->garmentInstalls() == good.installs + 1 && sameFit(good, worn()));
    std::printf("SCENARIO 2 cancel (3 steps, finished result), failure, fit again: PASS\n");
}

// An outfit of one tee: construction edits are design commands, applied without an automatic rebuild.
void obsolete() {
    std::string m;
    auto command = [&](const json& c) { CLO3D_CHECK(S->applyDesignCommand(c, m)); };
    auto place = [&](double dz) { command({{"op", "set_garment_placement"}, {"instance", "g1"}, {"dz", dz}}); };
    if (!S->newOutfitDocument("Async", json::array({{{"style", "fitted_tee"}, {"layer", 0}}}), m, true)) CLO3D_CHECK(S->resolvePendingReplacement(Choice::Discard, m));
    CLO3D_CHECK(S->garmentInstalled() && !S->installedForDocument() && !S->hasFitReport() && S->outfitResult().parts.empty());   // still the tee before
    CLO3D_CHECK(has(garmentWork(*S).worn, "previous garment"));
    finish();
    CLO3D_CHECK(S->installedForDocument() && S->outfitResult().parts.size() == 1 && S->outfitMetrics().size() == 1 && S->outfitStretch().size() == 1);
    CLO3D_CHECK(S->installedBuildKey() == S->currentBuildKey());
    const Worn first = worn();
    const std::string firstKey = S->installedBuildKey();
    uint64_t stale = S->staleJobResultsDiscarded();
    // Edited while it is fitted: the result is discarded, the 3D garment is out of date.
    held(4, [&] { CLO3D_CHECK(S->buildPatternNow(m)); });
    CLO3D_CHECK(!S->patternBuildStale());
    place(0.01);
    CLO3D_CHECK(S->patternBuildStale() && !S->fitMatchesDocument() && has(garmentWork(*S).text, "outdated"));
    finish();
    CLO3D_CHECK(S->staleJobResultsDiscarded() == ++stale && has(S->status(), "Discarded a background fit") && S->patternBuildStale());
    CLO3D_CHECK(S->garmentInstalls() == first.installs && sameFit(first, worn()) && S->installedBuildKey() == firstKey);
    // Fitting the new state; edited and undone meanwhile: the result is of the document again and is installed.
    held(4, [&] { CLO3D_CHECK(S->buildPatternNow(m)); });
    const std::string placedKey = S->currentBuildKey();
    place(0.02);
    CLO3D_CHECK(S->patternBuildStale() && S->undoDocument(m) && S->currentBuildKey() == placedKey && !S->patternBuildStale() && S->fitMatchesDocument());
    command({{"op", "rename_garment"}, {"instance", "g1"}, {"name", "Renamed while fitted"}});   // not part of the garment's construction
    finish();
    CLO3D_CHECK(S->staleJobResultsDiscarded() == stale && S->garmentInstalls() == first.installs + 1 && S->installedBuildKey() == placedKey && !S->patternBuildStale());
    // Undo to a state that must be fitted, then redo to the one on the avatar while it is: that fit is stopped.
    CLO3D_CHECK(S->undoDocument(m));         // the rename
    held(4, [&] { CLO3D_CHECK(S->undoDocument(m)); });
    CLO3D_CHECK(S->currentBuildKey() == firstKey);
    CLO3D_CHECK(S->redoDocument(m) && has(m, "no rebuild"));
    finish();
    CLO3D_CHECK(S->garmentInstalls() == first.installs + 1 && S->installedBuildKey() == S->currentBuildKey() && !S->patternBuildStale());
    // Undo again right after such a stop: the stopping fit does not count as one for this state.
    held(4, [&] { CLO3D_CHECK(S->undoDocument(m)); });
    CLO3D_CHECK(S->redoDocument(m) && S->undoDocument(m));
    finish();
    CLO3D_CHECK(S->installedBuildKey() == firstKey && S->currentBuildKey() == firstKey && !S->patternBuildStale() && sameFit(first, worn()));
    // Another garment while it is fitted: only that one appears.
    std::string saved = (std::filesystem::temp_directory_path() / "clo3d_async_fit.clo3d.json").generic_string();
    CLO3D_CHECK(S->saveProjectDocument(saved, m));
    const uint64_t installs = S->garmentInstalls();
    held(4, [&] { CLO3D_CHECK(S->buildPatternNow(m)); });
    CLO3D_CHECK(S->saveProjectDocument(saved, m));   // saving does not disturb the fit
    CLO3D_CHECK(S->fitJob().busy() && S->fitMatchesDocument());
    open(GarmentKind::RevisedSkirt);
    CLO3D_CHECK(S->garmentInstalls() == installs && S->installedKind() == GarmentKind::CustomPattern && S->garmentKind() == GarmentKind::RevisedSkirt);
    finish();
    CLO3D_CHECK(S->garmentInstalls() == installs + 1 && S->installedKind() == GarmentKind::RevisedSkirt && S->installedForDocument());
    CLO3D_CHECK(S->patternRenderGroups().empty() && S->outfitResult().parts.empty());
    // The project opened again, after a fit of it was cancelled: complete.
    held(4, [&] { CLO3D_CHECK(S->openProjectDocument(saved, m)); });
    S->cancelGarmentWork();
    finish();
    CLO3D_CHECK(!S->installedForDocument() && S->patternBuildStale() && S->installedKind() == GarmentKind::RevisedSkirt && !S->documentDirty());
    CLO3D_CHECK(has(garmentWork(*S).worn, "previous garment"));
    refit();
    finish();
    CLO3D_CHECK(S->installedForDocument() && !S->patternBuildStale() && !S->documentDirty() && sameFit(first, worn()));
    std::filesystem::remove(saved);
    std::printf("SCENARIO 3 edit, undo, switch, open during a fit: PASS\n");
}

void restarts() {
    open(GarmentKind::SetInSleeveTee);
    finish();
    auto compare = [&](const char* name, const std::function<void(bool)>& input) {
        input(true);
        while (F->busy()) frame();
        frame();
        refit();
        finish();
        const Worn from = worn();            // fitted with it from the start
        input(false);
        while (F->busy()) frame();
        frame();
        refit();
        finish();
        const Worn without = worn();
        const uint64_t n = S->garmentWorkRestarts(), installs = S->garmentInstalls();
        held(6, refit);
        input(true);
        holdAt = -1;
        while (F->busy()) frame();
        finish();
        std::printf("RESTART %-22s restarts=%llu installed=%llu equals a fit that had it from the start=%d differs from one without=%d\n", name,
                    static_cast<unsigned long long>(S->garmentWorkRestarts() - n), static_cast<unsigned long long>(S->garmentInstalls() - installs),
                    sameFit(from, worn()) ? 1 : 0, sameFit(without, worn()) ? 0 : 1);
        CLO3D_CHECK(sameFit(from, worn()) && !S->patternBuildStale());
        return std::pair<uint64_t, uint64_t>(S->garmentWorkRestarts() - n, S->garmentInstalls() - installs);
    };
    auto r = compare("pose correctives off", [](bool on) { S->setPoseCorrectives(!on); });
    CLO3D_CHECK(r.first == 1 && r.second == 1);
    S->setPoseCorrectives(true);
    r = compare("collision hull off", [](bool on) { S->setOverlapCulling(!on); });
    CLO3D_CHECK(r.first == 1 && r.second == 1);
    S->setOverlapCulling(true);
    r = compare("accurate cloth", [](bool on) { S->setAccurateCloth(on); });
    CLO3D_CHECK(r.first == 1 && r.second == 1 && S->accurateCloth());
    S->setAccurateCloth(false);
    // Trousers over shoes: the fit touches a copy of them.
    open(GarmentKind::Jeans);
    finish();
    fitSteps = 120;                          // until the hems are down

    r = compare("school shoes", [&](bool on) {
        F->apply(FootwearDefinition::make(on ? FootwearKind::SchoolShoe : FootwearKind::None, SockStyle::None));

    });
    CLO3D_CHECK(S->garmentInstalled());
    fitSteps = 40;
    F->apply(FootwearDefinition::make(FootwearKind::None, SockStyle::None));
    frame();
    std::printf("SCENARIO 4 the body or the footwear changes during a fit: PASS\n");
}

void settleAgain() {
    open(GarmentKind::SetInSleeveTee);
    finish();
    const Worn fitted = worn();
    S->startFit();
    CLO3D_CHECK(S->fitting() && S->fitSettles());
    finish();
    const Worn settled = worn();
    CLO3D_CHECK(settled.installs == fitted.installs + 1 && !sameCloth(fitted, settled) && !S->patternBuildStale() && S->installedForDocument());
    // While the avatar moves to another pose it waits for the avatar; then it is settled in that pose.
    S->motion().setClipIndex(2);
    frame();
    S->startFit();
    CLO3D_CHECK(!S->fitting());
    for (int i = 0; i < 40 && !S->fitting(); ++i) frame();
    CLO3D_CHECK(S->fitting() && !S->motion().crossfading());
    finish();
    CLO3D_CHECK(S->garmentInstalls() == settled.installs + 1 && S->motion().clipIndex() == 2 && S->fitReport().finite);
    std::printf("SCENARIO 5 settle again: PASS\n");
}

size_t privateMegabytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX c{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c), sizeof c)) return c.PrivateUsage >> 20;
#endif
    return 0;
}

void stress(int steps, unsigned seed) {
    std::mt19937 rng(seed);
    std::string m;
    size_t most = 0, frames = 0;
    double longest = 0.0;
    const size_t mb0 = privateMegabytes();
    size_t mbPeak = mb0;
    const uint64_t installs0 = S->garmentInstalls();
    const GarmentKind kinds[] = {GarmentKind::SetInSleeveTee, GarmentKind::RevisedSkirt, GarmentKind::Briefs, GarmentKind::DenimShorts};
    for (int i = 0; i < steps; ++i) {
        const uint64_t installs = S->garmentInstalls();
        const Worn before = worn();
        const auto t0 = std::chrono::steady_clock::now();
        const int a = static_cast<int>(rng() % 10);
        S->isSimulating() = false;
        switch (a) {
            case 0: case 1: open(kinds[rng() % 4]); break;
            case 2: refit(); break;
            case 3: S->cancelGarmentWork(); break;
            case 4: S->undoDocument(m); break;
            case 5: S->redoDocument(m); break;
            case 6: S->setAccurateCloth(rng() % 2 != 0); break;
            case 7: S->setPoseCorrectives(rng() % 2 != 0); break;
            case 8: S->startFit(); break;
            case 9: S->newOutfitDocument("Stress", json::array({{{"style", "fitted_tee"}, {"layer", 0}}}), m, true); break;
        }
        longest = std::max(longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        CLO3D_CHECK(S->garmentInstalls() == installs && sameCloth(before, worn()));   // no action touches the worn garment
        const size_t workers = S->fitJob().workers() + S->documentOutfitJob().workers();
        most = std::max(most, workers);
        CLO3D_CHECK(S->fitJob().workers() <= 3 && S->documentOutfitJob().workers() <= 3);
        for (unsigned f = rng() % 40; f > 0; --f) {
            const uint64_t n = S->garmentInstalls();
            const Worn w = worn();
            const auto t = std::chrono::steady_clock::now();
            frame();
            longest = std::max(longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
            ++frames;
            if (S->garmentInstalls() != n) {
                CLO3D_CHECK(S->garmentInstalls() == n + 1 && S->installedForDocument() && S->installedKind() == S->garmentKind());
                CLO3D_CHECK(!S->hasActiveDocument() || S->installedBuildKey() == S->currentBuildKey());
                CLO3D_CHECK(!S->patternBuildStale() && S->fitReport().finite && !S->fitting());
            } else CLO3D_CHECK(sameCloth(w, worn()));
            std::this_thread::sleep_for(std::chrono::milliseconds(2));   // a frame's idle time, for the workers; nothing depends on it
        }
        mbPeak = std::max(mbPeak, privateMegabytes());
    }
    finish();
    while (S->fitJob().stoppingWorkers() + S->documentOutfitJob().stoppingWorkers() > 0) frame();
    frame();
    S->setPoseCorrectives(true);
    S->setAccurateCloth(false);
    std::printf("STRESS seed=%u actions=%d frames=%zu installs=%llu most_workers=%zu longest_main_thread_ms=%.1f private_mb start=%zu peak=%zu end=%zu\n", seed, steps, frames,
                static_cast<unsigned long long>(S->garmentInstalls() - installs0), most, longest, mb0, mbPeak, privateMegabytes());
}

}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    S = new SimulationSession();   // never destroyed: owns GL-capable members
    F = new FootwearSession();
    S->setFitTestSettings([](FitSettings& f) { f.maxSteps = std::min(f.maxSteps, fitSteps); f.seamClosingSteps = std::min(f.seamClosingSteps, 30); });
    S->setFitTestHook(hook);
    std::string err;
    holdAt = 3;
    CLO3D_CHECK(S->initialize(err));
    CLO3D_CHECK(F->initialize(S->character()));
    S->setFitContact([](const MotionController& pose) { return F->fitContact(pose); }, [] { return F->contactRevision(); });
    // 6. The first garment. Nothing is on the avatar until it is fitted.
    while (arrivals == 0) { frame(); std::this_thread::yield(); }
    frame();
    CLO3D_CHECK(!S->garmentInstalled() && S->fitting() && S->fitPreview() && S->motion().clipIndex() == MotionController::kAPoseClip);
    S->cancelGarmentWork();
    finish();
    CLO3D_CHECK(!S->garmentInstalled() && has(S->status(), "wears nothing") && S->patternBuildStale() && !S->hasFitReport() && !S->fitPreview());
    for (int i = 0; i < 3; ++i) frame();
    S->isSimulating() = true;
    frame();
    S->isSimulating() = false;
    S->startFit();                     // nothing to settle
    CLO3D_CHECK(!S->fitting());
    refit();
    S->motion().setClipIndex(1);       // chosen before there is a garment
    S->motion().setPlaying(true);
    finish();
    CLO3D_CHECK(S->garmentInstalled() && S->motion().clipIndex() == 1 && S->motion().playing() && !S->patternBuildStale());
    S->motion().setPlaying(false);
    std::printf("SCENARIO 6 the first garment, cancelled and fitted: PASS\n");

    userActivityMeanwhile();
    cancelAndFailure();
    obsolete();
    restarts();
    settleAgain();
    fitSteps = 12;
    stress(150, 1606u);
    stress(150, 20261223u);
    CLO3D_CHECK(!S->garmentWorkPending());
    std::printf("test_desktop_async_fit PASSED\n");
    std::fflush(stdout);
    std::_Exit(0);
}
