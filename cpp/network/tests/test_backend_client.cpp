// Real HTTP integration test for BackendClient — proves the C++ client
// actually opens a socket and talks HTTP, rather than returning a
// hardcoded response. This does NOT mock the network.
//
// By default it expects a live server at CLO3D_TEST_BACKEND_URL (or
// http://127.0.0.1:8123 if unset) and will FAIL LOUDLY (not skip
// silently) if nothing is listening there, UNLESS
// CLO3D_TEST_BACKEND_UNAVAILABLE_OK=1 is set, in which case it instead
// asserts the client correctly reports a connection failure (proving the
// failure path itself is real, not a fabricated success). Exactly one of
// these two modes always exercises real network I/O; neither mode can
// pass by mocking anything out.
#include "../BackendClient.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace clo3d;

static bool envFlag(const char* name) {
    const char* v = std::getenv(name);
    return v && std::string(v) == "1";
}

int main() {
    const char* urlEnv = std::getenv("CLO3D_TEST_BACKEND_URL");
    std::string url = urlEnv ? urlEnv : "http://127.0.0.1:8123";
    BackendClient client;
    client.serverUrl = url;
    client.connectTimeoutMs = 2000;

    printf("Testing real HTTP against %s ...\n", url.c_str());
    BackendCallResult health = client.healthCheckSync();

    if (envFlag("CLO3D_TEST_BACKEND_UNAVAILABLE_OK")) {
        // Failure-path mode: prove the client honestly reports the
        // connection failure instead of fabricating a response.
        CLO3D_CHECK(!health.ok && "expected a real connection failure when no server is running");
        CLO3D_CHECK(!health.errorMessage.empty() && "a real failure must carry a specific error message");
        CLO3D_CHECK(health.result.is_null() && "no fabricated JSON result may be produced on connection failure");
        printf("PASS: connection failure correctly reported: %s\n", health.errorMessage.c_str());
        return 0;
    }

    // Success-path mode: requires a real server. Fail loudly, not
    // silently, if one isn't there — this is what would catch a
    // regression back to a hardcoded-response BackendClient (a fake
    // client would "pass" this by returning ok=true with made-up JSON
    // that does NOT match this server's real root-route contract below).
    if (!health.ok) {
        fprintf(stderr, "FAIL: no live backend at %s (%s). Start it with "
                        "`py -m uvicorn python.api.main:app --port 8123` before running this test, "
                        "or set CLO3D_TEST_BACKEND_UNAVAILABLE_OK=1 to test the failure path instead.\n",
                url.c_str(), health.errorMessage.c_str());
        return 1;
    }

    CLO3D_CHECK(health.httpStatus == 200 && "health check must return HTTP 200");
    CLO3D_CHECK(health.result.is_object() && "root route must return a JSON object");
    CLO3D_CHECK(health.result.contains("status") && "root route contract: must contain 'status'");
    CLO3D_CHECK(health.result.value("status", "") == "online" && "root route contract: status must be 'online'");
    printf("PASS: health check received real JSON from live server: %s\n", health.result.dump().c_str());

    // Real agent request round-trip: unauthorized user must be rejected
    // with a real 403 from the live governance layer (python/api/main.py),
    // proving the C++ client can distinguish real HTTP status codes.
    json unauthorizedBody = {
        {"prompt", "Create a T-shirt"},
        {"session_id", "cpp_integration_test_unauth"},
        {"user_id", "user_totally_unknown"},
        {"workspace_id", "ws_default"},
        {"expected_revision", 0},
    };
    BackendCallResult unauthorizedResp = client.agentRequestSync(unauthorizedBody);
    CLO3D_CHECK(unauthorizedResp.httpStatus == 403 && "unauthorized user must receive real HTTP 403 from the live server");
    printf("PASS: unauthorized agent request correctly rejected with HTTP 403\n");

    // Authorized request: must succeed and return a real revision number.
    json authorizedBody = {
        {"prompt", "Create a T-shirt"},
        {"session_id", "cpp_integration_test_auth"},
        {"user_id", "user_dev"},
        {"workspace_id", "ws_default"},
        {"expected_revision", 0},
    };
    BackendCallResult authorizedResp = client.agentRequestSync(authorizedBody);
    CLO3D_CHECK(authorizedResp.ok && "authorized agent request must succeed");
    CLO3D_CHECK(authorizedResp.result.contains("current_revision") && "response must contain current_revision");
    CLO3D_CHECK(authorizedResp.result["current_revision"].get<int>() == 1 &&
           "first request on a fresh session must advance server revision 0 -> 1");
    printf("PASS: authorized agent request succeeded, server revision advanced to %d\n",
           authorizedResp.result["current_revision"].get<int>());

    // Stale revision replay: proves optimistic locking is enforced over
    // real HTTP, not just in an in-process unit test.
    BackendCallResult staleResp = client.agentRequestSync(authorizedBody);  // still says expected_revision=0
    CLO3D_CHECK(staleResp.httpStatus == 409 && "stale expected_revision must be rejected with real HTTP 409");
    printf("PASS: stale revision correctly rejected with HTTP 409 over real HTTP\n");

    printf("All BackendClient integration tests PASSED (real HTTP, no mocking).\n");
    return 0;
}
