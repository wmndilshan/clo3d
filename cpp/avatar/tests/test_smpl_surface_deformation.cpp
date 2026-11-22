// SMPL avatar deformation validation (2026-11-21, SMPL_AVATAR_DEFORMATION_VALIDATION.md).
//
// Software verification of the deformation the garment collider sees, plus reported (not gated) measurements:
//   1. The surface deformation measure itself (SurfaceDeformation.h) against analytic cases.
//   2. The engine's skinning data against the SMPL binaries: the top-4 influence reduction is lossless for this asset,
//      and the joint regressor rows are affine (sum to 1).
//   3. Rigid invariance: a root-only pose (rotation + translation, pose correctives on) leaves the surface unstretched,
//      and adding a root transform to any pose does not change its surface strain.
//   4. Bilateral symmetry: a left-leg pose and its mirror image on the right leg give mirrored surfaces, within the
//      measured asymmetry of the template itself.
//   5. All 11 ZD_ECN clips: finite, no degenerate body triangles, per-frame continuity (reported).
//   6. Hip-flexion sweep from the trouser fitting pose: principal surface stretches of the pelvis/thigh skin (reported).
// Nothing here validates the avatar against measured human skin: these are mathematical and numerical checks of the
// implementation, and measurements of what the skinned mesh does.
#include "avatar/MotionController.h"
#include "avatar/ProceduralClips.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "avatar/SurfaceDeformation.h"
#include "core/Sha256.h"
#include "core/TestCheck.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;

