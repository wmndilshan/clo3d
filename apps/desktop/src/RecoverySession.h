#pragma once
// Recovery of unsaved work after a crash, a kill or a Windows shutdown (phase 15; EDITING_LIFECYCLE_AND_RECOVERY.md).
//
// While anything is unsaved, a copy of it (garment document and settings, one consistent state) is written to the
// recovery folder at most every `interval` seconds after a change. Project files are never touched. When nothing is
// unsaved, and when the application closes normally, the copy is removed. Copies of applications that ended without
// closing are offered at the next start; restoring one brings the work back as UNSAVED changes, and never replaces a
// project file. If that file changed after the copy was made, the restored work no longer carries its name.
#include "EditingContexts.h"
#include "cpp/core/RecoveryStore.h"
#include <cstdlib>
#include <ctime>

namespace clo3d::ui {

class RecoverySession {
public:
    // A recovered copy, described for the user.
    struct Offer {
        recovery::Copy copy;
        nlohmann::json data;              // readable copies
        std::string when;                 // local time of the copy
        std::vector<std::string> lines;   // what it contains and how that relates to the files on disk
    };

    static std::filesystem::path defaultDir() {
#ifdef _WIN32
        if (const wchar_t* base = _wgetenv(L"LOCALAPPDATA")) return std::filesystem::path(base) / L"CLO3D Atelier" / L"recovery";
#else
        if (const char* home = std::getenv("HOME")) return std::filesystem::path(home) / ".local" / "share" / "clo3d-atelier" / "recovery";
#endif
        return {};
    }

    bool start(SimulationSession& session, EditingContexts& contexts, const std::filesystem::path& dir, double interval, std::string& error,
               recovery::Writer::WriteFn write = {}) {
        session_ = &session;
        contexts_ = &contexts;
        interval_ = interval;
        if (dir.empty()) { error = "no folder for recovery copies"; return false; }
        if (!store_.open(dir, error)) return false;
        for (recovery::Copy& c : store_.takeAbandoned()) offers_.push_back(describe(std::move(c)));
        writer_ = std::make_unique<recovery::Writer>(store_.ownFile(), std::move(write));
        return true;
    }
    bool active() const { return writer_ != nullptr; }
    std::vector<Offer>& offers() { return offers_; }
    const std::vector<Offer>& offers() const { return offers_; }
    recovery::Writer::Stats stats() const { return writer_ ? writer_->stats() : recovery::Writer::Stats{}; }
    bool hasCopy() const { return hasCopy_; }
    const std::string& lastReason() const { return lastReason_; }
    double lastCaptureMs() const { return captureMs_; }   // main-thread cost of the last copy

    // Once per frame, after EditingContexts::observe(). `now`: seconds, any steady clock.
    void tick(double now) {
        if (!writer_) return;
        const Stamp s = stamp();
        if (!s.dirty) {
            if (hasCopy_) { writer_->submitRemove(); hasCopy_ = false; }
            return;
        }
        const uint64_t failures = writer_->stats().failures;
        if (hasCopy_ && s == written_ && failures == failuresSeen_) return;
        if (now - lastWrite_ < interval_) return;
        failuresSeen_ = failures;   // a failed write is tried again after the interval
        lastWrite_ = now;
        submit(s, "edit");
    }
    // Writes the current unsaved work before returning (Windows is shutting down; a restored copy is about to be retired).
    bool writeNow(const std::string& reason) {
        if (!writer_) return false;
        contexts_->observe(true);
        const Stamp s = stamp();
        if (!s.dirty) return true;
        submit(s, reason);
        return writer_->flush();
    }
    // The application closes normally: what was unsaved has been saved or discarded by the user.
    void closeNormally() {
        if (!writer_) return;
        writer_->submitRemove();
        writer_->flush();
        hasCopy_ = false;
    }

