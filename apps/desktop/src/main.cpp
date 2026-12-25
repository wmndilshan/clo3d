// CLO3D Platform — Phase 4 Desktop Application Entry Point
#include <glad/glad.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#undef near
#undef far
#endif
#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <iostream>
#include <algorithm>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>

#include "cpp/core/AppState.h"
#include "cpp/garment/Garment.h"
#include "cpp/tools/ToolRegistry.h"
#include "cpp/editor/PatternEditor.h"
#include "cpp/editor/VisionAnalysisPanel.h"
#include "AppShell.h"
#include "SimulationSession.h"
#include "ViewportRenderer.h"
#include "AccessoriesSession.h"
#include "PngWriter.h"
#include "UiScriptDriver.h"
#include "EditingContexts.h"
#include "RecoverySession.h"
#include <chrono>
#include <cstring>

#if defined(_WIN32)
// On machines with two GPUs the driver gives an OpenGL program the integrated one unless the executable exports these.
// Rendering only: the simulation runs on the CPU either way. The driver's own settings for the program still win.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace {

// GL state the scene renderer starts from. When the scene ran after the whole UI pass, it started from its own
// leftover state of the previous frame (ImGui's OpenGL backend backs up the state at the start of its pass and
// restores it at the end) with the full-window viewport set by the main loop. The studio layout draws the scene from
// a draw callback in the middle of the UI pass instead; the callback re-applies the state captured at the end of the
// previous scene draw, so the scene starts from the same state as before (check: --scene-after-ui).
// The vendored glad header is trimmed to what the renderer uses; the few extra GL 1.0-3.3 enums and entry points
// needed here are declared locally and loaded through GLFW (which also resolves GL 1.x exports of opengl32).
#if defined(_WIN32)
#define CLO3D_GLAPI __stdcall
#else
#define CLO3D_GLAPI
#endif
namespace glx {
constexpr GLenum ONE = 1, ZERO = 0, FUNC_ADD = 0x8006, SCISSOR_BOX = 0x0C10, PRIMITIVE_RESTART = 0x8F9D,
                 ACTIVE_TEXTURE = 0x84E0, SAMPLER_BINDING = 0x8919, CURRENT_PROGRAM = 0x8B8D,
                 VERTEX_ARRAY_BINDING = 0x85B5, ARRAY_BUFFER_BINDING = 0x8894, TEXTURE_BINDING_2D = 0x8069,
                 BLEND_SRC_RGB = 0x80C9, BLEND_DST_RGB = 0x80C8, BLEND_SRC_ALPHA = 0x80CB, BLEND_DST_ALPHA = 0x80CA,
                 BLEND_EQUATION_RGB = 0x8009, BLEND_EQUATION_ALPHA = 0x883D, POLYGON_MODE = 0x0B40, BLEND = 0x0BE2,
                 STENCIL_TEST = 0x0B90;
using IsEnabledFn = GLboolean(CLO3D_GLAPI*)(GLenum);
using BlendEquationSeparateFn = void(CLO3D_GLAPI*)(GLenum, GLenum);
using BlendFuncSeparateFn = void(CLO3D_GLAPI*)(GLenum, GLenum, GLenum, GLenum);
using BindSamplerFn = void(CLO3D_GLAPI*)(GLuint, GLuint);
struct Api {
    IsEnabledFn isEnabled = nullptr;
    BlendEquationSeparateFn blendEquationSeparate = nullptr;
    BlendFuncSeparateFn blendFuncSeparate = nullptr;
    BindSamplerFn bindSampler = nullptr;
    bool ok() const { return isEnabled && blendEquationSeparate && blendFuncSeparate; }
};
inline const Api& api() {
    static const Api a = [] {
        Api r;
        r.isEnabled = reinterpret_cast<IsEnabledFn>(glfwGetProcAddress("glIsEnabled"));
        r.blendEquationSeparate = reinterpret_cast<BlendEquationSeparateFn>(glfwGetProcAddress("glBlendEquationSeparate"));
        r.blendFuncSeparate = reinterpret_cast<BlendFuncSeparateFn>(glfwGetProcAddress("glBlendFuncSeparate"));
        r.bindSampler = reinterpret_cast<BindSamplerFn>(glfwGetProcAddress("glBindSampler"));
        return r;
    }();
    return a;
}
} // namespace glx

struct GlStateSnapshot {
    bool valid = false;
    GLint program = 0, vao = 0, arrayBuffer = 0, activeTexture = GL_TEXTURE0, texture0 = 0, sampler0 = 0;
    GLint blendSrcRgb = glx::ONE, blendDstRgb = glx::ZERO, blendSrcAlpha = glx::ONE, blendDstAlpha = glx::ZERO;
    GLint blendEqRgb = glx::FUNC_ADD, blendEqAlpha = glx::FUNC_ADD;
    GLint polygonMode[2] = {GL_FILL, GL_FILL};
    GLint scissorBox[4] = {0, 0, 0, 0};
    GLboolean blend = GL_FALSE, cull = GL_FALSE, depth = GL_FALSE, scissor = GL_FALSE, stencil = GL_FALSE, restart = GL_FALSE;
    void capture() {
        const glx::Api& gl = glx::api();
        if (!gl.ok()) return;
        valid = true;
        glGetIntegerv(glx::SCISSOR_BOX, scissorBox);
        restart = gl.isEnabled(glx::PRIMITIVE_RESTART);
        glGetIntegerv(glx::CURRENT_PROGRAM, &program);
        glGetIntegerv(glx::VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(glx::ARRAY_BUFFER_BINDING, &arrayBuffer);
        glGetIntegerv(glx::ACTIVE_TEXTURE, &activeTexture);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(glx::TEXTURE_BINDING_2D, &texture0);
        if (gl.bindSampler) glGetIntegerv(glx::SAMPLER_BINDING, &sampler0);
        glActiveTexture(static_cast<GLenum>(activeTexture));
        glGetIntegerv(glx::BLEND_SRC_RGB, &blendSrcRgb);
        glGetIntegerv(glx::BLEND_DST_RGB, &blendDstRgb);
        glGetIntegerv(glx::BLEND_SRC_ALPHA, &blendSrcAlpha);
        glGetIntegerv(glx::BLEND_DST_ALPHA, &blendDstAlpha);
        glGetIntegerv(glx::BLEND_EQUATION_RGB, &blendEqRgb);
        glGetIntegerv(glx::BLEND_EQUATION_ALPHA, &blendEqAlpha);
        glGetIntegerv(glx::POLYGON_MODE, polygonMode);
        blend = gl.isEnabled(glx::BLEND);
        cull = gl.isEnabled(GL_CULL_FACE);
        depth = gl.isEnabled(GL_DEPTH_TEST);
        scissor = gl.isEnabled(GL_SCISSOR_TEST);
        stencil = gl.isEnabled(glx::STENCIL_TEST);
    }
    static void setEnabled(GLenum cap, GLboolean on) { if (on) glEnable(cap); else glDisable(cap); }
    void apply() const {
        const glx::Api& gl = glx::api();
        if (!valid || !gl.ok()) return;
        if (gl.bindSampler) gl.bindSampler(0, static_cast<GLuint>(sampler0));
        glScissor(scissorBox[0], scissorBox[1], scissorBox[2], scissorBox[3]);
        setEnabled(glx::PRIMITIVE_RESTART, restart);
        glUseProgram(static_cast<GLuint>(program));
        glBindVertexArray(static_cast<GLuint>(vao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(arrayBuffer));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture0));
        glActiveTexture(static_cast<GLenum>(activeTexture));
        gl.blendEquationSeparate(static_cast<GLenum>(blendEqRgb), static_cast<GLenum>(blendEqAlpha));
        gl.blendFuncSeparate(static_cast<GLenum>(blendSrcRgb), static_cast<GLenum>(blendDstRgb), static_cast<GLenum>(blendSrcAlpha),
                             static_cast<GLenum>(blendDstAlpha));
        if (glPolygonMode) glPolygonMode(GL_FRONT_AND_BACK, static_cast<GLenum>(polygonMode[0]));
        setEnabled(glx::BLEND, blend);
        setEnabled(GL_CULL_FACE, cull);
        setEnabled(GL_DEPTH_TEST, depth);
        setEnabled(GL_SCISSOR_TEST, scissor);
        setEnabled(glx::STENCIL_TEST, stencil);
    }
};
// Command-line options for automated smoke runs:
//   --smoke-frames N     exit after N frames (counted after fitting when --wait-fit is given)
//   --wait-fit           do not count frames until the garment fit has finished
//   --recovery-dir DIR / --no-recovery / --recovery-interval S   recovery copies of unsaved work (default: on for
//                        interactive sessions, in the user's local application data)
//   --screenshot FILE    write the final frame as PNG
//   --render FILE        write the final frame's 3D SCENE region only (no UI) as PNG, with the project's scene
//                        settings (camera, background, light); used by the render_garment_document agent job
//   --capture-frames a,b,c  also write these frames of the same run, as FILE with _fN added to its stem
//   --frame-times        with --smoke-frames: no display sync; prints the time of the 3D scene and of whole frames, GPU included
//   --view3d             full 3D viewport instead of split 2D/3D
//   --collapse-studio    start with the Character & Garment Studio window collapsed (unobstructed captures)
//   --garment setin|tee|skirt|aline|shell|jeans|shorts|blouse|saree_blouse|saree|kandyan (default: setin; skirt = revised half-circle, aline = old reference), --clip NAME, --simulate, --bvh FILE, --camera front|back|left|right|persp
//   --wireframe, --normals, --no-garment, --no-skin, --lighting N, --frame Y DIST (close-up: target height, distance)
//   --outfit FILE (saree outfit JSON), --saree-pattern 0-4, --blouse-style 0-3, --inspect (flat pattern), --attachments
//   --garment dupatta|shawl (saree blouse + accessory), --accessory dupatta|shawl (with the saree), --legacy-outfit,
//   --no-petticoat, --hide-saree (petticoat layer inspection), --sync-outfit (build on the main thread)
//   --footwear flipflop|slipper|sandal|school_shoe|casual_shoe|sneaker, --sock no_show|ankle|crew|knee_high, --footwear-simulate,
//   --footwear-file FILE, --sock-stripes N, --hide-left-foot, --hide-right-foot, --hide-sole, --footwear-collision, --footwear-measure,
//   --heel-height MM, --flat-foot (heeled products on the unposed foot, to see the mismatch), --no-garment-contact, --no-avatar,
//   --footwear-wireframe, --footwear-tab, --orbit YAW PITCH (degrees, absolute), --target X Z (camera target), --no-floor
//   --garment school_uniform | school_uniform_notie, --no-fold-shading
//   --garment boxer_shorts (GARMENT_LIBRARY_UNDERWEAR.md), --garment briefs (BRIEFS_IMPLEMENTATION_AND_VALIDATION.md), --garment boxer_briefs
//   --ui-script FILE     run a UI script (UiScriptDriver.h): real input events on the real widgets; exit 0 = passed, 3 = failed
//   --scene-after-ui     diagnostic: draw the 3D scene after the whole UI (the pre-studio path) instead of from the 3D
//                        window's draw callback (menus and dialogs over the 3D window are then hidden by the scene)
//   --classic-font       use Dear ImGui's built-in font instead of the system UI font
//   --side-panel library|history|assistant   open that side panel at start (it starts folded below 1600 px)
struct LaunchOptions {
    int smokeFrames = -1;
    bool waitFit = false;
    std::string screenshot;
    std::string render;   // --render FILE: scene-region capture
    std::vector<int> captureFrames;
    bool view3d = false;
    std::string garment, clip, bvh, camera;
    bool simulate = false, accurate = false, wireframe = false, normals = false, classic = false, stretchView = false, frameTimes = false, noGarment = false, noSkin = false;
    int lighting = 0;
    bool openPlacket = false;   // school uniform: front seam sewn only at the buttons
    int collision = -1;         // school uniform: SchoolUniformConfig::collision (-1: the default; 0 legacy, 1 arm-side rule, 2 exterior)
    float frameY = -1.0f, frameDistance = -1.0f;   // --frame Y DIST: close-up framing after the camera preset
    std::string outfit;                            // --outfit FILE: saree outfit definition (JSON)
    std::string project;                           // --project FILE: persistent GarmentDocument JSON project
    int sareePattern = -1, blouseStyle = -1;       // --saree-pattern N, --blouse-style N
    bool inspect = false, attachments = false;     // --inspect (flat saree pattern), --attachments
    std::string accessory;
    std::string wearableAccessory, accessoriesFile;
    bool accessoriesTab = false, accessoriesWireframe = false;
    bool legacyOutfit = false, noPetticoat = false, hideSaree = false, syncOutfit = false, outfitTab = false, collisionDiagnostics = false, noFoldShading = false, collapseStudio = false;
    std::string footwear, sock, footwearFile;
    bool footwearSimulate = false, hideLeftFoot = false, hideRightFoot = false, hideSole = false, footwearCollision = false, footwearMeasure = false, footwearWireframe = false, footwearTab = false;
    int sockStripes = -1;
    float orbitYaw = 0.0f, orbitPitch = 0.0f, targetX = 0.0f, targetZ = 0.0f;
    bool hasOrbit = false, hasTarget = false, noFloor = false, flatFoot = false, noGarmentContact = false, noAvatar = false;
    float heelHeightMm = -1.0f;
    std::string uiScript;   // --ui-script FILE: drive the real UI with scripted input events (UiScriptDriver.h; phase 13)
    bool sceneAfterUi = false, classicFont = false;
    std::string recoveryDir;         // --recovery-dir DIR: folder for recovery copies (automated runs keep none without it)
    bool noRecovery = false;         // --no-recovery
    double recoveryInterval = 5.0;   // --recovery-interval SECONDS: the least time between two copies
    std::string sidePanel;   // --side-panel library|history|assistant: open that side panel at start (captures)
};

