add_library(clo3d_garment INTERFACE)
target_include_directories(clo3d_garment INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_garment INTERFACE clo3d_geometry clo3d_core)
