#pragma once
// Studio look and feel for the desktop app: system fonts (Segoe UI + Segoe MDL2 Assets icons on Windows, with the
// built-in font as a fallback), a neutral charcoal theme with one accent colour, and small drawing helpers used by
// the panels (icon toolbars, panel title bars, vertical side tabs, list rows with swatches, chat bubbles, chips).
//
// UI-script note: list rows, chips and icon buttons draw their text with the draw list and give the widget a "##id"
// label, so they never show a visible label that a UI script could confuse with an existing control of the same
// name ("Undo", "Fabric", a fabric's name, ...). Scripts can still address them by their "##id".
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace clo3d {
namespace ui {
namespace studio {

// Segoe MDL2 Assets code points (UTF-8). Only drawn when the icon font was found; callers pass a text fallback.
namespace icon {
inline constexpr const char* Menu = "\uE700";
inline constexpr const char* Add = "\uE710";
inline constexpr const char* Close = "\uE711";
inline constexpr const char* Settings = "\uE713";
inline constexpr const char* Video = "\uE714";
inline constexpr const char* People = "\uE716";
inline constexpr const char* Pin = "\uE718";
inline constexpr const char* Stop = "\uE71A";
inline constexpr const char* Filter = "\uE71C";
inline constexpr const char* Zoom = "\uE71E";
inline constexpr const char* Search = "\uE721";
inline constexpr const char* Camera = "\uE722";
inline constexpr const char* Send = "\uE724";
inline constexpr const char* Refresh = "\uE72C";
inline constexpr const char* Lock = "\uE72E";
inline constexpr const char* Check = "\uE73E";
inline constexpr const char* FullScreen = "\uE740";
inline constexpr const char* Delete = "\uE74D";
inline constexpr const char* Save = "\uE74E";
inline constexpr const char* Cloud = "\uE753";
inline constexpr const char* Move = "\uE759";
inline constexpr const char* Play = "\uE768";
inline constexpr const char* Pause = "\uE769";
inline constexpr const char* ChevronRight = "\uE76C";
inline constexpr const char* ChevronDown = "\uE70D";
inline constexpr const char* Smile = "\uE76E";
inline constexpr const char* Globe = "\uE774";
inline constexpr const char* Person = "\uE77B";
inline constexpr const char* Palette = "\uE790";
inline constexpr const char* Contrast = "\uE793";
inline constexpr const char* Redo = "\uE7A6";
inline constexpr const char* Undo = "\uE7A7";
inline constexpr const char* RotateCamera = "\uE7AD";
inline constexpr const char* Eye = "\uE7B3";
inline constexpr const char* Warning = "\uE7BA";
inline constexpr const char* Pointer = "\uE7C9";
inline constexpr const char* Monitor = "\uE7F4";
inline constexpr const char* Walk = "\uE805";
inline constexpr const char* Grid = "\uE80A";
inline constexpr const char* Home = "\uE80F";
inline constexpr const char* History = "\uE81C";
inline constexpr const char* Layers = "\uE81E";
inline constexpr const char* Sync = "\uE895";
inline constexpr const char* Download = "\uE896";
inline constexpr const char* Document = "\uE8A5";
inline constexpr const char* Split = "\uE8A9";
inline constexpr const char* Folder = "\uE8B7";
inline constexpr const char* Pictures = "\uE8B9";
inline constexpr const char* Message = "\uE8BD";
inline constexpr const char* Scissors = "\uE8C6";
inline constexpr const char* Copy = "\uE8C8";
inline constexpr const char* OpenFile = "\uE8E5";
inline constexpr const char* Tag = "\uE8EC";
inline constexpr const char* Library = "\uE8F1";
inline constexpr const char* Chat = "\uE8F2";
inline constexpr const char* List = "\uE8FD";
inline constexpr const char* Wrench = "\uE90F";
inline constexpr const char* Frame = "\uE91B";
inline constexpr const char* Sparkle = "\uE945";
inline constexpr const char* Info = "\uE946";
inline constexpr const char* Robot = "\uE99A";
inline constexpr const char* Pulse = "\uE9D9";
inline constexpr const char* Sliders = "\uE9E9";
inline constexpr const char* Puzzle = "\uEA86";
inline constexpr const char* Pen = "\uEC87";
inline constexpr const char* Ruler = "\uED5E";
inline constexpr const char* Sun = "\uE706";
inline constexpr const char* Star = "\uE734";
inline constexpr const char* More = "\uE712";
} // namespace icon

struct Fonts {
    ImFont* body = nullptr;     // Segoe UI (or the built-in font)
    ImFont* strong = nullptr;   // Segoe UI Semibold (or body)
    bool icons = false;         // Segoe MDL2 Assets merged into body and strong
    bool system = false;        // true when the system UI font was loaded
    float size = 15.0f;
};
inline Fonts& fonts() { static Fonts f; return f; }

inline bool fileExists(const std::string& p) {
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec);
}

inline std::string systemFontDirectory() {
    const char* windir = std::getenv("WINDIR");
    return std::string(windir ? windir : "C:/Windows") + "/Fonts/";
}

// Loads the UI fonts once, before the first frame. Falls back to Dear ImGui's built-in font when the system fonts
// are not present (other platforms, stripped systems); icons then fall back to short text labels.
inline void loadFonts(ImGuiIO& io, float size = 15.0f) {
    Fonts& f = fonts();
    f.size = size;
    const std::string dir = systemFontDirectory();
    const std::string regular = dir + "segoeui.ttf", semibold = dir + "seguisb.ttf", icons = dir + "segmdl2.ttf";
    static const ImWchar kIconRanges[] = {0xE700, 0xEDFF, 0};
    const bool haveIcons = fileExists(icons);
    auto addFont = [&](const std::string& file) -> ImFont* {
        ImFontConfig base;
        base.OversampleH = 2;
        base.OversampleV = 1;
        ImFont* font = io.Fonts->AddFontFromFileTTF(file.c_str(), size, &base);
        if (font && haveIcons) {
            ImFontConfig cfg;
            cfg.MergeMode = true;
            cfg.PixelSnapH = true;
            cfg.GlyphMinAdvanceX = size;
            cfg.GlyphOffset = ImVec2(0.0f, 1.0f);
            if (io.Fonts->AddFontFromFileTTF(icons.c_str(), size, &cfg, kIconRanges)) f.icons = true;
        }
        return font;
    };
    if (fileExists(regular)) {
        f.body = addFont(regular);
        f.strong = fileExists(semibold) ? addFont(semibold) : f.body;
        f.system = f.body != nullptr;
    }
    if (!f.body) {
        f.body = io.Fonts->AddFontDefault();
        f.strong = f.body;
        f.icons = false;
        f.system = false;
    }
    if (!f.strong) f.strong = f.body;
    io.FontDefault = f.body;
}

inline ImVec4 rgb(int r, int g, int b, float a = 1.0f) { return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a); }

// One accent colour (a clear sky blue), neutral charcoal panels, soft rounded controls.
struct Palette {
    static ImVec4 accent() { return rgb(46, 163, 242); }
    static ImVec4 accentSoft() { return rgb(46, 163, 242, 0.22f); }
    static ImVec4 success() { return rgb(88, 196, 120); }
    static ImVec4 warning() { return rgb(240, 180, 70); }
    static ImVec4 danger() { return rgb(235, 100, 95); }
    static ImVec4 panel() { return rgb(40, 41, 45); }
    static ImVec4 panelDark() { return rgb(30, 31, 34); }
    static ImVec4 titleBar() { return rgb(24, 25, 28); }
    static ImVec4 userBubble() { return rgb(40, 120, 200); }
    static ImVec4 assistantBubble() { return rgb(52, 54, 60); }
    static ImVec4 noteBubble() { return rgb(46, 48, 53); }
};

inline void applyTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.ChildRounding = 4.0f;
    style.FrameRounding = 4.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 4.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;
    style.WindowPadding = ImVec2(10, 8);
    style.FramePadding = ImVec2(8, 4);
    style.ItemSpacing = ImVec2(8, 6);
    style.ItemInnerSpacing = ImVec2(6, 4);
    style.IndentSpacing = 16.0f;
    style.ScrollbarSize = 11.0f;
    style.GrabMinSize = 10.0f;
    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
    style.SeparatorTextBorderSize = 1.0f;

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = rgb(232, 233, 236);
    c[ImGuiCol_TextDisabled] = rgb(140, 143, 150);
    c[ImGuiCol_WindowBg] = Palette::panel();
    c[ImGuiCol_ChildBg] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_PopupBg] = rgb(36, 37, 41, 0.98f);
    c[ImGuiCol_Border] = rgb(20, 21, 23);
    c[ImGuiCol_BorderShadow] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_FrameBg] = rgb(54, 56, 61);
    c[ImGuiCol_FrameBgHovered] = rgb(64, 66, 72);
    c[ImGuiCol_FrameBgActive] = rgb(72, 75, 82);
    c[ImGuiCol_TitleBg] = Palette::titleBar();
    c[ImGuiCol_TitleBgActive] = rgb(30, 31, 35);
    c[ImGuiCol_TitleBgCollapsed] = Palette::titleBar();
    c[ImGuiCol_MenuBarBg] = rgb(28, 29, 32);
    c[ImGuiCol_ScrollbarBg] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = rgb(80, 83, 90);
    c[ImGuiCol_ScrollbarGrabHovered] = rgb(100, 104, 112);
    c[ImGuiCol_ScrollbarGrabActive] = Palette::accent();
    c[ImGuiCol_CheckMark] = Palette::accent();
    c[ImGuiCol_SliderGrab] = Palette::accent();
    c[ImGuiCol_SliderGrabActive] = rgb(90, 185, 250);
    c[ImGuiCol_Button] = rgb(58, 60, 66);
    c[ImGuiCol_ButtonHovered] = rgb(70, 73, 80);
    c[ImGuiCol_ButtonActive] = Palette::accent();
    c[ImGuiCol_Header] = Palette::accentSoft();
    c[ImGuiCol_HeaderHovered] = rgb(255, 255, 255, 0.07f);
    c[ImGuiCol_HeaderActive] = rgb(46, 163, 242, 0.35f);
    c[ImGuiCol_Separator] = rgb(22, 23, 25);
    c[ImGuiCol_SeparatorHovered] = Palette::accent();
    c[ImGuiCol_SeparatorActive] = Palette::accent();
    c[ImGuiCol_ResizeGrip] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_ResizeGripHovered] = Palette::accentSoft();
    c[ImGuiCol_ResizeGripActive] = Palette::accent();
    c[ImGuiCol_Tab] = rgb(34, 35, 39);
    c[ImGuiCol_TabHovered] = rgb(62, 64, 70);
    c[ImGuiCol_TabSelected] = rgb(50, 52, 57);
    c[ImGuiCol_TabSelectedOverline] = Palette::accent();
    c[ImGuiCol_TabDimmed] = rgb(30, 31, 34);
    c[ImGuiCol_TabDimmedSelected] = rgb(44, 46, 50);
    c[ImGuiCol_TabDimmedSelectedOverline] = rgb(46, 163, 242, 0.5f);
    c[ImGuiCol_PlotLines] = Palette::accent();
    c[ImGuiCol_PlotHistogram] = Palette::accent();
    c[ImGuiCol_TableHeaderBg] = rgb(36, 37, 41);
    c[ImGuiCol_TableBorderStrong] = rgb(22, 23, 25);
    c[ImGuiCol_TableBorderLight] = rgb(48, 50, 54);
    c[ImGuiCol_TableRowBgAlt] = rgb(255, 255, 255, 0.02f);
    c[ImGuiCol_TextSelectedBg] = rgb(46, 163, 242, 0.35f);
    c[ImGuiCol_DragDropTarget] = Palette::warning();
    c[ImGuiCol_NavCursor] = Palette::accent();
    c[ImGuiCol_ModalWindowDimBg] = rgb(0, 0, 0, 0.45f);
}

