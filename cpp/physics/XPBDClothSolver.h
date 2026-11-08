#pragma once
#include "XPBDConstraints.h"
#include "../geometry/Mesh.h"
#include "../scene/BodySurfaceQuery.h"
#include "../garment/Material.h"
#include <vector>
#include <map>
#include <set>
#include <array>
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <algorithm>
#include <chrono>
#include <functional>

namespace clo3d {

// A real, executable XPBD cloth solver: distance + bending constraints
// built from actual mesh topology (triangle edges and shared-edge
// triangle pairs), substepped semi-implicit Euler integration with
// gravity, and compliance-based constraint solving (see
// XPBDConstraints.h). This is the class that is actually instantiated and
// stepped by the desktop application's render loop — see
// apps/desktop/src/main.cpp. Previously (per audit/06_physics_audit.md)
// this correct XPBD math existed but was never instantiated anywhere;
// the reachable solver was a different, plain-PBD class that main.cpp
// also never called.
class XPBDClothSolver {
public:
    struct Diagnostics {
        int particleCount = 0;
        int distanceConstraintCount = 0;
        int warpConstraintCount = 0;
        int weftConstraintCount = 0;
        int shearConstraintCount = 0;
        int bendingConstraintCount = 0;
        int stepsExecuted = 0;
        float meanDistanceConstraintError = 0.0f;
        float maxDistanceConstraintError = 0.0f;
        bool converged = false;
    };

    std::vector<Vec3> positions;
    std::vector<Vec3> prevPositions;
    std::vector<Vec3> velocities;
    std::vector<float> invMass;
    std::vector<XPBDDistanceConstraintData> distanceConstraints;
    std::vector<XPBDBendingConstraintData> bendingConstraints;
    std::vector<XPBDSewingConstraintData> sewingConstraints;
    std::vector<XPBDAttachmentConstraintData> attachmentConstraints;   // cloth-to-cloth attachments (empty by default)
    std::vector<XPBDTetherData> tethers;                               // long-range attachments (empty by default)

    Vec3 gravity{0.0f, -9.81f, 0.0f};
    int substeps = 4;
    int iterationsPerSubstep = 6;

    // Self-collision: real spatial-hash broad phase + position-based
    // minimum-separation correction (see resolveSelfCollisions below).
    // Previously (audit/06_physics_audit.md §3) no self-collision existed
    // anywhere in the C++ physics tree at all.
    bool selfCollisionEnabled = true;
    float particleRadius = 0.02f;  // meters; minimum allowed particle separation = 2 * particleRadius

    // Optional per-substep callback (substepIndex, substepCount), invoked after constraint projection and
    // self-collision and before velocities are derived. Used by body-collision and surface-attachment code.
    std::function<void(int, int)> substepHook;
    // Optional contact-constraint hooks (unset by default): contactDetectHook(substep, substeps) runs once per substep
    // after prediction, contactSolveHook() after every constraint iteration, so contacts are solved interleaved with
    // the cloth constraints (ClothTriangleCollision self-collision).
    std::function<void(int, int)> contactDetectHook;
    std::function<void()> contactSolveHook;
    bool contactSolveFirst = false;   // true: contactSolveHook at the start of every iteration (before stretch) instead of last

    // Bending gradient: false (default) = central finite differences (solveBending); true = closed-form gradient of
    // the same constraint (solveBendingAnalytic), ~25x cheaper. See XPBDConstraints.h.
    bool analyticBendingGradient = false;

    Diagnostics diagnostics;
    std::set<uint64_t> structurallyAdjacent;  // pairs directly linked by a distance/bending/sewing constraint

