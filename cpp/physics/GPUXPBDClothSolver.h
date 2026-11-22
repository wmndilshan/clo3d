#pragma once
// Real GPU XPBD cloth solver (Phase 27 Wave 6). Uploads real mesh
// topology to GPU SSBOs and drives the real compute-shader pipeline in
// cpp/shaders/cloth/*.comp via ComputeShaderProgram. This class does
// NOT call into XPBDClothSolver internally for any per-frame math — the
// GPU buffers are the sole source of truth for positions/velocities
// while GPU stepping is active; readback() is the only path CPU-side
// vectors are updated from GPU state, and it is a real
// glGetBufferSubData call, not a copy of a CPU-computed result.
//
// Constraint-solving strategy: Jacobi-style parallel-safe accumulation
// (see xpbd_distance.comp / xpbd_bending.comp for the fixed-point atomic
// rationale) rather than the CPU's sequential Gauss-Seidel with
// per-constraint persistent lambda accumulation. This is a genuine
// algorithmic difference (not just float reordering), and is the reason
// CPU/GPU parity testing (test_gpu_cpu_parity.cpp) must use an explicit
// numerical tolerance rather than bit-exact equality.
#include "../geometry/Mesh.h"
#include "../rendering/ComputeShaderProgram.h"
#include "XPBDClothSolver.h"
#include "XPBDConstraints.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <glad/glad.h>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace clo3d {

class GPUXPBDClothSolver {
public:
  struct Diagnostics {
    int particleCount = 0;
    int distanceConstraintCount = 0;
    int bendingConstraintCount = 0;
    int stepsExecuted = 0;
    // Real counter: incremented once per actual glDispatchCompute()
    // call. Used by tests to prove the GPU pipeline actually
    // executed, not merely that isGPUAvailable() returned true.
    uint64_t computeDispatchCount = 0;
    // Real counter, read back from the GPU's atomic collision
    // counter SSBO after each step — proves body-collision shader
    // actually corrected penetrating particles, not just ran.
    uint32_t lastStepCollisionCount = 0;
    float meanDistanceConstraintError = 0.0f;
    float maxDistanceConstraintError = 0.0f;
    bool converged = false;
    uint64_t warmStartReuses = 0;
    uint64_t warmStartResets = 0;
    std::string gpuDeviceName;
    std::string gpuComputeVersion;
  };

  Vec3 gravity{0.0f, -9.81f, 0.0f};
  int substeps = 4;
  int iterationsPerSubstep = 6;

  // Body collision (bounded subset: single sphere proxy — see
  // xpbd_body_collision.comp for the documented limitation).
  bool bodyCollisionEnabled = false;
  Vec3 bodySphereCenter{0.0f, 0.0f, 0.0f};
  float bodySphereRadius = 0.0f;
  float clothOffset = 0.005f;

  // Self-collision is explicitly NOT implemented on GPU this wave
  // (see xpbd_body_collision.comp header comment). Sewing constraints
  // are also not GPU-dispatched this wave — both remain documented
  // Jacobi weighting and relaxation configuration:
  // weightingMode: 0 = Direct sum (valence-independent, exact for single
  // constraints). Plain Jacobi:
  //                    diverges on typical cloth meshes at omega = 1 (Phase 6
  //                    measurement).
  //                1 = Valence averaged (divided by active constraint count).
  //                LEGACY: stable, but the
  //                    multiplier receives the full delta-lambda while each
  //                    vertex applies only 1/n_i of the correction, so it
  //                    converges to a static state ~n_eff times too soft
  //                    (tensile Keff/K ~0.06 vs 1.0 on the CPU) independent of
  //                    iteration count. Kept unchanged for diagnostics/backward
  //                    compatibility only.
  //                2 = Consistent valence-relaxed Jacobi (DEFAULT):
  //                per-constraint relaxation r_j =
  //                    1/max valence of its free vertices applied to BOTH the
  //                    multiplier and the position correction, preserving x -
  //                    x~ = M^-1 J^T lambda. Converges toward the Gauss-Seidel
  //                    static solution as iterations increase; needs many more
  //                    iterations than the CPU on fine meshes. `relaxation` is
  //                    ignored in this mode.
  // See audit/phase6_gpu_fix/{stage1_math,decision_gate}.md.
  uint32_t weightingMode = 2;
  float relaxation = 1.0f;

  void setJacobiWeighting(uint32_t mode, float relax = 1.0f) {
    weightingMode = mode;
    relaxation = relax;
  }

  // Opt-in GPU multiplier warm-starting (disabled by default: 0.0f preserves
  // verified CPU/GPU parity and spatial convergence baselines):
  // When in (0, 1], carries scaled multipliers across substeps/steps using
  // (h / prevH)^2 rescaling when constraints, curves, and invMass are
  // unchanged.
  float warmStartFactor = 0.0f;

  void resetWarmStart() {
    if (m_warmPrevH > 0.0f)
      ++diagnostics.warmStartResets;
    m_warmPrevH = 0.0f;
    m_warmDistCount = 0;
    m_warmBendCount = 0;
    m_warmStateHash = 0;
    resetMultipliers();
  }

  FabricTensileCurve warpTensileCurve;
  FabricTensileCurve weftTensileCurve;

  void setTensileCurves(const FabricTensileCurve &warp,
                        const FabricTensileCurve &weft) {
    warpTensileCurve = warp;
    weftTensileCurve = weft;
    if (m_initialized)
      resetWarmStart();
  }

  Diagnostics diagnostics;

  // CPU-side mirrors, kept in sync with GPU state only via readback().
  // These are what parity tests and the renderer read.
  std::vector<Vec3> positions;
  std::vector<Vec3> prevPositions;
  std::vector<Vec3> velocities;
  std::vector<Vec3> normals;
  std::vector<float> invMass;
  std::vector<XPBDDistanceConstraintData> distanceConstraints;
  std::vector<XPBDBendingConstraintData> bendingConstraints;

  ~GPUXPBDClothSolver() { destroyGPUResources(); }

