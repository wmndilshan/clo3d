// Latency of the document and settings operations on the real desktop session (phase 15). Not a test: run it on an idle
// machine, "bench_document_lifecycle [samples]". Prints one line per operation: median, 95th percentile, maximum (ms).
#include <glad/glad.h>
#include <iostream>
#include "EditingContexts.h"
#include "RecoverySession.h"
#include "cpp/core/TestCheck.h"
using namespace clo3d;
using namespace clo3d::ui;
using nlohmann::json;
namespace {
int N = 30;
void measure(const std::string& name, const std::function<void()>& before, const std::function<void()>& op, const std::function<void()>& after = {}) {
    std::vector<double> v;
    for (int i = 0; i < N + 1; ++i) {
        if (before) before();
        const auto t0 = std::chrono::steady_clock::now();
        op();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (after) after();
        if (i) v.push_back(ms);   // the first one warms caches
    }
    std::sort(v.begin(), v.end());
    std::printf("BENCH %-46s n=%zu median=%.3f p95=%.3f max=%.3f\n", name.c_str(), v.size(), v[v.size() / 2], v[static_cast<size_t>(0.95 * static_cast<double>(v.size() - 1) + 0.5)], v.back());
    std::fflush(stdout);
}
}
int main(int argc, char** argv) {
    if (argc > 1) N = std::max(3, std::atoi(argv[1]));
    const std::string dir = (std::filesystem::temp_directory_path() / ("clo3d_bench_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))).generic_string();
    std::filesystem::create_directories(dir);
    SimulationSession s;
    FootwearSession f;
    AccessoriesSession a;
    EditingContexts c;
    std::string e, m;
    CLO3D_CHECK(s.initialize(e) && f.initialize(s.character()) && a.initialize(s.character()));
    c.attach(s, &f, &a);
    using Choice = EditingContexts::Choice;
    auto cancel = [&] { s.cancelDocumentOutfitBuild(); while (s.documentOutfitJob().busy()) std::this_thread::yield(); s.advance(0.016f); };
    auto cmd = [&](const json& j) { CLO3D_CHECK(s.applyDesignCommand(j, m)); };
    auto discard = [&] { if (s.replacementPending()) s.resolvePendingReplacement(Choice::Discard, m); };
    const struct { const char* name; json garments; int edits; } projects[] = {
        {"tee", json::array({{{"style", "fitted_tee"}, {"layer", 0}}}), 0},
        {"tee+jeans, 200 revisions", json::array({{{"style", "fitted_tee"}, {"layer", 0}}, {{"style", "jeans"}, {"layer", 1}}}), 200}};
    for (const auto& p : projects) {
        const std::string tag = std::string("[") + p.name + "] ";
        if (!s.newOutfitDocument("Bench", p.garments, m, false)) discard();
        for (int i = 0; i < p.edits; ++i) cmd({{"op", "rename_garment"}, {"instance", "g1"}, {"name", "n" + std::to_string(i)}});
        const std::string file = dir + "/p.clo3d.json";
        CLO3D_CHECK(s.saveProjectDocument(file, m));
        std::printf("PROJECT %s bytes=%llu\n", p.name, static_cast<unsigned long long>(std::filesystem::file_size(file)));
        measure(tag + "read and check file", {}, [&] { doc::GarmentDocument d; CLO3D_CHECK(doc::loadFromFile(file, d).valid); });
        measure(tag + "open (until the build runs)", {}, [&] { CLO3D_CHECK(s.openProjectDocument(file, m)); }, cancel);
        int k = 0;
        auto edit = [&] { cmd({{"op", "rename_garment"}, {"instance", "g1"}, {"name", "e" + std::to_string(++k)}}); };
        measure(tag + "edit (rename)", {}, edit);
        measure(tag + "save", edit, [&] { CLO3D_CHECK(s.saveProjectDocument(file, m)); });
        measure(tag + "undo that must rebuild", edit, [&] { CLO3D_CHECK(s.undoDocument(m)); }, cancel);
        measure(tag + "redo that must rebuild", [&] { edit(); s.undoDocument(m); cancel(); }, [&] { CLO3D_CHECK(s.redoDocument(m)); }, cancel);
        measure(tag + "question + Discard + open", edit, [&] { CLO3D_CHECK(!s.openProjectDocument(file, m)); CLO3D_CHECK(s.resolvePendingReplacement(Choice::Discard, m)); }, cancel);
        // The build is given time to be in the middle of a garment before it is replaced.
        auto running = [&] { CLO3D_CHECK(s.openProjectDocument(file, m)); while (s.documentOutfitJob().busy() && s.documentOutfitJob().phase() == "starting") std::this_thread::yield(); };
        measure(tag + "open while a build is running", running, [&] { CLO3D_CHECK(s.openProjectDocument(file, m)); }, cancel);
        measure(tag + "cancel a running build", [&] { s.openProjectDocument(file, m); }, cancel);
        {
            RecoverySession r;
            CLO3D_CHECK(r.start(s, c, dir + "/rec", 0.0, e));
            edit();
            size_t bytes = 0;
            measure(tag + "recovery: collect (main thread)", edit, [&] { bytes = r.capture().size(); });
            measure(tag + "recovery: collect + write + flush", edit, [&] { CLO3D_CHECK(r.writeNow("bench")); });
            std::printf("RECOVERY bytes=%zu\n", bytes);
            r.closeNormally();
        }
        CLO3D_CHECK(s.saveProjectDocument(file, m) && s.openProjectDocument(file, m));
        while (s.documentOutfitPending() || s.fitting()) s.advance(0.016f);
        const auto reused = s.historyStepsReusingFit();
        measure(tag + "undo of a rename, garment fitted", edit, [&] { CLO3D_CHECK(s.undoDocument(m)); });
        measure(tag + "redo of a rename, garment fitted", [&] { edit(); s.undoDocument(m); }, [&] { CLO3D_CHECK(s.redoDocument(m)); });
        CLO3D_CHECK(s.historyStepsReusingFit() > reused && !s.documentOutfitPending());
    }
    a.selectWorkingKind(AccessoryKind::Necklace);
    for (int i = 0; i < 4; ++i) a.addWorkingItem();
    measure("settings: observe (every frame)", {}, [&] { c.observe(true); });
    measure("settings: save outfit file", [&] { s.outfit().design.borderWidth += 0.0001f; }, [&] { CLO3D_CHECK(c.saveOutfit(dir + "/o.json", m)); });
    std::filesystem::remove_all(dir);
    return 0;
}
