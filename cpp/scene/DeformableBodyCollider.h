#pragma once
// Collision proxy for an animated (skinned) body, used by the CPU cloth path.
//
// * Separate collision mesh: a subset of the render-mesh triangles (e.g. without eyes / mouth interior), compacted
//   to its own vertex array with a map back to render vertices, so it shares the skinning result without sharing
//   topology assumptions.
// * Broad phase: AABB BVH over the proxy triangles. Topology never changes, so the tree is built once (median
//   split) and REFIT bottom-up after every pose update - O(triangles), no rebuild per frame.
// * Narrow phase: exact closest point on triangle (TriangleDistance.h, Ericson 5.1.5, double precision).
// * Sidedness: the body mesh is open (eyes, mouth) so a global inside/outside test is not available. The sign is
//   taken from the barycentrically interpolated, area-weighted vertex normal at the closest point. This is correct
//   near the surface; a particle that has crossed a thin limb's medial axis is classified by the nearer side.
// * Temporal consistency: update() keeps the previous and current pose; setInterpolation(alpha) places the proxy
//   at lerp(previous, current, alpha) so XPBD substeps see a body that moves continuously within a frame.
#include "../geometry/Mesh.h"
#include "../geometry/TriangleDistance.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace clo3d {

struct BodyContact {
    bool found = false;
    Vec3 point{0.0f};
    Vec3 normal{0.0f, 1.0f, 0.0f};    // interpolated outward vertex normal at the closest point
    float signedDistance = 0.0f;      // > 0 outside
    uint32_t triangle = 0;
    Vec3 barycentric{1.0f, 0.0f, 0.0f};
};

struct PenetrationStats {
    size_t particles = 0;
    size_t penetrating = 0;           // signedDistance < 0
    size_t withinThickness = 0;       // signedDistance < thickness (includes penetrating)
    float maxDepth = 0.0f;            // metres, over penetrating particles
    float meanDepth = 0.0f;           // metres, over penetrating particles
    bool finite = true;
    float penetratingFraction() const { return particles ? static_cast<float>(penetrating) / static_cast<float>(particles) : 0.0f; }
};

struct ProjectionStats {
    size_t corrected = 0;
    float maxCorrection = 0.0f;
    double sumCorrection = 0.0;
};

class DeformableBodyCollider {
public:
    // includeTriangle (optional, one flag per render triangle) selects the proxy triangles.
    bool build(const GarmentMesh& renderMesh, const std::vector<char>& includeTriangle = {}) {
        *this = DeformableBodyCollider();
        const size_t nt = renderMesh.indices.size() / 3;
        std::vector<int64_t> remap(renderMesh.vertices.size(), -1);
        for (size_t t = 0; t < nt; ++t) {
            if (!includeTriangle.empty() && (t >= includeTriangle.size() || !includeTriangle[t])) continue;
            for (int k = 0; k < 3; ++k) {
                const uint32_t v = renderMesh.indices[3 * t + k];
                if (remap[v] < 0) { remap[v] = static_cast<int64_t>(sourceVertex_.size()); sourceVertex_.push_back(v); }
                indices_.push_back(static_cast<uint32_t>(remap[v]));
            }
        }
        if (indices_.empty()) return false;
        current_.resize(sourceVertex_.size());
        for (size_t i = 0; i < sourceVertex_.size(); ++i) current_[i] = renderMesh.vertices[sourceVertex_[i]];
        previous_ = current_;
        query_ = current_;
        queryPrev_ = current_;
        buildTree();
        refreshQueryGeometry();
        return true;
    }

    bool valid() const { return !indices_.empty(); }
    size_t vertexCount() const { return current_.size(); }
    size_t triangleCount() const { return indices_.size() / 3; }
    const std::vector<uint32_t>& sourceVertices() const { return sourceVertex_; }
    // Render-mesh vertex index of corner k of proxy triangle t.
    uint32_t triangleRenderVertex(uint32_t t, int k) const { return sourceVertex_[indices_[3 * t + k]]; }
    // Corner k of proxy triangle t at the current query pose.
    const Vec3& triangleQueryVertex(uint32_t t, int k) const { return query_[indices_[3 * t + k]]; }

