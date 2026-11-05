#pragma once
#include "../geometry/Math.h"
#include "../garment/Material.h"
#include "../geometry/Mesh.h"
#include "../scene/BodySurfaceQuery.h"
#include <vector>
#include <memory>

namespace clo3d {

struct ClothParticle {
    Vec3 position{0.0f};
    Vec3 prevPosition{0.0f};
    Vec3 velocity{0.0f};
    float mass = 1.0f;
    float invMass = 1.0f;
    bool pinned = false;
};

struct DistanceConstraint {
    size_t p1;
    size_t p2;
    float restLength;
    float stiffness = 0.9f;
};

class IClothSolver {
public:
    virtual ~IClothSolver() = default;
    virtual void initialize(const GarmentMesh& mesh, const FabricMaterial& mat) = 0;
    virtual void step(float dt, const BodySurfaceQuery& bodyQuery) = 0;
    virtual GarmentMesh getDeformedMesh() const = 0;
};

class PBDClothSolver : public IClothSolver {
public:
    void initialize(const GarmentMesh& mesh, const FabricMaterial& mat) override {
        m_baseMesh = mesh;
        m_material = mat;
        m_particles.clear();
        m_constraints.clear();

        m_particles.reserve(mesh.vertices.size());
        for (size_t i = 0; i < mesh.vertices.size(); ++i) {
            ClothParticle pt;
            pt.position = mesh.vertices[i];
            pt.prevPosition = mesh.vertices[i];
            pt.mass = 0.1f;
            pt.invMass = 10.0f;
            // Pin neck / top vertices for initial stability
            if (pt.position.y > 1.6f) {
                pt.pinned = true;
                pt.invMass = 0.0f;
            }
            m_particles.push_back(pt);
        }

        // Generate triangle edge distance constraints
        for (size_t i = 0; i < mesh.indices.size(); i += 3) {
            uint32_t idx0 = mesh.indices[i];
            uint32_t idx1 = mesh.indices[i + 1];
            uint32_t idx2 = mesh.indices[i + 2];

            addConstraint(idx0, idx1);
            addConstraint(idx1, idx2);
            addConstraint(idx2, idx0);
        }
    }

    enum class QualityTier {
        PREVIEW,
        STANDARD,
        HIGH
    };

    void setQualityTier(QualityTier tier) {
        m_qualityTier = tier;
    }

    void step(float dt, const BodySurfaceQuery& bodyQuery) override {
        Vec3 gravity(0.0f, -9.81f, 0.0f);
        int substeps = (m_qualityTier == QualityTier::HIGH) ? 4 : ((m_qualityTier == QualityTier::STANDARD) ? 2 : 1);
        int constraintIters = (m_qualityTier == QualityTier::HIGH) ? 10 : 5;
        float sub_dt = dt / static_cast<float>(substeps);
        float damping = 0.98f;

        for (int sub = 0; sub < substeps; ++sub) {
            // 1. Predict positions & apply damping
            for (auto& p : m_particles) {
                if (p.pinned) continue;
                p.velocity = (p.velocity + gravity * sub_dt) * damping;
                p.prevPosition = p.position;
                p.position += p.velocity * sub_dt;
            }

            // 2. Solve Distance Constraints
            for (int iter = 0; iter < constraintIters; ++iter) {
                for (const auto& c : m_constraints) {
                    auto& p1 = m_particles[c.p1];
                    auto& p2 = m_particles[c.p2];

                    Vec3 delta = p2.position - p1.position;
                    float len = glm::length(delta);
                    if (len < 1e-6f) continue;

                    float diff = (len - c.restLength) / len;
                    Vec3 corr = delta * 0.5f * c.stiffness * diff;

                    if (!p1.pinned) p1.position += corr;
                    if (!p2.pinned) p2.position -= corr;
                }

                // 3. Body Collisions with collision offset
                float offset = (m_qualityTier == QualityTier::HIGH) ? 0.02f : 0.05f;
                for (auto& p : m_particles) {
                    if (p.pinned) continue;
                    Vec3 normal;
                    Vec3 cp = bodyQuery.closestPoint(p.position, normal);
                    float dist = glm::distance(p.position, cp);
                    if (dist < offset) {
                        p.position = cp + normal * offset;
                    }
                }
            }

            // 4. Update velocities
            for (auto& p : m_particles) {
                if (p.pinned) continue;
                p.velocity = (p.position - p.prevPosition) / sub_dt;
            }
        }
    }

    GarmentMesh getDeformedMesh() const override {
        GarmentMesh mesh = m_baseMesh;
        for (size_t i = 0; i < m_particles.size(); ++i) {
            mesh.vertices[i] = m_particles[i].position;
        }
        mesh.computeNormals();
        return mesh;
    }

private:
    void addConstraint(uint32_t i1, uint32_t i2) {
        float rest = glm::distance(m_baseMesh.vertices[i1], m_baseMesh.vertices[i2]);
        m_constraints.push_back(DistanceConstraint{i1, i2, rest, 0.9f});
    }

    GarmentMesh m_baseMesh;
    FabricMaterial m_material;
    std::vector<ClothParticle> m_particles;
    std::vector<DistanceConstraint> m_constraints;
    QualityTier m_qualityTier = QualityTier::STANDARD;
};

} // namespace clo3d
