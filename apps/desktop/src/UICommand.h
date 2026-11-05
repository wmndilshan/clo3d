#pragma once
#include <string>
#include <functional>
#include <vector>
#include <algorithm>
#include <imgui.h>

namespace clo3d {
namespace ui {

struct UICommand {
    std::string id;
    std::string label;
    std::string category;
    std::string shortcut;
    std::string tooltip;
    std::function<void()> action;
};

class CommandRegistry {
public:
    static CommandRegistry& instance() {
        static CommandRegistry reg;
        return reg;
    }

    void registerCommand(const UICommand& cmd) {
        commands_[cmd.id] = cmd;
    }

    void execute(const std::string& id) {
        auto it = commands_.find(id);
        if (it != commands_.end() && it->second.action) {
            it->second.action();
        }
    }

    const std::vector<UICommand>& getAllCommands() {
        cachedList_.clear();
        for (const auto& kv : commands_) {
            cachedList_.push_back(kv.second);
        }
        std::sort(cachedList_.begin(), cachedList_.end(), [](const UICommand& a, const UICommand& b) {
            if (a.category != b.category) return a.category < b.category;
            return a.label < b.label;
        });
        return cachedList_;
    }

    void renderCommandPalette(bool* open) {
        if (!open || !*open) return;

        ImGui::SetNextWindowPos(ImVec2(ImGui::GetMainViewport()->Pos.x + ImGui::GetMainViewport()->Size.x * 0.5f,
                                      ImGui::GetMainViewport()->Pos.y + ImGui::GetMainViewport()->Size.y * 0.25f),
                               ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(640, 420), ImGuiCond_Appearing);

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoDocking;
        if (ImGui::Begin("Command Palette (Ctrl+K)", open, flags)) {
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::InputTextWithHint("##cmd_search", "Type a command name or category...", searchFilter_, sizeof(searchFilter_));
            ImGui::Separator();

            std::string filterStr(searchFilter_);
            std::transform(filterStr.begin(), filterStr.end(), filterStr.begin(), ::tolower);

            ImGui::BeginChild("cmd_list", ImVec2(0, 0), true);
            const auto& allCmds = getAllCommands();
            for (const auto& cmd : allCmds) {
                std::string matchStr = cmd.category + " " + cmd.label + " " + cmd.shortcut;
                std::transform(matchStr.begin(), matchStr.end(), matchStr.begin(), ::tolower);

                if (!filterStr.empty() && matchStr.find(filterStr) == std::string::npos) {
                    continue;
                }

                ImGui::PushID(cmd.id.c_str());
                std::string displayLabel = "[" + cmd.category + "]  " + cmd.label;
                if (ImGui::Selectable(displayLabel.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick)) {
                    if (cmd.action) cmd.action();
                    *open = false;
                }
                if (!cmd.shortcut.empty()) {
                    ImGui::SameLine(ImGui::GetWindowWidth() - 120.0f);
                    ImGui::TextDisabled("%s", cmd.shortcut.c_str());
                }
                if (ImGui::IsItemHovered() && !cmd.tooltip.empty()) {
                    ImGui::SetTooltip("%s", cmd.tooltip.c_str());
                }
                ImGui::PopID();
            }
            ImGui::EndChild();

            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                *open = false;
            }
        }
        ImGui::End();
    }

private:
    std::unordered_map<std::string, UICommand> commands_;
    std::vector<UICommand> cachedList_;
    char searchFilter_[256] = "";
};

} // namespace ui
} // namespace clo3d