    // New pose from the full render-mesh positions. The previous pose is retained for interpolation.
    void update(const std::vector<Vec3>& renderPositions) {
        previous_.swap(current_);
        for (size_t i = 0; i < sourceVertex_.size(); ++i) current_[i] = renderPositions[sourceVertex_[i]];
        alpha_ = 1.0f;
        moving_ = true;
        queryPrev_ = query_;
        query_ = current_;
        refreshQueryGeometry();
        if (overlapEnabled_) updateOverlapMask();   // per frame, for the end-of-frame pose
    }

    // Discards motion history (after a teleport / reset, or when the body did not move this frame) so the next
    // interpolation does not sweep.
    void snapToCurrent() { previous_ = current_; query_ = current_; queryPrev_ = current_; alpha_ = 1.0f; moving_ = false; refreshQueryGeometry(); }
    bool moving() const { return moving_; }

    void setInterpolation(float alpha) {
        if (!moving_) return;                     // static body: query geometry already equals the current pose
        alpha = std::clamp(alpha, 0.0f, 1.0f);
        queryPrev_ = query_;
        alpha_ = alpha;
        for (size_t i = 0; i < query_.size(); ++i) query_[i] = previous_[i] + (current_[i] - previous_[i]) * alpha;
        refreshQueryGeometry();
    }

    // ---- Overlap-aware outer hull ------------------------------------------------------------------------------
    // A skinned body self-intersects where the upper arm sinks into the torso (measured for SMPL with arms below
    // ~45 deg of abduction, with or without pose correctives). Surface buried inside the other part is not part of the
    // body's outer boundary, and projecting cloth onto it leaves the cloth inside the body. Parts are given per proxy
    // vertex (0 = other, 1 = torso, 2 = left arm, 3 = right arm); `junction` marks vertices of the skin-weight blend
    // zone between arm and torso, which are never culled so no hole can open at the shoulder.
    void configureOverlapParts(const std::vector<int8_t>& proxyVertexPart, const std::vector<char>& proxyJunction) {
        triPart_.assign(triangleCount(), 0);
        for (size_t t = 0; t < triangleCount(); ++t) {
            const int8_t p0 = proxyVertexPart[indices_[3 * t]], p1 = proxyVertexPart[indices_[3 * t + 1]], p2 = proxyVertexPart[indices_[3 * t + 2]];
            const bool junction = proxyJunction[indices_[3 * t]] || proxyJunction[indices_[3 * t + 1]] || proxyJunction[indices_[3 * t + 2]];
            triPart_[t] = (p0 == p1 && p1 == p2 && !junction) ? p0 : 0;
        }
        // Rim triangles: a labelled triangle with a vertex shared by a triangle of another label. The labelled part is
        // open there (e.g. the arm tube at the shoulder), so an inside/outside sign from a closest point on the rim
        // is unreliable and is not used for culling.
        std::vector<int8_t> vertexLabel(current_.size(), -1);
        std::vector<char> vertexMixed(current_.size(), 0);
        for (size_t t = 0; t < triangleCount(); ++t)
            for (int k = 0; k < 3; ++k) {
                int8_t& l = vertexLabel[indices_[3 * t + k]];
                if (l == -1) l = triPart_[t]; else if (l != triPart_[t]) vertexMixed[indices_[3 * t + k]] = 1;
            }
        rim_.assign(triangleCount(), 0);
        for (size_t t = 0; t < triangleCount(); ++t)
            rim_[t] = vertexMixed[indices_[3 * t]] || vertexMixed[indices_[3 * t + 1]] || vertexMixed[indices_[3 * t + 2]];
        for (int p = 1; p <= 3; ++p) {
            std::vector<uint32_t> tris;
            for (size_t t = 0; t < triangleCount(); ++t) if (triPart_[t] == p) tris.push_back(static_cast<uint32_t>(t));
            buildTreeOver(partTrees_[p], std::move(tris));
            refit(partTrees_[p]);
        }
        overlapEnabled_ = true;
        updateOverlapMask();
    }

    void setOverlapCulling(bool enabled) { overlapEnabled_ = enabled && !triPart_.empty(); updateOverlapMask(); }
    bool overlapCulling() const { return overlapEnabled_; }
    size_t culledTriangles() const { return static_cast<size_t>(std::count(disabled_.begin(), disabled_.end(), 1)); }
    bool triangleCulled(uint32_t t) const { return !disabled_.empty() && disabled_[t]; }
    // True if the triangle lies on the open boundary of its overlap part (sign of a closest point there is unreliable).
    bool triangleOnPartRim(uint32_t t) const { return !rim_.empty() && rim_[t]; }

