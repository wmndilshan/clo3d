// School uniform rendering (WHITE_FABRIC_RENDERING.md) in a real hidden OpenGL 3.3 core context, with the render
// materials the desktop viewport uses (SchoolUniformGarments::frockRenderMaterial / tieRenderMaterial):
//   - the cloth shader has the pattern and fold-shading uniforms;
//   - white frock patch: lit, not clipped, neutral (no colour cast);
//   - the plain weave modulates the white (subtly);
//   - fold shading darkens a crease and leaves flat cloth unchanged;
//   - tie stripes: navy and gold both present, none of the gold without the pattern;
//   - the skin render is unchanged by the cloth draws.
#include <array>
#include <glad/glad.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "fitting/SchoolUniformGarments.h"
#include "rendering/RenderPipeline.h"
#include "scene/Camera.h"
#include <cmath>
#include <cstdio>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;

namespace {
constexpr int W = 320, H = 480;

// Patch in the plane z = 0.3 facing the camera; `crease` folds it about x = 0 (two half-planes at +-angle).
GarmentMesh makePatch(float creaseDeg) {
    GarmentMesh m;
    const int nu = 40, nv = 24;
    const float a = glm::radians(creaseDeg);
    for (int i = 0; i <= nu; ++i) for (int j = 0; j <= nv; ++j) {
        const float u = static_cast<float>(i) / nu, v = 0.6f * static_cast<float>(j) / nv;
        const float x = u - 0.5f;
        const float s = x < 0.0f ? -1.0f : 1.0f;
        Vec3 p(std::abs(x) * std::cos(a) * s, 0.7f + v, 0.3f - std::abs(x) * std::sin(a));
        Vec3 n = glm::normalize(Vec3(s * std::sin(a), 0.0f, std::cos(a)));
        if (i == nu / 2) n = Vec3(0, 0, 1);   // shared crease vertex: averaged normal
        m.vertices.push_back(p);
        m.normals.push_back(n);
        m.uvs.push_back(Vec2(u, v));
    }
    for (int i = 0; i < nu; ++i) for (int j = 0; j < nv; ++j) {
        const uint32_t p = i * (nv + 1) + j, q = (i + 1) * (nv + 1) + j;
        m.indices.insert(m.indices.end(), {p, q, q + 1, p, q + 1, p + 1});
    }
    return m;
}
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!glfwInit()) { std::puts("SKIP: no GLFW (headless environment)"); return 0; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(W, H, "uniform render test", nullptr, nullptr);
    if (!window) { glfwTerminate(); std::puts("SKIP: no OpenGL 3.3 context"); return 0; }
    glfwMakeContextCurrent(window);
    CLO3D_CHECK(gladLoadGLLoader((GLADloadproc)glfwGetProcAddress));
    RenderPipeline pipeline;
    CLO3D_CHECK(pipeline.initialize(W, H));
    auto surface = ShaderManager::instance().getShader("CharacterSurfaceShader");
    CLO3D_CHECK(surface && surface->getID() != 0);
    for (const char* u : {"u_ClothPattern", "u_ClothPatternColor", "u_ClothPatternParams", "u_FoldShading"})
        if (glGetUniformLocation(surface->getID(), u) < 0) { std::fprintf(stderr, "missing uniform %s\n", u); return 1; }

    Camera camera;
    camera.applyPreset(Camera::Preset::Front);
    RenderFrame frame;
    frame.view = camera.getViewMatrix();
    frame.projection = camera.getProjectionMatrix(static_cast<float>(W) / H);
    frame.cameraPosition = camera.position;
    std::vector<unsigned char> px(W * H * 3);
    glViewport(0, 0, W, H);
    glEnable(GL_DEPTH_TEST);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    auto draw = [&](int slot, const FabricRenderMaterial& m, const GarmentMesh& mesh) {
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        RenderFrame f = frame;
        f.fabricMaterial = m;
        pipeline.drawMesh(slot, f, mesh.vertices, mesh.uvs, mesh.indices, &mesh.normals);
        glFinish();
        glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    };
    auto project = [&](const Vec3& w) {
        const glm::vec4 c = frame.projection * frame.view * glm::vec4(w, 1.0f);
        return std::array<int, 2>{static_cast<int>((c.x / c.w * 0.5f + 0.5f) * W), static_cast<int>((c.y / c.w * 0.5f + 0.5f) * H)};
    };
    // Pixel statistics over a world-space rectangle of the (flat) patch.
    struct Stats { double mean[3] = {0, 0, 0}; double sd = 0; int maxc = 0; int n = 0; };
    auto stats = [&](Vec3 lo, Vec3 hi) {
        const auto a = project(lo), b = project(hi);
        Stats s;
        double sum = 0, sum2 = 0;
        for (int y = std::min(a[1], b[1]); y <= std::max(a[1], b[1]); ++y)
            for (int x = std::min(a[0], b[0]); x <= std::max(a[0], b[0]); ++x) {
                const unsigned char* p = &px[(y * W + x) * 3];
                for (int k = 0; k < 3; ++k) { s.mean[k] += p[k]; s.maxc = std::max<int>(s.maxc, p[k]); }
                const double l = (p[0] + p[1] + p[2]) / 3.0;
                sum += l; sum2 += l * l; ++s.n;
            }
        for (double& m : s.mean) m /= std::max(s.n, 1);
        const double mu = sum / std::max(s.n, 1);
        s.sd = std::sqrt(std::max(0.0, sum2 / std::max(s.n, 1) - mu * mu));
        return s;
    };

    // Skin reference.
    const CharacterAsset smpl = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(smpl.ok);
    FabricRenderMaterial skin;
    skin.skinShading = true;
    skin.baseColor = Vec3(0.8f, 0.6f, 0.49f);
    GarmentMesh body = smpl.renderMesh;
    draw(1, skin, body);
    const std::vector<unsigned char> skinBefore = px;

    const SchoolUniformConfig config;
    const SchoolUniformRenderStyle style;
    const GarmentMesh flat = makePatch(0.0f);
    const Vec3 lo(-0.15f, 0.85f, 0.3f), hi(0.15f, 1.15f, 0.3f);
    // White frock: lit, not clipped, neutral.
    FabricRenderMaterial frock = SchoolUniformGarments::frockRenderMaterial(config, style, false);
    draw(2, frock, flat);
    const Stats w = stats(lo, hi);
    std::printf("METRIC white mean_rgb=(%.1f %.1f %.1f) max_channel=%d sd=%.2f n=%d\n", w.mean[0], w.mean[1], w.mean[2], w.maxc, w.sd, w.n);
    CLO3D_CHECK(w.n > 1000 && w.mean[1] > 170.0 && w.maxc < 255);
    CLO3D_CHECK(std::abs(w.mean[0] - w.mean[1]) < 10.0 && std::abs(w.mean[1] - w.mean[2]) < 10.0);
    // Weave: at viewing distance the 0.6 mm repeat is sub-pixel and the shader fades it out (no moire): the white is
    // as flat as without weave. In a close-up (camera 15 mm from the cloth, several pixels per repeat) it modulates
    // the white subtly.
    FabricRenderMaterial noWeave = frock;
    noWeave.weaveType = 0;
    draw(2, noWeave, flat);
    const Stats nw = stats(lo, hi);
    const RenderFrame viewFrame = frame;
    frame.view = glm::lookAt(Vec3(0.0f, 1.0f, 0.315f), Vec3(0.0f, 1.0f, 0.3f), Vec3(0.0f, 1.0f, 0.0f));
    frame.projection = glm::perspective(glm::radians(40.0f), static_cast<float>(W) / H, 0.001f, 1.0f);
    frame.cameraPosition = Vec3(0.0f, 1.0f, 0.315f);
    const Vec3 clo(-0.003f, 0.996f, 0.3f), chi(0.003f, 1.004f, 0.3f);
    draw(2, frock, flat);
    const Stats cw = stats(clo, chi);
    draw(2, noWeave, flat);
    const Stats cn = stats(clo, chi);
    frame = viewFrame;
    std::printf("METRIC weave view_sd_with=%.2f view_sd_without=%.2f closeup_sd_with=%.2f closeup_sd_without=%.2f closeup_mean=%.1f weave_type=%d scale_mm=%.2f\n",
                w.sd, nw.sd, cw.sd, cn.sd, cw.mean[1], frock.weaveType, frock.weaveScale);
    CLO3D_CHECK(frock.weaveType != 0 && std::abs(w.sd - nw.sd) < 1.0);    // faded at distance
    CLO3D_CHECK(cw.sd > cn.sd + 0.5 && cw.sd < 25.0 && cw.maxc < 255);     // present, subtle (~1 grey level sd), unclipped
    // Fold shading: darker at a crease, unchanged on flat cloth.
    const GarmentMesh crease = makePatch(35.0f);
    draw(2, frock, crease);
    const std::vector<unsigned char> off = px;
    FabricRenderMaterial folds = SchoolUniformGarments::frockRenderMaterial(config, style, true);
    draw(2, folds, crease);
    const std::vector<unsigned char> on = px;
    const auto c0 = project(Vec3(0.0f, 1.0f, 0.3f));
    double creaseOff = 0, creaseOn = 0, farDiff = 0;
    int nc = 0, nf = 0;
    for (int y = c0[1] - 20; y <= c0[1] + 20; ++y) {
        for (int x = c0[0] - 2; x <= c0[0] + 2; ++x) { creaseOff += off[(y * W + x) * 3 + 1]; creaseOn += on[(y * W + x) * 3 + 1]; ++nc; }
        for (int x : {c0[0] - 40, c0[0] + 40}) { farDiff = std::max(farDiff, std::abs(double(off[(y * W + x) * 3 + 1]) - on[(y * W + x) * 3 + 1])); ++nf; }
    }
    std::printf("METRIC fold_shading crease_off=%.1f crease_on=%.1f flat_max_diff=%.0f\n", creaseOff / nc, creaseOn / nc, farDiff);
    CLO3D_CHECK(creaseOn / nc < creaseOff / nc - 2.0 && farDiff <= 1.0);
    // Tie stripes.
    const FabricRenderMaterial tie = SchoolUniformGarments::tieRenderMaterial(config, style);
    auto countColours = [&](int& navy, int& gold, int& n) {
        const auto a = project(lo), b = project(hi);
        navy = gold = n = 0;
        for (int y = std::min(a[1], b[1]); y <= std::max(a[1], b[1]); ++y)
            for (int x = std::min(a[0], b[0]); x <= std::max(a[0], b[0]); ++x) {
                const unsigned char* p = &px[(y * W + x) * 3];
                ++n;
                if (p[2] > p[0] + 20 && p[2] > p[1]) ++navy;
                if (p[0] > p[2] + 30 && p[1] > p[2] + 20) ++gold;
            }
    };
    int navy, gold, n;
    draw(3, tie, flat);
    countColours(navy, gold, n);
    std::printf("METRIC tie_pattern navy=%.1f%% gold=%.1f%% pattern=%d width=%.3f period=%.3f\n", 100.0 * navy / n, 100.0 * gold / n, tie.clothPattern,
                tie.clothPatternParams.x, tie.clothPatternParams.y);
    CLO3D_CHECK(tie.clothPattern == 1 && navy > n / 3 && gold > n / 20);
    FabricRenderMaterial plain = tie;
    plain.clothPattern = 0;
    draw(3, plain, flat);
    countColours(navy, gold, n);
    std::printf("METRIC tie_plain navy=%.1f%% gold=%.1f%%\n", 100.0 * navy / n, 100.0 * gold / n);
    CLO3D_CHECK(gold == 0 && navy > n / 2);
    FabricRenderMaterial check = tie;
    check.clothPattern = 2;
    draw(3, check, flat);
    countColours(navy, gold, n);
    std::printf("METRIC tie_check navy=%.1f%% gold=%.1f%%\n", 100.0 * navy / n, 100.0 * gold / n);
    CLO3D_CHECK(navy > n / 5 && gold > n / 20);
    // Skin unchanged.
    draw(1, skin, body);
    size_t changed = 0;
    for (size_t i = 0; i < px.size(); ++i) changed += px[i] != skinBefore[i];
    std::printf("METRIC skin_changed_bytes=%zu\n", changed);
    CLO3D_CHECK(changed == 0);
    pipeline.shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    std::puts("PASS: school uniform rendering");
    return 0;
}
