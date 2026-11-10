// Controlled scenes for the arm-cloth intersection measure (ArmClothIntersection.h): known intersections must be found,
// near contact must not be. The arm is a capped cylinder labelled as a forearm; the cloth is a regular grid, 25 mm spacing
// as in the garments.
#include "core/TestCheck.h"
#include "fitting/ArmClothIntersection.h"
#include <cmath>
#include <cstdio>

using namespace clo3d;

namespace {

GarmentMesh cylinder(float radius, float y0, float y1, int around = 24, int rows = 12) {
    GarmentMesh m;
    const auto id = [&](int r, int a) { return static_cast<uint32_t>(r * around + ((a + around) % around)); };
    for (int r = 0; r <= rows; ++r)
        for (int a = 0; a < around; ++a) {
            const float t = 6.2831853f * a / around;
            m.vertices.push_back(Vec3(radius * std::cos(t), y0 + (y1 - y0) * r / rows, radius * std::sin(t)));
        }
    for (int r = 0; r < rows; ++r)
        for (int a = 0; a < around; ++a) {
            const uint32_t v[4] = {id(r, a), id(r, a + 1), id(r + 1, a + 1), id(r + 1, a)};
            for (uint32_t k : {v[0], v[2], v[1], v[0], v[3], v[2]}) m.indices.push_back(k);   // outward
        }
    return m;
}

struct Cloth {
    std::vector<Vec3> P;
    std::vector<std::array<uint32_t, 3>> tris;
};

// Grid in the plane z = planeZ, offset (ox, oy) so a limb can pass between its vertices.
Cloth grid(float planeZ, float half = 0.15f, float spacing = 0.025f, float ox = 0.0f, float oy = 0.0f) {
    Cloth c;
    const int n = static_cast<int>(2.0f * half / spacing) + 1;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) c.P.push_back(Vec3(-half + i * spacing + ox, -half + j * spacing + oy, planeZ));
    for (int j = 0; j + 1 < n; ++j)
        for (int i = 0; i + 1 < n; ++i) {
            const uint32_t a = j * n + i, b = a + 1, d = a + n, e = d + 1;
            c.tris.push_back({a, b, e});
            c.tris.push_back({a, e, d});
        }
    return c;
}

struct Scene {
    DeformableBodyCollider collider;
    ArmClothIntersector intersector;
    explicit Scene(const GarmentMesh& arm) {
        CLO3D_CHECK(collider.build(arm));
        const std::vector<int8_t> part(collider.vertexCount(), 2);
        const std::vector<char> junction(collider.vertexCount(), 0);
        collider.configureOverlapParts(part, junction);
        const std::vector<int8_t> segment(arm.vertices.size(), static_cast<int8_t>(kLeftElbow));
        intersector.setArm(collider, segment);
    }
};

}  // namespace

