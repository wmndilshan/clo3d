// The collar line of closed footwear is continuous: no step where a low-cut vamp meets the quarter.
//
// Measure: the collar binding (Collar region) in the pose the product was built for, binned by angle around the opening's centre in the foot's
// measurement frame (72 bins of 5 degrees). Per bin the highest point; between adjacent bins the height change. A step shows as a change far larger
// than anywhere on a collar without one. Shoes with a regular collar are the reference.
// History (2026-11-10): the first version gated the rise per mm (|dy| / ds). That measure is dominated by the short bins at the sides of the opening:
// regular collars already reach 2.9, above the 1.5 limit written before measuring. The gate is now the height change per bin, against the same reference.
// Second revision, same day, after the first fix: the gate covers the sides of the opening (60-150 degrees from forward on either side), where the
// quarter meets the vamp and the defect was. The front of a low-cut opening crosses over the instep: its rise there is the opening's U shape, seen in
// the captures, and is reported (front_step_mm) but not gated.
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/FootwearCollision.h"
#include <cmath>
#include <cstdlib>
#include <cstdio>

using namespace clo3d;

namespace {
struct Collar { float maxSlope = 0.0f, atDeg = 0.0f, dropMm = 0.0f, maxStepMm = 0.0f, stepAtDeg = 0.0f, sideStepMm = 0.0f, frontStepMm = 0.0f; int bins = 0; };

Collar measure(const FootwearFootBuild& f) {
    const FootwearPart* c = f.part(FootwearRegion::Collar);
    Collar out;
    if (!c || c->posed.vertices.empty()) return out;
    const FootFrame& fr = f.measurements.frame;
    Vec3 mid(0.0f);
    std::vector<Vec3> l;
    for (const Vec3& v : c->posed.vertices) { l.push_back(fr.toLocal(v)); mid += l.back(); }
    mid /= static_cast<float>(l.size());
    constexpr int B = 72;
    std::vector<float> top(B, -1e9f);
    std::vector<Vec3> at(B, Vec3(0.0f));
    for (const Vec3& p : l) {
        float a = std::atan2(p.x - mid.x, p.z - mid.z);
        int b = static_cast<int>(std::floor((a + 3.14159265f) / (2.0f * 3.14159265f) * B)) % B;
        if (p.y > top[b]) { top[b] = p.y; at[b] = p; }
    }
    if (std::getenv("FOOTWEAR_COLLAR_PROFILE"))   // diagnostics: the collar line per bin (angle from forward, height, plan position)
        for (int k = 0; k < B; ++k) std::printf("PROFILE deg=%.0f y_mm=%.1f x_mm=%.1f z_mm=%.1f\n", (k + 0.5f) * 360.0f / B - 180.0f, top[k] * 1e3f, at[k].x * 1e3f, at[k].z * 1e3f);
    for (int b = 0; b < B; ++b) {
        const int n = (b + 1) % B;
        if (top[b] < -1e8f || top[n] < -1e8f) continue;
        ++out.bins;
        const float ds = std::max(1e-4f, glm::length(Vec2(at[n].x - at[b].x, at[n].z - at[b].z)));
        const float s = std::abs(top[n] - top[b]) / ds;
        const float dy = std::abs(top[n] - top[b]);
        if (dy > out.maxStepMm) { out.maxStepMm = dy; out.stepAtDeg = (b + 0.5f) * 360.0f / B - 180.0f; }
        const float deg = std::abs((b + 1.0f) * 360.0f / B - 180.0f);   // the boundary between the two bins, from forward
        if (deg >= 60.0f && deg <= 150.0f) out.sideStepMm = std::max(out.sideStepMm, dy);
        else if (deg < 60.0f) out.frontStepMm = std::max(out.frontStepMm, dy);
        if (s > out.maxSlope) { out.maxSlope = s; out.atDeg = (b + 0.5f) * 360.0f / B - 180.0f; out.dropMm = std::abs(top[n] - top[b]) * 1e3f; }
    }
    return out;
}
}

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    float referenceWorst = 0.0f, referenceStep = 0.0f;
    struct Case { FootwearKind kind; bool reference; };
    const Case cases[] = {{FootwearKind::SchoolShoe, true}, {FootwearKind::CasualShoe, true}, {FootwearKind::Sneaker, true}, {FootwearKind::Loafer, true},
                          {FootwearKind::MaryJane, false}, {FootwearKind::StilettoPump, false}, {FootwearKind::BlockHeelPump, false},
                          {FootwearKind::WedgeHeel, false}, {FootwearKind::PlatformHeel, false}};
    std::vector<std::pair<const char*, float>> lowVamp;
    for (const Case& k : cases) {
        const FootwearDefinition def = FootwearDefinition::make(k.kind);
        FootwearAssembly a = FootwearFactory::build(def, body.renderMesh, body.rig);
        CLO3D_CHECK(a.ok);
        MotionController motion;
        motion.initialize(body.renderMesh, body.rig);
        if (a.adaptation.active) motion.setJointOverlay(a.adaptation.overlay());
        a.pose(motion.evaluation(), motion.currentPose(), body.rig);
        for (FootSide s : kFootSides) {
            const Collar c = measure(a.foot(s));
            CLO3D_CHECK(c.bins > 60);
            std::printf("METRIC collar kind=%s side=%s reference=%d max_slope=%.2f at_deg=%.0f max_step_mm=%.1f step_at_deg=%.0f side_step_mm=%.1f front_step_mm=%.1f\n", footwearKindKey(k.kind), footSideName(s), k.reference, c.maxSlope, c.atDeg, c.maxStepMm * 1e3f, c.stepAtDeg, c.sideStepMm * 1e3f, c.frontStepMm * 1e3f);
            if (k.reference) { referenceWorst = std::max(referenceWorst, c.maxSlope); referenceStep = std::max(referenceStep, c.maxStepMm); }
            else lowVamp.push_back({footwearKindKey(k.kind), c.sideStepMm});
        }
    }
    std::printf("METRIC collar reference_worst_slope=%.2f reference_worst_step_mm=%.1f\n", referenceWorst, referenceStep * 1e3f);
    std::fflush(stdout);
    // A low-cut collar dips from the heel to the vamp, but without a step: on the sides of the opening no 5-degree bin changes height by more than
    // 1.5 times the largest change anywhere on a regular collar.
    for (const auto& [name, step] : lowVamp) { (void)name; CLO3D_CHECK(step <= 1.5f * referenceStep); }
    std::printf("test_footwear_collar_continuity OK\n");
    return 0;
}
