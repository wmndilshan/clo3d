# Garment fitting and body-driven cloth simulation (sewn pattern garments on an animated avatar).
add_library(clo3d_fitting INTERFACE)
target_include_directories(clo3d_fitting INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_fitting INTERFACE clo3d_avatar clo3d_garment clo3d_pattern clo3d_physics clo3d_scene)

if(BUILD_TESTING)
    add_executable(test_garment_fitting tests/test_garment_fitting.cpp)
    target_link_libraries(test_garment_fitting PRIVATE clo3d_fitting)
    add_test(NAME test_garment_fitting COMMAND test_garment_fitting)
endif()

if(BUILD_TESTING)
    # Cloth physics under every ZD_ECN generator motion (data/motions/zdecn).
    add_executable(test_zdecn_motion_cloth tests/test_zdecn_motion_cloth.cpp)
    target_link_libraries(test_zdecn_motion_cloth PRIVATE clo3d_fitting)
    add_test(NAME test_zdecn_motion_cloth COMMAND test_zdecn_motion_cloth)
    set_tests_properties(test_zdecn_motion_cloth PROPERTIES TIMEOUT 1200)
endif()

if(BUILD_TESTING)
    # Set-in sleeve tee (A-pose fit, overlap-aware collider, SMPL pose correctives) under all ZD_ECN motions,
    # with the grown-on tee under the same collider as a reported comparison.
    add_executable(test_setin_tee_motion_cloth tests/test_setin_tee_motion_cloth.cpp)
    target_link_libraries(test_setin_tee_motion_cloth PRIVATE clo3d_fitting)
    add_test(NAME test_setin_tee_motion_cloth COMMAND test_setin_tee_motion_cloth)
    set_tests_properties(test_setin_tee_motion_cloth PROPERTIES TIMEOUT 2400)
endif()

if(BUILD_TESTING)
    # Revised (half-circle) skirt under all ZD_ECN motions with pose correctives; old A-line skirt as comparison.
    add_executable(test_revised_skirt_motion_cloth tests/test_revised_skirt_motion_cloth.cpp)
    target_link_libraries(test_revised_skirt_motion_cloth PRIVATE clo3d_fitting)
    add_test(NAME test_revised_skirt_motion_cloth COMMAND test_revised_skirt_motion_cloth)
    set_tests_properties(test_revised_skirt_motion_cloth PROPERTIES TIMEOUT 3600)
endif()

if(BUILD_TESTING)
    # Jeans and denim shorts: pattern geometry, seams, invalid input, bind-pose fit on the SMPL body.
    add_executable(test_trouser_garments tests/test_trouser_garments.cpp)
    target_link_libraries(test_trouser_garments PRIVATE clo3d_fitting)
    add_test(NAME test_trouser_garments COMMAND test_trouser_garments)
    set_tests_properties(test_trouser_garments PROPERTIES TIMEOUT 600)
endif()

if(BUILD_TESTING)
    # Boxer briefs: trouser-style panels with a crotch gusset; seams, open-boundary loops, variations, fit on the SMPL body.
    add_executable(test_boxer_briefs_garment tests/test_boxer_briefs_garment.cpp)
    target_link_libraries(test_boxer_briefs_garment PRIVATE clo3d_fitting)
    add_test(NAME test_boxer_briefs_garment COMMAND test_boxer_briefs_garment)
    set_tests_properties(test_boxer_briefs_garment PROPERTIES TIMEOUT 600)
    # Diagnostic, not a CTest test: the superseded straight leg-tube boxer briefs (comparison baseline; its fit fails).
    add_executable(diagnostic_boxer_briefs_tube tests/diagnostic_boxer_briefs_tube.cpp)
    target_link_libraries(diagnostic_boxer_briefs_tube PRIVATE clo3d_fitting)
    # Diagnostic, not a CTest test: boxer briefs motion-strain localisation (per panel / region / frame, kinematics, body-surface
    # stretch, controlled one-factor experiments). BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 14.
    add_executable(diagnostic_boxer_briefs_motion_strain tests/diagnostic_boxer_briefs_motion_strain.cpp)
    target_link_libraries(diagnostic_boxer_briefs_motion_strain PRIVATE clo3d_fitting)
endif()

if(BUILD_TESTING)
    # Fitted-state stretch metric of the motion harness on constructed edge sets (no body asset, fast).
    add_executable(test_motion_metrics tests/test_motion_metrics.cpp)
    target_link_libraries(test_motion_metrics PRIVATE clo3d_fitting)
    add_test(NAME test_motion_metrics COMMAND test_motion_metrics)
endif()

