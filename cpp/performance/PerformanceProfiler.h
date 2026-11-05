#pragma once
#include <chrono>
#include <string>
#include <unordered_map>
#include <vector>
#include <iostream>

namespace clo3d {

struct ProfileStageSample {
    std::string stageName;
    double durationMs = 0.0;
};

struct GPUMemoryDiagnostics {
    size_t allocatedBytes = 0;
    size_t peakBytes = 0;
    size_t freedBytes = 0;
    size_t textureCount = 0;
    size_t bufferCount = 0;

    void trackAllocation(size_t bytes, bool isBuffer = true) {
        allocatedBytes += bytes;
        if (allocatedBytes > peakBytes) {
            peakBytes = allocatedBytes;
        }
        if (isBuffer) bufferCount++;
        else textureCount++;
    }

    void trackFree(size_t bytes, bool isBuffer = true) {
        if (bytes <= allocatedBytes) {
            allocatedBytes -= bytes;
        } else {
            allocatedBytes = 0;
        }
        freedBytes += bytes;
        if (isBuffer && bufferCount > 0) bufferCount--;
        else if (textureCount > 0) textureCount--;
    }
};

class PerformanceProfiler {
public:
    static PerformanceProfiler& instance() {
        static PerformanceProfiler inst;
        return inst;
    }

    void beginFrame() {
        m_frameStart = std::chrono::high_resolution_clock::now();
        m_stages.clear();
        m_drawCallsThisFrame = 0;
        m_trianglesThisFrame = 0;
    }

    void beginStage(const std::string& name) {
        m_stageStarts[name] = std::chrono::high_resolution_clock::now();
    }

    void endStage(const std::string& name) {
        auto it = m_stageStarts.find(name);
        if (it != m_stageStarts.end()) {
            auto end = std::chrono::high_resolution_clock::now();
            double duration = std::chrono::duration<double, std::milli>(end - it->second).count();
            m_stages.push_back({name, duration});
            m_stageStarts.erase(it);
        }
    }

    void endFrame() {
        auto end = std::chrono::high_resolution_clock::now();
        m_lastFrameTimeMs = std::chrono::duration<double, std::milli>(end - m_frameStart).count();
    }

    void recordDrawCall(uint32_t triCount) {
        m_drawCallsThisFrame++;
        m_trianglesThisFrame += triCount;
    }

    double getLastFrameTimeMs() const { return m_lastFrameTimeMs; }
    uint32_t getDrawCalls() const { return m_drawCallsThisFrame; }
    uint32_t getTriangles() const { return m_trianglesThisFrame; }
    const std::vector<ProfileStageSample>& getStages() const { return m_stages; }
    GPUMemoryDiagnostics& getMemoryDiagnostics() { return m_gpuMemory; }

private:
    PerformanceProfiler() = default;
    std::chrono::high_resolution_clock::time_point m_frameStart;
    std::unordered_map<std::string, std::chrono::high_resolution_clock::time_point> m_stageStarts;
    std::vector<ProfileStageSample> m_stages;
    double m_lastFrameTimeMs = 0.0;
    uint32_t m_drawCallsThisFrame = 0;
    uint32_t m_trianglesThisFrame = 0;
    GPUMemoryDiagnostics m_gpuMemory;
};

} // namespace clo3d