inline ImU32 u32(const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); }

// Text of an icon, or its fallback when the icon font is missing.
inline const char* glyph(const char* icon, const char* fallback) { return fonts().icons ? icon : fallback; }

inline void tooltip(const char* text) {
    if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", text);
}

// Square toolbar button with an icon (or a short text fallback); `active` shows a toggled state.
inline bool iconButton(const char* id, const char* icon, const char* fallback, const char* tip, bool active = false,
                       bool enabled = true, float size = 0.0f) {
    const char* text = glyph(icon, fallback);
    const float s = size > 0.0f ? size : ImGui::GetFrameHeight() + 4.0f;
    const ImVec2 ts = ImGui::CalcTextSize(text);
    const ImVec2 box(std::max(s, ts.x + 12.0f), s);
    if (!enabled) ImGui::BeginDisabled();
    const bool pressed = ImGui::InvisibleButton(id, box);
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    const bool held = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (active) dl->AddRectFilled(a, b, u32(Palette::accentSoft()), 4.0f);
    if (enabled && (hovered || held)) dl->AddRectFilled(a, b, u32(rgb(255, 255, 255, held ? 0.14f : 0.08f)), 4.0f);
    const ImVec4 col = !enabled ? ImGui::GetStyle().Colors[ImGuiCol_TextDisabled] : active ? Palette::accent() : rgb(222, 224, 228);
    dl->AddText(ImVec2(a.x + (box.x - ts.x) * 0.5f, a.y + (box.y - ts.y) * 0.5f), u32(col), text);
    if (!enabled) ImGui::EndDisabled();
    tooltip(tip);
    return pressed && enabled;
}