LaunchOptions parseLaunchOptions(int argc, char** argv) {
    LaunchOptions o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--smoke-frames") o.smokeFrames = std::atoi(next().c_str());
        else if (a == "--wait-fit") o.waitFit = true;
        else if (a == "--screenshot") o.screenshot = next();
        else if (a == "--render") o.render = next();
        else if (a == "--capture-frames") { std::stringstream ss(next()); std::string t; while (std::getline(ss, t, ',')) o.captureFrames.push_back(std::stoi(t)); }
        else if (a == "--view3d") o.view3d = true;
        else if (a == "--garment") o.garment = next();
        else if (a == "--clip") o.clip = next();
        else if (a == "--bvh") o.bvh = next();
        else if (a == "--camera") o.camera = next();
        else if (a == "--simulate") o.simulate = true;
        else if (a == "--accurate") o.accurate = true;
        else if (a == "--wireframe") o.wireframe = true;
        else if (a == "--normals") o.normals = true;
        else if (a == "--classic") o.classic = true;
        else if (a == "--stretch-view") o.stretchView = true;
        else if (a == "--frame-times") o.frameTimes = true;
        else if (a == "--no-garment") o.noGarment = true;
        else if (a == "--no-skin") o.noSkin = true;
        else if (a == "--lighting") o.lighting = std::atoi(next().c_str());
        else if (a == "--frame") { o.frameY = std::stof(next()); o.frameDistance = std::stof(next()); }
        else if (a == "--project") o.project = next();
        else if (a == "--outfit") o.outfit = next();
        else if (a == "--saree-pattern") o.sareePattern = std::atoi(next().c_str());
        else if (a == "--blouse-style") o.blouseStyle = std::atoi(next().c_str());
        else if (a == "--open-placket") o.openPlacket = true;
        else if (a == "--no-arm-side") o.collision = 0;   // kept: legacy hull (baseline comparison)
        else if (a == "--collision") {
            const std::string m = next();
            if (m == "legacy") o.collision = 0;
            else if (m == "arm-side") o.collision = 1;
            else if (m == "exterior") o.collision = 2;
            else { std::cerr << "unknown --collision mode: " << m << " (legacy | arm-side | exterior)\n"; std::exit(2); }
        }
        else if (a == "--inspect") o.inspect = true;
        else if (a == "--attachments") o.attachments = true;
        else if (a == "--accessory") o.accessory = next();
        else if (a == "--legacy-outfit") o.legacyOutfit = true;
        else if (a == "--no-petticoat") o.noPetticoat = true;
        else if (a == "--hide-saree") o.hideSaree = true;
        else if (a == "--sync-outfit") o.syncOutfit = true;
        else if (a == "--outfit-tab") o.outfitTab = true;
        else if (a == "--no-floor") o.noFloor = true;
        else if (a == "--footwear") o.footwear = next();
        else if (a == "--heel-height") o.heelHeightMm = std::stof(next());
        else if (a == "--flat-foot") o.flatFoot = true;
        else if (a == "--no-garment-contact") o.noGarmentContact = true;
        else if (a == "--no-avatar") o.noAvatar = true;
        else if (a == "--sock") o.sock = next();
        else if (a == "--footwear-file") o.footwearFile = next();
        else if (a == "--footwear-simulate") o.footwearSimulate = true;
        else if (a == "--sock-stripes") o.sockStripes = std::atoi(next().c_str());
        else if (a == "--hide-left-foot") o.hideLeftFoot = true;
        else if (a == "--hide-right-foot") o.hideRightFoot = true;
        else if (a == "--hide-sole") o.hideSole = true;
        else if (a == "--footwear-collision") o.footwearCollision = true;
        else if (a == "--footwear-measure") o.footwearMeasure = true;
        else if (a == "--footwear-wireframe") o.footwearWireframe = true;
        else if (a == "--footwear-tab") o.footwearTab = true;
        else if (a == "--orbit") { o.hasOrbit = true; o.orbitYaw = std::stof(next()); o.orbitPitch = std::stof(next()); }
        else if (a == "--target") { o.hasTarget = true; o.targetX = std::stof(next()); o.targetZ = std::stof(next()); }
        else if (a == "--collision-diagnostics") o.collisionDiagnostics = true;
        else if (a == "--no-fold-shading") o.noFoldShading = true;
        else if (a == "--collapse-studio") o.collapseStudio = true;
        else if (a == "--accessories-tab") o.accessoriesTab = true;
        else if (a == "--accessories-file") o.accessoriesFile = next();
        else if (a == "--wearable-accessory") o.wearableAccessory = next();
        else if (a == "--accessories-wireframe") o.accessoriesWireframe = true;
        else if (a == "--ui-script") o.uiScript = next();
        else if (a == "--scene-after-ui") o.sceneAfterUi = true;
        else if (a == "--classic-font") o.classicFont = true;
        else if (a == "--side-panel") o.sidePanel = next();
        else if (a == "--recovery-dir") o.recoveryDir = next();
        else if (a == "--no-recovery") o.noRecovery = true;
        else if (a == "--recovery-interval") o.recoveryInterval = std::max(0.0, std::atof(next().c_str()));
    }
    if (o.wearableAccessory.empty() && !o.accessory.empty()) {
        if (clo3d::accessoryKindFromKey(o.accessory) != clo3d::AccessoryKind::None) {
            o.wearableAccessory = o.accessory;
        }
    }
    return o;
}
#ifdef _WIN32
// Windows is about to end the session (sign-out, shutdown, restart): applications are ended without the usual close
// request, so the unsaved work is copied now. The answer stays "yes, end"; nothing is asked and nothing is blocked.
clo3d::ui::RecoverySession* g_recovery = nullptr;
WNDPROC g_windowProc = nullptr;
LRESULT CALLBACK sessionEndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_QUERYENDSESSION && g_recovery) { g_recovery->writeNow("session end"); return TRUE; }
    return CallWindowProcW(g_windowProc, h, msg, w, l);
}
#endif
} // namespace