    // Recomputes which torso/arm triangles are buried inside the other part for the current query pose: a triangle is
    // culled when its centroid lies more than 1 mm inside the other part's surface (exact closest point restricted to
    // that part's triangles, sign from interpolated vertex normals).
    void updateOverlapMask() {
        disabled_.assign(overlapEnabled_ ? triangleCount() : 0, 0);
        if (!overlapEnabled_) return;
        constexpr float kReach = 0.06f;   // deepest arm-in-torso burial measured on SMPL is a few cm
        // Bounding boxes of the labelled parts in the current pose; only triangles inside another part's box (grown by
        // kReach) can be buried in it.
        Vec3 lo[4], hi[4];
        for (int p = 0; p < 4; ++p) { lo[p] = Vec3(std::numeric_limits<float>::max()); hi[p] = Vec3(-std::numeric_limits<float>::max()); }
        for (size_t t = 0; t < triangleCount(); ++t)
            for (int k = 0; k < 3; ++k) { lo[triPart_[t]] = glm::min(lo[triPart_[t]], query_[indices_[3 * t + k]]); hi[triPart_[t]] = glm::max(hi[triPart_[t]], query_[indices_[3 * t + k]]); }
        std::vector<char> next(triangleCount(), 0);
        for (size_t t = 0; t < triangleCount(); ++t) {
            const int8_t part = triPart_[t];
            if (part == 0) continue;
            const Vec3 c = (query_[indices_[3 * t]] + query_[indices_[3 * t + 1]] + query_[indices_[3 * t + 2]]) / 3.0f;
            const int8_t others[2] = {static_cast<int8_t>(part == 1 ? 2 : 1), static_cast<int8_t>(part == 1 ? 3 : 1)};
            for (int8_t other : others) {
                if (glm::any(glm::lessThan(c, lo[other] - Vec3(kReach))) || glm::any(glm::greaterThan(c, hi[other] + Vec3(kReach)))) continue;
                const BodyContact h = closestInPart(c, kReach, other);
                if (h.found && !rim_[h.triangle] && h.signedDistance < -0.001f) { next[t] = 1; break; }
            }
        }
        disabled_.swap(next);
    }

    BodyContact closest(const Vec3& p, float maxDistance = std::numeric_limits<float>::infinity()) const {
        return closestFiltered(p, maxDistance, -1);
    }