int main() {
    // ---- triangle test ----
    const Vec3 a0(0, 0, 0), a1(1, 0, 0), a2(0, 1, 0);
    CLO3D_CHECK(trianglesIntersect(a0, a1, a2, Vec3(0.2f, 0.2f, -1), Vec3(0.2f, 0.2f, 1), Vec3(0.3f, 0.3f, 1)));    // crossing
    CLO3D_CHECK(!trianglesIntersect(a0, a1, a2, Vec3(0, 0, 0.001f), Vec3(1, 0, 0.001f), Vec3(0, 1, 0.001f)));       // parallel, 1 mm apart
    CLO3D_CHECK(trianglesIntersect(a0, a1, a2, Vec3(0.1f, 0.1f, 0), Vec3(2, 0.1f, 0), Vec3(0.1f, 2, 0)));           // coplanar, overlapping
    CLO3D_CHECK(!trianglesIntersect(a0, a1, a2, Vec3(2, 2, 0), Vec3(3, 2, 0), Vec3(2, 3, 0)));                      // coplanar, disjoint
    CLO3D_CHECK(!trianglesIntersect(a0, a1, a2, Vec3(0.2f, 0.2f, 0.1f), Vec3(0.2f, 0.2f, 1), Vec3(0.3f, 0.3f, 1))); // above the plane
    CLO3D_CHECK(!trianglesIntersect(a0, a1, a2, Vec3(2, 0.2f, -1), Vec3(2, 0.2f, 1), Vec3(2, 0.4f, 1)));            // crosses the plane outside
    CLO3D_CHECK(!trianglesIntersect(a0, a1, Vec3(2, 0, 0), Vec3(0, 0, -1), Vec3(0, 0, 1), Vec3(0.1f, 0, 1)));       // degenerate

    const GarmentMesh forearm = cylinder(0.03f, -0.2f, 0.2f);
    {
        // Known intersection: a cloth plane through the arm's axis.
        Scene s(forearm);
        Cloth c = grid(0.0f);
        s.intersector.setCloth(c.tris);
        const ArmClothIntersection r = s.intersector.measure(s.collider, c.P);
        std::printf("METRIC through pairs=%zu visible=%zu arm_tris=%zu cloth_tris=%zu inside=%zu depth_mm=%.2f forearm=%zu\n", r.pairs, r.visiblePairs, r.armTriangles, r.clothTriangles,
                    r.clothVerticesInside, r.maxDepth * 1000.0f, r.byRegion[kArmRegionFore]);
        CLO3D_CHECK(r.visiblePairs > 0 && r.clothTriangles > 0 && r.byRegion[kArmRegionFore] == r.visiblePairs);
        // Only triangles crossing the surface count: with 25 mm spacing their inner vertices are at radius 25 mm, 5 mm deep.
        CLO3D_CHECK(r.clothVerticesInside > 0 && r.maxDepth > 0.003f && r.maxDepth <= 0.03f);
        // Deterministic.
        const ArmClothIntersection again = s.intersector.measure(s.collider, c.P);
        CLO3D_CHECK(again.pairs == r.pairs && again.maxDepth == r.maxDepth && again.clothVerticesInside == r.clothVerticesInside);
    }
    {
        // Near contact is not intersection: the same cloth, 5 mm and 0.5 mm off the arm's surface.
        for (float gap : {0.005f, 0.0005f}) {
            Scene s(forearm);
            Cloth c = grid(0.03f + gap);
            s.intersector.setCloth(c.tris);
            const ArmClothIntersection r = s.intersector.measure(s.collider, c.P);
            std::printf("METRIC near gap_mm=%.1f pairs=%zu\n", gap * 1000.0f, r.pairs);
            CLO3D_CHECK(r.pairs == 0 && r.maxDepth == 0.0f);
        }
    }
    {
        // Cloth wrapped around the arm with no contact: not intersection, although every vertex is close to it.
        Scene s(forearm);
        const GarmentMesh sleeve = cylinder(0.038f, -0.15f, 0.15f, 16, 10);
        Cloth c;
        c.P = sleeve.vertices;
        for (size_t t = 0; t + 2 < sleeve.indices.size(); t += 3) c.tris.push_back({sleeve.indices[t], sleeve.indices[t + 1], sleeve.indices[t + 2]});
        s.intersector.setCloth(c.tris);
        const ArmClothIntersection r = s.intersector.measure(s.collider, c.P);
        std::printf("METRIC wrapped pairs=%zu\n", r.pairs);
        CLO3D_CHECK(r.pairs == 0);
    }
    {
        // A thin limb through the middle of a mesh cell: no cloth vertex is near it. A vertex-based body query cannot see
        // this (the case behind fingers through the skirt); the triangle measure must.
        const GarmentMesh finger = cylinder(0.006f, -0.2f, 0.2f, 12, 8);
        GarmentMesh rotated = finger;   // along z, through the cloth plane
        for (Vec3& v : rotated.vertices) v = Vec3(v.x, v.z, v.y);
        for (size_t t = 0; t + 2 < rotated.indices.size(); t += 3) std::swap(rotated.indices[t + 1], rotated.indices[t + 2]);
        Scene s(rotated);
        Cloth c = grid(0.0f, 0.15f, 0.025f, 0.0125f, 0.0125f);
        s.intersector.setCloth(c.tris);
        const ArmClothIntersection r = s.intersector.measure(s.collider, c.P);
        const PenetrationStats vertexBased = s.collider.measure(c.P);
        std::printf("METRIC finger pairs=%zu inside=%zu depth_mm=%.2f vertex_based_penetrating=%zu\n", r.pairs, r.clothVerticesInside, r.maxDepth * 1000.0f, vertexBased.penetrating);
        CLO3D_CHECK(r.visiblePairs > 0);
        CLO3D_CHECK(r.clothVerticesInside == 0 && vertexBased.penetrating == 0);
    }
    {
        // Far away: nothing.
        Scene s(forearm);
        Cloth c = grid(1.0f);
        s.intersector.setCloth(c.tris);
        CLO3D_CHECK(s.intersector.measure(s.collider, c.P).pairs == 0);
    }
    std::printf("PASS: arm cloth intersection\n");
    return 0;
}
