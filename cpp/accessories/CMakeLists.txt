# Wearables & accessories subsystem (docs/engineering/ACCESSORIES_ARCHITECTURE.md). Header-only like the other domains.
# Depends on the avatar (rig, pose evaluation), scene (DeformableBodyCollider for clearance measurement) and geometry
# modules only. It does not depend on footwear, fitting or rendering, and changes none of them.
add_library(clo3d_accessories INTERFACE)
target_include_directories(clo3d_accessories INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_CURRENT_SOURCE_DIR}/../..)
target_link_libraries(clo3d_accessories INTERFACE clo3d_avatar clo3d_scene clo3d_geometry nlohmann_json::nlohmann_json)
target_compile_features(clo3d_accessories INTERFACE cxx_std_20)

# Isolated workstream build (cmake/IsolatedBuildHook.cmake): this directory is added before the root sets its global options,
# so the same options are applied here to the accessory targets only. Integrated builds get them from the root.
if(CLO3D_ACCESSORIES_ISOLATED)
    get_filename_component(_clo3d_root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
    target_compile_definitions(clo3d_accessories INTERFACE CLO3D_ASSET_DIR="${_clo3d_root}/data" CLO3D_SHADER_DIR="${_clo3d_root}/cpp/shaders")
    if(MINGW)
        target_link_options(clo3d_accessories INTERFACE -static-libgcc -static-libstdc++ -Wl,-Bstatic,--whole-archive -lwinpthread -Wl,--no-whole-archive,-Bdynamic)
    endif()
    set(_clo3d_accessories_tests ON)
else()
    set(_clo3d_accessories_tests ${BUILD_TESTING})
endif()

if(_clo3d_accessories_tests)
    function(clo3d_accessories_test name timeout)
        add_executable(${name} tests/${name}.cpp)
        target_link_libraries(${name} PRIVATE clo3d_accessories)
        add_test(NAME ${name} COMMAND ${name})
        set_tests_properties(${name} PROPERTIES TIMEOUT ${timeout} LABELS accessories)
    endfunction()
    clo3d_accessories_test(test_spectacles 300)
    clo3d_accessories_test(test_wristwatch 300)
    clo3d_accessories_test(test_ring 300)
    clo3d_accessories_test(test_necklace 600)
    clo3d_accessories_test(test_cap 300)
    clo3d_accessories_test(test_bangle 300)
    clo3d_accessories_test(test_accessory_serialization 120)
    clo3d_accessories_test(test_accessory_layering 3600)
    clo3d_accessories_test(test_accessory_ui_integration 300)
    target_link_libraries(test_accessory_ui_integration PRIVATE clo3d_rendering opengl32)
    # Every ZD_ECN clip, every frame, one CTest per product, plus the combined five-accessory outfit (performance and cross-clearance).
    add_executable(test_accessory_motion tests/test_accessory_motion.cpp)
    target_link_libraries(test_accessory_motion PRIVATE clo3d_accessories)
    foreach(product spectacles wristwatch_left wristwatch_right ring_left ring_right necklace cap bangle_left bangle_right combined)
        add_test(NAME test_accessory_motion_${product} COMMAND test_accessory_motion ${product})
        set_tests_properties(test_accessory_motion_${product} PROPERTIES TIMEOUT 1800 LABELS accessories)
    endforeach()
    # Visual review tool (not a CTest test): software-rasterised PNG views of every product (tests/AccessoryPreview.h).
    add_executable(accessory_preview tests/accessory_preview.cpp)
    target_link_libraries(accessory_preview PRIVATE clo3d_accessories)
    # Diagnostic (not a CTest test): measures what the SMPL avatar actually provides for each accessory anchor.
    add_executable(diagnostic_accessory_anchors tests/diagnostic_accessory_anchors.cpp)
    target_link_libraries(diagnostic_accessory_anchors PRIVATE clo3d_accessories)
    # Diagnostic (not a CTest test): measures cap temple channel behavior across scenarios (Stage C).
    add_executable(diagnostic_cap_temple_channel tests/diagnostic_cap_temple_channel.cpp)
    target_link_libraries(diagnostic_cap_temple_channel PRIVATE clo3d_accessories)
endif()