    // Brings a copy back as unsaved work. All of it or nothing; guarded like every other replacement. The copy leaves the
    // list only after this session has written its own copy of the restored work.
    bool restore(size_t index, std::string& msg) {
        if (index >= offers_.size()) { msg = "no such recovery copy"; return false; }
        const Offer& o = offers_[index];
        if (!o.copy.readable) { msg = "This recovery copy cannot be read: " + o.copy.error; return false; }
        const nlohmann::json data = o.data;
        const std::filesystem::path file = o.copy.file;
        doc::GarmentDocument d;
        const bool hasDocument = data.contains("document");
        unsigned mask = 0;
        std::string e;
        try {
            if (hasDocument) {
                const doc::ValidationResult r = doc::fromJson(data.at("document").at("content"), d);
                if (!r.valid) { msg = "The recovered garment is not valid (" + r.errorCode + ": " + r.errorMessage + "); nothing was changed"; return false; }
            }
            for (int k = 0; k < EditingContexts::kCount; ++k) {
                const auto kind = static_cast<EditingContexts::Kind>(k);
                if (!data.contains(key(kind))) continue;
                if (!contexts_->valid(kind, data.at(key(kind)).at("content"), e)) {
                    msg = std::string("The recovered ") + EditingContexts::name(kind) + " settings are not valid (" + e + "); nothing was changed";
                    return false;
                }
                mask |= EditingContexts::bit(kind);
            }
        } catch (const std::exception& ex) { msg = std::string("The recovery copy is not valid (") + ex.what() + "); nothing was changed"; return false; }
        const bool drape = !hasDocument && data.value("active", std::string()) == "saree" && data.contains("saree");
        return contexts_->request("Restore recovered work", mask, hasDocument || drape, [=, this](std::string& m) {
            for (int k = 0; k < EditingContexts::kCount; ++k) {
                const auto kind = static_cast<EditingContexts::Kind>(k);
                if (!data.contains(key(kind))) continue;
                const nlohmann::json& s = data.at(key(kind));
                contexts_->applyRecovered(kind, s.at("content"), usablePath(s), s.value("in_outfit", false));
            }
            std::string dm;
            if (hasDocument) session_->installRecoveredDocument(d, usablePath(data.at("document")), dm);
            else if (drape) session_->installOutfitDefinition(session_->outfit());
            m = "Restored your unsaved work" + (dm.empty() ? std::string() : ": " + dm);
            std::string re;
            if (!writeNow("restore")) m += ". The old recovery copy stays available, because a new one could not be written";
            else if (!store_.retire(file, re)) m += ". " + re;
            forget(file);
            return true;
        }, msg);
    }
    // Moves a copy out of the list (it stays in the handled/ folder for a while).
    bool discard(size_t index, std::string& msg) {
        if (index >= offers_.size()) return false;
        const std::filesystem::path file = offers_[index].copy.file;
        if (!store_.retire(file, msg)) return false;
        forget(file);
        msg = "Discarded the recovery copy";
        return true;
    }

    // The unsaved work as the text of a recovery copy.
    std::string capture() const {
        nlohmann::json j;
        j["app"] = "clo3d-atelier";
        j["saved_at"] = static_cast<long long>(std::time(nullptr));
        const bool draped = session_->garmentKind() == GarmentKind::SareeOutfit || session_->garmentKind() == GarmentKind::SareeBlouse;
        j["active"] = draped ? "saree" : "garment";
        if (session_->hasUnsavedChanges()) {
            const doc::GarmentDocument& d = session_->garmentDocument();
            j["document"] = {{"content", doc::toJson(d)}, {"name", d.name}, {"revision", d.revision}, {"path", session_->documentPath()},
                             {"file", fingerprint(session_->knownFileBytes())}};
        }
        for (int k = 0; k < EditingContexts::kCount; ++k) {
            const auto kind = static_cast<EditingContexts::Kind>(k);
            if (!contexts_->dirty(kind)) continue;
            j[key(kind)] = {{"content", nlohmann::json::parse(contexts_->content(kind))}, {"path", contexts_->path(kind)},
                            {"in_outfit", contexts_->inOutfitFile(kind)}, {"file", fingerprint(contexts_->knownBytes(kind))}};
        }
        return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    }

private:
    struct Stamp {
        bool dirty = false, documentDirty = false;
        doc::lifecycle::DocStamp document;
        std::array<uint64_t, EditingContexts::kCount> epochs{};
        unsigned mask = 0;
        bool operator==(const Stamp& o) const {
            return dirty == o.dirty && documentDirty == o.documentDirty && document == o.document && epochs == o.epochs && mask == o.mask;
        }
    };
    Stamp stamp() const {
        Stamp s;
        s.documentDirty = session_->hasUnsavedChanges();
        s.mask = contexts_->dirtyMask();
        s.dirty = s.documentDirty || s.mask != 0;
        s.document = session_->documentStamp();
        for (int k = 0; k < EditingContexts::kCount; ++k) s.epochs[k] = contexts_->epoch(static_cast<EditingContexts::Kind>(k));
        return s;
    }
    void submit(const Stamp& s, const std::string& reason) {
        const auto t0 = std::chrono::steady_clock::now();
        writer_->submit(capture());
        captureMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        written_ = s;
        hasCopy_ = true;
        lastReason_ = reason;
    }

