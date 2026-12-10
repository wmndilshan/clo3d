// Document integrity under asynchronous work (phase 14; PHASE_14_IMPLEMENTATION_REPORT.md).
//
// Drives the REAL desktop SimulationSession (the object the application's panels call; no window, no GL context) with
// one-garment outfits whose background builds (DocumentOutfitJob) are held at known points by the job's test hook:
// "assemble_begin" (before any work) or "publish" (result computed, not yet visible). Every interleaving below is
// therefore reproduced exactly, without sleeps or machine load.
//   1. dirty document + active rebuild + New            -> asks; the build completing does not hide or answer it
//   2. dirty document + active rebuild + Open           -> asks; Discard stops the build and opens the file
//   3. clean document + active rebuild + New / Open     -> replaces at once; the old build is stopped
//   4. question pending + repeated requests             -> all refused; a stale answer replaces nothing
//   5. stale completion                                 -> result for another state discarded; rename keeps it
//   6. save during a build, Save-and-continue, save without a path, failed save
//   7. failures and cancellation (cancel, refused plan, invalid / corrupt replacement file, rejected command)
//   8. undo / redo invalidation (render-only, construction, during a build) and latencies
//   9. seeded interleaving stress with invariant checks after every step
#include <glad/glad.h>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>
#include "SimulationSession.h"
#include "cpp/core/TestCheck.h"

using namespace clo3d;
using namespace clo3d::ui;
using nlohmann::json;
using Choice = clo3d::doc::lifecycle::Choice;
using RS = SimulationSession::ReplaceStatus;

