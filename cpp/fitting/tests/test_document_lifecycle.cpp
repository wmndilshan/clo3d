// Document lifecycle rules (phase 14; cpp/fitting/DocumentLifecycle.h, PHASE_14_IMPLEMENTATION_REPORT.md).
//   1. Build key classification: every command that cannot change the built and fitted 3D garment (renames, visual
//      fabric edits, scene, an unused fabric, revision / history bookkeeping) leaves the key unchanged; every command
//      that can (placement, visibility, garment parameters, a physically different fabric, simulation quality) changes
//      it. Undoing a change restores the key exactly; a save / load round trip keeps it.
//   2. ReplacementGuard: a replacement on a clean document proceeds; on a dirty one it becomes ONE pending
//      confirmation bound to the document state; repeated requests are refused (never authorize anything); a stale
//      decision is detectable; Discard's authorization is single-use and bound to the exact state.
//   3. Cost of the key (it is computed on every edit / undo / redo / background result).
#include "fitting/DocumentLifecycle.h"
#include "fitting/PatternCommands.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include <chrono>
#include <cstdio>
#include <filesystem>

using namespace clo3d;
using namespace clo3d::doc;
using nlohmann::json;
namespace lc = clo3d::doc::lifecycle;

namespace {
double ms(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
}   // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    const auto J = aPose.evaluation().jointPositions;
    DesignContext ctx{&body.landmarks, &J};

    GarmentDocument o;
    CLO3D_CHECK(createOutfitDocument("Lifecycle", json::array({{{"style", "jeans"}, {"layer", 0}}, {{"style", "fitted_tee"}, {"layer", 1}}}),
                                     o, &ctx, "test", "test").ok);
    auto run = [&](GarmentDocument& d, const json& c) { return applyDesignCommand(d, c, false, "test", "test", &ctx); };

