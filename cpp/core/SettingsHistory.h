#pragma once
// Edit state of a settings object that panels change in place (saree outfit, footwear, accessories) (phase 15;
// EDITING_LIFECYCLE_AND_RECOVERY.md).
//
// The garment document records every edit as a command. These settings have no commands: widgets write into them
// directly. Their edit state is therefore derived from their CONTENT, the exact text that a save would write:
//   dirty     the content differs from what was last saved or loaded. Changing a value and changing it back is not
//             dirty, and no widget can forget to set a flag.
//   epoch     +1 whenever the content changes: identifies the state that a question or a recovery copy refers to.
//   undo      one step per finished gesture (observe(..., settled = false) while a control is held: a whole slider
//             drag is one step).
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace clo3d {

class SettingsHistory {
public:
    static constexpr size_t kMaxSteps = 64;

    // New content that is saved (or the untouched start state): nothing to undo.
    void reset(std::string content) {
        if (content != live_) ++epoch_;
        live_ = settled_ = std::move(content);
        saved_ = live_;
        undo_.clear();
        redo_.clear();
    }
    // Content brought back from a recovery copy: unsaved, whatever it is equal to.
    void restoreUnsaved(std::string content) {
        observe(std::move(content), true);
        saved_.reset();
        ++epoch_;
    }
    // The current content of the settings, once per frame. Returns true when it changed.
    bool observe(std::string content, bool settled) {
        const bool changed = content != live_;
        if (changed) { live_ = std::move(content); ++epoch_; }
        if (settled && live_ != settled_) {
            undo_.push_back(std::move(settled_));
            if (undo_.size() > kMaxSteps) undo_.erase(undo_.begin());
            redo_.clear();
            settled_ = live_;
        }
        return changed;
    }
    void markSaved() { saved_ = live_; }

    bool dirty() const { return !saved_ || *saved_ != live_; }
    uint64_t epoch() const { return epoch_; }
    const std::string& content() const { return live_; }
    bool canUndo() const { return !undo_.empty() || live_ != settled_; }
    bool canRedo() const { return !redo_.empty() && live_ == settled_; }

    // The content to apply, or nullopt. A gesture in progress is finished first (it becomes the undone step).
    std::optional<std::string> undo() {
        observe(live_, true);
        if (undo_.empty()) return std::nullopt;
        redo_.push_back(std::move(live_));
        live_ = settled_ = std::move(undo_.back());
        undo_.pop_back();
        ++epoch_;
        return live_;
    }
    std::optional<std::string> redo() {
        observe(live_, true);
        if (redo_.empty()) return std::nullopt;
        undo_.push_back(std::move(live_));
        live_ = settled_ = std::move(redo_.back());
        redo_.pop_back();
        ++epoch_;
        return live_;
    }

private:
    std::string live_, settled_;
    std::optional<std::string> saved_ = std::string();
    std::vector<std::string> undo_, redo_;
    uint64_t epoch_ = 0;
};

} // namespace clo3d
