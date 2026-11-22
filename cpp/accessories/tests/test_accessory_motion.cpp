// Accessories under every ZD_ECN clip (ACCESSORIES_MOTION_MATRIX.md): every frame, against the skinned SMPL body WITH pose correctives.
// Rigid and skinned accessories are a pure function of the pose; the necklace is simulated. This measures attachment and contact under
// articulation; it is not a physical calibration.
//
// Declared limits, fixed before the first motion measurement (ACCESSORIES_VALIDATION.md):
//   penetration  - deepest accessory vertex inside its body region: spectacles 1 mm, ring 1 mm, cap 2 mm, watch 2 mm, necklace 2 mm,
//                  bangle 1 mm (bangle limits, penetration 1 mm and attachment 3 mm, declared in the second session before its first motion run)
//                  (necklace: particle surface, i.e. distance minus link radius)
//   attachment   - SurfaceTracker error (accessory point vs the skin it was fitted to, in the accessory frame): spectacles 2 mm, ring 1 mm,
//                  cap 3 mm, watch case 3 mm
//   lug gap      - watch strap end vs its lug on the rigid case: 2 mm
//   chain        - link strain 2 %; pendant bail strain 2 %
//   non-finite   - any non-finite position: hard failure, never named
// A clip that exceeds a limit is reported with its metric. Each exceedance must be listed in kKnown ("product clip metric") with its
// measured value in ACCESSORIES_MOTION_MATRIX.md; an unnamed exceedance fails the test; a named one that no longer occurs is reported stale.
#include "accessories/AccessoryFactory.h"
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "avatar/SmplMotionClip.h"
#include "core/TestCheck.h"
#include <chrono>
#include <cstdio>
#include <set>

using namespace clo3d;

namespace {
const std::set<std::string> kKnown = {
#include "accessory_motion_known_limitations.inc"
};

struct Limits { float penetration, attachment; };
Limits limitsFor(AccessoryKind k) {
    switch (k) {
        case AccessoryKind::Spectacles: return {0.001f, 0.002f};
        case AccessoryKind::Ring: return {0.001f, 0.001f};
        case AccessoryKind::Cap: return {0.002f, 0.003f};
        case AccessoryKind::Wristwatch: return {0.002f, 0.003f};
        case AccessoryKind::Necklace: return {0.002f, 0.0f};
        case AccessoryKind::Bangle: return {0.001f, 0.003f};   // declared before the first bangle motion run (second session)
        default: return {0.0f, 0.0f};
    }
}
constexpr float kLugGap = 0.002f, kStrain = 0.02f;

struct ClipResult {
    float penetration = 0.0f, attachment = 0.0f, lugGap = 0.0f, strain = 0.0f, dropMin = 1e9f, dropMax = -1e9f, boundaryMargin = 1e9f;
    std::string penPart, attachLabel;
    size_t penetratingFrames = 0;
    bool finite = true;
    int frames = 0;
    double updateUs = 0.0, measureUs = 0.0;
};

std::vector<AccessoryDefinition> productsFor(const std::string& key) {
    using K = AccessoryKind; using S = AccessorySide;
    if (key == "spectacles") return {AccessoryDefinition::make(K::Spectacles)};
    if (key == "wristwatch_left") return {AccessoryDefinition::make(K::Wristwatch, S::Left)};
    if (key == "wristwatch_right") return {AccessoryDefinition::make(K::Wristwatch, S::Right)};
    if (key == "ring_left") { auto d = AccessoryDefinition::make(K::Ring, S::Left); d.ring.style = RingStyle::StoneSet; return {d}; }
    if (key == "ring_right") return {AccessoryDefinition::make(K::Ring, S::Right)};
    if (key == "necklace") return {AccessoryDefinition::make(K::Necklace)};
    if (key == "cap") return {AccessoryDefinition::make(K::Cap)};
    if (key == "bangle_left") return {AccessoryDefinition::make(K::Bangle, S::Left)};
    if (key == "bangle_right") return {AccessoryDefinition::make(K::Bangle, S::Right)};
    if (key == "combined")
        return {AccessoryDefinition::make(K::Spectacles), AccessoryDefinition::make(K::Wristwatch, S::Left), AccessoryDefinition::make(K::Ring, S::Right),
                AccessoryDefinition::make(K::Necklace), AccessoryDefinition::make(K::Cap)};
    return {};
}
std::string label(const AccessoryDefinition& d) {
    std::string s = accessoryKindKey(d.kind);
    if (d.kind == AccessoryKind::Wristwatch || d.kind == AccessoryKind::Ring || d.kind == AccessoryKind::Bangle) s += std::string("_") + accessorySideKey(d.side);
    return s;
}
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string key = argc > 1 ? argv[1] : "spectacles";
    const std::vector<AccessoryDefinition> defs = productsFor(key);
    CLO3D_CHECK(!defs.empty());
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    const std::string dir = CLO3D_ASSET_DIR "/motions/zdecn";
    std::vector<NamedClip> clips;
    for (const std::string& file : SmplMotionClip::listClips(dir)) {
        auto loaded = SmplMotionClip::load(dir + "/" + file, SmplMotionClip::displayName(file), body.rig.restJoints);
        CLO3D_CHECK(loaded.ok);
        clips.push_back(std::move(loaded.clip));
    }
    CLO3D_CHECK(clips.size() == 11);

