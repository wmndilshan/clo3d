add_library(clo3d_tools INTERFACE)
target_include_directories(clo3d_tools INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(clo3d_tools INTERFACE clo3d_core clo3d_commands clo3d_export)

add_executable(clo3d_engine_cli engine_cli.cpp)
target_include_directories(clo3d_engine_cli PRIVATE ${CMAKE_SOURCE_DIR}/cpp)
target_link_libraries(clo3d_engine_cli PRIVATE
    clo3d_tools
    clo3d_pattern
    clo3d_garment
    clo3d_geometry
    clo3d_core
    clo3d_commands
    clo3d_export
    clo3d_fitting
    glm::glm
    nlohmann_json::nlohmann_json
)