    // Directional Orthotropic Material Properties
    struct OrthotropicMaterialInput {
        std::string name = "Generic Orthotropic Fabric";
        float density_kg_m2 = 0.20f;
        float stretch_warp_N_m = 1000.0f;     // Warp tensile stiffness C_t,warp
        float stretch_weft_N_m = 1000.0f;     // Weft tensile stiffness C_t,weft
        // Compliance assigned to diagonal ("bias") mesh edges, i.e. edges whose
        // rest-pose UV direction falls more than 22.5 degrees from both the
        // warp and weft axes. This is NOT a decoupled shear modulus: a
        // diagonal distance constraint measures the length change of the
        // cell diagonal, which responds to axial (warp/weft) strain as well
        // as true shear. An independent derivation (unit cell, first order)
        // gives diagonal strain ~= warp_strain/2 under pure uniaxial warp
        // stretch, ~= shear_angle/2 under pure shear, and = strain under
        // pure equibiaxial stretch - i.e. under the biaxial/drape-dominated
        // deformation typical of garment simulation, this parameter is
        // maximally coupled to axial strain, not isolated to shear. Do not
        // treat calibration/sensitivity results for this parameter as an
        // identified physical shear modulus; see FabricCalibrationBenchmarks.h
        // ::runBiasExtension for the corresponding benchmark-side caveat, and
        // cpp/physics/tests/test_wave5_nonlinear_physics.cpp::
        // test_shear_tensile_coupling_measurement for a direct, measured
        // demonstration of this coupling. A true decoupled shear constraint
        // would need a material-frame, rotation-invariant shear measure
        // (e.g. a triangle-based Baraff-Witkin-style condition on the
        // deformed warp/weft edge directions) - not yet implemented.
        float shear_stiffness_N_m = 250.0f;
        float bending_warp_Nm = 1e-4f;        // Flexural rigidity resisting warp bending B_warp
        float bending_weft_Nm = 1e-4f;        // Flexural rigidity resisting weft bending B_weft
        FabricTensileCurve warpCurve;         // Optional nonlinear warp tensile curve T(eps)
        FabricTensileCurve weftCurve;         // Optional nonlinear weft tensile curve T(eps)
    };

    FabricTensileCurve warpTensileCurve;
    FabricTensileCurve weftTensileCurve;

    void setNonlinearTensileCurves(const FabricTensileCurve& warp, const FabricTensileCurve& weft) {
        warpTensileCurve = warp;
        weftTensileCurve = weft;
    }

    // Builds particles + constraints from real mesh topology: one
    // distance constraint per unique triangle edge, one bending
    // constraint per pair of triangles sharing an edge (using their
    // opposite vertices). distanceCompliance/bendingCompliance are in
    // XPBD units (m/N, i.e. inverse stiffness); 0 = perfectly rigid.
    void initFromMesh(const GarmentMesh& mesh, float distanceCompliance = 1e-7f,
                       float bendingCompliance = 1e-6f, float particleMassKg = 0.01f) {
        positions = mesh.vertices;
        prevPositions = mesh.vertices;
        velocities.assign(mesh.vertices.size(), Vec3(0.0f));
        invMass.assign(mesh.vertices.size(), particleMassKg > 0.0f ? 1.0f / particleMassKg : 0.0f);
        diagnostics.particleCount = static_cast<int>(positions.size());
        distanceConstraints.clear();
        bendingConstraints.clear();
        sewingConstraints.clear();

        // Unique edges -> distance constraints. Also track which two
        // triangles (and their opposite vertex) share each edge, to build
        // bending constraints.
        struct EdgeKey {
            uint32_t a, b;
            bool operator<(const EdgeKey& o) const {
                if (a != o.a) return a < o.a;
                return b < o.b;
            }
        };
        struct EdgeInfo {
            std::vector<uint32_t> oppositeVerts;  // opposite vertex per adjacent triangle
        };
        std::map<EdgeKey, EdgeInfo> edgeMap;

        auto addEdge = [&](uint32_t v0, uint32_t v1, uint32_t opposite) {
            EdgeKey key{std::min(v0, v1), std::max(v0, v1)};
            edgeMap[key].oppositeVerts.push_back(opposite);
        };

        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            uint32_t i0 = mesh.indices[i], i1 = mesh.indices[i + 1], i2 = mesh.indices[i + 2];
            addEdge(i0, i1, i2);
            addEdge(i1, i2, i0);
            addEdge(i2, i0, i1);
        }

