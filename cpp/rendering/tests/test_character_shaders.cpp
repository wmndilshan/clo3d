// Compiles and links the viewport surface/floor shaders in a real (hidden) OpenGL 3.3 core context, checks the
// shader interface used by RenderPipeline, renders the SMPL body once and verifies the image is not empty, and
// checks the normal-matrix math used for lighting.
#include <array>
#include <glad/glad.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "rendering/RenderPipeline.h"
#include "scene/Camera.h"
#include <cstdio>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;

int main() {
    // CPU: the inverse-transpose keeps normals perpendicular to surfaces under non-uniform scale.
    {
        const Mat4 model = glm::scale(Mat4(1.0f), Vec3(2.0f, 0.5f, 1.0f));
        const glm::mat3 nm = glm::transpose(glm::inverse(glm::mat3(model)));
        const Vec3 tangent = glm::normalize(Vec3(1.0f, 1.0f, 0.0f)), normal = glm::normalize(Vec3(1.0f, -1.0f, 0.0f));
        CLO3D_CHECK(std::abs(glm::dot(glm::mat3(model) * tangent, nm * normal)) < 1e-6f);
        CLO3D_CHECK(std::abs(glm::dot(glm::mat3(model) * tangent, glm::mat3(model) * normal)) > 0.1f);
    }
    if (!glfwInit()) { std::puts("SKIP: no GLFW (headless environment)"); return 0; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(320, 480, "shader test", nullptr, nullptr);
    if (!window) { glfwTerminate(); std::puts("SKIP: no OpenGL 3.3 context"); return 0; }
    glfwMakeContextCurrent(window);
    CLO3D_CHECK(gladLoadGLLoader((GLADloadproc)glfwGetProcAddress));
    CLO3D_CHECK(glUniformMatrix4fv && glUniformMatrix3fv && glDepthFunc && glPolygonMode && glReadPixels);

    RenderPipeline pipeline;
    CLO3D_CHECK(pipeline.initialize(320, 480));
    auto surface = ShaderManager::instance().getShader("CharacterSurfaceShader");
    auto floor = ShaderManager::instance().getShader("FloorShader");
    CLO3D_CHECK(surface && surface->getID() != 0 && floor && floor->getID() != 0);
    for (const char* u : {"u_Model", "u_ViewProj", "u_NormalMatrix", "u_BaseColor", "u_Mode", "u_CameraPos", "u_KeyDir",
                          "u_KeyColor", "u_SkyColor", "u_RimStrength", "u_Transmission", "u_Exposure"}) {
        if (glGetUniformLocation(surface->getID(), u) < 0) { std::fprintf(stderr, "missing uniform %s\n", u); return 1; }
    }
    CLO3D_CHECK(glGetUniformLocation(floor->getID(), "u_ViewProj") >= 0);

    // Render the SMPL body in skin mode against a black background and check that it covers the image centre.
    const CharacterAsset smpl = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(smpl.ok);
    Camera camera; camera.applyPreset(Camera::Preset::Front);
    RenderFrame frame;
    frame.view = camera.getViewMatrix();
    frame.projection = camera.getProjectionMatrix(320.0f / 480.0f);
    frame.cameraPosition = camera.position;
    frame.fabricMaterial.skinShading = true;
    frame.fabricMaterial.baseColor = Vec3(0.8f, 0.6f, 0.49f);
    glViewport(0, 0, 320, 480);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    pipeline.drawMesh(1, frame, smpl.renderMesh.vertices, smpl.renderMesh.uvs, smpl.renderMesh.indices, &smpl.renderMesh.normals);
    glFinish();
    std::vector<unsigned char> px(320 * 480 * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, 320, 480, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    size_t covered = 0; int warm = 0;
    for (size_t i = 0; i < px.size(); i += 3) {
        if (px[i] + px[i + 1] + px[i + 2] > 30) { ++covered; if (px[i] > px[i + 2]) ++warm; }
    }
    const unsigned char* centre = &px[(240 * 320 + 160) * 3];
    std::printf("covered pixels %zu (%.1f%%), warm %d, centre rgb (%d %d %d)\n", covered, 100.0 * covered / (320.0 * 480.0), warm, centre[0], centre[1], centre[2]);
    CLO3D_CHECK(covered > 320 * 480 / 20);              // the body is visible
    CLO3D_CHECK(warm > static_cast<int>(covered) * 9 / 10); // skin tone (red > blue) after tone mapping + sRGB
    CLO3D_CHECK(centre[0] > 40 && centre[0] < 255);     // lit, not clipped

    const std::array<unsigned char, 3> skinCentre{centre[0], centre[1], centre[2]};
    // ---- saree pattern engine (cloth mode only) ----
    for (const char* u : {"u_SareeMode", "u_SareeLayout", "u_SareeWidths", "u_SareeMotif", "u_SareeOptions"})
        if (glGetUniformLocation(surface->getID(), u) < 0) { std::fprintf(stderr, "missing uniform %s\n", u); return 1; }
    // A flat saree patch facing the camera: u = x + 0.5 in [0, 1], v = y - 0.5 in [0, 0.95] (metres, as on the cloth).
    GarmentMesh patch;
    const int nu = 20, nv = 19;
    for (int i = 0; i <= nu; ++i) for (int j = 0; j <= nv; ++j) {
        const float u = static_cast<float>(i) / nu, v = 0.95f * static_cast<float>(j) / nv;
        patch.vertices.push_back(Vec3(u - 0.5f, 0.5f + v, 0.3f));
        patch.normals.push_back(Vec3(0, 0, 1));
        patch.uvs.push_back(Vec2(u, v));
    }
    for (int i = 0; i < nu; ++i) for (int j = 0; j < nv; ++j) {
        const uint32_t a = i * (nv + 1) + j, b = (i + 1) * (nv + 1) + j;
        patch.indices.insert(patch.indices.end(), {a, b, b + 1, a, b + 1, a + 1});
    }
    auto pixelAt = [&](const Vec3& w) {
        const glm::vec4 c = frame.projection * frame.view * glm::vec4(w, 1.0f);
        const int x = static_cast<int>((c.x / c.w * 0.5f + 0.5f) * 320.0f), y = static_cast<int>((c.y / c.w * 0.5f + 0.5f) * 480.0f);
        return std::array<int, 3>{px[(y * 320 + x) * 3], px[(y * 320 + x) * 3 + 1], px[(y * 320 + x) * 3 + 2]};
    };
    auto renderPatch = [&](const SareeDesign& d) {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        RenderFrame f = frame;
        f.fabricMaterial = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
        f.fabricMaterial.skinShading = false;
        f.fabricMaterial.saree = &d;
        pipeline.drawMesh(2, f, patch.vertices, patch.uvs, patch.indices, &patch.normals);
        glFinish();
        glReadPixels(0, 0, 320, 480, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    };
    SareeDesign design = SareeDesign::preset(SareePatternFamily::PlainContrast);
    design.length = 1.0f; design.width = 0.95f; design.palluStart = 2.0f; design.tuckedTopUntil = 0.0f;
    design.bodyColor = Vec3(0.9f, 0.9f, 0.2f); design.borderColor = Vec3(0.1f, 0.1f, 0.8f); design.zari = 0.0f; design.innerBorderWidth = 0.0f;
    renderPatch(design);
    const auto border = pixelAt(Vec3(0.0f, 0.5f + 0.03f, 0.3f)), mid = pixelAt(Vec3(0.0f, 0.5f + 0.475f, 0.3f));
    design.showBorders = false;
    renderPatch(design);
    const auto borderOff = pixelAt(Vec3(0.0f, 0.5f + 0.03f, 0.3f));
    std::printf("saree patch: border rgb (%d %d %d), body rgb (%d %d %d), border hidden rgb (%d %d %d)\n", border[0], border[1], border[2],
                mid[0], mid[1], mid[2], borderOff[0], borderOff[1], borderOff[2]);
    CLO3D_CHECK(border[2] > border[0] && mid[0] > mid[2]);                 // blue border, yellow body: the layout is mapped by UV
    CLO3D_CHECK(std::abs(borderOff[0] - mid[0]) < 12 && std::abs(borderOff[2] - mid[2]) < 12);   // border toggle
    // No regression of the skin path: the body renders exactly as before after saree draws.
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    pipeline.drawMesh(1, frame, smpl.renderMesh.vertices, smpl.renderMesh.uvs, smpl.renderMesh.indices, &smpl.renderMesh.normals);
    glFinish();
    std::vector<unsigned char> px2(px.size());
    glReadPixels(0, 0, 320, 480, GL_RGB, GL_UNSIGNED_BYTE, px2.data());
    const unsigned char* c2 = &px2[(240 * 320 + 160) * 3];
    std::printf("skin centre after saree draws: (%d %d %d)\n", c2[0], c2[1], c2[2]);
    CLO3D_CHECK(c2[0] == skinCentre[0] && c2[1] == skinCentre[1] && c2[2] == skinCentre[2]);
    pipeline.shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    std::puts("PASS: viewport shaders compile/link, interface present, SMPL skin render non-empty");
    return 0;
}