    // Build once (fitted state); each clip starts from a fresh copy so clips are independent.
    std::vector<WornAccessory> fitted;
    for (const AccessoryDefinition& d : defs) {
        const auto t0 = std::chrono::steady_clock::now();
        fitted.push_back(AccessoryFactory::build(d, body.renderMesh, body.rig));
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (!fitted.back().ok()) std::printf("build error: %s\n", fitted.back().assembly.error.c_str());
        CLO3D_CHECK(fitted.back().ok());
        std::printf("BUILD %-18s %6.0f ms  parts=%zu vertices=%zu triangles=%zu trackers=%zu%s\n", label(d).c_str(), ms, fitted.back().assembly.parts.size(),
                    fitted.back().assembly.vertexCount(), fitted.back().assembly.triangleCount(), fitted.back().assembly.trackers.size(),
                    d.kind == AccessoryKind::Necklace ? (" links=" + std::to_string(fitted.back().chain.links)).c_str() : "");
    }
    // Cross-accessory clearance in the fitted state (combined outfit only): accessories are not layered against each other.
    if (defs.size() > 1) {
        for (size_t a = 0; a < fitted.size(); ++a)
            for (size_t b = a + 1; b < fitted.size(); ++b) {
                float best = 1e9f;
                for (const AccessoryPart& pa : fitted[a].assembly.parts)
                    for (const AccessoryPart& pb : fitted[b].assembly.parts) {
                        if (pa.posed.vertices.empty() || pb.posed.vertices.empty()) continue;
                        DeformableBodyCollider c;
                        if (!c.build(pb.posed)) continue;
                        // The sign of an open accessory mesh is meaningful only near it: trust it within 10 mm.
                        for (const Vec3& v : pa.posed.vertices) {
                            const BodyContact h = c.closest(v, 0.01f);
                            if (h.found) best = std::min(best, h.signedDistance);
                        }
                    }
                if (best < 0.01f) std::printf("CROSS %s vs %s: closest approach %.2f mm (negative: interpenetrating; no accessory-accessory layering)\n",
                                              label(defs[a]).c_str(), label(defs[b]).c_str(), best * 1e3f);
            }
    }

