#pragma once
// Real HTTP client for C++ desktop <-> Python FastAPI backend
// communication, using WinHTTP (part of the Windows SDK, already
// available to the verified MinGW toolchain via
// x86_64-w64-mingw32/include/winhttp.h + libwinhttp.a — no new
// FetchContent dependency needed). Replaces the previous
// BackendClient, which returned a hardcoded fake JSON plan with zero
// network I/O (audit/14_security_audit.md F7).
//
// This client actually opens a WinHTTP session, connects, sends a real
// HTTP request, and parses a real HTTP response. It does NOT silently
// fabricate a response on failure — every failure mode (connection
// refused, timeout, non-2xx status, invalid JSON) is reported explicitly
// via BackendCallResult::ok / httpStatus / errorMessage.
#include <string>
#include <future>
#include <sstream>
#include <random>
#include <nlohmann/json.hpp>

#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")

namespace clo3d {

using json = nlohmann::json;

struct BackendCallResult {
    bool ok = false;
    int httpStatus = 0;
    std::string errorMessage;
    std::string requestId;
    json result;
};

class BackendClient {
public:
    static BackendClient& instance() {
        static BackendClient inst;
        return inst;
    }

    std::string serverUrl = "http://127.0.0.1:8000";
    int connectTimeoutMs = 3000;
    int sendTimeoutMs = 5000;
    int receiveTimeoutMs = 10000;

    // GET /  (the FastAPI app's root route returns {"status":"online",...}
    // and is used here as the health check — no dedicated /health route
    // exists in python/api/main.py).
    BackendCallResult healthCheckSync() {
        return requestSync("GET", "/", nullptr);
    }
    std::future<BackendCallResult> healthCheckAsync() {
        return std::async(std::launch::async, [this]() { return healthCheckSync(); });
    }

    // POST /api/v1/agent/request — the real, governed agent endpoint
    // (see python/api/main.py, python/graph/agent_graph.py). Body must
    // include prompt/session_id/user_id/workspace_id/expected_revision
    // per python/schemas/tool_schemas.py::AgentRequest.
    BackendCallResult agentRequestSync(const json& body) {
        return requestSync("POST", "/api/v1/agent/request", &body);
    }
    std::future<BackendCallResult> agentRequestAsync(const json& body) {
        return std::async(std::launch::async, [this, body]() { return agentRequestSync(body); });
    }

    // GET /api/v1/jobs/{job_id}
    BackendCallResult getJobSync(const std::string& jobId) {
        return requestSync("GET", "/api/v1/jobs/" + jobId, nullptr);
    }
    std::future<BackendCallResult> getJobAsync(const std::string& jobId) {
        return std::async(std::launch::async, [this, jobId]() { return getJobSync(jobId); });
    }

    // POST /api/v1/jobs/{job_id}/cancel
    BackendCallResult cancelJobSync(const std::string& jobId) {
        json empty = json::object();
        return requestSync("POST", "/api/v1/jobs/" + jobId + "/cancel", &empty);
    }
    std::future<BackendCallResult> cancelJobAsync(const std::string& jobId) {
        return std::async(std::launch::async, [this, jobId]() { return cancelJobSync(jobId); });
    }

    // Generic GET/POST for any other route, e.g. reconstruction endpoints.
    BackendCallResult getSync(const std::string& path) { return requestSync("GET", path, nullptr); }
    BackendCallResult postSync(const std::string& path, const json& body) { return requestSync("POST", path, &body); }

private:
    struct ParsedUrl {
        bool https = false;
        std::wstring host;
        INTERNET_PORT port = 80;
    };

    static ParsedUrl parseServerUrl(const std::string& url) {
        ParsedUrl p;
        std::string rest = url;
        if (rest.rfind("https://", 0) == 0) { p.https = true; rest = rest.substr(8); p.port = 443; }
        else if (rest.rfind("http://", 0) == 0) { rest = rest.substr(7); p.port = 80; }

        std::string hostPart = rest;
        auto slashPos = rest.find('/');
        if (slashPos != std::string::npos) hostPart = rest.substr(0, slashPos);

        std::string hostOnly = hostPart;
        auto colonPos = hostPart.find(':');
        if (colonPos != std::string::npos) {
            hostOnly = hostPart.substr(0, colonPos);
            p.port = static_cast<INTERNET_PORT>(std::stoi(hostPart.substr(colonPos + 1)));
        }
        p.host = std::wstring(hostOnly.begin(), hostOnly.end());
        return p;
    }

    static std::string generateRequestId() {
        static std::mt19937_64 rng(std::random_device{}());
        std::stringstream ss;
        ss << "req_";
        static const char* hex = "0123456789abcdef";
        for (int i = 0; i < 16; ++i) ss << hex[rng() % 16];
        return ss.str();
    }

