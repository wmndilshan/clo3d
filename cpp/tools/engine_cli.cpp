#include "ToolRegistry.h"
#include <iostream>
#include <sstream>
#include <string>

namespace {

nlohmann::json makeError(const std::string& msg, const std::string& code = "ENGINE_ERROR", uint64_t rev = 0) {
    nlohmann::json j;
    j["success"] = false;
    j["currentRevision"] = rev;
    j["data"] = nlohmann::json::object();
    j["error"] = msg;
    j["errorCode"] = code;
    return j;
}

nlohmann::json resultToJson(const clo3d::ToolResult& res) {
    nlohmann::json j;
    j["success"] = res.success;
    j["currentRevision"] = res.currentRevision;
    j["data"] = res.data.is_null() ? nlohmann::json::object() : res.data;
    j["error"] = res.error;
    j["errorCode"] = res.errorCode;
    return j;
}

} // namespace

int main(int argc, char* argv[]) {
    std::string inputStr;

    // Check command line arguments first (--json <payload>)
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--json" && i + 1 < argc) {
            inputStr = argv[++i];
            break;
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "CLO3D Engine CLI Tool Runner\n"
                      << "Usage: clo3d_engine_cli [--json '<json_payload>']\n"
                      << "       or pipe JSON via stdin.\n";
            return 0;
        }
    }

    // If not in argv, read from standard input
    if (inputStr.empty()) {
        std::stringstream ss;
        ss << std::cin.rdbuf();
        inputStr = ss.str();
    }

    // Trim whitespace
    size_t first = inputStr.find_first_not_of(" \t\n\r");
    if (first == std::string::npos) {
        std::cout << makeError("Empty or missing JSON payload", "EMPTY_INPUT").dump(2) << std::endl;
        return 1;
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(inputStr);
    } catch (const std::exception& e) {
        std::cout << makeError(std::string("Malformed JSON input: ") + e.what(), "MALFORMED_JSON").dump(2) << std::endl;
        return 1;
    }

    if (!root.is_object()) {
        std::cout << makeError("Root JSON payload must be an object", "INVALID_ROOT_TYPE").dump(2) << std::endl;
        return 1;
    }

    clo3d::ToolRequest req;
    req.name = root.value("name", "");
    req.version = root.value("version", "1.0");
    req.expectedRevision = root.value("expectedRevision", 0ULL);
    req.requestId = root.value("requestId", "");
    if (root.contains("params") && root["params"].is_object()) {
        req.params = root["params"];
    } else {
        req.params = nlohmann::json::object();
    }

    if (req.name.empty()) {
        std::cout << makeError("Missing required field 'name' in tool request", "MISSING_TOOL_NAME").dump(2) << std::endl;
        return 1;
    }

    static clo3d::AppState state;
    static clo3d::CommandHistory history;

    if (req.expectedRevision > 0) {
        state.sceneRevision = req.expectedRevision;
    }

    // Parameter range checks for parametric tshirt
    if (req.name == "generate_parametric_tshirt") {
        if (req.params.contains("body_length") && req.params["body_length"].is_number()) {
            float val = req.params["body_length"].get<float>();
            if (val <= 0.0f) {
                std::cout << makeError("Parameter 'body_length' must be greater than 0", "INVALID_ARGUMENTS", state.sceneRevision).dump(2) << std::endl;
                return 0; // Handled rejection
            }
        }
        if (req.params.contains("body_width") && req.params["body_width"].is_number()) {
            float val = req.params["body_width"].get<float>();
            if (val <= 0.0f) {
                std::cout << makeError("Parameter 'body_width' must be greater than 0", "INVALID_ARGUMENTS", state.sceneRevision).dump(2) << std::endl;
                return 0; // Handled rejection
            }
        }
        if (req.params.contains("sleeve_length") && req.params["sleeve_length"].is_number()) {
            float val = req.params["sleeve_length"].get<float>();
            if (val <= 0.0f) {
                std::cout << makeError("Parameter 'sleeve_length' must be greater than 0", "INVALID_ARGUMENTS", state.sceneRevision).dump(2) << std::endl;
                return 0; // Handled rejection
            }
        }
    }

    // For generate_mesh: if garment currently has no panels, automatically generate base parametric tshirt
    // if requested, or if active garment has panels, triangulate them.
    if (req.name == "generate_mesh" && state.activeGarment.panels.empty()) {
        clo3d::ToolRequest prepReq;
        prepReq.name = "generate_parametric_tshirt";
        prepReq.version = "2.0";
        prepReq.params = nlohmann::json::object();
        clo3d::ToolRegistry::instance().execute(prepReq, state, history);
    }

    clo3d::ToolResult res = clo3d::ToolRegistry::instance().execute(req, state, history);
    std::cout << resultToJson(res).dump(2) << std::endl;

    return res.success ? 0 : 0;
}
