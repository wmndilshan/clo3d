add_executable(clo3d_desktop src/main.cpp src/AppShell.cpp)

target_include_directories(clo3d_desktop PRIVATE ${CMAKE_SOURCE_DIR} include ${imgui_SOURCE_DIR})

target_link_libraries(clo3d_desktop PRIVATE
    glfw
    glad
    imgui_lib
    glm::glm
    clo3d_core
    clo3d_geometry
    clo3d_avatar
    clo3d_garment
    clo3d_pattern
    clo3d_scene
    clo3d_rendering
    clo3d_commands
    clo3d_tools
    clo3d_serialization
    clo3d_export
    clo3d_jobs
    clo3d_temporal
    clo3d_physics
    clo3d_fitting
    clo3d_footwear
    clo3d_accessories
    opengl32
    winhttp
)

if(BUILD_TESTING)
    # Launches the real desktop app, fits the default garment on the SMPL avatar, renders 3 frames and exits.
    add_test(NAME desktop_smoke COMMAND clo3d_desktop --smoke-frames 3 --wait-fit --view3d)
    set_tests_properties(desktop_smoke PROPERTIES TIMEOUT 300 PASS_REGULAR_EXPRESSION "SMOKE frames=3 fitted=1")
    # The same application with shoes over socks, cloth simulating, walking.
    add_test(NAME desktop_footwear_smoke COMMAND clo3d_desktop --smoke-frames 30 --wait-fit --view3d --garment shell --no-garment --footwear school_shoe --sock ankle --footwear-simulate --clip "ZD-ECN Walk")
    set_tests_properties(desktop_footwear_smoke PROPERTIES TIMEOUT 300 PASS_REGULAR_EXPRESSION "SMOKE frames=30" LABELS footwear)
    # Desktop accessories smoke test: fits default garment, opens accessories tab with spectacles, renders 3 frames and exits.
    add_test(NAME desktop_accessories_smoke COMMAND clo3d_desktop --smoke-frames 3 --wait-fit --view3d --accessories-tab --wearable-accessory spectacles)
    set_tests_properties(desktop_accessories_smoke PROPERTIES TIMEOUT 300 PASS_REGULAR_EXPRESSION "SMOKE frames=3" LABELS accessories)
endif()