if(BUILD_TESTING)
    # Briefs: six-panel block with crotch gusset, seams, open-boundary loops, variations, fit on the SMPL body.
    add_executable(test_briefs_garment tests/test_briefs_garment.cpp)
    target_link_libraries(test_briefs_garment PRIVATE clo3d_fitting)
    add_test(NAME test_briefs_garment COMMAND test_briefs_garment)
    set_tests_properties(test_briefs_garment PROPERTIES TIMEOUT 600)
endif()

if(BUILD_TESTING)
    # Blouse: pattern geometry, button-only front opening, details, A-pose fit on the SMPL body.
    add_executable(test_blouse_garment tests/test_blouse_garment.cpp)
    target_link_libraries(test_blouse_garment PRIVATE clo3d_fitting)
    add_test(NAME test_blouse_garment COMMAND test_blouse_garment)
    set_tests_properties(test_blouse_garment PROPERTIES TIMEOUT 600)
endif()

if(BUILD_TESTING)
    # Validation matrix tool (not a CTest test: ~154 runs): garments x ZD_ECN clips x quality, every frame.
    add_executable(multi_garment_validation tests/multi_garment_validation.cpp)
    target_link_libraries(multi_garment_validation PRIVATE clo3d_fitting)
endif()

if(BUILD_TESTING)
    # Jeans, shorts and blouse under all ZD_ECN motions (Accurate gated, Interactive reported); one CTest per garment.
    add_executable(test_new_garment_motion_cloth tests/test_new_garment_motion_cloth.cpp)
    target_link_libraries(test_new_garment_motion_cloth PRIVATE clo3d_fitting)
    foreach(garment jeans shorts blouse boxer_shorts briefs boxer_briefs)
        add_test(NAME test_${garment}_motion_cloth COMMAND test_new_garment_motion_cloth ${garment})
        set_tests_properties(test_${garment}_motion_cloth PROPERTIES TIMEOUT 3600)
    endforeach()
endif()

if(BUILD_TESTING)
    # Saree blouse: four construction styles, closures, seam compatibility, A-pose fit.
    add_executable(test_saree_blouse tests/test_saree_blouse.cpp)
    target_link_libraries(test_saree_blouse PRIVATE clo3d_fitting)
    add_test(NAME test_saree_blouse COMMAND test_saree_blouse)
    set_tests_properties(test_saree_blouse PROPERTIES TIMEOUT 1200)
endif()

if(BUILD_TESTING)
    # Saree outfit under motion (Nivi and Kandyan-inspired); saree-specific metrics every frame.
    add_executable(test_saree_motion_cloth tests/test_saree_motion_cloth.cpp)
    target_link_libraries(test_saree_motion_cloth PRIVATE clo3d_fitting)
    foreach(style nivi kandyan)
        add_test(NAME test_saree_${style}_motion_cloth COMMAND test_saree_motion_cloth ${style})
        set_tests_properties(test_saree_${style}_motion_cloth PROPERTIES TIMEOUT 5400)
    endforeach()
endif()

if(BUILD_TESTING)
    # Saree outfit construction: fabric topology, drape initialisation, pattern layout, settle, save / reload.
    add_executable(test_saree_outfit tests/test_saree_outfit.cpp)
    target_link_libraries(test_saree_outfit PRIVATE clo3d_fitting)
    add_test(NAME test_saree_outfit COMMAND test_saree_outfit)
    set_tests_properties(test_saree_outfit PROPERTIES TIMEOUT 1800)
endif()

if(BUILD_TESTING)
    # Layered saree outfit: petticoat, tuck attachments, per-garment / per-panel materials, collision matrix, outfit
    # format v2 + v1 compatibility, background build job (progress, cancellation, failure).
    add_executable(test_layered_outfit tests/test_layered_outfit.cpp)
    target_link_libraries(test_layered_outfit PRIVATE clo3d_fitting)
    add_test(NAME test_layered_outfit COMMAND test_layered_outfit)
    set_tests_properties(test_layered_outfit PROPERTIES TIMEOUT 2400)

    # Dupatta and shawl from the generalized draping framework: initialisation, settle, Idle / Walk / Spin.
    add_executable(test_draped_textiles tests/test_draped_textiles.cpp)
    target_link_libraries(test_draped_textiles PRIVATE clo3d_fitting)
    add_test(NAME test_draped_textiles COMMAND test_draped_textiles)
    set_tests_properties(test_draped_textiles PROPERTIES TIMEOUT 3600)

    # Measurement-driven pattern regeneration (synthetic measurement profiles).
    add_executable(test_body_measurements tests/test_body_measurements.cpp)
    target_link_libraries(test_body_measurements PRIVATE clo3d_fitting)
    add_test(NAME test_body_measurements COMMAND test_body_measurements)
    set_tests_properties(test_body_measurements PROPERTIES TIMEOUT 600)
