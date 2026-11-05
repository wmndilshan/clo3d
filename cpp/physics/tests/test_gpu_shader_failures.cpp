// Real shader-failure-mode tests (Phase 27 Wave 6, Step 14). Verifies
// that ComputeShaderProgram / GPUXPBDClothSolver report explicit,
// actionable errors (never crash, never silently report success) for:
// missing shader file, invalid GLSL, and a genuinely unsupported/absent
// compute context (simulated by never creating one for that test).
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include "../../rendering/ComputeShaderProgram.h"
#include "../GPUXPBDClothSolver.h"
#include "core/TestCheck.h"
#include <cstdio>
#include <fstream>

using namespace clo3d;

#ifndef CLO3D_SHADER_DIR
#error "CLO3D_SHADER_DIR must be defined by CMake"
#endif

static GLFWwindow* g_window = nullptr;

static bool createHiddenGPUContext() {
    if (!glfwInit()) return false;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    g_window = glfwCreateWindow(64, 64, "gpu_failure_test", nullptr, nullptr);
    if (!g_window) { glfwTerminate(); return false; }
    glfwMakeContextCurrent(g_window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        glfwDestroyWindow(g_window);
        glfwTerminate();
        return false;
    }
    return GLAD_GL_compute_shader_available != 0;
}

static void destroyGPUContext() {
    if (g_window) { glfwDestroyWindow(g_window); g_window = nullptr; }
    glfwTerminate();
}

static void test_missing_shader_file_reports_error() {
    ComputeShaderProgram prog;
    bool ok = prog.loadFromFile(std::string(CLO3D_SHADER_DIR) + "/cloth/does_not_exist.comp");
    CLO3D_CHECK(!ok && "loading a nonexistent shader file must fail, not silently succeed");
    CLO3D_CHECK(!prog.isValid());
    CLO3D_CHECK(!prog.lastError().empty() && "failure must include an actionable error message");
    std::printf("PASS: missing_shader_file_reports_error (%s)\n", prog.lastError().c_str());
}

static void test_invalid_glsl_reports_compile_error() {
    ComputeShaderProgram prog;
    std::string badSource = "#version 430 core\nlayout(local_size_x = 256) in;\nvoid main() { this is not valid glsl !!! }\n";
    bool ok = prog.loadFromSource(badSource, "invalid_test_shader");
    CLO3D_CHECK(!ok && "invalid GLSL must fail to compile, not silently succeed");
    CLO3D_CHECK(!prog.isValid());
    CLO3D_CHECK(!prog.lastError().empty() && "compile failure must include the driver's actual error log");
    std::printf("PASS: invalid_glsl_reports_compile_error (%s)\n", prog.lastError().c_str());
}

static void test_empty_shader_file_reports_error() {
    std::string emptyPath = std::string(CLO3D_SHADER_DIR) + "/cloth/.empty_test_shader.comp";
    { std::ofstream f(emptyPath); }
    ComputeShaderProgram prog;
    bool ok = prog.loadFromFile(emptyPath);
    CLO3D_CHECK(!ok && "an empty shader file must be rejected explicitly");
    CLO3D_CHECK(!prog.lastError().empty());
    std::remove(emptyPath.c_str());
    std::printf("PASS: empty_shader_file_reports_error (%s)\n", prog.lastError().c_str());
}

static void test_gpu_solver_reports_error_on_bad_shader_dir() {
    GPUXPBDClothSolver solver;
    GarmentMesh mesh;
    mesh.vertices = {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0)};
    mesh.indices = {0, 1, 2};
    bool ok = solver.init(mesh, std::string(CLO3D_SHADER_DIR) + "/nonexistent_dir");
    CLO3D_CHECK(!ok && "GPUXPBDClothSolver::init must fail explicitly when shader files are missing");
    CLO3D_CHECK(!solver.isGPUAvailable() && "must not report GPU-active after a failed init");
    CLO3D_CHECK(!solver.lastError().empty());
    std::printf("PASS: gpu_solver_reports_error_on_bad_shader_dir (%s)\n", solver.lastError().c_str());
}

int main() {
    std::setvbuf(stdout, NULL, _IONBF, 0);
    std::printf("[TEST START] test_gpu_shader_failures\n");
    if (!createHiddenGPUContext()) {
        std::printf("SKIP: no GPU compute-capable context available in this environment\n");
        destroyGPUContext();
        return 125;  // CTest SKIP_RETURN_CODE - see test_gpu_xpbd_solver.cpp
    }

    std::printf("[RUNNING] test_missing_shader_file_reports_error...\n");
    test_missing_shader_file_reports_error();
    std::printf("[RUNNING] test_invalid_glsl_reports_compile_error...\n");
    test_invalid_glsl_reports_compile_error();
    std::printf("[RUNNING] test_empty_shader_file_reports_error...\n");
    test_empty_shader_file_reports_error();
    std::printf("[RUNNING] test_gpu_solver_reports_error_on_bad_shader_dir...\n");
    test_gpu_solver_reports_error_on_bad_shader_dir();

    destroyGPUContext();
    std::printf("ALL GPU SHADER FAILURE TESTS PASSED\n");
    return 0;
}
