add_library(clo3d_commands INTERFACE)
target_include_directories(clo3d_commands INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_commands INTERFACE clo3d_core clo3d_garment)