    // Performs one real synchronous HTTP round-trip via WinHTTP. Every
    // WinHTTP call is checked; on any failure this returns ok=false with a
    // specific errorMessage instead of throwing or fabricating a result.
    BackendCallResult requestSync(const std::string& method, const std::string& path, const json* body) {
        BackendCallResult result;
        result.requestId = generateRequestId();

        ParsedUrl parsed = parseServerUrl(serverUrl);

        HINTERNET hSession = WinHttpOpen(L"CLO3D-Desktop/27.0",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) {
            result.ok = false;
            result.errorMessage = "WinHttpOpen failed (error " + std::to_string(GetLastError()) + ")";
            return result;
        }
        WinHttpSetTimeouts(hSession, connectTimeoutMs, connectTimeoutMs, sendTimeoutMs, receiveTimeoutMs);

        HINTERNET hConnect = WinHttpConnect(hSession, parsed.host.c_str(), parsed.port, 0);
        if (!hConnect) {
            result.ok = false;
            result.errorMessage = "WinHttpConnect failed — backend at " + serverUrl +
                " is unreachable (error " + std::to_string(GetLastError()) + ")";
            WinHttpCloseHandle(hSession);
            return result;
        }

        std::wstring wPath(path.begin(), path.end());
        std::wstring wMethod(method.begin(), method.end());
        DWORD flags = parsed.https ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, wMethod.c_str(), wPath.c_str(),
            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (!hRequest) {
            result.ok = false;
            result.errorMessage = "WinHttpOpenRequest failed (error " + std::to_string(GetLastError()) + ")";
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return result;
        }

        std::string bodyStr;
        std::wstring headers = L"Content-Type: application/json\r\n";
        headers += L"X-Request-Id: " + std::wstring(result.requestId.begin(), result.requestId.end()) + L"\r\n";
        if (body) bodyStr = body->dump(-1, ' ', false, json::error_handler_t::replace);   // broken text must not throw

        BOOL sent = WinHttpSendRequest(hRequest,
            headers.c_str(), static_cast<DWORD>(headers.size()),
            body ? (LPVOID)bodyStr.data() : WINHTTP_NO_REQUEST_DATA,
            body ? static_cast<DWORD>(bodyStr.size()) : 0,
            body ? static_cast<DWORD>(bodyStr.size()) : 0,
            0);
        if (!sent) {
            DWORD err = GetLastError();
            result.ok = false;
            if (err == ERROR_WINHTTP_TIMEOUT) {
                result.errorMessage = "Request to " + serverUrl + path + " timed out";
            } else if (err == ERROR_WINHTTP_CANNOT_CONNECT || err == ERROR_WINHTTP_NAME_NOT_RESOLVED) {
                result.errorMessage = "Cannot connect to backend at " + serverUrl + " (error " + std::to_string(err) + ")";
            } else {
                result.errorMessage = "WinHttpSendRequest failed (error " + std::to_string(err) + ")";
            }
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return result;
        }

        BOOL received = WinHttpReceiveResponse(hRequest, nullptr);
        if (!received) {
            result.ok = false;
            result.errorMessage = "WinHttpReceiveResponse failed — connection dropped or timed out (error " +
                std::to_string(GetLastError()) + ")";
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return result;
        }

        DWORD statusCode = 0;
        DWORD statusCodeSize = sizeof(statusCode);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusCodeSize, WINHTTP_NO_HEADER_INDEX);
        result.httpStatus = static_cast<int>(statusCode);

        std::string responseBody;
        DWORD bytesAvailable = 0;
        do {
            if (!WinHttpQueryDataAvailable(hRequest, &bytesAvailable)) break;
            if (bytesAvailable == 0) break;
            std::string chunk(bytesAvailable, '\0');
            DWORD bytesRead = 0;
            if (!WinHttpReadData(hRequest, chunk.data(), bytesAvailable, &bytesRead)) break;
            chunk.resize(bytesRead);
            responseBody += chunk;
        } while (bytesAvailable > 0);

        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);

        if (!responseBody.empty()) {
            try {
                result.result = json::parse(responseBody);
            } catch (const json::parse_error& e) {
                result.ok = false;
                result.errorMessage = "Backend returned non-JSON response (status " +
                    std::to_string(result.httpStatus) + "): " + e.what();
                return result;
            }
        }

        result.ok = (result.httpStatus >= 200 && result.httpStatus < 300);
        if (!result.ok && result.errorMessage.empty()) {
            result.errorMessage = "Backend returned HTTP " + std::to_string(result.httpStatus);
            if (result.result.is_object() && result.result.contains("error_code") && result.result["error_code"].is_string()) {
                result.errorMessage += " (" + result.result.value("error_code", "") + ")";
            }
        }
        return result;
    }
};

} // namespace clo3d
