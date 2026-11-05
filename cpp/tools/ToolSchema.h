#pragma once
#include <nlohmann/json.hpp>
#include <string>

namespace clo3d {

using json = nlohmann::json;

enum class ToolPermission {
    READ_ONLY,
    MUTATING,
    DESTRUCTIVE,
    LONG_RUNNING
};

struct ToolMetadata {
    std::string name;
    std::string version = "1.0";
    std::string description;
    ToolPermission permission = ToolPermission::READ_ONLY;
    bool reversible = true;
    bool createsJob = false;
};

struct ToolRequest {
    std::string name;
    std::string version = "1.0";
    uint64_t expectedRevision = 0;
    json params;
    std::string requestId;
};

struct ToolResult {
    bool success = true;
    uint64_t currentRevision = 0;
    json data;
    std::string error;
    std::string errorCode;
};

} // namespace clo3d
