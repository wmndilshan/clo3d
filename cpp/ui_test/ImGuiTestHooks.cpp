// Dear ImGui test-engine hooks: item registry (see ImGuiTestHooks.h). Compiled into imgui_lib with
// IMGUI_ENABLE_TEST_ENGINE; inert unless ImGuiContext::TestEngineHookItems is set by setEnabled().
#include "ImGuiTestHooks.h"
#include <imgui_internal.h>
#include <cstdarg>

namespace clo3d::uitest {
namespace {
bool g_enabled = false;
std::vector<ItemRecord> g_current, g_last;
std::string visibleText(const char* label) {
    std::string s = label ? label : "";
    const size_t p = s.find("##");
    return p == std::string::npos ? s : s.substr(0, p);
}
}   // namespace

void setEnabled(ImGuiContext* ctx, bool on) {
    g_enabled = on;
    if (ctx) ctx->TestEngineHookItems = on;
}
bool enabled() { return g_enabled; }
const std::vector<ItemRecord>& lastFrameItems() { return g_last; }
void frameEnded() {
    g_last.swap(g_current);
    g_current.clear();
}

const ItemRecord* find(const std::string& label, const std::string& window, int nth, bool prefix) {
    int n = 0;
    for (const ItemRecord& r : g_last) {
        if (!window.empty() && r.window != window) continue;
        if (prefix ? r.text.rfind(label, 0) != 0 : (r.text != label && r.label != label)) continue;
        if (n++ == nth) return &r;
    }
    return nullptr;
}

void noteItem(const char* label, const ImVec2& min, const ImVec2& max) {
    ImGuiContext* ctx = ImGui::GetCurrentContext();
    if (!g_enabled || !ctx || !ctx->CurrentWindow) return;
    ImGuiWindow* w = ctx->CurrentWindow;
    ItemRecord r;
    r.label = label ? label : "";
    r.text = visibleText(label);
    r.window = w->RootWindow ? w->RootWindow->Name : w->Name;
    r.innerWindow = w->Name;
    r.min = min;
    r.max = max;
    r.clipMin = w->ClipRect.Min;
    r.clipMax = w->ClipRect.Max;
    r.frame = ctx->FrameCount;
    g_current.push_back(std::move(r));
}

}   // namespace clo3d::uitest

using namespace clo3d::uitest;

void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, ImGuiID, const ImRect&, const ImGuiLastItemData*) {}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
    if (!g_enabled || !ctx->CurrentWindow) return;
    ImGuiWindow* w = ctx->CurrentWindow;
    if (ctx->LastItemData.ID != id) return;   // window title entries etc. (no item rectangle of their own)
    ItemRecord r;
    r.id = id;
    r.label = label ? label : "";
    r.text = visibleText(label);
    r.window = w->RootWindow ? w->RootWindow->Name : w->Name;
    r.innerWindow = w->Name;
    r.min = ctx->LastItemData.Rect.Min;
    r.max = ctx->LastItemData.Rect.Max;
    r.clipMin = w->ClipRect.Min;
    r.clipMax = w->ClipRect.Max;
    r.flags = flags;
    r.frame = ctx->FrameCount;
    g_current.push_back(std::move(r));
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return nullptr; }
