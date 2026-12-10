// SMPL self-overlap and exterior-surface diagnostic (2026-11-23, phase 9; BODY_CLOTH_CONTACT_AND_EXTERIOR_HULL_VALIDATION.md
// section F). Not a test, not registered with CTest. Reads the posed body only: no cloth, no solver.
//
// The 11 ZD_ECN clips are played as test::run() plays them (bind pose, 0.5 s crossfade, pose correctives, every frame).
// Per frame, for the production collision proxy:
//   - overlap mask (production default): triangles culled by the label-based arm/torso mask;
//   - exterior hull (opt-in, DeformableBodyCollider::setExteriorHull): triangles buried in the body by the winding number
//     (the point 1 mm outside a vertex or the centroid is inside), i.e. the skinned surface that is NOT the body's exterior;
//   - each exterior-buried vertex is assigned to its own part and to the part of the nearest exterior surface point (the
//     part it is buried under), with the depth below that surface (winding-signed closest-point distance);
//   - folds: triangles whose face normal points against all three of its vertex normals (local inversion of the skinned
//     surface; the contact normal there is unreliable);
//   - the cost of the exterior mask update.
// Parts: torso (pelvis, spine, collars), L/R arm (upper arm, forearm), L/R hand (wrist, hand), L/R leg (thigh, shin, foot),
// head (neck, head).
//
// usage: diagnostic_body_self_overlap [out=<csv>] [clips=A,B]
#include "MotionClothHarness.h"
#include <chrono>
#include <fstream>
#include <map>
#include <sstream>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

