add_library(clo3d_rendering INTERFACE)
target_include_directories(clo3d_rendering INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_rendering INTERFACE glad imgui_lib clo3d_geometry clo3d_scene)

if(BUILD_TESTING)
    # Wave 6 Step 1/2 feasibility probe: standalone, does not depend on
    # glad (resolves GL function pointers itself via glfwGetProcAddress)
    # so it can determine real GPU compute capability independent of
    # whatever the vendored glad stub does or doesn't declare.
    add_executable(test_gpu_context_probe tests/test_gpu_context_probe.cpp)
    target_link_libraries(test_gpu_context_probe PRIVATE glfw opengl32)
    add_test(NAME test_gpu_context_probe COMMAND test_gpu_context_probe)
endif()

if(BUILD_TESTING)
    add_executable(test_character_shaders tests/test_character_shaders.cpp)
    target_link_libraries(test_character_shaders PRIVATE clo3d_rendering clo3d_avatar glfw opengl32)
    add_test(NAME test_character_shaders COMMAND test_character_shaders)
endif()
