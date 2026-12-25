#pragma once
// The settings a user edits, saves and loads outside the garment document (phase 15;
// EDITING_LIFECYCLE_AND_RECOVERY.md): the saree outfit, the footwear, the accessories and (phase 16) the school uniform.
//
//   * Each has a SettingsHistory: unsaved changes, undo / redo, and the state a question refers to.
//   * Saving writes one complete file atomically and keeps whatever else was at that path (<path>.history/).
//   * Everything that replaces settings, or ends the application, goes through request(). It asks once about the
//     settings the action would replace, then lets the garment document's own guard (SimulationSession) ask about the
//     document; the action runs, as a whole, only when both allow it. Discard is an answer for one exact state: an edit
//     made afterwards is asked about again, and nothing is discarded unless the action really runs.
#include "AccessoriesSession.h"
#include "FootwearSession.h"
#include "SimulationSession.h"
#include "cpp/core/AtomicFile.h"
#include "cpp/core/SettingsHistory.h"
#include "cpp/fitting/SchoolUniformSettings.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace clo3d::ui {

class EditingContexts {
public:
    enum Kind : int { Saree = 0, Footwear = 1, Accessories = 2, Uniform = 3 };
    static constexpr int kCount = 4;
    static constexpr unsigned kNone = 0, kAll = 15;
    static unsigned bit(Kind k) { return 1u << static_cast<int>(k); }
    static const char* name(Kind k) { return k == Saree ? "Saree outfit" : k == Footwear ? "Footwear" : k == Accessories ? "Accessories" : "School uniform"; }
    using Run = std::function<bool(std::string&)>;
    using Choice = doc::lifecycle::Choice;

    // Where "Save and continue" writes: the whole outfit file, or one kind (its own file, or its part of an outfit file).
    struct SaveTarget { Kind kind = Saree; bool wholeOutfit = false, intoOutfit = false; std::string path; };
    struct Pending { std::string action; unsigned mask = 0; bool document = false; Run run; std::array<uint64_t, kCount> stamp{}; };

    void attach(SimulationSession& session, FootwearSession* footwear, AccessoriesSession* accessories) {
        session_ = &session;
        footwear_ = footwear;
        accessories_ = accessories;
        for (int k = 0; k < kCount; ++k) { ctx_[k] = Context{}; ctx_[k].history.reset(contentOf(static_cast<Kind>(k))); }
        pending_.reset();
        auth_.reset();
    }
    // The current state is the start state: nothing to protect (launch options, or a file given at launch).
    void markStartState(Kind k, const std::string& path = std::string(), bool inOutfit = false) {
        ctx_[k].history.reset(contentOf(k));
        if (!path.empty()) remember(k, path, inOutfit);
    }

    // Once per frame. `settled`: no control is being held.
    void observe(bool settled) {
        if (!session_) return;
        for (int k = 0; k < kCount; ++k) ctx_[k].history.observe(contentOf(static_cast<Kind>(k)), settled);
    }
    bool dirty(Kind k) const { return ctx_[k].history.dirty(); }
    unsigned dirtyMask() const { unsigned m = 0; for (int k = 0; k < kCount; ++k) if (ctx_[k].history.dirty()) m |= 1u << k; return m; }
    bool anyDirty() const { return dirtyMask() != 0; }
    bool canUndo(Kind k) const { return ctx_[k].history.canUndo(); }
    bool canRedo(Kind k) const { return ctx_[k].history.canRedo(); }
    uint64_t epoch(Kind k) const { return ctx_[k].history.epoch(); }
    const std::string& content(Kind k) const { return ctx_[k].history.content(); }
    const std::string& path(Kind k) const { return ctx_[k].path; }
    bool inOutfitFile(Kind k) const { return ctx_[k].inOutfit; }
    // The file at path() as this session last read or wrote it ("" = none).
    const std::string& knownBytes(Kind k) const { return ctx_[k].fileBytes; }

    bool undo(Kind k, std::string& msg) { return step(k, true, msg); }
    bool redo(Kind k, std::string& msg) { return step(k, false, msg); }

