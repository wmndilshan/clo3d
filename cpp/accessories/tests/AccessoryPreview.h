#pragma once
// Accessory-local software preview (ACCESSORIES_VALIDATION.md, "Visual review"). A small z-buffered triangle rasteriser that writes
// PNG files, used to inspect accessory geometry on the avatar without the desktop app or any change to the shared RenderPipeline.
//
// What it is: orthographic projection, per-pixel interpolated vertex normals, two-sided Lambert lighting (key + fill + ambient) and,
// for materials with the metal finish, a Blinn-Phong highlight. 2x2 supersampling. Deterministic.
// What it is NOT: the project's renderer. No shadows, no environment, no transparency, no refraction. Colours come from the accessory
// material presets but the shading model differs from the desktop shaders, so images show shape, placement and contact, not final
// appearance. Transparent parts (lenses, crystal, gem) are skipped unless drawn in an explicitly labelled flat inspection colour.
#include "../AccessoryMaterials.h"
#include "../../geometry/Mesh.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace clo3d::preview {

struct Camera {
    Vec3 eye{0.0f, 1.6f, 1.0f}, target{0.0f, 1.6f, 0.0f}, up{0.0f, 1.0f, 0.0f};
    float halfHeight = 0.1f;   // orthographic half extent (m) of the image's vertical side
};

struct Shade { Vec3 color{0.7f}; bool metal = false; float roughness = 0.5f; };

inline Shade shadeFor(const AccessoryMaterialSlot& s) {
    const AccessoryMaterial& m = AccessoryMaterials::get(s.material);
    return {s.resolvedColor(), m.finish == 5, m.roughness};
}

class Image {
public:
    Image(int w, int h, const Camera& cam) : w_(w * 2), h_(h * 2), outW_(w), outH_(h), cam_(cam) {
        rgb_.assign(static_cast<size_t>(w_) * h_, Vec3(0.93f, 0.93f, 0.92f));
        depth_.assign(static_cast<size_t>(w_) * h_, 1e30f);
        fwd_ = glm::normalize(cam.target - cam.eye);
        right_ = glm::normalize(glm::cross(fwd_, cam.up));
        upv_ = glm::cross(right_, fwd_);
    }