  void bindBuffers() const {
    if (!m_initialized)
      return;
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_ssboPositions);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_ssboPrevPositions);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, m_ssboVelocities);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, m_ssboInvMass);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, m_ssboDistanceConstraints);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, m_ssboCorrectionAccum);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, m_ssboCorrectionCount);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 7, m_ssboBendingConstraints);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 8, m_ssboCollisionCount);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 9, m_ssboTriangles);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 10, m_ssboNormals);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 11, m_ssboNormalAccum);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 12, m_ssboDistanceLambdas);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 13, m_ssboBendingLambdas);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 14, m_ssboValence);
  }

  // Builds the same topology as XPBDClothSolver::initFromMesh (unique
  // edges -> distance constraints, shared-edge triangle pairs ->
  // bending constraints), then uploads it to real GPU SSBOs and
  // compiles the real shader pipeline. Requires an active OpenGL 4.3
  // compute-capable context to already exist (this class does not
  // create one). Returns false with a populated diagnostics on ANY
  // failure (context unavailable, shader compile/link error) — never
  // reports GPU-active when it isn't.
  bool init(const GarmentMesh &mesh, const std::string &shaderDir,
            float distanceCompliance = 1e-7f, float bendingCompliance = 1e-6f,
            float particleMassKg = 0.01f) {
    m_lastError.clear();
    destroyGPUResources();

    if (!GLAD_GL_compute_shader_available) {
      m_lastError =
          "GPUXPBDClothSolver::init: no compute-capable GL context active";
      return false;
    }

    buildTopology(mesh, distanceCompliance, bendingCompliance, particleMassKg);

    if (!compileShaders(shaderDir)) {
      return false;
    }
    if (!allocateBuffers())
      return false;
    uploadTopology();
    bindBuffers();

    const char *renderer =
        reinterpret_cast<const char *>(glGetString(GL_RENDERER));
    const char *version =
        reinterpret_cast<const char *>(glGetString(GL_VERSION));
    diagnostics.gpuDeviceName = renderer ? renderer : "<unknown>";
    diagnostics.gpuComputeVersion = version ? version : "<unknown>";
    diagnostics.particleCount = static_cast<int>(positions.size());
    diagnostics.distanceConstraintCount =
        static_cast<int>(distanceConstraints.size());
    diagnostics.bendingConstraintCount =
        static_cast<int>(bendingConstraints.size());

    m_initialized = true;
    return true;
  }

  // Initialize GPU solver with directional orthotropic physical properties
  bool initFromOrthotropicPhysicalProperties(
      const GarmentMesh &mesh,
      const XPBDClothSolver::OrthotropicMaterialInput &mat,
      const Vec2 &warpDirUV = Vec2(1.0f, 0.0f),
      const std::string &shaderDir = "cpp/shaders/cloth") {
    m_lastError.clear();
    destroyGPUResources();

    if (!GLAD_GL_compute_shader_available) {
      m_lastError =
          "GPUXPBDClothSolver::init: no compute-capable GL context active";
      return false;
    }

    warpTensileCurve = mat.warpCurve;
    weftTensileCurve = mat.weftCurve;
    buildOrthotropicTopology(mesh, mat, warpDirUV);

    if (!compileShaders(shaderDir)) {
      return false;
    }
    if (!allocateBuffers())
      return false;
    uploadTopology();
    bindBuffers();

    const char *renderer =
        reinterpret_cast<const char *>(glGetString(GL_RENDERER));
    const char *version =
        reinterpret_cast<const char *>(glGetString(GL_VERSION));
    diagnostics.gpuDeviceName = renderer ? renderer : "<unknown>";
    diagnostics.gpuComputeVersion = version ? version : "<unknown>";
    diagnostics.particleCount = static_cast<int>(positions.size());
    diagnostics.distanceConstraintCount =
        static_cast<int>(distanceConstraints.size());
    diagnostics.bendingConstraintCount =
        static_cast<int>(bendingConstraints.size());

    m_initialized = true;
    return true;
  }

  bool isGPUAvailable() const { return m_initialized; }
  const std::string &lastError() const { return m_lastError; }

  void pin(uint32_t particleIndex) {
    if (particleIndex >= invMass.size())
      return;
    const bool changed = (invMass[particleIndex] != 0.0f);
    invMass[particleIndex] = 0.0f;
    if (m_initialized) {
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboInvMass);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, particleIndex * sizeof(float),
                      sizeof(float), &invMass[particleIndex]);
      if (changed || warmStartFactor <= 0.0f)
        resetWarmStart();
    }
  }

  void setParticlePosition(uint32_t index, const Vec3 &pos) {
    if (index >= positions.size())
      return;
    positions[index] = pos;
    prevPositions[index] = pos;
    if (m_initialized) {
      Vec4 p4(pos, 1.0f);
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPositions);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, index * sizeof(Vec4),
                      sizeof(Vec4), &p4);
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPrevPositions);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, index * sizeof(Vec4),
                      sizeof(Vec4), &p4);
      if (warmStartFactor <= 0.0f) {
        resetMultipliers();
      }
    }
  }

  // Resets particle velocities to zero on both CPU mirror and GPU SSBO (useful
  // for quasi-static coupon tests).
  void clearVelocities() {
    std::fill(velocities.begin(), velocities.end(), Vec3(0.0f));
    prevPositions = positions;
    if (m_initialized && !velocities.empty()) {
      std::vector<Vec4> zeroV(velocities.size(), Vec4(0.0f));
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboVelocities);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, zeroV.size() * sizeof(Vec4),
                      zeroV.data());
    }
  }

  // GPU-side Zero-Copy SSBO Getters & PCIe Telemetry
  GLuint getPositionSSBO() const { return m_ssboPositions; }
  GLuint getNormalSSBO() const { return m_ssboNormals; }
  GLuint getTriangleSSBO() const { return m_ssboTriangles; }
  size_t getTriangleCount() const { return m_triangles.size(); }
  uint64_t getReadbackBytesThisFrame() const {
    return m_readbackBytesThisFrame;
  }

  void setBodyCollisionSphere(const Vec3 &center, float radius) {
    bodyCollisionEnabled = true;
    bodySphereCenter = center;
    bodySphereRadius = radius;
  }

  void computeNormalsGPU() {
    if (!m_initialized || positions.empty() || m_triangles.empty())
      return;
    bindBuffers();
    uint32_t particleCount = static_cast<uint32_t>(positions.size());
    uint32_t triangleCount = static_cast<uint32_t>(m_triangles.size());

    m_normalsShader.use();
    m_normalsShader.setUniformUint("uParticleCount", particleCount);
    m_normalsShader.setUniformUint("uTriangleCount", triangleCount);

    // Pass 0: Clear accumulator
    m_normalsShader.setUniformUint("uPass", 0);
    m_normalsShader.dispatch(particleCount);
    diagnostics.computeDispatchCount++;

    // Pass 1: Accumulate face normals
    m_normalsShader.setUniformUint("uPass", 1);
    m_normalsShader.dispatch(triangleCount);
    diagnostics.computeDispatchCount++;

    // Pass 2: Normalize
    m_normalsShader.setUniformUint("uPass", 2);
    m_normalsShader.dispatch(particleCount);
    diagnostics.computeDispatchCount++;

    // GL_SHADER_STORAGE_BARRIER_BIT alone only covers subsequent SHADER
    // reads of m_ssboNormals; callers of this function (readback(), or
    // a direct glGetBufferSubData as in test_gpu_zero_copy.cpp) need
    // GL_BUFFER_UPDATE_BARRIER_BIT for a correct CPU-side read (this
    // project's generated glad.h does not expose that specific token,
    // so GL_ALL_BARRIER_BITS is used as the safe, spec-correct superset
    // on this non-hot-path diagnostic/readback call).
    glMemoryBarrier(GL_ALL_BARRIER_BITS);
  }

  void step(float dt) {
    if (!m_initialized || positions.empty() || substeps <= 0)
      return;
    bindBuffers();
    m_readbackBytesThisFrame =
        0; // ZERO readback bytes during normal GPU simulation step
    float h = dt / static_cast<float>(substeps);
    unsigned int particleCount = static_cast<unsigned int>(positions.size());

    uint32_t zero = 0;
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboCollisionCount);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, sizeof(uint32_t), &zero);

    const float clampWarm = std::clamp(warmStartFactor, 0.0f, 1.0f);
    const bool warmRequested = (clampWarm > 0.0f && h > 1e-8f);
    const uint64_t stateHash =
        warmRequested ? computeWarmStartStateHash() : 0ULL;

    for (int s = 0; s < substeps; ++s) {
      float warmScale = 1.0f;
      bool warmValid = false;
      if (warmRequested && m_warmPrevH > 1e-8f &&
          m_warmDistCount == distanceConstraints.size() &&
          m_warmBendCount == bendingConstraints.size() &&
          m_warmStateHash == stateHash) {
        const float hRatio = h / m_warmPrevH;
        const float sc = clampWarm * hRatio * hRatio;
        if (std::isfinite(sc) && sc > 0.0f && sc <= 25.0f) {
          warmScale = sc;
          warmValid = true;
        }
      }
      // Multipliers persist across solver iterations within each substep,
      // and reset to zero at the start of each substep unless opt-in
      // warm-starting is active and validated.
      if (!warmValid) {
        if (m_warmPrevH > 0.0f)
          ++diagnostics.warmStartResets;
        resetMultipliers();
      } else {
        ++diagnostics.warmStartReuses;
      }
      if (warmRequested) {
        m_warmPrevH = h;
        m_warmDistCount = distanceConstraints.size();
        m_warmBendCount = bendingConstraints.size();
        m_warmStateHash = stateHash;
      } else {
        m_warmPrevH = 0.0f;
      }

      m_predictShader.use();
      m_predictShader.setUniformFloat("uSubstepDt", h);
      m_predictShader.setUniformVec3("uGravity", gravity.x, gravity.y,
                                     gravity.z);
      m_predictShader.setUniformUint("uParticleCount", particleCount);
      m_predictShader.dispatch(particleCount);
      diagnostics.computeDispatchCount++;

      glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

      for (int iter = 0; iter < iterationsPerSubstep; ++iter) {
        const float iterLambdaScale =
            (iter == 0 && warmValid) ? warmScale : 1.0f;
        if (!distanceConstraints.empty()) {
          m_distanceShader.use();
          m_distanceShader.setUniformFloat("uSubstepDt", h);
          m_distanceShader.setUniformUint(
              "uConstraintCount",
              static_cast<unsigned int>(distanceConstraints.size()));
          m_distanceShader.setUniformUint("uWeightingMode", weightingMode);
          m_distanceShader.setUniformFloat("uLambdaScale", iterLambdaScale);

          int warpKnotCount = static_cast<int>(
              std::min<size_t>(warpTensileCurve.knots.size(), 8));
          m_distanceShader.setUniformInt("uWarpKnotCount", warpKnotCount);
          m_distanceShader.setUniformFloat(
              "uWarpFallbackK", warpTensileCurve.fallbackLinearStiffness_N_m);
          if (warpKnotCount > 0) {
            float warpKnotsFlat[16] = {0.0f};
            for (int k = 0; k < warpKnotCount; ++k) {
              warpKnotsFlat[k * 2 + 0] = warpTensileCurve.knots[k].strain;
              warpKnotsFlat[k * 2 + 1] = warpTensileCurve.knots[k].tension_N_m;
            }
            m_distanceShader.setUniformVec2Array("uWarpKnots", warpKnotsFlat,
                                                 warpKnotCount);
          }

          int weftKnotCount = static_cast<int>(
              std::min<size_t>(weftTensileCurve.knots.size(), 8));
          m_distanceShader.setUniformInt("uWeftKnotCount", weftKnotCount);
          m_distanceShader.setUniformFloat(
              "uWeftFallbackK", weftTensileCurve.fallbackLinearStiffness_N_m);
          if (weftKnotCount > 0) {
            float weftKnotsFlat[16] = {0.0f};
            for (int k = 0; k < weftKnotCount; ++k) {
              weftKnotsFlat[k * 2 + 0] = weftTensileCurve.knots[k].strain;
              weftKnotsFlat[k * 2 + 1] = weftTensileCurve.knots[k].tension_N_m;
            }
            m_distanceShader.setUniformVec2Array("uWeftKnots", weftKnotsFlat,
                                                 weftKnotCount);
          }

          m_distanceShader.dispatch(
              static_cast<unsigned int>(distanceConstraints.size()));
          diagnostics.computeDispatchCount++;
        }
        if (!bendingConstraints.empty()) {
          m_bendingShader.use();
          m_bendingShader.setUniformFloat("uSubstepDt", h);
          m_bendingShader.setUniformUint(
              "uBendingConstraintCount",
              static_cast<unsigned int>(bendingConstraints.size()));
          m_bendingShader.setUniformUint("uWeightingMode", weightingMode);
          m_bendingShader.setUniformFloat("uLambdaScale", iterLambdaScale);
          m_bendingShader.dispatch(
              static_cast<unsigned int>(bendingConstraints.size()));
          diagnostics.computeDispatchCount++;
        }
        if (bodyCollisionEnabled) {
          m_bodyCollisionShader.use();
          m_bodyCollisionShader.setUniformVec3(
              "uBodySphereCenter", bodySphereCenter.x, bodySphereCenter.y,
              bodySphereCenter.z);
          m_bodyCollisionShader.setUniformFloat("uBodySphereRadius",
                                                bodySphereRadius);
          m_bodyCollisionShader.setUniformFloat("uClothOffset", clothOffset);
          m_bodyCollisionShader.setUniformUint("uParticleCount", particleCount);
          m_bodyCollisionShader.dispatch(particleCount);
          diagnostics.computeDispatchCount++;
        }

        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

        m_applyCorrectionsShader.use();
        m_applyCorrectionsShader.setUniformUint("uParticleCount",
                                                particleCount);
        m_applyCorrectionsShader.setUniformFloat("uRelaxation", relaxation);
        m_applyCorrectionsShader.setUniformUint("uWeightingMode",
                                                weightingMode);
        m_applyCorrectionsShader.dispatch(particleCount);
        diagnostics.computeDispatchCount++;

        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
      }

      m_integrateShader.use();
      m_integrateShader.setUniformFloat("uSubstepDt", h);
      m_integrateShader.setUniformUint("uParticleCount", particleCount);
      m_integrateShader.dispatch(particleCount);
      diagnostics.computeDispatchCount++;

      glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    }

    // GL_SHADER_STORAGE_BARRIER_BIT (issued after each dispatch above)
    // only guarantees visibility for SUBSEQUENT SHADER accesses through
    // an SSBO binding - per the GL 4.3 spec it does NOT guarantee
    // visibility for a direct CPU-side glGetBufferSubData read of data a
    // shader just wrote. That requires GL_BUFFER_UPDATE_BARRIER_BIT.
    // Root cause of an intermittent (driver-dependent) stale-readback
    // bug found via test_gpu_zero_copy - some drivers happen to
    // synchronize conservatively and never showed it; others do not.
    glMemoryBarrier(GL_ALL_BARRIER_BITS);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboCollisionCount);
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, sizeof(uint32_t),
                       &diagnostics.lastStepCollisionCount);

    diagnostics.stepsExecuted++;
  }

  // Real glGetBufferSubData readback of positions/velocities from GPU
  // into the CPU-side mirror vectors (Diagnostic / Inspection / Export path
  // only).
  void readback() {
    if (!m_initialized)
      return;
    // See computeNormalsGPU()/step() for why GL_BUFFER_UPDATE_BARRIER_BIT
    // (not just GL_SHADER_STORAGE_BARRIER_BIT) is required before a
    // CPU-side glGetBufferSubData read of shader-written data.
    glMemoryBarrier(GL_ALL_BARRIER_BITS);
    m_readbackBytesThisFrame =
        positions.size() * sizeof(Vec4) + velocities.size() * sizeof(Vec4);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPositions);
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                       positions.size() * sizeof(Vec4),
                       m_positionsStaging.data());
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboVelocities);
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                       velocities.size() * sizeof(Vec4),
                       m_velocitiesStaging.data());

    for (size_t i = 0; i < positions.size(); ++i) {
      positions[i] = Vec3(m_positionsStaging[i]);
      velocities[i] = Vec3(m_velocitiesStaging[i]);
    }

    if (m_ssboNormals != 0) {
      std::vector<Vec4> normStaging(positions.size());
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboNormals);
      glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                         positions.size() * sizeof(Vec4), normStaging.data());
      normals.resize(positions.size());
      for (size_t i = 0; i < positions.size(); ++i) {
        normals[i] = Vec3(normStaging[i]);
      }
    }

    float sumErr = 0.0f, maxErr = 0.0f;
    for (const auto &c : distanceConstraints) {
      float dist = glm::length(positions[c.p1] - positions[c.p2]);
      float err = std::fabs(dist - c.restLength);
      sumErr += err;
      maxErr = std::max(maxErr, err);
    }
    diagnostics.meanDistanceConstraintError =
        distanceConstraints.empty() ? 0.0f
                                    : sumErr / distanceConstraints.size();
    diagnostics.maxDistanceConstraintError = maxErr;
    diagnostics.converged = diagnostics.maxDistanceConstraintError < 1e-3f;
  }

  void readbackLambdas(std::vector<float> &distLambdas,
                       std::vector<float> &bendLambdas) {
    if (!m_initialized)
      return;
    glMemoryBarrier(GL_ALL_BARRIER_BITS);
    if (!distanceConstraints.empty() && m_ssboDistanceLambdas != 0) {
      distLambdas.resize(distanceConstraints.size());
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboDistanceLambdas);
      glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                         distanceConstraints.size() * sizeof(float),
                         distLambdas.data());
    } else {
      distLambdas.clear();
    }
    if (!bendingConstraints.empty() && m_ssboBendingLambdas != 0) {
      bendLambdas.resize(bendingConstraints.size());
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboBendingLambdas);
      glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                         bendingConstraints.size() * sizeof(float),
                         bendLambdas.data());
    } else {
      bendLambdas.clear();
    }
  }

  void resetMultipliers() {
    if (!m_initialized)
      return;
    if (!distanceConstraints.empty() && m_ssboDistanceLambdas != 0) {
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboDistanceLambdas);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                      distanceConstraints.size() * sizeof(float),
                      m_zeroDistanceLambdas.data());
    }
    if (!bendingConstraints.empty() && m_ssboBendingLambdas != 0) {
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboBendingLambdas);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                      bendingConstraints.size() * sizeof(float),
                      m_zeroBendingLambdas.data());
    }
  }

  void destroyGPUResources() {
    GLuint buffers[] = {m_ssboPositions,
                        m_ssboPrevPositions,
                        m_ssboVelocities,
                        m_ssboInvMass,
                        m_ssboDistanceConstraints,
                        m_ssboCorrectionAccum,
                        m_ssboCorrectionCount,
                        m_ssboBendingConstraints,
                        m_ssboCollisionCount,
                        m_ssboTriangles,
                        m_ssboNormals,
                        m_ssboNormalAccum,
                        m_ssboDistanceLambdas,
                        m_ssboBendingLambdas,
                        m_ssboValence};
    for (GLuint b : buffers) {
      if (b != 0)
        glDeleteBuffers(1, &b);
    }
    m_ssboPositions = m_ssboPrevPositions = m_ssboVelocities = m_ssboInvMass =
        0;
    m_ssboDistanceConstraints = m_ssboCorrectionAccum = m_ssboCorrectionCount =
        0;
    m_ssboBendingConstraints = m_ssboCollisionCount = m_ssboTriangles = 0;
    m_ssboNormals = m_ssboNormalAccum = 0;
    m_ssboDistanceLambdas = m_ssboBendingLambdas = 0;
    m_ssboValence = 0;

    m_predictShader.destroy();
    m_distanceShader.destroy();
    m_applyCorrectionsShader.destroy();
    m_integrateShader.destroy();
    m_bendingShader.destroy();
    m_bodyCollisionShader.destroy();
    m_normalsShader.destroy();

    m_initialized = false;
  }

  // Explicit runtime validation: reads back GPUDistanceConstraint[index] from
  // the GL_SHADER_STORAGE_BUFFER and verifies all 48 bytes match CPU upload.
  bool verifyUploadedDistanceConstraintLayout(size_t index = 0) const {
    if (!m_initialized || m_ssboDistanceConstraints == 0 ||
        index >= distanceConstraints.size()) {
      return false;
    }
    glMemoryBarrier(GL_ALL_BARRIER_BITS);
    GPUDistanceConstraint gpuC{};
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboDistanceConstraints);
    glGetBufferSubData(
        GL_SHADER_STORAGE_BUFFER,
        static_cast<GLintptr>(index * sizeof(GPUDistanceConstraint)),
        sizeof(GPUDistanceConstraint), &gpuC);
    const auto &c = distanceConstraints[index];
    const uint32_t expectedType =
        (c.orientation == ConstraintOrientation::WARP)
            ? 0u
            : ((c.orientation == ConstraintOrientation::WEFT) ? 1u : 2u);
    return gpuC.p1 == c.p1 && gpuC.p2 == c.p2 &&
           gpuC.restLength == c.restLength && gpuC.compliance == c.compliance &&
           gpuC.constraintType == expectedType &&
           gpuC.tributaryArea == c.tributaryArea && gpuC.cosWarp == c.cosWarp &&
           gpuC.sinWarp == c.sinWarp && gpuC.linearWarpK == c.linearWarpK &&
           gpuC.linearWeftK == c.linearWeftK &&
           gpuC.linearShearK == c.linearShearK &&
           gpuC.allowNonlinearCurve == (c.allowNonlinearCurve ? 1u : 0u);
  }

