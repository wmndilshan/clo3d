add_library(clo3d_network INTERFACE)
target_include_directories(clo3d_network INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_network INTERFACE glm::glm clo3d_core nlohmann_json::nlohmann_json winhttp)

if(BUILD_TESTING)
    add_executable(test_backend_client tests/test_backend_client.cpp)
    target_link_libraries(test_backend_client PRIVATE clo3d_network)

    # Default CTest run: no live Python server is assumed (CI/clean-checkout
    # safe). Exercises the REAL connection-failure path against a port
    # nothing is listening on — proves the client genuinely attempts a
    # socket connection and reports the real failure, rather than silently
    # succeeding with a fabricated response.
    add_test(NAME test_backend_client_failure_path COMMAND test_backend_client)
    set_tests_properties(test_backend_client_failure_path PROPERTIES
        ENVIRONMENT "CLO3D_TEST_BACKEND_UNAVAILABLE_OK=1;CLO3D_TEST_BACKEND_URL=http://127.0.0.1:8199")

    # Full success-path integration test (P2-8): requires a live server.
    # Not run by default `ctest` (would fail on a clean checkout with no
    # server started) — run explicitly via:
    #   py -m uvicorn python.api.main:app --port 8123
    #   ctest -R test_backend_client_live_server --output-on-failure
    add_test(NAME test_backend_client_live_server COMMAND test_backend_client)
    set_tests_properties(test_backend_client_live_server PROPERTIES
        ENVIRONMENT "CLO3D_TEST_BACKEND_URL=http://127.0.0.1:8123"
        DISABLED TRUE)
endif()