    void draw(const GarmentMesh& m, const Shade& s) {
        if (m.indices.empty()) return;
        std::vector<Vec3> n = m.normals;
        if (n.size() != m.vertices.size()) { GarmentMesh c = m; c.computeNormals(); n = c.normals; }
        const float scale = 0.5f * h_ / cam_.halfHeight;
        std::vector<Vec3> sp(m.vertices.size());   // screen x, y, depth
        for (size_t i = 0; i < m.vertices.size(); ++i) {
            const Vec3 d = m.vertices[i] - cam_.eye;
            sp[i] = Vec3(0.5f * w_ + glm::dot(d, right_) * scale, 0.5f * h_ - glm::dot(d, upv_) * scale, glm::dot(d, fwd_));
        }
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            const uint32_t a = m.indices[t], b = m.indices[t + 1], c = m.indices[t + 2];
            raster(sp[a], sp[b], sp[c], n[a], n[b], n[c], s);
        }
    }

    // Fixed-size label-free marker (a filled disc) at a world point, drawn on top.
    void marker(const Vec3& p, const Vec3& color, float radiusPx = 5.0f) {
        const float scale = 0.5f * h_ / cam_.halfHeight;
        const Vec3 d = p - cam_.eye;
        const float x = 0.5f * w_ + glm::dot(d, right_) * scale, y = 0.5f * h_ - glm::dot(d, upv_) * scale;
        const float r = radiusPx * 2.0f;
        for (int yy = std::max(0, int(y - r)); yy <= std::min(h_ - 1, int(y + r)); ++yy)
            for (int xx = std::max(0, int(x - r)); xx <= std::min(w_ - 1, int(x + r)); ++xx)
                if ((xx - x) * (xx - x) + (yy - y) * (yy - y) <= r * r) rgb_[static_cast<size_t>(yy) * w_ + xx] = color;
    }

    bool writePng(const std::string& path) const {
        std::vector<uint8_t> raw;
        raw.reserve(static_cast<size_t>(outH_) * (outW_ * 3 + 1));
        for (int y = 0; y < outH_; ++y) {
            raw.push_back(0);
            for (int x = 0; x < outW_; ++x) {
                Vec3 c(0.0f);
                for (int k = 0; k < 4; ++k) c += rgb_[static_cast<size_t>(2 * y + (k >> 1)) * w_ + 2 * x + (k & 1)];
                c *= 0.25f;
                for (int ch = 0; ch < 3; ++ch) raw.push_back(static_cast<uint8_t>(std::clamp(std::pow(std::clamp(c[ch], 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f + 0.5f, 0.0f, 255.0f)));
            }
        }
        std::FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) return false;
        const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
        std::fwrite(sig, 1, 8, f);
        std::vector<uint8_t> ihdr;
        put32(ihdr, outW_); put32(ihdr, outH_);
        ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
        chunk(f, "IHDR", ihdr);
        chunk(f, "IDAT", zlibStored(raw));
        chunk(f, "IEND", {});
        std::fclose(f);
        return true;
    }

private:
    void raster(Vec3 a, Vec3 b, Vec3 c, Vec3 na, Vec3 nb, Vec3 nc, const Shade& s) {
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-12f) return;
        const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x})))), x1 = std::min(w_ - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
        const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y})))), y1 = std::min(h_ - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float px = x + 0.5f, py = y + 0.5f;
                const float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area;
                const float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                const float z = w0 * a.z + w1 * b.z + w2 * c.z;
                float& zb = depth_[static_cast<size_t>(y) * w_ + x];
                if (z >= zb) continue;
                zb = z;
                Vec3 n = w0 * na + w1 * nb + w2 * nc;
                n = glm::length(n) > 1e-8f ? glm::normalize(n) : -fwd_;
                if (glm::dot(n, -fwd_) < 0.0f) n = -n;   // two-sided
                rgb_[static_cast<size_t>(y) * w_ + x] = light(n, s);
            }
    }
    Vec3 light(const Vec3& n, const Shade& s) const {
        const Vec3 key = glm::normalize(-fwd_ * 0.8f + upv_ * 0.6f + right_ * 0.35f), fill = glm::normalize(-fwd_ * 0.6f - right_ * 0.7f);
        const Vec3 base(std::pow(s.color.x, 2.2f), std::pow(s.color.y, 2.2f), std::pow(s.color.z, 2.2f));
        const float dk = std::max(0.0f, glm::dot(n, key)), df = std::max(0.0f, glm::dot(n, fill));
        Vec3 col = base * (s.metal ? 0.25f + 0.35f * dk + 0.15f * df : 0.18f + 0.72f * dk + 0.25f * df);
        if (s.metal) {
            const Vec3 h = glm::normalize(key - fwd_);
            const float spec = std::pow(std::max(0.0f, glm::dot(n, h)), 8.0f + 120.0f * (1.0f - s.roughness));
            col += (0.25f * base + Vec3(0.75f) * 0.25f) * spec * 2.0f;
            col += base * 0.35f * std::pow(1.0f - std::max(0.0f, glm::dot(n, -fwd_)), 2.0f);   // rim: reads as polished
        }
        return col;
    }
    static void put32(std::vector<uint8_t>& v, uint32_t x) { for (int s = 24; s >= 0; s -= 8) v.push_back(static_cast<uint8_t>(x >> s)); }
    static uint32_t crc(const uint8_t* d, size_t n, uint32_t c = 0xFFFFFFFFu) {
        for (size_t i = 0; i < n; ++i) { c ^= d[i]; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
        return c;
    }
    static void chunk(std::FILE* f, const char* type, const std::vector<uint8_t>& data) {
        std::vector<uint8_t> len; put32(len, static_cast<uint32_t>(data.size()));
        std::fwrite(len.data(), 1, 4, f);
        std::vector<uint8_t> body(type, type + 4);
        body.insert(body.end(), data.begin(), data.end());
        std::fwrite(body.data(), 1, body.size(), f);
        std::vector<uint8_t> c; put32(c, crc(body.data(), body.size()) ^ 0xFFFFFFFFu);
        std::fwrite(c.data(), 1, 4, f);
    }
    static std::vector<uint8_t> zlibStored(const std::vector<uint8_t>& raw) {
        std::vector<uint8_t> z{0x78, 0x01};
        size_t pos = 0;
        do {
            const size_t n = std::min<size_t>(65535, raw.size() - pos);
            z.push_back(pos + n == raw.size() ? 1 : 0);
            z.push_back(static_cast<uint8_t>(n)); z.push_back(static_cast<uint8_t>(n >> 8));
            z.push_back(static_cast<uint8_t>(~n)); z.push_back(static_cast<uint8_t>(~n >> 8));
            z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
            pos += n;
        } while (pos < raw.size());
        uint32_t s1 = 1, s2 = 0;
        for (uint8_t b : raw) { s1 = (s1 + b) % 65521u; s2 = (s2 + s1) % 65521u; }
        put32(z, (s2 << 16) | s1);
        return z;
    }

    int w_, h_, outW_, outH_;
    Camera cam_;
    Vec3 fwd_, right_, upv_;
    std::vector<Vec3> rgb_;
    std::vector<float> depth_;
};

} // namespace clo3d::preview