    // Closest point among triangles of one part (overlap mask ignored).
    BodyContact closestInPart(const Vec3& p, float maxDistance, int8_t part) const { return closestFiltered(p, maxDistance, part); }

private:
    // hint: a triangle likely to be (near) the nearest one, e.g. the particle's nearest triangle in the previous
    // query. Its distance seeds the search bound so the BVH prunes more; the result is still the exact nearest
    // point (the hint only wins exact distance ties, which yield the same surface point).
    BodyContact closestFiltered(const Vec3& p, float maxDistance, int part, uint32_t hint = UINT32_MAX) const {
        BodyContact c;
        // Part queries traverse that part's own tree; full queries the main tree, skipping culled triangles.
        const Tree& tree = part >= 0 ? partTrees_[std::clamp(part, 0, 3)] : tree_;
        const std::vector<Node>& nodes_ = tree.nodes;
        const std::vector<uint32_t>& order_ = tree.order;
        if (nodes_.empty()) return c;
        const glm::dvec3 pd(p);
        double best2 = std::isfinite(maxDistance) ? double(maxDistance) * maxDistance : std::numeric_limits<double>::infinity();
        TriangleClosestPoint bestCp;
        uint32_t bestTri = UINT32_MAX;
        if (part < 0 && hint < triangleCount() && (disabled_.empty() || !disabled_[hint])) {
            const glm::dvec3 a(query_[indices_[3 * hint]]), b(query_[indices_[3 * hint + 1]]), cc(query_[indices_[3 * hint + 2]]);
            const TriangleClosestPoint cp = closestPointOnTriangle(pd, a, b, cc);
            if (cp.distanceSquared < best2) { best2 = cp.distanceSquared; bestCp = cp; bestTri = hint; }
        }
        uint32_t stack[96]; int sp = 0; stack[sp++] = 0;
        while (sp) {
            const Node& nd = nodes_[stack[--sp]];
            if (boxDistance2(nd, p) > best2) continue;
            if (nd.count) {
                for (uint32_t k = 0; k < nd.count; ++k) {
                    const uint32_t t = order_[nd.first + k];
                    if (t == bestTri && t == hint) continue;     // already evaluated as the warm-start candidate
                    if (part < 0 && !disabled_.empty() && disabled_[t]) continue;
                    const Vec3& fa = query_[indices_[3 * t]]; const Vec3& fb = query_[indices_[3 * t + 1]]; const Vec3& fc = query_[indices_[3 * t + 2]];
                    // Same pruning rule as for BVH nodes, applied to the triangle's own bounding box.
                    {
                        const Vec3 lo = glm::min(glm::min(fa, fb), fc), hi = glm::max(glm::max(fa, fb), fc);
                        const Vec3 dd = glm::max(glm::max(lo - p, p - hi), Vec3(0.0f));
                        if (glm::dot(dd, dd) > best2) continue;
                    }
                    const glm::dvec3 a(fa), b(fb), cc(fc);
                    const TriangleClosestPoint cp = closestPointOnTriangle(pd, a, b, cc);
                    if (cp.distanceSquared < best2) { best2 = cp.distanceSquared; bestCp = cp; bestTri = t; }
                }
            } else {
                uint32_t l = nd.left, r = nd.right;
                if (boxDistance2(nodes_[l], p) < boxDistance2(nodes_[r], p)) std::swap(l, r);
                if (sp + 2 > 96) break;
                stack[sp++] = l; stack[sp++] = r;
            }
        }
        if (bestTri == UINT32_MAX) return c;
        c.found = true;
        c.triangle = bestTri;
        c.point = Vec3(bestCp.point);
        c.barycentric = Vec3(bestCp.barycentric);
        const Vec3 n = c.barycentric.x * normals_[indices_[3 * bestTri]] + c.barycentric.y * normals_[indices_[3 * bestTri + 1]] +
                       c.barycentric.z * normals_[indices_[3 * bestTri + 2]];
        const float ln = glm::length(n);
        c.normal = ln > 1e-12f ? n / ln : faceNormal(bestTri);
        const float d = static_cast<float>(std::sqrt(best2));
        c.signedDistance = glm::dot(p - c.point, c.normal) < 0.0f ? -d : d;
        return c;
    }

public:
    // Surface point of a stored contact at the current interpolated pose (for surface-bound attachments).
    Vec3 surfacePoint(uint32_t triangle, const Vec3& bary) const {
        return bary.x * query_[indices_[3 * triangle]] + bary.y * query_[indices_[3 * triangle + 1]] + bary.z * query_[indices_[3 * triangle + 2]];
    }
    Vec3 surfaceNormal(uint32_t triangle, const Vec3& bary) const {
        const Vec3 n = bary.x * normals_[indices_[3 * triangle]] + bary.y * normals_[indices_[3 * triangle + 1]] + bary.z * normals_[indices_[3 * triangle + 2]];
        const float l = glm::length(n);
        return l > 1e-12f ? n / l : faceNormal(triangle);
    }

    // Orthonormal frame at a stored contact (normal = interpolated normal, tangent = first triangle edge projected),
    // for attachments that keep an exact offset from the surface.
    void surfaceFrame(uint32_t triangle, const Vec3& bary, Vec3& T, Vec3& B, Vec3& N) const {
        N = surfaceNormal(triangle, bary);
        const Vec3 e = query_[indices_[3 * triangle + 1]] - query_[indices_[3 * triangle]];
        T = e - N * glm::dot(e, N);
        const float l = glm::length(T);
        T = l > 1e-12f ? T / l : (std::abs(N.x) < 0.9f ? glm::normalize(glm::cross(N, Vec3(1, 0, 0))) : glm::normalize(glm::cross(N, Vec3(0, 1, 0))));
        B = glm::cross(N, T);
    }

    // Pushes free particles (invMass > 0) to at least `thickness` outside the body. If prevPositions is given,
    // position-based friction removes `friction` (0..1) of the particle's tangential motion relative to the body
    // surface over the last substep.
    //
    // Optional cache (performance only, results unchanged): lastTriangle warm-starts each particle's nearest-triangle
    // search; `only` restricts the pass to flagged particles; `corrected` reports which particles were moved.
    struct ProjectionCache {
        std::vector<uint32_t> lastTriangle;
        std::vector<char> corrected;
        const std::vector<char>* only = nullptr;
    };

