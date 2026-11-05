#pragma once
// Real OpenGL compute shader compilation/linking/dispatch (Phase 27
// Wave 6). Loads real .comp source files from disk (path resolved via
// the CLO3D_SHADER_DIR compile definition, see CMakeLists.txt), compiles
// and links them into a real GL program object, and dispatches real
// glDispatchCompute() calls with real glMemoryBarrier() synchronization.
// Every failure mode (missing file, compile error, link error) is
// reported explicitly via the returned bool + errorLog, never silently
// swallowed or converted into a fake success.
#include <glad/glad.h>
#include <string>
#include <fstream>
#include <sstream>
#include <iostream>

namespace clo3d {

class ComputeShaderProgram {
public:
    ~ComputeShaderProgram() {
        destroy();
    }

    // Loads and compiles a real .comp file from disk. Returns false with
    // a specific errorLog on ANY failure (file not found, compile error,
    // link error) — never partially succeeds silently.
    bool loadFromFile(const std::string& path) {
        m_lastError.clear();
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) {
            m_lastError = "ComputeShaderProgram: could not open shader file: " + path;
            return false;
        }
        std::fseek(f, 0, SEEK_END);
        long sz = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        if (sz <= 0) {
            std::fclose(f);
            m_lastError = "ComputeShaderProgram: shader file is empty: " + path;
            return false;
        }
        std::string source(sz, '\0');
        size_t readBytes = std::fread(source.data(), 1, sz, f);
        std::fclose(f);
        if (readBytes == 0) {
            m_lastError = "ComputeShaderProgram: shader file read 0 bytes: " + path;
            return false;
        }
        source.resize(readBytes);
        return loadFromSource(source, path);
    }

    bool loadFromSource(const std::string& source, const std::string& debugName = "<inline>") {
        m_lastError.clear();
        destroy();

        if (!GLAD_GL_compute_shader_available) {
            m_lastError = "ComputeShaderProgram: GPU compute is not available in this context "
                           "(GLAD_GL_compute_shader_available == 0) — cannot compile " + debugName;
            return false;
        }

        std::printf("[SHADER DEBUG] compiling %s...\n", debugName.c_str());
        std::printf("[SHADER DEBUG] glCreateShader = %p...\n", (void*)glCreateShader);
        GLuint shader = glCreateShader(GL_COMPUTE_SHADER);
        std::printf("[SHADER DEBUG] shader ID = %u, glShaderSource = %p...\n", shader, (void*)glShaderSource);
        const char* srcPtr = source.c_str();
        GLint srcLen = static_cast<GLint>(source.size());
        glShaderSource(shader, 1, &srcPtr, &srcLen);
        std::printf("[SHADER DEBUG] glCompileShader = %p...\n", (void*)glCompileShader);
        glCompileShader(shader);

        GLint compileStatus = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &compileStatus);
        if (!compileStatus) {
            GLint logLen = 0;
            glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLen);
            std::string log(logLen > 0 ? logLen : 512, '\0');
            GLsizei written = 0;
            glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), &written, log.data());
            log.resize(written > 0 ? written : 0);
            m_lastError = "ComputeShaderProgram: compile error in " + debugName + ":\n" + log;
            glDeleteShader(shader);
            return false;
        }

        m_programID = glCreateProgram();
        glAttachShader(m_programID, shader);
        glLinkProgram(m_programID);

        GLint linkStatus = 0;
        glGetProgramiv(m_programID, GL_LINK_STATUS, &linkStatus);
        if (!linkStatus) {
            GLint logLen = 0;
            glGetProgramiv(m_programID, GL_INFO_LOG_LENGTH, &logLen);
            std::string log(logLen > 0 ? logLen : 512, '\0');
            GLsizei written = 0;
            glGetProgramInfoLog(m_programID, static_cast<GLsizei>(log.size()), &written, log.data());
            log.resize(written > 0 ? written : 0);
            m_lastError = "ComputeShaderProgram: link error in " + debugName + ":\n" + log;
            glDeleteShader(shader);
            glDeleteProgram(m_programID);
            m_programID = 0;
            return false;
        }

        glDeleteShader(shader); // program keeps its own reference once linked
        m_debugName = debugName;
        return true;
    }

    void use() const {
        if (m_programID != 0) glUseProgram(m_programID);
    }

    void setUniformInt(const std::string& name, int v) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform1i(loc, v);
    }
    void setUniformFloat(const std::string& name, float v) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform1f(loc, v);
    }
    void setUniformUint(const std::string& name, unsigned int v) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform1ui(loc, v);
    }
    void setUniformVec2(const std::string& name, float x, float y) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform2f(loc, x, y);
    }
    void setUniformVec2Array(const std::string& name, const float* values, int count) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1 && values != nullptr && count > 0) glUniform2fv(loc, count, values);
    }
    void setUniformVec3(const std::string& name, float x, float y, float z) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform3f(loc, x, y, z);
    }

    // Real dispatch: computes workgroup count from a real element count
    // and the shader's local_size_x (256, fixed across this wave's
    // shaders — documented, not hidden). Issues a real
    // GL_SHADER_STORAGE_BARRIER_BIT memory barrier after dispatch so
    // subsequent shader stages (or CPU readback) see the results —
    // required correctness, not optional.
    void dispatch(unsigned int elementCount, unsigned int localSizeX = 256) const {
        if (m_programID == 0 || elementCount == 0) return;
        unsigned int groups = (elementCount + localSizeX - 1) / localSizeX;
        glDispatchCompute(groups, 1, 1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    }

    bool isValid() const { return m_programID != 0; }
    GLuint getID() const { return m_programID; }
    const std::string& lastError() const { return m_lastError; }
    const std::string& debugName() const { return m_debugName; }

    void destroy() {
        if (m_programID != 0) {
            glDeleteProgram(m_programID);
            m_programID = 0;
        }
    }

private:
    GLuint m_programID = 0;
    std::string m_lastError;
    std::string m_debugName;
};

} // namespace clo3d
