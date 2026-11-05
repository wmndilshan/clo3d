#pragma once
#include "Polygon.h"
#include "Mesh.h"
#include <vector>
#include <cmath>

namespace clo3d {

class Triangulation {
public:
    // Ear-clipping triangulation, valid for simple (non-self-intersecting)
    // polygons, both convex AND concave. The previous implementation was a
    // fan from vertex 0, which is only correct for convex polygons — for
    // any concave panel (necklines, armholes, darts: the overwhelming
    // majority of real garment panels) it produces triangles that extend
    // outside the polygon boundary. See audit/05_cad_audit.md.
    static GarmentMesh triangulatePolygon(const Polygon2D& poly) {
        GarmentMesh mesh;
        if (!poly.isValid()) return mesh;

        size_t n = poly.points.size();
        for (size_t i = 0; i < n; ++i) {
            mesh.vertices.push_back(Vec3(poly.points[i].x, poly.points[i].y, 0.0f));
            mesh.uvs.push_back(poly.points[i]);
        }

        std::vector<uint32_t> triangleIndices = earClipIndices(poly.points);
        mesh.indices = std::move(triangleIndices);

        mesh.computeNormals();
        return mesh;
    }

    // Returns a flat list of triangle vertex indices (into the ORIGINAL
    // points array, in original order/winding) via ear clipping.
    static std::vector<uint32_t> earClipIndices(const std::vector<Vec2>& points) {
        std::vector<uint32_t> outIndices;
        size_t n = points.size();
        if (n < 3) return outIndices;

        float signedArea = polygonSignedArea(points);
        bool isCCW = signedArea >= 0.0f;

        // Working list of remaining vertex indices, in polygon order.
        std::vector<uint32_t> remaining(n);
        for (size_t i = 0; i < n; ++i) remaining[i] = static_cast<uint32_t>(i);

        // Safety bound: a simple polygon with m vertices needs exactly
        // m-2 ears; if clipping stalls (e.g. numerically degenerate input
        // with duplicate/collinear points defeating the convex-ear test),
        // stop instead of looping forever.
        size_t guard = n * n + 8;

        while (remaining.size() > 3 && guard-- > 0) {
            bool earFound = false;
            size_t m = remaining.size();
            for (size_t i = 0; i < m; ++i) {
                uint32_t iPrev = remaining[(i + m - 1) % m];
                uint32_t iCur  = remaining[i];
                uint32_t iNext = remaining[(i + 1) % m];

                const Vec2& a = points[iPrev];
                const Vec2& b = points[iCur];
                const Vec2& c = points[iNext];

                if (!isConvexVertex(a, b, c, isCCW)) continue;

                bool anyPointInside = false;
                for (size_t k = 0; k < m; ++k) {
                    uint32_t idx = remaining[k];
                    if (idx == iPrev || idx == iCur || idx == iNext) continue;
                    if (pointInTriangle(points[idx], a, b, c)) {
                        anyPointInside = true;
                        break;
                    }
                }
                if (anyPointInside) continue;

                // b (iCur) is a valid ear: emit the triangle and remove it.
                outIndices.push_back(iPrev);
                outIndices.push_back(iCur);
                outIndices.push_back(iNext);
                remaining.erase(remaining.begin() + i);
                earFound = true;
                break;
            }
            if (!earFound) {
                // Degenerate/self-intersecting input the convex-ear test
                // could not resolve (e.g. duplicate points, near-zero-area
                // slivers). Fail closed: stop triangulating rather than
                // emitting a triangle fan that may extend outside the
                // polygon. Whatever ears were already found are still
                // valid triangles and are kept.
                break;
            }
        }

        if (remaining.size() == 3) {
            outIndices.push_back(remaining[0]);
            outIndices.push_back(remaining[1]);
            outIndices.push_back(remaining[2]);
        }

        return outIndices;
    }

    static float polygonSignedArea(const std::vector<Vec2>& points) {
        float a = 0.0f;
        size_t n = points.size();
        for (size_t i = 0; i < n; ++i) {
            size_t j = (i + 1) % n;
            a += points[i].x * points[j].y;
            a -= points[j].x * points[i].y;
        }
        return 0.5f * a;
    }

private:
    static float cross2D(const Vec2& o, const Vec2& a, const Vec2& b) {
        return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
    }

    static bool isConvexVertex(const Vec2& a, const Vec2& b, const Vec2& c, bool isCCW) {
        float cr = cross2D(a, b, c);
        const float eps = 1e-9f;
        return isCCW ? (cr > eps) : (cr < -eps);
    }

    // Barycentric-coordinate point-in-triangle test, inclusive of the
    // boundary within a small epsilon (so the polygon's own edge-adjacent
    // vertices are not spuriously counted as "inside").
    static bool pointInTriangle(const Vec2& p, const Vec2& a, const Vec2& b, const Vec2& c) {
        float d1 = cross2D(a, b, p);
        float d2 = cross2D(b, c, p);
        float d3 = cross2D(c, a, p);
        const float eps = 1e-7f;
        bool hasNeg = (d1 < -eps) || (d2 < -eps) || (d3 < -eps);
        bool hasPos = (d1 > eps) || (d2 > eps) || (d3 > eps);
        return !(hasNeg && hasPos);
    }
};

} // namespace clo3d
