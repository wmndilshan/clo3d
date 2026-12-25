#pragma once
// Desktop UI script driver (phase 13; PHASE_13_IMPLEMENTATION_REPORT.md, "Desktop UI verification").
//
//   clo3d_desktop --ui-script FILE.json [--outfit-builder-tab]
//
// Runs a JSON script against the REAL application window: controls are found by their visible label through the
// Dear ImGui test-engine hooks (cpp/ui_test/ImGuiTestHooks.h) and operated with real input events queued on ImGuiIO
// (mouse move / button, wheel, keys, characters), exactly the path a user's mouse and keyboard take through the
// GLFW backend. Nothing calls the session or the panels directly: a step passes only if the widget exists, is
// visible, reacts to the input, and the application state observed afterwards (the same state the panels show) is
// what the step expects. A step that cannot find its control, or an expectation that does not hold, fails the run.
//
// Script: {"name": "...", "clean": ["file", ...], "steps": [ step, ... ]} ("clean": removed before the run); a step is one of
//   {"click": "Label", "window": "...", "nth": 0, "prefix": false, "x_frac": 0.5}
//                                                         press and release the left button over the control
//   {"reveal": "Tab", "by_clicking": "##>", "window": "...", "max": 12}   press a control until "Tab" is visible
//   any step locating a control may add "scroll_near": "Visible label" (phase 14): when the control is not submitted
//   yet, the wheel scrolls the (child) window of that visible control, over it
//   {"open": "Header"} / {"close": "Header"}               click a tree node / collapsing header only if needed
//   {"set_text": "Label", "text": "..."}                  click an input, select all, type, Enter
//   {"set_value": "Label", "value": 0.02}                 ctrl+click a slider / drag (text entry), type, Enter
//   {"wait_frames": N}
//   {"wait_idle": true, "timeout_frames": N}              until no build job, no fit and no pending outfit build
//   {"expect": [ {"ptr": "/json/pointer", "eq"|"ne"|"ge"|"le"|"contains"|"not_contains"|"exists"|"eq_var"|"ne_var": ...},
//                {"file": "path", "exists": true, "min_bytes": N} ]}
//   {"save": {"ptr": "/...", "as": "name"}}                remember a state value (compare later with eq_var)
//   {"close_window": true}                                 the window's close button / Alt+F4 (sets the same GLFW flag)
//   {"expect_exit": true}                                  the application closes now (must be the last step; closing at
//                                                          any other step fails the run)
//   {"expect_stripes": {"rect": "/ptr", "y_frac": 0.7, "min": N, "max": M}}   reads the drawn pixels: light / dark changes
//                                                          along the middle 60 % of a row of the screen rectangle at /ptr
//   {"wait_until": [ ...expectations... ], "timeout_frames": N}   until they all hold (phase 15)
//   {"kill_process": true}                                 the process ends at once, as in a crash (phase 15): no cleanup,
//                                                          no destructors, exit code 9
//   {"end_session": true}                                  the window gets Windows' "session is ending" message (phase 15)
//   {"frames_begin": "name"} / {"frames_end": "name"}      measure the frames in between (UI_FRAMES line; phase 15)
//   {"scene_save": "name"}                                 remember the 3D scene as drawn (phase 16), without its upper part, where the text about
//                                                          the garment is
//   {"scene_compare": {"with": "name", "min": 0.01, "max": 1}}   the share of its pixels that differ now
//   {"fit_control": {"fail_at": N} | {"hold_at": N} | {"release": true} | {}}   fits started afterwards (phase 16): end with an injected error
//                                                          at step N / wait at step N until "release" or a cancel / run normally ({}).
//                                                          Replaces waiting for a moment inside a fit; the arithmetic is not touched
//   {"log": "text"}
// The state is a JSON snapshot taken after the frame (UiScriptDriver::State callback): document, panel feedback,
// build result, fit report, metrics, files.
#include "DocumentOutfitJob.h"
#include "cpp/fitting/GarmentFitJob.h"
#include "cpp/ui_test/ImGuiTestHooks.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace clo3d::ui {