    // ---- 1. build key classification ----
    const std::string k0 = lc::buildKey(o);
    CLO3D_CHECK(lc::buildKey(o) == k0);   // deterministic
    int renderOnly = 0, construction = 0;
    auto expectSame = [&](const char* what, const json& c) {
        GarmentDocument d = o;
        const CommandResult r = run(d, c);
        if (!r.ok) std::printf("command %s failed: %s %s\n", what, r.errorCode.c_str(), r.errorMessage.c_str());
        CLO3D_CHECK(r.ok);
        CLO3D_CHECK(d.revision != o.revision);   // it is a real, undoable edit ...
        const bool same = lc::buildKey(d) == k0;   // ... that does not change the 3D garment
        std::printf("KEY render-only %-34s same=%d\n", what, same ? 1 : 0);
        CLO3D_CHECK(same);
        ++renderOnly;
    };
    auto expectChanged = [&](const char* what, const json& c) {
        GarmentDocument d = o;
        const CommandResult r = run(d, c);
        if (!r.ok) std::printf("command %s failed: %s %s\n", what, r.errorCode.c_str(), r.errorMessage.c_str());
        CLO3D_CHECK(r.ok);
        const bool changed = lc::buildKey(d) != k0;
        std::printf("KEY construction %-33s changed=%d\n", what, changed ? 1 : 0);
        CLO3D_CHECK(changed);
        ++construction;
    };
    expectSame("rename_garment", {{"op", "rename_garment"}, {"instance", "g2"}, {"name", "Renamed tee"}});
    expectSame("create_fabric (unused)", {{"op", "create_fabric"}, {"id", "rose"}, {"name", "Rose"}, {"physicalPreset", "cotton_jersey"}, {"color", {0.8, 0.4, 0.5}}});
    expectSame("set_scene", {{"op", "set_scene"}, {"background", {0.2, 0.2, 0.25}}});
    {
        // Visual edit of a fabric that IS used: colour / texture / name are render-only.
        const std::string used = o.instances[1].fabricId.empty() ? std::string() : o.instances[1].fabricId;
        if (!used.empty()) {
            expectSame("update_fabric_visual (used fabric)", {{"op", "update_fabric_visual"}, {"fabric", used}, {"color", {0.1, 0.7, 0.2}},
                                                              {"textureAsset", "textures/stripe.png"}, {"textureScaleM", 0.05}});
            expectSame("rename_fabric (used fabric)", {{"op", "rename_fabric"}, {"fabric", used}, {"name", "Renamed fabric"}});
        } else {
            std::printf("KEY note: the tee uses its registered default material (no fabric id); used-fabric visual edit not applicable\n");
        }
    }
    {
        // Assigning a different fabric entry with the SAME physical description is render-only; a different physical
        // preset is a construction change.
        GarmentDocument d = o;
        CLO3D_CHECK(run(d, {{"op", "create_fabric"}, {"id", "denim2"}, {"name", "Other denim"}, {"physicalPreset", "denim"}, {"color", {0.1, 0.2, 0.5}}}).ok);
        const std::string kd = lc::buildKey(d);
        CLO3D_CHECK(kd == k0);
        GarmentDocument a = d;
        CLO3D_CHECK(run(a, {{"op", "assign_garment_fabric"}, {"instance", "g2"}, {"fabric", "denim2"}}).ok);
        std::printf("KEY construction %-33s changed=%d\n", "assign_garment_fabric (denim on tee)", lc::buildKey(a) != kd ? 1 : 0);
        CLO3D_CHECK(lc::buildKey(a) != kd);
        ++construction;
        // Visual edits of a fabric that IS used by a garment: colour, texture, scale, rotation, name are render-only.
        {
            const std::string ka = lc::buildKey(a);
            GarmentDocument v = a;
            CLO3D_CHECK(run(v, {{"op", "update_fabric_visual"}, {"fabric", "denim2"}, {"color", {0.1, 0.7, 0.2}}, {"textureAsset", "textures/stripe.png"},
                                {"textureScaleM", 0.05}, {"textureRotationDeg", 30.0}}).ok);
            CLO3D_CHECK(run(v, {{"op", "rename_fabric"}, {"fabric", "denim2"}, {"name", "Renamed denim"}}).ok);
            std::printf("KEY render-only %-34s same=%d\n", "update_fabric_visual+rename (used)", lc::buildKey(v) == ka ? 1 : 0);
            CLO3D_CHECK(lc::buildKey(v) == ka && v.revision == a.revision + 2);
            ++renderOnly;
        }
        // Two fabric entries with identical physical descriptions: swapping between them keeps the key.
        GarmentDocument b = a;
        CLO3D_CHECK(run(b, {{"op", "create_fabric"}, {"id", "denim3"}, {"name", "Third denim"}, {"physicalPreset", "denim"}, {"color", {0.9, 0.2, 0.1}}}).ok);
        const std::string kb = lc::buildKey(b);
        GarmentDocument c = b;
        CLO3D_CHECK(run(c, {{"op", "assign_garment_fabric"}, {"instance", "g2"}, {"fabric", "denim3"}}).ok);
        std::printf("KEY render-only %-34s same=%d\n", "assign_garment_fabric (same physical)", lc::buildKey(c) == kb ? 1 : 0);
        CLO3D_CHECK(lc::buildKey(c) == kb);
        ++renderOnly;
    }
    expectChanged("set_garment_placement", {{"op", "set_garment_placement"}, {"instance", "g2"}, {"dz", 0.01}});
    expectChanged("set_garment_visibility", {{"op", "set_garment_visibility"}, {"instance", "g2"}, {"visible", false}});
    expectChanged("set_garment_parameter", {{"op", "set_garment_parameter"}, {"instance", "g1"}, {"parameter", "inseam"}, {"value", 0.72}});
    expectChanged("set_garment_layer", {{"op", "set_garment_layer"}, {"instance", "g2"}, {"layer", 2}});
    {
        GarmentDocument d = o;
        d.simulation.quality = d.simulation.quality == "accurate" ? "interactive" : "accurate";
        d.simulation.substeps = d.simulation.substeps == 8 ? 4 : 8;
        std::printf("KEY construction %-33s changed=%d\n", "simulation quality", lc::buildKey(d) != k0 ? 1 : 0);
        CLO3D_CHECK(lc::buildKey(d) != k0);
        ++construction;
    }
    {
        // Undo semantics: change and change back restores the key exactly (the installed fit can be reused).
        GarmentDocument d = o;
        CLO3D_CHECK(run(d, {{"op", "set_garment_placement"}, {"instance", "g2"}, {"dz", 0.01}}).ok);
        CLO3D_CHECK(lc::buildKey(d) != k0);
        CLO3D_CHECK(run(d, {{"op", "set_garment_placement"}, {"instance", "g2"}, {"dz", 0.0}}).ok);
        CLO3D_CHECK(lc::buildKey(d) == k0 && d.revision == o.revision + 2);
        // Save / load round trip keeps the key.
        const std::string path = (std::filesystem::temp_directory_path() / "clo3d_test_lifecycle.clo3d.json").string();
        CLO3D_CHECK(saveToFile(path, o).valid);
        GarmentDocument back;
        CLO3D_CHECK(loadFromFile(path, back).valid);
        CLO3D_CHECK(lc::buildKey(back) == k0);
        std::filesystem::remove(path);
    }
    std::printf("KEY classification render_only=%d construction=%d\n", renderOnly, construction);