    // Optional arm-side rule for cloth that hangs between the arms and the torso (bodice, skirt). `trunk` flags those
    // particles. Mode 0: off. Mode 1: they do not collide with the arms at all. Mode 2: only the arm surface that faces the
    // torso pushes them, towards the torso, and the torso has the last word. Without this rule, a particle reached by a
    // limb goes to the nearest surface whichever side it came from, so it can be expelled through the arm to its outer
    // side and the cloth then lies over the arm (SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md). Needs configureOverlapParts.
    struct ArmSideRule {
        int mode = 0;
        std::vector<uint8_t> trunk;
        float minFacing = 0.0f;   // mode 2: an arm surface pushes if normal . (direction to the torso) exceeds this
        float maxPush = 1.0f;     // mode 2: a particle further than this inside the arm is not pushed (it did not just reach that surface)
    };
    // Builds the arm-free query tree used by the rule (no effect on any other query).
    void enableArmSideQueries() {
        if (triPart_.empty() || !partTrees_[0].nodes.empty()) return;
        std::vector<uint32_t> tris;
        for (size_t t = 0; t < triangleCount(); ++t) if (triPart_[t] != 2 && triPart_[t] != 3) tris.push_back(static_cast<uint32_t>(t));
        buildTreeOver(partTrees_[0], std::move(tris));
        refit(partTrees_[0]);
    }

    ProjectionStats project(std::vector<Vec3>& positions, const std::vector<float>& invMass, float thickness,
                            const std::vector<Vec3>* prevPositions = nullptr, float friction = 0.0f,
                            ProjectionCache* cache = nullptr, const ArmSideRule* armSide = nullptr) const {
        ProjectionStats s;
        const float searchRadius = thickness + queryMargin_;
        if (cache) {
            if (cache->lastTriangle.size() != positions.size()) cache->lastTriangle.assign(positions.size(), UINT32_MAX);
            cache->corrected.assign(positions.size(), 0);
        }
        for (size_t i = 0; i < positions.size(); ++i) {
            if (i < invMass.size() && invMass[i] <= 0.0f) continue;
            if (cache && cache->only && !(*cache->only)[i]) continue;
            Vec3& p = positions[i];
            const bool trunk = armSide != nullptr && armSide->mode != 0 && i < armSide->trunk.size() && armSide->trunk[i] && overlapEnabled_;
            if (trunk && armSide->mode >= 2) projectOntoInnerArmFace(p, thickness, searchRadius, armSide->minFacing, armSide->maxPush, armSide->mode == 3, s, cache, i);
            // Trunk cloth: the arms are handled below, and the torso under an arm is real surface for it (the overlap mask
            // describes the hull seen from outside the arm, which this cloth is not).
            const BodyContact c = trunk ? closestFiltered(p, searchRadius, 0)
                                        : (cache ? closestFiltered(p, searchRadius, -1, cache->lastTriangle[i]) : closest(p, searchRadius));
            if (cache && c.found && !trunk) cache->lastTriangle[i] = c.triangle;
            if (!c.found || c.signedDistance >= thickness) continue;
            if (cache) cache->corrected[i] = 1;
            const Vec3 corrected = c.point + c.normal * thickness;
            const float magnitude = glm::length(corrected - p);
            p = corrected;
            if (prevPositions && friction > 0.0f && i < prevPositions->size()) {
                const Vec3 bodyNow = c.point;
                const Vec3 bodyBefore = c.barycentric.x * queryPrev_[indices_[3 * c.triangle]] + c.barycentric.y * queryPrev_[indices_[3 * c.triangle + 1]] +
                                        c.barycentric.z * queryPrev_[indices_[3 * c.triangle + 2]];
                Vec3 relative = (p - (*prevPositions)[i]) - (bodyNow - bodyBefore);
                relative -= c.normal * glm::dot(relative, c.normal);
                p -= relative * std::clamp(friction, 0.0f, 1.0f);
            }
            s.corrected++;
            s.maxCorrection = std::max(s.maxCorrection, magnitude);
            s.sumCorrection += magnitude;
        }
        return s;
    }

