// Controlled scenes for DeformableBodyCollider::ArmSideRule (SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md). A torso cylinder and an
// arm cylinder that sinks into it, as SMPL's arm does. Without the rule a particle reached by the arm goes to the nearest
// hull surface, even across the arm. With it, a particle on the torso side stays on the torso side.
#include "core/TestCheck.h"
#include "scene/DeformableBodyCollider.h"
#include <cmath>
#include <cstdio>

using namespace clo3d;

namespace {

void addCylinder(GarmentMesh& m, std::vector<int8_t>& part, int8_t label, float cx, float radius, int around = 48, int rows = 24) {
    const uint32_t base = static_cast<uint32_t>(m.vertices.size());
    const float y0 = -0.4f, y1 = 0.4f;
    const auto id = [&](int r, int a) { return base + static_cast<uint32_t>(r * around + ((a + around) % around)); };
    for (int r = 0; r <= rows; ++r)
        for (int a = 0; a < around; ++a) {
            const float t = 6.2831853f * a / around;
            m.vertices.push_back(Vec3(cx + radius * std::cos(t), y0 + (y1 - y0) * r / rows, radius * std::sin(t)));
            part.push_back(label);
        }
    for (int r = 0; r < rows; ++r)
        for (int a = 0; a < around; ++a) {
            const uint32_t v[4] = {id(r, a), id(r, a + 1), id(r + 1, a + 1), id(r + 1, a)};
            for (uint32_t k : {v[0], v[2], v[1], v[0], v[3], v[2]}) m.indices.push_back(k);
        }
}

// Torso radius 12 cm at x = 0, arm radius 4 cm at x = 14 cm: the arm sinks 2 cm into the torso.
struct Scene {
    DeformableBodyCollider collider;
    Scene() {
        GarmentMesh m;
        std::vector<int8_t> part;
        addCylinder(m, part, 1, 0.0f, 0.12f);
        addCylinder(m, part, 2, 0.14f, 0.04f);
        CLO3D_CHECK(collider.build(m));
        collider.configureOverlapParts(part, std::vector<char>(collider.vertexCount(), 0));
        collider.enableArmSideQueries();
    }
    Vec3 project(const Vec3& start, int mode, float minFacing = -0.6f) const {
        std::vector<Vec3> p = {start};
        const std::vector<float> w = {1.0f};
        DeformableBodyCollider::ArmSideRule rule;
        rule.mode = mode;
        rule.minFacing = minFacing;
        rule.trunk = {1};
        collider.project(p, w, 0.008f, nullptr, 0.0f, nullptr, mode ? &rule : nullptr);
        return p[0];
    }
};

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const Scene s;
    const float armOuter = 0.18f, torso = 0.12f;

    // Inside the arm, nearer its far side: this is the capture. The ordinary projection expels the particle over the arm.
    const Vec3 start(0.17f, 0.0f, 0.0f);
    const Vec3 ordinary = s.project(start, 0);
    const Vec3 ruled = s.project(start, 2);
    std::printf("METRIC capture start_x=%.3f ordinary_x=%.4f ruled_x=%.4f arm_outer_x=%.3f\n", start.x, ordinary.x, ruled.x, armOuter);
    CLO3D_CHECK(ordinary.x > armOuter);       // the mechanism: over the arm
    CLO3D_CHECK(ruled.x < armOuter);          // the rule: not over the arm
    CLO3D_CHECK(std::abs(ruled.x - start.x) < 1e-4f);   // and not moved at all (only the far side is near it)

    // On the torso side of the arm, touching its inner surface where there is room in z: pushed towards the torso side,
    // never through the arm. This particle is outside the torso, in the crease in front of the overlap.
    const Vec3 crease(0.115f, 0.0f, 0.045f);
    const Vec3 creaseRuled = s.project(crease, 2);
    std::printf("METRIC crease ruled=(%.4f %.4f %.4f)\n", creaseRuled.x, creaseRuled.y, creaseRuled.z);
    CLO3D_CHECK(creaseRuled.x < armOuter);
    CLO3D_CHECK(glm::length(Vec3(creaseRuled.x, 0, creaseRuled.z)) >= torso + 0.008f - 1e-3f);   // the torso has the last word

    // In the overlap (inside both): stays out of the torso, and stays on the torso side of the arm. The hull's sign is not
    // asserted: the nearest hull surface is the crease, whose normal can read this point as outside (printed for the record).
    const Vec3 overlap(0.11f, 0.0f, 0.0f);
    const Vec3 overlapRuled = s.project(overlap, 2);
    const BodyContact hull = s.collider.closest(overlapRuled);
    std::printf("METRIC overlap ruled_x=%.4f hull_signed_mm=%.1f\n", overlapRuled.x, hull.signedDistance * 1000.0f);
    CLO3D_CHECK(overlapRuled.x >= torso + 0.008f - 1e-3f && overlapRuled.x < armOuter);

    // A particle over the arm's far side, already outside: untouched. The rule does not pull cloth back across the arm.
    const Vec3 outside(0.20f, 0.0f, 0.0f);
    const Vec3 outsideRuled = s.project(outside, 2);
    CLO3D_CHECK(glm::length(outsideRuled - outside) < 1e-5f);

    // Mode 1: no arm contact at all.
    const Vec3 mode1 = s.project(start, 1);
    CLO3D_CHECK(glm::length(mode1 - start) < 1e-5f);

    // Particles without the flag behave exactly as with no rule at all.
    {
        std::vector<Vec3> a = {start}, b = {start};
        const std::vector<float> w = {1.0f};
        DeformableBodyCollider::ArmSideRule rule;
        rule.mode = 2;
        rule.trunk = {0};
        s.collider.project(a, w, 0.008f);
        s.collider.project(b, w, 0.008f, nullptr, 0.0f, nullptr, &rule);
        CLO3D_CHECK(a[0] == b[0]);
    }
    // No overlap parts configured: the rule cannot apply, the ordinary projection runs.
    {
        GarmentMesh m;
        std::vector<int8_t> part;
        addCylinder(m, part, 1, 0.0f, 0.12f);
        DeformableBodyCollider plain;
        CLO3D_CHECK(plain.build(m));
        std::vector<Vec3> a = {Vec3(0.10f, 0, 0)}, b = a;
        const std::vector<float> w = {1.0f};
        DeformableBodyCollider::ArmSideRule rule;
        rule.mode = 2;
        rule.trunk = {1};
        plain.project(a, w, 0.008f);
        plain.project(b, w, 0.008f, nullptr, 0.0f, nullptr, &rule);
        CLO3D_CHECK(a[0] == b[0]);
    }
    std::printf("PASS: arm side rule\n");
    return 0;
}
