// Settings outside the garment document, and recovery of unsaved work, on the REAL desktop sessions (phase 15;
// docs/engineering/EDITING_LIFECYCLE_AND_RECOVERY.md). No window, no GL context; background work is held by hooks, never
// by sleeping.
//   1. edits, undo / redo, saving                 4. closing, with settings and a document unsaved
//   2. loading an outfit file, all or nothing     5. footwear builds: failure, cancellation, replacement while running
//   3. stale answers                              6. recovery copies: write, abandon, restore, changed / missing files
//   7. seeded stress against a plain model        8. the school uniform's settings (phase 16)
#include <cstring>
#include <glad/glad.h>
#include <atomic>
#include <iostream>
#include <random>
#include "EditingContexts.h"
#include "RecoverySession.h"
#include "cpp/core/TestCheck.h"

using namespace clo3d;
using namespace clo3d::ui;
using nlohmann::json;
using C = EditingContexts;
using Choice = C::Choice;
namespace fs = std::filesystem;

namespace {
SimulationSession* S;
FootwearSession* F;
AccessoriesSession* A;
C* ctx;
std::string dir;

std::string at(const char* n) { return dir + "/" + n; }
json fileJson(const std::string& p) { std::string b; CLO3D_CHECK(readFileBytes(p, b)); return json::parse(b); }
std::array<std::string, 3> all() { ctx->observe(true); return {ctx->content(C::Saree), ctx->content(C::Footwear), ctx->content(C::Accessories)}; }
bool has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }

void saree(float width) { S->outfit().design.borderWidth = width; ctx->observe(true); }
void heel(float h) { F->definition().heel.heelHeight = h; ctx->observe(true); }
void bangle() { A->selectWorkingKind(AccessoryKind::Bangle); A->addWorkingItem(); ctx->observe(true); }
void editDocument(const char* name) {
    std::string m;
    if (!S->isOutfit()) CLO3D_CHECK(S->newOutfitDocument("Doc", json::array({{{"style", "fitted_tee"}, {"layer", 0}}}), m, false));
    CLO3D_CHECK(S->applyDesignCommand({{"op", "rename_garment"}, {"instance", "g1"}, {"name", name}}, m));
    CLO3D_CHECK(S->hasUnsavedChanges());
}
// Without "construction": a record of the last build, renewed whenever the document is built.
std::string docText() { json j = doc::toJson(S->garmentDocument()); j.erase("construction"); return j.dump(); }

// Everything clean, nothing open.
void fresh() {
    std::string m;
    if (ctx->pending()) ctx->resolve(Choice::Cancel, m);
    if (S->replacementPending()) S->resolvePendingReplacement(Choice::Cancel, m);
    if (!S->selectGarment(GarmentKind::SetInSleeveTee, false)) CLO3D_CHECK(S->resolvePendingReplacement(Choice::Discard, m));
    S->outfit() = OutfitDefinition{};
    S->uniformConfig() = SchoolUniformConfig{};
    S->uniformStyle() = SchoolUniformRenderStyle{};
    F->setJobTestHook({});
    F->apply(FootwearDefinition{});
    A->clear();
    ctx->attach(*S, F, A);
    CLO3D_CHECK(!ctx->anyDirty() && !S->hasUnsavedChanges());
}

