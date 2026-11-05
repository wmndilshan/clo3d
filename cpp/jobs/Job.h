#pragma once
#include <string>

namespace clo3d {

enum class JobStatus { QUEUED, RUNNING, SUCCEEDED, FAILED, CANCELLED };

struct Job {
    std::string id;
    std::string type;
    JobStatus status = JobStatus::QUEUED;
    float progress = 0.0f;
};

} // namespace clo3d