class UiScriptDriver {
public:
    using State = std::function<nlohmann::json()>;

    bool load(const std::string& path, std::string& err) {
        std::ifstream f(path);
        if (!f) { err = "cannot open UI script " + path; return false; }
        try { f >> script_; } catch (const std::exception& e) { err = std::string("UI script parse error: ") + e.what(); return false; }
        if (!script_.contains("steps") || !script_["steps"].is_array()) { err = "UI script has no steps array"; return false; }
        name_ = script_.value("name", path);
        // Files the script expects the UI to write are removed first, so a stale file cannot satisfy a check.
        if (script_.contains("clean"))
            for (const auto& c : script_["clean"]) { std::error_code ec; std::filesystem::remove(c.get<std::string>(), ec); }
        return true;
    }
    // Reads `width` RGB pixels from (x, y) (top-left origin) of the frame just drawn.
    using ReadRow = std::function<std::vector<uint8_t>(int x, int y, int width)>;
    void setReadRow(ReadRow f) { readRow_ = std::move(f); }
    void setCloseWindow(std::function<void()> f) { closeWindow_ = std::move(f); }
    void setEndSession(std::function<void()> f) { endSession_ = std::move(f); }
    // Applies a "fit_control" to the application's next fits.
    void setFitControl(std::function<void(const nlohmann::json&)> f) { fitControl_ = std::move(f); }
    // The test hook of a "fit_control" step, for the fit job. "release" lets every fit held so far go on.
    static std::function<void(const char*, const clo3d::BackgroundJob<clo3d::GarmentFitResult, DocumentOwner>::Run&)> fitHook(const nlohmann::json& c) {
        static const auto released = std::make_shared<std::atomic<int>>(0);
        if (c.value("release", false)) ++*released;
        const int failAt = c.value("fail_at", -1), holdAt = c.value("hold_at", -1);
        if (failAt < 0 && holdAt < 0) return {};
        return [failAt, holdAt, gate = released, open = released->load()](const char* point, const auto& run) {
            if (std::strcmp(point, "step") != 0) return;
            const int step = run.pointCount("step");
            if (step == failAt) throw std::runtime_error("injected fitting failure");
            while (step == holdAt && *gate == open && !run.cancelRequested()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        };
    }
    void setKill(std::function<void()> f) { kill_ = std::move(f); }
    // Main-thread time of the last frame, from the start of the loop to the buffer swap.
    void frameTime(double ms) { if (measuring_) frameMs_.push_back(ms); }
    // The application is about to close (its close request was approved).
    void appClosing() {
        if (done_) return;
        const auto& steps = script_["steps"];
        // The approving click / close request may still be settling (it only waits then): the exit belongs to the next step.
        const bool settling = step_ < steps.size() && ((steps[step_].contains("click") && sub_ >= 2) || steps[step_].contains("close_window"));
        const size_t i = settling ? step_ + 1 : step_;
        if (i + 1 == steps.size() && steps[i].contains("expect_exit")) {
            std::printf("UI_OK the application closed\n");
            step_ = steps.size();
            finish(true, "");
        } else fail("the application closed unexpectedly");
    }
    bool done() const { return done_; }
    bool passed() const { return passed_; }
    int stepsRun() const { return static_cast<int>(step_); }

    // Before ImGui::NewFrame (after the platform backend's NewFrame): queue this frame's input events.
    void inject(ImGuiIO& io) {
        io.ConfigInputTrickleEventQueue = false;   // one scripted event batch = one frame
        if (hasPos_) io.AddMousePosEvent(pos_.x, pos_.y);
        for (const auto& e : pending_) e(io);
        pending_.clear();
    }

    // After the frame has been rendered (uitest::frameEnded() already called): advance the script.
    void afterFrame(const State& state) {
        if (done_) return;
        ++frame_;
        const auto& steps = script_["steps"];
        if (step_ >= steps.size()) { finish(true, ""); return; }
        const nlohmann::json& s = steps[step_];
        cur_ = &s;
        if (step_ != startedStep_) {   // first frame of this step (sub_ alone cannot tell: waits stay at sub_ 0)
            startedStep_ = step_;
            stepFrames_ = 0;
            std::printf("UI_STEP %zu %s\n", step_ + 1, s.dump().c_str());
        }
        ++stepFrames_;
        if (stepFrames_ > maxFramesPerStep(s)) { fail("timed out after " + std::to_string(stepFrames_) + " frames"); return; }
        if (s.contains("log")) { std::printf("UI_LOG %s\n", s["log"].get<std::string>().c_str()); next(); return; }
        if (s.contains("expect_exit")) return;   // passed by appClosing(); fails by timeout if the application stays open
        if (s.contains("close_window")) {
            if (stepFrames_ == 1) { if (!closeWindow_) { fail("close_window: no window"); return; } closeWindow_(); }
            if (stepFrames_ >= 4) next();   // the main loop has handled the request and drawn its effect
            return;
        }
        if (s.contains("end_session")) { if (endSession_) endSession_(); next(); return; }
        if (s.contains("kill_process")) { std::printf("UI_KILL\n"); std::fflush(stdout); if (kill_) kill_(); fail("kill_process: still running"); return; }
        if (s.contains("frames_begin")) { frameMs_.clear(); measuring_ = true; next(); return; }
        if (s.contains("frames_end")) { reportFrames(s["frames_end"].get<std::string>()); next(); return; }
        if (s.contains("scene_save") || s.contains("scene_compare")) {
            const nlohmann::json r = state()["scene_rect"];
            std::vector<uint8_t> now;
            const int x0 = r[0], y0 = r[1], x1 = r[2], y1 = r[3];
            for (int y = y0 + (y1 - y0) / 5; readRow_ && y < y1 - 30; y += 3) { const auto row = readRow_(x0 + 2, y, x1 - x0 - 4); now.insert(now.end(), row.begin(), row.end()); }
            if (now.empty()) { fail("the 3D scene is not visible"); return; }
            if (s.contains("scene_save")) { scenes_[s["scene_save"].get<std::string>()] = std::move(now); next(); return; }
            const auto& c = s["scene_compare"];
            const auto& before = scenes_[c["with"].get<std::string>()];
            size_t differ = 0;
            for (size_t i = 0; i + 2 < now.size() && before.size() == now.size(); i += 3) differ += std::abs(now[i] - before[i]) + std::abs(now[i + 1] - before[i + 1]) + std::abs(now[i + 2] - before[i + 2]) > 12;
            const double share = before.size() == now.size() ? 3.0 * static_cast<double>(differ) / static_cast<double>(now.size()) : 1.0;
            std::printf("UI_SCENE differs from \"%s\" in %.4f of %zu pixels\n", c["with"].get<std::string>().c_str(), share, now.size() / 3);
            if (share < c.value("min", 0.0) || share > c.value("max", 1.0)) { fail("3D scene: " + std::to_string(share) + " of the pixels differ from \"" + c["with"].get<std::string>() + "\""); return; }
            next();
            return;
        }
        if (s.contains("fit_control")) { if (fitControl_) fitControl_(s["fit_control"]); next(); return; }
        if (s.contains("wait_until")) { std::string why; if (holds(s["wait_until"], state(), why)) { std::printf("UI_OK reached after %d frames\n", stepFrames_); next(); } return; }
        if (s.contains("wait_frames")) { if (stepFrames_ >= s["wait_frames"].get<int>()) next(); return; }
        if (s.contains("wait_idle")) {
            const nlohmann::json st = state();
            if (!st["busy"].get<bool>() && stepFrames_ > 2) next();
            return;
        }
        if (s.contains("expect_stripes")) {
            const auto& c = s["expect_stripes"];
            const nlohmann::json r = state()[nlohmann::json::json_pointer(c["rect"].get<std::string>())];
            const float x0 = r[0], y0 = r[1], x1 = r[2], y1 = r[3];
            const int w = static_cast<int>((x1 - x0) * 0.6f);
            const std::vector<uint8_t> px = readRow_ && w > 0 ? readRow_(static_cast<int>(x0 + (x1 - x0) * 0.2f), static_cast<int>(y0 + (y1 - y0) * c.value("y_frac", 0.7f)), w)
                                                              : std::vector<uint8_t>();
            int lo = 255, hi = 0, changes = 0;
            for (size_t i = 0; i + 2 < px.size(); i += 3) { lo = std::min<int>(lo, px[i]); hi = std::max<int>(hi, px[i]); }
            bool light = !px.empty() && px[0] > (lo + hi) / 2;
            for (size_t i = 3; hi - lo > 40 && i + 2 < px.size(); i += 3)
                if ((px[i] > (lo + hi) / 2) != light) { light = !light; ++changes; }
            std::printf("UI_PIXELS width=%d red=%d..%d changes=%d\n", w, lo, hi, changes);
            if (changes < c.value("min", 0) || changes > c.value("max", 1000000)) { fail("stripes: " + std::to_string(changes) + " light / dark changes"); return; }
            next();
            return;
        }
        if (s.contains("expect")) { expect(s["expect"], state()); return; }
        if (s.contains("save")) {
            const nlohmann::json st = state();
            const auto ptr = nlohmann::json::json_pointer(s["save"]["ptr"].get<std::string>());
            if (!st.contains(ptr)) { fail("save: no state at " + s["save"]["ptr"].get<std::string>()); return; }
            vars_[s["save"]["as"].get<std::string>()] = st[ptr];
            next();
            return;
        }
        if (s.contains("reveal")) { revealStep(s); return; }
        if (s.contains("click")) { clickStep(s, s["click"].get<std::string>(), false); return; }
        if (s.contains("open") || s.contains("close")) { openStep(s); return; }
        if (s.contains("set_text")) { textStep(s, s["set_text"].get<std::string>(), s["text"].get<std::string>(), false); return; }
        if (s.contains("set_value")) {
            char buf[64];
            std::snprintf(buf, sizeof buf, "%.6g", s["value"].get<double>());
            textStep(s, s["set_value"].get<std::string>(), buf, true);
            return;
        }
        fail("unknown step");
    }

    nlohmann::json resultJson() const {
        return {{"script", name_}, {"passed", passed_}, {"steps_run", step_}, {"steps_total", script_.contains("steps") ? script_["steps"].size() : 0},
                {"frames", frame_}, {"error", error_}, {"measured", frames_}};
    }

private:
    nlohmann::json script_;
    std::string name_, error_;
    size_t step_ = 0, startedStep_ = static_cast<size_t>(-1);
    int sub_ = 0, stepFrames_ = 0, frame_ = 0, scrollTries_ = 0;
    int lastWheelFrame_ = -100;   // phase 14: a wheel scroll shows one frame later; press only on settled rectangles
    bool done_ = false, passed_ = false, hasPos_ = false;
    ImVec2 pos_{0, 0};
    std::vector<std::function<void(ImGuiIO&)>> pending_;
    std::map<std::string, nlohmann::json> vars_;
    std::function<void()> closeWindow_;
    std::function<void()> endSession_, kill_;
    std::function<void(const nlohmann::json&)> fitControl_;
    ReadRow readRow_;
    std::map<std::string, std::vector<uint8_t>> scenes_;
    bool measuring_ = false;
    std::vector<double> frameMs_;
    nlohmann::json frames_ = nlohmann::json::object();

    void reportFrames(const std::string& name) {
        measuring_ = false;
        std::vector<double> v = frameMs_;
        std::sort(v.begin(), v.end());
        if (v.empty()) return;
        auto at = [&](double q) { return v[std::min(v.size() - 1, static_cast<size_t>(q * static_cast<double>(v.size())))]; };
        const auto over = [&](double ms) { return static_cast<size_t>(v.end() - std::upper_bound(v.begin(), v.end(), ms)); };
        frames_[name] = {{"frames", v.size()}, {"median_ms", at(0.5)}, {"p95_ms", at(0.95)}, {"max_ms", v.back()}, {"over_33ms", over(33.4)}, {"over_100ms", over(100.0)}};
        std::printf("UI_FRAMES %s %s\n", name.c_str(), frames_[name].dump().c_str());
    }

    static int maxFramesPerStep(const nlohmann::json& s) {
        if (s.contains("timeout_frames")) return s["timeout_frames"].get<int>();
        if (s.contains("wait_frames")) return s["wait_frames"].get<int>() + 2;
        if (s.contains("wait_idle")) return 60 * 60 * 20;   // 20 min at 60 fps
        if (s.contains("wait_until")) return 60 * 60 * 5;
        return 600;
    }
    void next() { ++step_; sub_ = 0; scrollTries_ = 0; }
    void finish(bool ok, const std::string& err) {
        done_ = true;
        passed_ = ok;
        error_ = err;
    }
    void fail(const std::string& why) {
        const std::string msg = "step " + std::to_string(step_ + 1) + ": " + why;
        std::printf("UI_FAIL %s\n", msg.c_str());
        finish(false, msg);
    }

    // Finds a visible control; scrolls its window with the mouse wheel when it is clipped or not yet submitted.
    const uitest::ItemRecord* locate(const nlohmann::json& s, const std::string& label) {
        const std::string window = s.value("window", std::string());
        const int nth = s.value("nth", 0);
        const uitest::ItemRecord* r = uitest::find(label, window, nth, s.value("prefix", false));
        // Phase 14: "scroll_near": a visible control in the same (child) window, used when the target is not submitted
        // yet; the wheel is sent over that control (a root window's centre may be another child, e.g. a zooming canvas).
        const uitest::ItemRecord* near = (!r && s.contains("scroll_near")) ? uitest::find(s["scroll_near"].get<std::string>(), window, 0, true) : nullptr;
        const std::string scrollWindow = r ? (r->innerWindow.empty() ? r->window : r->innerWindow)
                                       : near ? near->innerWindow
                                       : (window.empty() ? std::string("Character & Garment Studio") : window);
        ImGuiWindow* w = ImGui::FindWindowByName(scrollWindow.c_str());
        while (w && w->ScrollMax.y <= 0.0f && w->ParentWindow && (w->Flags & ImGuiWindowFlags_ChildWindow)) w = w->ParentWindow;   // the window that scrolls
        auto wheel = [&](float dy) {
            if (!w) return;
            ImVec2 c((w->InnerRect.Min.x + w->InnerRect.Max.x) * 0.5f, (w->InnerRect.Min.y + w->InnerRect.Max.y) * 0.5f);
            const uitest::ItemRecord* over = r ? r : near;
            if (over) {   // over the control itself (horizontally), inside the visible part of its window
                c.x = 0.5f * (over->min.x + over->max.x);
                c.y = std::clamp(0.5f * (over->min.y + over->max.y), over->clipMin.y + 4.0f, over->clipMax.y - 4.0f);
            }
            pos_ = c;
            hasPos_ = true;
            pending_.push_back([dy](ImGuiIO& io) { io.AddMouseWheelEvent(0.0f, dy); });
            lastWheelFrame_ = ImGui::GetFrameCount();
        };
        if (r) {
            const float cy = 0.5f * (r->min.y + r->max.y);
            if (cy >= r->clipMin.y + 2.0f && cy <= r->clipMax.y - 2.0f) {   // visible
                if (ImGui::GetFrameCount() - lastWheelFrame_ < 3) return nullptr;   // the last scroll is not drawn yet
                return r;
            }
            if (scrollTries_++ > 200) return nullptr;
            wheel(cy < r->clipMin.y ? 1.0f : -1.0f);
            return nullptr;
        }
        // Not submitted: scan the window downwards, then from the top.
        if (!w || scrollTries_++ > 200) return nullptr;
        if (w->Scroll.y >= w->ScrollMax.y - 0.5f) {
            if (scrollTries_ > 100) return nullptr;
            ImGui::SetScrollY(w, 0.0f);   // back to the top (a user would drag the scrollbar); the scan continues downwards
            lastWheelFrame_ = ImGui::GetFrameCount();   // phase 14: press only once this scroll is drawn
            return nullptr;
        }
        wheel(-2.0f);
        return nullptr;
    }
    bool locateOrWait(const nlohmann::json& s, const std::string& label, const uitest::ItemRecord*& r) {
        r = locate(s, label);
        if (r) return true;
        if (scrollTries_ > 200) {
            // Diagnostics: what the last frame did contain (window: text).
            const auto& items = uitest::lastFrameItems();
            std::printf("UI_ITEMS %zu recorded in the last frame:\n", items.size());
            for (size_t i = 0; i < items.size() && i < 120; ++i)
                std::printf("  [%s] \"%s\" (%.0f,%.0f)-(%.0f,%.0f) clip y %.0f..%.0f\n", items[i].window.c_str(), items[i].label.c_str(), items[i].min.x, items[i].min.y,
                            items[i].max.x, items[i].max.y, items[i].clipMin.y, items[i].clipMax.y);
            fail("UI control not found or not visible: \"" + label + "\"");
        }
        return false;
    }
    void pressAt(const ImVec2& p, bool ctrl) {
        pos_ = p;
        hasPos_ = true;
        if (ctrl) pending_.push_back([](ImGuiIO& io) { io.AddKeyEvent(ImGuiMod_Ctrl, true); io.AddKeyEvent(ImGuiKey_LeftCtrl, true); });
        pending_.push_back([](ImGuiIO& io) { io.AddMouseButtonEvent(0, true); });
    }
    void release(bool ctrl) {
        pending_.push_back([](ImGuiIO& io) { io.AddMouseButtonEvent(0, false); });
        if (ctrl) pending_.push_back([](ImGuiIO& io) { io.AddKeyEvent(ImGuiKey_LeftCtrl, false); io.AddKeyEvent(ImGuiMod_Ctrl, false); });
    }
    // Press point: the rectangle's centre, or x_frac of its width (grouped widgets: InputInt = field + buttons + label).
    const nlohmann::json* cur_ = nullptr;
    ImVec2 centre(const uitest::ItemRecord& r) const {
        const float fx = cur_ ? cur_->value("x_frac", 0.5f) : 0.5f;
        // Only the part of the rectangle inside its window's clip rectangle can receive the press.
        const float x0 = std::max(r.min.x, r.clipMin.x), x1 = std::min(r.max.x, r.clipMax.x);
        const float y0 = std::max(r.min.y, r.clipMin.y), y1 = std::min(r.max.y, r.clipMax.y);
        if (x1 <= x0 || y1 <= y0) return ImVec2(r.min.x + fx * (r.max.x - r.min.x), 0.5f * (r.min.y + r.max.y));
        return ImVec2(x0 + fx * (x1 - x0), 0.5f * (y0 + y1));
    }
    static bool visibleEnough(const uitest::ItemRecord& r) {   // at least 4 px of the control inside the clip rectangle
        return std::min(r.max.x, r.clipMax.x) - std::max(r.min.x, r.clipMin.x) >= 4.0f &&
               std::min(r.max.y, r.clipMax.y) - std::max(r.min.y, r.clipMin.y) >= 4.0f;
    }

    // sub 0: locate; 1: hover; 2: press; 3: release; 4: settle (the click's effect is visible in this frame's state).
    void clickStep(const nlohmann::json& s, const std::string& label, bool) {
        if (sub_ == 0) {
            const uitest::ItemRecord* r = nullptr;
            if (!locateOrWait(s, label, r)) return;
            pos_ = centre(*r);
            hasPos_ = true;
            sub_ = 1;
            return;
        }
        if (sub_ == 1) { pressAt(pos_, false); sub_ = 2; return; }
        if (sub_ == 2) { release(false); sub_ = 3; return; }
        if (sub_ == 3) { sub_ = 4; return; }
        std::printf("UI_OK click \"%s\" at (%.0f, %.0f)\n", label.c_str(), pos_.x, pos_.y);
        next();
    }
    // Presses `by_clicking` (e.g. a tab bar's "##>" scroll arrow) until `reveal` is submitted and visible.
    int revealPresses_ = 0;
    void revealStep(const nlohmann::json& s) {
        const std::string target = s["reveal"].get<std::string>(), button = s["by_clicking"].get<std::string>();
        const int maxPresses = s.value("max", 12);
        if (sub_ == 0) {
            const uitest::ItemRecord* t = uitest::find(target, s.value("window", std::string()));
            if (t) {
                if (visibleEnough(*t)) {
                    std::printf("UI_OK \"%s\" revealed after %d press(es) of \"%s\"\n", target.c_str(), revealPresses_, button.c_str());
                    revealPresses_ = 0;
                    next();
                    return;
                }
            }
            if (revealPresses_ >= maxPresses) { revealPresses_ = 0; fail("\"" + target + "\" not revealed by " + std::to_string(maxPresses) + " presses of \"" + button + "\""); return; }
            const uitest::ItemRecord* b = uitest::find(button, s.value("window", std::string()));
            if (!b) { fail("reveal: control \"" + button + "\" not found"); return; }
            pos_ = centre(*b);
            hasPos_ = true;
            sub_ = 1;
            return;
        }
        if (sub_ == 1) { pressAt(pos_, false); sub_ = 2; return; }
        if (sub_ == 2) { release(false); sub_ = 3; return; }
        if (sub_ == 3) { sub_ = 4; return; }
        ++revealPresses_;
        {   // Diagnostics: what the press did (window's items, mouse state seen by Dear ImGui).
            const ImGuiIO& io = ImGui::GetIO();
            std::printf("UI_REVEAL press %d at (%.0f,%.0f) io.mouse=(%.0f,%.0f) hovered_window=%s:", revealPresses_, pos_.x, pos_.y, io.MousePos.x, io.MousePos.y,
                        GImGui->HoveredWindow ? GImGui->HoveredWindow->Name : "none");
            for (const auto& r : uitest::lastFrameItems())
                if (r.window == s.value("window", std::string())) std::printf(" \"%s\"@%.0f", r.text.c_str(), r.min.x);
            std::printf("\n");
        }
        sub_ = 0;
    }
    void openStep(const nlohmann::json& s) {
        const bool open = s.contains("open");
        const std::string label = s[open ? "open" : "close"].get<std::string>();
        if (sub_ == 0) {
            const uitest::ItemRecord* r = nullptr;
            if (!locateOrWait(s, label, r)) return;
            const bool isOpen = (r->flags & ImGuiItemStatusFlags_Opened) != 0;
            if (isOpen == open) { std::printf("UI_OK \"%s\" already %s\n", label.c_str(), open ? "open" : "closed"); next(); return; }
        }
        clickStep(s, label, false);
    }
    // Text entry: click (ctrl+click for sliders / drags: their text-input mode), select all, type, Enter.
    void textStep(const nlohmann::json& s, const std::string& label, const std::string& text, bool ctrlClick) {
        switch (sub_) {
        case 0: {
            const uitest::ItemRecord* r = nullptr;
            if (!locateOrWait(s, label, r)) return;
            pos_ = centre(*r);
            hasPos_ = true;
            sub_ = 1;
            return;
        }
        case 1: pressAt(pos_, ctrlClick); sub_ = 2; return;
        case 2: release(ctrlClick); sub_ = 3; return;
        case 3:
            pending_.push_back([](ImGuiIO& io) { io.AddKeyEvent(ImGuiMod_Ctrl, true); io.AddKeyEvent(ImGuiKey_LeftCtrl, true); io.AddKeyEvent(ImGuiKey_A, true); });
            sub_ = 4;
            return;
        case 4:
            pending_.push_back([](ImGuiIO& io) { io.AddKeyEvent(ImGuiKey_A, false); io.AddKeyEvent(ImGuiKey_LeftCtrl, false); io.AddKeyEvent(ImGuiMod_Ctrl, false); });
            sub_ = 5;
            return;
        case 5: pending_.push_back([text](ImGuiIO& io) { io.AddInputCharactersUTF8(text.c_str()); }); sub_ = 6; return;
        case 6: pending_.push_back([](ImGuiIO& io) { io.AddKeyEvent(ImGuiKey_Enter, true); }); sub_ = 7; return;
        case 7: pending_.push_back([](ImGuiIO& io) { io.AddKeyEvent(ImGuiKey_Enter, false); }); sub_ = 8; return;
        case 8: sub_ = 9; return;
        default:
            std::printf("UI_OK entered \"%s\" into \"%s\"\n", text.c_str(), label.c_str());
            next();
        }
    }

    void expect(const nlohmann::json& checks, const nlohmann::json& st) {
        std::string why;
        if (!holds(checks, st, why)) { fail(why); return; }
        std::printf("UI_OK expectations (%zu)\n", checks.size());
        next();
    }
    bool holds(const nlohmann::json& checks, const nlohmann::json& st, std::string& why) {
        auto fail = [&why](const std::string& w) { why = w; };
        for (const auto& c : checks) {
            if (c.contains("file")) {   // a file the UI wrote (save, render)
                std::error_code ec;
                const std::string fp = c["file"].get<std::string>();
                const bool there = std::filesystem::is_regular_file(fp, ec);
                const auto bytes = there ? std::filesystem::file_size(fp, ec) : 0;
                if (there != c.value("exists", true) || (there && bytes < c.value("min_bytes", 1ull))) {
                    fail("file " + fp + (there ? " present, " + std::to_string(bytes) + " bytes" : " missing"));
                    return false;
                }
                continue;
            }
            const std::string p = c["ptr"].get<std::string>();
            const auto ptr = nlohmann::json::json_pointer(p);
            const bool has = st.contains(ptr);
            if (c.contains("exists")) {
                if (has != c["exists"].get<bool>()) { fail("expected " + p + (has ? " absent" : " present")); return false; }
                continue;
            }
            if (!has) { fail("no state at " + p); return false; }
            const nlohmann::json& v = st[ptr];
            auto bad = [&](const std::string& what) { fail(p + " = " + v.dump() + ": expected " + what); };
            if (c.contains("eq") && v != c["eq"]) { bad("== " + c["eq"].dump()); return false; }
            if (c.contains("ne") && v == c["ne"]) { bad("!= " + c["ne"].dump()); return false; }
            if (c.contains("ge") && !(v.is_number() && v.get<double>() >= c["ge"].get<double>())) { bad(">= " + c["ge"].dump()); return false; }
            if (c.contains("le") && !(v.is_number() && v.get<double>() <= c["le"].get<double>())) { bad("<= " + c["le"].dump()); return false; }
            if (c.contains("contains") && !(v.is_string() && v.get<std::string>().find(c["contains"].get<std::string>()) != std::string::npos)) {
                bad("to contain " + c["contains"].dump());
                return false;
            }
            if (c.contains("not_contains") && v.is_string() && v.get<std::string>().find(c["not_contains"].get<std::string>()) != std::string::npos) {
                bad("not to contain " + c["not_contains"].dump());
                return false;
            }
            if (c.contains("eq_var")) {
                const auto it = vars_.find(c["eq_var"].get<std::string>());
                if (it == vars_.end() || it->second != v) { bad("== saved " + c["eq_var"].dump() + (it == vars_.end() ? " (unset)" : " " + it->second.dump())); return false; }
            }
            if (c.contains("ne_var")) {
                const auto it = vars_.find(c["ne_var"].get<std::string>());
                if (it != vars_.end() && it->second == v) { bad("!= saved " + c["ne_var"].dump()); return false; }
            }
        }
        return true;
    }
};

}   // namespace clo3d::ui