namespace {
enum Part { kTorso = 0, kArmL, kArmR, kHandL, kHandR, kLegL, kLegR, kHeadP, kParts };
const char* kPartName[kParts] = {"torso", "arm_l", "arm_r", "hand_l", "hand_r", "leg_l", "leg_r", "head"};
int partOf(int s) {
    switch (s) {
        case kLeftShoulder: case kLeftElbow: return kArmL;
        case kRightShoulder: case kRightElbow: return kArmR;
        case kLeftWrist: case kLeftHand: return kHandL;
        case kRightWrist: case kRightHand: return kHandR;
        case kLeftHip: case kLeftKnee: case kLeftAnkle: case kLeftFoot: return kLegL;
        case kRightHip: case kRightKnee: case kRightAnkle: case kRightFoot: return kLegR;
        case kNeck: case kHead: return kHeadP;
        default: return kTorso;
    }
}
} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::map<std::string, std::string> kv;
    for (int a = 1; a < argc; ++a) { const std::string s = argv[a]; const size_t eq = s.find('='); if (eq != std::string::npos) kv[s.substr(0, eq)] = s.substr(eq + 1); }
    std::vector<std::string> clipFilter;
    if (kv.count("clips")) { std::stringstream ss(kv["clips"]); std::string c; while (std::getline(ss, c, ',')) clipFilter.push_back(c); }
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    std::ofstream csv(kv.count("out") ? kv["out"] : "body_self_overlap.csv");
    csv << "clip,frame,t,overlap_culled,exterior_buried,folds,mask_ms";
    for (int a = 0; a < kParts; ++a) for (int b = 0; b < kParts; ++b) csv << ",v_" << kPartName[a] << "_in_" << kPartName[b];
    csv << "\n";

    for (const NamedClip& clip : clips) {
        if (!clipFilter.empty() && std::find(clipFilter.begin(), clipFilter.end(), clip.name) == clipFilter.end()) continue;
        DeformableBodyCollider overlap, exterior;
        CLO3D_CHECK(buildBodyCollider(overlap, body, true));
        CLO3D_CHECK(buildBodyCollider(exterior, body, true));
        exterior.setExteriorHull(true);
        std::vector<int> vPart(exterior.vertexCount());
        for (uint32_t v = 0; v < vPart.size(); ++v) vPart[v] = partOf(body.rig.vertexSegment[exterior.sourceVertices()[v]]);
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        motion.setPoseCorrectives(true);
        GarmentMesh skinned = body.renderMesh;
        motion.deformMesh(body.renderMesh, skinned);
        overlap.update(skinned.vertices); overlap.snapToCurrent();
        exterior.update(skinned.vertices); exterior.snapToCurrent();
        motion.setCrossfadeSeconds(0.5f);
        motion.setClipIndex(motion.addClip(clip));
        motion.setPlaying(true);
        const float dt = 1.0f / 60.0f;
        const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
        size_t maxOverlap = 0, maxExterior = 0, maxFolds = 0, framesBuried = 0;
        float maxExteriorT = 0.0f;
        double msSum = 0.0, msMax = 0.0;
        size_t pairMax[kParts][kParts] = {};
        float pairDepth[kParts][kParts] = {};
        size_t pairFrames[kParts][kParts] = {};
        for (int f = 0; f < frames; ++f) {
            motion.advance(dt);
            motion.deformMesh(body.renderMesh, skinned);
            overlap.update(skinned.vertices);
            const auto t0 = std::chrono::steady_clock::now();
            exterior.update(skinned.vertices);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            msSum += ms; msMax = std::max(msMax, ms);
            const float t = (f + 1) * dt;
            const size_t oc = overlap.culledTriangles(), ec = exterior.culledTriangles();
            maxOverlap = std::max(maxOverlap, oc);
            if (ec > maxExterior) { maxExterior = ec; maxExteriorT = t; }
            if (ec) ++framesBuried;
            // Buried vertices: a vertex of a culled exterior triangle whose 1 mm offset point is inside the body.
            std::vector<char> seen(exterior.vertexCount(), 0);
            size_t pair[kParts][kParts] = {};
            for (uint32_t tr = 0; tr < exterior.triangleCount(); ++tr) {
                if (!exterior.triangleCulled(tr)) continue;
                for (int k = 0; k < 3; ++k) {
                    const uint32_t v = exterior.triangleVertex(tr, k);
                    if (seen[v]) continue;
                    seen[v] = 1;
                    const Vec3 p = exterior.queryVertexPosition(v);
                    if (!exterior.insideBody(p + exterior.queryVertexNormal(v) * 0.001f)) continue;
                    const BodyContact c = exterior.closest(p);
                    if (!c.found) continue;
                    const int host = partOf(body.rig.vertexSegment[exterior.triangleRenderVertex(c.triangle, 0)]);
                    ++pair[vPart[v]][host];
                    pairDepth[vPart[v]][host] = std::max(pairDepth[vPart[v]][host], std::max(0.0f, -c.signedDistance));
                }
            }
            size_t folds = 0;
            for (uint32_t tr = 0; tr < exterior.triangleCount(); ++tr) {
                const Vec3 a = exterior.queryVertexPosition(exterior.triangleVertex(tr, 0)), b = exterior.queryVertexPosition(exterior.triangleVertex(tr, 1)),
                           c = exterior.queryVertexPosition(exterior.triangleVertex(tr, 2));
                const Vec3 n = glm::cross(b - a, c - a);
                bool against = glm::length(n) > 1e-20f;
                for (int k = 0; k < 3 && against; ++k) against = glm::dot(n, exterior.queryVertexNormal(exterior.triangleVertex(tr, k))) < 0.0f;
                folds += against;
            }
            maxFolds = std::max(maxFolds, folds);
            csv << "\"" << clip.name << "\"," << f + 1 << "," << t << "," << oc << "," << ec << "," << folds << "," << ms;
            for (int a = 0; a < kParts; ++a)
                for (int b = 0; b < kParts; ++b) {
                    csv << "," << pair[a][b];
                    pairMax[a][b] = std::max(pairMax[a][b], pair[a][b]);
                    if (pair[a][b]) ++pairFrames[a][b];
                }
            csv << "\n";
        }
        std::string pairs;
        for (int a = 0; a < kParts; ++a)
            for (int b = 0; b < kParts; ++b)
                if (pairMax[a][b]) {
                    char buf[96];
                    std::snprintf(buf, sizeof(buf), "%s%s>%s:%zu/%zuf/%.1fmm", pairs.empty() ? "" : " ", kPartName[a], kPartName[b], pairMax[a][b], pairFrames[a][b],
                                  pairDepth[a][b] * 1000.0f);
                    pairs += buf;
                }
        std::printf("BODY clip=\"%s\" frames=%d overlap_culled_max=%zu exterior_buried_max=%zu@%.2f frames_with_buried=%zu folds_max=%zu "
                    "mask_ms_mean=%.1f mask_ms_max=%.1f pairs(own>host:max_vertices/frames/max_depth)=%s\n",
                    clip.name.c_str(), frames, maxOverlap, maxExterior, maxExteriorT, framesBuried, maxFolds, msSum / std::max(frames, 1), msMax,
                    pairs.empty() ? "none" : pairs.c_str());
    }
    return 0;
}