namespace {

// Holds a background build at "assemble_begin" (0) or "publish" (1) until released or cancelled.
class Gate {
public:
    static int index(const char* point) { return std::strcmp(point, "publish") == 0 ? 1 : 0; }
    void hook(const char* point, const DocumentOutfitJob& job) {
        const int i = index(point);
        std::unique_lock<std::mutex> l(m_);
        if (!hold_[i]) return;
        ++arrived_[i];
        ++waiting_;
        cv_.notify_all();
        // Wakes on release, or when the session cancels the job (cancel() joins this thread: it must return).
        while (released_[i] == 0 && !job.cancelRequested()) cv_.wait_for(l, std::chrono::milliseconds(1));
        if (released_[i] > 0) --released_[i];
        --waiting_;
    }
    void hold(int i, bool on) { std::lock_guard<std::mutex> l(m_); hold_[i] = on; }
    // Waits (no timing assumption beyond a generous failure timeout) until one more build reached point i.
    void expectArrival(int i) {
        std::unique_lock<std::mutex> l(m_);
        const bool ok = cv_.wait_for(l, std::chrono::seconds(600), [&] { return arrived_[i] > consumed_[i]; });
        CLO3D_CHECK(ok);
        ++consumed_[i];
    }
    void release(int i) { std::lock_guard<std::mutex> l(m_); ++released_[i]; cv_.notify_all(); }
    bool waiting() { std::lock_guard<std::mutex> l(m_); return waiting_ > 0; }
    void reset() {
        std::lock_guard<std::mutex> l(m_);
        hold_[0] = hold_[1] = false;
        released_[0] = released_[1] = 0;
        consumed_[0] = arrived_[0];
        consumed_[1] = arrived_[1];
    }
private:
    std::mutex m_;
    std::condition_variable cv_;
    bool hold_[2] = {false, false};
    int arrived_[2] = {0, 0}, consumed_[2] = {0, 0}, released_[2] = {0, 0};
    int waiting_ = 0;
};

SimulationSession* S = nullptr;
Gate gate;
std::string tmpDir;

double msSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
json tee() { return json::array({{{"style", "fitted_tee"}, {"layer", 0}}}); }
std::string docJson() { return doc::toJson(S->garmentDocument()).dump(); }
const std::string& instanceName() { return S->garmentDocument().instances.front().garment.name; }
// Waits for the background build to leave Building, then lets the session poll it (install / discard / report).
void settle() {
    while (S->documentOutfitJob().busy()) std::this_thread::yield();
    S->advance(1.0f / 60.0f);
}
bool command(const json& c) { std::string m; return S->applyDesignCommand(c, m); }
void rename(const std::string& name) { CLO3D_CHECK(command({{"op", "rename_garment"}, {"instance", "g1"}, {"name", name}})); }
void place(double dz) { CLO3D_CHECK(command({{"op", "set_garment_placement"}, {"instance", "g1"}, {"dz", dz}})); }
// The open document is replaced by a one-tee outfit (discarding unsaved changes) and its build completes.
void freshTee(const std::string& name) {
    gate.reset();
    std::string m;
    if (!S->newOutfitDocument(name, tee(), m, true)) {
        CLO3D_CHECK(S->lastReplaceStatus() == RS::NeedsConfirmation);
        CLO3D_CHECK(S->resolvePendingReplacement(Choice::Discard, m));
    }
    settle();
    CLO3D_CHECK(S->isOutfit() && S->garmentDocument().name == name && S->documentDirty());
    CLO3D_CHECK(S->installedBuildKey() == S->currentBuildKey() && !S->patternBuildStale());
}
std::string savePath(const char* name) { return (std::filesystem::path(tmpDir) / name).generic_string(); }
void saveAs(const std::string& path) {
    std::string m;
    CLO3D_CHECK(S->saveProjectDocument(path, m));
    CLO3D_CHECK(!S->documentDirty() && S->documentPath() == path);
}
// Opens a file, discarding unsaved changes if asked.
void openDiscarding(const std::string& path) {
    std::string m;
    if (!S->openProjectDocument(path, m)) {
        CLO3D_CHECK(S->lastReplaceStatus() == RS::NeedsConfirmation);
        CLO3D_CHECK(S->resolvePendingReplacement(Choice::Discard, m));
    }
    settle();
    CLO3D_CHECK(S->documentPath() == path && !S->documentDirty());
}
// Starts an explicit Build & Fit held at `point` and waits until the worker is there.
void heldBuild(int point) {
    gate.hold(point, true);
    std::string m;
    CLO3D_CHECK(S->buildPatternNow(m));
    gate.expectArrival(point);
    gate.hold(point, false);   // later builds (replacement / undo) run freely
    CLO3D_CHECK(S->documentOutfitJob().busy());
}

// ---- scenarios -----------------------------------------------------------------------------------------------------
void scenarioDirtyRebuildNew() {
    freshTee("S1 outfit");
    rename("S1 edited tee");                       // unsaved, render-only edit
    heldBuild(0);                                  // a build is running
    const std::string before = docJson();
    const uint64_t gen = S->documentGeneration();
    std::string m;
    CLO3D_CHECK(!S->newOutfitDocument("S1 replacement", tee(), m, true));
    CLO3D_CHECK(S->lastReplaceStatus() == RS::NeedsConfirmation && m.rfind("UNSAVED_CHANGES", 0) == 0);
    CLO3D_CHECK(docJson() == before && S->documentGeneration() == gen && S->replacementPending());
    // The build completes while the question is open: installed (same state), the question stays, nothing replaced.
    gate.release(0);
    settle();
    CLO3D_CHECK(S->replacementPending() && docJson() == before && S->documentGeneration() == gen);
    CLO3D_CHECK(S->installedBuildKey() == S->currentBuildKey());
    // Cancel keeps everything.
    CLO3D_CHECK(S->resolvePendingReplacement(Choice::Cancel, m));
    CLO3D_CHECK(S->lastReplaceStatus() == RS::Cancelled && !S->replacementPending());
    CLO3D_CHECK(docJson() == before && S->documentDirty() && instanceName() == "S1 edited tee");
    // Asked again during a new build and answered Discard while that build still runs: the build is stopped and the
    // new outfit replaces the document (new generation, empty history).
    heldBuild(0);
    CLO3D_CHECK(!S->newOutfitDocument("S1 replacement", tee(), m, true));
    const auto t0 = std::chrono::steady_clock::now();
    CLO3D_CHECK(S->resolvePendingReplacement(Choice::Discard, m));
    std::printf("PERF discard_and_replace_during_build_ms=%.1f cancel_join_ms=%.1f\n", msSince(t0),
                S->documentOutfitJob().lastCancelMilliseconds());
    CLO3D_CHECK(S->garmentDocument().name == "S1 replacement" && S->documentGeneration() == gen + 1 && !S->canUndoDocument());
    settle();
    CLO3D_CHECK(S->installedBuildKey() == S->currentBuildKey() && !S->patternBuildStale());
    std::printf("SCENARIO 1 dirty+rebuild+New: asked, build completion kept the question, Cancel kept, Discard replaced: PASS\n");
}

void scenarioDirtyRebuildOpen() {
    freshTee("S2 saved");
    const std::string path = savePath("s2.clo3d.json");
    saveAs(path);
    std::string m;
    CLO3D_CHECK(S->newOutfitDocument("S2 dirty", tee(), m, true));   // clean -> proceeds without a question
    settle();
    rename("S2 dirty tee");
    heldBuild(1);                                  // result computed, held before it becomes visible
    const std::string before = docJson();
    const uint64_t gen = S->documentGeneration(), stale0 = S->staleJobResultsDiscarded();
    CLO3D_CHECK(!S->openProjectDocument(path, m));
    CLO3D_CHECK(S->lastReplaceStatus() == RS::NeedsConfirmation && docJson() == before && S->documentGeneration() == gen);
    CLO3D_CHECK(S->resolvePendingReplacement(Choice::Discard, m));
    CLO3D_CHECK(S->garmentDocument().name == "S2 saved" && S->documentPath() == path && !S->documentDirty() && !S->canUndoDocument());
    CLO3D_CHECK(S->documentGeneration() == gen + 1);
    settle();
    // The held build (for the discarded document) was stopped, never installed; the opened file's build was.
    CLO3D_CHECK(S->installedBuildKey() == S->currentBuildKey() && instanceName() != "S2 dirty tee");
    CLO3D_CHECK(S->staleJobResultsDiscarded() == stale0);
    std::printf("SCENARIO 2 dirty+rebuild+Open: asked, Discard stopped the build and opened the file atomically: PASS\n");
}

void scenarioCleanRebuildNewOpen() {
    const std::string path = savePath("s2.clo3d.json");
    openDiscarding(path);
    heldBuild(0);
    uint64_t gen = S->documentGeneration();
    std::string m;
    CLO3D_CHECK(S->newOutfitDocument("S3 new", tee(), m, true));     // clean: no question
    CLO3D_CHECK(S->lastReplaceStatus() == RS::Replaced && S->documentGeneration() == gen + 1 && !S->replacementPending());
    settle();
    CLO3D_CHECK(S->garmentDocument().name == "S3 new" && S->installedBuildKey() == S->currentBuildKey());
    openDiscarding(path);                          // S3 new was unsaved: asked and discarded
    heldBuild(0);
    gen = S->documentGeneration();
    CLO3D_CHECK(S->openProjectDocument(path, m));  // clean: no question
    CLO3D_CHECK(S->lastReplaceStatus() == RS::Replaced && S->documentGeneration() == gen + 1);
    settle();
    CLO3D_CHECK(S->installedBuildKey() == S->currentBuildKey());
    std::printf("SCENARIO 3 clean+rebuild+New/Open: replaced at once, old build stopped: PASS\n");
}

void scenarioRepeatedRequests() {
    freshTee("S4 outfit");
    rename("S4 edited tee");
    const std::string path = savePath("s2.clo3d.json");
    std::string m;
    CLO3D_CHECK(!S->newOutfitDocument("S4 first request", tee(), m, true));
    const std::string before = docJson();
    const uint64_t gen = S->documentGeneration();
    int refused = 0, total = 0;
    for (int i = 0; i < 100; ++i) {
        total += 5;
        refused += !S->newOutfitDocument("S4 again", tee(), m, true) && S->lastReplaceStatus() == RS::ConfirmationPending;
        refused += !S->openProjectDocument(path, m) && S->lastReplaceStatus() == RS::ConfirmationPending;
        refused += !S->selectGarment(GarmentKind::Jeans, true) && S->lastReplaceStatus() == RS::ConfirmationPending;
        refused += !S->newPatternDocument("blank", "", m) && S->lastReplaceStatus() == RS::ConfirmationPending;
        refused += !S->newProjectDocument("jeans", "x", m) && S->lastReplaceStatus() == RS::ConfirmationPending;
    }
    CLO3D_CHECK(refused == total && docJson() == before && S->documentGeneration() == gen && S->isOutfit());
    CLO3D_CHECK(S->pendingReplacement()->action == "New outfit 'S4 first request'");
    std::printf("REPEATED requests=%d refused=%d replaced=0\n", total, refused);
    // The document changes while the question is open: the answer is stale and replaces nothing.
    rename("S4 edited again");
    CLO3D_CHECK(S->pendingReplacementStale());
    CLO3D_CHECK(!S->resolvePendingReplacement(Choice::Discard, m));
    CLO3D_CHECK(S->lastReplaceStatus() == RS::StaleConfirmation && m.rfind("STALE_CONFIRMATION", 0) == 0);
    CLO3D_CHECK(instanceName() == "S4 edited again" && S->documentGeneration() == gen && !S->replacementPending());
    // No question open: an answer does nothing.
    CLO3D_CHECK(!S->resolvePendingReplacement(Choice::Discard, m) && m.rfind("NO_PENDING_CONFIRMATION", 0) == 0);
    CLO3D_CHECK(instanceName() == "S4 edited again");
    // Garment switch with unsaved changes: refused with the question, the outfit stays.
    CLO3D_CHECK(!S->selectGarment(GarmentKind::Jeans, true) && S->isOutfit() && S->status().rfind("UNSAVED_CHANGES", 0) == 0);
    CLO3D_CHECK(S->resolvePendingReplacement(Choice::Cancel, m) && S->isOutfit());
    std::printf("SCENARIO 4 pending question + repeated requests: refused, stale answer refused: PASS\n");
}

void scenarioStaleCompletion() {
    freshTee("S5 outfit");
    // a) construction edit while a build is held: its result is discarded.
    heldBuild(1);
    const std::string installed = S->installedBuildKey();
    const uint64_t stale0 = S->staleJobResultsDiscarded();
    place(0.01);
    CLO3D_CHECK(S->patternBuildStale());
    gate.release(1);
    settle();
    CLO3D_CHECK(S->staleJobResultsDiscarded() == stale0 + 1 && S->status().rfind("Discarded a background", 0) == 0);
    CLO3D_CHECK(S->installedBuildKey() == installed && S->patternBuildStale());
    // b) render-only edit while a build is held: the result still belongs to the document and is installed.
    heldBuild(1);
    rename("S5 renamed during build");
    CLO3D_CHECK(!S->patternBuildStale());
    gate.release(1);
    settle();
    CLO3D_CHECK(S->staleJobResultsDiscarded() == stale0 + 1 && S->installedBuildKey() == S->currentBuildKey() && !S->patternBuildStale());
    std::printf("SCENARIO 5 stale completion: construction edit -> discarded (count %llu), rename -> installed: PASS\n",
                static_cast<unsigned long long>(S->staleJobResultsDiscarded() - stale0));
}

void scenarioSave() {
    freshTee("S6 outfit");
    rename("S6 saved tee");
    heldBuild(1);
    const std::string path = savePath("s6.clo3d.json");
    const uint64_t epoch = S->documentEpoch();
    const auto t0 = std::chrono::steady_clock::now();
    saveAs(path);
    std::printf("PERF save_ms=%.1f\n", msSince(t0));
    CLO3D_CHECK(S->documentEpoch() == epoch + 1);
    doc::GarmentDocument disk;
    CLO3D_CHECK(doc::loadFromFile(path, disk).valid && doc::toJson(disk) == doc::toJson(S->garmentDocument()));
    gate.release(1);
    settle();   // the build completing does not touch the document or its saved state
    CLO3D_CHECK(!S->documentDirty() && S->installedBuildKey() == S->currentBuildKey());
    CLO3D_CHECK(doc::loadFromFile(path, disk).valid && doc::toJson(disk) == doc::toJson(S->garmentDocument()));
    rename("S6 edited after save");
    CLO3D_CHECK(S->documentDirty());
    // Save and continue: writes the open state to its own path, then replaces.
    std::string m;
    CLO3D_CHECK(!S->newOutfitDocument("S6 next", tee(), m, true));
    CLO3D_CHECK(S->resolvePendingReplacement(Choice::Save, m));
    CLO3D_CHECK(S->garmentDocument().name == "S6 next");
    CLO3D_CHECK(doc::loadFromFile(path, disk).valid && disk.instances.front().garment.name == "S6 edited after save");
    settle();
    // Never saved: Save needs a path (question stays); a failing save keeps the question and the document.
    rename("S6 next edited");
    CLO3D_CHECK(!S->newOutfitDocument("S6 after", tee(), m, true));
    CLO3D_CHECK(!S->resolvePendingReplacement(Choice::Save, m) && S->lastReplaceStatus() == RS::SavePathRequired && S->replacementPending());
    const std::string before = docJson();
    CLO3D_CHECK(!S->resolvePendingReplacement(Choice::Save, m, tmpDir));   // a directory: cannot be written as a file
    CLO3D_CHECK(S->lastReplaceStatus() == RS::SaveFailed && m.rfind("SAVE_FAILED", 0) == 0 && S->replacementPending());
    CLO3D_CHECK(docJson() == before && S->documentDirty() && S->garmentDocument().name == "S6 next");
    CLO3D_CHECK(S->resolvePendingReplacement(Choice::Cancel, m));
    std::printf("SCENARIO 6 save during build, save-and-continue, path required, failed save: PASS\n");
}

void scenarioFailures() {
    // Cancel a running build: the document is untouched; the installed fit (same state) stays current.
    freshTee("S7 outfit");
    rename("S7 tee");
    heldBuild(0);
    const std::string before = docJson();
    const uint64_t rev = S->garmentDocument().revision;
    const auto t0 = std::chrono::steady_clock::now();
    S->cancelDocumentOutfitBuild();
    while (S->documentOutfitJob().busy()) std::this_thread::yield();
    std::printf("PERF cancel_request_to_stopped_ms=%.2f\n", msSince(t0));
    S->advance(1.0f / 60.0f);
    CLO3D_CHECK(S->status() == "Outfit build cancelled" && docJson() == before && S->garmentDocument().revision == rev && S->documentDirty());
    CLO3D_CHECK(!S->patternBuildStale());
    // A refused plan (no visible garment): nothing installed is cleared, the document is not changed by the attempt.
    const size_t parts = S->outfitResult().parts.size();
    const std::string installed = S->installedBuildKey();
    CLO3D_CHECK(command({{"op", "set_garment_visibility"}, {"instance", "g1"}, {"visible", false}}));
    const std::string hidden = docJson();
    std::string m;
    CLO3D_CHECK(!S->buildPatternNow(m));
    std::printf("REFUSED plan: %s\n", m.c_str());
    CLO3D_CHECK(!S->outfitPlanError().empty() && S->outfitResult().parts.size() == parts && S->installedBuildKey() == installed);
    CLO3D_CHECK(docJson() == hidden && S->patternBuildStale() && !S->documentOutfitJob().busy());
    std::string um;
    CLO3D_CHECK(S->undoDocument(um));   // back to the visible state: the installed fit matches again, no rebuild
    CLO3D_CHECK(!S->patternBuildStale() && !S->documentOutfitJob().busy());
    // Missing file with unsaved changes: refused before anything is asked; nothing replaced, still dirty.
    const uint64_t gen = S->documentGeneration();
    const std::string dirtyState = docJson();
    CLO3D_CHECK(!S->openProjectDocument(savePath("does_not_exist.clo3d.json"), m));
    CLO3D_CHECK(S->lastReplaceStatus() == RS::Failed && !S->replacementPending());
    CLO3D_CHECK(docJson() == dirtyState && S->documentDirty() && S->documentGeneration() == gen);
    // A file that is valid when asked but gone when answered: Discard -> the load fails -> nothing replaced.
    const std::string vanishing = savePath("vanishing.clo3d.json");
    std::filesystem::copy_file(savePath("s2.clo3d.json"), vanishing, std::filesystem::copy_options::overwrite_existing);
    CLO3D_CHECK(!S->openProjectDocument(vanishing, m) && S->lastReplaceStatus() == RS::NeedsConfirmation);
    std::filesystem::remove(vanishing);
    CLO3D_CHECK(!S->resolvePendingReplacement(Choice::Discard, m));
    CLO3D_CHECK(S->lastReplaceStatus() == RS::Failed && docJson() == dirtyState && S->documentDirty() && S->documentGeneration() == gen);
    // Corrupt file on a clean document: refused, nothing replaced.
    saveAs(savePath("s7.clo3d.json"));
    const std::string corrupt = savePath("corrupt.clo3d.json");
    { std::ofstream f(corrupt); f << "{\"schemaVersion\": 4, \"garmentKind\": \"outfit\", \"instances\": [ { broken"; }
    const std::string clean = docJson();
    CLO3D_CHECK(!S->openProjectDocument(corrupt, m) && S->lastReplaceStatus() == RS::Failed);
    std::printf("CORRUPT load refused: %s\n", m.c_str());
    CLO3D_CHECK(docJson() == clean && !S->documentDirty() && S->documentGeneration() == gen);
    // Rejected command: revision, dirty flag and document state unchanged.
    const uint64_t epoch = S->documentEpoch();
    CLO3D_CHECK(!command({{"op", "rename_garment"}, {"instance", "g9"}, {"name", "x"}}));
    CLO3D_CHECK(docJson() == clean && !S->documentDirty() && S->documentEpoch() == epoch);
    std::printf("SCENARIO 7 cancel, refused plan, invalid / corrupt replacement, rejected command: PASS "
                "(a failing background fit could not be induced deterministically: not reproduced)\n");
}

void scenarioUndoRedo() {
    freshTee("S8 outfit");
    std::string m;
    const uint64_t reuse0 = S->historyStepsReusingFit(), rebuild0 = S->historyStepsRebuilding();
    // Render-only: rename, undo -> no rebuild.
    rename("S8 renamed");
    auto t0 = std::chrono::steady_clock::now();
    CLO3D_CHECK(S->undoDocument(m));
    const double undoRender = msSince(t0);
    CLO3D_CHECK(!S->documentOutfitJob().busy() && !S->patternBuildStale() && instanceName() != "S8 renamed");
    t0 = std::chrono::steady_clock::now();
    CLO3D_CHECK(S->redoDocument(m));
    const double redoRender = msSince(t0);
    CLO3D_CHECK(!S->documentOutfitJob().busy() && instanceName() == "S8 renamed");
    // Construction edit not built yet: undo returns to the installed state -> no rebuild, current again.
    place(0.01);
    CLO3D_CHECK(S->patternBuildStale());
    t0 = std::chrono::steady_clock::now();
    CLO3D_CHECK(S->undoDocument(m));
    const double undoUnbuilt = msSince(t0);
    CLO3D_CHECK(!S->documentOutfitJob().busy() && !S->patternBuildStale());
    // Redo of a construction change: the installed fit does not match -> rebuilt (in the background).
    t0 = std::chrono::steady_clock::now();
    CLO3D_CHECK(S->redoDocument(m));
    const double redoConstruction = msSince(t0);
    CLO3D_CHECK(S->documentOutfitJob().busy() || S->documentOutfitPending());
    CLO3D_CHECK(!S->patternBuildStale());   // building exactly this state
    settle();
    const std::string placedKey = S->currentBuildKey();
    CLO3D_CHECK(S->installedBuildKey() == placedKey);
    t0 = std::chrono::steady_clock::now();
    CLO3D_CHECK(S->buildPatternNow(m));   // the phase 13 cost of EVERY undo / redo: a full rebuild start
    const double fullRebuildStart = msSince(t0);
    settle();
    CLO3D_CHECK(S->installedBuildKey() == placedKey);
    gate.hold(1, true);
    t0 = std::chrono::steady_clock::now();
    CLO3D_CHECK(S->undoDocument(m));
    const double undoConstruction = msSince(t0);
    gate.expectArrival(1);
    gate.hold(1, false);
    CLO3D_CHECK(S->documentOutfitJob().busy() && !S->patternBuildStale());   // building exactly this state
    // Redo during that build: the installed fit is the redo target -> no rebuild; the build is stopped and discarded.
    const uint64_t stale0 = S->staleJobResultsDiscarded();
    CLO3D_CHECK(S->redoDocument(m));
    CLO3D_CHECK(!S->patternBuildStale() && S->currentBuildKey() == placedKey);
    settle();
    CLO3D_CHECK(S->staleJobResultsDiscarded() == stale0 + 1 && S->installedBuildKey() == placedKey);
    const uint64_t reuses = S->historyStepsReusingFit() - reuse0, rebuilds = S->historyStepsRebuilding() - rebuild0;
    std::printf("UNDO history steps reusing the fit=%llu rebuilding=%llu\n", static_cast<unsigned long long>(reuses),
                static_cast<unsigned long long>(rebuilds));
    CLO3D_CHECK(reuses == 4 && rebuilds == 2);
    std::printf("PERF undo_render_only_ms=%.2f redo_render_only_ms=%.2f undo_to_installed_state_ms=%.2f redo_construction_rebuild_start_ms=%.1f "
                "undo_construction_rebuild_start_ms=%.1f full_rebuild_start_ms=%.1f (phase 13: every undo / redo started a full rebuild)\n",
                undoRender, redoRender, undoUnbuilt, redoConstruction, undoConstruction, fullRebuildStart);
    std::printf("SCENARIO 8 undo/redo invalidation: render-only and return-to-installed reuse the fit, construction rebuilds: PASS\n");
}

// Seeded random interleavings. Invariants after every step:
//   A  a replacement request on a document with unsaved changes never changes it (only an explicit answer can);
//   B  a stale or missing answer never replaces;
//   C  the 3D garment is reported current only if it was built from this exact state (or a build for it runs);
//   D  a rejected command changes neither revision, dirty flag nor document;
//   F  a clean document with a path equals the file (after a save in this run).
void stress(int steps, unsigned seed) {
    freshTee("Stress outfit");
    std::mt19937 rng(seed);
    const std::string savePathStress = savePath("stress.clo3d.json");
    const std::string openPath = savePath("s2.clo3d.json");
    int counts[13] = {};
    int replacedByAnswer = 0, refusedRequests = 0;
    bool savedHere = false;
    auto checkBuildState = [&]() {
        if (S->documentOutfitJob().busy() || S->documentOutfitPending()) return;   // only when no build is in flight
        const bool matches = !S->installedBuildKey().empty() && S->installedBuildKey() == S->currentBuildKey();
        if (S->isOutfit() && !S->outfitPlanError().empty() && !matches) { CLO3D_CHECK(S->patternBuildStale()); return; }
        if (S->isOutfit()) CLO3D_CHECK(S->patternBuildStale() == !matches);
    };
    for (int step = 0; step < steps; ++step) {
        const int a = static_cast<int>(rng() % 13);
        ++counts[a];
        const std::string before = docJson();
        const uint64_t gen = S->documentGeneration();
        const bool unsaved = S->hasUnsavedChanges();
        const bool pendingBefore = S->replacementPending();
        std::string m;
        switch (a) {
            case 0: if (S->isOutfit()) rename("stress " + std::to_string(step)); break;
            case 1: if (S->isOutfit()) place(0.01 * static_cast<double>(rng() % 3)); break;
            case 2: if (S->isOutfit() && !S->documentOutfitJob().busy()) {
                        if (rng() % 2) heldBuild(1); else { S->buildPatternNow(m); settle(); }
                    } break;
            case 3: if (gate.waiting()) { gate.release(1); settle(); } break;
            case 4: if (S->canUndoDocument()) S->undoDocument(m); break;
            case 5: if (S->canRedoDocument()) S->redoDocument(m); break;
            case 6: case 7: {
                const bool ok = a == 6 ? S->newOutfitDocument("Stress " + std::to_string(step), tee(), m, true) : S->openProjectDocument(openPath, m);
                (void)pendingBefore;
                if (unsaved) {   // A: asked or refused, never replaced
                    CLO3D_CHECK(!ok && docJson() == before && S->documentGeneration() == gen);
                    ++refusedRequests;
                } else {
                    CLO3D_CHECK(ok && S->documentGeneration() == gen + 1);
                }
                break;
            }
            case 8: {
                if (!S->replacementPending()) { CLO3D_CHECK(!S->resolvePendingReplacement(Choice::Discard, m) && docJson() == before); break; }
                const bool stale = S->pendingReplacementStale();
                const int c = static_cast<int>(rng() % 3);
                const Choice ch = c == 0 ? Choice::Cancel : c == 1 ? Choice::Discard : Choice::Save;
                const bool ok = S->resolvePendingReplacement(ch, m, savePathStress);
                if (ch == Choice::Cancel) CLO3D_CHECK(ok && docJson() == before && S->documentGeneration() == gen);
                else if (stale) CLO3D_CHECK(!ok && docJson() == before && S->documentGeneration() == gen);   // B
                else if (ok) { CLO3D_CHECK(S->documentGeneration() == gen + 1); ++replacedByAnswer; }
                if (ch == Choice::Save && ok) savedHere = false;   // the saved document was replaced
                break;
            }
            case 9: S->cancelDocumentOutfitBuild(); break;
            case 10: if (S->isOutfit() && S->hasActiveDocument()) {
                         CLO3D_CHECK(S->saveProjectDocument(savePathStress, m));
                         savedHere = true;
                     } break;
            case 11: S->advance(1.0f / 60.0f); S->advance(1.0f / 60.0f); break;
            case 12: {
                const uint64_t rev = S->garmentDocument().revision;
                const bool dirty = S->documentDirty();
                CLO3D_CHECK(!command({{"op", "set_garment_placement"}, {"instance", "g9"}, {"dz", 0.0}}));   // D
                CLO3D_CHECK(S->garmentDocument().revision == rev && S->documentDirty() == dirty && docJson() == before);
                break;
            }
        }
        // Builds started implicitly (undo, New, Open) run freely: let them finish so every step starts from a known state.
        if (S->documentOutfitJob().busy() && !gate.waiting()) settle();
        if (S->documentOutfitJob().state() == DocumentOutfitJob::State::Cancelled) S->advance(1.0f / 60.0f);
        if (S->documentPath() != savePathStress) savedHere = false;
        if (savedHere && !S->documentDirty()) {   // F
            doc::GarmentDocument disk;
            CLO3D_CHECK(doc::loadFromFile(savePathStress, disk).valid);
            CLO3D_CHECK(doc::lifecycle::buildKey(disk) == S->currentBuildKey() && disk.revision == S->garmentDocument().revision &&
                        disk.name == S->garmentDocument().name);
        }
        checkBuildState();   // C
    }
    if (gate.waiting()) { gate.release(1); settle(); }
    if (S->documentOutfitJob().busy()) settle();
    std::printf("STRESS seed=%u steps=%d rename=%d place=%d build=%d release=%d undo=%d redo=%d new=%d open=%d answer=%d cancel=%d save=%d "
                "frames=%d rejected=%d | requests refused=%d replaced-by-answer=%d stale-results=%llu\n",
                seed, steps, counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], counts[6], counts[7], counts[8], counts[9],
                counts[10], counts[11], counts[12], refusedRequests, replacedByAnswer,
                static_cast<unsigned long long>(S->staleJobResultsDiscarded()));
}

}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    tmpDir = (std::filesystem::temp_directory_path() / "clo3d_test_desktop_lifecycle").generic_string();
    std::filesystem::remove_all(tmpDir);
    std::filesystem::create_directories(tmpDir);
    // Never destroyed: the session owns GL-capable members; the process exits with no build running.
    S = new SimulationSession();
    std::string err;
    const auto t0 = std::chrono::steady_clock::now();
    CLO3D_CHECK(S->initialize(err));
    std::printf("INIT ms=%.0f (registered tee document open, clean=%d)\n", msSince(t0), S->documentDirty() ? 0 : 1);
    S->setDocumentJobTestHook([](const char* point, const DocumentOutfitJob& job) { gate.hook(point, job); });

    scenarioDirtyRebuildNew();
    scenarioDirtyRebuildOpen();
    scenarioCleanRebuildNewOpen();
    scenarioRepeatedRequests();
    scenarioStaleCompletion();
    scenarioSave();
    scenarioFailures();
    scenarioUndoRedo();
    const auto ts = std::chrono::steady_clock::now();
    stress(400, 1405u);
    stress(400, 20261206u);
    std::printf("PERF stress_total_s=%.1f\n", msSince(ts) / 1000.0);
    CLO3D_CHECK(!S->documentOutfitJob().busy());
    std::filesystem::remove_all(tmpDir);
    std::printf("test_desktop_document_lifecycle PASSED\n");
    std::fflush(stdout);
    std::_Exit(0);   // skip static / member destruction (no GL context)
}