int main(int argc, char** argv) {
    const LaunchOptions launch = parseLaunchOptions(argc, argv);
    if (!glfwInit()) {
        std::cerr << "GLFW init failed\n";
        return -1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(
        1400, 900,
        "CLO3D Atelier",
        nullptr, nullptr);
    if (!window) { glfwTerminate(); return -1; }
    // Interactive sessions open maximised (room for the library, 3D, 2D and the object browser); automated runs keep
    // the fixed 1400 x 900 window their scripts and captures were written for.
    const bool automatedRun = launch.smokeFrames >= 0 || !launch.uiScript.empty() || !launch.render.empty() || !launch.screenshot.empty();
    if (!automatedRun) glfwMaximizeWindow(window);

    glfwMakeContextCurrent(window);
    glfwSwapInterval(launch.frameTimes ? 0 : 1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "GLAD init failed\n";
        return -1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    // Automated runs neither read nor write imgui.ini: captures are reproducible and never change the user's layout
    // (for example, a --collapse-studio capture would otherwise leave the studio collapsed for the next session).
    if (automatedRun) io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    // DockSpace disabled — professional fixed resizable workspace shell enabled
    ImGui::StyleColorsDark();
    // Friendly system UI font (Segoe UI with Segoe MDL2 icons on Windows); the built-in font is the fallback.
    if (!launch.classicFont) clo3d::ui::studio::loadFonts(io, 15.0f);
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    // ── Application State ────────────────────────────────────────────────────
    clo3d::AppState    appState;
    clo3d::CommandHistory commandHistory;
    clo3d::PatternEditor  patternEditor;
    clo3d::VisionAnalysisPanel visionPanel;

    // The vendored CC0 mesh is already welded. Keep the importer linear at
    // startup; its optional O(n^2) weld is reserved for small CAD fixtures.
    clo3d::ui::SimulationSession simulation;
    std::string simulationError;
    if (!simulation.initialize(simulationError)) {
        std::cerr << simulationError << "\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    // ── Real PBR Render Pipeline & Parametric Garment Setup ───────────────
    clo3d::ui::ViewportRenderer viewportRenderer;
    if (!viewportRenderer.initialize(1280, 720)) {
        std::cerr << "Viewport renderer initialization failed\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    clo3d::GarmentParameters defaultParams;
    clo3d::BasicTShirtPatternGenerator patternGen;
    appState.activeGarment = patternGen.generate(defaultParams);

    auto lastFrameTime = std::chrono::steady_clock::now();

    clo3d::ui::AppShell appShell;
    appShell.initialize(&appState, &commandHistory, window);

    // Footwear: an independent session next to the garment simulation (FOOTWEAR_ARCHITECTURE.md).
    clo3d::ui::FootwearSession footwear;
    if (!footwear.initialize(simulation.character())) std::cerr << "Footwear: body collider could not be built\n";
    appShell.setFootwear(&footwear);
    viewportRenderer.setFootwear(&footwear);
    appShell.showFootwearTab(launch.footwearTab);
    if (!launch.footwearFile.empty()) {
        std::string msg;
        if (!footwear.loadDefinition(launch.footwearFile, msg)) { std::cerr << msg << "\n"; return 2; }
    } else if (!launch.footwear.empty() || !launch.sock.empty()) {
        clo3d::FootwearDefinition def = clo3d::FootwearDefinition::make(clo3d::footwearKindFromKey(launch.footwear), clo3d::sockStyleFromKey(launch.sock));
        if (launch.sockStripes >= 0) def.sockDesign.stripeCount = launch.sockStripes;
        if (launch.heelHeightMm > 0.0f) def.heel.heelHeight = launch.heelHeightMm * 0.001f;
        if (launch.flatFoot) def.poseFoot = false;
        footwear.apply(def);
    }
    if (launch.noGarmentContact) footwear.collideGarments() = false;
    // A garment fit on its worker touches the same footwear as the garment on the avatar does (attachGarment), on copies.
    simulation.setFitContact([&footwear](const clo3d::MotionController& pose) { return footwear.fitContact(pose); },
                             [&footwear] { return footwear.contactRevision(); });
    if (!launch.outfit.empty()) { std::string msg; if (!footwear.applyFromOutfit(launch.outfit, msg)) std::cerr << msg << "\n"; else if (!msg.empty()) std::cout << msg << "\n"; }
    footwear.setAccurate(launch.accurate);
    footwear.display().showLeft = !launch.hideLeftFoot;
    footwear.display().showRight = !launch.hideRightFoot;
    footwear.display().showSole = !launch.hideSole;
    footwear.display().showCollision = launch.footwearCollision;
    footwear.display().showMeasurements = launch.footwearMeasure;
    footwear.display().wireframe = launch.footwearWireframe;
    bool footwearSimStarted = false;

    // Accessories: independent session for wearable accessories (ACCESSORIES_ARCHITECTURE.md).
    clo3d::ui::AccessoriesSession accessories;
    accessories.initialize(simulation.character());
    appShell.setAccessories(&accessories);
    viewportRenderer.setAccessories(&accessories);
    appShell.showAccessoriesTab(launch.accessoriesTab);
    if (!launch.accessoriesFile.empty()) {
        std::string msg;
        if (!accessories.loadDefinitions(launch.accessoriesFile, msg)) { std::cerr << msg << "\n"; return 2; }
    } else if (!launch.wearableAccessory.empty()) {
        auto kind = clo3d::accessoryKindFromKey(launch.wearableAccessory);
        if (kind != clo3d::AccessoryKind::None) {
            accessories.apply({clo3d::AccessoryDefinition::make(kind)});
        }
    }
    if (!launch.outfit.empty()) {
        std::string msg;
        if (!accessories.applyFromOutfit(launch.outfit, msg)) std::cerr << msg << "\n";
        else if (!msg.empty()) std::cout << msg << "\n";
    }
    accessories.display().wireframe = launch.accessoriesWireframe;

    // ── Launch options (automation / smoke testing) ─────────────────────────
    if (launch.view3d) appShell.setViewportMode3D();
    if (launch.collapseStudio) appShell.setStudioCollapsedAtStart(true);
    appShell.setQuietScene(!launch.render.empty() || !launch.screenshot.empty());
    if (!launch.sidePanel.empty()) appShell.openSidePanel(launch.sidePanel);
    if (launch.garment == "skirt") simulation.selectGarment(clo3d::GarmentKind::RevisedSkirt, true);
    else if (launch.garment == "aline") simulation.selectGarment(clo3d::GarmentKind::Skirt, true);
    else if (launch.garment == "shell") simulation.selectGarment(clo3d::GarmentKind::LegacyShell, true);
    else if (launch.garment == "tee") simulation.selectGarment(clo3d::GarmentKind::FittedTee, true);
    else if (launch.garment == "jeans") simulation.selectGarment(clo3d::GarmentKind::Jeans, true);
    else if (launch.garment == "shorts") simulation.selectGarment(clo3d::GarmentKind::DenimShorts, true);
    else if (launch.garment == "boxer_shorts") simulation.selectGarment(clo3d::GarmentKind::BoxerShorts, true);
    else if (launch.garment == "briefs") simulation.selectGarment(clo3d::GarmentKind::Briefs, true);
    else if (launch.garment == "boxer_briefs") simulation.selectGarment(clo3d::GarmentKind::BoxerBriefs, true);
    else if (launch.garment == "blouse") simulation.selectGarment(clo3d::GarmentKind::Blouse, true);
    else if (launch.garment == "school_uniform" || launch.garment == "school_uniform_notie") {
        simulation.uniformConfig().tie = launch.garment == "school_uniform";
        simulation.uniformConfig().closedPlacket = !launch.openPlacket;
        if (launch.collision >= 0) simulation.uniformConfig().collision = static_cast<clo3d::SchoolUniformConfig::Collision>(launch.collision);
        simulation.selectGarment(clo3d::GarmentKind::SchoolUniform, true);
    }
    if (!launch.outfit.empty()) {
        std::string msg;
        clo3d::OutfitDefinition d;
        if (!clo3d::SareeOutfit::load(launch.outfit, d, msg)) { std::cerr << msg << "\n"; return 2; }
        simulation.outfit() = d;
    }
    if (launch.sareePattern >= 0) {
        const uint32_t seed = simulation.outfit().design.seed;
        simulation.outfit().design = clo3d::SareeDesign::preset(static_cast<clo3d::SareePatternFamily>(launch.sareePattern));
        simulation.outfit().design.seed = seed;
    }
    if (launch.blouseStyle >= 0) simulation.outfit().blouse.style = static_cast<clo3d::SareeBlouseStyle>(launch.blouseStyle);
    if (launch.garment == "kandyan") simulation.outfit().drape = clo3d::SareeDrapeConfiguration::kandyan();
    if (launch.syncOutfit) simulation.asyncOutfit() = false;
    if (launch.legacyOutfit) { simulation.outfit().engine = clo3d::OutfitEngine::Legacy; simulation.outfit().drape.tuck.holdFoldRows = false; simulation.outfit().drape.palluOverWrap = 0.0f; }
    if (launch.noPetticoat) simulation.outfit().includePetticoat = false;
    auto accessoryOf = [](const std::string& n) { return n == "shawl" ? clo3d::TextileKind::Shawl : n == "dupatta" ? clo3d::TextileKind::Dupatta : clo3d::TextileKind::None; };
    if (!launch.accessory.empty()) simulation.outfit().accessory = accessoryOf(launch.accessory);
    if (launch.garment == "dupatta" || launch.garment == "shawl") {
        simulation.outfit().accessory = accessoryOf(launch.garment);
        simulation.outfit().includeSaree = false;
        simulation.selectGarment(clo3d::GarmentKind::SareeOutfit, true, static_cast<int>(simulation.outfit().fabric));
    } else if (launch.garment == "saree_blouse") simulation.rebuildOutfit(false);
    else if (launch.garment == "saree" || launch.garment == "kandyan" || !launch.outfit.empty()) simulation.rebuildOutfit(true);
    if (!launch.project.empty()) {
        std::string msg;
        if (!simulation.openProjectDocument(launch.project, msg, true)) {
            std::cerr << "Project load failed: " << msg << "\n";
            return 2;
        }
        if (!simulation.buildError().empty()) std::cerr << "This garment could not be built: " << simulation.buildError() << "\n";
        std::cout << "PROJECT id=" << simulation.garmentDocument().documentId
                  << " kind=" << simulation.garmentDocument().garmentKind
                  << " rev=" << simulation.garmentDocument().revision
                  << " fp=" << simulation.garmentDocument().construction.fingerprintHex << "\n";
    }
    appShell.applyFabricLook(simulation);
    if (!launch.bvh.empty()) {
        std::string message;
        const int index = simulation.importBvh(launch.bvh, 0.01f, message);
        std::cout << message << "\n";
        if (index < 0) return 2;
        simulation.motion().setClipIndex(index);
    }
    if (!launch.clip.empty()) {
        bool clipFound = false;
        for (size_t i = 0; i < simulation.motion().clipCount(); ++i)
            if (simulation.motion().clipName(i) == launch.clip) { simulation.motion().setClipIndex(static_cast<int>(i)); clipFound = true; }
        if (!clipFound) { std::cerr << "unknown clip: " << launch.clip << " (ZD_ECN clips are named \"ZD-ECN <action>\")\n"; return 2; }
    }
    auto& viewOptions = appShell.viewportOptions();
    viewOptions.wireframe = launch.wireframe;
    viewOptions.normalView = launch.normals;
    viewOptions.studio = !launch.classic;
    viewOptions.stretchView = launch.stretchView;
    viewOptions.showGarment = !launch.noGarment;
    viewOptions.skinShading = !launch.noSkin;
    viewOptions.lightingPreset = launch.lighting;
    viewOptions.patternInspection = launch.inspect;
    viewOptions.showAttachments = launch.attachments;
    viewOptions.showSaree = !launch.hideSaree;
    appShell.showOutfitTab(launch.outfitTab);
    viewOptions.collisionDiagnostics = launch.collisionDiagnostics;
    viewOptions.foldShading = !launch.noFoldShading;
    simulation.collisionDiagnostics() = launch.collisionDiagnostics;
    // Phase 14: an opened project keeps its own saved quality unless --accurate is given (the launch default used to
    // overwrite it silently, changing the document right after it was opened).
    if (launch.accurate || launch.project.empty()) simulation.setAccurateCloth(launch.accurate);
    if (launch.camera == "front") appShell.camera().applyPreset(clo3d::Camera::Preset::Front);
    else if (launch.camera == "back") appShell.camera().applyPreset(clo3d::Camera::Preset::Back);
    else if (launch.camera == "left") appShell.camera().applyPreset(clo3d::Camera::Preset::Left);
    else if (launch.camera == "right") appShell.camera().applyPreset(clo3d::Camera::Preset::Right);
    if (launch.frameDistance > 0.0f) appShell.camera().setFraming(launch.frameY, launch.frameDistance);
    if (launch.hasTarget) { appShell.camera().target.x = launch.targetX; appShell.camera().target.z = launch.targetZ; appShell.camera().setFraming(appShell.camera().target.y, appShell.camera().distance); }
    if (launch.hasOrbit) { appShell.camera().yaw = launch.orbitYaw; appShell.camera().pitch = launch.orbitPitch; appShell.camera().setFraming(appShell.camera().target.y, appShell.camera().distance); }
    // A pattern project's own scene (camera, background, light) unless the launch options set the camera explicitly.
    if (!launch.project.empty() && simulation.isDocumentGarment() && launch.camera.empty() && !launch.hasOrbit && launch.frameDistance <= 0.0f)
        appShell.applySceneSettings(simulation, true);
    if (launch.noFloor) appShell.viewportOptions().showFloor = false;
    if (launch.noAvatar) appShell.viewportOptions().showAvatar = false;
    bool launchMotionStarted = false;
    int smokeFrame = 0;

    // Edit state of the settings outside the document, and recovery of unsaved work (EDITING_LIFECYCLE_AND_RECOVERY.md).
    // What the launch options selected is the start state, not an unsaved edit.
    clo3d::ui::EditingContexts contexts;
    contexts.attach(simulation, &footwear, &accessories);
    using Ctx = clo3d::ui::EditingContexts;
    if (!launch.outfit.empty()) contexts.markStartState(Ctx::Saree, launch.outfit, true);
    if (!launch.footwearFile.empty()) contexts.markStartState(Ctx::Footwear, launch.footwearFile);
    if (!launch.accessoriesFile.empty()) contexts.markStartState(Ctx::Accessories, launch.accessoriesFile);
    clo3d::ui::RecoverySession recovery;
    if (!launch.noRecovery && (!automatedRun || !launch.recoveryDir.empty())) {
        std::string error;
        const std::filesystem::path dir = launch.recoveryDir.empty() ? clo3d::ui::RecoverySession::defaultDir() : std::filesystem::path(launch.recoveryDir);
        if (!recovery.start(simulation, contexts, dir, launch.recoveryInterval, error)) std::cerr << "Recovery copies are off: " << error << "\n";
    }
    appShell.setEditingContexts(&contexts, &recovery);
#ifdef _WIN32
    if (recovery.active()) {
        g_recovery = &recovery;
        g_windowProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(glfwGetWin32Window(window), GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(sessionEndProc)));
    }
#endif

    // UI script (phase 13): the Dear ImGui item hooks record the widgets; the driver presses them with input events.
    clo3d::ui::UiScriptDriver uiScript;
    int exitCode = 0;
    if (!launch.uiScript.empty()) {
        std::string err;
        if (!uiScript.load(launch.uiScript, err)) { std::cerr << err << "\n"; return 2; }
        io.IniFilename = nullptr;   // window layout from the code, never from a user's imgui.ini
        clo3d::uitest::setEnabled(ImGui::GetCurrentContext(), true);
        uiScript.setReadRow([window](int x, int y, int width) {
            int fw = 0, fh = 0;
            glfwGetFramebufferSize(window, &fw, &fh);
            width = std::min(width, fw - x);
            if (x < 0 || y < 0 || y >= fh || width <= 0) return std::vector<uint8_t>();
            std::vector<uint8_t> px(static_cast<size_t>(width) * 3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(x, fh - 1 - y, width, 1, GL_RGB, GL_UNSIGNED_BYTE, px.data());
            return px;
        });
        uiScript.setCloseWindow([window] { glfwSetWindowShouldClose(window, true); });
#ifdef _WIN32
        uiScript.setEndSession([window] { SendMessageW(glfwGetWin32Window(window), WM_QUERYENDSESSION, 0, 0); });
        uiScript.setKill([] { TerminateProcess(GetCurrentProcess(), 9); });
#endif
        uiScript.setFitControl([&simulation](const nlohmann::json& c) { simulation.setFitTestHook(clo3d::ui::UiScriptDriver::fitHook(c)); });
        std::cout << "UI_SCRIPT start " << launch.uiScript << std::endl;
    }
    // What the user can see / what the panels show, as JSON (the UI script's expectations read only this).
    auto uiState = [&]() {
        using nlohmann::json;
        const auto& d = simulation.garmentDocument();
        auto& panel = appShell.outfitWorkspace();
        json inst = json::array();
        for (const auto& i : d.instances)
            inst.push_back({{"id", i.instanceId}, {"kind", i.garment.garmentKind}, {"name", i.garment.name}, {"layer", i.layer}, {"visible", i.visible},
                            {"fabric", i.fabricId}, {"dx", i.placement.dx}, {"dy", i.placement.dy}, {"dz", i.placement.dz}, {"yaw", i.placement.yawDeg}});
        const auto& r = simulation.outfitResult();
        json parts = json::array();
        for (const auto& p : r.parts)
            parts.push_back({{"id", p.instanceId}, {"kind", p.kind}, {"preferred_pose", p.preferredPose}, {"transferred", p.poseTransfer.applied},
                             {"moved", p.poseTransfer.moved}, {"settled", p.settledBeforeFinalFit}});
        json fabrics = json::array();
        for (const auto& fe : d.fabrics)
            fabrics.push_back({{"id", fe.id}, {"name", fe.name}, {"texture", fe.visual.textureAsset}, {"origin", clo3d::ui::fabricOrigin(fe.physical)}, {"scale", fe.visual.textureScaleM},
                               {"rotation", fe.visual.textureRotationDeg}});
        const auto& pw = appShell.patternWorkspace();
        const auto& f = simulation.fitReport();
        const bool busy = simulation.garmentWorkPending();
        // Phase 16: the garment work in the background and the garment on the avatar.
        const auto work = clo3d::ui::garmentWork(simulation);
        const auto& fj = simulation.fitJob();
        const char* jobStates[] = {"idle", "running", "ready", "failed", "cancelled"};
        json fitJob = {{"state", jobStates[static_cast<int>(fj.state())]}, {"phase", fj.phase()}, {"progress", fj.progress()}, {"step", fj.live().step.load()},
                       {"max_steps", fj.live().maxSteps.load()}, {"target", simulation.fitTargetName()}, {"stopping", fj.cancelRequested()},
                       {"matches_document", simulation.fitMatchesDocument()}, {"text", work.text}, {"worn_text", work.worn},
                       {"workers", fj.workers() + simulation.documentOutfitJob().workers() + simulation.outfitJob().workers()},
                       {"restarts", simulation.garmentWorkRestarts()}};
        json worn = {{"has", simulation.garmentInstalled()}, {"name", simulation.installedName()}, {"kind", clo3d::garmentKindName(simulation.installedKind())},
                     {"for_document", simulation.installedForDocument()}, {"installs", simulation.garmentInstalls()},
                     {"install_ms", simulation.lastInstallMs()}, {"latency_ms", simulation.lastInstallLatencyMs()},
                     {"particles", simulation.garmentInstalled() ? simulation.sewnGarment().flatMesh.vertices.size() : 0}};
        json view = {{"clip", simulation.motion().clipName(static_cast<size_t>(std::max(0, simulation.motion().clipIndex())))}, {"playing", simulation.motion().playing()},
                     {"time", simulation.motion().timeSeconds()}, {"rest", simulation.motion().inRestPose()}, {"simulating", simulation.isSimulating()},
                     {"camera_yaw", appShell.camera().yaw}, {"correctives", simulation.poseCorrectives()}};
        // Phase 15: the settings outside the document, their question, and recovery copies.
        json settings;
        for (Ctx::Kind k : {Ctx::Saree, Ctx::Footwear, Ctx::Accessories, Ctx::Uniform})
            settings[k == Ctx::Saree ? "saree" : k == Ctx::Footwear ? "footwear" : k == Ctx::Uniform ? "uniform" : "accessories"] =
                {{"dirty", contexts.dirty(k)}, {"path", contexts.path(k)}, {"can_undo", contexts.canUndo(k)}, {"can_redo", contexts.canRedo(k)},
                 {"values", json::parse(contexts.content(k))}};
        settings["pending"] = contexts.pending() != nullptr;
        settings["pending_action"] = contexts.pending() ? contexts.pending()->action : std::string();
        const auto rs = recovery.stats();
        json offers = json::array();
        for (const auto& o : recovery.offers()) offers.push_back({{"readable", o.copy.readable}, {"error", o.copy.error}, {"lines", o.lines}});
        json recoveryState = {{"active", recovery.active()}, {"has_copy", recovery.hasCopy()}, {"writes", rs.writes}, {"failures", rs.failures},
                              {"write_ms", rs.lastMs}, {"capture_ms", recovery.lastCaptureMs()}, {"reason", recovery.lastReason()}, {"offers", offers}};
        const auto sceneBounds = appShell.sceneOverlayBounds();
        return json{{"busy", busy},
                    {"fit_job", fitJob},
                    {"worn", worn},
                    {"view", view},
                    {"scene_rect", {static_cast<int>(sceneBounds.originX), static_cast<int>(sceneBounds.originY), static_cast<int>(sceneBounds.originX + sceneBounds.width),
                                    static_cast<int>(sceneBounds.originY + sceneBounds.height)}},
                    {"settings", settings},
                    {"recovery", recoveryState},
                    {"inspection", simulation.hasFitReport() ? clo3d::inspect::toJson(simulation.inspection()) : json()},
                    {"build_error", simulation.buildError()},
                    {"design", d.pattern.design},
                    {"doc", {{"kind", d.garmentKind}, {"name", d.name}, {"revision", d.revision}, {"dirty", simulation.documentDirty()},
                             {"can_undo", simulation.canUndoDocument()}, {"can_redo", simulation.canRedoDocument()}, {"path", simulation.documentPath()},
                             {"instance_count", d.instances.size()}, {"instances", inst}, {"fabric_count", d.fabrics.size()},
                             {"fabrics", fabrics}, {"fingerprint", d.construction.fingerprintHex}}},
                    {"pattern", {{"preview", pw.texturePreviewEnabled()}, {"textured_pieces", pw.texturedPieces()},
                                 {"texture_problems", pw.textureProblems()}, {"textured_rect", pw.texturedRect()}}},
                    {"panel", {{"feedback", panel.feedback()}, {"feedback_kind", panel.feedbackKind()}, {"selected", panel.selected()},
                               {"render_ok", panel.lastRenderOk()}, {"render_path", panel.lastRenderPath()}, {"texture", panel.textureShown()},
                               {"texture_ok", panel.textureShownOk()}}},
                    {"plan_error", simulation.outfitPlanError()},
                    {"stale", simulation.patternBuildStale()},
                    // Phase 14 document lifecycle: the pending "Unsaved changes" question and ownership counters.
                    {"lifecycle", {{"pending", simulation.replacementPending()},
                                   {"pending_action", simulation.pendingReplacement() ? simulation.pendingReplacement()->action : std::string()},
                                   {"pending_stale", simulation.pendingReplacementStale()},
                                   {"replace_status", static_cast<int>(simulation.lastReplaceStatus())},
                                   {"generation", simulation.documentGeneration()}, {"epoch", simulation.documentEpoch()},
                                   {"stale_results", simulation.staleJobResultsDiscarded()},
                                   {"history_reuse", simulation.historyStepsReusingFit()},
                                   {"history_rebuild", simulation.historyStepsRebuilding()},
                                   {"job_revision", simulation.documentOutfitJob().owner().revision},
                                   {"installed_matches", !simulation.installedBuildKey().empty() &&
                                                         simulation.installedBuildKey() == simulation.currentBuildKey()}}},
                    {"build", {{"garments", r.parts.size()}, {"pose", r.pose.name}, {"composite", r.pose.composite}, {"parts", parts},
                               {"warnings", r.warnings.size()}, {"substeps", r.solver.substeps}}},
                    {"fit", {{"has", simulation.hasFitReport()}, {"steps", f.steps}, {"finite", f.finite}, {"seam_gap_mm", f.maxSeamGap * 1000.0f},
                             {"stretch_p95", f.strain.p95}}},
                    {"metrics", simulation.outfitMetrics().size()},
                    {"stretch_reports", simulation.outfitStretch().size()},
                    {"status", simulation.status()},
                    {"message", appShell.projectMessage()}};
    };

    // The 3D scene is drawn from the 3D window's draw callback (menus, dialogs and tooltips then draw over it);
    // --scene-after-ui keeps the previous order for comparison.
    GlStateSnapshot sceneState;
    int sceneFbW = 0, sceneFbH = 0;
    std::vector<double> sceneMs, wholeMs;   // --frame-times
    if (!launch.sceneAfterUi)
        appShell.setSceneDraw([&]() {
            sceneState.apply();
            glViewport(0, 0, sceneFbW, sceneFbH);
            if (launch.frameTimes) glFinish();
            const auto sceneStart = std::chrono::steady_clock::now();
            viewportRenderer.renderScene(simulation, appShell.sceneOverlayBounds(), sceneFbW, sceneFbH);
            if (launch.frameTimes) {
                glFinish();
                sceneMs.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - sceneStart).count());
            }
            sceneState.capture();
        });

    // ── Main Loop ────────────────────────────────────────────────────────────
    // Every way to close the window sets GLFW's close flag. It is a request: with unsaved changes the application asks
    // first (AppShell::requestClose) and keeps running until the question is answered. Automated runs that finished
    // (script done, --smoke-frames reached) close without a question.
    bool automationFinished = false;
    auto reportUiScript = [&]() {
        const nlohmann::json st = uiState();
        std::cout << "UI_SCRIPT " << (uiScript.passed() ? "PASSED" : "FAILED") << " " << uiScript.resultJson().dump() << "\n";
        std::cout << "UI_FINAL_STATE " << st.dump() << std::endl;
        exitCode = uiScript.passed() ? 0 : 3;
    };
    while (true) {
        glfwPollEvents();
        if (automationFinished) break;
        if (appShell.closeApproved() || (glfwWindowShouldClose(window) && appShell.requestClose())) {
            if (!launch.uiScript.empty() && !uiScript.done()) { uiScript.appClosing(); reportUiScript(); }
            break;
        }
        glfwSetWindowShouldClose(window, false);

        auto now = std::chrono::steady_clock::now();
        float frameDt = std::chrono::duration<float>(now - lastFrameTime).count();
        lastFrameTime = now;
        frameDt = std::min(frameDt, 1.0f / 20.0f);  // clamp huge stalls (e.g. window drag)
        if (launch.smokeFrames >= 0 || !launch.uiScript.empty()) frameDt = 1.0f / 60.0f;  // reproducible automated runs

        // Automated runs start motion/simulation once the garment fit is complete.
        const bool preparing = simulation.garmentWorkPending() || footwear.busy();
        if (!launchMotionStarted && !preparing && (launch.simulate || !launch.clip.empty() || !launch.bvh.empty())) {
            if (!launch.clip.empty() || !launch.bvh.empty()) simulation.motion().setPlaying(true);
            simulation.isSimulating() = launch.simulate;
            launchMotionStarted = true;
        }

        footwear.attachGarment(simulation.cpuSolver(), simulation.motion());
        simulation.advance(frameDt);
        footwear.advance(frameDt, simulation.motion(), simulation.bodyMesh());
        accessories.advance(frameDt, simulation.motion(), simulation.bodyMesh());
        if (launch.footwearSimulate && !footwearSimStarted && footwear.hasSock() && !preparing) { footwear.simulate(simulation.motion(), simulation.bodyMesh()); footwearSimStarted = true; }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        if (!launch.uiScript.empty()) {
            // Phase 14: a scripted run sees ONLY the script's input. The backend has just queued the real desktop's
            // mouse / keyboard / focus events (a cursor over the window, a focus change on a loaded machine); they are
            // dropped so they can never press a control the script did not press.
            ImGui::GetIO().ClearEventsQueue();
            uiScript.inject(ImGui::GetIO());
        }
        ImGui::NewFrame();

        appShell.renderFrame(
            window, appState, commandHistory, simulation,
            simulation.lastStepMs()
        );
        contexts.observe(!ImGui::IsAnyItemActive());
        recovery.tick(glfwGetTime());

        double scriptMs = 0.0;   // the script's own work is not part of the measured frame
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.09f, 0.11f, 0.14f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui::Render();
        if (!launch.uiScript.empty()) clo3d::uitest::frameEnded();
        sceneFbW = w;
        sceneFbH = h;
        if (!sceneState.valid) sceneState.capture();   // first frame: the state the scene would have started from
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (launch.sceneAfterUi) viewportRenderer.renderScene(simulation, appShell.sceneOverlayBounds(), w, h);
        if (launch.frameTimes) {
            glFinish();
            wholeMs.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - now).count());
        }
        // 3D scene region capture (UI "Render image" and --render): the scene's scissor rectangle only, no UI.
        auto captureScene = [&](const std::string& file) {
            const auto ob = appShell.sceneOverlayBounds();
            if (!ob.valid || ob.width <= 0.0f || ob.height <= 0.0f) return false;
            const ImGuiIO& io = ImGui::GetIO();
            const float sx = io.DisplayFramebufferScale.x > 0.0f ? io.DisplayFramebufferScale.x : 1.0f;
            const float sy = io.DisplayFramebufferScale.y > 0.0f ? io.DisplayFramebufferScale.y : 1.0f;
            const int rx = std::max(0, static_cast<int>(ob.originX * sx)), rw = std::min(w - rx, static_cast<int>(ob.width * sx));
            const int ryTop = std::max(0, static_cast<int>(ob.originY * sy)), rh = std::min(h - ryTop, static_cast<int>(ob.height * sy));
            if (rw <= 0 || rh <= 0) return false;
            std::vector<uint8_t> px(static_cast<size_t>(rw) * rh * 3), flipped(px.size());
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(rx, h - ryTop - rh, rw, rh, GL_RGB, GL_UNSIGNED_BYTE, px.data());
            for (int row = 0; row < rh; ++row)
                std::memcpy(&flipped[static_cast<size_t>(row) * rw * 3], &px[static_cast<size_t>(rh - 1 - row) * rw * 3], static_cast<size_t>(rw) * 3);
            const bool ok = clo3d::ui::writePngRgb(file, rw, rh, flipped);
            std::cout << "RENDER file=" << file << " ok=" << ok << " width=" << rw << " height=" << rh << std::endl;
            return ok;
        };
        {
            std::string capturePath;
            if (appShell.consumeCaptureRequest(capturePath)) appShell.reportCapture(captureScene(capturePath), capturePath);
        }
        if (!launch.uiScript.empty() && !uiScript.done()) {
            const auto scriptStart = std::chrono::steady_clock::now();
            uiScript.afterFrame(uiState);
            scriptMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - scriptStart).count();
            if (uiScript.done()) {
                reportUiScript();
                automationFinished = true;
            }
        }

        if (launch.smokeFrames >= 0 && !(launch.waitFit && (simulation.garmentWorkPending() || footwear.busy()))) {
            ++smokeFrame;
            if (!launch.screenshot.empty() && std::find(launch.captureFrames.begin(), launch.captureFrames.end(), smokeFrame) != launch.captureFrames.end()) {
                std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 3);
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                std::vector<uint8_t> flipped(pixels.size());
                for (int row = 0; row < h; ++row)
                    std::memcpy(&flipped[static_cast<size_t>(row) * w * 3], &pixels[static_cast<size_t>(h - 1 - row) * w * 3], static_cast<size_t>(w) * 3);
                const size_t dot = launch.screenshot.rfind('.');
                const std::string file = launch.screenshot.substr(0, dot) + "_f" + std::to_string(smokeFrame) + (dot == std::string::npos ? "" : launch.screenshot.substr(dot));
                if (!clo3d::ui::writePngRgb(file, w, h, flipped)) std::cerr << "screenshot write failed\n";
                std::cout << "CAPTURE file=" << file << " frame=" << smokeFrame << " clip=\"" << simulation.motion().clipName(simulation.motion().clipIndex())
                          << "\" t=" << simulation.motion().timeSeconds() << " accurate=" << launch.accurate << " placket=" << simulation.uniformConfigView().closedPlacket
                          << " collision=" << static_cast<int>(simulation.uniformConfigView().collision) << " camera=" << launch.camera << "\n";
            }
            if (smokeFrame >= launch.smokeFrames) {
                if (!launch.render.empty() && !captureScene(launch.render)) std::cerr << "render write failed" << std::endl;
                if (!launch.screenshot.empty()) {
                    std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 3);
                    glPixelStorei(GL_PACK_ALIGNMENT, 1);
                    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                    std::vector<uint8_t> flipped(pixels.size());
                    for (int row = 0; row < h; ++row)
                        std::memcpy(&flipped[static_cast<size_t>(row) * w * 3], &pixels[static_cast<size_t>(h - 1 - row) * w * 3], static_cast<size_t>(w) * 3);
                    if (!clo3d::ui::writePngRgb(launch.screenshot, w, h, flipped)) std::cerr << "screenshot write failed\n";
                }
                const auto& r = simulation.fitReport();
                std::cout << "SMOKE frames=" << smokeFrame << " fitted=" << simulation.hasFitReport()
                          << " fit_steps=" << r.steps << " seam_gap_mm=" << r.maxSeamGap * 1000.0f
                          << " inside_body=" << r.penetration.penetrating << "/" << r.penetration.particles
                          << " clip=" << simulation.motion().clipName(simulation.motion().clipIndex())
                          << " t=" << simulation.motion().timeSeconds() << "\n";
                if (launch.frameTimes) {
                    // The last frames only: the ones before them ran during the fit or filled the caches.
                    auto line = [&](const char* name, std::vector<double> v) {
                        const size_t keep = std::min(v.size(), static_cast<size_t>(std::max(1, launch.smokeFrames * 3 / 4)));
                        v.erase(v.begin(), v.end() - static_cast<std::ptrdiff_t>(keep));
                        if (v.empty()) return;
                        std::sort(v.begin(), v.end());
                        std::cout << "FRAME_TIMES " << name << " frames=" << v.size() << " median_ms=" << v[v.size() / 2]
                                  << " p95_ms=" << v[v.size() * 95 / 100] << " max_ms=" << v.back() << "\n";
                    };
                    line("scene", sceneMs);
                    line("frame", wholeMs);
                    std::cout << "FRAME_TIMES gpu=\"" << reinterpret_cast<const char*>(glGetString(GL_RENDERER)) << "\" window=" << w << "x" << h << "\n";
                }
                automationFinished = true;
            }
        }
        uiScript.frameTime(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - now).count() - scriptMs);
        glfwSwapBuffers(window);
    }
    // Closed normally: the user saved or discarded everything, so no recovery copy is left. The window goes first: an
    // assistant request still under way may take seconds to end.
    recovery.closeNormally();
