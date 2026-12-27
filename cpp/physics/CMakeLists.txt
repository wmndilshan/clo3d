add_library(clo3d_physics INTERFACE)
target_include_directories(clo3d_physics INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(clo3d_physics INTERFACE glm::glm clo3d_core clo3d_geometry clo3d_scene)

if(BUILD_TESTING)
    add_executable(test_xpbd_cloth tests/test_xpbd_cloth.cpp)
    target_link_libraries(test_xpbd_cloth PRIVATE clo3d_physics)
    add_test(NAME test_xpbd_cloth COMMAND test_xpbd_cloth)

    add_executable(test_cloth_triangle_collision tests/test_cloth_triangle_collision.cpp)
    target_link_libraries(test_cloth_triangle_collision PRIVATE clo3d_physics)
    add_test(NAME test_cloth_triangle_collision COMMAND test_cloth_triangle_collision)

    add_executable(test_layer_penetration_classifier tests/test_layer_penetration_classifier.cpp)
    target_link_libraries(test_layer_penetration_classifier PRIVATE clo3d_physics)
    add_test(NAME test_layer_penetration_classifier COMMAND test_layer_penetration_classifier)

    add_executable(test_contact_aware_xpbd tests/test_contact_aware_xpbd.cpp)
    target_link_libraries(test_contact_aware_xpbd PRIVATE clo3d_physics)
    add_test(NAME test_contact_aware_xpbd COMMAND test_contact_aware_xpbd)
    set_tests_properties(test_contact_aware_xpbd PROPERTIES TIMEOUT 600)

    add_executable(test_animated_cloth_validation tests/test_animated_cloth_validation.cpp)
    target_link_libraries(test_animated_cloth_validation PRIVATE clo3d_physics clo3d_avatar)
    add_test(NAME test_animated_cloth_validation COMMAND test_animated_cloth_validation)

    # Wave 6: real GPU compute cloth solver tests. Each links glfw
    # (real offscreen GL 4.3 context creation) + clo3d_rendering (real
    # glad loader with compute-shader function pointers) + clo3d_physics.
    add_executable(test_gpu_xpbd_solver tests/test_gpu_xpbd_solver.cpp)
    target_link_libraries(test_gpu_xpbd_solver PRIVATE clo3d_physics clo3d_rendering glfw opengl32)
    add_test(NAME test_gpu_xpbd_solver COMMAND test_gpu_xpbd_solver)
    # SKIP_RETURN_CODE: on a GPU-less environment this test's main() returns
    # 125 instead of 0 (see test_gpu_xpbd_solver.cpp), so CTest reports it as
    # "Not Run" rather than "Passed" - previously exit 0 made a genuine GPU
    # pass indistinguishable from "no GPU, nothing was actually checked".
    set_tests_properties(test_gpu_xpbd_solver PROPERTIES SKIP_RETURN_CODE 125)

    add_executable(test_gpu_cpu_parity tests/test_gpu_cpu_parity.cpp)
    target_link_libraries(test_gpu_cpu_parity PRIVATE clo3d_physics clo3d_rendering glfw opengl32)
    add_test(NAME test_gpu_cpu_parity COMMAND test_gpu_cpu_parity)
    set_tests_properties(test_gpu_cpu_parity PROPERTIES SKIP_RETURN_CODE 125)

    # Case-by-case CPU/GPU comparison (kernels against double-precision oracles, convergence series, contact scenes,
    # unimplemented GPU features reported). See docs/engineering/GPU_CPU_SOLVER_VERIFICATION.md.
    add_executable(test_gpu_cpu_feature_parity tests/test_gpu_cpu_feature_parity.cpp)
    target_link_libraries(test_gpu_cpu_feature_parity PRIVATE clo3d_physics clo3d_rendering glfw opengl32)
    add_test(NAME test_gpu_cpu_feature_parity COMMAND test_gpu_cpu_feature_parity)
    set_tests_properties(test_gpu_cpu_feature_parity PROPERTIES SKIP_RETURN_CODE 125)

    add_executable(test_gpu_shader_failures tests/test_gpu_shader_failures.cpp)
    target_link_libraries(test_gpu_shader_failures PRIVATE clo3d_physics clo3d_rendering glfw opengl32)
    add_test(NAME test_gpu_shader_failures COMMAND test_gpu_shader_failures)
    set_tests_properties(test_gpu_shader_failures PROPERTIES SKIP_RETURN_CODE 125)

    add_executable(benchmark_gpu_cpu_perf tests/benchmark_gpu_cpu_perf.cpp)
    target_link_libraries(benchmark_gpu_cpu_perf PRIVATE clo3d_physics clo3d_rendering glfw opengl32)

    # P1 Phase 6A: diagnostic-only cantilever convergence study. NOT a test
    # (no add_test - matches benchmark_gpu_cpu_perf/benchmark_real_garments
    # convention above), does not modify any production solver/benchmark
    # code, only calls the existing runCantileverBending kernel with varied
    # parameters. Run manually; not part of CTest or the regression baseline.
    add_executable(diagnostic_cantilever_convergence tests/diagnostic_cantilever_convergence.cpp)
    target_link_libraries(diagnostic_cantilever_convergence PRIVATE clo3d_physics nlohmann_json::nlohmann_json)

    # P1 Phase 6B: diagnostic-only combined convergence study. Same
    # non-test, non-production-modifying convention as Phase 6A above.
    add_executable(diagnostic_cantilever_combined_convergence tests/diagnostic_cantilever_combined_convergence.cpp)
    target_link_libraries(diagnostic_cantilever_combined_convergence PRIVATE clo3d_physics nlohmann_json::nlohmann_json)

    # P1 Phase 6C: diagnostic-only controlled convergence-order study. Same
    # non-test, non-production-modifying convention as Phase 6A/6B above.
    add_executable(diagnostic_cantilever_phase6c tests/diagnostic_cantilever_phase6c.cpp)
    target_link_libraries(diagnostic_cantilever_phase6c PRIVATE clo3d_physics nlohmann_json::nlohmann_json)

    # P1 Phase 6D: diagnostic-only root-cause study. Same non-test,
    # non-production-modifying convention as Phase 6A/6B/6C above.
    add_executable(diagnostic_cantilever_phase6d tests/diagnostic_cantilever_phase6d.cpp)
    target_link_libraries(diagnostic_cantilever_phase6d PRIVATE clo3d_physics nlohmann_json::nlohmann_json)

    # P1 Phase 6E: diagnostic-only high-iteration convergence reassessment.
    # Same non-test, non-production-modifying convention as Phase 6A-6D above.
    add_executable(diagnostic_cantilever_phase6e tests/diagnostic_cantilever_phase6e.cpp)
    target_link_libraries(diagnostic_cantilever_phase6e PRIVATE clo3d_physics nlohmann_json::nlohmann_json)

    # Phase 6 (spatial convergence forensic audit): diagnostic-only study
    # harness (CPU + GPU). NOT a test. Built with -fno-access-control ONLY so
    # the harness can scale velocities on the GPU (damped static settling);
    # no production code is modified.
    add_executable(diagnostic_spatial_convergence tests/diagnostic_spatial_convergence.cpp)
    target_link_libraries(diagnostic_spatial_convergence PRIVATE clo3d_physics clo3d_rendering glfw opengl32 nlohmann_json::nlohmann_json)
    target_compile_options(diagnostic_spatial_convergence PRIVATE -fno-access-control)

    # Same diagnostic source under a second name (lets a rebuilt harness coexist
    # with a long-running instance of the first binary on Windows).
    add_executable(diagnostic_spatial_convergence2 tests/diagnostic_spatial_convergence.cpp)
    target_link_libraries(diagnostic_spatial_convergence2 PRIVATE clo3d_physics clo3d_rendering glfw opengl32 nlohmann_json::nlohmann_json)
    target_compile_options(diagnostic_spatial_convergence2 PRIVATE -fno-access-control)

    # Phase 6: spatial-convergence regression test (true proportional refinement).
    # Needs -fno-access-control ONLY to damp GPU velocities in the parity mode.
    add_executable(test_spatial_convergence tests/test_spatial_convergence.cpp)
    target_link_libraries(test_spatial_convergence PRIVATE clo3d_physics clo3d_rendering glfw opengl32 nlohmann_json::nlohmann_json)
    target_compile_options(test_spatial_convergence PRIVATE -fno-access-control)
    add_test(NAME test_spatial_convergence COMMAND test_spatial_convergence
             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    # GPU CPU/GPU consistency (Phase 6 fix of finding GPU-1, weightingMode 2 default). Previously registered
    # with WILL_FAIL as a known-defect placeholder; now a normal regression (SKIP if no compute-capable GPU).
    add_test(NAME test_spatial_convergence_gpu COMMAND test_spatial_convergence gpu-parity
             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    set_tests_properties(test_spatial_convergence_gpu PROPERTIES SKIP_RETURN_CODE 125)

    # Phase 6 diagnostic (NOT a test): GPU Jacobi mode vs iteration count on the test_gpu_cpu_parity scenario.
    add_executable(diagnostic_parity_modes tests/diagnostic_parity_modes.cpp)
    target_link_libraries(diagnostic_parity_modes PRIVATE clo3d_physics clo3d_rendering glfw opengl32)

    # Phase 6 closure (Tasks B/C): DIAGNOSTIC (not a test) - spectral stability of the consistent Jacobi relaxation on
    # distance + bending constraints, and irregular garment-mesh statistics.
    add_executable(diagnostic_relaxation_stability tests/diagnostic_relaxation_stability.cpp)
    target_link_libraries(diagnostic_relaxation_stability PRIVATE clo3d_physics clo3d_garment clo3d_pattern nlohmann_json::nlohmann_json)

    add_executable(diagnostic_spatial_convergence3 tests/diagnostic_spatial_convergence.cpp)
    target_link_libraries(diagnostic_spatial_convergence3 PRIVATE clo3d_physics clo3d_rendering glfw opengl32 nlohmann_json::nlohmann_json)
    target_compile_options(diagnostic_spatial_convergence3 PRIVATE -fno-access-control)

    # Phase 6 closure (Task B): DIAGNOSTIC (not a test) - CPU vs GPU on irregular garment meshes across iteration counts.
    add_executable(diagnostic_irregular_parity tests/diagnostic_irregular_parity.cpp)
    target_link_libraries(diagnostic_irregular_parity PRIVATE clo3d_physics clo3d_rendering clo3d_garment clo3d_pattern glfw opengl32 nlohmann_json::nlohmann_json)

    add_executable(diagnostic_spatial_convergence4 tests/diagnostic_spatial_convergence.cpp)
    target_link_libraries(diagnostic_spatial_convergence4 PRIVATE clo3d_physics clo3d_rendering glfw opengl32 nlohmann_json::nlohmann_json)
    target_compile_options(diagnostic_spatial_convergence4 PRIVATE -fno-access-control)

    add_executable(test_gpu_long_run_stability tests/test_gpu_long_run_stability.cpp)
    target_link_libraries(test_gpu_long_run_stability PRIVATE clo3d_physics clo3d_rendering glfw opengl32)
    add_test(NAME test_gpu_long_run_stability COMMAND test_gpu_long_run_stability)
    set_tests_properties(test_gpu_long_run_stability PROPERTIES SKIP_RETURN_CODE 125)

    add_executable(test_gpu_zero_copy tests/test_gpu_zero_copy.cpp)
    target_link_libraries(test_gpu_zero_copy PRIVATE clo3d_physics clo3d_rendering glfw opengl32)
    add_test(NAME test_gpu_zero_copy COMMAND test_gpu_zero_copy)
    set_tests_properties(test_gpu_zero_copy PROPERTIES SKIP_RETURN_CODE 125)

    add_executable(test_gpu_digital_twin_e2e tests/test_gpu_digital_twin_e2e.cpp)
    target_link_libraries(test_gpu_digital_twin_e2e PRIVATE clo3d_physics clo3d_rendering glfw opengl32)
    add_test(NAME test_gpu_digital_twin_e2e COMMAND test_gpu_digital_twin_e2e)

    add_executable(benchmark_real_garments tests/benchmark_real_garments.cpp)
    target_link_libraries(benchmark_real_garments PRIVATE clo3d_physics clo3d_rendering glfw opengl32)

    add_executable(test_garment_simulation_validation tests/test_garment_simulation_validation.cpp)
    target_link_libraries(test_garment_simulation_validation PRIVATE clo3d_physics clo3d_rendering clo3d_garment clo3d_pattern glfw opengl32 nlohmann_json::nlohmann_json)
    add_test(NAME test_garment_simulation_validation COMMAND test_garment_simulation_validation)

    # Physical calibration benchmark: investigates sag ordering, bending qualitative,
    # stretch compliance scaling, 2mm filter boundary, clamp activation, CPU/GPU divergence.
    add_executable(test_physical_calibration_benchmark tests/test_physical_calibration_benchmark.cpp)
    target_link_libraries(test_physical_calibration_benchmark PRIVATE clo3d_physics nlohmann_json::nlohmann_json)
    add_test(NAME test_physical_calibration_benchmark COMMAND test_physical_calibration_benchmark)

    # Reusable fabric calibration benchmark runners (ASTM D1388 Cantilever & ASTM D5035 Strip Tensile)
    add_executable(test_fabric_calibration_benchmarks tests/test_fabric_calibration_benchmarks.cpp)
    target_link_libraries(test_fabric_calibration_benchmarks PRIVATE clo3d_physics nlohmann_json::nlohmann_json)
    add_test(NAME test_fabric_calibration_benchmarks COMMAND test_fabric_calibration_benchmarks)

    # Fabric measurement data ingestion & material mapping tests (P1 Wave 2)
    add_executable(test_fabric_measurement_ingestion tests/test_fabric_measurement_ingestion.cpp)
    target_link_libraries(test_fabric_measurement_ingestion PRIVATE clo3d_physics nlohmann_json::nlohmann_json)
    add_test(NAME test_fabric_measurement_ingestion COMMAND test_fabric_measurement_ingestion)

    # Real fabric measurement integration & calibration readiness tests (P1 Wave 3)
    add_executable(test_fabric_calibration_readiness tests/test_fabric_calibration_readiness.cpp)
    target_link_libraries(test_fabric_calibration_readiness PRIVATE clo3d_physics nlohmann_json::nlohmann_json)
    target_compile_definitions(test_fabric_calibration_readiness PRIVATE CLO3D_DATA_DIR="${CMAKE_SOURCE_DIR}/data")
    add_test(NAME test_fabric_calibration_readiness COMMAND test_fabric_calibration_readiness)

    # Orthotropic XPBD, benchmark corrections & calibration tests (P1 Wave 4)
    add_executable(test_orthotropic_xpbd_and_calibration tests/test_orthotropic_xpbd_and_calibration.cpp)
    target_link_libraries(test_orthotropic_xpbd_and_calibration PRIVATE clo3d_physics clo3d_rendering glfw opengl32 nlohmann_json::nlohmann_json)
    target_compile_definitions(test_orthotropic_xpbd_and_calibration PRIVATE
        CLO3D_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
        CLO3D_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../shaders/cloth"
    )
    add_test(NAME test_orthotropic_xpbd_and_calibration COMMAND test_orthotropic_xpbd_and_calibration)
    # P1 Phase 5: the added joint-sensitivity Jacobian (4 targets x 5 params x
    # 2 perturbations = 40 extra forward simulations per calibrate() call)
    # made this file's real wall-clock time exceed CTest's default 1500s
    # per-test timeout when run under full-suite load (it completes well
    # within that when run standalone). This is genuinely slower, correct
    # work, not a hang - raise the timeout rather than reduce test coverage
    # or weaken the Jacobian's evaluation quality.
    set_tests_properties(test_orthotropic_xpbd_and_calibration PROPERTIES TIMEOUT 3000)

    # Wave 5: Nonlinear Fabric Mechanics, GPU Parity & Lab Readiness tests (P1 Wave 5)
    add_executable(test_wave5_nonlinear_physics tests/test_wave5_nonlinear_physics.cpp)
    target_link_libraries(test_wave5_nonlinear_physics PRIVATE clo3d_physics clo3d_rendering glfw opengl32 nlohmann_json::nlohmann_json)
    target_compile_definitions(test_wave5_nonlinear_physics PRIVATE
        CLO3D_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
        CLO3D_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../shaders/cloth"
    )
    add_test(NAME test_wave5_nonlinear_physics COMMAND test_wave5_nonlinear_physics)

    # Close-Fit Textile Material Characterization & Calibration Suite
    add_executable(test_close_fit_material_calibration tests/test_close_fit_material_calibration.cpp)
    target_link_libraries(test_close_fit_material_calibration PRIVATE clo3d_physics clo3d_fitting clo3d_garment clo3d_pattern clo3d_avatar nlohmann_json::nlohmann_json)
    target_compile_definitions(test_close_fit_material_calibration PRIVATE
        CLO3D_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
    )
    add_test(NAME test_close_fit_material_calibration COMMAND test_close_fit_material_calibration)

    # Close-fit material CSV import integrity (cycle numbers, material routing, provenance gate; 2026-11-21).
    add_executable(test_fabric_csv_import_integrity tests/test_fabric_csv_import_integrity.cpp)
    target_link_libraries(test_fabric_csv_import_integrity PRIVATE clo3d_physics nlohmann_json::nlohmann_json)
    add_test(NAME test_fabric_csv_import_integrity COMMAND test_fabric_csv_import_integrity)

    # Close-fit measurement aggregation: grouping identity, instrument uncertainty, scalar properties, binding row diagnostics.
    add_executable(test_fabric_measurement_aggregation tests/test_fabric_measurement_aggregation.cpp)
    target_link_libraries(test_fabric_measurement_aggregation PRIVATE clo3d_physics nlohmann_json::nlohmann_json)
    add_test(NAME test_fabric_measurement_aggregation COMMAND test_fabric_measurement_aggregation)
endif()

if(BUILD_TESTING)
    add_executable(test_analytic_bending_gradient tests/test_analytic_bending_gradient.cpp)
    target_link_libraries(test_analytic_bending_gradient PRIVATE clo3d_physics)
    add_test(NAME test_analytic_bending_gradient COMMAND test_analytic_bending_gradient)

    # Cloth kept from passing through cloth, and warp, weft and shear per triangle (phase 20; both opt-in).
    foreach(name test_cloth_crossing_guard test_xpbd_membrane)
        add_executable(${name} tests/${name}.cpp)
        target_link_libraries(${name} PRIVATE clo3d_physics)
        add_test(NAME ${name} COMMAND ${name})
    endforeach()
endif()
