// Footwear through the real render path, in a hidden OpenGL window: regions draw in their own materials, left and right can be hidden, the
// sock's display mesh covers the skin, and the skin shader's result on the avatar is not changed by drawing footwear next to it. Skips with a
// clear message (and passes) where no OpenGL context can be created.
#include <glad/glad.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "rendering/FootwearRenderer.h"
#include <cstdio>

using namespace clo3d;

namespace {
constexpr int kW = 640, kH = 480;
std::vector<uint8_t> readPixels() {
    std::vector<uint8_t> px(static_cast<size_t>(kW) * kH * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, kW, kH, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    return px;
}
size_t differingPixels(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    size_t n = 0;
    for (size_t i = 0; i + 2 < a.size(); i += 3) if (a[i] != b[i] || a[i + 1] != b[i + 1] || a[i + 2] != b[i + 2]) ++n;
    return n;
}
Vec3 meanColor(const std::vector<uint8_t>& px, const std::vector<uint8_t>& mask) {
    Vec3 c(0.0f);
    size_t n = 0;
    for (size_t i = 0; i + 2 < px.size(); i += 3) {
        if (px[i] == mask[i] && px[i + 1] == mask[i + 1] && px[i + 2] == mask[i + 2]) continue;
        c += Vec3(px[i], px[i + 1], px[i + 2]);
        ++n;
    }
    return n ? c / static_cast<float>(n) : c;
}
}

int main() {
    if (!glfwInit()) { std::printf("SKIP no GLFW\n"); return 0; }
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(kW, kH, "footwear", nullptr, nullptr);
    if (!window) { std::printf("SKIP no OpenGL 3.3 context\n"); glfwTerminate(); return 0; }
    glfwMakeContextCurrent(window);
    CLO3D_CHECK(gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)));
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    {
        RenderPipeline pipeline;
        CLO3D_CHECK(pipeline.initialize(kW, kH));
        FootwearRenderer renderer;
        RenderFrame frame;
        frame.viewportWidth = kW;
        frame.viewportHeight = kH;
        const Vec3 eye(0.25f, 0.3f, 0.7f);
        frame.view = glm::lookAt(eye, Vec3(0.0f, 0.03f, 0.05f), Vec3(0, 1, 0));
        frame.projection = glm::perspective(glm::radians(35.0f), static_cast<float>(kW) / kH, 0.05f, 10.0f);
        frame.cameraPosition = eye;
        auto begin = []() {
            glViewport(0, 0, kW, kH);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LESS);
            glDepthMask(GL_TRUE);
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            PipelineStateCache::instance().invalidate();
        };
        auto drawBody = [&]() {
            frame.fabricMaterial = FabricRenderMaterial::getPreset(FabricVisualPreset::CUSTOM);
            frame.fabricMaterial.baseColor = Vec3(0.8f, 0.6f, 0.49f);
            frame.fabricMaterial.skinShading = true;
            pipeline.drawMesh(1, frame, body.renderMesh.vertices, body.renderMesh.uvs, body.renderMesh.indices, &body.renderMesh.normals, false);
        };
        begin();
        const std::vector<uint8_t> empty = readPixels();
        begin();
        drawBody();
        const std::vector<uint8_t> bare = readPixels();
        CLO3D_CHECK(differingPixels(bare, empty) > 1000);

        // Shoes cover the feet; hiding one side shows that foot again and leaves the other alone.
        FootwearDefinition def = FootwearDefinition::make(FootwearKind::SchoolShoe);
        FootwearAssembly shoes = FootwearFactory::build(def, body.renderMesh, body.rig);
        CLO3D_CHECK(shoes.ok);
        PoseEvaluation rest;
        evaluatePose(body.rig.restJoints, SkeletonPose{}, rest);
        shoes.pose(rest, SkeletonPose{}, body.rig);
        FootwearDrawState s;
        s.definition = &def;
        s.assembly = &shoes;
        begin(); drawBody(); renderer.draw(pipeline, frame, s);
        const std::vector<uint8_t> both = readPixels();
        const size_t coveredBoth = differingPixels(both, bare);
        FootwearDrawState hideL = s; hideL.showLeft = false;
        begin(); drawBody(); renderer.draw(pipeline, frame, hideL);
        const std::vector<uint8_t> rightOnly = readPixels();
        FootwearDrawState hideR = s; hideR.showRight = false;
        begin(); drawBody(); renderer.draw(pipeline, frame, hideR);
        const std::vector<uint8_t> leftOnly = readPixels();
        const size_t r = differingPixels(rightOnly, bare), l = differingPixels(leftOnly, bare);
        std::printf("METRIC render covered_both=%zu left_only=%zu right_only=%zu\n", coveredBoth, l, r);
        CLO3D_CHECK(coveredBoth > 3000 && l > 1000 && r > 1000);
        CLO3D_CHECK(l < coveredBoth && r < coveredBoth);
        // Region materials are independent: changing the upper's colour changes the picture, changing nothing does not.
        begin(); drawBody(); renderer.draw(pipeline, frame, s);
        const std::vector<uint8_t> again = readPixels();
        CLO3D_CHECK(differingPixels(both, again) == 0);       // deterministic
        def.slot(FootwearRegion::Upper).overrideColor = true;
        def.slot(FootwearRegion::Upper).color = Vec3(0.9f, 0.1f, 0.1f);
        begin(); drawBody(); renderer.draw(pipeline, frame, s);
        const std::vector<uint8_t> red = readPixels();
        CLO3D_CHECK(differingPixels(both, red) > 1000);
        const Vec3 redMean = meanColor(red, both);
        CLO3D_CHECK(redMean.x > redMean.y && redMean.x > redMean.z);
        def = FootwearDefinition::make(FootwearKind::SchoolShoe);
        // A glossy upper reads differently from a rough one (roughness reaches the shader).
        def.slot(FootwearRegion::Upper).roughnessOffset = 0.6f;
        begin(); drawBody(); renderer.draw(pipeline, frame, s);
        CLO3D_CHECK(differingPixels(readPixels(), both) > 200);
        def = FootwearDefinition::make(FootwearKind::SchoolShoe);
        // The avatar outside the footwear is rendered exactly as without it: the skin shader state is not disturbed.
        size_t changedAboveShoe = 0;
        for (int y = kH - 40; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const size_t i = (static_cast<size_t>(y) * kW + x) * 3;
                if (both[i] != bare[i] || both[i + 1] != bare[i + 1] || both[i + 2] != bare[i + 2]) ++changedAboveShoe;
            }
        CLO3D_CHECK(changedAboveShoe == 0);
        // Markers draw when asked.
        std::vector<Vec3> markers = {Vec3(0.0f, 0.05f, 0.25f), Vec3(0.02f, 0.03f, 0.3f)};   // in open space, in front of the feet
        FootwearDrawState mark = s;
        mark.measureMarkers = &markers;
        begin(); drawBody(); renderer.draw(pipeline, frame, mark);
        CLO3D_CHECK(differingPixels(readPixels(), both) > 0);

        // A sock covers the foot in its display mesh, clean region borders included.
        FootwearDefinition sockDef = FootwearDefinition::make(FootwearKind::None, SockStyle::Crew);
        sockDef.sockDesign.stripeCount = 2;
        SockBuild sock = SockGarments::build(SockStyle::Crew, sockDef.sockFit, sockDef.sockDesign, body.renderMesh, body.rig);
        CLO3D_CHECK(sock.ok);
        for (const auto& foot : sock.renderRegions) {
            for (SockRegion rg : {SockRegion::Main, SockRegion::Cuff, SockRegion::Heel, SockRegion::Toe, SockRegion::Stripe}) CLO3D_CHECK(!foot[static_cast<size_t>(rg)].empty());
            for (const auto& region : foot)
                for (const SockRenderRegion::Vertex& v : region.vertices) { CLO3D_CHECK(v.a < sock.sewn.placedMesh.vertices.size() && v.b < sock.sewn.placedMesh.vertices.size()); CLO3D_CHECK(v.t >= 0.0f && v.t <= 1.0f); }
        }
        FootwearDrawState ss;
        ss.definition = &sockDef;
        ss.sock = &sock;
        ss.sockCloth = &sock.sewn.placedMesh;
        begin(); drawBody(); renderer.draw(pipeline, frame, ss);
        const std::vector<uint8_t> socked = readPixels();
        const size_t covered = differingPixels(socked, bare);
        const Vec3 mean = meanColor(socked, bare);
        std::printf("METRIC render sock_covered=%zu mean_rgb=(%.0f %.0f %.0f)\n", covered, mean.x, mean.y, mean.z);
        CLO3D_CHECK(covered > 3000);
        CLO3D_CHECK(mean.x > 120.0f && std::abs(mean.x - mean.z) < 60.0f);   // off-white knit rather than skin tone
        pipeline.shutdown();
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    std::printf("test_footwear_rendering OK\n");
    return 0;
}