    std::set<std::string> seen;
    int unnamed = 0;
    const char* only = std::getenv("ACCESSORY_MOTION_CLIP");
    double totalUpdateUs = 0.0; long totalFrames = 0;
    for (const NamedClip& clip : clips) {
        if (only && clip.name != only) continue;
        std::vector<WornAccessory> worn = fitted;
        // Measurement regions: the FULL contact segments, independent of any runtime neighbourhood an accessory uses for its own contact.
        std::vector<BodyRegion> measureRegion(worn.size());
        for (size_t k = 0; k < worn.size(); ++k) CLO3D_CHECK(measureRegion[k].build(body.renderMesh, body.rig, worn[k].assembly.contactJoints));
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        // Diagnostics only: plain LBS, to separate binding error from SMPL pose-corrective deformation. The gated run keeps correctives on.
        if (std::getenv("ACCESSORY_MOTION_NO_CORRECTIVES")) motion.setPoseCorrectives(false);
        GarmentMesh skinned = body.renderMesh;
        const int index = motion.addClip(clip);
        motion.setCrossfadeSeconds(0.5f);
        motion.setClipIndex(index);
        motion.setPlaying(true);
        const float dt = 1.0f / 60.0f;
        const int frames = static_cast<int>((clip.clip.durationSeconds() + 0.5f) / dt);
        std::vector<ClipResult> res(worn.size());
        const Mat4 identity(1.0f);
        for (int fr = 0; fr < frames; ++fr) {
            motion.advance(dt);
            motion.deformMesh(body.renderMesh, skinned);
            const PoseEvaluation& eval = motion.evaluation();
            for (size_t k = 0; k < worn.size(); ++k) {
                WornAccessory& w = worn[k];
                ClipResult& r = res[k];
                const auto t0 = std::chrono::steady_clock::now();
                w.update(eval, skinned.vertices, dt);
                const auto t1 = std::chrono::steady_clock::now();
                r.updateUs += std::chrono::duration<double, std::micro>(t1 - t0).count();
                r.frames++;
                // Measurement.
                const bool necklace = w.definition.kind == AccessoryKind::Necklace;
                BodyRegion& mr = measureRegion[k];
                mr.update(skinned.vertices);
                float framePen = 0.0f;
                if (necklace) {
                    if (!w.chain.finite()) r.finite = false;
                    for (size_t i = 0; i < w.chain.x.size(); ++i) {
                        const float rad = w.chain.hasPendant && i == w.chain.links ? w.chain.pendantRadius : w.chain.radius;
                        const float d = mr.closest(w.chain.x[i]).signedDistance - rad;
                        if (w.assembly.contactRadius > 0.0f) r.boundaryMargin = std::min(r.boundaryMargin, w.assembly.contactRadius - glm::length(w.chain.x[i] - eval.jointPositions[kNeck]));
                        if (-d > framePen) { framePen = -d; if (framePen > r.penetration) r.penPart = i == w.chain.links ? "pendant" : "chain"; }
                    }
                    r.strain = std::max(r.strain, w.chain.maxStrain());
                    float low = 1e9f;
                    for (size_t i = 0; i < w.chain.links; ++i) low = std::min(low, w.chain.x[i].y);
                    const float drop = eval.jointPositions[kNeck].y - low;
                    r.dropMin = std::min(r.dropMin, drop); r.dropMax = std::max(r.dropMax, drop);
                } else {
                    for (const AccessoryPart& q : w.assembly.parts) {
                        if (!q.contactsBody) continue;
                        for (const Vec3& v : q.posed.vertices) {
                            if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) { r.finite = false; continue; }
                            const float d = mr.closest(v).signedDistance;
                            if (-d > framePen) { framePen = -d; if (framePen > r.penetration) r.penPart = q.name; }
                        }
                    }
                    for (const SurfaceTracker& t : w.assembly.trackers) {
                        const float e = t.error(skinned.vertices, w.assembly.posedFrame, identity);
                        if (e > r.attachment) { r.attachment = e; r.attachLabel = t.label; }
                    }
                    if (w.definition.kind == AccessoryKind::Wristwatch) {
                        const auto g = WristwatchFactory::lugGap(w.assembly);
                        r.lugGap = std::max({r.lugGap, g[0], g[1]});
                    }
                }
                r.penetration = std::max(r.penetration, framePen);
                if (framePen > 0.0f) r.penetratingFrames++;
                r.measureUs += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t1).count();
            }
        }
        double frameUs = 0.0;
        for (size_t k = 0; k < worn.size(); ++k) {
            const ClipResult& r = res[k];
            const Limits L = limitsFor(worn[k].definition.kind);
            const std::string name = label(worn[k].definition);
            frameUs += r.updateUs / std::max(r.frames, 1);
            CLO3D_CHECK(r.finite);   // hard failure
            std::printf("CLIP %-18s %-14s frames=%4d pen=%6.2f mm (%-10s, %3zu frames) attach=%6.2f mm (%-17s) lug=%5.2f mm strain=%5.2f %% drop=[%5.1f, %5.1f] mm update=%7.1f us/frame measure=%7.1f us/frame%s\n",
                        name.c_str(), clip.name.c_str(), r.frames, r.penetration * 1e3f, r.penPart.c_str(), r.penetratingFrames, r.attachment * 1e3f, r.attachLabel.c_str(),
                        r.lugGap * 1e3f, r.strain * 100.0f, r.dropMin < 1e8f ? r.dropMin * 1e3f : 0.0f, r.dropMax > -1e8f ? r.dropMax * 1e3f : 0.0f,
                        r.updateUs / r.frames, r.measureUs / r.frames,
                        r.boundaryMargin < 1e8f ? (" neighbourhood margin=" + std::to_string(int(r.boundaryMargin * 1000.0f)) + " mm").c_str() : "");
            if (r.boundaryMargin < 1e8f) CLO3D_CHECK(r.boundaryMargin > 0.02f);   // the chain stays well inside its contact neighbourhood
            auto check = [&](const char* metric, bool exceeded, float value) {
                const std::string id = name + " " + clip.name + " " + metric;
                if (!exceeded) return;
                if (kKnown.count(id)) { seen.insert(id); std::printf("  KNOWN %s = %.2f\n", id.c_str(), value); }
                else { unnamed++; std::printf("  EXCEEDED (unnamed) %s = %.2f\n", id.c_str(), value); }
            };
            check("penetration", r.penetration > L.penetration, r.penetration * 1e3f);
            if (L.attachment > 0.0f) check("attachment", r.attachment > L.attachment, r.attachment * 1e3f);
            if (worn[k].definition.kind == AccessoryKind::Wristwatch) check("lug_gap", r.lugGap > kLugGap, r.lugGap * 1e3f);
            if (worn[k].definition.kind == AccessoryKind::Necklace) check("strain", r.strain > kStrain, r.strain * 100.0f);
        }
        totalUpdateUs += frameUs; totalFrames++;
        if (worn.size() > 1) std::printf("COMBINED %-14s accessory update %.1f us/frame (all %zu accessories)\n", clip.name.c_str(), frameUs, worn.size());
    }
    for (const std::string& id : kKnown) {
        bool mine = false;
        for (const AccessoryDefinition& d : defs) if (id.rfind(label(d) + " ", 0) == 0) mine = true;
        if (mine && !only && !seen.count(id) && defs.size() == 1) std::printf("STALE known limitation (no longer exceeded): %s\n", id.c_str());
    }
    std::printf("test_accessory_motion %s: %d unnamed exceedance(s)\n", key.c_str(), unnamed);
    CLO3D_CHECK(unnamed == 0);
    std::printf("test_accessory_motion %s: PASS\n", key.c_str());
    return 0;
}
