add_library(clo3d_export INTERFACE)
target_include_directories(clo3d_export INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_export INTERFACE clo3d_geometry)