void edits() {
    fresh();
    std::string m;
    const auto start = all();
    saree(0.123f);
    CLO3D_CHECK(ctx->dirtyMask() == C::bit(C::Saree));
    F->apply(FootwearDefinition::make(FootwearKind::StilettoPump, SockStyle::None));
    ctx->observe(true);
    heel(0.071f);
    bangle();
    CLO3D_CHECK(ctx->dirtyMask() == (C::kAll & ~C::bit(C::Uniform)));   // the uniform: uniformSettings()
    // Choosing another product replaces the whole definition: undo brings the edited one back.
    const std::string edited = ctx->content(C::Footwear);
    F->select(FootwearKind::SchoolShoe, SockStyle::None);
    CLO3D_CHECK(ctx->undo(C::Footwear, m) && ctx->content(C::Footwear) == edited && F->definition().heel.heelHeight == 0.071f);
    CLO3D_CHECK(ctx->redo(C::Footwear, m) && F->definition().kind == FootwearKind::SchoolShoe && ctx->undo(C::Footwear, m));
    A->clear();
    CLO3D_CHECK(ctx->undo(C::Accessories, m) && A->definitions().size() == 1 && A->worn().size() == 1);
    const auto done = all();
    int steps[3] = {};
    for (C::Kind k : {C::Saree, C::Footwear, C::Accessories}) while (ctx->undo(k, m)) ++steps[k];
    CLO3D_CHECK(all() == start && !ctx->anyDirty());
    for (C::Kind k : {C::Saree, C::Footwear, C::Accessories}) for (int i = 0; i < steps[k]; ++i) CLO3D_CHECK(ctx->redo(k, m));
    CLO3D_CHECK(all() == done);

    // One complete file; a different file at the path is kept.
    std::ofstream(at("mine.txt")) << "someone else's notes";
    CLO3D_CHECK(ctx->saveOutfit(at("mine.txt"), m) && has(m, "kept as") && !ctx->anyDirty());
    CLO3D_CHECK(fs::exists(at("mine.txt") + ".history/kept-file-1"));
    const json j = fileJson(at("mine.txt"));
    CLO3D_CHECK(j["format"] == "clo3d.saree_outfit" && j["footwear"].dump() == done[1] && j["accessories"]["items"].size() == 1);
    // Saving again over its own file keeps nothing more; undo past the save is a change again.
    saree(0.05f);
    CLO3D_CHECK(ctx->saveOutfit(at("mine.txt"), m) && !has(m, "kept as"));
    CLO3D_CHECK(ctx->undo(C::Saree, m) && ctx->dirty(C::Saree));
    // The footwear part alone: the rest of the file stays; a file that is not an outfit is refused untouched.
    heel(0.09f);
    json before = fileJson(at("mine.txt"));
    CLO3D_CHECK(ctx->saveIntoOutfit(C::Footwear, at("mine.txt"), m) && !ctx->dirty(C::Footwear) && ctx->dirty(C::Saree));
    json after = fileJson(at("mine.txt"));
    CLO3D_CHECK(before["footwear"] != after["footwear"]);
    before.erase("footwear"); after.erase("footwear");
    CLO3D_CHECK(before == after);
    std::ofstream(at("bad.json")) << "[1,2";
    heel(0.08f);
    CLO3D_CHECK(!ctx->saveIntoOutfit(C::Footwear, at("bad.json"), m) && ctx->dirty(C::Footwear));
    // A failed save changes nothing.
    CLO3D_CHECK(!ctx->saveOutfit(dir, m) && ctx->dirty(C::Footwear) && ctx->dirty(C::Saree));
    CLO3D_CHECK(ctx->saveOwn(C::Footwear, at("shoe.json"), m) && ctx->path(C::Footwear) == at("shoe.json") && !ctx->dirty(C::Footwear));
}

// An outfit file with its own saree, footwear and accessories.
std::string outfitFile(const char* n, float width) {
    fresh();
    std::string m;
    saree(width);
    F->apply(FootwearDefinition::make(FootwearKind::FlipFlop, SockStyle::None));
    bangle();
    bangle();
    CLO3D_CHECK(ctx->saveOutfit(at(n), m));
    return at(n);
}

