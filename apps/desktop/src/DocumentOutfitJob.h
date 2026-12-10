#pragma once
// Background assembly of a multi-garment outfit DOCUMENT (Phase 12; garmentKind "outfit").
//
// outfit::assemble fits every inner garment alone (layer order) before the outer ones are added: tens of seconds of
// CPU work. This job runs it on a worker thread with the same ownership rules as OutfitBuildJob (saree outfit):
//   * the worker owns copies of everything it reads (the plan, i.e. each garment as its document builds it with
//     placement applied, and a copy of the collider posed in the outfit's fit pose);
//   * progress (phase "fit g1", fraction) and cancellation go through atomics / a mutex; outfit::assemble checks the
//     cancel flag between fitting chunks;
//   * the result is taken once, on the main thread, which then sets up the final fit as for any garment. The worker
//     never touches OpenGL or the live simulation.
// The arithmetic is outfit::assemble's, unchanged: the desktop, the engine CLI and the agent tools build the same
// combined garment from the same document.
//
// Ownership (phase 14): every job carries the Owner it was started for (the document generation and the build key of
// the document state it builds). The session installs a result only if that owner is still the open document's state;
// otherwise the result is discarded as stale. The job itself never touches the document.
// Test hook (phase 14): an optional callback runs on the worker at "assemble_begin" and "publish" (before the result
// becomes Ready), so tests can hold a build at a known point and interleave UI actions deterministically. Unset in
// the application.
#include "cpp/fitting/OutfitBuilder.h"
#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace clo3d::ui {

class DocumentOutfitJob {
public:
    enum class State { Idle = 0, Building = 1, Ready = 2, Failed = 3, Cancelled = 4 };

    DocumentOutfitJob() = default;
    DocumentOutfitJob(const DocumentOutfitJob&) = delete;
    DocumentOutfitJob& operator=(const DocumentOutfitJob&) = delete;
    ~DocumentOutfitJob() { cancel(); }

    // The document state a build belongs to.
    struct Owner {
        uint64_t generation = 0;   // SimulationSession document generation (changes on every replacement)
        std::string buildKey;      // doc::lifecycle::buildKey of the document state that was planned
        uint64_t revision = 0;     // for messages
    };
    using TestHook = std::function<void(const char* point, const DocumentOutfitJob& job)>;

    // `collider` is copied: pose it in plan.fitPoseClip first.
    void start(outfit::Plan plan, const DeformableBodyCollider& collider, Owner owner) {
        cancel();
        cancel_ = false;
        progress_ = 0.0f;
        state_ = State::Building;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            phase_ = "starting";
            result_ = outfit::Result{};
            error_.clear();
            owner_ = std::move(owner);
        }
        started_ = std::chrono::steady_clock::now();
        DeformableBodyCollider own = collider;
        TestHook hook = testHook_;
        worker_ = std::thread([this, hook, p = std::move(plan), col = std::move(own)]() mutable {
            if (hook) hook("assemble_begin", *this);
            outfit::Result r = outfit::assemble(std::move(p), col, [this](const char* phase, float f) {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    phase_ = phase;
                }
                progress_ = f;
                return !cancel_.load();
            });
            if (hook) hook("publish", *this);
            std::lock_guard<std::mutex> lock(mutex_);
            buildMilliseconds_ = r.milliseconds;
            if (cancel_) { state_ = State::Cancelled; error_ = "cancelled"; return; }
            if (!r.ok) { error_ = r.errorCode + ": " + r.errorMessage; state_ = State::Failed; return; }
            result_ = std::move(r);
            state_ = State::Ready;
        });
    }

    // Blocking: requests cancellation and joins the worker (outfit::assemble checks the flag between fitting chunks).
    // lastCancelMilliseconds() reports how long the join took.
    void cancel() {
        if (worker_.joinable()) {
            const auto t0 = std::chrono::steady_clock::now();
            cancel_ = true;
            worker_.join();
            lastCancelMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
        if (state_ == State::Building) state_ = State::Cancelled;
    }
    void requestCancel() { cancel_ = true; }
    bool cancelRequested() const { return cancel_.load(); }
    double lastCancelMilliseconds() const { return lastCancelMs_; }
    void setTestHook(TestHook hook) { testHook_ = std::move(hook); }   // applies to jobs started afterwards

    State state() const { return state_.load(); }
    bool busy() const { return state_ == State::Building; }
    float progress() const { return progress_.load(); }
    std::string phase() const { std::lock_guard<std::mutex> lock(mutex_); return phase_; }
    double seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count(); }
    double buildMilliseconds() const { std::lock_guard<std::mutex> lock(mutex_); return buildMilliseconds_; }
    uint64_t revision() const { std::lock_guard<std::mutex> lock(mutex_); return owner_.revision; }
    Owner owner() const { std::lock_guard<std::mutex> lock(mutex_); return owner_; }

    bool take(outfit::Result& out) {
        if (state_ != State::Ready) return false;
        if (worker_.joinable()) worker_.join();
        std::lock_guard<std::mutex> lock(mutex_);
        out = std::move(result_);
        result_ = outfit::Result{};
        state_ = State::Idle;
        return true;
    }
    std::string acknowledge() {
        if (worker_.joinable() && state_ != State::Building) worker_.join();
        std::lock_guard<std::mutex> lock(mutex_);
        state_ = State::Idle;
        return error_;
    }

private:
    std::thread worker_;
    std::atomic<State> state_{State::Idle};
    std::atomic<float> progress_{0.0f};
    std::atomic<bool> cancel_{false};
    mutable std::mutex mutex_;
    std::string phase_, error_;
    outfit::Result result_;
    double buildMilliseconds_ = 0.0;
    double lastCancelMs_ = 0.0;
    Owner owner_;
    TestHook testHook_;
    std::chrono::steady_clock::time_point started_;
};

}   // namespace clo3d::ui
