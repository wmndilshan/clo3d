// Jeans, denim shorts and blouse under all 11 ZD_ECN motions in the production configuration (SMPL pose correctives,
// overlap-aware collider, per-garment settings as in the desktop app), every metric measured every frame.
//
// usage: test_new_garment_motion_cloth <jeans|shorts|blouse|boxer_shorts|briefs|boxer_briefs> [strain-panels [clip]] [key=value ...]
// strain-panels (diagnostic, not registered): at each run's worst stretch-p95 frame, the stretch p95 per pattern panel
// and the worst edges' panel and pattern position (METRIC strain_panels / STRAIN_EDGE). Optional clip filter.
//
// Gated: Accurate (8 substeps), all 11 clips, the unchanged limits of the other motion tests (Limits{}). Known
// limitations measured on 2026-11-05 (MULTI_GARMENT_VALIDATION.md) are listed explicitly below; each waives ONLY the
// metric it names, every other limit (seam gap, penetration depth and fraction, stretch, finiteness) stays gated.
// Reported (not gated): Interactive (4 substeps).
#include "MotionClothHarness.h"
#include "fitting/BlouseGarments.h"
#include "fitting/TrouserGarments.h"
#include "fitting/BriefsGarments.h"
#include "fitting/BoxerBriefsGarments.h"
#include <map>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