    // ---- 2. replacement guard ----
    {
        using A = lc::ReplacementGuard::Admit;
        lc::ReplacementGuard g;
        int ran = 0;
        auto action = [&](std::string&) { ++ran; return true; };
        const lc::DocStamp s1{1, 10};
        // Clean: proceeds, nothing pending.
        CLO3D_CHECK(g.admit("New", s1, 3, false, action) == A::Proceed && !g.hasPending());
        // Dirty: one pending confirmation bound to the state; the action is NOT run by the guard.
        CLO3D_CHECK(g.admit("New: tee + jeans", s1, 3, true, action) == A::NeedsConfirmation);
        CLO3D_CHECK(g.hasPending() && g.pending()->action == "New: tee + jeans" && g.pending()->stamp == s1 && ran == 0);
        // Repeated requests (clicks, keyboard shortcuts, other replacement kinds) are refused and change nothing.
        int refused = 0;
        for (int i = 0; i < 1000; ++i) {
            const char* what = i % 3 == 0 ? "New: tee + jeans" : i % 3 == 1 ? "Open x.json" : "Switch to Jeans";
            if (g.admit(what, s1, 3, true, action) == A::AlreadyPending) ++refused;
        }
        CLO3D_CHECK(refused == 1000 && g.pending()->action == "New: tee + jeans" && ran == 0);
        std::printf("GUARD repeated_requests=1000 refused=%d replaced=0\n", refused);
        // Stale: the document changed after the question.
        CLO3D_CHECK(!g.pendingStale(s1) && g.pendingStale({1, 11}) && g.pendingStale({2, 10}));
        // Take / restore (a failed save keeps the question).
        auto p = g.take();
        CLO3D_CHECK(p && !g.hasPending());
        g.restore(std::move(*p));
        CLO3D_CHECK(g.hasPending());
        // Discard authorizes exactly one replacement of exactly this state.
        g.take();
        g.authorize(s1);
        CLO3D_CHECK(g.admit("New", s1, 3, true, action) == A::Proceed);
        CLO3D_CHECK(g.admit("New", s1, 3, true, action) == A::NeedsConfirmation);   // single use
        g.reset();
        g.authorize(s1);
        CLO3D_CHECK(g.admit("New", {1, 11}, 4, true, action) == A::NeedsConfirmation);   // other state: not authorized
        CLO3D_CHECK(g.admit("New", s1, 3, true, action) == A::AlreadyPending);           // and the authorization is gone
        // A save makes the document clean: an older question is obsolete.
        CLO3D_CHECK(g.admit("Open y.json", {1, 12}, 4, false, action) == A::Proceed && !g.hasPending());
        std::printf("GUARD rules ok\n");
    }

    // ---- 2b. what a save overwrites is kept, also when the revision number is already taken ----
    {
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "clo3d_test_keep_overwritten";
        fs::remove_all(dir);
        fs::create_directories(dir);
        const std::string path = (dir / "a.clo3d.json").generic_string();
        std::string kept, err, bytes, copy;
        CLO3D_CHECK(lc::keepOverwrittenFile(path, kept, err) && kept.empty());   // no file: nothing to keep
        std::vector<std::string> names;
        for (const char* name : {"first", "second", "third"}) {   // same revision number, different content
            GarmentDocument d = o;
            d.name = name;
            CLO3D_CHECK(saveToFile(path, d).valid && lc::readBytes(path, bytes));
            CLO3D_CHECK(lc::keepOverwrittenFile(path, kept, err) && lc::readBytes(kept, copy) && copy == bytes);
            const std::string again = kept;
            CLO3D_CHECK(lc::keepOverwrittenFile(path, kept, err) && kept == again);   // already kept: no second copy
            names.push_back(fs::path(kept).filename().string());
        }
        const std::string rev = "rev-" + std::to_string(o.revision);
        CLO3D_CHECK((names == std::vector<std::string>{rev + ".json", "kept-" + rev + "-1.json", "kept-" + rev + "-2.json"}));
        { std::ofstream f(path, std::ios::binary); f << "not a document"; }
        CLO3D_CHECK(lc::keepOverwrittenFile(path, kept, err) && lc::readBytes(kept, copy) && copy == "not a document");
        fs::remove_all(dir);
        std::printf("KEEP overwritten files: 3 documents with one revision number and a foreign file all kept\n");
    }

    // ---- 3. cost of the key ----
    {
        const int n = 200;
        const auto t0 = std::chrono::steady_clock::now();
        size_t total = 0;
        for (int i = 0; i < n; ++i) total += lc::buildKey(o).size();
        std::printf("PERF build_key_ms=%.3f (2-garment outfit, %zu bytes)\n", ms(t0) / n, total / n);
    }
    std::printf("test_document_lifecycle PASSED\n");
    return 0;
}
