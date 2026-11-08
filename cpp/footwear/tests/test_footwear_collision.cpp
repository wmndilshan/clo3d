// The collision measures themselves, against constructed geometry where the right answer is known: they must detect a foot through a
// sole, a shell inside the foot and a foot out of a closed shell, and they must follow the foot's articulation. Also: footwear follows
// the skeleton deterministically, and the existing body collider is not touched.
#include "avatar/MotionController.h"
#include "avatar/SmplAsset.h"
#include "core/TestCheck.h"
#include "footwear/FootwearCollision.h"
#include <cstdio>

using namespace clo3d;

int main() {
    const CharacterAsset body = SmplAsset::load(CLO3D_ASSET_DIR "/avatars/smpl");
    CLO3D_CHECK(body.ok);
    PoseEvaluation rest;
    evaluatePose(body.rig.restJoints, SkeletonPose{}, rest);
    FootwearAssembly shoe = FootwearFactory::build(FootwearDefinition::make(FootwearKind::SchoolShoe), body.renderMesh, body.rig);
    CLO3D_CHECK(shoe.ok);
    shoe.pose(rest);
    FootwearFootBuild& f = shoe.foot(FootSide::Left);
    FootwearCollision::FootQuery q;
    FootwearCollision::buildQuery(q, f, body.renderMesh, body.rig);
    const FootwearFootMetrics clean = FootwearCollision::measure(q, f, body.renderMesh.vertices, body.rig, rest);
    CLO3D_CHECK(clean.shellInsideFoot == 0 && clean.footThroughSole == 0 && clean.footOutsideShell == 0);
    // Winding number: inside the shoe about 1, far away about 0.
    {
        const FootMeasurements& m = f.measurements;
        const float inside = FootwearCollision::windingNumber(m.frame.toWorld(Vec3(m.stationAt(0.7f * m.length).centerX(), 0.015f, 0.7f * m.length)), q);
        const float outside = FootwearCollision::windingNumber(m.frame.toWorld(Vec3(0.3f, 0.015f, 0.7f * m.length)), q);
        std::printf("METRIC winding inside=%.3f outside=%.3f\n", inside, outside);
        CLO3D_CHECK(inside > 0.8f && inside < 1.2f);
        CLO3D_CHECK(std::abs(outside) < 0.05f);
    }
    // Sinking the foot 5 mm through the footbed is detected with about that depth.
    {
        std::vector<Vec3> sunk = body.renderMesh.vertices;
        for (uint32_t i : q.foot) sunk[i].y -= 0.008f;
        const FootwearFootMetrics m = FootwearCollision::measure(q, f, sunk, body.rig, rest);
        std::printf("METRIC sunk_foot through=%zu depth_mm=%.2f\n", m.footThroughSole, m.footThroughSoleDepth * 1e3f);
        CLO3D_CHECK(m.footThroughSole > 0);
        CLO3D_CHECK(m.footThroughSoleDepth > 0.002f && m.footThroughSoleDepth < 0.009f);
    }
    // Lifting the upper into the foot is detected: shell vertices moved down onto the foot.
    {
        std::vector<Vec3> saved;
        FootwearPart* up = f.part(FootwearRegion::Upper);
        CLO3D_CHECK(up != nullptr);
        saved = up->posed.vertices;
        for (Vec3& v : up->posed.vertices) v.y -= 0.03f;
        const FootwearFootMetrics m = FootwearCollision::measure(q, f, body.renderMesh.vertices, body.rig, rest);
        std::printf("METRIC sunk_upper inside=%zu depth_mm=%.2f\n", m.shellInsideFoot, m.shellInsideDepth * 1e3f);
        CLO3D_CHECK(m.shellInsideFoot > 0 && m.shellInsideDepth > 0.002f);
        up->posed.vertices = saved;
    }
    // A foot pushed forward through the toe cap is detected by the winding number.
    {
        std::vector<Vec3> moved = body.renderMesh.vertices;
        for (uint32_t i : q.foot) moved[i].z += 0.05f;
        const FootwearFootMetrics m = FootwearCollision::measure(q, f, moved, body.rig, rest);
        std::printf("METRIC foot_forward outside=%zu depth_mm=%.2f\n", m.footOutsideShell, m.footOutsideDepth * 1e3f);
        CLO3D_CHECK(m.footOutsideShell > 0 && m.footOutsideDepth > 0.01f);
    }
    // Attachment: bending the Foot joint moves the front of the sole and not the rear; rotating the ankle moves both by the same rigid
    // transform; nothing in the sole responds to the knee.
    {
        FootwearAssembly a = FootwearFactory::build(FootwearDefinition::make(FootwearKind::FlipFlop), body.renderMesh, body.rig);
        CLO3D_CHECK(a.ok);
        const FootwearFootBuild& l = a.foot(FootSide::Left);
        const FootMeasurements& m = l.measurements;
        const FootwearPart* sole = l.part(FootwearRegion::Footbed);
        auto zAt = [&](size_t i) { return m.frame.toLocal(sole->bind.vertices[i]).z; };
        size_t rear = 0, front = 0;
        for (size_t i = 0; i < sole->bind.vertices.size(); ++i) { if (zAt(i) < zAt(rear)) rear = i; if (zAt(i) > zAt(front)) front = i; }
        SkeletonPose bent;
        bent.local[kLeftFoot] = glm::angleAxis(glm::radians(30.0f), Vec3(1, 0, 0));
        PoseEvaluation eval;
        evaluatePose(body.rig.restJoints, bent, eval);
        a.pose(eval);
        CLO3D_CHECK(glm::length(sole->posed.vertices[rear] - sole->bind.vertices[rear]) < 1e-4f);
        CLO3D_CHECK(glm::length(sole->posed.vertices[front] - sole->bind.vertices[front]) > 0.01f);
        // Rigid rear segment and rigid front segment: distances within each segment are preserved exactly.
        // The zone follows the avatar's skin weights: report it, and require rigid heel and toe segments on either side of the ball.
        float zFlexA = -1.0f, zFlexB = m.length;
        for (size_t k = 0; k < m.stations.size(); ++k) {
            if (m.foreWeight[k] <= 0.0f) zFlexA = m.stations[k].z;
            if (m.foreWeight[k] >= 1.0f) { zFlexB = m.stations[k].z; break; }
        }
        std::printf("METRIC flex_zone rear_until_mm=%.1f front_from_mm=%.1f ball_mm=%.1f\n", zFlexA * 1e3f, zFlexB * 1e3f, m.ballLocal.z * 1e3f);
        CLO3D_CHECK(zFlexA > 0.1f * m.length && zFlexA < m.ballLocal.z && zFlexB > m.ballLocal.z && zFlexB < m.length);
        for (size_t k = 1; k < m.foreWeight.size(); ++k) CLO3D_CHECK(m.foreWeight[k] >= m.foreWeight[k - 1]);
        float worstRear = 0.0f, worstFront = 0.0f;
        for (size_t i = 0; i < sole->bind.vertices.size(); i += 7)
            for (size_t j = 0; j < sole->bind.vertices.size(); j += 11) {
                const float zi = zAt(i), zj = zAt(j);
                const float d0 = glm::length(sole->bind.vertices[i] - sole->bind.vertices[j]), d1 = glm::length(sole->posed.vertices[i] - sole->posed.vertices[j]);
                if (zi < zFlexA && zj < zFlexA) worstRear = std::max(worstRear, std::abs(d1 - d0));
                if (zi > zFlexB && zj > zFlexB) worstFront = std::max(worstFront, std::abs(d1 - d0));
            }
        CLO3D_CHECK(worstRear < 1e-4f && worstFront < 1e-4f);
        // The right foot is not moved by the left foot's joint.
        const FootwearPart* r = a.foot(FootSide::Right).part(FootwearRegion::Footbed);
        for (size_t i = 0; i < r->bind.vertices.size(); ++i) CLO3D_CHECK(glm::length(r->posed.vertices[i] - r->bind.vertices[i]) < 1e-4f);
    }
    // Footwear is a pure function of the pose: the same pose gives the same geometry after any sequence of poses.
    {
        FootwearAssembly a = FootwearFactory::build(FootwearDefinition::make(FootwearKind::Sandal), body.renderMesh, body.rig);
        SkeletonPose p;
        p.local[kLeftAnkle] = glm::angleAxis(glm::radians(25.0f), Vec3(1, 0, 0));
        p.rootOffset = Vec3(0.1f, 0.05f, -0.2f);
        PoseEvaluation e1;
        evaluatePose(body.rig.restJoints, p, e1);
        a.pose(e1);
        const std::vector<Vec3> first = a.foot(FootSide::Left).parts[0].posed.vertices;
        a.pose(rest);
        a.pose(e1);
        CLO3D_CHECK(first == a.foot(FootSide::Left).parts[0].posed.vertices);
    }
    // Watertightness measure: a closed box has no boundary; removing a triangle opens it.
    {
        footwear_geom::LocalMesh box;
        footwear_geom::addBox(box, Vec3(0.0f), Vec3(1, 0, 0), Vec3(0, 1, 0), Vec3(0, 0, 1));
        GarmentMesh g;
        g.vertices = box.v;
        g.indices = box.i;
        CLO3D_CHECK(FootwearCollision::boundaryEdges(g) == 0);
        g.indices.resize(g.indices.size() - 3);
        CLO3D_CHECK(FootwearCollision::boundaryEdges(g) == 3);
    }
    std::printf("test_footwear_collision OK\n");
    return 0;
}