void loading() {
    std::string m;
    const std::string file = outfitFile("load.json", 0.031f);
    const auto stored = all();
    fresh();
    saree(0.15f);
    heel(0.05f);
    editDocument("mine");
    const auto mine = all();
    const std::string doc = docText();
    auto untouched = [&] { return all() == mine && docText() == doc && S->hasUnsavedChanges() && ctx->dirty(C::Saree) && ctx->dirty(C::Footwear); };
    // Asked about the settings, then about the document; cancelling either changes nothing at all.
    CLO3D_CHECK(!ctx->loadOutfit(file, m) && has(m, "UNSAVED_CHANGES") && has(m, "Saree outfit, Footwear") && untouched());
    CLO3D_CHECK(!ctx->loadOutfit(file, m) && has(m, "CONFIRMATION_PENDING"));
    CLO3D_CHECK(ctx->resolve(Choice::Cancel, m) && untouched());
    CLO3D_CHECK(!ctx->loadOutfit(file, m) && !ctx->resolve(Choice::Discard, m) && S->replacementPending() && untouched());
    CLO3D_CHECK(S->resolvePendingReplacement(Choice::Cancel, m) && untouched());
    // The Discard given above is not remembered.
    CLO3D_CHECK(!ctx->loadOutfit(file, m) && ctx->pending());
    // Save both and continue: files written, then everything in the outfit file arrives together.
    auto t = ctx->saveTargets();
    CLO3D_CHECK(t.size() == 1 && t[0].wholeOutfit);
    t[0].path = dir;   // cannot be written
    CLO3D_CHECK(!ctx->resolve(Choice::Save, m, t) && has(m, "SAVE_FAILED") && ctx->pending() && untouched());
    t[0].path = at("mine_saved.json");
    CLO3D_CHECK(!ctx->resolve(Choice::Save, m, t) && !ctx->pending() && S->replacementPending());
    CLO3D_CHECK(S->resolvePendingReplacement(Choice::Save, m, at("mine_doc.clo3d.json")) && has(m, "with footwear, with accessories"));
    CLO3D_CHECK(all() == stored && !ctx->anyDirty() && !S->hasUnsavedChanges() && S->garmentKind() == GarmentKind::SareeOutfit);
    S->cancelOutfitBuild();
    CLO3D_CHECK(fileJson(at("mine_saved.json"))["footwear"].dump() == mine[1]);
    doc::GarmentDocument d;
    CLO3D_CHECK(doc::loadFromFile(at("mine_doc.clo3d.json"), d).valid && d.instances.front().garment.name == "mine");
    // Broken files: nothing changes, nothing is asked. A broken part: reported, the current one stays.
    fresh();
    F->apply(FootwearDefinition::make(FootwearKind::SchoolShoe, SockStyle::None));
    ctx->observe(true);
    const auto now = all();
    CLO3D_CHECK(!ctx->loadOutfit(at("bad.json"), m) && !ctx->loadOutfit(at("none.json"), m) && !ctx->loadOwn(C::Footwear, at("bad.json"), m) &&
                !ctx->loadOwn(C::Accessories, at("bad.json"), m) && all() == now && !ctx->pending());
    json j = fileJson(file);
    j["footwear"] = {{"format", "something else"}};
    j["accessories"]["items"].push_back({{"kind", "crown"}});
    std::ofstream(at("part.json")) << j.dump();
    CLO3D_CHECK(ctx->loadOutfit(at("part.json"), m) && has(m, "footwear not loaded") && has(m, "skipped"));
    CLO3D_CHECK(all()[1] == now[1] && ctx->dirty(C::Footwear) && A->definitions().size() == 2);
    S->cancelOutfitBuild();
    // Only what is replaced is asked about.
    fresh();
    CLO3D_CHECK(ctx->saveOwn(C::Accessories, at("acc.json"), m));
    saree(0.2f);
    CLO3D_CHECK(ctx->loadOwn(C::Accessories, at("acc.json"), m) && ctx->dirty(C::Saree));
}

void staleAnswers() {
    std::string m;
    const std::string file = outfitFile("stale.json", 0.041f);
    for (Choice c : {Choice::Discard, Choice::Save}) {   // edited after the question
        fresh();
        saree(0.11f);
        CLO3D_CHECK(!ctx->loadOutfit(file, m));
        saree(0.12f);
        CLO3D_CHECK(ctx->pendingStale() && !ctx->resolve(c, m) && has(m, "STALE_CONFIRMATION"));
        CLO3D_CHECK(S->outfit().design.borderWidth == 0.12f && ctx->dirty(C::Saree) && !ctx->pending());
    }
    // Edited between the answer about the settings and the answer about the document: asked again.
    fresh();
    saree(0.11f);
    editDocument("d");
    CLO3D_CHECK(!ctx->loadOutfit(file, m) && !ctx->resolve(Choice::Discard, m) && S->replacementPending());
    saree(0.13f);
    CLO3D_CHECK(!S->resolvePendingReplacement(Choice::Discard, m) && ctx->pending() && S->outfit().design.borderWidth == 0.13f && S->hasUnsavedChanges());
    ctx->resolve(Choice::Cancel, m);
    CLO3D_CHECK(!ctx->resolve(Choice::Discard, m) && has(m, "NO_PENDING"));
}