endif()

if(BUILD_TESTING)
    # Sri Lankan-style school uniform (white frock + gathered skirt + tie): pattern, fitting, tie, rendering and
    # all ZD_ECN motions (SCHOOL_UNIFORM_*.md).
    add_executable(test_school_uniform_pattern tests/test_school_uniform_pattern.cpp)
    target_link_libraries(test_school_uniform_pattern PRIVATE clo3d_fitting)
    add_test(NAME test_school_uniform_pattern COMMAND test_school_uniform_pattern)
    set_tests_properties(test_school_uniform_pattern PROPERTIES TIMEOUT 600)

    add_executable(test_school_uniform_fitting tests/test_school_uniform_fitting.cpp)
    target_link_libraries(test_school_uniform_fitting PRIVATE clo3d_fitting)
    add_test(NAME test_school_uniform_fitting COMMAND test_school_uniform_fitting)
    set_tests_properties(test_school_uniform_fitting PROPERTIES TIMEOUT 1200)

    add_executable(test_school_uniform_tie tests/test_school_uniform_tie.cpp)
    target_link_libraries(test_school_uniform_tie PRIVATE clo3d_fitting)
    add_test(NAME test_school_uniform_tie COMMAND test_school_uniform_tie)
    set_tests_properties(test_school_uniform_tie PROPERTIES TIMEOUT 1200)

    add_executable(test_school_uniform_rendering tests/test_school_uniform_rendering.cpp)
    target_link_libraries(test_school_uniform_rendering PRIVATE clo3d_fitting clo3d_rendering clo3d_avatar glfw opengl32)
    add_test(NAME test_school_uniform_rendering COMMAND test_school_uniform_rendering)

    add_executable(test_school_uniform_motion_cloth tests/test_school_uniform_motion_cloth.cpp)
    target_link_libraries(test_school_uniform_motion_cloth PRIVATE clo3d_fitting)
    add_test(NAME test_school_uniform_motion_cloth COMMAND test_school_uniform_motion_cloth)
    set_tests_properties(test_school_uniform_motion_cloth PROPERTIES TIMEOUT 14400)
    # The optional tie clip (SchoolUniformConfig::tieClip), Accurate Jump only (its purpose: the blade covering the face):
    # tie limits plus no blade above the neck. All 11 clips with the clip: SCHOOL_UNIFORM_RELIABILITY_FINAL.md (Squat 1 of 42).
    add_test(NAME test_school_uniform_tie_clip_jump COMMAND test_school_uniform_motion_cloth tieclip Jump accurate)
    set_tests_properties(test_school_uniform_tie_clip_jump PROPERTIES TIMEOUT 3600)

    add_executable(test_arm_side_rule tests/test_arm_side_rule.cpp)
    target_link_libraries(test_arm_side_rule PRIVATE clo3d_fitting)
    add_test(NAME test_arm_side_rule COMMAND test_arm_side_rule)

    add_executable(test_school_uniform_rollup tests/test_school_uniform_rollup.cpp)
    target_link_libraries(test_school_uniform_rollup PRIVATE clo3d_fitting)
    add_test(NAME test_school_uniform_rollup COMMAND test_school_uniform_rollup)
    set_tests_properties(test_school_uniform_rollup PROPERTIES TIMEOUT 3600)

    add_executable(test_arm_cloth_intersection tests/test_arm_cloth_intersection.cpp)
    target_link_libraries(test_arm_cloth_intersection PRIVATE clo3d_fitting)
    add_test(NAME test_arm_cloth_intersection COMMAND test_arm_cloth_intersection)
    # Frame-indexed motion diagnostic (not a test): SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md.
    add_executable(diagnostic_school_uniform_motion tests/diagnostic_school_uniform_motion.cpp)
    target_link_libraries(diagnostic_school_uniform_motion PRIVATE clo3d_fitting)
    add_executable(test_body_collision_contacts tests/test_body_collision_contacts.cpp)
    target_link_libraries(test_body_collision_contacts PRIVATE clo3d_fitting)
    add_test(NAME test_body_collision_contacts COMMAND test_body_collision_contacts)
    # Body collision geometry diagnostic (not a test): SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md.
    add_executable(diagnostic_body_collision_geometry tests/diagnostic_body_collision_geometry.cpp)
    target_link_libraries(diagnostic_body_collision_geometry PRIVATE clo3d_fitting)
endif()