    static const char* key(EditingContexts::Kind k) { return k == EditingContexts::Saree ? "saree" : k == EditingContexts::Footwear ? "footwear" : k == EditingContexts::Uniform ? "uniform" : "accessories"; }
    static std::string fingerprint(const std::string& bytes) {
        if (bytes.empty()) return {};
        char b[24];
        std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(fnv1a64(bytes)));
        return b;
    }
    enum class FileState { NeverSaved, Unchanged, Changed, Missing };
    static FileState fileState(const nlohmann::json& part) {
        const std::string path = part.value("path", std::string());
        if (path.empty()) return FileState::NeverSaved;
        std::string bytes;
        if (!readFileBytes(path, bytes)) return FileState::Missing;
        return fingerprint(bytes) == part.value("file", std::string()) ? FileState::Unchanged : FileState::Changed;
    }
    // The name restored work keeps: only while the file is still the one the work was based on.
    static std::string usablePath(const nlohmann::json& part) {
        return fileState(part) == FileState::Unchanged ? part.value("path", std::string()) : std::string();
    }
    static std::string relation(const nlohmann::json& part) {
        const std::string path = part.value("path", std::string());
        switch (fileState(part)) {
            case FileState::NeverSaved: return "never saved to a file";
            case FileState::Unchanged: return "newer than " + path;
            case FileState::Missing: return path + " no longer exists; you'll choose a new name when you save";
            default: return path + " was changed after this copy; that file stays as it is and you'll choose a new name when you save";
        }
    }
    static Offer describe(recovery::Copy c) {
        Offer o;
        o.copy = std::move(c);
        if (!o.copy.readable) return o;
        try {
            o.data = nlohmann::json::parse(o.copy.payload);
            const std::time_t t = static_cast<std::time_t>(o.data.at("saved_at").get<long long>());
            char b[32] = "";
            if (const std::tm* lt = std::localtime(&t)) std::strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", lt);
            o.when = b;
            if (o.data.contains("document")) {
                const auto& d = o.data.at("document");
                o.lines.push_back("Garment \"" + d.at("name").get<std::string>() + "\", revision " + std::to_string(d.at("revision").get<uint64_t>()) + ": " + relation(d));
            }
            for (int k = 0; k < EditingContexts::kCount; ++k) {
                const auto kind = static_cast<EditingContexts::Kind>(k);
                if (o.data.contains(key(kind))) o.lines.push_back(std::string(EditingContexts::name(kind)) + " settings: " + relation(o.data.at(key(kind))));
            }
            if (o.lines.empty()) { o.copy.readable = false; o.copy.error = "it contains no work"; }
        } catch (const std::exception& e) { o.copy.readable = false; o.copy.error = e.what(); }
        return o;
    }
    void forget(const std::filesystem::path& file) {
        offers_.erase(std::remove_if(offers_.begin(), offers_.end(), [&](const Offer& x) { return x.copy.file == file; }), offers_.end());
    }

    SimulationSession* session_ = nullptr;
    EditingContexts* contexts_ = nullptr;
    recovery::Store store_;
    std::unique_ptr<recovery::Writer> writer_;   // after store_: finishes before the session's lock is released
    std::vector<Offer> offers_;
    Stamp written_;
    bool hasCopy_ = false;
    double interval_ = 5.0, lastWrite_ = -1e9, captureMs_ = 0.0;
    uint64_t failuresSeen_ = 0;
    std::string lastReason_;
};

} // namespace clo3d::ui