void closing() {
    std::string m;
    for (unsigned mask = 0; mask < 16; ++mask) {
        fresh();
        if (mask & 1) saree(0.17f);
        if (mask & 2) { F->apply(FootwearDefinition::make(FootwearKind::Sneaker, SockStyle::None)); ctx->observe(true); }
        if (mask & 4) bangle();
        if (mask & 8) editDocument("closing");
        const auto work = all();
        bool closed = false;
        auto close = [&] { return ctx->request("Close", C::kAll, true, [&](std::string&) { closed = true; return true; }, m); };
        for (int i = 0; i < 3; ++i) close();
        CLO3D_CHECK(closed == (mask == 0) && all() == work);
        if (mask == 0) continue;
        if (mask & 7) {
            const auto t = ctx->saveTargets();
            CLO3D_CHECK(t.size() == ((mask & 1) ? 1u : ((mask >> 1) & 1u) + ((mask >> 2) & 1u)));
            std::vector<C::SaveTarget> to = t;
            for (auto& x : to) x.path = at(("close" + std::to_string(mask) + "_" + std::to_string(x.kind) + ".json").c_str());
            ctx->resolve(Choice::Save, m, to);
            for (const auto& x : to) {
                const json j = fileJson(x.path);
                if (mask & 2 && (x.wholeOutfit || x.kind == C::Footwear)) CLO3D_CHECK((x.wholeOutfit ? j["footwear"] : j).dump() == work[1]);
                if (mask & 4 && (x.wholeOutfit || x.kind == C::Accessories)) CLO3D_CHECK((x.wholeOutfit ? j["accessories"] : j).dump() == work[2]);
            }
        }
        CLO3D_CHECK(closed == !(mask & 8));
        if (mask & 8) CLO3D_CHECK(S->resolvePendingReplacement(Choice::Discard, m) && closed);
    }
}

void footwearBuilds() {
    fresh();
    std::mutex mu;
    std::condition_variable cv;
    bool arrived = false, go = false, fail = false;
    F->setJobTestHook([&](const char* point, const FootwearBuildJob::Run& job) {
        if (std::strcmp(point, "begin") != 0) return;
        std::unique_lock<std::mutex> l(mu);
        arrived = true;
        cv.notify_all();
        while (!go && !job.cancelRequested()) cv.wait_for(l, std::chrono::milliseconds(1));
        if (fail) throw std::runtime_error("injected footwear failure");
    });
    auto held = [&] { std::unique_lock<std::mutex> l(mu); cv.wait(l, [&] { return arrived; }); arrived = false; };
    auto poll = [&] { while (F->busy()) std::this_thread::yield(); F->advance(1.0f / 60.0f, S->motion(), S->bodyMesh()); };
    // A build that throws is reported; the application and the edited settings survive.
    fail = go = true;
    F->apply(FootwearDefinition::make(FootwearKind::SchoolShoe, SockStyle::None));
    const std::string edited = all()[1];
    poll();
    CLO3D_CHECK(has(F->status(), "injected footwear failure") && all()[1] == edited && ctx->dirty(C::Footwear) && !F->build().assembly.ok);
    // Replaced while running: only the second one appears.
    { std::lock_guard<std::mutex> l(mu); fail = go = false; arrived = false; }
    F->apply(FootwearDefinition::make(FootwearKind::FlipFlop, SockStyle::None));
    held();
    F->apply(FootwearDefinition::make(FootwearKind::Sneaker, SockStyle::None));
    held();
    { std::lock_guard<std::mutex> l(mu); go = true; }
    poll();
    CLO3D_CHECK(F->build().assembly.ok && F->build().definition.kind == FootwearKind::Sneaker);
    // Cancelled: the shoes on the avatar stay.
    { std::lock_guard<std::mutex> l(mu); go = false; arrived = false; }
    F->apply(FootwearDefinition::make(FootwearKind::StilettoPump, SockStyle::None));
    held();
    F->cancelBuild();
    poll();
    CLO3D_CHECK(has(F->status(), "cancelled") && F->build().definition.kind == FootwearKind::Sneaker);
    F->setJobTestHook({});
}

