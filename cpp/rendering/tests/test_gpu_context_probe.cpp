// Wave 6 Step 1/2 feasibility probe: can this environment actually
// create a real OpenGL 4.3 context with compute shader support? This is
// run BEFORE any shader/solver code is written, to establish fact over
// assumption. Uses a hidden (GLFW_VISIBLE=false) window, which is the
// standard technique for headless/offscreen OpenGL use and does not
// require an interactive desktop session on Windows.
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>
#include <cstring>

int main() {
    if (!glfwInit()) {
        std::printf("PROBE_RESULT: GLFW_INIT_FAILED\n");
        return 1;
    }

    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);

    GLFWwindow* window = glfwCreateWindow(64, 64, "gpu_probe", nullptr, nullptr);
    if (!window) {
        std::printf("PROBE_RESULT: CONTEXT_CREATE_FAILED (4.3 core not available)\n");
        glfwTerminate();
        return 2;
    }

    glfwMakeContextCurrent(window);

    // Resolve the raw function pointers ourselves here (no GLAD
    // dependency in this standalone probe) purely to confirm the driver
    // actually exposes them, via glfwGetProcAddress (which itself wraps
    // wglGetProcAddress on Windows).
    void* pGetString = (void*)glfwGetProcAddress("glGetString");
    void* pDispatch = (void*)glfwGetProcAddress("glDispatchCompute");
    void* pCreateShader = (void*)glfwGetProcAddress("glCreateShader");
    void* pGenBuffers = (void*)glfwGetProcAddress("glGenBuffers");
    void* pBindBufferBase = (void*)glfwGetProcAddress("glBindBufferBase");
    void* pMemoryBarrier = (void*)glfwGetProcAddress("glMemoryBarrier");

    typedef const unsigned char* (*GLGETSTRING)(unsigned int);
    GLGETSTRING glGetStringFn = (GLGETSTRING)pGetString;
    const unsigned char* version = glGetStringFn ? glGetStringFn(0x1F02 /*GL_VERSION*/) : nullptr;
    const unsigned char* renderer = glGetStringFn ? glGetStringFn(0x1F01 /*GL_RENDERER*/) : nullptr;
    const unsigned char* vendor = glGetStringFn ? glGetStringFn(0x1F00 /*GL_VENDOR*/) : nullptr;

    std::printf("PROBE_RESULT: CONTEXT_CREATED\n");
    std::printf("GL_VERSION: %s\n", version ? (const char*)version : "(null)");
    std::printf("GL_RENDERER: %s\n", renderer ? (const char*)renderer : "(null)");
    std::printf("GL_VENDOR: %s\n", vendor ? (const char*)vendor : "(null)");
    std::printf("glDispatchCompute resolved: %s\n", pDispatch ? "YES" : "NO");
    std::printf("glCreateShader resolved: %s\n", pCreateShader ? "YES" : "NO");
    std::printf("glGenBuffers resolved: %s\n", pGenBuffers ? "YES" : "NO");
    std::printf("glBindBufferBase resolved: %s\n", pBindBufferBase ? "YES" : "NO");
    std::printf("glMemoryBarrier resolved: %s\n", pMemoryBarrier ? "YES" : "NO");

    bool computeCapable = pDispatch && pCreateShader && pGenBuffers && pBindBufferBase && pMemoryBarrier;
    std::printf("PROBE_VERDICT: %s\n", computeCapable ? "GPU_COMPUTE_CAPABLE" : "GPU_COMPUTE_NOT_CAPABLE");

    glfwDestroyWindow(window);
    glfwTerminate();
    return computeCapable ? 0 : 3;
}