// Text toolbar button (same look as iconButton; the text is drawn, not a visible widget label).
inline bool textButton(const char* id, const char* text, const char* tip, bool active = false, bool enabled = true) {
    const float h = ImGui::GetFrameHeight() + 4.0f;
    const ImVec2 ts = ImGui::CalcTextSize(text);
    const ImVec2 box(ts.x + 16.0f, h);
    if (!enabled) ImGui::BeginDisabled();
    const bool pressed = ImGui::InvisibleButton(id, box);
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (active) dl->AddRectFilled(a, b, u32(Palette::accentSoft()), 4.0f);
    if (enabled && hovered) dl->AddRectFilled(a, b, u32(rgb(255, 255, 255, 0.08f)), 4.0f);
    const ImVec4 col = !enabled ? ImGui::GetStyle().Colors[ImGuiCol_TextDisabled] : active ? Palette::accent() : rgb(222, 224, 228);
    dl->AddText(ImVec2(a.x + 8.0f, a.y + (h - ts.y) * 0.5f), u32(col), text);
    if (!enabled) ImGui::EndDisabled();
    tooltip(tip);
    return pressed && enabled;
}

// Filled pill button (primary actions such as "Send" or "Apply").
inline bool pillButton(const char* id, const char* text, const ImVec4& fill, bool enabled = true, float width = 0.0f) {
    const float h = ImGui::GetFrameHeight() + 2.0f;
    const ImVec2 ts = ImGui::CalcTextSize(text);
    const ImVec2 box(width > 0.0f ? width : ts.x + 24.0f, h);
    if (!enabled) ImGui::BeginDisabled();
    const bool pressed = ImGui::InvisibleButton(id, box);
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImVec4 c = fill;
    if (!enabled) c.w *= 0.4f;
    else if (held) c = ImVec4(c.x * 0.85f, c.y * 0.85f, c.z * 0.85f, c.w);
    else if (hovered) c = ImVec4(std::min(1.0f, c.x * 1.12f), std::min(1.0f, c.y * 1.12f), std::min(1.0f, c.z * 1.12f), c.w);
    dl->AddRectFilled(a, b, u32(c), h * 0.5f);
    dl->AddText(ImVec2(a.x + (box.x - ts.x) * 0.5f, a.y + (h - ts.y) * 0.5f), u32(enabled ? rgb(255, 255, 255) : rgb(200, 200, 200, 0.6f)), text);
    if (!enabled) ImGui::EndDisabled();
    return pressed && enabled;
}