size_t copies(const std::string& d) { size_t n = 0; for (const auto& e : fs::directory_iterator(d)) n += e.path().extension() == recovery::kExtension; return n; }

void recoveryCopies() {
    fresh();
    std::string m, e;
    const std::string rd = at("recovery");
    CLO3D_CHECK(ctx->saveOwn(C::Footwear, at("rec_shoe.json"), m));
    editDocument("saved name");
    CLO3D_CHECK(S->saveProjectDocument(at("rec.clo3d.json"), m));
    auto abandon = [&](bool changeFiles) {   // work, then the process "ends" without closing
        RecoverySession r;
        CLO3D_CHECK(r.start(*S, *ctx, rd, 5.0, e));
        const auto before = r.offers().size();
        r.tick(100.0);
        CLO3D_CHECK(!r.hasCopy() && copies(rd) == before);   // nothing unsaved
        editDocument("unsaved name");
        saree(changeFiles ? 0.18f : 0.19f);
        heel(changeFiles ? 0.045f : 0.066f);
        r.tick(101.0);
        CLO3D_CHECK(r.hasCopy());
        heel(changeFiles ? 0.046f : 0.067f);
        r.tick(103.0);   // too soon for another copy
        r.tick(106.5);
        r.tick(120.0);   // nothing new
        CLO3D_CHECK(r.writeNow("test"));
        if (changeFiles) { std::ofstream(at("rec.clo3d.json"), std::ios::app) << "\n"; fs::remove(at("rec_shoe.json")); }
    };
    abandon(false);
    const auto work = all();
    const std::string doc = docText();
    std::string onDisk, now;
    CLO3D_CHECK(readFileBytes(at("rec.clo3d.json"), onDisk) && copies(rd) == 1);
    {   // next start: offered; restored as unsaved work under its own name; project files untouched
        fresh();
        RecoverySession r;
        CLO3D_CHECK(r.start(*S, *ctx, rd, 5.0, e) && r.offers().size() == 1);
        const auto& o = r.offers()[0];
        CLO3D_CHECK(o.copy.readable && o.lines.size() == 3 && has(o.lines[0], "newer than"));
        heel(0.03f);   // work of this session is asked about first
        const auto mine = all();
        CLO3D_CHECK(!r.restore(0, m) && has(m, "UNSAVED_CHANGES") && all() == mine && r.offers().size() == 1);
        CLO3D_CHECK(ctx->resolve(Choice::Cancel, m) && !r.restore(0, m) && ctx->resolve(Choice::Discard, m));
        if (docText() != doc) std::cout << json::diff(json::parse(doc), json::parse(docText())).dump() << std::endl;
        CLO3D_CHECK(all() == work && docText() == doc && S->hasUnsavedChanges() && S->documentPath() == at("rec.clo3d.json"));
        CLO3D_CHECK(ctx->dirty(C::Saree) && ctx->dirty(C::Footwear) && !ctx->dirty(C::Accessories) && ctx->path(C::Footwear) == at("rec_shoe.json"));
        CLO3D_CHECK(readFileBytes(at("rec.clo3d.json"), now) && now == onDisk);
        CLO3D_CHECK(r.offers().empty() && copies(rd) == 1 && copies(rd + "/handled") == 1);   // the new session's own copy
        // Saving over the project keeps the version the work was based on; then no copy is left.
        CLO3D_CHECK(S->saveProjectDocument(S->documentPath(), m) && has(m, "kept as") && ctx->saveOutfit(at("rec_outfit.json"), m));
        r.tick(500.0);
        r.closeNormally();
        CLO3D_CHECK(copies(rd) == 0);
    }
    CLO3D_CHECK(ctx->saveOwn(C::Footwear, at("rec_shoe.json"), m));
    abandon(true);
    {   // the project changed and the shoe file is gone: restored without their names
        const auto work2 = all();
        fresh();
        RecoverySession r;
        CLO3D_CHECK(r.start(*S, *ctx, rd, 5.0, e) && r.offers().size() == 1);
        CLO3D_CHECK(r.offers()[0].lines.size() == 3 && has(r.offers()[0].lines[0], "was changed after this copy") && has(r.offers()[0].lines[2], "no longer exists"));
        CLO3D_CHECK(r.restore(0, m) && all() == work2 && S->documentPath().empty() && ctx->path(C::Footwear).empty());
        CLO3D_CHECK(!S->resolvePendingReplacement(Choice::Save, m) && S->hasUnsavedChanges());
        r.closeNormally();
    }
    {   // unreadable or meaningless copies are shown as such and change nothing
        fresh();
        const auto now3 = all();
        auto put = [&](const char* n, const std::string& b) { std::ofstream(rd + "/" + n + ".clo3d-recovery", std::ios::binary) << b; };
        put("a", recovery::encode("{\"saved_at\":1,\"saree\":{\"content\":{\"format\":\"x\"}}}"));
        put("b", recovery::encode("[]"));
        put("c", recovery::encode("{}").substr(0, 20));
        put("d", recovery::encode("{\"saved_at\":1,\"document\":{\"name\":\"n\",\"revision\":3,\"content\":{\"schema\":\"?\"}}}"));
        RecoverySession r;
        CLO3D_CHECK(r.start(*S, *ctx, rd, 5.0, e) && r.offers().size() == 4);
        for (size_t i = 0; i < 4; ++i) CLO3D_CHECK(!r.restore(i, m) && !m.empty());
        CLO3D_CHECK(all() == now3 && !S->hasUnsavedChanges() && !ctx->pending());
        while (!r.offers().empty()) CLO3D_CHECK(r.discard(0, m));
        CLO3D_CHECK(copies(rd) == 0);
    }
    {   // a write that fails is tried again; the session keeps working
        fresh();
        std::atomic<bool> diskFull{true};
        RecoverySession r;
        CLO3D_CHECK(r.start(*S, *ctx, rd, 5.0, e, [&](const fs::path& p, const std::string& b, std::string& err) {
            if (diskFull) { err = "disk full"; return false; }
            return atomicWriteFile(p, b, err);
        }));
        saree(0.2f);
        CLO3D_CHECK(!r.writeNow("test") && r.stats().lastError == "disk full" && copies(rd) == 0);
        r.tick(10.0);
        CLO3D_CHECK(!r.writeNow("test") && r.stats().failures >= 2 && copies(rd) == 0);
        diskFull = false;
        r.tick(20.0);   // no new edit: the failure alone is the reason to write again
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (r.stats().writes == 0 && std::chrono::steady_clock::now() < limit) std::this_thread::yield();
        CLO3D_CHECK(r.stats().writes == 1 && r.stats().lastError.empty() && copies(rd) == 1);
        r.closeNormally();
    }
}