namespace {

float pct(std::vector<float> v, double q) {
    if (v.empty()) return 0.0f;
    const size_t k = static_cast<size_t>(q * (v.size() - 1));
    std::nth_element(v.begin(), v.begin() + k, v.end());
    return v[k];
}

bool near(float a, float b, float tol) { return std::abs(a - b) <= tol; }

// ---- 1. analytic cases ---------------------------------------------------------------------------------------
void testAnalytic() {
    const Vec3 A(0.1f, 0.2f, 0.3f), B(0.13f, 0.21f, 0.29f), C(0.105f, 0.235f, 0.31f);
    // Identity.
    SurfaceStrain s = triangleSurfaceStrain(A, B, C, A, B, C);
    CLO3D_CHECK(!s.degenerate && near(s.lambda1, 1.0f, 1e-5f) && near(s.lambda2, 1.0f, 1e-5f) && near(s.areaRatio, 1.0f, 1e-5f));
    // Rigid motion: rotation about an oblique axis plus a translation.
    const glm::quat q = glm::angleAxis(1.234f, glm::normalize(Vec3(0.3f, -0.8f, 0.5f)));
    const Vec3 tr(2.0f, -1.0f, 0.5f);
    s = triangleSurfaceStrain(A, B, C, q * A + tr, q * B + tr, q * C + tr);
    CLO3D_CHECK(!s.degenerate && near(s.lambda1, 1.0f, 1e-4f) && near(s.lambda2, 1.0f, 1e-4f));
    // Uniform scale.
    s = triangleSurfaceStrain(A, B, C, 1.2f * A, 1.2f * B, 1.2f * C);
    CLO3D_CHECK(near(s.lambda1, 1.2f, 1e-4f) && near(s.lambda2, 1.2f, 1e-4f) && near(s.areaRatio, 1.44f, 1e-3f));
    // Uniaxial stretch 1.3 along an in-plane direction d (not an edge): lambda1 = 1.3 along d, lambda2 = 1.
    const Vec3 n = glm::normalize(glm::cross(B - A, C - A));
    const Vec3 d = glm::normalize(glm::normalize(B - A) + 0.7f * glm::normalize(glm::cross(n, B - A)));
    auto stretch = [&](const Vec3& p) { return p + 0.3f * glm::dot(p - A, d) * d; };
    s = triangleSurfaceStrain(A, B, C, stretch(A), stretch(B), stretch(C));
    CLO3D_CHECK(near(s.lambda1, 1.3f, 1e-4f) && near(s.lambda2, 1.0f, 1e-4f) && near(s.areaRatio, 1.3f, 1e-4f));
    CLO3D_CHECK(std::abs(glm::dot(s.majorDirectionReference, d)) > 0.9999f);
    CLO3D_CHECK(near(s.greenMajor(), 0.5f * (1.69f - 1.0f), 1e-4f));
    // Simple shear gamma = 0.4 in the plane: area preserved, lambda1 = gamma/2 + sqrt(1 + gamma^2/4).
    const Vec3 t1 = glm::normalize(B - A), t2 = glm::cross(n, t1);
    auto shear = [&](const Vec3& p) { return p + 0.4f * glm::dot(p - A, t2) * t1; };
    s = triangleSurfaceStrain(A, B, C, shear(A), shear(B), shear(C));
    const float l1 = 0.2f + std::sqrt(1.0f + 0.04f);
    CLO3D_CHECK(near(s.areaRatio, 1.0f, 1e-4f) && near(s.lambda1, l1, 1e-4f) && near(s.lambda2, 1.0f / l1, 1e-4f));
    // Degenerate reference (collinear) and collapsed current triangle are flagged, not reported as huge stretches.
    s = triangleSurfaceStrain(A, B, A + 2.0f * (B - A), A, B, C);
    CLO3D_CHECK(s.degenerate);
    s = triangleSurfaceStrain(A, B, C, A, B, A + 0.5f * (B - A));
    CLO3D_CHECK(s.degenerate && s.areaRatio < 1e-3f);
    std::puts("PASS: surface deformation gradient (identity, rigid, scale, uniaxial, shear, degeneracy)");
}

// ---- 2. skinning data -----------------------------------------------------------------------------------------
void testSkinningData(const CharacterAsset& a) {
    const size_t nv = SmplModelData::kVertices;
    std::vector<float> raw, reg;
    std::string err;
    CLO3D_CHECK(smpl_detail::readBinary(CLO3D_ASSET_DIR "/avatars/smpl/lbs_weights_f32.bin", nv * kSmplJointCount, raw, err));
    CLO3D_CHECK(smpl_detail::readBinary(CLO3D_ASSET_DIR "/avatars/smpl/joint_regressor_f32.bin", nv * kSmplJointCount, reg, err));
    int maxNonzero = 0;
    float maxDiff = 0.0f, droppedMass = 0.0f;
    for (size_t v = 0; v < nv; ++v) {
        int nz = 0;
        float engine[kSmplJointCount] = {};
        for (int k = 0; k < 4; ++k) engine[a.rig.skin[v].joint[k]] += a.rig.skin[v].weight[k];
        float kept = 0.0f;
        for (int j = 0; j < kSmplJointCount; ++j) {
            const float w = raw[v * kSmplJointCount + j];
            if (w > 1e-6f) ++nz;
            if (engine[j] > 0.0f) kept += w;
            maxDiff = std::max(maxDiff, std::abs(engine[j] - w));
        }
        droppedMass = std::max(droppedMass, 1.0f - kept);
        maxNonzero = std::max(maxNonzero, nz);
    }
    float rowMin = 10.0f, rowMax = -10.0f;
    for (int j = 0; j < kSmplJointCount; ++j) {
        double sum = 0.0;
        for (size_t v = 0; v < nv; ++v) sum += reg[j * nv + v];
        rowMin = std::min(rowMin, static_cast<float>(sum));
        rowMax = std::max(rowMax, static_cast<float>(sum));
    }
    std::printf("METRIC smpl_skin_data max_nonzero_influences=%d engine_vs_raw_max_abs=%.2e dropped_weight_max=%.2e regressor_row_sum=[%.7f, %.7f]\n",
                maxNonzero, maxDiff, droppedMass, rowMin, rowMax);
    CLO3D_CHECK(maxNonzero <= 4);            // every SMPL vertex has at most 4 influences: the top-4 reduction is lossless
    CLO3D_CHECK(maxDiff < 1e-6f && droppedMass < 1e-6f);
    CLO3D_CHECK(rowMin > 1.0f - 1e-5f && rowMax < 1.0f + 1e-5f);   // joints transform affinely with the shape
    std::puts("PASS: SMPL skin weights reproduced exactly (4 influences), joint regressor affine");
}

std::vector<Vec3> posed(const CharacterAsset& a, const SkeletonPose& pose, bool correctives = true) {
    AnimationClip clip(1.0f);
    for (int j = 0; j < kSmplJointCount; ++j) {
        AnimationTransform key;
        key.rotation = pose.local[j];
        if (j == kPelvis) key.translation = pose.rootOffset;
        clip.channel(static_cast<size_t>(j)).addKeyframe(0.0f, key);
        clip.channel(static_cast<size_t>(j)).addKeyframe(1.0f, key);
    }
    MotionController m;
    m.initialize(a.renderMesh, a.rig);
    m.setPoseCorrectives(correctives);
    m.holdClipPose(m.addClip({"pose", clip, false}));
    GarmentMesh out;
    m.deformMesh(a.renderMesh, out);
    return out.vertices;
}

SkeletonPose hipFlexPose(float flexDeg, float kneeDeg) {
    SkeletonPose p;
    const float f = glm::radians(flexDeg), k = glm::radians(kneeDeg);
    // Engine frame: +X = body left, +Z forward. Hip flexion (thigh forward) is a rotation about -X; knee flexion about +X.
    p.local[kLeftHip] = rotZ(ProceduralClipLibrary::kTrouserFitAbduction) * rotX(-f);
    p.local[kRightHip] = rotZ(-ProceduralClipLibrary::kTrouserFitAbduction) * rotX(-f);
    p.local[kLeftKnee] = rotX(k);
    p.local[kRightKnee] = rotX(k);
    return p;
}

// ---- 2b. asset fingerprint and per-vertex weight integrity (2026-11-22) ----------------------------------------
// SHA-256 of the vendored SMPL binaries (copied unchanged from ZD_ECN, see data/avatars/smpl/README.md). A change to any
// file fails here, so derived results (weights, midline audit, deformation metrics) are re-examined deliberately.
void testAssetFingerprint() {
    const std::pair<const char*, const char*> files[] = {
        {"v_template_f32.bin", "5f4f94e4591d86b02ac4937599c8979165bb62edc66c7770596d5753e83bf56d"},
        {"faces_u16.bin", "88fa0e2d0fc5dd0276b67696be4cf155daf3a795c96f7e7588ef8146b41b9dc2"},
        {"lbs_weights_f32.bin", "95c92eeb22c3389bcc0eb50240428aaa31a8ec0df388906a8b532fdfe88bdb02"},
        {"joint_regressor_f32.bin", "f2089490a5d137f6234b9f0e06f9154ac3aa6c9abe87ec79114d40931b30179e"},
        {"parents_i32.bin", "c4ba2def44b38051ccd8c64c04827b9d19b01ea12afc3bfaf0a988e6a7477a73"},
        {"shapedirs_10_f32.bin", "b918e909d408bfcbc32354cb5435a2d244ab909f711ac169f29c146333a1d7c4"},
        {"posedirs_207_f16.bin", "c0ce581e0bbbd1863cdc8bd3fc38b98c973a15d2532b21e01dde876684b77175"},
        {"smpl_uv_cylindrical_f32.bin", "4897fcdad14fffa51a6cfae75acf05bc6e2ca0942cb14771ff3f121f79f3b427"},
    };
    for (const auto& [name, expected] : files) {
        std::string got;
        CLO3D_CHECK(Sha256::fileHex(std::string(CLO3D_ASSET_DIR "/avatars/smpl/") + name, got));
        if (got != expected) std::printf("asset %s: sha256 %s (expected %s)\n", name, got.c_str(), expected);
        CLO3D_CHECK(got == expected);
    }
    std::puts("PASS: SMPL asset fingerprint (8 binaries, SHA-256)");
}

void testWeightIntegrity(const CharacterAsset& a) {
    const size_t nv = SmplModelData::kVertices;
    std::vector<float> raw;
    std::string err;
    CLO3D_CHECK(smpl_detail::readBinary(CLO3D_ASSET_DIR "/avatars/smpl/lbs_weights_f32.bin", nv * kSmplJointCount, raw, err));
    size_t bad = 0;
    float worstSum = 0.0f;
    for (size_t v = 0; v < nv; ++v) {
        double rawSum = 0.0;
        for (int j = 0; j < kSmplJointCount; ++j) {
            const float w = raw[v * kSmplJointCount + j];
            if (!std::isfinite(w) || w < 0.0f || w > 1.0f + 1e-6f) ++bad;
            rawSum += w;
        }
        worstSum = std::max(worstSum, static_cast<float>(std::abs(rawSum - 1.0)));
        const SkinInfluences& s = a.rig.skin[v];
        float sum = 0.0f;
        std::set<int> used;
        for (int k = 0; k < 4; ++k) {
            const float w = s.weight[k];
            if (!std::isfinite(w) || w < 0.0f || s.joint[k] >= kSmplJointCount) ++bad;
            if (k > 0 && w > s.weight[k - 1] + 1e-7f) ++bad;            // sorted, largest first
            if (w > 0.0f && !used.insert(s.joint[k]).second) ++bad;      // no duplicate influence
            sum += w;
        }
        if (std::abs(sum - 1.0f) > 1e-5f) ++bad;
    }
    std::printf("METRIC smpl_weight_integrity vertices=%zu invalid=%zu raw_row_sum_max_dev=%.2e\n", nv, bad, worstSum);
    CLO3D_CHECK(bad == 0 && worstSum < 1e-5f);
    std::puts("PASS: skin weights valid on every vertex (finite, in range, sorted, unique, normalised)");
}

// ---- 3. rigid invariance --------------------------------------------------------------------------------------
void testRigidInvariance(const CharacterAsset& a) {
    const auto& I = a.renderMesh.indices;
    const glm::quat root = glm::angleAxis(0.9f, glm::normalize(Vec3(0.4f, 1.0f, -0.3f)));
    SkeletonPose rootOnly;
    rootOnly.local[kPelvis] = root;
    rootOnly.rootOffset = Vec3(0.3f, 0.1f, -0.2f);
    const auto S0 = meshSurfaceStrain(a.renderMesh.vertices, posed(a, rootOnly), I);
    std::vector<float> devs, diffs;
    for (const auto& s : S0) { CLO3D_CHECK(!s.degenerate); devs.push_back(std::max(std::abs(s.lambda1 - 1.0f), std::abs(s.lambda2 - 1.0f))); }
    // A flexed pose with and without the same root transform.
    SkeletonPose flex = hipFlexPose(60.0f, 70.0f), flexRoot = flex;
    flexRoot.local[kPelvis] = root;
    flexRoot.rootOffset = rootOnly.rootOffset;
    const auto Sa = meshSurfaceStrain(a.renderMesh.vertices, posed(a, flex), I);
    const auto Sb = meshSurfaceStrain(a.renderMesh.vertices, posed(a, flexRoot), I);
    for (size_t t = 0; t < Sa.size(); ++t) diffs.push_back(std::max(std::abs(Sa[t].lambda1 - Sb[t].lambda1), std::abs(Sa[t].lambda2 - Sb[t].lambda2)));
    std::printf("METRIC smpl_rigid_invariance root_only_stretch_dev_p99=%.2e max=%.2e root_added_stretch_diff_p99=%.2e max=%.2e\n",
                pct(devs, 0.99), pct(devs, 1.0), pct(diffs, 0.99), pct(diffs, 1.0));
    // Exact reference: the root-only pose is x' = R (v - J0) + J0 + offset, evaluated in double precision.
    const auto P0 = posed(a, rootOnly);
    const glm::dquat rd(root);
    const glm::dvec3 J0(a.rig.restJoints[kPelvis]), off(rootOnly.rootOffset);
    double posErr = 0.0;
    for (size_t v = 0; v < P0.size(); ++v) {
        const glm::dvec3 x = rd * (glm::dvec3(a.renderMesh.vertices[v]) - J0) + J0 + off;
        posErr = std::max(posErr, glm::length(x - glm::dvec3(P0[v])));
    }
    std::printf("METRIC smpl_rigid_invariance root_only_position_error_vs_double_max_um=%.2f\n", posErr * 1e6);
    // The engine evaluates in float32: the posed positions match the exact rigid transform to a few micrometres, so the
    // residual stretch deviation (1e-4 on centimetre edges, more on sub-millimetre ones) is float rounding, not deformation.
    CLO3D_CHECK(posErr < 1e-5);
    CLO3D_CHECK(pct(devs, 0.99) < 5e-4f && pct(devs, 1.0) < 5e-3f);
    CLO3D_CHECK(pct(diffs, 0.99) < 5e-4f && pct(diffs, 1.0) < 5e-3f);
    std::puts("PASS: root rotation/translation is rigid (pose correctives do not depend on the root)");
}

// ---- 4. bilateral symmetry ------------------------------------------------------------------------------------
void testSymmetry(const CharacterAsset& a) {
    const auto& V = a.renderMesh.vertices;
    const float cx = a.rig.restJoints[kPelvis].x;   // mirror plane x = pelvis x
    auto reflect = [cx](const Vec3& p) { return Vec3(2.0f * cx - p.x, p.y, p.z); };
    std::vector<uint32_t> mirror(V.size());
    std::vector<float> templateErr(V.size());
    for (size_t v = 0; v < V.size(); ++v) {
        const Vec3 r = reflect(V[v]);
        float best = 1e9f;
        for (size_t w = 0; w < V.size(); ++w) {
            const float d = glm::length(V[w] - r);
            if (d < best) { best = d; mirror[v] = static_cast<uint32_t>(w); }
        }
        templateErr[v] = best;
    }
    // Left hip flexion + knee flexion, and the mirrored pose on the right leg. Reflection x -> -x maps rotX(t) to rotX(t)
    // and rotZ(t) to rotZ(-t), so the mirrored pose uses the same flexion angles.
    SkeletonPose L, R;
    L.local[kLeftHip] = rotZ(0.25f) * rotX(glm::radians(-60.0f));
    L.local[kLeftKnee] = rotX(glm::radians(70.0f));
    L.local[kRightHip] = rotZ(-0.25f);
    R.local[kRightHip] = rotZ(-0.25f) * rotX(glm::radians(-60.0f));
    R.local[kRightKnee] = rotX(glm::radians(70.0f));
    R.local[kLeftHip] = rotZ(0.25f);
    // Skin-weight mirror mismatch: L1 distance between a vertex's weights and its mirror vertex's weights with left/right
    // joints swapped. Large values mark vertices the asset weights asymmetrically (found at the crotch midline).
    constexpr int swap[kSmplJointCount] = {0, 2, 1, 3, 5, 4, 6, 8, 7, 9, 11, 10, 12, 14, 13, 15, 17, 16, 19, 18, 21, 20, 23, 22};
    std::vector<float> wErr(V.size());
    size_t asym = 0;
    float asymYMin = 1e9f, asymYMax = -1e9f, asymXMax = 0.0f;
    for (size_t v = 0; v < V.size(); ++v) {
        float wv[kSmplJointCount] = {}, wm[kSmplJointCount] = {};
        for (int k = 0; k < 4; ++k) { wv[a.rig.skin[v].joint[k]] += a.rig.skin[v].weight[k]; wm[swap[a.rig.skin[mirror[v]].joint[k]]] += a.rig.skin[mirror[v]].weight[k]; }
        for (int j = 0; j < kSmplJointCount; ++j) wErr[v] += std::abs(wv[j] - wm[j]);
        if (wErr[v] > 0.5f) { ++asym; asymYMin = std::min(asymYMin, V[v].y); asymYMax = std::max(asymYMax, V[v].y); asymXMax = std::max(asymXMax, std::abs(V[v].x - cx)); }
    }
    std::printf("METRIC smpl_weight_symmetry mirror_l1_p50=%.3f p99=%.3f max=%.3f vertices_over_0.5=%zu y_range=[%.3f, %.3f] max_|x-cx|_mm=%.1f crotch_y=%.3f\n",
                pct(wErr, 0.5), pct(wErr, 0.99), pct(wErr, 1.0), asym, asymYMin, asymYMax, asymXMax * 1000.0f, a.landmarks.crotchY);
    // 2026-11-22 midline audit (SMPL_AVATAR_DEFORMATION_VALIDATION.md section 4.3): the flagged vertices all lie within
    // 3.1 mm of the plane and are their OWN nearest mirror vertex, so "mirror L1" compares a vertex with its own swapped
    // weights: a mirror-map limitation at the midline, not evidence of corrupted weights. Pinned so that an asset change
    // is noticed: exactly 33 such vertices, each its own mirror, each with a coherent neighbourhood (at least 4 of its
    // neighbours dominated by the same hip), i.e. a jagged left/right boundary along the midline rather than isolated noise.
    {
        std::vector<std::set<uint32_t>> nbr(V.size());
        const auto& I = a.renderMesh.indices;
        for (size_t t = 0; t + 2 < I.size(); t += 3)
            for (int k = 0; k < 3; ++k) { nbr[I[t + k]].insert(I[t + (k + 1) % 3]); nbr[I[t + k]].insert(I[t + (k + 2) % 3]); }
        size_t selfMirror = 0, coherent = 0;
        for (size_t v = 0; v < V.size(); ++v) {
            if (wErr[v] <= 0.5f) continue;
            selfMirror += mirror[v] == v;
            const int dom = a.rig.skin[v].joint[0];
            int same = 0;
            for (uint32_t n : nbr[v]) same += a.rig.skin[n].joint[0] == dom;
            coherent += same >= 4;
        }
        std::printf("METRIC smpl_midline flagged=%zu self_mirror=%zu coherent_neighbourhood=%zu\n", asym, selfMirror, coherent);
        CLO3D_CHECK(asym == 33 && selfMirror == asym && coherent == asym);
    }
    std::vector<float> posedErr, moved;
    for (bool corr : {false, true}) {
        const auto PL = posed(a, L, corr), PR = posed(a, R, corr);
        posedErr.clear();
        moved.clear();
        std::vector<float> asymErr, offMidline;
        for (size_t v = 0; v < V.size(); ++v) {
            if (glm::length(PL[v] - V[v]) < 0.01f) continue;   // only vertices the pose moves
            moved.push_back(glm::length(PL[v] - V[v]));
            const float e = glm::length(reflect(PL[v]) - PR[mirror[v]]) - templateErr[v];
            posedErr.push_back(e);
            if (wErr[v] > 0.5f) asymErr.push_back(e);
            if (std::abs(V[v].x - cx) > 0.006f) offMidline.push_back(e);
        }
        // Away from the 6 mm midline band, where mirror vertex pairs exist, the mirrored poses agree to within the template's
        // own left/right mismatch carried over the lever arms (largest at the outer hips and feet: 18 mm without correctives,
        // 11 mm with; pairs there have matching weights). Inside the band the excess reaches 50-137 mm: the mirror map
        // pairs midline vertices with themselves, see above.
        std::printf("METRIC smpl_symmetry_off_midline correctives=%d n=%zu excess_p50_mm=%.2f p99_mm=%.2f max_mm=%.2f\n", corr ? 1 : 0,
                    offMidline.size(), pct(offMidline, 0.5) * 1000.0f, pct(offMidline, 0.99) * 1000.0f, pct(offMidline, 1.0) * 1000.0f);
        CLO3D_CHECK(pct(offMidline, 0.99) < 0.012f && pct(offMidline, 1.0) < 0.025f);
        std::printf("METRIC smpl_symmetry correctives=%d template_mirror_err_p50_mm=%.2f p99_mm=%.2f moved_vertices=%zu "
                    "posed_mirror_excess_p50_mm=%.2f p90_mm=%.2f p99_mm=%.2f max_mm=%.2f asymmetric_weight_vertices_moved=%zu excess_there_p50_mm=%.1f\n",
                    corr ? 1 : 0, pct(templateErr, 0.5) * 1000.0f, pct(templateErr, 0.99) * 1000.0f, moved.size(), pct(posedErr, 0.5) * 1000.0f,
                    pct(posedErr, 0.9) * 1000.0f, pct(posedErr, 0.99) * 1000.0f, pct(posedErr, 1.0) * 1000.0f, asymErr.size(), pct(asymErr, 0.5) * 1000.0f);
        CLO3D_CHECK(moved.size() > 500);
        // Implementation symmetry: the typical moved vertex mirrors to within 1 mm of the template's own mismatch (an
        // independent numpy LBS gives the same distribution: p50 0.3 mm, p99 64.5 mm, max 137 mm without correctives).
        // The tail is the asset: midline vertices weighted to one hip only.
        // With pose correctives the learned SMPL blend shapes add a few mm of asymmetry (measured p50 2.5 mm).
        CLO3D_CHECK(pct(posedErr, 0.5) < (corr ? 0.005f : 0.001f));
    }
    std::puts("PASS: mirrored leg poses give mirrored surfaces except at asymmetrically weighted midline vertices (reported)");
}

// Lower-body skin: triangles whose three vertices are driven mainly by the pelvis or a hip (thigh) joint.
std::vector<size_t> lowerBodyTriangles(const CharacterAsset& a) {
    std::vector<size_t> out;
    const auto& I = a.renderMesh.indices;
    for (size_t t = 0; t < I.size() / 3; ++t) {
        bool all = true;
        for (int k = 0; k < 3; ++k) {
            const int s = a.rig.vertexSegment[I[3 * t + k]];
            all = all && (s == kPelvis || s == kLeftHip || s == kRightHip);
        }
        if (all) out.push_back(t);
    }
    return out;
}

// ---- 5. clips -------------------------------------------------------------------------------------------------
void testClips(const CharacterAsset& a) {
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    const auto files = SmplMotionClip::listClips(dir);
    CLO3D_CHECK(files.size() == 11);
    const auto lower = lowerBodyTriangles(a);
    const auto& I = a.renderMesh.indices;
    const auto fit = posed(a, hipFlexPose(0.0f, 0.0f));
    for (const auto& file : files) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), a.rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        MotionController m;
        m.initialize(a.renderMesh, a.rig);
        m.setPoseCorrectives(true);
        m.holdClipPose(m.addClip(loaded.clip));
        m.setPlaying(true);
        const float dt = 1.0f / 60.0f;
        const int frames = static_cast<int>(loaded.clip.clip.durationSeconds() / dt);
        GarmentMesh cur;
        std::vector<Vec3> prev;
        size_t degenerate = 0, lowerDegenerate = 0;
        int degenerateSegment = -1, maxL1Segment = -1, minL2Segment = -1;
        std::vector<char> isLower(I.size() / 3, 0);
        for (size_t t : lower) isLower[t] = 1;
        bool finite = true;
        float maxStep = 0.0f, maxStepT = 0.0f, minL2 = 1e9f, maxL1 = 0.0f, worstP95 = 0.0f, worstT = 0.0f, worstArea95 = 0.0f, worstArea05 = 1e9f;
        for (int f = 0; f <= frames; ++f) {
            if (f > 0) m.advance(dt);
            m.deformMesh(a.renderMesh, cur);
            for (const Vec3& p : cur.vertices) finite = finite && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
            if (!prev.empty()) {
                // Per-frame motion relative to the pelvis (removes rigid root travel and turning is kept: it is real motion).
                const Vec3 dp = m.evaluation().jointPositions[kPelvis];
                float step = 0.0f;
                for (size_t v = 0; v < cur.vertices.size(); ++v) step = std::max(step, glm::length((cur.vertices[v] - dp) - prev[v]));
                if (step > maxStep) { maxStep = step; maxStepT = f * dt; }
            }
            prev = cur.vertices;
            for (Vec3& p : prev) p -= m.evaluation().jointPositions[kPelvis];
            const auto S = meshSurfaceStrain(fit, cur.vertices, I);
            std::vector<float> l1, ar;
            for (size_t t = 0; t < S.size(); ++t) {
                const int seg = a.rig.vertexSegment[I[3 * t]];
                if (S[t].degenerate) { ++degenerate; lowerDegenerate += isLower[t]; degenerateSegment = seg; continue; }
                if (S[t].lambda2 < minL2) { minL2 = S[t].lambda2; minL2Segment = seg; }
                if (S[t].lambda1 > maxL1) { maxL1 = S[t].lambda1; maxL1Segment = seg; }
            }
            for (size_t t : lower) if (!S[t].degenerate) { l1.push_back(S[t].lambda1 - 1.0f); ar.push_back(S[t].areaRatio); }
            const float p95 = pct(l1, 0.95);
            if (p95 > worstP95) { worstP95 = p95; worstT = f * dt; }
            worstArea95 = std::max(worstArea95, pct(ar, 0.95));
            worstArea05 = std::min(worstArea05, pct(ar, 0.05));
        }
        std::printf("METRIC smpl_clip clip=\"%s\" frames=%d finite=%d degenerate_triangle_frames=%zu (lower body %zu, last at %s) max_frame_step_mm=%.1f@%.2fs "
                    "body_lambda1_max=%.3f (%s) body_lambda2_min=%.3f (%s) lower_body_major_strain_p95_worst=%.3f@%.2fs lower_body_area_ratio_p05=%.3f p95=%.3f (reference: trouser fitting pose)\n",
                    loaded.clip.name.c_str(), frames, finite ? 1 : 0, degenerate, lowerDegenerate, degenerateSegment >= 0 ? kSmplJointNames[degenerateSegment] : "-",
                    maxStep * 1000.0f, maxStepT, maxL1, maxL1Segment >= 0 ? kSmplJointNames[maxL1Segment] : "-", minL2, minL2Segment >= 0 ? kSmplJointNames[minL2Segment] : "-", worstP95, worstT, worstArea05, worstArea95);
        CLO3D_CHECK(finite);
        // The garment region (pelvis and thigh skin) never collapses; collapse elsewhere (named above) is reported.
        CLO3D_CHECK(lowerDegenerate == 0);
    }
    std::puts("PASS: 11 ZD_ECN clips finite with no degenerate pelvis/thigh triangles");
}

