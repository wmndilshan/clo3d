#pragma once
#include <glad/glad.h>
#include <string>
#include <unordered_map>
#include <memory>
#include <iostream>
#include <utility>
#include <vector>

namespace clo3d {

class ShaderProgram {
public:
    ShaderProgram() = default;
    ~ShaderProgram() {
        if (m_programID != 0) {
            glDeleteProgram(m_programID);
        }
    }

    bool compileFromSource(const std::string& vertSource, const std::string& fragSource) {
        GLuint vertShader = compileShader(GL_VERTEX_SHADER, vertSource);
        if (vertShader == 0) return false;

        GLuint fragShader = compileShader(GL_FRAGMENT_SHADER, fragSource);
        if (fragShader == 0) {
            glDeleteShader(vertShader);
            return false;
        }

        m_programID = glCreateProgram();
        glAttachShader(m_programID, vertShader);
        glAttachShader(m_programID, fragShader);
        glLinkProgram(m_programID);

        GLint success = 0;
        glGetProgramiv(m_programID, GL_LINK_STATUS, &success);
        if (!success) {
            char infoLog[512];
            glGetProgramInfoLog(m_programID, 512, nullptr, infoLog);
            std::cerr << "[ShaderProgram] Linking Error:\n" << infoLog << std::endl;
            glDeleteProgram(m_programID);
            m_programID = 0;
        }

        glDeleteShader(vertShader);
        glDeleteShader(fragShader);
        return success != 0;
    }

    // Any set of stages (tessellation, depth only). A failure leaves the program empty and is reported on stderr.
    bool compileStages(const std::vector<std::pair<GLenum, std::string>>& stages) {
        std::vector<GLuint> built;
        for (const auto& [type, source] : stages) {
            const GLuint s = compileShader(type, source);
            if (s == 0) { for (GLuint b : built) glDeleteShader(b); return false; }
            built.push_back(s);
        }
        m_programID = glCreateProgram();
        for (GLuint s : built) glAttachShader(m_programID, s);
        glLinkProgram(m_programID);
        GLint success = 0;
        glGetProgramiv(m_programID, GL_LINK_STATUS, &success);
        if (!success) {
            char infoLog[512];
            glGetProgramInfoLog(m_programID, 512, nullptr, infoLog);
            std::cerr << "[ShaderProgram] Linking Error:\n" << infoLog << std::endl;
            glDeleteProgram(m_programID);
            m_programID = 0;
        }
        for (GLuint s : built) glDeleteShader(s);
        return success != 0;
    }

    void use() const {
        if (m_programID != 0) {
            glUseProgram(m_programID);
        }
    }

    GLuint getID() const { return m_programID; }

    void setUniform1f(const std::string& name, float val) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform1f(loc, val);
    }

    void setUniform3f(const std::string& name, float x, float y, float z) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform3f(loc, x, y, z);
    }

    void setUniform4f(const std::string& name, float x, float y, float z, float w) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform4f(loc, x, y, z, w);
    }

    void setUniform2f(const std::string& name, float x, float y) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform2f(loc, x, y);
    }

    void setUniform1i(const std::string& name, int val) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1) glUniform1i(loc, val);
    }

    // Column-major float[16] / float[9] (glm layout).
    void setUniformMatrix4(const std::string& name, const float* m) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1 && glUniformMatrix4fv) glUniformMatrix4fv(loc, 1, GL_FALSE, m);
    }

    void setUniformMatrix3(const std::string& name, const float* m) const {
        GLint loc = glGetUniformLocation(m_programID, name.c_str());
        if (loc != -1 && glUniformMatrix3fv) glUniformMatrix3fv(loc, 1, GL_FALSE, m);
    }

private:
    GLuint m_programID = 0;

    GLuint compileShader(GLenum type, const std::string& source) {
        GLuint shader = glCreateShader(type);
        const char* srcPtr = source.c_str();
        glShaderSource(shader, 1, &srcPtr, nullptr);
        glCompileShader(shader);

        GLint success = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char infoLog[512];
            glGetShaderInfoLog(shader, 512, nullptr, infoLog);
            std::cerr << "[ShaderProgram] Compilation Error (" << (type == GL_VERTEX_SHADER ? "VERT" : "FRAG") << "):\n" << infoLog << std::endl;
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    }
};

class ShaderManager {
public:
    static ShaderManager& instance() {
        static ShaderManager mgr;
        return mgr;
    }

    bool registerShader(const std::string& name, const std::string& vertSource, const std::string& fragSource) {
        auto prog = std::make_shared<ShaderProgram>();
        if (prog->compileFromSource(vertSource, fragSource)) {
            m_shaders[name] = prog;
            return true;
        }
        return false;
    }

    bool registerStages(const std::string& name, const std::vector<std::pair<GLenum, std::string>>& stages) {
        auto prog = std::make_shared<ShaderProgram>();
        if (!prog->compileStages(stages)) return false;
        m_shaders[name] = prog;
        return true;
    }

    std::shared_ptr<ShaderProgram> getShader(const std::string& name) const {
        auto it = m_shaders.find(name);
        if (it != m_shaders.end()) return it->second;
        return nullptr;
    }

private:
    ShaderManager() = default;
    std::unordered_map<std::string, std::shared_ptr<ShaderProgram>> m_shaders;
};

} // namespace clo3d