// Outline chip (suggestions in the assistant).
inline bool chip(const char* id, const char* text) {
    const float h = ImGui::GetFrameHeight();
    const ImVec2 ts = ImGui::CalcTextSize(text);
    const ImVec2 box(ts.x + 20.0f, h);
    const bool pressed = ImGui::InvisibleButton(id, box);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    dl->AddRectFilled(a, b, u32(hovered ? Palette::accentSoft() : rgb(255, 255, 255, 0.04f)), h * 0.5f);
    dl->AddRect(a, b, u32(hovered ? Palette::accent() : rgb(255, 255, 255, 0.16f)), h * 0.5f);
    dl->AddText(ImVec2(a.x + 10.0f, a.y + (h - ts.y) * 0.5f), u32(rgb(225, 228, 233)), text);
    return pressed;
}

// Vertical separator between toolbar groups.
inline void toolbarSeparator() {
    ImGui::SameLine(0.0f, 4.0f);
    const float h = ImGui::GetFrameHeight() + 4.0f;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x + 2.0f, p.y + 5.0f), ImVec2(p.x + 2.0f, p.y + h - 5.0f), u32(rgb(255, 255, 255, 0.12f)));
    ImGui::Dummy(ImVec2(5.0f, h));
    ImGui::SameLine(0.0f, 4.0f);
}

// Wraps the next toolbar item to a new row when it would not fit (call before each item except the first).
inline void toolbarNext(float nextWidth) {
    const float right = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
    ImGui::SameLine(0.0f, 2.0f);
    if (ImGui::GetCursorScreenPos().x + nextWidth > right) ImGui::NewLine();
}

