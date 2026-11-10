// Geometry diagnostic of the body collision proxy (SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md). Not a test and not
// registered with CTest. It reads the posed SMPL body only: no cloth, no solver.
//
//   diagnostic_body_collision_geometry [--clips a,b,...] [--every N] [--validate CLIP:FRAME] [--box MM] [--out FILE]
//
// 1. Topology of the collision proxy: boundary / non-manifold edges, orientation consistency, components.
// 2. Per clip and frame: self-intersection depth of the arms in the torso, the hands and forearms in the legs, and of
//    hull triangles culled by the overlap mask (DeformableBodyCollider::configureOverlapParts). Depth is the largest
//    distance of a vertex of one part inside the surface of the other (sign from the part's interpolated normals).
// 3. --validate: around the deepest arm-in-torso vertex of that frame, a grid of points is classified against a
//    reference union boundary (dense surface samples of torso and arm that are not inside the other part) and against
//    the production hull (collider.closest). Reports sign disagreement, distance error and normal angle.
#include "MotionClothHarness.h"
#include <chrono>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#ifndef CLO3D_ASSET_DIR
#error "CLO3D_ASSET_DIR must be defined by CMake"
#endif

using namespace clo3d;
using namespace clo3d::test;

namespace {

enum Part { kPTorso = 1, kPArmL = 2, kPArmR = 3, kPLeg = 4, kPHead = 5, kPOther = 0 };
int partOf(int s) {
    switch (s) {
        case kPelvis: case kSpine1: case kSpine2: case kSpine3: case kLeftCollar: case kRightCollar: return kPTorso;
        case kLeftShoulder: case kLeftElbow: case kLeftWrist: case kLeftHand: return kPArmL;
        case kRightShoulder: case kRightElbow: case kRightWrist: case kRightHand: return kPArmR;
        case kLeftHip: case kRightHip: case kLeftKnee: case kRightKnee: case kLeftAnkle: case kRightAnkle: case kLeftFoot: case kRightFoot: return kPLeg;
        case kNeck: case kHead: return kPHead;
        default: return kPOther;
    }
}
bool isHandSeg(int s) { return s == kLeftWrist || s == kRightWrist || s == kLeftHand || s == kRightHand; }
bool isForearmSeg(int s) { return s == kLeftElbow || s == kRightElbow; }

struct PartCollider {
    DeformableBodyCollider c;
    std::vector<char> rimVertex;   // render vertex on the part's open boundary
};

// Triangle part = the part shared by at least two corners (else none).
int triPart(const CharacterAsset& b, size_t t) {
    const int a = partOf(b.rig.vertexSegment[b.renderMesh.indices[3 * t]]), c = partOf(b.rig.vertexSegment[b.renderMesh.indices[3 * t + 1]]),
              d = partOf(b.rig.vertexSegment[b.renderMesh.indices[3 * t + 2]]);
    if (a == c || a == d) return a;
    if (c == d) return c;
    return -1;
}

void buildPart(PartCollider& pc, const CharacterAsset& b, int part) {
    const size_t nt = b.renderMesh.indices.size() / 3;
    std::vector<char> inc(nt, 0);
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    for (size_t t = 0; t < nt; ++t) {
        if (triPart(b, t) != part) continue;
        inc[t] = 1;
        for (int k = 0; k < 3; ++k) {
            uint32_t u = b.renderMesh.indices[3 * t + k], v = b.renderMesh.indices[3 * t + (k + 1) % 3];
            if (u > v) std::swap(u, v);
            ++edges[{u, v}];
        }
    }
    pc.c.build(b.renderMesh, inc);
    pc.rimVertex.assign(b.renderMesh.vertices.size(), 0);
    for (const auto& e : edges) if (e.second == 1) { pc.rimVertex[e.first.first] = 1; pc.rimVertex[e.first.second] = 1; }
}

bool onRim(const PartCollider& pc, const BodyContact& h) {
    for (int k = 0; k < 3; ++k) if (pc.rimVertex[pc.c.triangleRenderVertex(h.triangle, k)]) return true;
    return false;
}

void topology(const CharacterAsset& b, const DeformableBodyCollider& col) {
    std::map<std::pair<uint32_t, uint32_t>, std::pair<int, int>> e;   // undirected edge -> (count u<v direction, count v<u)
    const size_t nt = col.triangleCount();
    for (uint32_t t = 0; t < nt; ++t)
        for (int k = 0; k < 3; ++k) {
            const uint32_t u = col.triangleRenderVertex(t, k), v = col.triangleRenderVertex(t, (k + 1) % 3);
            auto& c = e[{std::min(u, v), std::max(u, v)}];
            (u < v ? c.first : c.second)++;
        }
    size_t boundary = 0, nonManifold = 0, misoriented = 0;
    for (const auto& kv : e) {
        const int n = kv.second.first + kv.second.second;
        if (n == 1) ++boundary;
        else if (n > 2) ++nonManifold;
        else if (kv.second.first != 1) ++misoriented;
    }
    // Components by vertex union-find.
    std::vector<uint32_t> parent(b.renderMesh.vertices.size());
    for (uint32_t i = 0; i < parent.size(); ++i) parent[i] = i;
    std::function<uint32_t(uint32_t)> find = [&](uint32_t x) { while (parent[x] != x) x = parent[x] = parent[parent[x]]; return x; };
    for (const auto& kv : e) parent[find(kv.first.first)] = find(kv.first.second);
    std::set<uint32_t> roots;
    for (uint32_t t = 0; t < nt; ++t) roots.insert(find(col.triangleRenderVertex(t, 0)));
    const long long V = static_cast<long long>(col.vertexCount()), E = static_cast<long long>(e.size()), F = static_cast<long long>(nt);
    std::printf("TOPOLOGY proxy_vertices=%lld triangles=%lld edges=%lld boundary_edges=%zu non_manifold_edges=%zu misoriented_edges=%zu components=%zu euler=%lld\n",
                V, F, E, boundary, nonManifold, misoriented, roots.size(), V - E + F);
    // Signed volume (positive = outward normals) and triangle size.
    double vol = 0.0, edgeSum = 0.0;
    float edgeMax = 0.0f;
    for (uint32_t t = 0; t < nt; ++t) {
        const glm::dvec3 a(b.renderMesh.vertices[col.triangleRenderVertex(t, 0)]), c(b.renderMesh.vertices[col.triangleRenderVertex(t, 1)]),
            d(b.renderMesh.vertices[col.triangleRenderVertex(t, 2)]);
        vol += glm::dot(a, glm::cross(c, d)) / 6.0;
        for (const auto& pq : {std::make_pair(a, c), std::make_pair(c, d), std::make_pair(d, a)}) {
            const float l = static_cast<float>(glm::length(pq.first - pq.second));
            edgeSum += l; edgeMax = std::max(edgeMax, l);
        }
    }
    std::printf("TOPOLOGY signed_volume_l=%.2f mean_edge_mm=%.2f max_edge_mm=%.2f\n", vol * 1000.0, edgeSum / (3.0 * nt) * 1000.0, edgeMax * 1000.0f);
    // Mean edge length by part (collision resolution where cloth meets it).
    std::map<int, std::pair<double, int>> byPart;
    for (size_t t = 0; t < b.renderMesh.indices.size() / 3; ++t) {
        const int p = triPart(b, t);
        const Vec3 a = b.renderMesh.vertices[b.renderMesh.indices[3 * t]], c = b.renderMesh.vertices[b.renderMesh.indices[3 * t + 1]];
        byPart[p].first += glm::length(a - c); byPart[p].second++;
    }
    for (const auto& kv : byPart) std::printf("TOPOLOGY part=%d triangles=%d mean_edge_mm=%.2f\n", kv.first, kv.second.second, kv.second.first / kv.second.second * 1000.0);
}

struct Burial { float depth = 0.0f; int count = 0; uint32_t vertex = UINT32_MAX; };

// Largest depth of vertices of `from` (render vertex list) inside `into`, ignoring vertices whose closest point is on the
// open rim of `into` (sign unreliable) and junction vertices of `from` carrying skin weight of `into`'s part.
Burial burial(const std::vector<Vec3>& P, const std::vector<uint32_t>& from, const PartCollider& into, float reach) {
    Burial b;
    for (uint32_t v : from) {
        const BodyContact h = into.c.closest(P[v], reach);
        if (!h.found || h.signedDistance >= 0.0f || onRim(into, h)) continue;
        ++b.count;
        if (-h.signedDistance > b.depth) { b.depth = -h.signedDistance; b.vertex = v; }
    }
    return b;
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::set<std::string> only;
    int every = 1;
    std::string validateClip; int validateFrame = -1; float boxMm = 60.0f;
    std::string outPath;
    bool bench = false, interpError = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto next = [&]() -> std::string { if (i + 1 >= argc) { std::printf("missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--clips") { std::stringstream ss(next()); std::string s; while (std::getline(ss, s, ',')) only.insert(s); }
        else if (a == "--every") every = std::max(1, std::stoi(next()));
        else if (a == "--validate") { const std::string v = next(); const size_t c = v.rfind(':'); validateClip = v.substr(0, c); validateFrame = std::stoi(v.substr(c + 1)); }
        else if (a == "--box") boxMm = std::stof(next());
        else if (a == "--out") outPath = next();
        else if (a == "--bench") bench = true;
        else if (a == "--interp-error") interpError = true;
        else { std::printf("unknown argument %s\n", a.c_str()); return 2; }
    }
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok && body.rig.hasPoseCorrectives());
    DeformableBodyCollider hull;
    CLO3D_CHECK(buildBodyCollider(hull, body, true));
    topology(body, hull);

    PartCollider torso, armL, armR, leg, head;
    buildPart(torso, body, kPTorso); buildPart(armL, body, kPArmL); buildPart(armR, body, kPArmR); buildPart(leg, body, kPLeg); buildPart(head, body, kPHead);
    std::vector<uint32_t> vArmL, vArmR, vHand, vFore, vTorso;
    for (uint32_t v = 0; v < body.renderMesh.vertices.size(); ++v) {
        const int s = body.rig.vertexSegment[v];
        // Arm vertices carrying any torso skin weight are the blend zone at the shoulder: excluded from burial.
        float torsoWeight = 0.0f;
        for (int k = 0; k < 4; ++k) if (partOf(body.rig.skin[v].joint[k]) == kPTorso) torsoWeight += body.rig.skin[v].weight[k];
        if (partOf(s) == kPArmL && torsoWeight <= 0.02f) vArmL.push_back(v);
        if (partOf(s) == kPArmR && torsoWeight <= 0.02f) vArmR.push_back(v);
        if (isHandSeg(s)) vHand.push_back(v);
        if (isForearmSeg(s)) vFore.push_back(v);
        if (partOf(s) == kPTorso) vTorso.push_back(v);
    }
    std::printf("PARTS arm_l=%zu arm_r=%zu hand=%zu forearm=%zu torso=%zu (vertices, blend zone excluded from arms)\n", vArmL.size(), vArmR.size(), vHand.size(), vFore.size(), vTorso.size());

    if (interpError) {
        // Collider interpolation error: the collider places substeps on the straight line between the frame poses
        // (DeformableBodyCollider::setInterpolation). The true skinned pose at the half frame is compared with that
        // midpoint, per clip (worst vertex, and the 99th percentile of the per-frame worst).
        const std::vector<NamedClip> iclips = loadZdecnClips(body);
        for (const NamedClip& clip : iclips) {
            MotionController m;
            m.initialize(body.renderMesh, body.rig);
            m.holdClipPose(MotionController::kAPoseClip);
            m.setCrossfadeSeconds(0.5f);
            m.setClipIndex(m.addClip(clip));
            m.setPlaying(true);
            const float dt = 1.0f / 60.0f;
            const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
            GarmentMesh a = body.renderMesh, mid = body.renderMesh, b = body.renderMesh;
            m.deformMesh(body.renderMesh, a);
            std::vector<float> worst;
            float maxErr = 0.0f, maxArm = 0.0f;
            for (int f = 0; f < frames; ++f) {
                m.advance(0.5f * dt); m.deformMesh(body.renderMesh, mid);
                m.advance(0.5f * dt); m.deformMesh(body.renderMesh, b);
                float w = 0.0f;
                for (size_t v = 0; v < a.vertices.size(); ++v) {
                    const float e = glm::length(0.5f * (a.vertices[v] + b.vertices[v]) - mid.vertices[v]);
                    w = std::max(w, e);
                    if (partOf(body.rig.vertexSegment[v]) == kPArmL || partOf(body.rig.vertexSegment[v]) == kPArmR) maxArm = std::max(maxArm, e);
                }
                worst.push_back(w);
                maxErr = std::max(maxErr, w);
                a = b;
            }
            std::sort(worst.begin(), worst.end());
            std::printf("INTERP clip=\"%s\" frames=%d max_mm=%.3f p99_mm=%.3f median_mm=%.3f arm_max_mm=%.3f\n", clip.name.c_str(), frames, maxErr * 1000.0f,
                        worst[std::min(worst.size() - 1, size_t(0.99 * worst.size()))] * 1000.0f, worst[worst.size() / 2] * 1000.0f, maxArm * 1000.0f);
        }
        return 0;
    }
    if (bench) {
        // Cost of the per-frame hull update (label-based overlap mask vs winding-number exterior hull) and of one inside test.
        const std::vector<NamedClip> bclips = loadZdecnClips(body);
        MotionController m;
        m.initialize(body.renderMesh, body.rig);
        m.holdClipPose(MotionController::kAPoseClip);
        m.setCrossfadeSeconds(0.5f);
        m.setClipIndex(m.addClip(bclips[0]));
        m.setPlaying(true);
        std::vector<std::vector<Vec3>> poses;
        GarmentMesh posed = body.renderMesh;
        for (int f = 0; f < 60; ++f) { m.advance(1.0f / 60.0f); m.deformMesh(body.renderMesh, posed); poses.push_back(posed.vertices); }
        {
            DeformableBodyCollider a, b;
            buildBodyCollider(a, body, true); buildBodyCollider(b, body, true);
            b.setVertexRegions({});
            a.setExteriorHull(true); b.setExteriorHull(true);
            a.update(poses.back()); b.update(poses.back());
            std::map<int, int> missed;
            for (uint32_t t = 0; t < a.triangleCount(); ++t)
                if (b.triangleCulled(t) && !a.triangleCulled(t)) {
                    int segs[3];
                    for (int k = 0; k < 3; ++k) segs[k] = body.rig.vertexSegment[a.triangleRenderVertex(t, k)];
                    ++missed[segs[0] * 100 + segs[1]];
                }
            for (const auto& kv : missed) std::printf("MISSED segments=%d/%d triangles=%d\n", kv.first / 100, kv.first % 100, kv.second);
        }
        for (int mode = 0; mode < 3; ++mode) {
            DeformableBodyCollider c;
            buildBodyCollider(c, body, true);
            if (mode == 2) c.setVertexRegions({});
            if (mode >= 1) c.setExteriorHull(true);
            const auto t0 = std::chrono::steady_clock::now();
            for (const auto& p : poses) c.update(p);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / poses.size();
            size_t inside = 0;
            const auto t1 = std::chrono::steady_clock::now();
            for (int k = 0; k < 20000; ++k) inside += c.insideBody(poses.back()[k % poses.back().size()] + Vec3(0.0f, 0.0f, 0.002f * (k % 7)));
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t1).count() / 20000.0;
            std::printf("BENCH hull=%s update_ms=%.2f inside_test_us=%.2f culled=%zu (%zu inside of 20000)\n", mode == 0 ? "overlap" : (mode == 1 ? "exterior" : "exterior_all_vertices"), ms, us, c.culledTriangles(), inside);
        }
        return 0;
    }
    std::ofstream csv;
    if (!outPath.empty()) {
        csv.open(outPath);
        csv << "clip,frame,t,arm_in_torso_mm,arm_in_torso_n,torso_in_arm_mm,torso_in_arm_n,hand_in_leg_mm,hand_in_leg_n,fore_in_leg_mm,fore_in_leg_n,culled,exposed_buried,exposed_buried_depth_mm\n";
    }
    const std::vector<NamedClip> clips = loadZdecnClips(body);
    CLO3D_CHECK(clips.size() == 11);
    if (!validateClip.empty()) {
        bool found = false;
        for (const auto& c : clips) found = found || c.name == validateClip;
        if (!found) { std::printf("unknown clip %s\n", validateClip.c_str()); return 2; }
    }
    for (const std::string& o : only) {
        bool found = false;
        for (const auto& c : clips) found = found || c.name == o;
        if (!found) { std::printf("unknown clip %s\n", o.c_str()); return 2; }
    }
    MotionController aPose;
    aPose.initialize(body.renderMesh, body.rig);
    const int fitPose = MotionController::kAPoseClip;