// Random operations on all three settings; a plain model knows what each must contain and whether it is unsaved.
void stress(unsigned seed, int steps) {
    std::vector<std::string> files;
    std::vector<std::array<std::string, 3>> stored;
    for (int i = 0; i < 3; ++i) { files.push_back(outfitFile(("stress" + std::to_string(i) + ".json").c_str(), 0.01f * (i + 2))); stored.push_back(all()); }
    fresh();
    std::mt19937 rng(seed);
    std::array<std::string, 3> now = all(), saved = now;
    std::array<bool, 3> dirty{};
    int asked = 0, replaced = 0, kept = 0;
    std::string m;
    for (int i = 0; i < steps; ++i) {
        const int k = static_cast<int>(rng() % 3);
        const auto kind = static_cast<C::Kind>(k);
        switch (rng() % 7) {
            case 0: case 1: case 2:
                if (k == 0) saree(0.001f * static_cast<float>(1 + rng() % 150));
                else if (k == 1) heel(0.03f + 0.001f * static_cast<float>(rng() % 60));
                else if (A->definitions().size() < 4) bangle();
                else { A->clear(); ctx->observe(true); }
                now[k] = ctx->content(kind);
                break;
            case 3: if (rng() % 2) ctx->undo(kind, m); else ctx->redo(kind, m); now[k] = ctx->content(kind); break;
            case 4: CLO3D_CHECK(ctx->saveOwn(kind, at(("own" + std::to_string(k)).c_str()), m));
                    if (k == 0) saved = now; else saved[k] = now[k];
                    break;
            default: {
                const size_t f = rng() % files.size();
                const bool any = now != saved;
                const bool ok = ctx->loadOutfit(files[f], m);
                CLO3D_CHECK(ok == !any);
                bool loaded = ok;
                if (any) {
                    ++asked;
                    CLO3D_CHECK(all() == now);
                    const unsigned c = rng() % 4;
                    if (c == 0) { ctx->resolve(Choice::Cancel, m); ++kept; }
                    else if (c == 1) {   // edited after the question
                        saree(0.2f + 0.0001f * static_cast<float>(i));
                        now[0] = ctx->content(C::Saree);
                        CLO3D_CHECK(!ctx->resolve(rng() % 2 ? Choice::Discard : Choice::Save, m));
                        ++kept;
                    } else if (c == 2) { CLO3D_CHECK(ctx->resolve(Choice::Discard, m)); loaded = true; }
                    else {
                        auto t = ctx->saveTargets();
                        for (auto& x : t) { x.path = at(("answer" + std::to_string(x.kind)).c_str()); x.intoOutfit = x.wholeOutfit; }
                        CLO3D_CHECK(ctx->resolve(Choice::Save, m, t));
                        for (const auto& x : t) {   // what was unsaved is on disk
                            const json j = fileJson(x.path);
                            for (int q = 1; q < 3; ++q) if (x.wholeOutfit || x.kind == q) CLO3D_CHECK((x.wholeOutfit ? j[q == 1 ? "footwear" : "accessories"] : j).dump() == now[q]);
                            if (x.wholeOutfit) CLO3D_CHECK(j["design"] == json::parse(now[0])["design"]);
                        }
                        loaded = true;
                    }
                }
                if (loaded) { ++replaced; now = saved = stored[f]; S->cancelOutfitBuild(); }
            }
        }
        CLO3D_CHECK(all() == now && !ctx->pending());
        for (int q = 0; q < 3; ++q) { dirty[q] = now[q] != saved[q]; CLO3D_CHECK(ctx->dirty(static_cast<C::Kind>(q)) == dirty[q]); }
    }
    std::cout << "STRESS seed=" << seed << " steps=" << steps << " asked=" << asked << " replaced=" << replaced << " kept=" << kept << " lost=0\n";
}
} // namespace

