add_library(clo3d_jobs INTERFACE)
target_include_directories(clo3d_jobs INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_jobs INTERFACE clo3d_core)