private:
  struct GPUTriangle {
    uint32_t i0, i1, i2, pad;
  };

  void buildTopology(const GarmentMesh &mesh, float distanceCompliance,
                     float bendingCompliance, float particleMassKg) {
    positions = mesh.vertices;
    prevPositions = mesh.vertices;
    velocities.assign(mesh.vertices.size(), Vec3(0.0f));
    invMass.assign(mesh.vertices.size(),
                   particleMassKg > 0.0f ? 1.0f / particleMassKg : 0.0f);
    distanceConstraints.clear();
    bendingConstraints.clear();
    m_triangles.clear();

    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      m_triangles.push_back(
          {mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2], 0});
    }

    struct EdgeKey {
      uint32_t a, b;
      bool operator<(const EdgeKey &o) const {
        return a != o.a ? a < o.a : b < o.b;
      }
    };
    struct EdgeInfo {
      std::vector<uint32_t> oppositeVerts;
    };
    std::map<EdgeKey, EdgeInfo> edgeMap;

    auto addEdge = [&](uint32_t v0, uint32_t v1, uint32_t opposite) {
      EdgeKey key{std::min(v0, v1), std::max(v0, v1)};
      edgeMap[key].oppositeVerts.push_back(opposite);
    };

    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      uint32_t i0 = mesh.indices[i], i1 = mesh.indices[i + 1],
               i2 = mesh.indices[i + 2];
      addEdge(i0, i1, i2);
      addEdge(i1, i2, i0);
      addEdge(i2, i0, i1);
    }

    for (const auto &[key, info] : edgeMap) {
      float restLength =
          glm::length(mesh.vertices[key.a] - mesh.vertices[key.b]);
      if (restLength < 1e-9f)
        continue;
      distanceConstraints.push_back({key.a, key.b, restLength,
                                     distanceCompliance, 0.0f,
                                     ConstraintOrientation::SHEAR, 0.0f});
      if (info.oppositeVerts.size() == 2) {
        Vec3 e = mesh.vertices[key.b] - mesh.vertices[key.a];
        float eLen = glm::length(e);
        Vec3 n1 = glm::cross(e, mesh.vertices[info.oppositeVerts[0]] -
                                    mesh.vertices[key.a]);
        Vec3 n2 = glm::cross(
            mesh.vertices[info.oppositeVerts[1]] - mesh.vertices[key.a], e);
        float alt1 = glm::length(n1) / (eLen + 1e-9f);
        float alt2 = glm::length(n2) / (eLen + 1e-9f);
        if (alt1 >= 0.002f && alt2 >= 0.002f) {
          float restAngle = XPBDConstraintSolver::dihedralAngle(
              mesh.vertices[key.a], mesh.vertices[key.b],
              mesh.vertices[info.oppositeVerts[0]],
              mesh.vertices[info.oppositeVerts[1]]);
          bendingConstraints.push_back({key.a, key.b, info.oppositeVerts[0],
                                        info.oppositeVerts[1], restAngle,
                                        bendingCompliance, 0.0f});
        }
      }
    }
  }

  void
  buildOrthotropicTopology(const GarmentMesh &mesh,
                           const XPBDClothSolver::OrthotropicMaterialInput &mat,
                           const Vec2 &warpDirUV) {
    positions = mesh.vertices;
    prevPositions = mesh.vertices;
    velocities.assign(mesh.vertices.size(), Vec3(0.0f));
    distanceConstraints.clear();
    bendingConstraints.clear();
    m_triangles.clear();

    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      m_triangles.push_back(
          {mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2], 0});
    }

    Vec2 warpUnit = glm::length(warpDirUV) > 1e-6f ? glm::normalize(warpDirUV)
                                                   : Vec2(1.0f, 0.0f);
    Vec2 weftUnit = Vec2(-warpUnit.y, warpUnit.x);

    // 1. Barycentric lumped mass from triangle areas
    std::vector<float> vertexMass(mesh.vertices.size(), 0.0f);
    struct TriInfo {
      float area;
    };
    std::vector<TriInfo> triInfos;
    triInfos.reserve(mesh.indices.size() / 3);

    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      uint32_t i0 = mesh.indices[i], i1 = mesh.indices[i + 1],
               i2 = mesh.indices[i + 2];
      Vec3 v0 = mesh.vertices[i0], v1 = mesh.vertices[i1],
           v2 = mesh.vertices[i2];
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

    // 2. Topology mapping
    struct EdgeKey {
      uint32_t a, b;
      bool operator<(const EdgeKey &o) const {
        return a != o.a ? a < o.a : b < o.b;
      }
    };
    struct EdgeInfo {
      std::vector<uint32_t> oppositeVerts;
      std::vector<size_t> triIndices;
    };
    std::map<EdgeKey, EdgeInfo> edgeMap;

    auto addEdge = [&](uint32_t v0, uint32_t v1, uint32_t opposite,
                       size_t triIdx) {
      EdgeKey key{std::min(v0, v1), std::max(v0, v1)};
      edgeMap[key].oppositeVerts.push_back(opposite);
      edgeMap[key].triIndices.push_back(triIdx);
    };

    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      size_t triIdx = i / 3;
      uint32_t i0 = mesh.indices[i], i1 = mesh.indices[i + 1],
               i2 = mesh.indices[i + 2];
      addEdge(i0, i1, i2, triIdx);
      addEdge(i1, i2, i0, triIdx);
      addEdge(i2, i0, i1, triIdx);
    }

    bool hasUVs = (mesh.uvs.size() == mesh.vertices.size());

    for (const auto &[key, info] : edgeMap) {
      float restLength =
          glm::length(mesh.vertices[key.a] - mesh.vertices[key.b]);
      if (restLength < 1e-9f)
        continue;

      float tributaryArea = 0.0f;
      for (size_t t : info.triIndices) {
        tributaryArea += triInfos[t].area;
      }

      Vec2 edgeDirUV;
      if (hasUVs) {
        edgeDirUV = mesh.uvs[key.b] - mesh.uvs[key.a];
      }
      if (glm::length(edgeDirUV) < 1e-7f) {
        edgeDirUV = Vec2(mesh.vertices[key.b].x - mesh.vertices[key.a].x,
                         mesh.vertices[key.b].z - mesh.vertices[key.a].z);
      }
      if (glm::length(edgeDirUV) > 1e-7f) {
        edgeDirUV = glm::normalize(edgeDirUV);
      } else {
        edgeDirUV = warpUnit;
      }

      float cosWarp = std::fabs(glm::dot(edgeDirUV, warpUnit));
      float sinWarp = std::fabs(glm::dot(edgeDirUV, weftUnit));

      // See XPBDClothSolver::initFromOrthotropicPhysicalProperties and
      // blendOrthotropicStretchStiffness (XPBDConstraints.h) for why
      // this classification now only selects the nonlinear-curve
      // bucket / diagnostics, not the linear stiffness value itself -
      // this must stay byte-for-byte identical to the CPU path above
      // for CPU/GPU parity.
      ConstraintOrientation orient = ConstraintOrientation::SHEAR;
      if (cosWarp >= 0.92388f) {
        orient = ConstraintOrientation::WARP;
      } else if (sinWarp >= 0.92388f) {
        orient = ConstraintOrientation::WEFT;
      }

      float Kshear = (mat.shear_stiffness_N_m > 0.0f)
                         ? mat.shear_stiffness_N_m
                         : 0.5f * (mat.stretch_warp_N_m + mat.stretch_weft_N_m);
      float effectiveStretchK = blendOrthotropicStretchStiffness(
          cosWarp, sinWarp, mat.stretch_warp_N_m, mat.stretch_weft_N_m, Kshear);

      float distCompliance = 1e-7f;
      if (effectiveStretchK > 0.0f && tributaryArea > 1e-9f) {
        distCompliance =
            (restLength * restLength) / (effectiveStretchK * tributaryArea);
      }

      XPBDDistanceConstraintData dc;
      dc.p1 = key.a;
      dc.p2 = key.b;
      dc.restLength = restLength;
      dc.compliance = distCompliance;
      dc.lambda = 0.0f;
      dc.orientation = orient;
      dc.tributaryArea = tributaryArea;
      dc.allowNonlinearCurve = true;
      dc.cosWarp = cosWarp;
      dc.sinWarp = sinWarp;
      dc.linearWarpK = mat.stretch_warp_N_m;
      dc.linearWeftK = mat.stretch_weft_N_m;
      dc.linearShearK = Kshear;
      distanceConstraints.push_back(dc);

      if (info.oppositeVerts.size() == 2) {
        Vec3 e = mesh.vertices[key.b] - mesh.vertices[key.a];
        float eLen = glm::length(e);
        Vec3 n1 = glm::cross(e, mesh.vertices[info.oppositeVerts[0]] -
                                    mesh.vertices[key.a]);
        Vec3 n2 = glm::cross(
            mesh.vertices[info.oppositeVerts[1]] - mesh.vertices[key.a], e);
        float alt1 = glm::length(n1) / (eLen + 1e-9f);
        float alt2 = glm::length(n2) / (eLen + 1e-9f);

        if (alt1 >= 0.002f && alt2 >= 0.002f) {
          float restAngle = XPBDConstraintSolver::dihedralAngle(
              mesh.vertices[key.a], mesh.vertices[key.b],
              mesh.vertices[info.oppositeVerts[0]],
              mesh.vertices[info.oppositeVerts[1]]);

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
                                        info.oppositeVerts[1], restAngle,
                                        bendCompliance, 0.0f});
        }
      }
    }
  }

  bool compileShaders(const std::string &shaderDir) {
    auto load = [&](ComputeShaderProgram &prog, const std::string &file) {
      std::string path = shaderDir + "/" + file;
      if (!prog.loadFromFile(path)) {
        std::string altPath = shaderDir + "/cloth/" + file;
        if (!prog.loadFromFile(altPath)) {
          m_lastError = prog.lastError();
          return false;
        }
      }
      return true;
    };
    return load(m_predictShader, "xpbd_predict.comp") &&
           load(m_distanceShader, "xpbd_distance.comp") &&
           load(m_applyCorrectionsShader, "xpbd_apply_corrections.comp") &&
           load(m_integrateShader, "xpbd_integrate.comp") &&
           load(m_bendingShader, "xpbd_bending.comp") &&
           load(m_bodyCollisionShader, "xpbd_body_collision.comp") &&
           load(m_normalsShader, "xpbd_normals.comp");
  }

  bool allocateBuffers() {
    size_t n = positions.size();
    m_positionsStaging.assign(n, Vec4(0.0f));
    m_velocitiesStaging.assign(n, Vec4(0.0f));

    auto makeBuffer = [](GLuint &id, size_t byteSize, GLuint bindingIndex) {
      glGenBuffers(1, &id);
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, id);
      glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(byteSize),
                   nullptr, GL_DYNAMIC_DRAW);
      glBindBufferBase(GL_SHADER_STORAGE_BUFFER, bindingIndex, id);
    };

    makeBuffer(m_ssboPositions, n * sizeof(Vec4), 0);
    makeBuffer(m_ssboPrevPositions, n * sizeof(Vec4), 1);
    makeBuffer(m_ssboVelocities, n * sizeof(Vec4), 2);
    makeBuffer(m_ssboInvMass, n * sizeof(float), 3);
    makeBuffer(m_ssboDistanceConstraints,
               std::max<size_t>(distanceConstraints.size(), 1) *
                   sizeof(GPUDistanceConstraint),
               4);
    makeBuffer(m_ssboCorrectionAccum, n * 3 * sizeof(int32_t), 5);
    makeBuffer(m_ssboCorrectionCount, n * sizeof(uint32_t), 6);
    makeBuffer(m_ssboBendingConstraints,
               std::max<size_t>(bendingConstraints.size(), 1) *
                   sizeof(GPUBendingConstraint),
               7);
    makeBuffer(m_ssboCollisionCount, sizeof(uint32_t), 8);
    makeBuffer(m_ssboTriangles,
               std::max<size_t>(m_triangles.size(), 1) * sizeof(GPUTriangle),
               9);
    makeBuffer(m_ssboNormals, n * sizeof(Vec4), 10);
    makeBuffer(m_ssboNormalAccum, n * 3 * sizeof(int32_t), 11);
    makeBuffer(m_ssboDistanceLambdas,
               std::max<size_t>(distanceConstraints.size(), 1) * sizeof(float),
               12);
    makeBuffer(m_ssboBendingLambdas,
               std::max<size_t>(bendingConstraints.size(), 1) * sizeof(float),
               13);
    makeBuffer(m_ssboValence, std::max<size_t>(n, 1) * sizeof(uint32_t), 14);
    m_zeroDistanceLambdas.assign(
        std::max<size_t>(distanceConstraints.size(), 1), 0.0f);
    m_zeroBendingLambdas.assign(std::max<size_t>(bendingConstraints.size(), 1),
                                0.0f);

    return m_ssboPositions != 0 && m_ssboPrevPositions != 0 &&
           m_ssboVelocities != 0 && m_ssboInvMass != 0 &&
           m_ssboDistanceConstraints != 0 && m_ssboCorrectionAccum != 0 &&
           m_ssboCorrectionCount != 0 && m_ssboBendingConstraints != 0 &&
           m_ssboCollisionCount != 0 && m_ssboTriangles != 0 &&
           m_ssboNormals != 0 && m_ssboNormalAccum != 0 &&
           m_ssboDistanceLambdas != 0 && m_ssboBendingLambdas != 0 &&
           m_ssboValence != 0;
  }

  void uploadTopology() {
    size_t n = positions.size();
    std::vector<Vec4> posUpload(n), velUpload(n, Vec4(0.0f));
    for (size_t i = 0; i < n; ++i)
      posUpload[i] = Vec4(positions[i], 0.0f);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPositions);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(Vec4),
                    posUpload.data());
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboPrevPositions);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(Vec4),
                    posUpload.data());
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboVelocities);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(Vec4),
                    velUpload.data());
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboInvMass);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(float),
                    invMass.data());

    if (!distanceConstraints.empty()) {
      std::vector<GPUDistanceConstraint> gpuConstraints;
      gpuConstraints.reserve(distanceConstraints.size());
      for (const auto &c : distanceConstraints) {
        uint32_t cType =
            (c.orientation == ConstraintOrientation::WARP)
                ? 0u
                : ((c.orientation == ConstraintOrientation::WEFT) ? 1u : 2u);
        gpuConstraints.push_back({c.p1, c.p2, c.restLength, c.compliance, cType,
                                  c.tributaryArea, c.cosWarp, c.sinWarp,
                                  c.linearWarpK, c.linearWeftK, c.linearShearK,
                                  c.allowNonlinearCurve ? 1u : 0u});
      }
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboDistanceConstraints);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                      gpuConstraints.size() * sizeof(GPUDistanceConstraint),
                      gpuConstraints.data());
    }
    if (!bendingConstraints.empty()) {
      std::vector<GPUBendingConstraint> gpuConstraints;
      gpuConstraints.reserve(bendingConstraints.size());
      for (const auto &c : bendingConstraints)
        gpuConstraints.push_back(
            {c.p1, c.p2, c.p3, c.p4, c.restAngle, c.compliance});
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboBendingConstraints);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                      gpuConstraints.size() * sizeof(GPUBendingConstraint),
                      gpuConstraints.data());
    }
    if (!m_triangles.empty()) {
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboTriangles);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                      m_triangles.size() * sizeof(GPUTriangle),
                      m_triangles.data());
    }

    // Static topological valence: number of distance(/bending) constraints
    // touching each particle. Deliberately independent of pin state (the shader
    // excludes vertices with invMass == 0 itself), so pin() after init needs no
    // re-upload. Used by weightingMode 2 (r_j = 1 / max valence of a
    // constraint's free vertices).
    uploadValenceBuffer();
    m_warmPrevH = 0.0f;

    std::vector<int32_t> zeroAccum(n * 3, 0);
    std::vector<uint32_t> zeroCount(n, 0);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboCorrectionAccum);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                    zeroAccum.size() * sizeof(int32_t), zeroAccum.data());
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboCorrectionCount);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                    zeroCount.size() * sizeof(uint32_t), zeroCount.data());

    if (m_ssboDistanceLambdas != 0 && !m_zeroDistanceLambdas.empty()) {
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboDistanceLambdas);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                      m_zeroDistanceLambdas.size() * sizeof(float),
                      m_zeroDistanceLambdas.data());
    }
    if (m_ssboBendingLambdas != 0 && !m_zeroBendingLambdas.empty()) {
      glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboBendingLambdas);
      glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                      m_zeroBendingLambdas.size() * sizeof(float),
                      m_zeroBendingLambdas.data());
    }
  }

  // std430-aligned 48-byte distance constraint matching xpbd_distance.comp.
  // Note on GPU boundaries:
  //  - Nonlinear tensile curves are truncated at 8 knots (uWarpKnots[8],
  //  uWeftKnots[8]).
  //  - Sewing constraints, self-collision, and deformable-body collision are
  //  CPU-only.
  //  - Bending curves/orthotropy are precomputed scalar compliances on upload.
  struct GPUDistanceConstraint {
    uint32_t p1;
    uint32_t p2;
    float restLength;
    float compliance;
    uint32_t constraintType; // 0 = warp, 1 = weft, 2 = shear (fallback when
                             // cosWarp < 0)
    float tributaryArea;
    float cosWarp; // < 0 => legacy discrete constraintType fallback
    float sinWarp;
    float linearWarpK;
    float linearWeftK;
    float linearShearK;
    uint32_t allowNonlinearCurve; // 1 = evaluate tensile curves, 0 = constant
                                  // compliance
  };
  static_assert(sizeof(GPUDistanceConstraint) == 48,
                "GPUDistanceConstraint must match 48-byte std430 layout");
  static_assert(offsetof(GPUDistanceConstraint, p1) == 0,
                "std430 offset mismatch: p1");
  static_assert(offsetof(GPUDistanceConstraint, p2) == 4,
                "std430 offset mismatch: p2");
  static_assert(offsetof(GPUDistanceConstraint, restLength) == 8,
                "std430 offset mismatch: restLength");
  static_assert(offsetof(GPUDistanceConstraint, compliance) == 12,
                "std430 offset mismatch: compliance");
  static_assert(offsetof(GPUDistanceConstraint, constraintType) == 16,
                "std430 offset mismatch: constraintType");
  static_assert(offsetof(GPUDistanceConstraint, tributaryArea) == 20,
                "std430 offset mismatch: tributaryArea");
  static_assert(offsetof(GPUDistanceConstraint, cosWarp) == 24,
                "std430 offset mismatch: cosWarp");
  static_assert(offsetof(GPUDistanceConstraint, sinWarp) == 28,
                "std430 offset mismatch: sinWarp");
  static_assert(offsetof(GPUDistanceConstraint, linearWarpK) == 32,
                "std430 offset mismatch: linearWarpK");
  static_assert(offsetof(GPUDistanceConstraint, linearWeftK) == 36,
                "std430 offset mismatch: linearWeftK");
  static_assert(offsetof(GPUDistanceConstraint, linearShearK) == 40,
                "std430 offset mismatch: linearShearK");
  static_assert(offsetof(GPUDistanceConstraint, allowNonlinearCurve) == 44,
                "std430 offset mismatch: allowNonlinearCurve");
  struct GPUBendingConstraint {
    uint32_t p1, p2, p3, p4;
    float restAngle, compliance;
  };

  void uploadValenceBuffer() {
    if (m_ssboValence == 0 || positions.empty())
      return;
    const size_t n = positions.size();
    std::vector<uint32_t> valence(n, 0u);
    for (const auto &c : distanceConstraints) {
      ++valence[c.p1];
      ++valence[c.p2];
    }
    for (const auto &c : bendingConstraints) {
      ++valence[c.p1];
      ++valence[c.p2];
      ++valence[c.p3];
      ++valence[c.p4];
    }
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_ssboValence);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, n * sizeof(uint32_t),
                    valence.data());
  }

  static uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
  }

  uint64_t computeWarmStartStateHash() const {
    auto mix = [](uint64_t h, uint64_t v) { return splitmix64(h ^ v); };
    auto fbits = [](float f) -> uint64_t {
      uint32_t b = 0;
      std::memcpy(&b, &f, sizeof(b));
      return static_cast<uint64_t>(b);
    };
    uint64_t h = 14695981039346656037ULL;
    h = mix(h, invMass.size());
    for (size_t i = 0; i < invMass.size(); ++i)
      h = mix(h, (static_cast<uint64_t>(i) << 32) | fbits(invMass[i]));
    auto mixCurve = [&](const FabricTensileCurve &cv) {
      h = mix(h, fbits(cv.fallbackLinearStiffness_N_m));
      const size_t kc = std::min<size_t>(cv.knots.size(), 8);
      h = mix(h, kc);
      for (size_t k = 0; k < kc; ++k)
        h = mix(h, (fbits(cv.knots[k].strain) << 32) |
                       fbits(cv.knots[k].tension_N_m));
    };
    mixCurve(warpTensileCurve);
    mixCurve(weftTensileCurve);
    h = mix(h, distanceConstraints.size());
    h = mix(h, bendingConstraints.size());
    uint64_t dAcc = 0;
    for (const auto &c : distanceConstraints) {
      uint64_t ch = splitmix64(XPBDClothSolver::pairKey(c.p1, c.p2));
      ch = mix(ch, (fbits(c.restLength) << 32) | fbits(c.compliance));
      ch = mix(ch, (static_cast<uint64_t>(c.orientation) << 33) |
                       (c.allowNonlinearCurve ? 1ULL : 0ULL) |
                       (fbits(c.tributaryArea) << 2));
      ch = mix(ch, (fbits(c.cosWarp) << 32) | fbits(c.sinWarp));
      ch = mix(ch, (fbits(c.linearWarpK) << 32) | fbits(c.linearWeftK));
      ch = mix(ch, fbits(c.linearShearK));
      dAcc += ch;
    }
    h = mix(h, dAcc);
    uint64_t bAcc = 0;
    for (const auto &c : bendingConstraints) {
      uint64_t ch = splitmix64(XPBDClothSolver::pairKey(c.p1, c.p2));
      ch = mix(ch, XPBDClothSolver::pairKey(c.p3, c.p4));
      ch = mix(ch, (fbits(c.restAngle) << 32) | fbits(c.compliance));
      bAcc += ch;
    }
    h = mix(h, bAcc);
    return h;
  }

  float m_warmPrevH = 0.0f;
  size_t m_warmDistCount = 0;
  size_t m_warmBendCount = 0;
  uint64_t m_warmStateHash = 0;

  bool m_initialized = false;
  std::string m_lastError;
  uint64_t m_readbackBytesThisFrame = 0;
  std::vector<GPUTriangle> m_triangles;

  ComputeShaderProgram m_predictShader, m_distanceShader,
      m_applyCorrectionsShader;
  ComputeShaderProgram m_integrateShader, m_bendingShader,
      m_bodyCollisionShader, m_normalsShader;

  GLuint m_ssboPositions = 0, m_ssboPrevPositions = 0, m_ssboVelocities = 0,
         m_ssboInvMass = 0;
  GLuint m_ssboDistanceConstraints = 0, m_ssboCorrectionAccum = 0,
         m_ssboCorrectionCount = 0;
  GLuint m_ssboBendingConstraints = 0, m_ssboCollisionCount = 0,
         m_ssboTriangles = 0;
  GLuint m_ssboNormals = 0, m_ssboNormalAccum = 0;
  GLuint m_ssboDistanceLambdas = 0, m_ssboBendingLambdas = 0;
  GLuint m_ssboValence = 0;

  std::vector<float> m_zeroDistanceLambdas, m_zeroBendingLambdas;
  std::vector<Vec4> m_positionsStaging, m_velocitiesStaging;
};

} // namespace clo3d