    // ---- saving --------------------------------------------------------------------------------------------------
    // The complete outfit file: saree outfit, footwear and accessories, in one atomic write.
    bool saveOutfit(const std::string& path, std::string& msg) {
        observe(true);
        nlohmann::json j = SareeOutfit::toJson(session_->outfit());
        if (footwear_) j["footwear"] = FootwearSerializer::toJson(footwear_->definition());
        if (accessories_) j["accessories"] = AccessorySerializer::toJson(accessories_->definitions());
        if (!write(path, j.dump(2) + "\n", msg)) return false;
        saved(Saree, path, true);
        if (footwear_) saved(Footwear, path, true);
        if (accessories_) saved(Accessories, path, true);
        return true;
    }
    // One kind in its own file.
    bool saveOwn(Kind k, const std::string& path, std::string& msg) {
        if (k == Saree) return saveOutfit(path, msg);
        observe(true);
        if (!write(path, jsonOf(k).dump(2) + "\n", msg)) return false;
        saved(k, path, false);
        return true;
    }
    // Footwear / accessories as part of an existing outfit file; everything else in that file is kept.
    bool saveIntoOutfit(Kind k, const std::string& path, std::string& msg) {
        observe(true);
        std::string bytes;
        if (!readFileBytes(path, bytes)) { msg = "cannot read " + path; return false; }
        nlohmann::json j = nlohmann::json::parse(bytes, nullptr, false);
        if (!j.is_object()) { msg = path + " is not an outfit file (nothing was written)"; return false; }
        j[k == Footwear ? "footwear" : "accessories"] = jsonOf(k);
        if (!write(path, j.dump(2) + "\n", msg)) return false;
        saved(k, path, true);
        return true;
    }

    // ---- loading (guarded) -----------------------------------------------------------------------------------------
    // An outfit file: the saree outfit, and the footwear / accessories it contains. Read and checked completely first;
    // then applied together, or not at all. A part that cannot be read is reported and leaves the current one alone.
    bool loadOutfit(const std::string& path, std::string& msg) {
        OutfitDefinition d;
        if (!SareeOutfit::load(path, d, msg)) return false;
        std::string note, e;
        FootwearDefinition fd;
        bool hasFootwear = false;
        if (footwear_ && !FootwearSerializer::loadFromOutfit(path, fd, hasFootwear, e)) { note += "; footwear not loaded: " + e; hasFootwear = false; }
        AccessoryLoadResult ar;
        if (accessories_) {
            ar = AccessorySerializer::loadFromOutfit(path);
            if (!ar.ok) note += "; accessories not loaded: " + ar.error;
            for (const auto& w : ar.warnings) note += "; " + w;
        }
        const bool hasAccessories = accessories_ && ar.ok && !ar.items.empty();
        const unsigned mask = bit(Saree) | (hasFootwear ? bit(Footwear) : 0u) | (hasAccessories ? bit(Accessories) : 0u);
        return request("Load outfit " + path, mask, true, [=, this](std::string& m) {
            session_->installOutfitDefinition(d);
            loaded(Saree, path, true);
            if (hasFootwear) { footwear_->apply(fd); loaded(Footwear, path, true); }
            if (hasAccessories) { accessories_->apply(ar.items); accessories_->setSelectedIndex(-1); loaded(Accessories, path, true); }
            m = "Loaded " + path + (hasFootwear ? ", with footwear" : "") + (hasAccessories ? ", with accessories" : "") + note;
            return true;
        }, msg);
    }
    bool loadOwn(Kind k, const std::string& path, std::string& msg) {
        if (k == Saree) return loadOutfit(path, msg);
        if (k == Uniform) {
            SchoolUniformSettings d{session_->uniformConfigView(), session_->uniformStyleView()};
            if (!SchoolUniformSettings::load(path, d, msg)) return false;
            // The uniform on the avatar is built again from the loaded settings, so the document's guard is asked too.
            const bool rebuild = session_->isSchoolUniform();
            return request("Load school uniform " + path, bit(Uniform), rebuild, [=, this](std::string& m) {
                session_->uniformConfig() = d.garment;
                session_->uniformStyle() = d.appearance;
                loaded(Uniform, path, false);
                if (rebuild) session_->restartUniform();
                m = "Loaded " + path;
                return true;
            }, msg);
        }
        if (k == Footwear) {
            FootwearDefinition d;
            if (!FootwearSerializer::load(path, d, msg)) return false;
            return request("Load footwear " + path, bit(Footwear), false, [=, this](std::string& m) {
                footwear_->apply(d);
                loaded(Footwear, path, false);
                m = "Loaded " + path;
                return true;
            }, msg);
        }
        const AccessoryLoadResult r = AccessorySerializer::load(path);
        if (!r.ok) { msg = r.error; return false; }
        return request("Load accessories " + path, bit(Accessories), false, [=, this](std::string& m) {
            accessories_->apply(r.items);
            accessories_->setSelectedIndex(-1);
            loaded(Accessories, path, false);
            m = "Loaded " + std::to_string(r.items.size()) + " accessories from " + path;
            for (const auto& w : r.warnings) m += "; " + w;
            return true;
        }, msg);
    }