        for (const auto& [key, info] : edgeMap) {
            float restLength = glm::length(mesh.vertices[key.a] - mesh.vertices[key.b]);
            if (restLength < 1e-9f) continue;  // degenerate edge, skip
            distanceConstraints.push_back({key.a, key.b, restLength, distanceCompliance, 0.0f});
            structurallyAdjacent.insert(pairKey(key.a, key.b));

            if (info.oppositeVerts.size() == 2) {
                Vec3 e = mesh.vertices[key.b] - mesh.vertices[key.a];
                float eLen = glm::length(e);
                Vec3 n1 = glm::cross(e, mesh.vertices[info.oppositeVerts[0]] - mesh.vertices[key.a]);
                Vec3 n2 = glm::cross(mesh.vertices[info.oppositeVerts[1]] - mesh.vertices[key.a], e);
                float alt1 = glm::length(n1) / (eLen + 1e-9f);
                float alt2 = glm::length(n2) / (eLen + 1e-9f);
                if (alt1 >= 0.002f && alt2 >= 0.002f) {
                    float restAngle = XPBDConstraintSolver::dihedralAngle(
                        mesh.vertices[key.a], mesh.vertices[key.b],
                        mesh.vertices[info.oppositeVerts[0]], mesh.vertices[info.oppositeVerts[1]]);
                    bendingConstraints.push_back({key.a, key.b, info.oppositeVerts[0],
                                                   info.oppositeVerts[1], restAngle, bendingCompliance, 0.0f});
                }
            }
        }
    }

    void projectOutsideBody(const BodySurfaceQuery& bodyQuery, float offset) {
        for (size_t i = 0; i < positions.size(); ++i) {
            if (i < invMass.size() && invMass[i] <= 0.0f) continue;
            auto& p = positions[i];
            Vec3 normal;
            const Vec3 surface = bodyQuery.closestPoint(p, normal);
            if (glm::dot(p - surface, normal) < offset) {
                p = surface + normal * offset;
                if (i < prevPositions.size()) prevPositions[i] = p;
                if (i < velocities.size()) velocities[i] = Vec3(0.0f);
            }
        }
    }

    // Garment support points: shoulder/collar vertices remain attached to the
    // avatar while the rest of the cloth responds to gravity and constraints.
    void pinVerticesAbove(float minimumY) {
        for (size_t i = 0; i < positions.size(); ++i) {
            if (positions[i].y >= minimumY && i < invMass.size()) {
                invMass[i] = 0.0f;
                if (i < velocities.size()) velocities[i] = Vec3(0.0f);
                if (i < prevPositions.size()) prevPositions[i] = positions[i];
            }
        }
    }

    // Initialize from directional orthotropic fabric properties:
    // - stretch_warp_N_m, stretch_weft_N_m, shear_stiffness_N_m
    // - bending_warp_Nm, bending_weft_Nm
    // Maps edges using mesh UV coordinates (with U -> warp, V -> weft).
    void initFromOrthotropicPhysicalProperties(const GarmentMesh& mesh,
                                              const OrthotropicMaterialInput& mat,
                                              const Vec2& warpDirUV = Vec2(1.0f, 0.0f)) {
        positions = mesh.vertices;
        prevPositions = mesh.vertices;
        velocities.assign(mesh.vertices.size(), Vec3(0.0f));
        distanceConstraints.clear();
        bendingConstraints.clear();
        sewingConstraints.clear();
        structurallyAdjacent.clear();

        diagnostics.warpConstraintCount = 0;
        diagnostics.weftConstraintCount = 0;
        diagnostics.shearConstraintCount = 0;

        Vec2 warpUnit = glm::length(warpDirUV) > 1e-6f ? glm::normalize(warpDirUV) : Vec2(1.0f, 0.0f);
        Vec2 weftUnit = Vec2(-warpUnit.y, warpUnit.x); // Orthogonal in UV space

        // 1. Barycentric lumped mass from triangle areas
        std::vector<float> vertexMass(mesh.vertices.size(), 0.0f);
        struct TriInfo {
            float area;
        };
        std::vector<TriInfo> triInfos;
        triInfos.reserve(mesh.indices.size() / 3);

        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            uint32_t i0 = mesh.indices[i], i1 = mesh.indices[i + 1], i2 = mesh.indices[i + 2];
            Vec3 v0 = mesh.vertices[i0], v1 = mesh.vertices[i1], v2 = mesh.vertices[i2];
            float area = 0.5f * glm::length(glm::cross(v1 - v0, v2 - v0));
            triInfos.push_back({area});

            float triMass = mat.density_kg_m2 * area;
            float perVertMass = triMass / 3.0f;
            vertexMass[i0] += perVertMass;
            vertexMass[i1] += perVertMass;
            vertexMass[i2] += perVertMass;
        }

        invMass.resize(mesh.vertices.size());
        for (size_t i = 0; i < mesh.vertices.size(); ++i) {
            float m = std::max(vertexMass[i], 1e-6f);
            invMass[i] = 1.0f / m;
        }

