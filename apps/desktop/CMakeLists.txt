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
    # Outfit Builder UI workflow (phase 13): the real application driven through its widgets with scripted mouse /
    # keyboard events (UiScriptDriver.h): tee + jeans create, build & fit, edit, placement, undo / redo, refusals,
    # fabric + missing texture, unsaved-changes guard, save, render, reopen. Exit code 0 only if every step passed.
    add_test(NAME desktop_outfit_builder_ui COMMAND clo3d_desktop --ui-script ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui/outfit_builder_tee_jeans.json
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(desktop_outfit_builder_ui PROPERTIES TIMEOUT 2400 FAIL_REGULAR_EXPRESSION "UI_SCRIPT FAILED" LABELS outfit_ui)
    # Document integrity under async work (phase 14): the real SimulationSession (no window) with background builds
    # held at known points by a test hook: unsaved-changes guard during rebuilds, stale results, save during a build,
    # failures, cancellation, undo / redo invalidation, seeded interleaving stress.
    add_executable(test_desktop_document_lifecycle tests/test_desktop_document_lifecycle.cpp)
    target_include_directories(test_desktop_document_lifecycle PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_desktop_document_lifecycle PRIVATE
        glad glm::glm clo3d_core clo3d_geometry clo3d_avatar clo3d_garment clo3d_pattern clo3d_scene clo3d_rendering
        clo3d_serialization clo3d_physics clo3d_fitting opengl32)
    add_test(NAME test_desktop_document_lifecycle COMMAND test_desktop_document_lifecycle)
    set_tests_properties(test_desktop_document_lifecycle PROPERTIES TIMEOUT 3000 LABELS lifecycle)
    # The interleavings a user can produce through the real widgets (phase 14): New / Open / garment switch with
    # unsaved changes during a background build, Save / Discard / Cancel, repeated clicks, undo / redo during a build,
    # cancellation, stale completion.
    add_test(NAME desktop_document_lifecycle_ui COMMAND clo3d_desktop --ui-script ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui/document_lifecycle.json
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(desktop_document_lifecycle_ui PROPERTIES TIMEOUT 2400 FAIL_REGULAR_EXPRESSION "UI_SCRIPT FAILED" LABELS outfit_ui)
    # 2D fabric texture preview on the pattern canvas (phase 14 verification): valid texture, preview toggle, repeat and
    # rotation, missing / invalid file, change, remove, undo, save next to the texture and reopen. Fixtures (a pattern
    # document referencing stripe.png, and a non-image file) are copied into the build tree; the test writes only there.
    file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui/fixtures/ DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/ui_fixtures)
    add_test(NAME desktop_texture_preview_ui
             COMMAND clo3d_desktop --project ui_fixtures/texture_pattern.clo3d.json --ui-script ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui/texture_preview.json
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(desktop_texture_preview_ui PROPERTIES TIMEOUT 1200 FAIL_REGULAR_EXPRESSION "UI_SCRIPT FAILED" LABELS outfit_ui)
endif()