    // ---- the question ----------------------------------------------------------------------------------------------
    // `mask`: the settings `run` replaces; `document`: it also replaces the open garment document. Returns true when the
    // action ran. "UNSAVED_CHANGES: ..." = a question is open now, "CONFIRMATION_PENDING: ..." = one already was.
    bool request(const std::string& action, unsigned mask, bool document, Run run, std::string& msg) {
        if (pending_) {
            msg = "CONFIRMATION_PENDING: answer the open question first (" + pending_->action + "); nothing was replaced";
            return false;
        }
        auth_.reset();   // an earlier Discard belongs to the action it was given for
        return attempt(Pending{action, mask, document, std::move(run), {}}, msg);
    }
    const Pending* pending() const { return pending_ ? &*pending_ : nullptr; }
    bool pendingStale() const { return pending_ && pending_->stamp != stamp(pending_->mask); }
    unsigned pendingDirty() const { return pending_ ? (dirtyMask() & pending_->mask) : 0u; }

    // Where the pending question's settings would be saved (offered to the user, who can change the paths).
    std::vector<SaveTarget> saveTargets() const {
        std::vector<SaveTarget> out;
        const unsigned d = pendingDirty();
        if (d & bit(Saree)) { out.push_back({Saree, true, true, ctx_[Saree].path.empty() ? freeName("saree_outfit.json") : ctx_[Saree].path}); }
        else for (Kind k : {Footwear, Accessories})
            if (d & bit(k)) out.push_back({k, false, ctx_[k].inOutfit, ctx_[k].path.empty() ? freeName(k == Footwear ? "footwear.json" : "accessories.json") : ctx_[k].path});
        if (d & bit(Uniform)) out.push_back({Uniform, false, false, ctx_[Uniform].path.empty() ? freeName("school_uniform.json") : ctx_[Uniform].path});
        return out;
    }
    // Returns true when the decision was carried out (Save / Discard: the action ran).
    bool resolve(Choice choice, std::string& msg, const std::vector<SaveTarget>& targets = {}) {
        if (!pending_) { msg = "NO_PENDING_CONFIRMATION: there is no open question"; return false; }
        if (choice == Choice::Cancel) {
            msg = "Cancelled: " + pending_->action + ". Nothing was changed";
            pending_.reset();
            return true;
        }
        if (pendingStale()) {
            msg = "STALE_CONFIRMATION: the settings changed after the question was asked; nothing was replaced (" + pending_->action + ")";
            pending_.reset();
            return false;
        }
        std::string prefix;
        if (choice == Choice::Save) {
            for (const SaveTarget& t : targets.empty() ? saveTargets() : targets) {
                std::string m;
                const bool ok = t.wholeOutfit ? saveOutfit(t.path, m) : t.intoOutfit ? saveIntoOutfit(t.kind, t.path, m) : saveOwn(t.kind, t.path, m);
                if (!ok) { msg = "SAVE_FAILED: " + m + ". Nothing was replaced"; return false; }   // the question stays open
                prefix += m + ". ";
            }
        } else auth_ = pending_->stamp;
        Pending p = std::move(*pending_);
        pending_.reset();
        std::string m;
        const bool ok = attempt(std::move(p), m);
        msg = prefix + m;
        return ok;
    }