    for (const NamedClip& clip : clips) {
        if (!only.empty() && !only.count(clip.name) && clip.name != validateClip) continue;
        // Same playback as MotionClothHarness::run (fit pose, 0.5 s crossfade into the clip, 60 Hz).
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        motion.holdClipPose(fitPose);
        const int index = motion.addClip(clip);
        motion.setCrossfadeSeconds(0.5f);
        motion.setClipIndex(index);
        motion.setPlaying(true);
        const float dt = 1.0f / 60.0f;
        const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
        GarmentMesh posed = body.renderMesh;
        Burial worstAT, worstTA, worstHL, worstFL;
        int worstATFrame = 0, worstHLFrame = 0;
        size_t culledMax = 0, exposedMax = 0;
        float exposedDepthMax = 0.0f;
        for (int f = 0; f < frames; ++f) {
            motion.advance(dt);
            if ((f + 1) % every != 0 && f + 1 != validateFrame) continue;
            motion.deformMesh(body.renderMesh, posed);
            const auto& P = posed.vertices;
            for (PartCollider* pc : {&torso, &armL, &armR, &leg, &head}) { pc->c.update(P); pc->c.snapToCurrent(); }
            hull.update(P); hull.snapToCurrent();
            hull.updateOverlapMask();
            Burial at = burial(P, vArmL, torso, 0.08f), at2 = burial(P, vArmR, torso, 0.08f);
            if (at2.depth > at.depth) at = Burial{at2.depth, at.count + at2.count, at2.vertex}; else at.count += at2.count;
            Burial ta = burial(P, vTorso, armL, 0.08f), ta2 = burial(P, vTorso, armR, 0.08f);
            if (ta2.depth > ta.depth) ta = Burial{ta2.depth, ta.count + ta2.count, ta2.vertex}; else ta.count += ta2.count;
            const Burial hl = burial(P, vHand, leg, 0.08f), fl = burial(P, vFore, leg, 0.08f);
            const size_t culled = hull.culledTriangles();
            culledMax = std::max(culledMax, culled);
            // Buried surface the hull still exposes: torso/arm triangles not culled whose centroid lies more than 2 mm
            // inside the other part (by that part's own surface).
            size_t exposed = 0;
            float exposedDepth = 0.0f;
            for (uint32_t t = 0; t < hull.triangleCount(); ++t) {
                if (hull.triangleCulled(t)) continue;
                int pv[3];
                for (int k = 0; k < 3; ++k) pv[k] = partOf(body.rig.vertexSegment[hull.triangleRenderVertex(t, k)]);
                const int tp = (pv[0] == pv[1] || pv[0] == pv[2]) ? pv[0] : (pv[1] == pv[2] ? pv[1] : -1);
                if (tp != kPTorso && tp != kPArmL && tp != kPArmR) continue;
                const Vec3 c = (hull.triangleQueryVertex(t, 0) + hull.triangleQueryVertex(t, 1) + hull.triangleQueryVertex(t, 2)) / 3.0f;
                const PartCollider* others[2] = {tp == kPTorso ? &armL : &torso, tp == kPTorso ? &armR : nullptr};
                for (const PartCollider* o : others) {
                    if (!o) continue;
                    const BodyContact h = o->c.closest(c, 0.08f);
                    if (h.found && h.signedDistance < -0.002f && !onRim(*o, h)) { ++exposed; exposedDepth = std::max(exposedDepth, -h.signedDistance); break; }
                }
            }
            exposedMax = std::max(exposedMax, exposed);
            exposedDepthMax = std::max(exposedDepthMax, exposedDepth);
            if (at.depth > worstAT.depth) { worstAT = at; worstATFrame = f + 1; }
            if (ta.depth > worstTA.depth) worstTA = ta;
            if (hl.depth > worstHL.depth) { worstHL = hl; worstHLFrame = f + 1; }
            if (fl.depth > worstFL.depth) worstFL = fl;
            if (csv) csv << '"' << clip.name << "\"," << f + 1 << ',' << (f + 1) * dt << ',' << at.depth * 1000 << ',' << at.count << ',' << ta.depth * 1000 << ','
                         << ta.count << ',' << hl.depth * 1000 << ',' << hl.count << ',' << fl.depth * 1000 << ',' << fl.count << ',' << culled << ',' << exposed << ',' << exposedDepth * 1000 << '\n';

            if (clip.name != validateClip || f + 1 != validateFrame) continue;
            // ---- Hull validation around the deepest arm-in-torso vertex of this frame ----
            const bool left = at.vertex != UINT32_MAX && partOf(body.rig.vertexSegment[at.vertex]) == kPArmL;
            const PartCollider& arm = left ? armL : armR;
            const Vec3 centre = at.vertex != UINT32_MAX ? P[at.vertex] : Vec3(0.0f);
            const float half = boxMm / 1000.0f;
            // Reference union boundary: dense samples of torso and arm surfaces in the box, kept if not inside the other.
            std::vector<Vec3> refPts;
            const auto sampleSurface = [&](const PartCollider& self, const PartCollider& other) {
                const int n = 8;
                for (uint32_t t = 0; t < self.c.triangleCount(); ++t) {
                    const Vec3 a = self.c.triangleQueryVertex(t, 0), b = self.c.triangleQueryVertex(t, 1), c = self.c.triangleQueryVertex(t, 2);
                    const Vec3 lo = glm::min(glm::min(a, b), c), hi = glm::max(glm::max(a, b), c);
                    if (glm::any(glm::lessThan(hi, centre - Vec3(half + 0.03f))) || glm::any(glm::greaterThan(lo, centre + Vec3(half + 0.03f)))) continue;
                    for (int i = 0; i <= n; ++i)
                        for (int j = 0; i + j <= n; ++j) {
                            const Vec3 q = a + (b - a) * (float(i) / n) + (c - a) * (float(j) / n);
                            const BodyContact h = other.c.closest(q, 0.1f);
                            if (h.found && h.signedDistance < 0.0f && !onRim(other, h)) continue;   // buried in the other part
                            refPts.push_back(q);
                        }
                }
            };
            sampleSurface(torso, arm);
            sampleSurface(arm, torso);
            int samples = 0, skipped = 0, signMismatch = 0, insideRef = 0, insideHull = 0, farSide = 0;
            std::vector<float> errOut, errIn, angle;
            const int g = static_cast<int>(boxMm / 5.0f);
            for (int i = -g; i <= g; ++i)
                for (int j = -g; j <= g; ++j)
                    for (int k = -g; k <= g; ++k) {
                        const Vec3 p = centre + Vec3(i, j, k) * 0.005f;
                        const BodyContact ht = torso.c.closest(p, 0.2f), ha = arm.c.closest(p, 0.2f);
                        if (!ht.found || !ha.found || onRim(torso, ht) || onRim(arm, ha)) { ++skipped; continue; }
                        ++samples;
                        const bool inRef = ht.signedDistance < 0.0f || ha.signedDistance < 0.0f;
                        float nearest = std::numeric_limits<float>::max();
                        Vec3 nearestPt(0.0f);
                        for (const Vec3& q : refPts) { const float d = glm::length(p - q); if (d < nearest) { nearest = d; nearestPt = q; } }
                        const float refSigned = inRef ? -nearest : std::min(ht.signedDistance, ha.signedDistance);
                        if (std::abs(refSigned) > 0.02f) { --samples; continue; }   // only the band cloth can occupy
                        const BodyContact hh = hull.closest(p);
                        if (!hh.found) continue;
                        const bool inHull = hh.signedDistance < 0.0f;
                        insideRef += inRef; insideHull += inHull;
                        if (inRef != inHull) ++signMismatch;
                        (inRef ? errIn : errOut).push_back(std::abs(hh.signedDistance - refSigned));
                        if (!inRef && nearest > 0.002f) angle.push_back(glm::degrees(std::acos(std::clamp(glm::dot(hh.normal, glm::normalize(p - nearestPt)), -1.0f, 1.0f))));
                        // Expelled to the far side: inside the union, between arm and torso (closer to the torso's surface
                        // than the arm's outer face would suggest), and the hull's nearest point is on an arm triangle
                        // whose normal points away from the torso.
                        if (inRef) {
                            const int seg = body.rig.vertexSegment[hull.triangleRenderVertex(hh.triangle, 0)];
                            if (partOf(seg) == kPArmL || partOf(seg) == kPArmR) {
                                const BodyContact back = torso.c.closest(hh.point, 0.3f);
                                if (back.found && glm::dot(hh.normal, back.point - hh.point) < 0.0f && ht.signedDistance < 0.0f) ++farSide;
                            }
                        }
                    }
            const auto pct = [](std::vector<float> v, float q) { if (v.empty()) return 0.0f; std::sort(v.begin(), v.end()); return v[std::min(v.size() - 1, size_t(q * v.size()))]; };
            std::printf("VALIDATE clip=\"%s\" frame=%d arm=%s centre_burial_mm=%.1f box_mm=%.0f ref_points=%zu samples=%d skipped_rim=%d inside_ref=%d inside_hull=%d sign_mismatch=%d "
                        "err_out_p50_mm=%.2f err_out_p95_mm=%.2f err_out_max_mm=%.2f err_in_p50_mm=%.2f err_in_p95_mm=%.2f err_in_max_mm=%.2f normal_deg_p50=%.1f normal_deg_p95=%.1f "
                        "inside_torso_expelled_to_outer_arm=%d\n",
                        clip.name.c_str(), f + 1, left ? "left" : "right", at.depth * 1000, boxMm, refPts.size(), samples, skipped, insideRef, insideHull, signMismatch,
                        pct(errOut, 0.5f) * 1000, pct(errOut, 0.95f) * 1000, pct(errOut, 1.0f) * 1000, pct(errIn, 0.5f) * 1000, pct(errIn, 0.95f) * 1000,
                        pct(errIn, 1.0f) * 1000, pct(angle, 0.5f), pct(angle, 0.95f), farSide);
        }
        std::printf("CLIP \"%s\" frames=%d arm_in_torso_max_mm=%.1f@%d torso_in_arm_max_mm=%.1f hand_in_leg_max_mm=%.1f@%d forearm_in_leg_max_mm=%.1f culled_max=%zu exposed_buried_max=%zu exposed_buried_depth_max_mm=%.1f\n",
                    clip.name.c_str(), frames, worstAT.depth * 1000, worstATFrame, worstTA.depth * 1000, worstHL.depth * 1000, worstHLFrame, worstFL.depth * 1000, culledMax,
                    exposedMax, exposedDepthMax * 1000);
    }
    return 0;
}