// ---- 6. hip-flexion sweep --------------------------------------------------------------------------------------
void testHipFlexSweep(const CharacterAsset& a) {
    const auto lower = lowerBodyTriangles(a);
    const auto& I = a.renderMesh.indices;
    const auto fit = posed(a, hipFlexPose(0.0f, 0.0f));
    float prevP95 = -1.0f;
    for (const auto& [flex, knee] : std::vector<std::pair<float, float>>{{0, 0}, {15, 0}, {30, 0}, {45, 0}, {60, 0}, {90, 0}, {17, 58}, {45, 90}, {90, 110}}) {
        for (bool corr : {false, true}) {
            const auto P = posed(a, hipFlexPose(flex, knee), corr);
            const auto S = meshSurfaceStrain(fit, P, I);
            const auto Sb = meshSurfaceStrain(a.renderMesh.vertices, P, I);
            std::vector<float> l1, l2, ar, l1b, edge;
            for (size_t t : lower) {
                CLO3D_CHECK(!S[t].degenerate);
                l1.push_back(S[t].lambda1 - 1.0f);
                l2.push_back(S[t].lambda2 - 1.0f);
                ar.push_back(S[t].areaRatio);
                l1b.push_back(Sb[t].lambda1 - 1.0f);
                for (int k = 0; k < 3; ++k) {   // edge elongation (the measure used in section 14 of the boxer briefs report)
                    const uint32_t i = I[3 * t + k], j = I[3 * t + (k + 1) % 3];
                    edge.push_back(std::max(0.0f, glm::length(P[i] - P[j]) / glm::length(fit[i] - fit[j]) - 1.0f));
                }
            }
            std::printf("METRIC smpl_hip_sweep flex_deg=%.0f knee_deg=%.0f correctives=%d triangles=%zu major_strain_p50=%.3f p95=%.3f max=%.3f "
                        "minor_strain_p05=%.3f area_ratio_p05=%.3f p95=%.3f edge_elongation_p95=%.3f major_strain_p95_vs_bind=%.3f\n",
                        flex, knee, corr ? 1 : 0, lower.size(), pct(l1, 0.5), pct(l1, 0.95), pct(l1, 1.0), pct(l2, 0.05), pct(ar, 0.05), pct(ar, 0.95),
                        pct(edge, 0.95), pct(l1b, 0.95));
            if (corr && knee == 0.0f) {
                const float p95 = pct(l1, 0.95);
                if (flex == 0.0f) CLO3D_CHECK(p95 < 1e-4f);   // the reference pose itself
                CLO3D_CHECK(p95 >= prevP95 - 1e-3f);          // pure hip flexion: surface stretch does not decrease with angle
                prevP95 = p95;
            }
        }
    }
    std::puts("PASS: hip-flexion sweep (reported)");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    testAnalytic();
    const CharacterAsset smpl = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    if (!smpl.ok) { std::fprintf(stderr, "SMPL load failed: %s\n", smpl.error.c_str()); return 1; }
    CLO3D_CHECK(smpl.rig.hasPoseCorrectives());
    testAssetFingerprint();
    testSkinningData(smpl);
    testWeightIntegrity(smpl);
    testRigidInvariance(smpl);
    testSymmetry(smpl);
    testHipFlexSweep(smpl);
    testClips(smpl);
    std::puts("PASS: SMPL surface deformation suite");
    return 0;
}
