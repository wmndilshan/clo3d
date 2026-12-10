#pragma once
// Dear ImGui item registry for UI automation (phase 13; PHASE_13_IMPLEMENTATION_REPORT.md, "Desktop UI verification").
//
// Dear ImGui calls the IMGUI_ENABLE_TEST_ENGINE hooks (ImGuiTestEngineHook_ItemAdd / _ItemInfo) for every widget it
// submits; they are compiled into imgui_lib (ImGuiTestHooks.cpp) and do nothing unless a context enables them
// (ImGuiContext::TestEngineHookItems, false by default: the interactive application never records anything).
// When enabled, every labelled widget submitted in a frame (buttons, checkboxes, inputs, sliders, combos, selectables,
// tree nodes, collapsing headers, tabs) is recorded with its label, screen rectangle, status flags and window, so a
// script can find a control by its visible label and press it with real input events (UiScriptDriver.h).
// Exceptions: widgets that report no label to the hooks (BeginCombo in this Dear ImGui version) are registered by the
// panel with noteItem(); tab headers clipped out of a narrow tab bar are not submitted at all.
#include <imgui.h>
#include <string>
#include <vector>

namespace clo3d::uitest {

struct ItemRecord {
    ImGuiID id = 0;
    std::string label;      // full label as submitted (may contain "##" / "###" id suffixes)
    std::string text;       // visible text (label up to "##")
    std::string window;     // root window name
    std::string innerWindow;   // the (child) window the item was submitted in (phase 14: scrolling target)
    ImVec2 min{0, 0}, max{0, 0};   // item rectangle (screen coordinates)
    ImVec2 clipMin{0, 0}, clipMax{0, 0};   // the window's clip rectangle when the item was submitted
    int flags = 0;          // ImGuiItemStatusFlags
    int frame = 0;
};

void setEnabled(ImGuiContext* ctx, bool on);
bool enabled();
// Call after ImGui::Render(): the frame's items become lastFrameItems().
void frameEnded();
// Items of the last COMPLETED frame (the frame that was just rendered).
const std::vector<ItemRecord>& lastFrameItems();
// Finds an item by visible text (or full label); `window` restricts to a root window (empty: any). nth: 0-based among
// matches in submission order; prefix: the visible text starts with `label` (rows whose label carries live values).
// nullptr when not submitted (hidden, clipped, collapsed) in the last frame.
const ItemRecord* find(const std::string& label, const std::string& window = std::string(), int nth = 0, bool prefix = false);
// Registers a control that Dear ImGui does not report (BeginCombo): call just before the widget with its label and the
// rectangle it will occupy, in the current window. Does nothing unless recording is enabled.
void noteItem(const char* label, const ImVec2& min, const ImVec2& max);

}   // namespace clo3d::uitest
