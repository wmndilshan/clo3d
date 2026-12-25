// Edit state, atomic files and recovery copies (phase 15; docs/engineering/EDITING_LIFECYCLE_AND_RECOVERY.md).
// No user interface, no avatar: SettingsHistory, atomicWriteFile, recovery::Store / Writer.
#include "cpp/core/RecoveryStore.h"
#include "cpp/core/SettingsHistory.h"
#include "cpp/core/TestCheck.h"
#include <deque>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace clo3d;
namespace fs = std::filesystem;

namespace {
fs::path root;
std::string read(const fs::path& p) { std::string s; CLO3D_CHECK(readFileBytes(p, s)); return s; }
void put(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }
size_t filesIn(const fs::path& d) { size_t n = 0; for (const auto& e : fs::directory_iterator(d)) n += e.is_regular_file(); return n; }

void history() {
    SettingsHistory h;
    h.reset("a");
    CLO3D_CHECK(!h.dirty() && !h.canUndo() && !h.undo());
    // One drag = one undo step; intermediate values are dirty at once.
    const uint64_t e0 = h.epoch();
    CLO3D_CHECK(h.observe("b", false) && h.dirty() && h.epoch() == e0 + 1);
    CLO3D_CHECK(!h.observe("b", false) && h.epoch() == e0 + 1);
    h.observe("c", false);
    h.observe("c", true);
    h.observe("d", true);
    CLO3D_CHECK(*h.undo() == "c" && *h.undo() == "a" && !h.undo());
    CLO3D_CHECK(!h.dirty());                     // back at the saved content
    CLO3D_CHECK(*h.redo() == "c" && h.dirty());
    h.markSaved();
    CLO3D_CHECK(!h.dirty() && *h.undo() == "a" && h.dirty());   // undo past the save is a change
    // A new edit ends redo; undo in the middle of a drag undoes that drag.
    h.observe("x", true);
    CLO3D_CHECK(!h.canRedo());
    h.observe("y", false);
    CLO3D_CHECK(*h.undo() == "x");
    // Recovered content is unsaved even when it equals the start state.
    SettingsHistory r;
    r.reset("a");
    r.restoreUnsaved("a");
    CLO3D_CHECK(r.dirty());
    r.markSaved();
    CLO3D_CHECK(!r.dirty());
    // Against a plain model: 20000 random operations.
    std::mt19937 rng(1505);
    SettingsHistory s;
    s.reset("0");
    std::deque<std::string> undo, redo;
    std::string now = "0", saved = "0";
    for (int i = 1; i <= 20000; ++i) {
        switch (rng() % 5) {
            case 0: case 1: { const std::string v = std::to_string(rng() % 7); if (v != now) { undo.push_back(now); if (undo.size() > SettingsHistory::kMaxSteps) undo.pop_front(); redo.clear(); now = v; } s.observe(v, true); break; }
            case 2: { const auto v = s.undo(); CLO3D_CHECK(v.has_value() == !undo.empty()); if (v) { redo.push_back(now); now = undo.back(); undo.pop_back(); CLO3D_CHECK(*v == now); } break; }
            case 3: { const auto v = s.redo(); CLO3D_CHECK(v.has_value() == !redo.empty()); if (v) { undo.push_back(now); now = redo.back(); redo.pop_back(); CLO3D_CHECK(*v == now); } break; }
            default: s.markSaved(); saved = now;
        }
        CLO3D_CHECK(s.content() == now && s.dirty() == (now != saved));
    }
}

void atomicFiles() {
    const fs::path dir = root / "atomic";
    std::string e;
    CLO3D_CHECK(atomicWriteFile(dir / "sub" / "f.json", "one", e) && read(dir / "sub" / "f.json") == "one");
    CLO3D_CHECK(atomicWriteFile(dir / "sub" / "f.json", "two", e) && read(dir / "sub" / "f.json") == "two");
    CLO3D_CHECK(filesIn(dir / "sub") == 1);   // no temporary file left
    CLO3D_CHECK(!atomicWriteFile(dir / "sub", "x", e) && !e.empty());
    CLO3D_CHECK(!atomicWriteFile("", "x", e));
#ifdef _WIN32
    {   // the target is held open by another program: the write fails, the old content stays, no temporary file
        HANDLE h = CreateFileW((dir / "sub" / "f.json").wstring().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        CLO3D_CHECK(h != INVALID_HANDLE_VALUE);
        CLO3D_CHECK(!atomicWriteFile(dir / "sub" / "f.json", "three", e) && !e.empty());
        CloseHandle(h);
        CLO3D_CHECK(read(dir / "sub" / "f.json") == "two" && filesIn(dir / "sub") == 1);
    }
#endif
    // A reader never sees a mix of two versions while a writer replaces the file.
    const fs::path f = dir / "shared";
    const std::string A(200000, 'a'), B(200000, 'b');
    CLO3D_CHECK(atomicWriteFile(f, A, e));
    std::atomic<bool> stop{false};
    std::atomic<int> bad{0}, reads{0};
    std::thread reader([&] { while (!stop) { std::string s; if (readFileBytes(f, s) && !s.empty()) { ++reads; if (s != A && s != B) ++bad; } std::this_thread::yield(); } });
    int written = 0;
    for (int i = 0; i < 100; ++i) written += atomicWriteFile(f, i % 2 ? A : B, e);
    stop = true;
    reader.join();
    CLO3D_CHECK(bad == 0 && reads > 0 && written > 0);
    std::cout << "ATOMIC writes_done=" << written << "/100 reads=" << reads << " mixed=" << bad << "\n";
}

void format() {
    const std::string p = "{\"k\":\"line\\nbreak\"}\nsecond line";
    const std::string f = recovery::encode(p);
    std::string out, e;
    CLO3D_CHECK(recovery::decode(f, out, e) && out == p);
    for (size_t n = 0; n < f.size(); ++n) CLO3D_CHECK(!recovery::decode(f.substr(0, n), out, e));   // cut anywhere
    for (size_t i = 0; i < f.size(); ++i) {                                                         // any byte altered
        std::string g = f;
        g[i] = static_cast<char>(g[i] ^ 0x15);
        CLO3D_CHECK(!recovery::decode(g, out, e) || out == p);
    }
    CLO3D_CHECK(!recovery::decode(f + "x", out, e));
    CLO3D_CHECK(!recovery::decode("CLO3D-RECOVERY 2 0 0\n", out, e) && e.find("version") != std::string::npos);
}

void store() {
    using namespace recovery;
    const fs::path dir = root / "store";
    std::string e;
    {
        Store a;
        CLO3D_CHECK(a.open(dir, e) && a.takeAbandoned().empty());
        put(a.ownFile(), encode("work of a"));
        Store b;   // a is still running: its copy is not offered
        CLO3D_CHECK(b.open(dir, e) && b.ownFile() != a.ownFile() && b.takeAbandoned().empty());
    }
    put(dir / "session-cut.clo3d-recovery", encode("complete").substr(0, 35));
    // Ended while writing: a cut-off file is removed, a complete one is the newest work. A running application's stays.
    put(dir / "session-x.clo3d-recovery.tmp.1.1", "interrupted write");
    put(dir / "session-y.clo3d-recovery.tmp.1.1", encode("only copy of y"));
    put(dir / "session-z.clo3d-recovery", encode("older work of z"));
    put(dir / "session-z.clo3d-recovery.tmp.1.1", encode("newer work of z"));
    Store running;
    CLO3D_CHECK(running.open(dir, e));
    fs::path busy = running.ownFile();
    busy += ".tmp.1.1";
    put(busy, "being written");
    Store c, d;
    CLO3D_CHECK(c.open(dir, e) && d.open(dir, e));
    auto got = c.takeAbandoned();
    CLO3D_CHECK(got.size() == 4 && fs::exists(busy) && !fs::exists(dir / "session-x.clo3d-recovery.tmp.1.1"));
    CLO3D_CHECK(d.takeAbandoned().empty());   // claimed by c: never offered twice
    std::set<std::string> readable;
    for (const auto& x : got) {
        if (x.readable) readable.insert(x.payload);
        else CLO3D_CHECK(x.payload.empty() && !x.error.empty());
        CLO3D_CHECK(c.retire(x.file, e) && !fs::exists(x.file) && fs::exists(dir / "handled" / x.file.filename()));
    }
    CLO3D_CHECK((readable == std::set<std::string>{"work of a", "only copy of y", "newer work of z"}));
    // Retention applies to decided copies only.
    for (int i = 0; i < 25; ++i) put(dir / ("session-old" + std::to_string(i) + ".clo3d-recovery"), encode(std::to_string(i)));
    Store f;
    CLO3D_CHECK(f.open(dir, e));
    got = f.takeAbandoned();
    CLO3D_CHECK(got.size() == 25);
    for (int i = 0; i < 15; ++i) CLO3D_CHECK(f.retire(got[static_cast<size_t>(i)].file, e));
    CLO3D_CHECK(filesIn(dir / "handled") == kKeepHandled);
    for (size_t i = 15; i < 25; ++i) CLO3D_CHECK(fs::exists(got[i].file));
}

void writer() {
    using namespace recovery;
    const fs::path file = root / "writer" / "copy";
    std::string out, e;
    // A slow disk: requests made meanwhile collapse to the newest; the file is always one complete request.
    std::mutex m;
    std::condition_variable cv;
    bool open = false, arrived = false;
    int calls = 0;
    {
        Writer w(file, [&](const fs::path& p, const std::string& b, std::string& err) {
            std::unique_lock<std::mutex> l(m);
            ++calls;
            arrived = true;
            cv.notify_all();
            cv.wait(l, [&] { return open; });
            return atomicWriteFile(p, b, err);
        });
        w.submit("1");
        { std::unique_lock<std::mutex> l(m); cv.wait(l, [&] { return arrived; }); }
        for (int i = 2; i <= 50; ++i) w.submit(std::to_string(i));
        { std::lock_guard<std::mutex> l(m); open = true; }
        cv.notify_all();
        CLO3D_CHECK(w.flush() && calls == 2 && w.stats().writes == 2);
        CLO3D_CHECK(recovery::decode(read(file), out, e) && out == "50");
        w.submitRemove();
        CLO3D_CHECK(w.flush() && !fs::exists(file));
        w.submit("last");   // finished by the destructor
    }
    CLO3D_CHECK(recovery::decode(read(file), out, e) && out == "last");
    // Failures and exceptions are counted, reported, and leave the previous copy alone.
    int n = 0;
    Writer w(file, [&](const fs::path& p, const std::string& b, std::string& err) -> bool {
        if (++n == 1) { err = "disk full"; return false; }
        if (n == 2) throw std::runtime_error("injected");
        return atomicWriteFile(p, b, err);
    });
    w.submit("lost 1");
    CLO3D_CHECK(!w.flush() && w.stats().failures == 1 && w.stats().lastError == "disk full");
    w.submit("lost 2");
    CLO3D_CHECK(!w.flush() && w.stats().failures == 2 && w.stats().lastError == "injected");
    CLO3D_CHECK(recovery::decode(read(file), out, e) && out == "last");
    w.submit("ok");
    CLO3D_CHECK(w.flush() && w.stats().lastError.empty() && recovery::decode(read(file), out, e) && out == "ok");
}
} // namespace

int main() {
    root = fs::temp_directory_path() / ("clo3d_editing_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    history();
    atomicFiles();
    format();
    store();
    writer();
    fs::remove_all(root);
    std::cout << "PASSED: edit state, atomic files, recovery copies\n";
    return 0;
}
