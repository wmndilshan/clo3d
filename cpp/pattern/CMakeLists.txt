add_library(clo3d_pattern INTERFACE)
target_include_directories(clo3d_pattern INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_pattern INTERFACE clo3d_garment clo3d_geometry)
