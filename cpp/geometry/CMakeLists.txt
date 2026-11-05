add_library(clo3d_geometry INTERFACE)
target_include_directories(clo3d_geometry INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_geometry INTERFACE glm::glm clo3d_core)

if(BUILD_TESTING)
    add_executable(test_triangulation tests/test_triangulation.cpp)
    target_link_libraries(test_triangulation PRIVATE clo3d_geometry)
    add_test(NAME test_triangulation COMMAND test_triangulation)

    # Phase 7 milestone M0 (audit/phase7_internal_blockers/mesh_body_collision_design.md): OBJ import and exact
    # triangle-mesh distance queries. Geometry only - not used by any solver or by the desktop app.
    add_executable(test_obj_importer tests/test_obj_importer.cpp)
    target_link_libraries(test_obj_importer PRIVATE clo3d_geometry)
    add_test(NAME test_obj_importer COMMAND test_obj_importer)

    add_executable(test_triangle_mesh_distance tests/test_triangle_mesh_distance.cpp)
    target_link_libraries(test_triangle_mesh_distance PRIVATE clo3d_geometry)
    add_test(NAME test_triangle_mesh_distance COMMAND test_triangle_mesh_distance)
endif()
