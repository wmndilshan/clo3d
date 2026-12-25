#pragma once
// Recovery copies of unsaved work (phase 15; EDITING_LIFECYCLE_AND_RECOVERY.md).
//
// A folder of its own (never a project folder) with, per running application:
//   <session>.lock             held open for as long as the process lives; the operating system releases and deletes it
//                              when the process ends for any reason, so a copy without a held lock has no live owner
//   <session>.clo3d-recovery   the latest unsaved work: one header line (format, length, checksum) and the payload
//   handled/                   copies the user restored or discarded, kept for a while (the newest kKeepHandled)
// Files are written atomically. A copy that is truncated, altered or from a newer format is reported as unreadable and
// is never restored. A copy that nobody has decided about is never deleted.
//
// This file knows nothing about what the payload means, about user interfaces, or about project files.
#include "cpp/core/AtomicFile.h"
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace clo3d::recovery {

inline constexpr const char* kExtension = ".clo3d-recovery";
inline constexpr int kFormat = 1;
inline constexpr size_t kKeepHandled = 10;

inline std::string encode(const std::string& payload) {
    char head[96];
    std::snprintf(head, sizeof head, "CLO3D-RECOVERY %d %llu %016llx\n", kFormat, static_cast<unsigned long long>(payload.size()),
                  static_cast<unsigned long long>(fnv1a64(payload)));
    return head + payload;
}
inline bool decode(const std::string& file, std::string& payload, std::string& error) {
    const size_t nl = file.find('\n');
    int format = 0;
    unsigned long long size = 0, sum = 0;
    if (nl == std::string::npos || nl > 95 || std::sscanf(file.substr(0, nl).c_str(), "CLO3D-RECOVERY %d %llu %llx", &format, &size, &sum) != 3) {
        error = "not a recovery copy, or its beginning is damaged";
        return false;
    }
    if (format != kFormat) { error = "written by a different version (format " + std::to_string(format) + ")"; return false; }
    payload = file.substr(nl + 1);
    if (payload.size() != size) { error = "incomplete (" + std::to_string(payload.size()) + " of " + std::to_string(size) + " bytes)"; payload.clear(); return false; }
    if (fnv1a64(payload) != sum) { error = "damaged (checksum does not match)"; payload.clear(); return false; }
    return true;
}

// Exclusive for as long as the object (or the process) lives.
class SessionLock {
public:
    SessionLock() = default;
    SessionLock(const SessionLock&) = delete;
    SessionLock& operator=(const SessionLock&) = delete;
    ~SessionLock() { release(); }
#ifdef _WIN32
    bool acquire(const std::filesystem::path& file) {
        release();
        h_ = CreateFileW(file.wstring().c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        return h_ != INVALID_HANDLE_VALUE;
    }
    void release() { if (h_ != INVALID_HANDLE_VALUE) CloseHandle(h_); h_ = INVALID_HANDLE_VALUE; }
private:
    HANDLE h_ = INVALID_HANDLE_VALUE;
#else
    bool acquire(const std::filesystem::path& file) {
        release();
        fd_ = ::open(file.c_str(), O_RDWR | O_CREAT, 0600);
        if (fd_ >= 0 && ::flock(fd_, LOCK_EX | LOCK_NB) != 0) { ::close(fd_); fd_ = -1; }
        return fd_ >= 0;
    }
    void release() { if (fd_ >= 0) ::close(fd_); fd_ = -1; }
private:
    int fd_ = -1;
#endif
};

struct Copy {
    std::filesystem::path file;
    bool readable = false;
    std::string error;     // why it cannot be read
    std::string payload;
};

class Store {
public:
    bool open(const std::filesystem::path& dir, std::string& error) {
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (ec) { error = "cannot create " + dir.string() + ": " + ec.message(); return false; }
        dir_ = dir;
        std::random_device rd;
        for (int attempt = 0; attempt < 20; ++attempt) {
            char name[64];
            std::snprintf(name, sizeof name, "session-%llx-%08x",
                          static_cast<unsigned long long>(std::chrono::system_clock::now().time_since_epoch().count()), rd());
            id_ = name;
            if (lock_.acquire(dir_ / (id_ + ".lock"))) return true;
        }
        error = "cannot create a lock file in " + dir.string();
        dir_.clear();
        return false;
    }
    bool isOpen() const { return !dir_.empty(); }
    const std::filesystem::path& dir() const { return dir_; }
    std::filesystem::path ownFile() const { return dir_ / (id_ + kExtension); }

    // Copies left by applications that are no longer running, newest first. Each is claimed (its lock is taken and held),
    // so two applications started together never offer the same copy.
    std::vector<Copy> takeAbandoned() {
        finishInterruptedWrites();
        std::vector<std::pair<std::filesystem::file_time_type, Copy>> found;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(dir_, ec), end; !ec && it != end; it.increment(ec)) {
            const std::filesystem::path p = it->path();
            if (p.extension() != kExtension || p == ownFile()) continue;
            auto claim = std::make_unique<SessionLock>();
            if (!claim->acquire(dir_ / (p.stem().string() + ".lock"))) continue;   // its application is running
            claims_.push_back(std::move(claim));
            Copy c;
            c.file = p;
            std::string bytes;
            if (!readFileBytes(p, bytes)) c.error = "cannot be read";
            else c.readable = decode(bytes, c.payload, c.error);
            std::error_code te;
            found.push_back({std::filesystem::last_write_time(p, te), std::move(c)});
        }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::vector<Copy> out;
        for (auto& f : found) out.push_back(std::move(f.second));
        return out;
    }
    // The user decided about a copy: it leaves the list but stays readable in handled/ for a while.
    bool retire(const std::filesystem::path& file, std::string& error) {
        const std::filesystem::path handled = dir_ / "handled";
        std::error_code ec;
        std::filesystem::create_directories(handled, ec);
        std::filesystem::rename(file, handled / file.filename(), ec);
        if (ec) { error = "cannot move " + file.string() + ": " + ec.message(); return false; }
        std::filesystem::last_write_time(handled / file.filename(), std::filesystem::file_time_type::clock::now(), ec);   // age counts from the decision
        std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> all;
        for (std::filesystem::directory_iterator it(handled, ec), end; !ec && it != end; it.increment(ec))
            if (it->path().extension() == kExtension) { std::error_code te; all.push_back({std::filesystem::last_write_time(it->path(), te), it->path()}); }
        std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (size_t i = kKeepHandled; i < all.size(); ++i) std::filesystem::remove(all[i].second, ec);
        return true;
    }

private:
    // Temporary files of applications that ended while writing a copy (phase 16). A complete one is newer than the copy it
    // was to replace, or the only one: the replacement is carried out. A cut-off one is removed.
    void finishInterruptedWrites() {
        std::vector<std::filesystem::path> found;
        std::error_code ec;
        const std::string mark = std::string(kExtension) + ".tmp.";
        for (std::filesystem::directory_iterator it(dir_, ec), end; !ec && it != end; it.increment(ec))
            if (it->path().filename().string().find(mark) != std::string::npos) found.push_back(it->path());
        std::sort(found.begin(), found.end());
        for (const auto& p : found) {
            const std::string name = p.filename().string(), session = name.substr(0, name.find(mark));
            SessionLock lock;
            if (session == id_ || !lock.acquire(dir_ / (session + ".lock"))) continue;   // its application is running
            std::string bytes, payload, error;
            if (!readFileBytes(p, bytes)) continue;
            if (decode(bytes, payload, error)) std::filesystem::rename(p, dir_ / (session + kExtension), ec);
            else std::filesystem::remove(p, ec);
        }
    }

    std::filesystem::path dir_;
    std::string id_;
    SessionLock lock_;
    std::vector<std::unique_ptr<SessionLock>> claims_;
};

// Writes (or removes) this session's copy on its own thread; only the newest request matters. The file always holds one
// complete request.
class Writer {
public:
    struct Stats { uint64_t writes = 0, failures = 0; double lastMs = 0.0; std::string lastError; };
    // `write`: test access (default: atomicWriteFile).
    using WriteFn = std::function<bool(const std::filesystem::path&, const std::string&, std::string&)>;

    explicit Writer(std::filesystem::path file, WriteFn write = {}) : file_(std::move(file)), write_(write ? std::move(write) : WriteFn(atomicWriteFile)) {
        thread_ = std::thread([this] { loop(); });
    }
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    ~Writer() {   // finishes what was requested
        { std::lock_guard<std::mutex> l(m_); stop_ = true; }
        cv_.notify_all();
        thread_.join();
    }
    void submit(std::string payload) { post(std::move(payload), false); }
    void submitRemove() { post({}, true); }
    // Waits until everything requested so far is done. True when the last request succeeded.
    bool flush() {
        std::unique_lock<std::mutex> l(m_);
        cv_.wait(l, [&] { return !pending_ && !working_; });
        return lastOk_;
    }
    Stats stats() const { std::lock_guard<std::mutex> l(m_); return stats_; }

private:
    void post(std::string payload, bool remove) {
        { std::lock_guard<std::mutex> l(m_); payload_ = std::move(payload); remove_ = remove; pending_ = true; }
        cv_.notify_all();
    }
    void loop() {
        std::unique_lock<std::mutex> l(m_);
        while (true) {
            cv_.wait(l, [&] { return pending_ || stop_; });
            if (!pending_) return;
            const std::string payload = std::move(payload_);
            const bool remove = remove_;
            pending_ = false;
            working_ = true;
            l.unlock();
            const auto t0 = std::chrono::steady_clock::now();
            std::string error;
            bool ok = false;
            try {
                if (remove) {
                    std::error_code ec;
                    std::filesystem::remove(file_, ec);
                    ok = !ec;
                    if (ec) error = "cannot remove " + file_.string() + ": " + ec.message();
                } else ok = write_(file_, encode(payload), error);
            } catch (const std::exception& e) { ok = false; error = e.what(); }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            l.lock();
            working_ = false;
            lastOk_ = ok;
            stats_.lastError = ok ? std::string() : error;
            if (!ok) ++stats_.failures;
            else if (!remove) { ++stats_.writes; stats_.lastMs = ms; }
            cv_.notify_all();
        }
    }

    std::filesystem::path file_;
    WriteFn write_;
    mutable std::mutex m_;
    std::condition_variable cv_;
    std::string payload_;
    bool pending_ = false, working_ = false, remove_ = false, stop_ = false, lastOk_ = true;
    Stats stats_;
    std::thread thread_;
};

} // namespace clo3d::recovery