    PenetrationStats measure(const std::vector<Vec3>& positions, float thickness = 0.0f,
                             const std::vector<float>* invMass = nullptr) const {
        // Unbounded nearest-surface query: a measurement must not miss particles that are deep inside the body.
        PenetrationStats s;
        double sum = 0.0;
        for (size_t i = 0; i < positions.size(); ++i) {
            if (invMass && i < invMass->size() && (*invMass)[i] <= 0.0f) continue;
            const Vec3& p = positions[i];
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) { s.finite = false; continue; }
            s.particles++;
            const BodyContact c = closest(p);
            if (!c.found) continue;
            if (c.signedDistance < thickness) s.withinThickness++;
            if (c.signedDistance < 0.0f) {
                s.penetrating++;
                s.maxDepth = std::max(s.maxDepth, -c.signedDistance);
                sum += -c.signedDistance;
            }
        }
        s.meanDepth = s.penetrating ? static_cast<float>(sum / s.penetrating) : 0.0f;
        return s;
    }

    // Particles deeper than this inside the surface are not found by the bounded search used by project()/measure().
    void setQueryMargin(float metres) { queryMargin_ = std::max(metres, 0.005f); }
    float queryMargin() const { return queryMargin_; }

private:
    // Mode 2 of ArmSideRule: moves p off the arm's torso-facing surface. A particle whose nearest arm surface faces away
    // from the torso is left where it is: it is inside the arm or beyond it, and pushing it would put it over the arm.
    void projectOntoInnerArmFace(Vec3& p, float thickness, float searchRadius, float minFacing, float maxPush, bool walkBack, ProjectionStats& s, ProjectionCache* cache, size_t i) const {
        const auto nearestArm = [&](const Vec3& q) {
            BodyContact a = closestFiltered(q, searchRadius, 2);
            const BodyContact b = closestFiltered(q, searchRadius, 3);
            if (b.found && (!a.found || std::abs(b.signedDistance) < std::abs(a.signedDistance))) a = b;
            return a;
        };
        BodyContact a = nearestArm(p);
        if (!a.found || a.signedDistance >= thickness) return;
        if (!walkBack && thickness - a.signedDistance > maxPush) return;
        const BodyContact torso = closestFiltered(a.point, 1.0f, 1);
        if (!torso.found) return;
        const Vec3 toTorso = torso.point - a.point;
        const float toTorsoLength = glm::length(toTorso);
        if (toTorsoLength > 1e-6f && glm::dot(a.normal, toTorso) / toTorsoLength <= minFacing) {
            // Nearest surface is the far side of the arm. Mode 3: only if the particle is inside the arm, walk it across
            // towards the torso, up to the arm's largest width, until the nearest arm surface is one that may push it.
            if (!walkBack || a.signedDistance >= 0.0f) return;
            const Vec3 step = (toTorso / toTorsoLength) * 0.01f;
            Vec3 q = p;
            bool found = false;
            for (int k = 0; k < 12 && !found; ++k) {
                q += step;
                const BodyContact h = nearestArm(q);
                if (!h.found) break;
                const BodyContact t = closestFiltered(h.point, 1.0f, 1);
                if (!t.found) break;
                const Vec3 d = t.point - h.point;
                const float dl = glm::length(d);
                if (dl > 1e-6f && glm::dot(h.normal, d) / dl > minFacing) { a = h; found = true; }
            }
            if (!found) return;
        }
        const Vec3 corrected = a.point + a.normal * thickness;
        s.maxCorrection = std::max(s.maxCorrection, glm::length(corrected - p));
        s.sumCorrection += glm::length(corrected - p);
        s.corrected++;
        p = corrected;
        if (cache) cache->corrected[i] = 1;
    }

    struct Node { Vec3 lo, hi; uint32_t left = 0, right = 0, first = 0, count = 0; };
    struct Tree { std::vector<uint32_t> order; std::vector<Node> nodes; };

    static float boxDistance2(const Node& n, const Vec3& p) {
        const Vec3 d = glm::max(glm::max(n.lo - p, p - n.hi), Vec3(0.0f));
        return glm::dot(d, d);
    }

    Vec3 faceNormal(uint32_t t) const {
        const Vec3 a = query_[indices_[3 * t]], b = query_[indices_[3 * t + 1]], c = query_[indices_[3 * t + 2]];
        const Vec3 n = glm::cross(b - a, c - a);
        const float l = glm::length(n);
        return l > 1e-20f ? n / l : Vec3(0, 1, 0);
    }

    void buildTree() {
        const uint32_t nt = static_cast<uint32_t>(indices_.size() / 3);
        std::vector<uint32_t> all(nt);
        for (uint32_t i = 0; i < nt; ++i) all[i] = i;
        buildTreeOver(tree_, std::move(all));
    }

    void buildTreeOver(Tree& tree, std::vector<uint32_t> triangles) {
        tree.order = std::move(triangles);
        tree.nodes.clear();
        if (tree.order.empty()) return;
        tree.nodes.reserve(2 * tree.order.size());
        buildNode(tree, 0, static_cast<uint32_t>(tree.order.size()));
    }

    uint32_t buildNode(Tree& tree, uint32_t first, uint32_t count) {
        const uint32_t idx = static_cast<uint32_t>(tree.nodes.size());
        tree.nodes.emplace_back();
        if (count <= 4) { tree.nodes[idx].first = first; tree.nodes[idx].count = count; return idx; }
        Vec3 clo(std::numeric_limits<float>::max()), chi(-std::numeric_limits<float>::max());
        for (uint32_t k = 0; k < count; ++k) { const Vec3 c = centroid(tree.order[first + k]); clo = glm::min(clo, c); chi = glm::max(chi, c); }
        const Vec3 ext = chi - clo;
        const int axis = ext.x >= ext.y && ext.x >= ext.z ? 0 : (ext.y >= ext.z ? 1 : 2);
        const uint32_t mid = first + count / 2;
        std::nth_element(tree.order.begin() + first, tree.order.begin() + mid, tree.order.begin() + first + count,
                         [&](uint32_t a, uint32_t b) { return centroid(a)[axis] < centroid(b)[axis]; });
        const uint32_t l = buildNode(tree, first, mid - first);
        const uint32_t r = buildNode(tree, mid, first + count - mid);
        tree.nodes[idx].left = l; tree.nodes[idx].right = r;
        return idx;
    }

    Vec3 centroid(uint32_t t) const { return (current_[indices_[3 * t]] + current_[indices_[3 * t + 1]] + current_[indices_[3 * t + 2]]) / 3.0f; }

    // Children always have larger indices than their parent, so a reverse sweep refits bottom-up.
    void refit(Tree& tree) {
        for (size_t n = tree.nodes.size(); n-- > 0;) {
            Node& nd = tree.nodes[n];
            if (nd.count) {
                Vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
                for (uint32_t k = 0; k < nd.count; ++k) {
                    const uint32_t t = tree.order[nd.first + k];
                    for (int j = 0; j < 3; ++j) { lo = glm::min(lo, query_[indices_[3 * t + j]]); hi = glm::max(hi, query_[indices_[3 * t + j]]); }
                }
                nd.lo = lo; nd.hi = hi;
            } else {
                nd.lo = glm::min(tree.nodes[nd.left].lo, tree.nodes[nd.right].lo);
                nd.hi = glm::max(tree.nodes[nd.left].hi, tree.nodes[nd.right].hi);
            }
        }
    }

    void refit() {
        refit(tree_);
        for (Tree& t : partTrees_) refit(t);
    }

    void refreshQueryGeometry() {
        normals_.assign(query_.size(), Vec3(0.0f));
        for (size_t t = 0; t + 2 < indices_.size(); t += 3) {
            const Vec3 a = query_[indices_[t]], b = query_[indices_[t + 1]], c = query_[indices_[t + 2]];
            const Vec3 n = glm::cross(b - a, c - a);
            normals_[indices_[t]] += n; normals_[indices_[t + 1]] += n; normals_[indices_[t + 2]] += n;
        }
        for (auto& n : normals_) { const float l = glm::length(n); if (l > 1e-20f) n /= l; }
        refit();
    }

    std::vector<uint32_t> sourceVertex_;
    std::vector<uint32_t> indices_;
    std::vector<Vec3> previous_, current_, query_, queryPrev_, normals_;
    Tree tree_;              // all proxy triangles
    Tree partTrees_[4];      // per overlap part (index 1 torso, 2 left arm, 3 right arm); empty unless configured
    std::vector<int8_t> triPart_;     // per proxy triangle: 0 other / junction, 1 torso, 2 left arm, 3 right arm
    std::vector<char> disabled_;      // per proxy triangle: buried inside another part (overlap culling)
    std::vector<char> rim_;           // per proxy triangle: on the open boundary of its part
    bool overlapEnabled_ = false;
    float alpha_ = 1.0f;
    bool moving_ = false;
    float queryMargin_ = 0.10f;   // search radius beyond the thickness; 4 cm let fast motions tunnel past it
};

} // namespace clo3d
