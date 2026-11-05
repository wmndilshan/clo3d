#pragma once

#include "../geometry/Mesh.h"
#include <algorithm>
#include <cmath>

namespace clo3d {

// Curved sewn T-shirt shell used by the desktop preview. It is a real surface
// mesh: shaped torso panels, rounded neckline, curved side seams, and tapered
// tubular sleeves for stable XPBD deformation.
class DefaultTShirtMesh {
public:
    static GarmentMesh create() {
        GarmentMesh mesh;
        constexpr int columns = 32;
        constexpr int rows = 36;
        constexpr float bottom = 0.58f;
        constexpr float top = 1.72f;
        constexpr float frontZ = 0.285f;
        constexpr float backZ = -0.285f;

        auto halfWidth = [](float y) {
            const float t = std::clamp((y - bottom) / (top - bottom), 0.0f, 1.0f);
            if (t < 0.62f) return 0.43f + 0.035f * t;
            return 0.452f + 0.075f * (t - 0.62f) / 0.38f;
        };

        auto addTorsoPanel = [&](float baseZ, bool front) {
            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
            for (int yi = 0; yi <= rows; ++yi) {
                const float y = bottom + (top - bottom) * yi / rows;
                for (int xi = 0; xi <= columns; ++xi) {
                    const float u = static_cast<float>(xi) / columns;
                    const float x = -0.46f + 0.92f * u;
                    const float width = halfWidth(y);
                    const float shapedX = x * width / 0.46f;
                    const float chestCurve = 0.050f * std::max(0.0f, 1.0f - (shapedX / 0.52f) * (shapedX / 0.52f));
                    const float sideCurve = 0.018f * (shapedX / width) * (shapedX / width);
                    const float z = baseZ + (front ? chestCurve : -chestCurve) + (front ? sideCurve : -sideCurve);
                    mesh.vertices.emplace_back(shapedX, y, z);
                    mesh.uvs.emplace_back(u, static_cast<float>(yi) / rows);
                }
            }

            auto id = [&](int x, int y) {
                return base + static_cast<uint32_t>(y * (columns + 1) + x);
            };
            auto inside = [&](float x, float y) {
                const float width = halfWidth(y);
                if (std::abs(x) > width) return false;
                if (y > 1.535f) {
                    const float dx = x / 0.165f;
                    const float dy = (y - 1.535f) / 0.125f;
                    if (dx * dx + dy * dy < 1.0f) return false;
                }
                return true;
            };
            for (int yi = 0; yi < rows; ++yi) {
                const float y0 = bottom + (top - bottom) * yi / rows;
                const float y1 = bottom + (top - bottom) * (yi + 1) / rows;
                for (int xi = 0; xi < columns; ++xi) {
                    const float x0 = -0.46f + 0.92f * xi / columns;
                    const float x1 = -0.46f + 0.92f * (xi + 1) / columns;
                    if (!inside(x0, y0) || !inside(x1, y0) || !inside(x0, y1) || !inside(x1, y1)) continue;
                    const uint32_t a = id(xi, yi), b = id(xi + 1, yi);
                    const uint32_t c = id(xi + 1, yi + 1), d = id(xi, yi + 1);
                    if (front) mesh.indices.insert(mesh.indices.end(), {a, c, b, a, d, c});
                    else mesh.indices.insert(mesh.indices.end(), {a, b, c, a, c, d});
                }
            }
            return base;
        };

        const uint32_t frontBase = addTorsoPanel(frontZ, true);
        const uint32_t backBase = addTorsoPanel(backZ, false);
        auto panelId = [&](uint32_t base, int x, int y) {
            return base + static_cast<uint32_t>(y * (columns + 1) + x);
        };
        for (int yi = 0; yi < rows; ++yi) {
            const uint32_t lf = panelId(frontBase, 0, yi), lfn = panelId(frontBase, 0, yi + 1);
            const uint32_t lb = panelId(backBase, 0, yi), lbn = panelId(backBase, 0, yi + 1);
            const uint32_t rf = panelId(frontBase, columns, yi), rfn = panelId(frontBase, columns, yi + 1);
            const uint32_t rb = panelId(backBase, columns, yi), rbn = panelId(backBase, columns, yi + 1);
            mesh.indices.insert(mesh.indices.end(), {lf, lb, lbn, lf, lbn, lfn, rf, rfn, rbn, rf, rbn, rb});
        }

        auto addSleeve = [&](float sign) {
            constexpr int lengthSegments = 10;
            constexpr int ringSegments = 16;
            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
            for (int xi = 0; xi <= lengthSegments; ++xi) {
                const float t = static_cast<float>(xi) / lengthSegments;
                const float x = sign * (0.40f + 0.40f * t);
                const float centerY = 1.535f - 0.095f * t;
                const float radius = 0.17f - 0.025f * t;
                for (int ri = 0; ri < ringSegments; ++ri) {
                    const float a = 2.0f * 3.14159265359f * ri / ringSegments;
                    mesh.vertices.emplace_back(x, centerY + radius * std::sin(a), radius * std::cos(a));
                    mesh.uvs.emplace_back(t, static_cast<float>(ri) / ringSegments);
                }
            }
            auto id = [&](int x, int r) {
                return base + static_cast<uint32_t>(x * ringSegments + (r % ringSegments));
            };
            for (int xi = 0; xi < lengthSegments; ++xi) {
                for (int ri = 0; ri < ringSegments; ++ri) {
                    const uint32_t a = id(xi, ri), b = id(xi + 1, ri);
                    const uint32_t c = id(xi + 1, ri + 1), d = id(xi, ri + 1);
                    mesh.indices.insert(mesh.indices.end(), {a, b, c, a, c, d});
                }
            }
        };
        addSleeve(-1.0f);
        addSleeve(1.0f);

        mesh.computeNormals();
        return mesh;
    }
};

} // namespace clo3d