// Full-width title bar (CLO-style window header): centred title, optional right-aligned note.
inline void titleBar(const char* title, const char* note = nullptr, float height = 0.0f) {
    const float h = height > 0.0f ? height : ImGui::GetFontSize() + 10.0f;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), u32(Palette::titleBar()));
    ImGui::PushFont(fonts().strong, 0.0f);
    const ImVec2 ts = ImGui::CalcTextSize(title);
    dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), u32(rgb(214, 217, 222)), title);
    ImGui::PopFont();
    if (note && *note) {
        const ImVec2 ns = ImGui::CalcTextSize(note);
        dl->AddText(ImVec2(p.x + w - ns.x - 10.0f, p.y + (h - ns.y) * 0.5f), u32(rgb(150, 153, 160)), note);
    }
    ImGui::Dummy(ImVec2(w, h));
}

// Section caption inside a panel (small caps-like, dimmed).
inline void caption(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, rgb(150, 154, 162));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
}

// Side tab with text rotated 90 degrees (reads top to bottom), like the LIBRARY / HISTORY strip.
inline bool verticalTab(const char* id, const char* text, const char* iconText, bool active, float width) {
    const ImVec2 ts = ImGui::CalcTextSize(text);
    const char* ic = fonts().icons ? iconText : nullptr;
    const float iconH = ic ? ImGui::GetFontSize() + 8.0f : 0.0f;
    const ImVec2 size(width, ts.x + 22.0f + iconH);
    const bool pressed = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (active) {
        dl->AddRectFilled(a, b, u32(rgb(255, 255, 255, 0.06f)));
        dl->AddRectFilled(a, ImVec2(a.x + 3.0f, b.y), u32(Palette::accent()));
    } else if (hovered) {
        dl->AddRectFilled(a, b, u32(rgb(255, 255, 255, 0.04f)));
    }
    const ImU32 col = u32(active ? rgb(240, 242, 245) : hovered ? rgb(215, 218, 223) : rgb(150, 153, 160));
    if (ic) {
        const ImVec2 is = ImGui::CalcTextSize(ic);
        dl->AddText(ImVec2(a.x + (width - is.x) * 0.5f, a.y + 8.0f), active ? u32(Palette::accent()) : col, ic);
    }
    const ImVec2 centre(a.x + width * 0.5f, a.y + iconH + 11.0f + ts.x * 0.5f);
    const int start = dl->VtxBuffer.Size;
    // The text is laid out horizontally first (wider than the strip): lift the clip rectangle so no glyph is culled
    // before the rotation, then clip to the tab again for drawing.
    dl->PushClipRect(ImVec2(a.x - ts.x, a.y), ImVec2(a.x + ts.x + width, b.y), false);
    dl->AddText(ImVec2(centre.x - ts.x * 0.5f, centre.y - ts.y * 0.5f), col, text);
    dl->PopClipRect();
    for (int i = start; i < dl->VtxBuffer.Size; ++i) {   // rotate +90 degrees (clockwise on screen) about the centre
        ImDrawVert& v = dl->VtxBuffer[i];
        const float dx = v.pos.x - centre.x, dy = v.pos.y - centre.y;
        v.pos = ImVec2(centre.x - dy, centre.y + dx);
    }
    return pressed;
}

struct RowResult {
    bool clicked = false;
    bool doubleClicked = false;
    bool hovered = false;
};

// List row with a coloured tile (swatch or icon), a title and an optional dimmed subtitle.
inline RowResult listRow(const char* id, const char* tileIcon, const ImVec4& tile, const char* title, const char* subtitle,
                         bool selected, bool checked = false) {
    RowResult r;
    const float line = ImGui::GetTextLineHeight();
    const float h = subtitle && *subtitle ? line * 2.0f + 8.0f : line + 12.0f;
    r.clicked = ImGui::Selectable(id, selected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0.0f, h));
    r.doubleClicked = r.clicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    r.hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    float x = a.x + 4.0f;
    if (checked) {
        const char* mark = glyph(icon::Check, "*");
        dl->AddText(ImVec2(x, a.y + (h - line) * 0.5f), u32(Palette::accent()), mark);
    }
    x += ImGui::GetFontSize() + 2.0f;
    const float ts = h - 8.0f;
    const ImVec2 t0(x, a.y + 4.0f), t1(x + ts, a.y + 4.0f + ts);
    dl->AddRectFilled(t0, t1, u32(tile), 4.0f);
    dl->AddRect(t0, t1, u32(rgb(255, 255, 255, 0.10f)), 4.0f);
    if (tileIcon && fonts().icons) {
        const ImVec2 is = ImGui::CalcTextSize(tileIcon);
        const float lum = tile.x * 0.3f + tile.y * 0.59f + tile.z * 0.11f;
        dl->AddText(ImVec2(t0.x + (ts - is.x) * 0.5f, t0.y + (ts - is.y) * 0.5f), u32(lum > 0.6f ? rgb(30, 30, 30, 0.8f) : rgb(255, 255, 255, 0.9f)), tileIcon);
    }
    x += ts + 10.0f;
    const float clipR = b.x - 4.0f;
    ImGui::PushClipRect(ImVec2(x, a.y), ImVec2(clipR, b.y), true);
    if (subtitle && *subtitle) {
        dl->AddText(ImVec2(x, a.y + 3.0f), u32(rgb(232, 233, 236)), title);
        dl->AddText(ImVec2(x, a.y + 4.0f + line), u32(rgb(145, 148, 156)), subtitle);
    } else {
        dl->AddText(ImVec2(x, a.y + (h - line) * 0.5f), u32(rgb(232, 233, 236)), title);
    }
    ImGui::PopClipRect();
    return r;
}

