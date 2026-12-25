#pragma once
// Widgets of the editing lifecycle (phase 15): the edit-state line of a settings tab, the question about unsaved
// settings, and the offer of recovered work. They only show state and pass on answers (EditingContexts, RecoverySession).
#include "RecoverySession.h"
#include "StudioUI.h"
#include <imgui.h>

namespace clo3d::ui {

class EditingContextsUi {
public:
    // "Unsaved changes" / "Saved to X", with undo and redo. For the top of a settings tab.
    void contextBar(EditingContexts& c, EditingContexts::Kind k, std::string& message) {
        const bool dirty = c.dirty(k);
        if (dirty) ImGui::TextColored(studio::Palette::warning(), c.path(k).empty() ? "Unsaved changes" : "Unsaved changes since %s", c.path(k).c_str());
        else if (c.path(k).empty()) ImGui::TextDisabled("No changes to save");
        else ImGui::TextDisabled("Saved in %s", c.path(k).c_str());
        ImGui::PushID(static_cast<int>(k));
        ImGui::BeginDisabled(!c.canUndo(k));
        if (ImGui::Button("Undo setting")) c.undo(k, message);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!c.canRedo(k));
        if (ImGui::Button("Redo setting")) c.redo(k, message);
        ImGui::EndDisabled();
        ImGui::PopID();
    }

    // Stays open until answered. Returns true when an action ran (the garment look may have to be refreshed).
    bool unsavedSettings(EditingContexts& c, std::string& message) {
        const EditingContexts::Pending* p = c.pending();
        if (!p) { questionOpen_ = false; return false; }
        if (!questionOpen_) {
            questionOpen_ = true;
            questionMessage_.clear();
            targets_ = c.saveTargets();
            for (size_t i = 0; i < targets_.size() && i < paths_.size(); ++i) std::snprintf(paths_[i].data(), paths_[i].size(), "%s", targets_[i].path.c_str());
            ImGui::SetNextWindowFocus();
        }
        place(0.35f);
        ImGui::Begin("Unsaved settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 460.0f);
        ImGui::PushFont(studio::fonts().strong, 0.0f);
        ImGui::TextUnformatted("Save these settings first?");
        ImGui::PopFont();
        const unsigned d = c.pendingDirty();
        for (int k = 0; k < EditingContexts::kCount; ++k)
            if (d & (1u << k)) ImGui::BulletText("%s", EditingContexts::name(static_cast<EditingContexts::Kind>(k)));
        ImGui::TextDisabled("Next up: %s. Changes you don't save are lost.", p->action.c_str());
        if (c.pendingStale())
            ImGui::TextColored(studio::Palette::warning(), "The settings changed after I asked. Choose Cancel, then try again.");
        if (!targets_.empty() && targets_[0].wholeOutfit)
            ImGui::TextDisabled("The outfit file holds the saree outfit, the footwear and the accessories.");
        ImGui::PopTextWrapPos();
        for (size_t i = 0; i < targets_.size() && i < paths_.size(); ++i) {
            const std::string label = std::string("Save ") + (targets_[i].wholeOutfit ? "outfit" : targets_[i].kind == EditingContexts::Footwear ? "footwear" : targets_[i].kind == EditingContexts::Uniform ? "uniform" : "accessories") +
                                      (targets_[i].intoOutfit && !targets_[i].wholeOutfit ? " into outfit file" : " to");
            ImGui::InputText(label.c_str(), paths_[i].data(), paths_[i].size());
        }
        bool answered = false, ran = false;
        std::string m;
        using Choice = EditingContexts::Choice;
        if (ImGui::Button("Save and continue")) {
            for (size_t i = 0; i < targets_.size() && i < paths_.size(); ++i) targets_[i].path = paths_[i].data();
            ran = c.resolve(Choice::Save, m, targets_);
            answered = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard changes")) { ran = c.resolve(Choice::Discard, m); answered = true; }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) { c.resolve(Choice::Cancel, m); answered = true; }
        if (answered) { message = m; questionMessage_ = c.pending() ? m : std::string(); if (!c.pending()) questionOpen_ = false; }
        if (!questionMessage_.empty()) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 460.0f);
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s", questionMessage_.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::End();
        return ran;
    }

    // Work recovered from a session that did not close normally. "Decide later" hides it until the next start.
    // Returns true when work was restored.
    bool recoveredWork(RecoverySession& r, bool questionElsewhere, std::string& message) {
        if (r.offers().empty() || recoveryHidden_ || questionElsewhere) return false;
        place(0.30f);
        bool restored = false;
        ImGui::Begin("Recovered work", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 520.0f);
        ImGui::PushFont(studio::fonts().strong, 0.0f);
        ImGui::TextUnformatted("CLO3D Atelier didn't close normally last time");
        ImGui::PopFont();
        ImGui::TextUnformatted("This work wasn't saved. Restoring opens it as unsaved changes; your project files stay as they are.");
        for (size_t i = 0; i < r.offers().size(); ++i) {
            const auto& o = r.offers()[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::Separator();
            if (o.copy.readable) {
                ImGui::Text("Copy from %s", o.when.c_str());
                for (const auto& l : o.lines) ImGui::BulletText("%s", l.c_str());
            } else ImGui::TextColored(studio::Palette::warning(), "A recovery copy can't be used: %s", o.copy.error.c_str());
            bool changed = false;
            if (o.copy.readable) {
                if (ImGui::Button("Restore")) { restored = r.restore(i, message); recoveryMessage_ = restored ? std::string() : message; changed = true; }
                ImGui::SameLine();
            }
            if (!changed && ImGui::Button(o.copy.readable ? "Discard copy" : "Remove from this list")) { r.discard(i, message); recoveryMessage_ = message; changed = true; }
            ImGui::PopID();
            if (changed) break;   // the list may have changed
        }
        ImGui::Separator();
        if (!r.offers().empty() && ImGui::Button("Decide later")) recoveryHidden_ = true;
        if (!recoveryMessage_.empty()) ImGui::TextUnformatted(recoveryMessage_.c_str());
        ImGui::PopTextWrapPos();
        ImGui::End();
        return restored;
    }

private:
    static void place(float y) {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * y), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    }
    bool questionOpen_ = false, recoveryHidden_ = false;
    std::vector<EditingContexts::SaveTarget> targets_;
    std::array<std::array<char, 260>, EditingContexts::kCount> paths_{};
    std::string questionMessage_, recoveryMessage_;
};

} // namespace clo3d::ui
