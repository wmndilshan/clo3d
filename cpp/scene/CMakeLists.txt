add_library(clo3d_scene INTERFACE)
target_include_directories(clo3d_scene INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_scene INTERFACE clo3d_geometry clo3d_garment)

if(BUILD_TESTING)
    add_executable(test_deformable_body_collider tests/test_deformable_body_collider.cpp)
    target_link_libraries(test_deformable_body_collider PRIVATE clo3d_scene clo3d_avatar clo3d_garment)
    add_test(NAME test_deformable_body_collider COMMAND test_deformable_body_collider)
endif()
