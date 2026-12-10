cmake_minimum_required(VERSION 3.22)
project(CLO3DPlatform LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(CTest)  # defines BUILD_TESTING (default ON) and enable_testing()

# MinGW: link the GCC runtime (libgcc, libstdc++, winpthread) statically. Executables otherwise load whichever
# libstdc++-6.dll comes first on PATH; on this machine that is Git's older copy (C:/Program Files/Git/mingw64/bin),
# which lacks entry points used by newer code and made four tests fail with 0xc0000139 / an access violation that
# all pass when the matching toolchain DLLs are found (FULL_REGRESSION_STATUS.md).
if(MINGW)
    add_link_options(-static-libgcc -static-libstdc++ -Wl,-Bstatic,--whole-archive -lwinpthread -Wl,--no-whole-archive,-Bdynamic)
endif()

# Real filesystem location of the .comp shader sources (Phase 27 Wave 6),
# used by ComputeShaderProgram::loadFromFile at runtime — NOT embedded as
# string literals, so shader edits don't require a C++ recompile and the
# "missing shader file" failure mode (see test_gpu_shader_failures.cpp)
# can be tested by pointing at a real nonexistent path.
add_compile_definitions(CLO3D_SHADER_DIR="${CMAKE_SOURCE_DIR}/cpp/shaders")
add_compile_definitions(CLO3D_ASSET_DIR="${CMAKE_SOURCE_DIR}/data")

# Enable FetchContent
include(FetchContent)

set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

# 1. GLFW
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

# 2. GLM
FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.1
)
FetchContent_MakeAvailable(glm)

# 3. Dear ImGui (pinned to a specific commit on the docking branch, not the
#    mutable branch name itself, so a fresh configure cannot silently pull a
#    different/incompatible upstream revision — see
#    audit/21_build_reproducibility_audit.md Finding 3. This is the exact
#    commit already verified to build clo3d_desktop.exe successfully.)
FetchContent_Declare(
    imgui
    URL https://github.com/ocornut/imgui/archive/fd13a1e8923a0a7077b404fc36fd063b25a0c0b5.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(imgui)

# Create an imgui library target
add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
    # Phase 13: Dear ImGui test-engine hooks (item registry for the desktop --ui-script harness). Inert unless a context
    # sets TestEngineHookItems (only the --ui-script mode does); see cpp/ui_test/ImGuiTestHooks.h.
    ${CMAKE_CURRENT_SOURCE_DIR}/cpp/ui_test/ImGuiTestHooks.cpp
)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_compile_definitions(imgui_lib PUBLIC IMGUI_ENABLE_TEST_ENGINE)
target_link_libraries(imgui_lib PUBLIC glfw opengl32)

# 4. nlohmann_json
FetchContent_Declare(
    json
    URL https://github.com/nlohmann/json/archive/refs/tags/v3.11.3.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(json)

# GLAD generation source file included locally
add_subdirectory(cpp/rendering/glad)
add_subdirectory(cpp/core)
add_subdirectory(cpp/geometry)
add_subdirectory(cpp/avatar)
add_subdirectory(cpp/garment)
add_subdirectory(cpp/pattern)
add_subdirectory(cpp/scene)
add_subdirectory(cpp/rendering)
add_subdirectory(cpp/commands)
add_subdirectory(cpp/tools)
add_subdirectory(cpp/serialization)
add_subdirectory(cpp/export)
add_subdirectory(cpp/jobs)
add_subdirectory(cpp/cad)
add_subdirectory(cpp/digital_twin)
add_subdirectory(cpp/differentiable)
add_subdirectory(cpp/temporal)
add_subdirectory(cpp/physics)
add_subdirectory(cpp/fitting)
add_subdirectory(cpp/footwear)
add_subdirectory(cpp/accessories)
add_subdirectory(cpp/network)

add_subdirectory(apps/desktop)
