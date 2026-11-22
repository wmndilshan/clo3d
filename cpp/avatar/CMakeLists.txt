add_library(clo3d_avatar INTERFACE)
target_include_directories(clo3d_avatar INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_avatar INTERFACE glm::glm clo3d_core)

if(BUILD_TESTING)
    add_executable(test_human_motion tests/test_human_motion.cpp)
    target_link_libraries(test_human_motion PRIVATE clo3d_avatar)
    add_test(NAME test_human_motion COMMAND test_human_motion)

    add_executable(test_animation tests/test_animation.cpp)
    target_link_libraries(test_animation PRIVATE clo3d_avatar)
    add_test(NAME test_animation COMMAND test_animation)
endif()

if(BUILD_TESTING)
    # SMPL (ZD_ECN export) rig, FK, skinning, clips, crossfades, BVH retargeting; Antonia segmented-rig fallback.
    add_executable(test_character_rig tests/test_character_rig.cpp)
    target_link_libraries(test_character_rig PRIVATE clo3d_avatar clo3d_geometry)
    add_test(NAME test_character_rig COMMAND test_character_rig)

    # SMPL avatar deformation validation (SMPL_AVATAR_DEFORMATION_VALIDATION.md): surface deformation gradient, skin-weight
    # data, rigid invariance, bilateral symmetry, clip continuity, hip-flexion sweep.
    add_executable(test_smpl_surface_deformation tests/test_smpl_surface_deformation.cpp)
    target_link_libraries(test_smpl_surface_deformation PRIVATE clo3d_avatar clo3d_geometry)
    add_test(NAME test_smpl_surface_deformation COMMAND test_smpl_surface_deformation)
endif()