// Three animated dots ("typing ...").
inline void typingDots(const ImVec4& colour) {
    const float r = 3.0f, gap = 9.0f;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = ImGui::GetTextLineHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float t = static_cast<float>(ImGui::GetTime());
    for (int i = 0; i < 3; ++i) {
        const float phase = 0.5f + 0.5f * std::sin(t * 5.0f - i * 0.9f);
        ImVec4 c = colour;
        c.w *= 0.35f + 0.65f * phase;
        dl->AddCircleFilled(ImVec2(p.x + r + i * gap, p.y + h * 0.5f - phase * 2.0f), r, u32(c));
    }
    ImGui::Dummy(ImVec2(gap * 3.0f, h));
}

// Round avatar with an icon or initials.
inline void avatarBadge(const ImVec2& centre, float radius, const ImVec4& fill, const char* text) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddCircleFilled(centre, radius, u32(fill), 24);
    const ImVec2 ts = ImGui::CalcTextSize(text);
    dl->AddText(ImVec2(centre.x - ts.x * 0.5f, centre.y - ts.y * 0.5f), u32(rgb(255, 255, 255)), text);
}

// Chat bubble: user messages on the right (accent), assistant on the left with a round badge. Right-click copies.
inline void chatBubble(const char* id, bool fromUser, const std::string& text, const ImVec4& fill, const char* badge) {
    const float avail = ImGui::GetContentRegionAvail().x;
    const float badgeR = 13.0f;
    const float maxW = std::max(120.0f, (avail - badgeR * 2.0f - 16.0f) * (fromUser ? 0.86f : 0.92f));
    const ImVec2 pad(11.0f, 8.0f);
    const ImVec2 ts = ImGui::CalcTextSize(text.c_str(), nullptr, false, maxW - pad.x * 2.0f);
    const ImVec2 bubble(std::min(maxW, ts.x + pad.x * 2.0f), ts.y + pad.y * 2.0f);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float bx;
    if (fromUser) {
        bx = origin.x + avail - bubble.x - 2.0f;
    } else {
        avatarBadge(ImVec2(origin.x + badgeR, origin.y + badgeR + 2.0f), badgeR, Palette::accent(), badge);
        bx = origin.x + badgeR * 2.0f + 8.0f;
    }
    const ImVec2 a(bx, origin.y), b(bx + bubble.x, origin.y + bubble.y);
    dl->AddRectFilled(a, b, u32(fill), 12.0f);
    dl->AddText(nullptr, 0.0f, ImVec2(a.x + pad.x, a.y + pad.y), u32(rgb(240, 242, 245)), text.c_str(), nullptr, maxW - pad.x * 2.0f);
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton(id, bubble);
    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Copy message")) ImGui::SetClipboardText(text.c_str());
        ImGui::EndPopup();
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x, b.y + 6.0f));
    ImGui::Dummy(ImVec2(avail, 0.0f));
}

// Small coloured status dot followed by text on the same line.
inline void statusDot(const ImVec4& colour) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = ImGui::GetTextLineHeight();
    ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + 5.0f, p.y + h * 0.5f + 1.0f), 4.0f, u32(colour), 12);
    ImGui::Dummy(ImVec2(12.0f, h));
    ImGui::SameLine(0.0f, 4.0f);
}

} // namespace studio
} // namespace ui
} // namespace clo3d