    // ---- recovery ----------------------------------------------------------------------------------------------------
    // Checks recovered content without applying it.
    bool valid(Kind k, const nlohmann::json& content, std::string& error) const {
        OutfitDefinition d; FootwearDefinition f;
        if (k == Saree) return SareeOutfit::fromJson(content, d, error);
        if (k == Footwear) return FootwearSerializer::fromJson(content, f, error);
        if (k == Uniform) { SchoolUniformSettings u; return SchoolUniformSettings::fromJson(content, u, error); }
        const AccessoryLoadResult r = AccessorySerializer::fromJson(content);
        error = r.ok ? (r.warnings.empty() ? std::string() : r.warnings.front()) : r.error;
        return r.ok && r.warnings.empty();
    }
    // Applies recovered content as unsaved settings. `path`: "" when the file it came from has changed since.
    void applyRecovered(Kind k, const nlohmann::json& content, const std::string& path, bool inOutfit) {
        apply(k, content);
        ctx_[k].history.restoreUnsaved(contentOf(k));
        ctx_[k].path = path;
        ctx_[k].inOutfit = inOutfit;
        ctx_[k].fileBytes.clear();   // not read by this session: a save keeps a copy of what is there
    }

    // `wanted`, or the first "name-2.ext", "name-3.ext" ... that does not exist.
    static std::string freeName(const std::string& wanted) {
        std::error_code ec;
        if (!std::filesystem::exists(wanted, ec)) return wanted;
        const size_t dot = wanted.rfind('.');
        for (int n = 2; n < 10000; ++n) {
            const std::string c = wanted.substr(0, dot) + "-" + std::to_string(n) + wanted.substr(dot);
            if (!std::filesystem::exists(c, ec)) return c;
        }
        return wanted;
    }

private:
    struct Context { SettingsHistory history; std::string path; bool inOutfit = false; std::string fileBytes; };

    nlohmann::json jsonOf(Kind k) const {
        if (k == Saree) return SareeOutfit::toJson(session_->outfit());
        if (k == Footwear) return footwear_ ? FootwearSerializer::toJson(footwear_->definition()) : nlohmann::json();
        if (k == Uniform) return SchoolUniformSettings::toJson(session_->uniformConfigView(), session_->uniformStyleView());
        return accessories_ ? AccessorySerializer::toJson(accessories_->definitions()) : nlohmann::json();
    }
    std::string contentOf(Kind k) const { return jsonOf(k).dump(); }

    // Content produced by jsonOf (undo / redo) or checked by valid() (recovery).
    bool apply(Kind k, const nlohmann::json& content) {
        std::string e;
        if (k == Saree) {
            OutfitDefinition d;
            if (!SareeOutfit::fromJson(content, d, e)) return false;
            d.design.tuckedTopUntil = session_->outfit().design.tuckedTopUntil;   // belongs to the drape on screen, not to the settings
            session_->outfit() = d;
            return true;
        }
        if (k == Footwear) {
            FootwearDefinition d;
            if (!footwear_ || !FootwearSerializer::fromJson(content, d, e)) return false;
            footwear_->apply(d);
            return true;
        }
        if (k == Uniform) {   // the garment on the avatar follows with "Re-build uniform", as after moving a slider
            SchoolUniformSettings d{session_->uniformConfigView(), session_->uniformStyleView()};
            if (!SchoolUniformSettings::fromJson(content, d, e)) return false;
            session_->uniformConfig() = d.garment;
            session_->uniformStyle() = d.appearance;
            return true;
        }
        if (!accessories_) return false;
        const AccessoryLoadResult r = AccessorySerializer::fromJson(content);
        if (!r.ok) return false;
        const int selected = accessories_->selectedIndex();
        accessories_->apply(r.items);
        accessories_->setSelectedIndex(selected);   // -1 when the list became shorter
        return true;
    }
    bool step(Kind k, bool back, std::string& msg) {
        observe(true);
        SettingsHistory& h = ctx_[k].history;
        const std::optional<std::string> c = back ? h.undo() : h.redo();
        if (!c) { msg = std::string("Nothing to ") + (back ? "undo" : "redo"); return false; }
        if (!apply(k, nlohmann::json::parse(*c))) {
            back ? h.redo() : h.undo();
            msg = std::string("The previous ") + name(k) + " settings could not be applied";
            return false;
        }
        msg = std::string(back ? "Undid" : "Redid") + " the last " + name(k) + " change";
        return true;
    }