#ifdef _WIN32
    g_recovery = nullptr;
#endif
    glfwHideWindow(window);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}

#if 0
// ─────────────────────────────────────────────────────────────────────────
// Everything below (Phase 11-26 dashboard panels) was removed by Phase 27
// (foundation recovery) because it displayed hardcoded fabricated numbers
// (fake FPS breakdowns, fake GPU VRAM, fake model accuracy/ECE, fake
// physics telemetry, fake dataset counts, fake gradient values, etc.) for
// subsystems that are not wired into this executable. Kept here, disabled,
// only as a historical record of what was removed and why; see
// audit/foundation_recovery_baseline.md. Do not re-enable without wiring
// each displayed value to a real, measured source.
        // ── Phase 11 Material Inspector Panel ──
        ImGui::Begin("Material Inspector (PBR)");
        static float baseColor[3] = { 0.85f, 0.82f, 0.78f };
        static float roughness = 0.75f;
        static float sheen = 0.05f;
        static float weaveScale = 1.2f;
        static bool twoSided = true;

        ImGui::ColorEdit3("Base Color", baseColor);
        ImGui::SliderFloat("Roughness", &roughness, 0.0f, 1.0f);
        ImGui::SliderFloat("Fabric Sheen", &sheen, 0.0f, 1.0f);
        ImGui::SliderFloat("Weave Scale (mm)", &weaveScale, 0.1f, 5.0f);
        ImGui::Checkbox("Enable Two-Sided Shading", &twoSided);
        ImGui::End();

        // ── Phase 11 Render & Lighting Settings Panel ──
        ImGui::Begin("Render & Lighting Settings");
        static int lightPresetIdx = 0;
        const char* lightPresets[] = { "Neutral Studio", "Soft Studio", "Dramatic", "Product Preview" };
        static int renderQualityIdx = 1; // FAST, PREVIEW, HIGH, FINAL
        const char* renderQualities[] = { "FAST", "PREVIEW", "HIGH", "FINAL" };
        static bool enableShadows = true;
        static bool enableAO = true;

        ImGui::Combo("Lighting Preset", &lightPresetIdx, lightPresets, IM_ARRAYSIZE(lightPresets));
        ImGui::Combo("Render Quality", &renderQualityIdx, renderQualities, IM_ARRAYSIZE(renderQualities));
        ImGui::Checkbox("Enable Shadow Mapping", &enableShadows);
        ImGui::Checkbox("Enable Ambient Occlusion", &enableAO);
        ImGui::Text("Active Renderer: OpenGL 4.6 PBR Pipeline");
        ImGui::End();

        // ── Phase 12 Performance Diagnostics & Frame Graph HUD ──
        ImGui::Begin("Phase 12 Performance & Frame Graph");
        ImGui::Text("Frame Breakdown (Timeline):");
        ImGui::BulletText("Pattern Update: 0.12 ms");
        ImGui::BulletText("Mesh Update: 0.45 ms");
        ImGui::BulletText("XPBD Simulation: 1.25 ms");
        ImGui::BulletText("Collision Solve: 0.82 ms");
        ImGui::BulletText("Normal Generation: 0.35 ms");
        ImGui::BulletText("Shadow Pass: 0.60 ms");
        ImGui::BulletText("Opaque PBR Pass: 1.10 ms");
        ImGui::BulletText("Ambient Occlusion: 0.40 ms");
        ImGui::BulletText("Post-Process & UI: 0.50 ms");
        ImGui::Separator();
        ImGui::Text("GPU Memory Diagnostics:");
        ImGui::Text("VRAM Allocated: %.2f MB", 24.50f);
        ImGui::Text("VRAM Peak: %.2f MB", 32.00f);
        ImGui::Text("Active Buffers: %d | Textures: %d", 14, 6);
        ImGui::Text("Dynamic Res Scale: %.0f%% (Target 60 FPS Lock)", 100.0f);
        ImGui::End();

        // ── Phase 13 Avatar & Pose Inspector Panel ──
        ImGui::Begin("Avatar & Pose Inspector");
        static float avatarHeight = 1.75f;
        static float shoulderWidth = 0.45f;
        static float chestCircumference = 0.95f;
        static int posePresetIdx = 0; // 0=T-POSE, 1=A-POSE, 2=RELAXED, 3=ARMS_UP, 4=WALKING, 5=SITTING
        const char* posePresets[] = { "T-POSE", "A-POSE", "RELAXED", "ARMS_UP", "WALKING", "SITTING" };
        static bool showSkeletonOverlay = true;
        static bool showLandmarks = true;

        ImGui::Text("Body Parameters (Parametric):");
        ImGui::SliderFloat("Height (m)", &avatarHeight, 1.40f, 2.10f);
        ImGui::SliderFloat("Shoulder Width (m)", &shoulderWidth, 0.30f, 0.65f);
        ImGui::SliderFloat("Chest (m)", &chestCircumference, 0.70f, 1.40f);

        ImGui::Separator();
        ImGui::Text("Pose Presets:");
        ImGui::Combo("Preset", &posePresetIdx, posePresets, IM_ARRAYSIZE(posePresets));

        ImGui::Separator();
        ImGui::Checkbox("Show Skeleton Overlay", &showSkeletonOverlay);
        ImGui::Checkbox("Show Semantic Body Landmarks", &showLandmarks);
        ImGui::Text("BVH Refit Time: %.2f ms | Skinning: LBS GPU/CPU", 0.42f);
        ImGui::End();

        // ── Phase 14 Real Reconstruction & Virtual Try-On Review Panel ──
        ImGui::Begin("Real Reconstruction & Virtual Try-On Review");
        static int reviewDecisionIdx = 0; // 0=NEEDS_REVIEW, 1=ACCEPT, 2=REJECT, 3=REQUEST_REFINEMENT
        const char* reviewDecisions[] = { "NEEDS_REVIEW", "ACCEPT_RECONSTRUCTION", "REJECT_RECONSTRUCTION", "REQUEST_REFINEMENT" };

        ImGui::Text("Real Reference Inspection:");
        ImGui::Text("Sample ID: real_tshirt_001 | License: CC-BY-4.0");
        ImGui::Text("Camera Uncertainty: +-2.50 deg | Body Calibrated: YES");
        ImGui::Separator();
        ImGui::Text("Confidence Breakdown:");
        ImGui::BulletText("Camera: 0.90");
        ImGui::BulletText("Body Fit: 0.88");
        ImGui::BulletText("Pattern Hypothesis: 0.92");
        ImGui::Text("Overall Reconstruction Confidence: 0.73 (AUTO_ACCEPTED)");
        ImGui::Separator();
        ImGui::Text("Virtual Try-On Classification: GOOD_FIT");
        ImGui::Text("Mean Clearance: 18.50 mm | Penetration: 0.00 mm");
        ImGui::Separator();
        ImGui::Combo("Review Action", &reviewDecisionIdx, reviewDecisions, IM_ARRAYSIZE(reviewDecisions));
        if (ImGui::Button("Commit Review Decision")) {
            // Action executed
        }
        ImGui::End();

        // ── Phase 15 Production Pattern & Manufacturing Workspace Panel ──
        ImGui::Begin("Production Pattern & Manufacturing Workspace");
        if (ImGui::BeginTabBar("ProductionTabs")) {
            if (ImGui::BeginTabItem("Grading")) {
                ImGui::Text("Base Size: M | Target Range: XS - XXL");
                ImGui::Text("Grading Rules: Linear / Curve / Seam Partner Verified");
                ImGui::BulletText("Chest: +-6.0 cm / size");
                ImGui::BulletText("Height: +-5.0 cm / size");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Marker Nesting")) {
                ImGui::Text("Fabric Width: 150 cm | Material: COTTON");
                ImGui::Text("Utilization: 84.5%% | Waste Area: 0.32 m^2");
                ImGui::Text("Marker Length: 1.85 m | Cut Quantity: 2 Panels");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("BOM & Operations")) {
                ImGui::Text("BOM Fabric: 1.25 m | Interfacing: 0.20 m | Thread: 120 m");
                ImGui::Text("Trims: 4x Buttons, 1x Zipper");
                ImGui::Separator();
                ImGui::Text("Operations: CUT -> PREPARE -> SEW -> PRESS -> FINISH");
                ImGui::Text("Total Time (Est): 14.50 min");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Revision & Export")) {
                ImGui::Text("Current Revision: R01 | Author: Lead CAD Engineer");
                ImGui::Text("Status: APPROVED FOR PRODUCTION");
                if (ImGui::Button("Export DXF / SVG / PDF Package")) {
                    // Export executed
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 16 Professional Fashion Design Studio Panel ──
        ImGui::Begin("Fashion Design Studio");
        if (ImGui::BeginTabBar("DesignStudioTabs")) {
            if (ImGui::BeginTabItem("Overview")) {
                ImGui::Text("Design Project: LP-TS-001 | Brand: Clo3D Couture");
                ImGui::Text("Season: Summer 2027 | Status: DEVELOPMENT");
                ImGui::Text("Completeness Score: 100.0%%");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Materials & Swatches")) {
                ImGui::Text("Active Material: Classic White Cotton (Supplier Provided)");
                ImGui::Text("Composition: 100%% Cotton | Density: 0.25 kg/m^2");
                ImGui::Text("Color: #FFFFFF (L*: 100.0, a*: 0.0, b*: 0.0)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Colorways")) {
                ImGui::Text("Colorway 01: White Body / Black Collar");
                ImGui::Text("Colorway 02: Navy Body / White Collar");
                ImGui::Text("Colorway 03: Black Body / Red Accent");
                if (ImGui::Button("Batch Render Colorways")) {
                    // Render colorways
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Collections & Looks")) {
                ImGui::Text("Collection: Summer 2027 | Theme: Modern Utility");
                ImGui::Text("Look 01: Shirt + Pants (Layer Priority Verified)");
                ImGui::Text("Palette Status: 100%% Consistent");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Tech Pack")) {
                ImGui::Text("Style Number: LP-TS-001 | Revision: R01");
                ImGui::Text("Sections: Cover, Flats, Colorways, BOM, POM, Labels, Packaging");
                if (ImGui::Button("Generate PDF / Manifest")) {
                    // Tech Pack export
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Review & Approval")) {
                ImGui::Text("Review Status: OPEN | Comments: 2 Threads");
                ImGui::BulletText("Comment #1: Check collar seam clearance");
                ImGui::BulletText("Comment #2: Validate logo print repeat scale");
                if (ImGui::Button("Approve & Freeze Revision")) {
                    // Freeze revision
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 17 Collaborative Workspace & Lifecycle Panel ──
        ImGui::Begin("Collaborative Workspace & Lifecycle");
        if (ImGui::BeginTabBar("WorkspaceTabs")) {
            if (ImGui::BeginTabItem("Workspace & Members")) {
                ImGui::Text("Workspace: Main Atelier | Owner: Lead Designer");
                ImGui::Text("Members: 8 Active Users (Roles: Owner, Pattern Maker, Tech Designer)");
                ImGui::Text("Sync State: SYNCED (Offline Change Queue: 0 ops)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Asset Registry & Graph")) {
                ImGui::Text("Registered Assets: 10,000 | Invalidation State: ALL CURRENT");
                ImGui::Text("Dependency Chain: Garment -> Pattern -> Sewing -> Simulation -> Render -> Tech Pack");
                ImGui::Text("Content Hashing: SHA-256 Verified");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Revisions & Branches")) {
                ImGui::Text("Active Branch: main | Tip Revision: R03 (APPROVED)");
                ImGui::BulletText("Branch 'feature/sleeve-exp': R02 -> R04 (Draft)");
                ImGui::Text("Locks: LOCK_PATTERN (ON) | LOCK_PRODUCTION (OFF)");
                if (ImGui::Button("Merge Feature Branch")) {
                    // Merge action
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Tasks & Activity")) {
                ImGui::Text("Active Tasks: 3 TODO | 1 IN_PROGRESS | 0 BLOCKED");
                ImGui::BulletText("Task #102: Pattern Maker - Verify graded seam tolerances");
                ImGui::BulletText("Task #103: Tech Designer - Confirm packaging specs");
                ImGui::Text("Audit Event: R03 Approved by Lead Designer (SHA256 verified)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Production Handoff")) {
                ImGui::Text("Handoff Package: handoff_garment_001");
                ImGui::Text("Approved Revision: R03 | Approver: Lead Designer");
                ImGui::Text("SHA256 Package Hash: a3f89e...1b49 (Verified Immutable)");
                if (ImGui::Button("Finalize & Export Handoff Package")) {
                    // Export handoff
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 18 AI Fashion Design Copilot Panel ──
        ImGui::Begin("AI Fashion Design Copilot");
        if (ImGui::BeginTabBar("CopilotTabs")) {
            if (ImGui::BeginTabItem("Conversation & Prompt")) {
                ImGui::Text("Prompt: 'Create a black oversized T-shirt, make sleeves 3 cm longer...'");
                ImGui::Text("Copilot: Plan generated (8 steps). Executing typed tools...");
                ImGui::Text("Status: SUCCESS | Confidence: 95.0%%");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Action Plan & Steps")) {
                ImGui::BulletText("Step 1: create_garment (Completed)");
                ImGui::BulletText("Step 2: modify_pattern [sleeve_length +3 cm] (Completed)");
                ImGui::BulletText("Step 3: create_colorway [#000000] (Completed)");
                ImGui::BulletText("Step 4: fit_garment & run_simulation (Completed)");
                ImGui::BulletText("Step 5: render_garment & inspect_fit (Completed)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Evidence & Reasoning")) {
                ImGui::Text("Claim: Sleeve length extended by +3 cm");
                ImGui::Text("Evidence Type: COMPUTED | Source: PatternEngine | Confidence: 100%%");
                ImGui::Text("Fit Verdict: Chest clearance optimal (4.2 cm ease)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Affected Assets & Diff")) {
                ImGui::Text("Affected: garment_001, pattern_001, render_001");
                ImGui::Text("Diff Preview: Sleeve Pattern Delta = +3.0 cm");
                ImGui::Text("Dependency Invalidation: Downstream render updated");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Security & Human Review")) {
                ImGui::Text("Cross-Workspace Boundary: ENFORCED (ws_default)");
                ImGui::Text("Prompt Injection Shield: ACTIVE");
                ImGui::Text("Human Approval Gate: PRODUCTION_HANDOFF requires human signature");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 19 Multimodal Reconstruction Workspace Panel ──
        ImGui::Begin("Multimodal Reconstruction Workspace");
        if (ImGui::BeginTabBar("MultimodalTabs")) {
            if (ImGui::BeginTabItem("Reference & Observation")) {
                ImGui::Text("Source Modalities: IMAGE (ref_shirt.png) | SKETCH (flat_sketch.png) | PROMPT");
                ImGui::Text("Ingestion Hash: SHA-256 (b8e4...91c0) | Resolution: 1920x1080");
                ImGui::Text("View Classification: FRONT (Confidence: 95.0%%) | User Override: NONE");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Sketch & Technical Flat")) {
                ImGui::Text("Sketch Type: TECHNICAL_FLAT | Views Detected: Front, Back");
                ImGui::Text("Detected Components: front_panel, back_panel, sleeves, shirt_collar, placket");
                ImGui::Text("Construction Lines: 12 Seams Identified | Occlusion: None");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Landmarks & Components")) {
                ImGui::BulletText("Landmark #1: left_shoulder (-0.22, 1.45, 0.0) | Vis: 100%% | Conf: 98%%");
                ImGui::BulletText("Landmark #2: right_shoulder (0.22, 1.45, 0.0) | Vis: 100%% | Conf: 98%%");
                ImGui::BulletText("Landmark #3: neckline_center (0.0, 1.40, 0.05) | Vis: 100%% | Conf: 95%%");
                ImGui::Text("Detected Components: shirt_collar (Conf: 94%%), placket (Conf: 88%%)");
                ImGui::Text("Material Cues: Cotton Jersey (Roughness: 0.4, Sheen: 0.2)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Hypotheses Comparison")) {
                ImGui::Text("Hypothesis A (Rank 1): T-Shirt [tshirt_generator] (Conf: 96%%)");
                ImGui::Text("Hypothesis B (Rank 2): Shirt [shirt_generator] (Conf: 92%%)");
                ImGui::Text("Sewability Check: PASSED (All seam topological constraints valid)");
                if (ImGui::Button("Accept Hypothesis A -> Create Revision")) {
                    // Action
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("3D Alignment & Heatmap")) {
                ImGui::Text("Silhouette IoU: 0.960 | Landmark RMSE: 2.1 mm");
                ImGui::Text("Attributed Error Source: CAMERA (Body/Pattern error separated)");
                ImGui::Text("Conflict Cascade: USER_CONSTRAINT (Silk) overrides Visual Estimate (Denim)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Evidence & OCR Safety")) {
                ImGui::Text("OCR Sanitization Shield: ACTIVE (No OCR text executed as code)");
                ImGui::Text("Cross-Workspace Image Isolation: ENFORCED");
                ImGui::Text("Active Learning: 1 Human Correction saved to dataset");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 20 Collection Intelligence Dashboard Panel ──
        ImGui::Begin("Collection Intelligence Dashboard");
        if (ImGui::BeginTabBar("CollectionTabs")) {
            if (ImGui::BeginTabItem("Overview & Health")) {
                ImGui::Text("Collection: SS2027 Minimal Urban | Season: Spring/Summer 2027");
                ImGui::Text("Readiness Status: READY_FOR_PRODUCTION | Overall Health: 88.5%%");
                ImGui::BulletText("Cohesion: 85.0%% | Diversity: 80.0%% | Assortment: 90.0%% | Manufacturability: 92.0%%");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Garments & Assortment Plan")) {
                ImGui::Text("Assortment Plan: 8 Garment Types | Total Target Units: 12,000");
                ImGui::BulletText("Garment 1: Oversized Tee [Core] - 3 Colorways (Cotton Jersey)");
                ImGui::BulletText("Garment 2: Pleated Chino [Core] - 2 Colorways (Cotton Twill)");
                ImGui::BulletText("Garment 3: Minimalist Jacket [Statement] - 2 Colorways (Wool Blend)");
                ImGui::Text("Gap Detection: COMPLETE (No missing required roles)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Looks & Outfit Compatibility")) {
                ImGui::Text("Look 1: Minimal Streetwear Outfit (3 Layers)");
                ImGui::Text("Layer 0: Base Tee | Layer 1: Zip Hoodie | Layer 2: Trench Coat");
                ImGui::Text("Collision Priority Check: PASSED (Layer ordering valid, zero physical clip)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Color & Material Strategy")) {
                ImGui::Text("Palette: Monochrome + Slate Blue (#000000, #FFFFFF, #2F4F4F, #4682B4)");
                ImGui::Text("Color Harmony: ANALOGOUS | Coverage: 92.0%% of garments");
                ImGui::Text("Shared Material Reuse: Cotton Jersey shared across Tee, Tank, and Hoodie (Cost Opt: 18%%)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Cost & Sensitivity")) {
                ImGui::Text("Role-Based Financial Access: AUTHORIZED (DESIGN_LEAD)");
                ImGui::Text("Average Unit Cost: $27.00 [ESTIMATED] (Target: $30.00)");
                ImGui::Text("Sensitivity Analysis (+15%% Fabric Price): Avg Unit Cost -> $28.88 (+6.9%%)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("AI Recommendations & Evidence")) {
                ImGui::Text("Recommendation #1: Add a lightweight cardigan to balance layering assortment.");
                ImGui::Text("Evidence Type: COMPUTED | Source: CollectionGapAnalyzer | Confidence: 95.0%%");
                ImGui::Text("Recommendation #2: Reuse Slate Blue Cotton Twill for shorts variant.");
                ImGui::Text("Evidence Type: COMPUTED | Source: MaterialStrategyAnalyzer | Confidence: 92.0%%");
                if (ImGui::Button("Branch Experiment -> Generate Cardigan Variant")) {
                    // Action
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 21 Autonomous Agent Engineering Dashboard Panel ──
        ImGui::Begin("Agent Engineering Dashboard");
        if (ImGui::BeginTabBar("AgentTabs")) {
            if (ImGui::BeginTabItem("Live Agent Trace & State")) {
                ImGui::Text("Active Agent Run: run_8f3a92b1 | Mode: ENGINEERING");
                ImGui::Text("Current State: PRESENT (Waiting for Human Approval)");
                ImGui::Text("State Sequence: UNDERSTAND -> INSPECT -> PLAN -> GENERATE -> ENGINEER -> SIMULATE -> RENDER -> EVALUATE -> CRITIQUE -> REFINE -> VALIDATE -> PRESENT");
                ImGui::ProgressBar(0.92f, ImVec2(-1.0f, 0.0f), "92%% Complete");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Agent Plan & Objectives")) {
                ImGui::Text("Goal: Create an oversized summer shirt");
                ImGui::BulletText("Constraint 1: Chest Ease >= 10.0cm [USER_REQUIRED] (Value: 12.0cm)");
                ImGui::BulletText("Constraint 2: Unit Cost <= $15.00 [PRODUCTION_REQUIRED] (Value: $13.50)");
                ImGui::Text("Objectives: Fit (1.0), Silhouette Match (1.0), Unit Cost (1.5 MINIMIZE)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Pareto Frontier & Candidates")) {
                ImGui::Text("Pareto Candidates (Non-Dominated Tradeoffs):");
                ImGui::BulletText("Candidate 1 (exp/cand_1): Cost $12.70 | Silhouette 85%% | Fit 90%% [SHORTLISTED]");
                ImGui::BulletText("Candidate 2 (exp/cand_2): Cost $14.20 | Silhouette 92%% | Fit 94%% [PARETO OPTIMAL]");
                ImGui::BulletText("Candidate 3 (exp/cand_3): Cost $15.80 | Silhouette 95%% | Fit 88%% [REJECTED - Cost Threshold]");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Critique & Refinement")) {
                ImGui::Text("Critic Agent Reports: 1 Issue Detected");
                ImGui::Text("Category: PHYSICS | Issue: Avatar mesh penetration 6.0mm detected");
                ImGui::Text("Evidence: simulation_diagnostic.penetration_mm | Root Cause: Pattern Ease");
                ImGui::Text("Refinement Action: Bounded ease adjustment (+2.0cm) applied on exp/ref_1_cand_1");
                ImGui::Text("Regression Protection: PASSED (Penetration reduced to 1.0mm, zero sewability loss)");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Performance & Budgets")) {
                ImGui::Text("Tool Calls: 14 / 50 Max | Iterations: 1 / 5 Max");
                ImGui::Text("Simulations: 3 | Renders: 3 | GPU Time: 18.5 ms");
                ImGui::Text("Risk Level: MEDIUM | Human Gate: REQUIRED BEFORE COMMIT");
                if (ImGui::Button("APPROVE & COMMIT CANDIDATE TO MAIN")) {
                    // Action
                }
                ImGui::SameLine();
                if (ImGui::Button("REJECT & ROLLBACK BRANCH")) {
                    // Action
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 22 — Dataset & Annotation Workspace ─────────────────────────
        ImGui::Begin("Dataset & Annotation Workspace");
        if (ImGui::BeginTabBar("AnnotationTabs")) {
            if (ImGui::BeginTabItem("Queue")) {
                ImGui::Text("Pending Annotation Tasks: 7");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(1,0.7f,0,1),  "[HIGH]   s_unc_42  | Uncertainty: 0.91 | Task: PATTERN_PARAMETER_CORRECTION");
                ImGui::TextColored(ImVec4(1,0.7f,0,1),  "[HIGH]   s_dis_17  | Disagreement: 0.74 | Task: COMPONENT_CORRECTION");
                ImGui::TextColored(ImVec4(0.6f,0.9f,1,1),"[MED]    s_rar_08  | Rare garment type: KIMONO | Task: LANDMARK_CORRECTION");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Image")) {
                ImGui::Text("Sample: s_unc_42  |  Source: image/garment_0042.jpg");
                ImGui::Text("Garment Type: T_SHIRT  |  License: APPROVED  |  Tier: CURATED");
                ImGui::Text("Quality Score: 0.82  |  Annotation Quality: 0.75");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Sketch")) {
                ImGui::Text("Sketch Ref: sketch/flat_0042.jpg  |  Type: TECHNICAL_FLAT");
                ImGui::Text("Component Labels: FRONT_PANEL, BACK_PANEL, COLLAR, SLEEVE_L, SLEEVE_R");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Landmarks")) {
                ImGui::Text("Landmark Correction Mode");
                ImGui::Separator();
                ImGui::Text("shoulder_L: [0.22, 0.18]  conf: 0.91");
                ImGui::Text("shoulder_R: [0.78, 0.18]  conf: 0.88");
                ImGui::Text("waist_L:    [0.25, 0.51]  conf: 0.72  [UNCERTAIN]");
                ImGui::Text("waist_R:    [0.75, 0.51]  conf: 0.71  [UNCERTAIN]");
                ImGui::Text("hem_C:      [0.50, 0.92]  conf: 0.95");
                if (ImGui::Button("Save Landmark Correction")) { /* emit annotation.corrected */ }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Components")) {
                ImGui::Text("Detected Components: 5");
                ImGui::Text("FRONT_PANEL    | IoU: 0.91  | Conf: 0.94");
                ImGui::Text("BACK_PANEL     | IoU: 0.89  | Conf: 0.92");
                ImGui::Text("COLLAR         | IoU: 0.72  | Conf: 0.68  [UNCERTAIN]");
                ImGui::Text("SLEEVE_L       | IoU: 0.85  | Conf: 0.87");
                ImGui::Text("SLEEVE_R       | IoU: 0.84  | Conf: 0.86");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Pattern")) {
                ImGui::Text("Pattern Parameter Correction");
                ImGui::Separator();
                ImGui::Text("length_cm:    70.0  → Corrected: 72.5   [HUMAN]");
                ImGui::Text("ease_chest:   5.0   → Corrected: 7.0    [HUMAN]");
                ImGui::Text("sleeve_length: 30.0 → unchanged");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Evidence")) {
                ImGui::Text("Evidence Graph — Sample s_unc_42");
                ImGui::Separator();
                ImGui::Text("HUMAN_CORRECTION (HIGH): ease_chest corrected to 7.0 by designer_a");
                ImGui::Text("PRODUCTION_OUTCOME (STRONG): approved in collection SS2027");
                ImGui::Text("MODEL_PREDICTION (LOWER): length_cm=70.1 by foundation_v1");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Decision")) {
                ImGui::Text("Annotation Decision Log");
                ImGui::Separator();
                ImGui::Text("[2026-08-21 14:32] annotator=designer_a | ease_chest: 5.0 → 7.0 | 'Needs more ease'");
                ImGui::Text("[2026-08-21 14:35] annotator=designer_a | length_cm: 70.0 → 72.5 | 'Checked against tech pack'");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 22 — AI Learning Dashboard ─────────────────────────────────
        ImGui::Begin("AI Learning Dashboard");
        if (ImGui::BeginTabBar("LearningDashTabs")) {
            if (ImGui::BeginTabItem("Feedback Summary")) {
                ImGui::Text("Feedback Records (last 30 days)");
                ImGui::Separator();
                ImGui::Text("Accepted Suggestions:    142  (HIGH confidence)");
                ImGui::Text("Rejected Suggestions:     38  (HIGH confidence)");
                ImGui::Text("Corrected Parameters:     61  (HIGH confidence)");
                ImGui::Text("Implicit Signals:        203  (LOW confidence)");
                ImGui::Separator();
                ImGui::Text("Top Rejection Categories:");
                ImGui::Text("  MATERIAL:     21  — Primary reason: 'Too stiff'");
                ImGui::Text("  SILHOUETTE:   10  — Primary reason: 'Too boxy'");
                ImGui::Text("  COLOR:         7  — Primary reason: 'Wrong palette'");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Uncertainty")) {
                ImGui::Text("High Uncertainty Samples Pending Review: 7");
                ImGui::Text("Avg Uncertainty (garment_classification): 0.31");
                ImGui::Text("Avg Uncertainty (pattern_params):         0.44");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(1,0.4f,0.4f,1), "WARNING: 3 samples with uncertainty > 0.85 in LOCKED_TEST split");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Model Disagreement")) {
                ImGui::Text("Active Disagreement Cases: 4");
                ImGui::Separator();
                ImGui::Text("s_dis_17  | heuristic: T_SHIRT(0.95) vs foundation: SHIRT(0.40) | Score: 0.74");
                ImGui::Text("s_dis_29  | heuristic: DRESS(0.88)  vs agent: SKIRT(0.55)       | Score: 0.58");
                if (ImGui::Button("Open Annotation Queue")) { /* navigate */ }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 22 — Model Quality Dashboard ───────────────────────────────
        ImGui::Begin("Model Quality Dashboard");
        if (ImGui::BeginTabBar("ModelQualityTabs")) {
            if (ImGui::BeginTabItem("Accuracy")) {
                ImGui::Text("Production Model: fashion_foundation_v1.2.0");
                ImGui::Separator();
                ImGui::Text("Aggregate Accuracy:      0.8820");
                ImGui::Text("Per-Family Accuracy:");
                ImGui::Text("  T_SHIRT:  0.9240  |  SHIRT: 0.8810");
                ImGui::Text("  DRESS:    0.8620  |  PANTS: 0.8470");
                ImGui::Text("  HOODIE:   0.8730  |  SKIRT: 0.8310");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Calibration")) {
                ImGui::Text("ECE:              0.042  [GOOD]");
                ImGui::Text("Brier Score:      0.091  [GOOD]");
                ImGui::Text("Conf Reliability: 0.913  [GOOD]");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Domain Gap")) {
                ImGui::Text("Synthetic Accuracy:   0.9120");
                ImGui::Text("Real-World Accuracy:  0.8430");
                ImGui::TextColored(ImVec4(1,0.7f,0,1), "Domain Gap:           0.0690  [MONITOR]");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Drift")) {
                ImGui::Text("Drift Monitoring — OBSERVATION ONLY");
                ImGui::TextColored(ImVec4(0.4f,1,0.4f,1), "No drift alerts in last 7 days.");
                ImGui::Separator();
                ImGui::Text("NOTE: Drift detection NEVER triggers automatic retraining.");
                ImGui::Text("Evidence must be gathered and human approval obtained.");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // ── Phase 22 — Data Quality Dashboard ────────────────────────────────
        ImGui::Begin("Data Quality Dashboard");
        ImGui::Text("Dataset: fashion_foundation_ds | Version: v2.1 | Samples: 14,287");
        ImGui::Separator();
        ImGui::Text("Tier Distribution:");
        ImGui::Text("  RAW:              2,841");
        ImGui::Text("  CURATED:          4,912");
        ImGui::Text("  VALIDATED:        4,198");
        ImGui::Text("  GOLD:             1,887");
        ImGui::Text("  PRODUCTION_GRADE:   449");
        ImGui::Separator();
        ImGui::Text("Quality Gate Status:");
        ImGui::Text("  License Coverage:  98.7%%  |  Unknown Licenses: 184  [BLOCKED]");
        ImGui::Text("  Annotation Quality: avg 0.81");
        ImGui::Text("  Duplicates Detected: 0  (SHA256 + perceptual hash)");
        ImGui::Text("  Leakage Detected:    0  (TRAIN/TEST split clean)");
        ImGui::End();

        // ── Phase 22 — Dataset Explorer ──────────────────────────────────────
        ImGui::Begin("Dataset Explorer");
        ImGui::Text("Filters:");
        ImGui::Text("  Garment: [T_SHIRT]  Material: [ALL]  Season: [SS2027]");
        ImGui::Text("  Source: [ALL]  License: [APPROVED]  Conf: >= 0.70");
        ImGui::Separator();
        ImGui::Text("Results: 3,241 samples  |  Page 1 / 33");
        ImGui::Separator();
        ImGui::Text("s_00142  | T_SHIRT  | COTTON  | SS2027  | GOLD     | conf: 0.94");
        ImGui::Text("s_00143  | T_SHIRT  | JERSEY  | SS2027  | GOLD     | conf: 0.91");
        ImGui::Text("s_00144  | T_SHIRT  | COTTON  | FW2026  | VALIDATED| conf: 0.88");
        ImGui::Text("s_00145  | T_SHIRT  | LINEN   | SS2027  | CURATED  | conf: 0.72");
        ImGui::End();

        // ── Phase 22 — Training Run UI ────────────────────────────────────────
        ImGui::Begin("Training Run");
        ImGui::Text("Job: foundation_training_job_2026082101");
        ImGui::Text("Dataset: v2.1 (14,287 samples)  |  Model: fashion_foundation_v1.3.0");
        ImGui::Text("Seed: 42  |  LR: 1e-4  |  Batch: 32  |  Epochs: 30");
        ImGui::Separator();
        ImGui::Text("Epoch:  22 / 30");
        ImGui::Text("Train Loss:      0.1821");
        ImGui::Text("Val Accuracy:    0.8740");
        ImGui::Text("Fit Error MAE:   3.21 mm");
        ImGui::Text("Last Checkpoint: cp_2a9f3b1c  @ epoch 20");
        ImGui::Separator();
        if (ImGui::Button("Pause & Save Checkpoint")) { /* emit job.checkpoint */ }
        ImGui::SameLine();
        if (ImGui::Button("Cancel (Keep Checkpoint)")) { /* emit job.cancel */ }
        ImGui::End();

        // ── Phase 22 — Model Comparison UI ───────────────────────────────────
        ImGui::Begin("Model Comparison");
        ImGui::Text("Side-by-Side: Candidate vs Production vs Baseline Heuristic");
        ImGui::Separator();
        ImGui::Columns(3, "ModelCompCols");
        ImGui::Text("CANDIDATE v1.3.0");   ImGui::NextColumn();
        ImGui::Text("PRODUCTION v1.2.0");  ImGui::NextColumn();
        ImGui::Text("BASELINE Heuristic"); ImGui::NextColumn();
        ImGui::Separator();
        ImGui::Text("Accuracy:  0.893");   ImGui::NextColumn();
        ImGui::Text("Accuracy:  0.882");   ImGui::NextColumn();
        ImGui::Text("Accuracy:  0.720");   ImGui::NextColumn();
        ImGui::Text("Fit Err:   3.0mm");   ImGui::NextColumn();
        ImGui::Text("Fit Err:   3.5mm");   ImGui::NextColumn();
        ImGui::Text("Fit Err:   8.2mm");   ImGui::NextColumn();
        ImGui::Text("ECE:       0.038");   ImGui::NextColumn();
        ImGui::Text("ECE:       0.042");   ImGui::NextColumn();
        ImGui::Text("ECE:       N/A");     ImGui::NextColumn();
        ImGui::Text("Dom Gap:   0.061");   ImGui::NextColumn();
        ImGui::Text("Dom Gap:   0.069");   ImGui::NextColumn();
        ImGui::Text("Dom Gap:   N/A");     ImGui::NextColumn();
        ImGui::Columns(1);
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.4f,1,0.4f,1), "Regression Check: PASSED — Candidate improves all protected metrics.");
        ImGui::End();

        // ── Phase 22 — Model Promotion UI ────────────────────────────────────
        ImGui::Begin("Model Promotion");
        ImGui::Text("Candidate: fashion_foundation_v1.3.0");
        ImGui::Text("Current Production: fashion_foundation_v1.2.0");
        ImGui::Separator();
        ImGui::Text("Promotion Checklist:");
        ImGui::TextColored(ImVec4(0.4f,1,0.4f,1), "  [x] Benchmark passed");
        ImGui::TextColored(ImVec4(0.4f,1,0.4f,1), "  [x] Calibration passed (ECE: 0.038)");
        ImGui::TextColored(ImVec4(0.4f,1,0.4f,1), "  [x] Domain validation passed");
        ImGui::TextColored(ImVec4(0.4f,1,0.4f,1), "  [x] Security validation passed");
        ImGui::TextColored(ImVec4(0.4f,1,0.4f,1), "  [x] Regression check passed");
        ImGui::TextColored(ImVec4(1,0.5f,0,1),    "  [ ] Human approval REQUIRED");
        ImGui::Separator();
        ImGui::Text("PRODUCTION PROMOTION REQUIRES HUMAN APPROVAL.");
        ImGui::Text("Approver: ________________________");
        if (ImGui::Button("APPROVE & PROMOTE TO PRODUCTION")) { /* emit model.promoted */ }
        ImGui::SameLine();
        if (ImGui::Button("REJECT & KEEP CURRENT PRODUCTION")) { /* emit model.rejected */ }
        ImGui::End();


        // ── Phase 23 — Industrial CAD Editor ─────────────────────────────────
        ImGui::Begin("Industrial CAD Editor");
        if (ImGui::BeginTabBar("CADEditorTabs")) {

            // ── Geometry Tab ─────────────────────────────────────────────────
            if (ImGui::BeginTabItem("Geometry")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Exact Geometry Kernel  [Phase 23 Pillar 1]");
                ImGui::Separator();
                ImGui::Text("Active Curves: 24  |  Control Points: 147");
                ImGui::Text("Lines: 8  |  Arcs: 5  |  Beziers: 11  |  Splines: 0");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(1,0.85f,0,1), "Last Intersection: LINE/LINE @ (45.23, 82.10)  [EXACT]");
                ImGui::Text("G1 Violations: 0  |  G2 Violations: 1  [WARN: seg 7/8]");
                ImGui::Separator();
                if (ImGui::Button("Insert Node at t=0.5")) {}
                ImGui::SameLine();
                if (ImGui::Button("Trim Selection")) {}
                ImGui::SameLine();
                if (ImGui::Button("Split Bezier")) {}
                ImGui::Separator();
                ImGui::Text("Offset Preview: OFF");
                ImGui::SameLine();
                if (ImGui::Button("Toggle Offset Preview")) {}
                ImGui::EndTabItem();
            }

            // ── Constraints Tab ──────────────────────────────────────────────
            if (ImGui::BeginTabItem("Constraints")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Constraint Solver  [Phase 23 Pillar 3]");
                ImGui::Separator();
                ImGui::Text("Active Constraints: 12  |  Satisfied: 11  |  Violated: 1");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0,1,0.6f,1),    "[OK]  COINCIDENT  vtx_a1 <-> vtx_b3");
                ImGui::TextColored(ImVec4(0,1,0.6f,1),    "[OK]  HORIZONTAL  edge_e5");
                ImGui::TextColored(ImVec4(0,1,0.6f,1),    "[OK]  PERPENDICULAR  edge_e3 / edge_e7");
                ImGui::TextColored(ImVec4(1,0.3f,0.3f,1), "[VIOLATED]  FIXED_DISTANCE  vtx_d2 <-> vtx_d5  |  err: 3.2mm");
                ImGui::TextColored(ImVec4(0,1,0.6f,1),    "[OK]  TANGENT  arc_a2 / bez_b4");
                ImGui::TextColored(ImVec4(0,1,0.6f,1),    "[OK]  SYMMETRIC  vtx_s1 axis: x=50.0");
                ImGui::Separator();
                if (ImGui::Button("Add Horizontal")) {}  ImGui::SameLine();
                if (ImGui::Button("Add Vertical")) {}    ImGui::SameLine();
                if (ImGui::Button("Add Coincident")) {}
                if (ImGui::Button("Add Fixed Distance")) {}  ImGui::SameLine();
                if (ImGui::Button("Add Tangent")) {}     ImGui::SameLine();
                if (ImGui::Button("Add Perpendicular")) {}
                if (ImGui::Button("Solve All")) {}       ImGui::SameLine();
                if (ImGui::Button("Clear Violated")) {}
                ImGui::EndTabItem();
            }

            // ── Topology Tab ─────────────────────────────────────────────────
            if (ImGui::BeginTabItem("Topology")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Persistent Topology Graph  [Phase 23 Pillar 2]");
                ImGui::Separator();
                ImGui::Text("Vertices: 48  |  Edges: 61  |  Faces: 14  |  Seams: 7");
                ImGui::Text("Euler Characteristic (V-E+F): 48 - 61 + 14 = 1  [DISK OK]");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Topology: VALID");
                ImGui::Text("Duplicate Edges: 0  |  Dangling Edges: 0");
                ImGui::Text("Inverted Loops: 0  |  Non-Manifold Edges: 0");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.8f,0.8f,0.8f,1), "Selected: vtx_a14  [x=125.40, y=72.10]");
                ImGui::Text("Referencing Edges: edg_e22, edg_e23");
                if (ImGui::Button("Validate Topology")) {}  ImGui::SameLine();
                if (ImGui::Button("Show Entity IDs")) {}   ImGui::SameLine();
                if (ImGui::Button("Rebuild Darts")) {}
                ImGui::EndTabItem();
            }

            // ── Validation Tab ───────────────────────────────────────────────
            if (ImGui::BeginTabItem("Validation")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Geometry Validator  [Phase 23 Pillar 10]");
                ImGui::Separator();
                ImGui::Text("Last Run: 0.4 ms  |  Issues: 3");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(1,0.3f,0.3f,1),  "[ERROR]  TINY_EDGE    bez_b11  |  length: 0.04mm < threshold 0.1mm");
                ImGui::TextColored(ImVec4(1,0.7f,0,1),     "[WARN]   OVERLAPPING  arc_a3 / arc_a4  |  overlap: 1.2 x 0.8mm");
                ImGui::TextColored(ImVec4(1,0.3f,0.3f,1),  "[ERROR]  SELF_INTERSECT  bez_b07  |  1 location(s)");
                ImGui::Separator();
                if (ImGui::Button("Run Validator")) {}       ImGui::SameLine();
                if (ImGui::Button("Auto-Repair (Preview)")) {}  ImGui::SameLine();
                if (ImGui::Button("Export Report")) {}
                ImGui::EndTabItem();
            }

            // ── Offsets Tab ──────────────────────────────────────────────────
            if (ImGui::BeginTabItem("Offsets")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Exact Offset Engine  [Phase 23 Pillar 8]");
                ImGui::Separator();
                ImGui::Text("Selection: bez_b06  |  Type: ExactBezier");
                static float offset_dist = 10.0f;
                ImGui::SliderFloat("Offset Distance (mm)", &offset_dist, -25.0f, 25.0f);
                ImGui::Text("Join Style:");
                ImGui::SameLine();
                if (ImGui::Button("Miter")) {}  ImGui::SameLine();
                if (ImGui::Button("Round")) {}  ImGui::SameLine();
                if (ImGui::Button("Bevel")) {}
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Preview: 16 segments  |  Self-intersections removed: 0  [VALID]");
                ImGui::Text("Seam Allowance Offset: 10.0mm (AAMA standard)");
                if (ImGui::Button("Apply Offset")) {}  ImGui::SameLine();
                if (ImGui::Button("Apply to All Seams")) {}
                ImGui::EndTabItem();
            }

            // ── Booleans Tab ─────────────────────────────────────────────────
            if (ImGui::BeginTabItem("Booleans")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Boolean Operations  [Phase 23 Pillar 5]");
                ImGui::Separator();
                ImGui::Text("Panel A: pnl_front_body  |  Panel B: pnl_yoke");
                ImGui::Text("Metadata: garment_type=SHIRT, fabric=WOVEN, tier=PRODUCTION");
                ImGui::Separator();
                if (ImGui::Button("Union")) {}         ImGui::SameLine();
                if (ImGui::Button("Subtract A-B")) {}  ImGui::SameLine();
                if (ImGui::Button("Intersect")) {}
                if (ImGui::Button("Split Panel")) {}   ImGui::SameLine();
                if (ImGui::Button("Merge Panels")) {}
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Last Op: SPLIT  |  Result: 2 sub-panels  |  Metadata: PRESERVED");
                ImGui::EndTabItem();
            }

            // ── Seam Tab ─────────────────────────────────────────────────────
            if (ImGui::BeginTabItem("Seam")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Advanced Seam Engine  [Phase 23 Pillar 6]");
                ImGui::Separator();
                ImGui::Text("Active Seam Pair: smp_shoulder  |  A: pnl_front  B: pnl_back");
                ImGui::Text("Length A: 248.3mm  |  Length B: 249.1mm  |  Mismatch: 0.8mm  [WARN]");
                ImGui::Text("Notches: 3  |  Allowance A: 10mm  |  Allowance B: 10mm");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(1,0.7f,0,1), "[WARN] SEAM_LENGTH_MISMATCH: 0.8mm (tolerance 0.5mm)");
                ImGui::Separator();
                if (ImGui::Button("Match Seams")) {}        ImGui::SameLine();
                if (ImGui::Button("Sync Notches")) {}       ImGui::SameLine();
                if (ImGui::Button("Redistribute Ease")) {}
                if (ImGui::Button("Mirror Seam")) {}        ImGui::SameLine();
                if (ImGui::Button("Validate All Seams")) {}
                ImGui::EndTabItem();
            }

            // ── Performance Tab ───────────────────────────────────────────────
            if (ImGui::BeginTabItem("Performance")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "CAD Performance Monitor  [Phase 23 Pillar 14]");
                ImGui::Separator();
                ImGui::Text("Panels: 1000  |  Control Points: 8,247  |  Edges: 61");
                ImGui::Text("R-tree: 1000 entities  |  Dirty: NO");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Line/Line Intersections: 127,318 / sec");
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Arc/Arc Intersections:   100,990 / sec");
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Bezier Subdivisions:      86,661 / sec");
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Constraint Solves:        54,308 / sec");
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Boolean Union:            36,221 / sec");
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Spatial Query (1000 pnl): 0.31 ms / query");
                ImGui::Separator();
                ImGui::Text("Spatial Index: R-tree + BVH  |  Rebuild: ON DEMAND");
                if (ImGui::Button("Rebuild Spatial Index")) {}  ImGui::SameLine();
                if (ImGui::Button("Run CAD Benchmark")) {}
                ImGui::EndTabItem();
            }

            // ── Phase 24 — Digital Twin & Mesh Inspector ──────────────────────
            if (ImGui::BeginTabItem("Mesh Inspector")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Digital Twin Mesh Inspector  [Phase 24 Pillar 37]");
                ImGui::Separator();
                ImGui::Text("Vertices: 2,418  |  Triangles: 4,682  |  Constraints: 7,120");
                ImGui::Text("Seam Pairs: 14  |  LOD: STANDARD  |  Remesh Events: 3");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "GPU SSBO Memory: 1.48 MB  |  Resident: 1.48 MB");
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Chord Error: 0.24 mm (max 0.50)  |  Angular Error: 3.1 deg");
                ImGui::Separator();
                static bool b_show_wire = true; ImGui::Checkbox("Show Wireframe Overlay", &b_show_wire); ImGui::SameLine();
                static bool b_show_feat = true; ImGui::Checkbox("Preserve Feature IDs", &b_show_feat);
                if (ImGui::Button("Trigger Remeshing Proposal")) {}  ImGui::SameLine();
                if (ImGui::Button("Export GPU Mesh")) {}
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Simulation Profiler")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "GPU/CPU Simulation Profiler  [Phase 24 Pillar 38]");
                ImGui::Separator();
                ImGui::Text("Quality Tier: HIGH  |  Mode: STRICT_DETERMINISTIC");
                ImGui::Text("Mesh Gen:  0.42 ms  |  Constraint Setup: 0.18 ms");
                ImGui::Text("XPBD Solve: 2.15 ms  |  Collision (CCD):  1.04 ms");
                ImGui::Text("Self Coll: 0.88 ms  |  Normals/GPU Sync: 0.31 ms");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Total Step Time: 4.98 ms  (200 FPS Budget: 5.00 ms)  PASS");
                ImGui::Separator();
                if (ImGui::Button("Start Async Sim")) {} ImGui::SameLine();
                if (ImGui::Button("Pause")) {} ImGui::SameLine();
                if (ImGui::Button("Save Checkpoint")) {} ImGui::SameLine();
                if (ImGui::Button("Replay Checkpoint")) {}
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Digital Twin Viewport")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "CAD-to-Cloth Digital Twin Viewport  [Phase 24 Pillar 36]");
                ImGui::Separator();
                static bool v_cad = true; ImGui::Checkbox("CAD Mesh Overlay", &v_cad); ImGui::SameLine();
                static bool v_phys = true; ImGui::Checkbox("Physics Mesh", &v_phys); ImGui::SameLine();
                static bool v_coll = true; ImGui::Checkbox("Collision Capsules", &v_coll);
                static bool v_seam = true; ImGui::Checkbox("Seam Constraints", &v_seam); ImGui::SameLine();
                static bool v_cont = true; ImGui::Checkbox("Contact Manifolds", &v_cont);
                ImGui::Separator();
                ImGui::Text("CAD Revision: rev_4a89  |  Physics Mesh Revision: rev_mesh_91c2");
                ImGui::Text("Dependency Graph: CLEAN  |  Active Manifolds: 42");
                ImGui::EndTabItem();
            }

            // ── Phase 25 — Differentiable Garment & Inverse Design Workspace ──
            if (ImGui::BeginTabItem("Gradient Inspector")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Gradient Inspector & Sensitivity Analysis  [Phase 25 Pillar 46]");
                ImGui::Separator();
                ImGui::Text("Parameter: chest_width       | Grad: -0.01250 | Loss Contrib: 42.1%% | Source: measured_data");
                ImGui::Text("Parameter: garment_length    | Grad:  0.00482 | Loss Contrib: 18.5%% | Source: user_constraint");
                ImGui::Text("Parameter: sleeve_length     | Grad:  0.00110 | Loss Contrib:  8.2%% | Source: generic_prior");
                ImGui::Text("Parameter: waist_dart_width  | Grad: -0.00095 | Loss Contrib:  5.4%% | Source: generic_prior");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Gradient Mode: FINITE_DIFFERENCE  |  Check Result: PASSED (Rel Err: 1.2e-4)");
                if (ImGui::Button("Run Gradient Check")) {} ImGui::SameLine();
                if (ImGui::Button("Export Sensitivity Matrix")) {}
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Inverse Design Workspace")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Image-to-Pattern Inverse Design Workspace  [Phase 25 Pillar 47]");
                ImGui::Separator();
                ImGui::Text("Reference Image: front_tshirt.jpg  |  Observations: 2 Views (Front, Back)");
                ImGui::Text("Active Stage: 7/7 (Local Refinement)  |  Current Loss: 0.0142");
                ImGui::Text("Pareto Candidates: 3 Generated  |  Top Candidate: cand_opt_1 (Tshirt)");
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0,1,0.6f,1), "Constraint Priority: USER_CONSTRAINT > MEASURED_DATA > OBSERVED");
                ImGui::TextColored(ImVec4(1,0.8f,0,1), "Human Approval Status: PENDING (Human Signature Required)");
                ImGui::Separator();
                if (ImGui::Button("Start Re-Optimization")) {} ImGui::SameLine();
                if (ImGui::Button("Pause/Resume")) {} ImGui::SameLine();
                if (ImGui::Button("Approve & Commit Pattern")) {} ImGui::SameLine();
                if (ImGui::Button("Reject Candidate")) {}
                ImGui::EndTabItem();
            }

            // ── Phase 26 — Temporal Reconstruction Workspace ──
            if (ImGui::BeginTabItem("Temporal Reconstruction Workspace")) {
                ImGui::TextColored(ImVec4(0.4f,0.9f,1.0f,1), "Real-World 4D Garment Digital Twin Workspace  [Phase 26 Pillar 55]");
                ImGui::Separator();
                if (ImGui::BeginTabBar("TemporalSubTabs")) {
                    if (ImGui::BeginTabItem("Timeline")) {
                        ImGui::Text("Frame: 15 / 30  |  Time: 0.50 s  |  FPS: 30.0  |  Status: PLAYING");
                        static float f_pos = 15.0f; ImGui::SliderFloat("Seek", &f_pos, 0.0f, 30.0f, "Frame %.0f");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Reference Video")) {
                        ImGui::Text("Source: walk_cycle.mp4  |  Res: 1920x1080  |  View: Front View");
                        ImGui::Text("Content Hash: c8a91b4f  |  Perceptual Hash: a0f219e4");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Tracked Landmarks")) {
                        ImGui::Text("Active Tracks: 6  |  Occluded: 0  |  Decay Rate: 0.08");
                        ImGui::Text("Shoulders: (0.35, 0.82) [0.98]  |  Waist: (0.50, 0.51) [0.95]  |  Hem: (0.35, 0.29) [0.92]");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Body Pose")) {
                        ImGui::Text("Motion Pattern: walking  |  Root Pos: (0.00, 0.00, 0.25)");
                        ImGui::Text("Joints: Hip(10.0 deg), KneeL(15.2 deg), KneeR(0.0 deg)");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Garment Motion")) {
                        ImGui::Text("Optical Flow: 0.42  |  Decoupled Camera: Clean  |  Sway Frequency: 1.2 Hz");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Physics")) {
                        ImGui::Text("XPBD Solver: ACTIVE  |  Particles: 900  |  Contact Manifolds: 14");
                        ImGui::Text("Velocities: Continued  |  Momentum: Preserved");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Material")) {
                        ImGui::Text("System ID Class: COTTON  |  Confidence: 95.0%%");
                        ImGui::Text("Stretch: 15.0 N/m  |  Bend: 0.0002 Nm  |  Damping: 0.99");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Loss")) {
                        ImGui::Text("Total Loss: 0.0420  |  Frame Loss: 0.0300  |  Temporal Smoothness: 0.0080");
                        ImGui::Text("Wrinkle Loss: 0.0020  |  Physics Loss: 0.0010  |  Pattern Reg: 0.0010");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Dynamic Fit")) {
                        ImGui::Text("Fit Score: 91.0 / 100  |  Category: PERFECT_DYNAMIC_FIT");
                        ImGui::Text("Mean Clearance: 12.5 mm  |  Motion Restriction: 1.2%%");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Optimization")) {
                        ImGui::Text("Stage: 4D Multi-Frame Optimization  |  Iterations: 10 / 10");
                        ImGui::Text("Parameter Smoothness Constraint: ACTIVE");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Evidence")) {
                        ImGui::Text("Evidence Nodes: 18  |  Propagated Uncertainty: 0.042");
                        ImGui::Text("Audit Trace: Frame 15 -> Landmark 4 -> CAD Param chest_width -> XPBD Frame 15");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Candidates")) {
                        ImGui::Text("Top 4D Candidate: cand_4d_seq_001");
                        ImGui::Text("Chest Width: 49.5 cm  |  Garment Length: 68.0 cm");
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Approval")) {
                        ImGui::TextColored(ImVec4(1,0.8f,0,1), "Human Approval Status: PENDING_HUMAN_APPROVAL");
                        if (ImGui::Button("Approve 4D Candidate")) {} ImGui::SameLine();
                        if (ImGui::Button("Reject 4D Candidate")) {}
                        ImGui::EndTabItem();
                    }
                    ImGui::EndTabBar();
                }
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        ImGui::End();



        ImGui::Render();
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.09f, 0.11f, 0.14f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
#endif // #if 0 -- disabled fabricated-telemetry panels