        // 2. Collect triangle topology per edge
        struct EdgeKey {
            uint32_t a, b;
            bool operator<(const EdgeKey& o) const {
                if (a != o.a) return a < o.a;
                return b < o.b;
            }
        };
        struct EdgeInfo {
            std::vector<uint32_t> oppositeVerts;
            std::vector<size_t> triIndices;
        };
        std::map<EdgeKey, EdgeInfo> edgeMap;

        auto addEdge = [&](uint32_t v0, uint32_t v1, uint32_t opposite, size_t triIdx) {
            EdgeKey key{std::min(v0, v1), std::max(v0, v1)};
            edgeMap[key].oppositeVerts.push_back(opposite);
            edgeMap[key].triIndices.push_back(triIdx);
        };

        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            size_t triIdx = i / 3;
            uint32_t i0 = mesh.indices[i], i1 = mesh.indices[i + 1], i2 = mesh.indices[i + 2];
            addEdge(i0, i1, i2, triIdx);
            addEdge(i1, i2, i0, triIdx);
            addEdge(i2, i0, i1, triIdx);
        }

        bool hasUVs = (mesh.uvs.size() == mesh.vertices.size());

        // 3. Form distance & bending constraints with orthotropic directional mapping
        for (const auto& [key, info] : edgeMap) {
            float restLength = glm::length(mesh.vertices[key.a] - mesh.vertices[key.b]);
            if (restLength < 1e-9f) continue;

            float tributaryArea = 0.0f;
            for (size_t t : info.triIndices) {
                tributaryArea += triInfos[t].area;
            }

            // Determine edge orientation in UV space
            Vec2 edgeDirUV;
            if (hasUVs) {
                edgeDirUV = mesh.uvs[key.b] - mesh.uvs[key.a];
            }
            if (glm::length(edgeDirUV) < 1e-7f) {
                // Fallback to planar XZ coordinates (X -> warp, Z -> weft)
                edgeDirUV = Vec2(mesh.vertices[key.b].x - mesh.vertices[key.a].x,
                                 mesh.vertices[key.b].z - mesh.vertices[key.a].z);
            }
            if (glm::length(edgeDirUV) > 1e-7f) {
                edgeDirUV = glm::normalize(edgeDirUV);
            } else {
                edgeDirUV = warpUnit;
            }

            // Project onto warp and weft axes
            float cosWarp = std::fabs(glm::dot(edgeDirUV, warpUnit));
            float sinWarp = std::fabs(glm::dot(edgeDirUV, weftUnit));

            // Discrete classification (unchanged 22.5 deg threshold): retained
            // ONLY to (a) select which nonlinear tensile curve, if any,
            // applies during solving (see XPBDConstraintSolver::solveDistance -
            // nonlinear curves are still per-bucket, not continuously blended)
            // and (b) preserve the existing warp/weft/shear diagnostic counts.
            // It no longer determines the LINEAR stiffness value used to
            // build distCompliance below - see blendOrthotropicStretchStiffness.
            ConstraintOrientation orient = ConstraintOrientation::SHEAR;
            if (cosWarp >= 0.92388f) {
                orient = ConstraintOrientation::WARP;
                diagnostics.warpConstraintCount++;
            } else if (sinWarp >= 0.92388f) {
                orient = ConstraintOrientation::WEFT;
                diagnostics.weftConstraintCount++;
            } else {
                diagnostics.shearConstraintCount++;
            }

            float Kshear = (mat.shear_stiffness_N_m > 0.0f) ? mat.shear_stiffness_N_m :
                0.5f * (mat.stretch_warp_N_m + mat.stretch_weft_N_m);
            float effectiveStretchK = blendOrthotropicStretchStiffness(
                cosWarp, sinWarp, mat.stretch_warp_N_m, mat.stretch_weft_N_m, Kshear);

            float distCompliance = 1e-7f;
            if (effectiveStretchK > 0.0f && tributaryArea > 1e-9f) {
                distCompliance = (restLength * restLength) / (effectiveStretchK * tributaryArea);
            }

            distanceConstraints.push_back({key.a, key.b, restLength, distCompliance, 0.0f, orient, tributaryArea});
            structurallyAdjacent.insert(pairKey(key.a, key.b));

            // Directional Bending constraint for shared interior edges
            if (info.oppositeVerts.size() == 2) {
                Vec3 e = mesh.vertices[key.b] - mesh.vertices[key.a];
                float eLen = glm::length(e);
                Vec3 n1 = glm::cross(e, mesh.vertices[info.oppositeVerts[0]] - mesh.vertices[key.a]);
                Vec3 n2 = glm::cross(mesh.vertices[info.oppositeVerts[1]] - mesh.vertices[key.a], e);
                float alt1 = glm::length(n1) / (eLen + 1e-9f);
                float alt2 = glm::length(n2) / (eLen + 1e-9f);

                if (alt1 >= 0.002f && alt2 >= 0.002f) {
                    float restAngle = XPBDConstraintSolver::dihedralAngle(
                        mesh.vertices[key.a], mesh.vertices[key.b],
                        mesh.vertices[info.oppositeVerts[0]], mesh.vertices[info.oppositeVerts[1]]);

                    // Directional bending: folding along a weft-aligned hinge bends the warp fibers (B_warp).
                    // Folding along a warp-aligned hinge bends the weft fibers (B_weft).
                    // Hinge edge direction in UV:
                    // B_effective = B_warp * sinWarp^2 + B_weft * cosWarp^2
                    float effectiveB = mat.bending_warp_Nm * (sinWarp * sinWarp) +
                                      mat.bending_weft_Nm * (cosWarp * cosWarp);
                    if (effectiveB <= 0.0f) {
                        effectiveB = std::max(mat.bending_warp_Nm, mat.bending_weft_Nm);
                    }

                    float bendCompliance = 1e-6f;
                    if (effectiveB > 0.0f && eLen > 1e-9f) {
                        bendCompliance = (alt1 + alt2) / (2.0f * effectiveB * eLen);
                    }

                    bendingConstraints.push_back({key.a, key.b, info.oppositeVerts[0],
                                                   info.oppositeVerts[1], restAngle, bendCompliance, 0.0f});
                }
            }
        }

        diagnostics.particleCount = static_cast<int>(mesh.vertices.size());
        diagnostics.distanceConstraintCount = static_cast<int>(distanceConstraints.size());
        diagnostics.bendingConstraintCount = static_cast<int>(bendingConstraints.size());

        warpTensileCurve = mat.warpCurve;
        weftTensileCurve = mat.weftCurve;
    }

    // Initialize from isotropic physical properties (delegates to orthotropic model with equal parameters)
    void initFromPhysicalProperties(const GarmentMesh& mesh,
                                    float density_kg_m2,
                                    float stretchStiffness_N_m,
                                    float bendingStiffness_Nm) {
        OrthotropicMaterialInput mat;
        mat.density_kg_m2 = density_kg_m2;
        mat.stretch_warp_N_m = stretchStiffness_N_m;
        mat.stretch_weft_N_m = stretchStiffness_N_m;
        mat.shear_stiffness_N_m = stretchStiffness_N_m; // Isotropic shear spring equal to tensile
        mat.bending_warp_Nm = bendingStiffness_Nm;
        mat.bending_weft_Nm = bendingStiffness_Nm;
        initFromOrthotropicPhysicalProperties(mesh, mat);
    }

    void initFromFabricMaterial(const GarmentMesh& mesh, const FabricMaterial& mat) {
        OrthotropicMaterialInput oMat;
        oMat.name = mat.name;
        oMat.density_kg_m2 = mat.density_kg_m2;
        oMat.stretch_warp_N_m = mat.stretch_warp;
        oMat.stretch_weft_N_m = mat.stretch_weft;
        oMat.shear_stiffness_N_m = (mat.shear_stiffness > 0.0f) ? mat.shear_stiffness :
            0.5f * (mat.stretch_warp + mat.stretch_weft);
        oMat.bending_warp_Nm = mat.bending_stiffness;
        oMat.bending_weft_Nm = mat.bending_stiffness;
        initFromOrthotropicPhysicalProperties(mesh, oMat);
    }

    float getTotalMass() const {
        float total = 0.0f;
        for (float invM : invMass) {
            if (invM > 0.0f) total += (1.0f / invM);
        }
        return total;
    }

    void pin(uint32_t particleIndex) {
        if (particleIndex < invMass.size()) invMass[particleIndex] = 0.0f;
    }

    void addSewingConstraint(uint32_t p1, uint32_t p2, float compliance = 1e-8f) {
        float restDistance = glm::length(positions[p1] - positions[p2]);
        sewingConstraints.push_back({p1, p2, restDistance, compliance, 0.0f});
        structurallyAdjacent.insert(pairKey(p1, p2));
    }

    static uint64_t pairKey(uint32_t a, uint32_t b) {
        if (a > b) std::swap(a, b);
        return (static_cast<uint64_t>(a) << 32) | static_cast<uint64_t>(b);
    }

    // Real spatial-hash broad phase (uniform grid, cell size = 2 *
    // particleRadius) + narrow-phase minimum-separation position
    // correction. Runs in effectively O(n) for a spatially-distributed
    // cloth mesh rather than O(n^2). Structurally adjacent particles
    // (directly connected by a distance/bending/sewing constraint) are
    // excluded, since their target separation is governed by that
    // constraint's rest length instead.
    void resolveSelfCollisions() {
        if (!selfCollisionEnabled || positions.size() < 2) return;
        float cellSize = std::max(particleRadius * 2.0f, 1e-4f);
        auto cellOf = [&](const Vec3& p) {
            return std::array<int, 3>{
                static_cast<int>(std::floor(p.x / cellSize)),
                static_cast<int>(std::floor(p.y / cellSize)),
                static_cast<int>(std::floor(p.z / cellSize))
            };
        };
        auto hashCell = [](const std::array<int, 3>& c) {
            uint64_t h = static_cast<uint64_t>(static_cast<int64_t>(c[0]) & 0x1FFFFF);
            h = (h << 21) | static_cast<uint64_t>(static_cast<int64_t>(c[1]) & 0x1FFFFF);
            h = (h << 21) | static_cast<uint64_t>(static_cast<int64_t>(c[2]) & 0x1FFFFF);
            return h;
        };

        std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
        grid.reserve(positions.size());
        for (uint32_t i = 0; i < positions.size(); ++i)
            grid[hashCell(cellOf(positions[i]))].push_back(i);

        float minDist = 2.0f * particleRadius;
        for (uint32_t i = 0; i < positions.size(); ++i) {
            auto c = cellOf(positions[i]);
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dz = -1; dz <= 1; ++dz) {
                        auto neighborCell = std::array<int, 3>{c[0] + dx, c[1] + dy, c[2] + dz};
                        auto it = grid.find(hashCell(neighborCell));
                        if (it == grid.end()) continue;
                        for (uint32_t j : it->second) {
                            if (j <= i) continue;  // each unordered pair once
                            if (adjacencyFast_ ? adjacencyFast_->count(pairKey(i, j)) != 0 : structurallyAdjacent.count(pairKey(i, j)) != 0) continue;
                            float w1 = invMass[i], w2 = invMass[j];
                            float wSum = w1 + w2;
                            if (wSum <= 0.0f) continue;
                            Vec3 delta = positions[i] - positions[j];
                            float dist = glm::length(delta);
                            if (dist >= minDist || dist < 1e-9f) continue;
                            Vec3 n = delta / dist;
                            float correction = (minDist - dist);
                            if (w1 > 0.0f) positions[i] += n * (correction * (w1 / wSum));
                            if (w2 > 0.0f) positions[j] -= n * (correction * (w2 / wSum));
                        }
                    }
                }
            }
        }
    }

    // Advances the simulation by dt seconds using `substeps` XPBD
    // substeps, each with `iterationsPerSubstep` Gauss-Seidel constraint
    // iterations. Real integration: this function actually moves
    // `positions` and must be called from the render loop for the
    // simulation to run at all.
    // Optional per-phase timing of step() (milliseconds, accumulated until reset). Off by default; when off the only
    // cost is a branch per phase. Instrumentation only: it does not change the order or content of any computation.
    struct StepProfile {
        double predict = 0, distance = 0, bending = 0, sewing = 0, selfCollision = 0, hook = 0, velocity = 0, diagnostics = 0;
        int steps = 0;
        void reset() { *this = StepProfile{}; }
    };
    bool profileEnabled = false;
    StepProfile profile;

