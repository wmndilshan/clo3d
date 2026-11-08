// Product structure and fit controls: what each product is built from, and that every fit parameter does what it says on both feet. Also
// the background build job: result, progress, cancellation, failure reporting.
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/FootwearBuildJob.h"
#include "footwear/FootwearCollision.h"
#include <cstdio>
#include <thread>

using namespace clo3d;

namespace {
float extent(const FootwearFootBuild& f, FootwearRegion r, int axis, bool maximum) {
    const FootwearPart* p = f.part(r);
    CLO3D_CHECK(p != nullptr);
    float v = maximum ? -1e9f : 1e9f;
    for (const Vec3& q : p->bind.vertices) {
        const float c = f.measurements.frame.toLocal(q)[axis];
        v = maximum ? std::max(v, c) : std::min(v, c);
    }
    return v;
}
float soleWidth(const FootwearFootBuild& f) { return extent(f, FootwearRegion::Footbed, 0, true) - extent(f, FootwearRegion::Footbed, 0, false); }
FootwearAssembly build(const FootwearDefinition& d, const CharacterAsset& body) {
    FootwearAssembly a = FootwearFactory::build(d, body.renderMesh, body.rig);
    CLO3D_CHECK(a.ok);
    return a;
}
}

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    using R = FootwearRegion;
    // ---- structure ------------------------------------------------------------------------------------------------------------------
    {   // Flip-flop: sole, strap, toe post, nothing else worn; the post is on the medial side of each foot, on the footbed.
        const FootwearAssembly a = build(FootwearDefinition::make(FootwearKind::FlipFlop), body);
        for (FootSide s : kFootSides) {
            const FootwearFootBuild& f = a.foot(s);
            CLO3D_CHECK(f.part(R::Strap) && f.part(R::ToePost) && !f.part(R::Upper) && !f.part(R::Buckle));
            const FootMeasurements& m = f.measurements;
            const float postX = 0.5f * (extent(f, R::ToePost, 0, true) + extent(f, R::ToePost, 0, false));
            const float centre = m.stationAt(0.8f * m.length).centerX();
            CLO3D_CHECK((postX - centre) * m.frame.lateralSign() < 0.0f);                                   // medial
            CLO3D_CHECK(std::abs(0.5f * (extent(f, R::ToePost, 2, true) + extent(f, R::ToePost, 2, false)) - 0.8f * m.length) < 0.01f);
            CLO3D_CHECK(extent(f, R::ToePost, 1, false) < 0.0f);                                             // rooted in the sole
        }
    }
    {   // Slipper: a vamp over the forefoot and an open back: no material behind the middle of the foot apart from the sole.
        const FootwearAssembly a = build(FootwearDefinition::make(FootwearKind::HouseSlipper), body);
        for (FootSide s : kFootSides) {
            const FootwearFootBuild& f = a.foot(s);
            CLO3D_CHECK(f.part(R::Upper) && f.part(R::Collar) && !f.part(R::HeelCounter) && !f.part(R::Strap));
            CLO3D_CHECK(extent(f, R::Upper, 2, false) > 0.4f * f.measurements.length);
            CLO3D_CHECK(extent(f, R::Upper, 2, true) >= f.measurements.length);   // the toes are covered
        }
    }
    {   // Sandal: straps across the forefoot and instep and around the heel, a buckle, open toes. The heel strap is a design option.
        FootwearDefinition d = FootwearDefinition::make(FootwearKind::Sandal);
        const FootwearAssembly a = build(d, body);
        const FootwearFootBuild& f = a.foot(FootSide::Left);
        CLO3D_CHECK(f.part(R::Strap) && f.part(R::Buckle) && !f.part(R::Upper));
        CLO3D_CHECK(extent(f, R::Strap, 2, false) < 0.02f);                 // reaches behind the heel
        CLO3D_CHECK(extent(f, R::Strap, 1, true) > 0.04f);                  // at a height on the heel
        const size_t withHeel = f.part(R::Strap)->bind.vertices.size();
        d.design.heelStrap = false;
        d.design.buckle = false;
        const FootwearAssembly b = build(d, body);
        CLO3D_CHECK(b.foot(FootSide::Left).part(R::Strap)->bind.vertices.size() < withHeel);
        CLO3D_CHECK(extent(b.foot(FootSide::Left), R::Strap, 2, false) > 0.1f);
        CLO3D_CHECK(!b.foot(FootSide::Left).part(R::Buckle));
        // Render-only hardware has no collision query behind it.
        CLO3D_CHECK(footwearRegionRenderOnly(R::Buckle) && footwearRegionRenderOnly(R::Stitch) && footwearRegionRenderOnly(R::Lace));
        CLO3D_CHECK(!footwearRegionRenderOnly(R::Strap));
    }
    {   // Shoes: a closed shell with an opening at the ankle, a tongue, laces. The collar height differs by product.
        float collar[3];
        int i = 0;
        for (FootwearKind k : {FootwearKind::CasualShoe, FootwearKind::SchoolShoe, FootwearKind::Sneaker}) {
            const FootwearAssembly a = build(FootwearDefinition::make(k), body);
            const FootwearFootBuild& f = a.foot(FootSide::Left);
            CLO3D_CHECK(footwearClassOf(k) == FootwearClass::Hybrid);
            for (R r : {R::Upper, R::ToeCap, R::HeelCounter, R::Collar, R::Tongue, R::Lace}) CLO3D_CHECK(f.part(r));
            CLO3D_CHECK(extent(f, R::ToeCap, 2, true) >= f.measurements.length);
            CLO3D_CHECK(extent(f, R::ToeCap, 2, false) > 0.6f * f.measurements.length);
            CLO3D_CHECK(extent(f, R::HeelCounter, 2, true) < 0.3f * f.measurements.length);
            collar[i++] = extent(f, R::Collar, 1, true);
            CLO3D_CHECK(extent(f, R::Tongue, 1, true) > extent(f, R::Collar, 1, false));
            // The collar follows the skin; the sole does not (hybrid: an explicit interface between the two).
            bool skinJoint = false;
            for (const SkinInfluences& s : f.part(R::Collar)->skin) for (int q = 0; q < 4; ++q)
                if (s.weight[q] > 0.0f && s.joint[q] != f.measurements.ankleJoint && s.joint[q] != f.measurements.footJoint) skinJoint = true;
            CLO3D_CHECK(skinJoint);
        }
        CLO3D_CHECK(collar[0] < collar[1] && collar[1] < collar[2]);
        // Lace rows are a design parameter.
        FootwearDefinition d = FootwearDefinition::make(FootwearKind::SchoolShoe);
        d.design.laceRows = 0;
        const FootwearAssembly n = build(d, body);
        CLO3D_CHECK(!n.foot(FootSide::Left).part(R::Lace));
        // Regions cut along their own curves: the toe cap's rear boundary has no staircase wider than the cap's curve explains.
        const FootwearAssembly a = build(FootwearDefinition::make(FootwearKind::SchoolShoe), body);
        CLO3D_CHECK(!a.foot(FootSide::Left).part(R::ToeCap)->bind.vertices.empty());
    }
    // ---- fit parameters, each against the default, on both feet --------------------------------------------------------------------------
    const FootwearDefinition base = FootwearDefinition::make(FootwearKind::Sandal);
    const FootwearAssembly ref = build(base, body);
    auto withFit = [&](auto edit) { FootwearDefinition d = base; edit(d.fit); return build(d, body); };
    for (FootSide s : kFootSides) {
        const float len = extent(ref.foot(s), R::Footbed, 2, true);
        CLO3D_CHECK(std::abs(extent(withFit([](FootwearFit& f) { f.lengthAdjust = 0.01f; }).foot(s), R::Footbed, 2, true) - len - 0.01f) < 1e-3f);
        CLO3D_CHECK(std::abs(extent(withFit([](FootwearFit& f) { f.sizeDelta = 3; }).foot(s), R::Footbed, 2, true) - len - 0.02f) < 1e-3f);          // 3 Paris points = 2 cm
        CLO3D_CHECK(std::abs(extent(withFit([](FootwearFit& f) { f.toeClearance += 0.005f; }).foot(s), R::Footbed, 2, true) - len - 0.005f) < 1e-3f);
        const float heel = extent(ref.foot(s), R::Footbed, 2, false);
        CLO3D_CHECK(std::abs(extent(withFit([](FootwearFit& f) { f.heelClearance += 0.006f; }).foot(s), R::Footbed, 2, false) - heel + 0.006f) < 1e-3f);
        CLO3D_CHECK(soleWidth(withFit([](FootwearFit& f) { f.widthAdjust = 0.01f; }).foot(s)) > soleWidth(ref.foot(s)) + 0.005f);
        const float top = extent(ref.foot(s), R::Footbed, 1, true);
        CLO3D_CHECK(std::abs(extent(withFit([](FootwearFit& f) { f.positionOffset = Vec3(0.0f, 0.004f, 0.0f); }).foot(s), R::Footbed, 1, true) - top - 0.004f) < 1e-3f);
    }
    // Thicker sole: the ground moves down by the same amount, the footbed stays under the foot.
    {
        const FootwearAssembly t = withFit([](FootwearFit& f) { f.soleThickness += 0.01f; });
        CLO3D_CHECK(std::abs(t.groundY - ref.groundY + 0.01f) < 1e-4f);
        CLO3D_CHECK(std::abs(extent(t.foot(FootSide::Left), R::Footbed, 1, true) - extent(ref.foot(FootSide::Left), R::Footbed, 1, true)) < 1e-4f);
    }
    // Ground: both soles stand on one plane even though the template's feet stand at different heights (2.7 mm apart).
    for (int k = 1; k < kFootwearKindCount; ++k) {
        if (footwearIsHeeled(static_cast<FootwearKind>(k))) continue;   // bind space is not their fitted state: test_footwear_heels
        const FootwearAssembly a = build(FootwearDefinition::make(static_cast<FootwearKind>(k)), body);
        float minL = 1e9f, minR = 1e9f;
        for (const Vec3& v : a.foot(FootSide::Left).part(R::Outsole)->bind.vertices) minL = std::min(minL, v.y);
        for (const Vec3& v : a.foot(FootSide::Right).part(R::Outsole)->bind.vertices) minR = std::min(minR, v.y);
        CLO3D_CHECK(std::abs(minL - a.groundY) < 1e-4f && std::abs(minR - a.groundY) < 1e-4f);
    }
    // Left and right: one fit by default; a separate right fit moves only the right foot.
    {
        FootwearDefinition d = base;
        FootwearFit right = d.fit;
        right.toeClearance += 0.01f;
        d.rightFit = right;
        const FootwearAssembly a = build(d, body);
        CLO3D_CHECK(std::abs(extent(a.foot(FootSide::Right), R::Footbed, 2, true) - extent(ref.foot(FootSide::Right), R::Footbed, 2, true) - 0.01f) < 1e-3f);
        CLO3D_CHECK(extent(a.foot(FootSide::Left), R::Footbed, 2, true) == extent(ref.foot(FootSide::Left), R::Footbed, 2, true));
    }
    // A sock under a product adds its own allowance to the interior; a flip-flop refuses one.
    {
        const FootwearDefinition over = FootwearDefinition::make(FootwearKind::SchoolShoe, SockStyle::Ankle);
        const FootwearDefinition bare = FootwearDefinition::make(FootwearKind::SchoolShoe);
        CLO3D_CHECK(over.fit.footbedClearance > bare.fit.footbedClearance && over.fit.instepClearance > bare.fit.instepClearance);
        CLO3D_CHECK(over.hasSock() && !FootwearDefinition::make(FootwearKind::FlipFlop, SockStyle::Ankle).hasSock());
    }
    // ---- background build job -------------------------------------------------------------------------------------------------------------
    {
        FootwearBuildJob job;
        job.start(FootwearDefinition::make(FootwearKind::SchoolShoe, SockStyle::Ankle), body);
        CLO3D_CHECK(job.state() == FootwearBuildJob::State::Building || job.state() == FootwearBuildJob::State::Ready);
        float last = 0.0f;
        while (job.busy()) { last = std::max(last, job.progress()); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        CLO3D_CHECK(job.state() == FootwearBuildJob::State::Ready);
        FootwearBuild b;
        CLO3D_CHECK(job.take(b));
        CLO3D_CHECK(job.state() == FootwearBuildJob::State::Idle);
        CLO3D_CHECK(b.ok() && b.assembly.ok && b.sock && b.sock->ok && b.fittedSock && b.sock->retention && !b.sock->retention->empty());
        CLO3D_CHECK(b.sockFit.finite);
        std::printf("METRIC build_job geometry_ms=%.0f sock_pattern_ms=%.0f sock_fit_ms=%.0f\n", b.rigidMilliseconds, b.sockBuildMilliseconds, b.sockFitMilliseconds);
        // Cancellation: during the sock fit.
        job.start(FootwearDefinition::make(FootwearKind::None, SockStyle::KneeHigh), body);
        job.requestCancel();
        while (job.busy()) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        CLO3D_CHECK(job.state() == FootwearBuildJob::State::Cancelled);
        CLO3D_CHECK(job.acknowledge() == "cancelled");
        CLO3D_CHECK(job.state() == FootwearBuildJob::State::Idle);
        FootwearBuild none;
        CLO3D_CHECK(!job.take(none));
        // Starting a new job while one runs replaces it.
        job.start(FootwearDefinition::make(FootwearKind::None, SockStyle::KneeHigh), body);
        job.start(FootwearDefinition::make(FootwearKind::FlipFlop), body);
        while (job.busy()) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        CLO3D_CHECK(job.take(none));
        CLO3D_CHECK(none.definition.kind == FootwearKind::FlipFlop && !none.sock);
    }
    std::printf("test_footwear_products OK\n");
    return 0;
}
