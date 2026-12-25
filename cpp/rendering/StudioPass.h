#pragma once
// Studio rendering of the viewport (phase 17; docs/engineering/STUDIO_RENDERING.md): what RenderPipeline needs besides its
// surface shader to draw a frame with shadows, smooth cloth and anti-aliasing.
//
//   * two depth maps: one from the key light (shadows, folds shading each other), one from above (how much of the sky a
//     point sees: softer, darker undersides and gathers);
//   * tessellated cloth (Phong tessellation): each simulated triangle is drawn as a curved patch through its own corners
//     and normals. The simulated corner positions do not move; a triangle's inside bulges by its normals' disagreement;
//   * a multisampled target, resolved into the window.
//
// It reads finished geometry only. No simulation, collision or measurement uses it, and the classic path draws the
// simulated triangles exactly as they are.
#include <glad/glad.h>
#include "CharacterShaders.h"
#include "ShaderManager.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <string>

namespace clo3d {

namespace shaders {

inline const char* kDepthVertex = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 u_ViewProj;
void main() { gl_Position = u_ViewProj * vec4(aPos, 1.0); }
)";
inline const char* kDepthFragment = R"(
#version 330 core
void main() {}
)";
inline const char* kPatchVertex = R"(
#version 400 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
out vec3 cPos;
out vec3 cNormal;
out vec2 cTexCoord;
void main() { cPos = aPos; cNormal = aNormal; cTexCoord = aTexCoord; }
)";
inline const char* kPatchControl = R"(
#version 400 core
layout (vertices = 3) out;
in vec3 cPos[];
in vec3 cNormal[];
in vec2 cTexCoord[];
out vec3 ePos[];
out vec3 eNormal[];
out vec2 eTexCoord[];
uniform float u_TessLevel;
void main() {
    ePos[gl_InvocationID] = cPos[gl_InvocationID];
    eNormal[gl_InvocationID] = normalize(cNormal[gl_InvocationID]);
    eTexCoord[gl_InvocationID] = cTexCoord[gl_InvocationID];
    gl_TessLevelOuter[0] = gl_TessLevelOuter[1] = gl_TessLevelOuter[2] = u_TessLevel;
    gl_TessLevelInner[0] = u_TessLevel;
}
)";
inline const char* kPatchEvaluation = R"(
#version 400 core
layout (triangles, equal_spacing, ccw) in;
in vec3 ePos[];
in vec3 eNormal[];
in vec2 eTexCoord[];
out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoord;
uniform mat4 u_ViewProj;
vec3 onTangentPlane(vec3 q, int i) { return q - dot(q - ePos[i], eNormal[i]) * eNormal[i]; }
void main() {
    vec3 b = gl_TessCoord;
    vec3 flat_ = b.x * ePos[0] + b.y * ePos[1] + b.z * ePos[2];
    vec3 curved = b.x * onTangentPlane(flat_, 0) + b.y * onTangentPlane(flat_, 1) + b.z * onTangentPlane(flat_, 2);
    // Corners that face opposite ways (a hard fold) stay flat instead of ballooning.
    float agree = min(dot(eNormal[0], eNormal[1]), min(dot(eNormal[1], eNormal[2]), dot(eNormal[2], eNormal[0])));
    vWorldPos = mix(flat_, curved, 0.75 * smoothstep(0.0, 0.5, agree));
    vNormal = b.x * eNormal[0] + b.y * eNormal[1] + b.z * eNormal[2];
    vTexCoord = b.x * eTexCoord[0] + b.y * eTexCoord[1] + b.z * eTexCoord[2];
    gl_Position = u_ViewProj * vec4(vWorldPos, 1.0);
}
)";

} // namespace shaders

class StudioPass {
public:
    static constexpr int kKeySize = 2048, kSkySize = 1024;
    static constexpr int kKeyUnit = 5, kSkyUnit = 6;   // texture units (0 is the fabric texture)

