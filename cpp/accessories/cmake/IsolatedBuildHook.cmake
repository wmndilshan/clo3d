# Isolated-workstream build hook (ACCESSORIES_IMPLEMENTATION_PLAN.md, "Build").
#
# The accessories subsystem is developed without editing the root CMakeLists.txt, which other workstreams change
# concurrently. Configure with
#     -DCMAKE_PROJECT_CLO3DPlatform_INCLUDE=<repo>/cpp/accessories/cmake/IsolatedBuildHook.cmake
# CMake includes this file right after the root project() call. It adds cpp/accessories at that point (CMake does not allow a
# deferred add_subdirectory). The root's later settings (C++20, CLO3D_ASSET_DIR, static MinGW runtime) are not yet set, so
# cpp/accessories/CMakeLists.txt applies the same settings to its own targets when CLO3D_ACCESSORIES_ISOLATED is on. Every other
# target is configured exactly as before. Target names it links against (clo3d_avatar, ...) are resolved at generate time.
#
# Integration replaces this hook with one line in the root CMakeLists.txt, after add_subdirectory(cpp/footwear):
#     add_subdirectory(cpp/accessories)
# (docs/engineering/ACCESSORIES_INTEGRATION.patch).
set(CLO3D_ACCESSORIES_ISOLATED ON)
enable_testing()   # the root's include(CTest) runs later; add_test in cpp/accessories needs testing enabled already
get_filename_component(CLO3D_ACCESSORIES_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
add_subdirectory("${CLO3D_ACCESSORIES_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/cpp/accessories")
