add_library(clo3d_core INTERFACE)
target_include_directories(clo3d_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_core INTERFACE nlohmann_json::nlohmann_json)