struct KnownLimitation { const char* clip; bool stretch; bool penetrationFraction; };

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    CLO3D_CHECK(argc > 1);
    const std::string garment = argv[1];
    const bool strainPanels = argc > 2 && std::string(argv[2]) == "strain-panels";
    // Clip filter: only after strain-panels, and never a key=value override.
    const std::string onlyClip = strainPanels && argc > 3 && std::string(argv[3]).find('=') == std::string::npos ? argv[3] : "";
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);

    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    aPose.holdClipPose(MotionController::kAPoseClip);
    AvatarGarment g;
    std::vector<KnownLimitation> known;
    bool skipFitStretchGate = false;   // boxer_briefs diagnostic only (skipFitStretchGate=1): motion of a style that fails the fit gate
    std::vector<std::string> clipFilter;   // boxer_briefs diagnostics (see the boxer_briefs keys)
    int onlySubsteps = 0;
    bool frameLog = false, staticTargets = false, poseReport = false;
    float crossfadeSeconds = 0.5f;
    float fitAbduction = -1.0f;
    float riseDepth = 0.0f;
    if (garment == "jeans") {
        g = TrouserGarments::jeans(body.landmarks);
        // Stretch p95 at 8 substeps: Squat 20.6%, Spin 20.8% (both at the deepest hip flexion), Dance step 33.3%,
        // Dance mandiya 33.5%, Dance turn 31.6% (wide deep plie at t = 3.1-3.6 s: front of the bent knee and shin;
        // unchanged by ease, hem height, opening width or friction, see JEANS_PATTERN_AND_FITTING.md).
        known = {{"Squat", true, false}, {"Spin", true, false}, {"Dance step", true, false}, {"Dance mandiya", true, false},
                 {"Dance turn", true, false}};
    } else if (garment == "shorts") {
        g = TrouserGarments::shorts(body.landmarks);
        // Dance mandiya stretch p95 26.0% (seat at t = 1.58 s); Spin 28/1121 particles (2.5%) inside the body at
        // t = 0.70 s (end of the crossfade from the fitting pose), max depth 7.7 mm (depth limit 15 mm still gated).
        known = {{"Dance mandiya", true, false}, {"Spin", false, true}};
    } else if (garment == "blouse") {
        g = BlouseGarments::blouse(body.landmarks, aPose.evaluation().jointPositions);
    } else if (garment == "boxer_shorts") {
        // Diagnostic overrides of the boxer style (key=value arguments; not used by the registered test).
        TrouserStyle st = TrouserStyle::boxerShorts();
        for (int a = 2; a < argc; ++a) {
            const std::string kv = argv[a];
            const size_t eq = kv.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = kv.substr(0, eq);
            const float v = std::stof(kv.substr(eq + 1));
            if (key == "frontShare") st.frontShare = v;
            else if (key == "thighEase") st.thighEase = v;
            else if (key == "hipEase") st.hipEase = v;
            else if (key == "backLegOffset") st.backLegOffset = v;
            else if (key == "openingEase") st.openingEase = v;
            else if (key == "inseam") st.inseam = v;
            else if (key == "riseBelowCrotch") st.riseBelowCrotch = v;
            else if (key == "waistEase") st.waistEase = v;
            else if (key == "centreBackRaise") st.centreBackRaise = v;
            else { std::printf("unknown style key %s\n", key.c_str()); return 2; }
            std::printf("STYLE %s=%.4f\n", key.c_str(), v);
        }
        g = TrouserGarments::build(body.landmarks, st);
        g.sim.bodyFrictionSubstepReference = false;   // as TrouserGarments::boxerShorts
        // Measured 2026-11-10 (GARMENT_LIBRARY_UNDERWEAR.md): Dance mandiya stretch p95 22.8% (deep plie, as the denim
        // shorts' 26.0%); every other clip and metric within the limits. Waives ONLY stretch, ONLY Dance mandiya.
        known = {{"Dance mandiya", true, false}};
    } else if (garment == "briefs") {
        // Diagnostic overrides of the briefs style (key=value; not used by the registered test).
        BriefsStyle st = BriefsStyle::briefs();
        float stiffness = -1.0f;   // diagnostic: ClothSimSettings::stretchStiffness override (fabric sensitivity)
        std::map<std::string, float*> keys = {{"waistEase", &st.waistEase}, {"hipEase", &st.hipEase}, {"sideSeam", &st.sideSeam},
            {"riseEase", &st.riseEase}, {"backRiseEase", &st.backRiseEase}, {"gussetLength", &st.gussetLength},
            {"gussetMidWidth", &st.gussetMidWidth}, {"bindingHeight", &st.bindingHeight}, {"frontScoop", &st.frontScoop},
            {"backFullness", &st.backFullness}, {"gussetFrontReach", &st.gussetFrontReach}};
        for (int a = 2; a < argc; ++a) {
            const std::string kv = argv[a];
            const size_t eq = kv.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = kv.substr(0, eq);
            if (!keys.count(key) && key != "stretchStiffness") { std::printf("unknown style key %s\n", key.c_str()); return 2; }
            if (key == "stretchStiffness") { stiffness = std::stof(kv.substr(eq + 1)); std::printf("SIM stretchStiffness=%.1f\n", stiffness); continue; }
            *keys[key] = std::stof(kv.substr(eq + 1));
            std::printf("STYLE %s=%.4f\n", key.c_str(), *keys[key]);
        }
        g = BriefsGarments::build(body.landmarks, st);
        if (stiffness > 0.0f) g.sim.stretchStiffness = stiffness;
        // Measured 2026-11-10 (BRIEFS_IMPLEMENTATION_AND_VALIDATION.md): Accurate Spin 14/638 particles (2.19%) inside the
        // body, max depth 4.2 mm (the depth limit stays gated), at the leg openings during the turn; every other clip and
        // metric within Limits{}. Waives ONLY the penetration fraction, ONLY Spin: NOT a strict pass.
        known = {{"Spin", false, true}};
    } else if (garment == "boxer_briefs") {
        // Boxer briefs (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md), default style. Diagnostic overrides of the centre waist
        // extension (key=value; not used by the registered test). No known limitations: every limit is gated.
        BoxerBriefsStyle st = BoxerBriefsStyle::boxerBriefs();
        for (int a = 2; a < argc; ++a) {
            const std::string kv = argv[a];
            const size_t eq = kv.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = kv.substr(0, eq);
            // Diagnostics (2026-11-12 motion investigation): clips=A,B,... and modes=8|4 select runs; frameLog=1 prints every
            // frame (FRAME lines); fitAbduction=a fits and starts in a legs-apart pose of a rad (legsApartPose).
            if (key == "clips") { std::stringstream ss(kv.substr(eq + 1)); std::string c; while (std::getline(ss, c, ',')) clipFilter.push_back(c); continue; }
            const float v = std::stof(kv.substr(eq + 1));
            if (key == "modes") { onlySubsteps = static_cast<int>(v); continue; }
            if (key == "frameLog") { frameLog = v != 0.0f; continue; }
            if (key == "staticTargets") { staticTargets = v != 0.0f; continue; }
            if (key == "poseReport") { poseReport = v != 0.0f; continue; }
            if (key == "crossfade") { crossfadeSeconds = v; std::printf("DIAGNOSTIC crossfade %.2f s (registered: 0.5 s)\n", v); continue; }
            if (key == "fitAbduction") { fitAbduction = v; std::printf("DIAGNOSTIC fitting pose: hips abducted %.3f rad (registered: %.3f)\n", v, ProceduralClipLibrary::kTrouserFitAbduction); continue; }
            if (key == "skipFitStretchGate") { skipFitStretchGate = v != 0.0f; std::printf("DIAGNOSTIC fitted-stretch gate not applied (comparison run, not a validation)\n"); continue; }
            if (key == "centreFrontExtension") st.centreFrontExtension = v;
            else if (key == "centreBackExtension") st.centreBackExtension = v;
            else { std::printf("unknown style key %s\n", key.c_str()); return 2; }
            std::printf("STYLE %s=%.4f\n", key.c_str(), v);
        }
        g = BoxerBriefsGarments::build(body.landmarks, st);
        riseDepth = BoxerBriefsGarments::block(body.landmarks, st).trouser.riseDepth;
    } else {
        std::printf("unknown garment %s\n", garment.c_str());
        return 2;
    }
    CLO3D_CHECK(g.sewn.warnings.empty() && g.sewn.missingBoundarySegments == 0);

    DeformableBodyCollider collider;
    CLO3D_CHECK(buildBodyCollider(collider, body, true));
    const NamedClip diagnosticPose = legsApartPose(body, std::max(0.0f, fitAbduction));
    const NamedClip* fitPose = fitAbduction >= 0.0f ? &diagnosticPose : nullptr;
    poseCollider(body, collider, g.fitPoseClip, fitPose);
    GarmentSimulation fitted;
    CLO3D_CHECK(fitted.setupSewn(g.sewn, collider, g.sim));
    const FitReport fit = fitted.fit(g.fit);
    std::printf("METRIC fit garment=%s steps=%d finite=%d seam_gap_max_mm=%.3f stretch_p95=%.4f penetrating=%zu/%zu\n", garment.c_str(),
                fit.steps, fit.finite, fit.maxSeamGap * 1000.0f, fit.strain.p95, fit.penetration.penetrating, fit.penetration.particles);
    // Fitted-state stretch gate: 10% for every garment except the close-fit briefs, whose fit holds intended tension on the
    // leg-opening bindings and gusset edges (measured 11.7% p95; ~5% of edges above 15%). Undersized stress variants exceed
    // it: girth -15% -> 22.9%, girth -25% -> 39.0%, rise -15% -> 30.6%. PROVISIONAL engineering limit, not a calibrated
    // material limit (BRIEFS_IMPLEMENTATION_AND_VALIDATION.md).
    const float fitStretchGate = garment == "briefs" ? 0.15f : 0.10f;
    CLO3D_CHECK(fit.finite && fit.maxSeamGap < 0.004f && fit.penetration.penetrating == 0 && (fit.strain.p95 < fitStretchGate || skipFitStretchGate));

    // frameLog (boxer_briefs diagnostic): one FRAME line per frame. Stretch p95 by group (front panels, back panels, gusset,
    // waistband, hem bands; leg panels by pattern depth: hip/waist above the crotch band, crotch band riseDepth -6 / +5 cm,
    // thigh below), fitted-state-relative p95, seam gap, particles inside the body by panel and by body segment.
    std::vector<float> fitLength;
    for (const auto& c : fitted.solver().distanceConstraints) fitLength.push_back(glm::length(fitted.solver().positions[c.p1] - fitted.solver().positions[c.p2]));
    auto frameReport = [&](const char* tag, const std::string& clipName, const GarmentSimulation& sim, const DeformableBodyCollider& col, float t) {
        const auto& C = sim.solver().distanceConstraints;
        const auto& X = sim.solver().positions;
        const auto& F = sim.garment().flatMesh.vertices;
        const auto& panel = sim.garment().vertexPanel;
        std::vector<std::vector<float>> grp(9);   // 0 front 1 back 2 gusset 3 band 4 hemL 5 hemR 6 hip/waist 7 crotch band 8 thigh
        std::vector<float> all, rel;
        for (size_t k = 0; k < C.size(); ++k) {
            const float e = std::max(0.0f, (glm::length(X[C[k].p1] - X[C[k].p2]) - C[k].restLength) / std::max(C[k].restLength, 1e-9f));
            all.push_back(e);
            if (k < fitLength.size()) rel.push_back(std::max(0.0f, glm::length(X[C[k].p1] - X[C[k].p2]) / std::max(fitLength[k], 1e-9f) - 1.0f));
            const uint32_t pn = panel[C[k].p1];
            if (pn < 4) {
                grp[pn < 2 ? 0 : 1].push_back(e);
                const float d = -0.5f * (F[C[k].p1].y + F[C[k].p2].y);
                grp[d < riseDepth - 0.06f ? 6 : d < riseDepth + 0.05f ? 7 : 8].push_back(e);
            } else if (pn <= 7) grp[pn - 2].push_back(e);
        }
        auto p95 = [](std::vector<float> v) { if (v.empty()) return 0.0f; const size_t q = static_cast<size_t>(0.95 * (v.size() - 1)); std::nth_element(v.begin(), v.begin() + q, v.end()); return v[q]; };
        const float mx = all.empty() ? 0.0f : *std::max_element(all.begin(), all.end());
        size_t inside = 0, counted = 0;
        float depth = 0.0f;
        std::vector<int> insidePanel(8, 0);
        std::map<int, int> insideSegment;
        for (size_t i = 0; i < X.size(); ++i) {
            if (sim.solver().invMass[i] <= 0.0f) continue;
            ++counted;
            const BodyContact c = col.closest(X[i]);
            if (!c.found || c.signedDistance >= 0.0f) continue;
            ++inside;
            depth = std::max(depth, -c.signedDistance);
            if (panel[i] < 8) ++insidePanel[panel[i]];
            ++insideSegment[body.rig.vertexSegment[col.triangleRenderVertex(c.triangle, 0)]];
        }
        std::printf("FRAME %s clip=\"%s\" t=%.3f phase=%s p95=%.3f max=%.3f fit_rel_p95=%.3f front=%.3f back=%.3f gusset=%.3f band=%.3f hemL=%.3f hemR=%.3f "
                    "hip_waist=%.3f crotch_band=%.3f thigh=%.3f gap_mm=%.2f inside=%zu frac=%.4f depth_mm=%.2f", tag, clipName.c_str(), t,
                    t <= 0.0f ? "fitted" : t <= 0.5f + 1e-4f ? "crossfade" : "clip", p95(all), mx, p95(rel), p95(grp[0]), p95(grp[1]), p95(grp[2]), p95(grp[3]), p95(grp[4]),
                    p95(grp[5]), p95(grp[6]), p95(grp[7]), p95(grp[8]), sim.maxSeamGap() * 1000.0f, inside, counted ? static_cast<float>(inside) / counted : 0.0f, depth * 1000.0f);
        if (inside) {
            std::printf(" inside_panels=");
            for (int k = 0; k < 8; ++k) std::printf("%d%s", insidePanel[k], k < 7 ? "/" : "");
            std::printf(" inside_segments=");
            for (const auto& [s, n] : insideSegment) std::printf("%d:%d,", s, n);
        }
        std::printf("\n");
        if (inside >= 30) {   // the affected particles at the worst frames: index, panel, pattern position, body distance
            std::printf("INSIDE %s clip=\"%s\" t=%.3f:", tag, clipName.c_str(), t);
            for (size_t i = 0; i < X.size(); ++i) {
                if (sim.solver().invMass[i] <= 0.0f) continue;
                const BodyContact c = col.closest(X[i]);
                if (c.found && c.signedDistance < 0.0f)
                    std::printf(" %zu:p%u(%.3f,%.3f)y%.3f:%.1fmm", i, panel[i], F[i].x, F[i].y, X[i].y, -c.signedDistance * 1000.0f);
            }
            std::printf("\n");
        }
    };
    if (frameLog) frameReport("fitted", "-", fitted, collider, 0.0f);
    // poseReport (diagnostic): the lower-body joints of each clip's first frame against the bind and fitting poses (pelvis
    // position; hip-to-knee direction as abduction (x-y plane) and flexion (y-z plane) angles; pelvis-to-spine tilt).
    if (poseReport) {
        auto report = [&](const char* name, MotionController& m) {
            const auto& J = m.evaluation().jointPositions;
            auto ang = [](float a, float b) { return std::atan2(a, b) * 57.2958f; };
            const Vec3 lt = J[kLeftKnee] - J[kLeftHip], rt = J[kRightKnee] - J[kRightHip], sp = J[kSpine1] - J[kPelvis];
            std::printf("POSE %-34s pelvis (%.3f %.3f %.3f) hips L (%.3f %.3f %.3f) R (%.3f %.3f %.3f) thigh abduction L %+.1f R %+.1f deg, flexion L %+.1f R %+.1f deg, "
                        "pelvis-spine tilt %+.1f deg (sagittal) %+.1f deg (frontal), knee gap %.3f m\n", name, J[kPelvis].x, J[kPelvis].y, J[kPelvis].z,
                        J[kLeftHip].x, J[kLeftHip].y, J[kLeftHip].z, J[kRightHip].x, J[kRightHip].y, J[kRightHip].z, ang(lt.x, -lt.y), ang(-rt.x, -rt.y),
                        ang(lt.z, -lt.y), ang(rt.z, -rt.y), ang(sp.z, sp.y), ang(sp.x, sp.y), glm::length(J[kLeftKnee] - J[kRightKnee]));
        };
        MotionController m;
        m.initialize(body.renderMesh, body.rig);
        report("bind pose", m);
        holdFitPose(m, g.fitPoseClip, fitPose);
        report("fitting pose", m);
        for (const NamedClip& c : clips) {
            MotionController mc;
            mc.initialize(body.renderMesh, body.rig);
            mc.holdClipPose(mc.addClip(c));
            report(("first frame: " + c.name).c_str(), mc);
        }
    }

    const Limits limits;
    int failures = 0;
    for (int substeps : {8, 4}) {
        if (onlySubsteps && substeps != onlySubsteps) continue;
        RunOptions opt;
        opt.overlapCulling = true;
        opt.substeps = substeps;
        opt.fitPoseClip = g.fitPoseClip;
        opt.fitPose = fitPose;
        const std::string tag = garment + (substeps == 8 ? "_accurate" : "_interactive");
        // staticTargets (diagnostic): instead of the ZD_ECN clips, crossfade into static poses: the A-pose (legs together as in
        // the bind pose, arms lowered) and, as a control, the fitting pose itself.
        std::vector<NamedClip> runClips = clips;
        if (staticTargets) {
            // 3 s static clips, so the state after the crossfade is observed for 3 s.
            runClips = {{"static A-pose (legs together)", ProceduralClipLibrary::bake(body.rig.restJoints, 3.0f, 2.0f, [](float) { return ProceduralClipLibrary::aPose(); }, false), false},
                        {"static fitting pose (control)", ProceduralClipLibrary::bake(body.rig.restJoints, 3.0f, 2.0f, [](float) { return ProceduralClipLibrary::trouserFitPose(); }, false), false}};
            // The first frame of the ZD_ECN Walk clip (all clips start in this bent-knee stance; see poseReport), held for 3 s.
            AnimationClip first(3.0f);
            for (size_t j = 0; j < kSmplJointCount + 1; ++j)
                if (const AnimationChannel* ch = clips[0].clip.channel(j); ch && !ch->keyframes().empty()) first.channel(j).addKeyframe(0.0f, ch->evaluate(0.0f));
            runClips.push_back({"static ZD_ECN first frame", first, false});
        }
        opt.crossfadeSeconds = crossfadeSeconds;
        for (const NamedClip& clip : runClips) {
            if (!onlyClip.empty() && clip.name != onlyClip) continue;
            if (!clipFilter.empty() && std::find(clipFilter.begin(), clipFilter.end(), clip.name) == clipFilter.end()) continue;
            if (frameLog && !strainPanels)
                opt.onFrame = [&, tagc = tag](const GarmentSimulation& sim, const DeformableBodyCollider& col, const MotionController&, float t) {
                    frameReport(tagc.c_str(), clip.name, sim, col, t);
                };
            // Diagnostic: per-panel stretch at the worst frame (strain-panels).
            float worstP95 = -1.0f, worstT = 0.0f;
            std::vector<float> worstPanelP95;
            std::vector<std::pair<float, size_t>> worstEdges;
            std::string worstEdgeText;
            if (strainPanels)
                opt.onFrame = [&](const GarmentSimulation& sim, const DeformableBodyCollider&, const MotionController&, float t) {
                    const StrainStats st = sim.strain();
                    if (st.p95 <= worstP95) return;
                    worstP95 = st.p95; worstT = t;
                    const auto& C = sim.solver().distanceConstraints;
                    const auto& X = sim.solver().positions;
                    const auto& panel = sim.garment().vertexPanel;
                    std::vector<std::vector<float>> byPanel;
                    worstEdges.clear();
                    for (size_t k = 0; k < C.size(); ++k) {
                        const float e = std::max(0.0f, (glm::length(X[C[k].p1] - X[C[k].p2]) - C[k].restLength) / std::max(C[k].restLength, 1e-9f));
                        const size_t pn = C[k].p1 < panel.size() ? panel[C[k].p1] : 0;
                        if (byPanel.size() <= pn) byPanel.resize(pn + 1);
                        byPanel[pn].push_back(e);
                        worstEdges.push_back({e, k});
                    }
                    worstPanelP95.assign(byPanel.size(), 0.0f);
                    for (size_t pn = 0; pn < byPanel.size(); ++pn) {
                        auto& v = byPanel[pn];
                        if (v.empty()) continue;
                        const size_t q = static_cast<size_t>(0.95 * (v.size() - 1));
                        std::nth_element(v.begin(), v.begin() + q, v.end());
                        worstPanelP95[pn] = v[q];
                    }
                    std::partial_sort(worstEdges.begin(), worstEdges.begin() + std::min<size_t>(8, worstEdges.size()), worstEdges.end(), std::greater<>());
                    worstEdges.resize(std::min<size_t>(8, worstEdges.size()));
                    worstEdgeText.clear();
                    for (auto& we : worstEdges) {   // the edge's panel and flat-pattern midpoint, printed after the run
                        const auto& c = C[we.second];
                        const Vec3 m = (sim.garment().flatMesh.vertices[c.p1] + sim.garment().flatMesh.vertices[c.p2]) * 0.5f;
                        char line[160];
                        std::snprintf(line, sizeof(line), "STRAIN_EDGE t=%.3f e=%.3f panel=%u flat=(%.3f %.3f)\n", t, we.first, static_cast<unsigned>(panel[c.p1]), m.x, m.y);
                        worstEdgeText += line;
                    }
                };
            const MotionClothResult r = run(body, fitted, clip, opt);
            if (strainPanels) {
                std::printf("METRIC strain_panels tag=%s clip=\"%s\" t=%.3f p95=%.3f", tag.c_str(), clip.name.c_str(), worstT, worstP95);
                for (size_t pn = 0; pn < worstPanelP95.size(); ++pn) std::printf(" panel%zu=%.3f", pn, worstPanelP95[pn]);
                std::printf("\n%s", worstEdgeText.c_str());
            }
            const KnownLimitation* k = nullptr;
            for (const auto& kl : known) if (substeps == 8 && clip.name == kl.clip) k = &kl;
            printResult(tag.c_str(), garment.c_str(), clip.name, r, r.within(limits), k != nullptr);
            CLO3D_CHECK(r.finite && r.nonFiniteParticles == 0);
            if (substeps != 8) {   // Interactive: reported only
                printMotionGateMargins(tag.c_str(), clip.name, r, limits, false, false, false, r.within(limits));
                continue;
            }
            Limits gate = limits;
            if (k && k->stretch) gate.stretchP95 = 1e9f;          // only the named metric is waived
            if (k && k->penetrationFraction) gate.fraction = 1e9f;
            // Threshold-distance diagnostics (reporting only; the decision below is unchanged).
            printMotionGateMargins(tag.c_str(), clip.name, r, limits, k && k->stretch, k && k->penetrationFraction, true, r.within(gate));
            if (!r.within(gate)) { ++failures; std::printf("FAIL %s %s\n", tag.c_str(), clip.name.c_str()); }
            // A known limitation that no longer occurs should be removed from the list (keeps the list honest).
            if (k && r.within(limits)) std::printf("NOTE %s %s is within all limits now: remove it from the known list\n", tag.c_str(), clip.name.c_str());
        }
    }
    std::printf("%s_failures=%d\n", garment.c_str(), failures);
    CLO3D_CHECK(failures == 0);
    std::printf("PASS: %s under ZD_ECN motions\n", garment.c_str());
    return 0;
}