    // False: the driver cannot (the caller keeps the classic path).
    bool initialize() {
        if (tried_) return ready_;
        tried_ = true;
        if (!glGenFramebuffers || !glBlitFramebuffer || !glRenderbufferStorageMultisample || !glDrawBuffer || !glReadBuffer || !glActiveTexture) return false;
        auto& sm = ShaderManager::instance();
        if (!sm.registerShader("StudioDepth", shaders::kDepthVertex, shaders::kDepthFragment)) return false;
        patches_ = glPatchParameteri &&
                   sm.registerStages("StudioSurface", {{GL_VERTEX_SHADER, shaders::kPatchVertex}, {GL_TESS_CONTROL_SHADER, shaders::kPatchControl},
                                                       {GL_TESS_EVALUATION_SHADER, shaders::kPatchEvaluation}, {GL_FRAGMENT_SHADER, shaders::kSurfaceFragment}});
        GLint previous = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
        ready_ = depthTarget(key_, kKeySize) && depthTarget(sky_, kSkySize);
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous));
        return ready_;
    }
    bool ready() const { return ready_; }
    bool tessellation() const { return patches_; }

    // Light matrices around the drawn geometry (its bounding box).
    void aim(const Vec3& lo, const Vec3& hi, const Vec3& keyDirection) {
        const Vec3 c = 0.5f * (lo + hi);
        const float r = std::max(0.2f, 0.5f * glm::length(hi - lo)) + 0.05f;
        radius_ = r;
        auto look = [&](const Vec3& dir) {
            const Vec3 up = std::abs(dir.y) > 0.95f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
            return glm::ortho(-r, r, -r, r, 0.0f, 2.0f * r) * glm::lookAt(c + dir * r, c, up);
        };
        keyViewProj_ = look(glm::normalize(keyDirection));
        skyViewProj_ = look(glm::normalize(Vec3(0.05f, 1.0f, 0.20f)));
    }

    // Draws `geometry()` into both maps.
    template <class Geometry>
    void renderMaps(Geometry&& geometry) {
        auto depth = ShaderManager::instance().getShader("StudioDepth");
        GLint previous = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
        glDisable(0x0C11 /* GL_SCISSOR_TEST */);
        PipelineStateCache::instance().setProgram(depth->getID());
        PipelineStateCache::instance().setCullFace(false);
        glEnable(0x8037 /* GL_POLYGON_OFFSET_FILL */);
        glPolygonOffset(1.5f, 4.0f);
        for (int k = 0; k < 2; ++k) {
            const Target& t = k == 0 ? key_ : sky_;
            const int size = k == 0 ? kKeySize : kSkySize;
            glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
            glViewport(0, 0, size, size);
            glClear(GL_DEPTH_BUFFER_BIT);
            depth->setUniformMatrix4("u_ViewProj", glm::value_ptr(k == 0 ? keyViewProj_ : skyViewProj_));
            geometry();
        }
        glDisable(0x8037);
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous));
        glActiveTexture(GL_TEXTURE0 + kKeyUnit);
        glBindTexture(GL_TEXTURE_2D, key_.texture);
        glActiveTexture(GL_TEXTURE0 + kSkyUnit);
        glBindTexture(GL_TEXTURE_2D, sky_.texture);
        glActiveTexture(GL_TEXTURE0);
    }

    // Uniforms of the surface and floor shaders. The sampler units are set in both paths: two samplers of different kinds
    // may not share a unit, not even unused ones.
    void apply(const ShaderProgram& s, bool on) const {
        s.setUniform1i("u_KeyMap", kKeyUnit);
        s.setUniform1i("u_SkyMap", kSkyUnit);
        s.setUniform1i("u_Studio", on ? 1 : 0);
        if (!on) return;
        s.setUniformMatrix4("u_KeyViewProj", glm::value_ptr(keyViewProj_));
        s.setUniformMatrix4("u_SkyViewProj", glm::value_ptr(skyViewProj_));
        s.setUniform2f("u_ShadowRadii", 0.004f / (2.0f * radius_), 0.045f / (2.0f * radius_));
    }

    // Multisampled target of the viewport's size; bound until resolve(). False: it could not be made.
    bool beginTarget(int w, int h) {
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &window_);
        if (w != width_ || h != height_) {
            release(false);
            width_ = w; height_ = h;
            GLint most = 0;
            glGetIntegerv(GL_MAX_SAMPLES, &most);
            const int samples = std::clamp(most, 1, 4);
            glGenFramebuffers(1, &msFbo_);
            glGenRenderbuffers(1, &msColor_);
            glGenRenderbuffers(1, &msDepth_);
            glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
            glBindRenderbuffer(GL_RENDERBUFFER, msColor_);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColor_);
            glBindRenderbuffer(GL_RENDERBUFFER, msDepth_);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msDepth_);
            targetOk_ = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
            // Single-sample copy: a multisample resolve needs equal formats, which the window need not have.
            glGenFramebuffers(1, &copyFbo_);
            glGenTextures(1, &copyColor_);
            glBindTexture(GL_TEXTURE_2D, copyColor_);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glBindTexture(GL_TEXTURE_2D, 0);
            glBindFramebuffer(GL_FRAMEBUFFER, copyFbo_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, copyColor_, 0);
            targetOk_ = targetOk_ && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, targetOk_ ? msFbo_ : static_cast<GLuint>(window_));
        return targetOk_;
    }
    void resolve(int x, int y) {
        glDisable(0x0C11);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, copyFbo_);
        glBlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, copyFbo_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(window_));
        glBlitFramebuffer(0, 0, width_, height_, x, y, x + width_, y + height_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(window_));
    }

    void release(bool all = true) {
        if (msFbo_) glDeleteFramebuffers(1, &msFbo_);
        if (copyFbo_) glDeleteFramebuffers(1, &copyFbo_);
        if (msColor_) glDeleteRenderbuffers(1, &msColor_);
        if (msDepth_) glDeleteRenderbuffers(1, &msDepth_);
        if (copyColor_) glDeleteTextures(1, &copyColor_);
        msFbo_ = copyFbo_ = msColor_ = msDepth_ = copyColor_ = 0;
        width_ = height_ = 0;
        if (!all) return;
        for (Target* t : {&key_, &sky_}) {
            if (t->fbo) glDeleteFramebuffers(1, &t->fbo);
            if (t->texture) glDeleteTextures(1, &t->texture);
            *t = Target{};
        }
        ready_ = tried_ = false;
    }

private:
    struct Target { GLuint fbo = 0, texture = 0; };

    static bool depthTarget(Target& t, int size) {
        glGenFramebuffers(1, &t.fbo);
        glGenTextures(1, &t.texture);
        glBindTexture(GL_TEXTURE_2D, t.texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t.texture, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        glBindTexture(GL_TEXTURE_2D, 0);
        return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }

    bool tried_ = false, ready_ = false, patches_ = false, targetOk_ = false;
    Target key_, sky_;
    Mat4 keyViewProj_{1.0f}, skyViewProj_{1.0f};
    float radius_ = 1.0f;
    GLuint msFbo_ = 0, msColor_ = 0, msDepth_ = 0, copyFbo_ = 0, copyColor_ = 0;
    GLint window_ = 0;
    int width_ = 0, height_ = 0;
};

} // namespace clo3d
