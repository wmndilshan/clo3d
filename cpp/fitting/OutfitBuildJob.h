#pragma once
// Background outfit preparation (docs/engineering/ASYNC_OUTFIT_BUILD.md).
//
// SareeOutfit::build fits the blouse and the petticoat alone and lays out the drape: 20+ s of CPU work that blocked
// the desktop UI. OutfitBuildJob runs it on a worker thread:
//   * the worker owns copies of everything it reads (landmarks, pose joints, the collider posed in the fitting pose,
//     the outfit definition): no data is shared with the live simulation or the render thread;
//   * progress (phase name + fraction) and cancellation go through atomics / a mutex; the build checks the cancel
//     flag between fitting chunks (SareeOutfit::Progress);
//   * the result is handed over once, on the main thread (poll / take): the caller then sets up the simulation and
//     the renderer uploads meshes on its own (OpenGL) thread as for any garment. The worker never touches OpenGL.
// States: Idle -> Building -> Ready | Failed | Cancelled.
#include "SareeOutfit.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

namespace clo3d {

class OutfitBuildJob {
public:
    enum class State { Idle = 0, Building = 1, Ready = 2, Failed = 3, Cancelled = 4 };

    OutfitBuildJob() = default;
    OutfitBuildJob(const OutfitBuildJob&) = delete;
    OutfitBuildJob& operator=(const OutfitBuildJob&) = delete;
    ~OutfitBuildJob() { cancel(); }

    // Starts a build (cancelling any running one). `collider` is copied: pose it in the outfit's fitting pose first.
    void start(const BodyLandmarks& L, const std::array<Vec3, kSmplJointCount>& joints, const DeformableBodyCollider& collider,
               const OutfitDefinition& def) {
        cancel();
        cancel_ = false;
        progress_ = 0.0f;
        state_ = State::Building;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            phase_ = "starting";
            result_ = OutfitBuild{};
            error_.clear();
        }
        started_ = std::chrono::steady_clock::now();
        DeformableBodyCollider own = collider;   // the worker's own posed collider (never shared)
        worker_ = std::thread([this, L, joints, col = std::move(own), def]() mutable {
            const auto t0 = std::chrono::steady_clock::now();
            OutfitBuild out = SareeOutfit::build(L, joints, col, def, [this](const char* phase, float f) {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (phase_ != phase) { phaseTimes_.push_back({phase_, seconds()}); phase_ = phase; }
                }
                progress_ = f;
                return !cancel_.load();
            });
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::lock_guard<std::mutex> lock(mutex_);
            buildMilliseconds_ = ms;
            if (cancel_) { state_ = State::Cancelled; error_ = "cancelled"; return; }
            if (!out.ok()) { error_ = out.error; state_ = State::Failed; return; }
            result_ = std::move(out);
            state_ = State::Ready;
        });
    }

    // Requests cancellation and waits for the worker (the build stops at its next progress check).
    void cancel() {
        if (worker_.joinable()) {
            cancel_ = true;
            worker_.join();
        }
    }
    void requestCancel() { cancel_ = true; }

    State state() const { return state_.load(); }
    bool busy() const { return state_ == State::Building; }
    float progress() const { return progress_.load(); }
    std::string phase() const { std::lock_guard<std::mutex> lock(mutex_); return phase_; }
    std::string error() const { std::lock_guard<std::mutex> lock(mutex_); return error_; }
    double seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count(); }
    double buildMilliseconds() const { std::lock_guard<std::mutex> lock(mutex_); return buildMilliseconds_; }
    std::vector<std::pair<std::string, double>> phaseTimes() const { std::lock_guard<std::mutex> lock(mutex_); return phaseTimes_; }

    // Main thread: moves the finished result out (state Ready -> Idle). Returns false if not ready.
    bool take(OutfitBuild& out) {
        if (state_ != State::Ready) return false;
        if (worker_.joinable()) worker_.join();
        std::lock_guard<std::mutex> lock(mutex_);
        out = std::move(result_);
        result_ = OutfitBuild{};
        state_ = State::Idle;
        return true;
    }
    // Main thread: acknowledges a failed / cancelled build (-> Idle) and returns its error.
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
    std::vector<std::pair<std::string, double>> phaseTimes_;
    OutfitBuild result_;
    double buildMilliseconds_ = 0.0;
    std::chrono::steady_clock::time_point started_;
};

} // namespace clo3d
