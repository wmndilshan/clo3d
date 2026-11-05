add_library(clo3d_serialization INTERFACE)
target_include_directories(clo3d_serialization INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_serialization INTERFACE clo3d_garment nlohmann_json::nlohmann_json)