    bool write(const std::string& path, const std::string& bytes, std::string& msg) {
        if (path.empty()) { msg = "no file name given"; return false; }
        std::string there, kept, e;
        bool known = false;
        if (readFileBytes(path, there))
            for (const Context& c : ctx_) known = known || (c.path == path && c.fileBytes == there);
        if (!known && !doc::lifecycle::keepOverwrittenFile(path, kept, e)) { msg = e + " (nothing was saved)"; return false; }
        if (!atomicWriteFile(path, bytes, e)) { msg = e; return false; }
        for (Context& c : ctx_) if (c.path == path) c.fileBytes = bytes;   // other parts of the same outfit file
        written_ = bytes;
        msg = "Saved " + path + (kept.empty() ? std::string() : " (a different file was there; it is kept as " + kept + ")");
        return true;
    }
    void saved(Kind k, const std::string& path, bool inOutfit) {
        ctx_[k].history.markSaved();
        ctx_[k].path = path;
        ctx_[k].inOutfit = inOutfit;
        ctx_[k].fileBytes = written_;
    }
    void remember(Kind k, const std::string& path, bool inOutfit) {
        ctx_[k].path = path;
        ctx_[k].inOutfit = inOutfit;
        if (!readFileBytes(path, ctx_[k].fileBytes)) ctx_[k].fileBytes.clear();
    }
    void loaded(Kind k, const std::string& path, bool inOutfit) {
        ctx_[k].history.reset(contentOf(k));
        remember(k, path, inOutfit);
    }

    std::array<uint64_t, kCount> stamp(unsigned mask) const {
        std::array<uint64_t, kCount> s{};
        for (int k = 0; k < kCount; ++k) if (mask & (1u << k)) s[k] = ctx_[k].history.epoch() + 1;
        return s;
    }
    // Opens the question when the settings the action replaces have unsaved changes that Discard was not given for.
    bool mustAsk(const Pending& p, std::string& msg) {
        observe(true);
        const unsigned d = dirtyMask() & p.mask;
        if (!d || (auth_ && *auth_ == stamp(p.mask))) return false;
        std::string names;
        for (int k = 0; k < kCount; ++k) if (d & (1u << k)) names += (names.empty() ? "" : ", ") + std::string(name(static_cast<Kind>(k)));
        msg = "UNSAVED_CHANGES: " + names + ": unsaved changes. Save, discard or cancel before: " + p.action;
        pending_ = p;
        pending_->stamp = stamp(p.mask);
        return true;
    }
    bool attempt(Pending p, std::string& msg) {
        if (mustAsk(p, msg)) return false;
        auto finish = [this, p](std::string& m) {
            if (mustAsk(p, m)) return false;   // edited while the document question was open
            auth_.reset();
            return p.run(m);
        };
        if (!p.document) return finish(msg);
        return session_->replaceDocument(p.action, finish, msg);
    }

    SimulationSession* session_ = nullptr;
    FootwearSession* footwear_ = nullptr;
    AccessoriesSession* accessories_ = nullptr;
    std::array<Context, kCount> ctx_;
    std::string written_;
    std::optional<Pending> pending_;
    std::optional<std::array<uint64_t, kCount>> auth_;
};

} // namespace clo3d::ui