private:
    std::unordered_set<uint64_t> adjacencyLookup_;
    const std::unordered_set<uint64_t>* adjacencyFast_ = nullptr;

public:

    void step(float dt) {
        if (positions.empty() || substeps <= 0) return;
        float h = dt / static_cast<float>(substeps);
        using Clock = std::chrono::steady_clock;
        auto mark = Clock::now();
        auto lap = [&](double& bucket) {
            if (!profileEnabled) return;
            const auto now = Clock::now();
            bucket += std::chrono::duration<double, std::milli>(now - mark).count();
            mark = now;
        };

        // Hash mirror of structurallyAdjacent for the self-collision inner loop (same membership, O(1) lookups instead
        // of std::set's O(log n) tree walk). Rebuilt once per step because callers may modify the set between steps.
        if (selfCollisionEnabled) {
            adjacencyLookup_.clear();
            adjacencyLookup_.reserve(structurallyAdjacent.size() * 2);
            adjacencyLookup_.insert(structurallyAdjacent.begin(), structurallyAdjacent.end());
            adjacencyFast_ = &adjacencyLookup_;
        }
        lap(profile.predict);

        for (int s = 0; s < substeps; ++s) {
            for (size_t i = 0; i < positions.size(); ++i) {
                if (invMass[i] <= 0.0f) { prevPositions[i] = positions[i]; continue; }
                prevPositions[i] = positions[i];
                velocities[i] += gravity * h;
                positions[i] += velocities[i] * h;
            }

            for (auto& c : distanceConstraints) c.lambda = 0.0f;
            for (auto& c : bendingConstraints) c.lambda = 0.0f;
            for (auto& c : sewingConstraints) c.lambda = 0.0f;
            for (auto& c : attachmentConstraints) c.lambda = 0.0f;
            if (contactDetectHook) contactDetectHook(s, substeps);
            lap(profile.predict);

            for (int iter = 0; iter < iterationsPerSubstep; ++iter) {
                if (contactSolveFirst && contactSolveHook) contactSolveHook();
                for (auto& c : distanceConstraints)
                    XPBDConstraintSolver::solveDistance(c, positions, invMass, h,
                                                        &warpTensileCurve, &weftTensileCurve);
                lap(profile.distance);
                if (analyticBendingGradient) {
                    for (auto& c : bendingConstraints)
                        XPBDConstraintSolver::solveBendingAnalytic(c, positions, invMass, h);
                } else {
                    for (auto& c : bendingConstraints)
                        XPBDConstraintSolver::solveBending(c, positions, invMass, h);
                }
                lap(profile.bending);
                for (auto& c : sewingConstraints)
                    XPBDConstraintSolver::solveSewing(c, positions, invMass, h);
                for (auto& c : attachmentConstraints)
                    XPBDConstraintSolver::solveAttachment(c, positions, invMass, h);
                for (const auto& c : tethers)
                    XPBDConstraintSolver::solveTether(c, positions, invMass);
                if (!contactSolveFirst && contactSolveHook) contactSolveHook();
                lap(profile.sewing);
            }

            resolveSelfCollisions();
            lap(profile.selfCollision);

            // External collision / attachment projection inside the substep, so the velocity update below sees
            // the corrected positions. Unset by default: existing callers keep the previous behaviour exactly.
            if (substepHook) substepHook(s, substeps);
            lap(profile.hook);

            for (size_t i = 0; i < positions.size(); ++i) {
                if (invMass[i] <= 0.0f) continue;
                velocities[i] = (positions[i] - prevPositions[i]) / h;
            }
            lap(profile.velocity);
        }

        adjacencyFast_ = nullptr;
        diagnostics.stepsExecuted++;
        updateDiagnostics();
        lap(profile.diagnostics);
        if (profileEnabled) profile.steps++;
    }

    void updateDiagnostics() {
        diagnostics.particleCount = static_cast<int>(positions.size());
        diagnostics.distanceConstraintCount = static_cast<int>(distanceConstraints.size());
        diagnostics.bendingConstraintCount = static_cast<int>(bendingConstraints.size());

        float sumErr = 0.0f, maxErr = 0.0f;
        for (const auto& c : distanceConstraints) {
            float dist = glm::length(positions[c.p1] - positions[c.p2]);
            float err = std::fabs(dist - c.restLength);
            sumErr += err;
            maxErr = std::max(maxErr, err);
        }
        diagnostics.meanDistanceConstraintError =
            distanceConstraints.empty() ? 0.0f : sumErr / distanceConstraints.size();
        diagnostics.maxDistanceConstraintError = maxErr;
        diagnostics.converged = diagnostics.maxDistanceConstraintError < 1e-3f;
    }
};

} // namespace clo3d