// The school uniform's settings: saved, loaded, undone, asked about and recovered as the others (phase 16).
void uniformSettings() {
    fresh();
    std::string m, e;
    const std::string start = ctx->content(C::Uniform);
    auto skirt = [](float v) { S->uniformConfig().skirtLength = v; ctx->observe(true); };
    // Building a uniform is not a change of its settings.
    CLO3D_CHECK(S->selectGarment(GarmentKind::SchoolUniform, false));
    ctx->observe(true);
    CLO3D_CHECK(!ctx->anyDirty() && S->isSchoolUniform());
    skirt(0.51f);
    S->uniformConfig().tie = false;
    S->uniformConfig().collision = SchoolUniformConfig::Collision::ArmSideRule;
    S->uniformStyle().tieColor = Vec3{0.3f, 0.1f, 0.123456f};
    S->uniformStyle().tiePattern = 2;
    ctx->observe(true);
    CLO3D_CHECK(ctx->dirtyMask() == C::bit(C::Uniform));
    // Closing asks about them; the question can save them.
    bool closed = false;
    CLO3D_CHECK(!ctx->request("Close", C::kAll, true, [&](std::string&) { return closed = true; }, m) && has(m, "School uniform") && !closed);
    auto targets = ctx->saveTargets();
    CLO3D_CHECK(targets.size() == 1 && targets[0].kind == C::Uniform && !targets[0].wholeOutfit && !targets[0].intoOutfit);
    targets[0].path = dir;   // cannot be written: nothing closes
    CLO3D_CHECK(!ctx->resolve(Choice::Save, m, targets) && has(m, "SAVE_FAILED") && !closed && ctx->pending());
    targets[0].path = at("uniform.json");
    CLO3D_CHECK(ctx->resolve(Choice::Save, m, targets) && closed && !ctx->anyDirty());
    const std::string saved = ctx->content(C::Uniform);
    CLO3D_CHECK(fileJson(at("uniform.json")).dump() == saved);
    // Undo to the start, change, load the file back: asked first, then exactly the saved settings, and the garment is
    // built from them.
    CLO3D_CHECK(S->selectGarment(GarmentKind::SchoolUniform, false));
    while (ctx->undo(C::Uniform, m)) {}
    CLO3D_CHECK(ctx->content(C::Uniform) == start && S->uniformConfigView().tie);
    skirt(0.44f);
    CLO3D_CHECK(!ctx->loadOwn(C::Uniform, at("uniform.json"), m) && has(m, "UNSAVED_CHANGES") && S->uniformConfigView().skirtLength == 0.44f);
    CLO3D_CHECK(ctx->resolve(Choice::Discard, m) && ctx->content(C::Uniform) == saved && !ctx->anyDirty() && ctx->path(C::Uniform) == at("uniform.json"));
    CLO3D_CHECK(S->garmentWorkPending() && S->isSchoolUniform());   // the uniform of the loaded settings is being fitted
    S->cancelGarmentWork();
    // Files that cannot be used change nothing.
    json j = json::parse(saved);
    auto refused = [&](const json& bad, const char* why) {
        std::ofstream(at("bad_uniform.json")) << bad.dump();
        CLO3D_CHECK(!ctx->loadOwn(C::Uniform, at("bad_uniform.json"), m) && has(m, why) && ctx->content(C::Uniform) == saved && !ctx->pending());
    };
    json bad = j; bad["version"] = 2; refused(bad, "newer");
    bad = j; bad["garment"]["skirtLength"] = "long"; refused(bad, "skirtLength");
    bad = j; bad["garment"]["waistEase"] = nullptr; refused(bad, "waistEase");
    bad = j; bad["garment"]["collision"] = 9; refused(bad, "collision");
    bad = j; bad["appearance"]["tieColor"] = {1, 2}; refused(bad, "tieColor");
    refused(json::parse("[1]"), "not a school uniform");
    CLO3D_CHECK(!ctx->loadOwn(C::Uniform, at("none.json"), m) && has(m, "cannot read"));
    // A missing field keeps the product default.
    j["garment"].erase("gather");
    std::ofstream(at("older.json")) << j.dump();
    CLO3D_CHECK(ctx->loadOwn(C::Uniform, at("older.json"), m) && S->uniformConfigView().gather == SchoolUniformConfig{}.gather && S->uniformConfigView().skirtLength == 0.51f);
    // Unsaved settings survive a crash.
    skirt(0.61f);
    const std::string lost = ctx->content(C::Uniform), rd = at("uniform_recovery");
    { RecoverySession r; CLO3D_CHECK(r.start(*S, *ctx, rd, 5.0, e)); r.tick(100.0); CLO3D_CHECK(r.writeNow("test")); }
    fresh();
    RecoverySession r;
    CLO3D_CHECK(r.start(*S, *ctx, rd, 5.0, e) && r.offers().size() == 1 && r.offers()[0].copy.readable && has(r.offers()[0].lines[0], "School uniform settings"));
    CLO3D_CHECK(r.restore(0, m) && ctx->content(C::Uniform) == lost && ctx->dirtyMask() == C::bit(C::Uniform) && ctx->path(C::Uniform) == at("older.json"));
    r.closeNormally();
}

int main() {
    dir = (fs::temp_directory_path() / ("clo3d_ctx_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))).generic_string();
    fs::create_directories(dir);
    SimulationSession session;
    FootwearSession footwear;
    AccessoriesSession accessories;
    C contexts;
    std::string error;
    CLO3D_CHECK(session.initialize(error));
    CLO3D_CHECK(footwear.initialize(session.character()) && accessories.initialize(session.character()));
    S = &session; F = &footwear; A = &accessories; ctx = &contexts;
    contexts.attach(session, &footwear, &accessories);
    auto run = [](const char* n, const std::function<void()>& f) {
        const auto t0 = std::chrono::steady_clock::now();
        f();
        std::cout << "OK " << n << " (" << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s)" << std::endl;
    };
    run("edits", edits);
    run("loading", loading);
    run("stale answers", staleAnswers);
    run("closing", closing);
    run("footwear builds", footwearBuilds);
    run("recovery", recoveryCopies);
    run("school uniform", uniformSettings);
    run("stress 1505", [] { stress(1505, 300); });
    run("stress 20261223", [] { stress(20261223, 300); });
    fs::remove_all(dir);
    std::cout << "PASSED: editing contexts and recovery\n";
    return 0;
}
