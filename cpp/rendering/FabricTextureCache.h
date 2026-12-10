#pragma once
// GL-thread cache of fabric textures (render-only; Phase 12). Keyed by resolved file path; a file is re-read when its
// modification time or size changes. Decoding: TextureImage.h. A missing / invalid file yields texture 0 (the fabric
// renders with its plain colour) and a status the UI can show; it never throws and never affects simulation.
#include "TextureImage.h"
#include <glad/glad.h>
#include <map>
#include <string>

namespace clo3d {

class FabricTextureCache {
public:
    struct Entry {
        GLuint id = 0;
        bool ok = false;
        std::string code, message;   // code: TEXTURE_MISSING / _UNSUPPORTED / _CORRUPT / _TOO_LARGE when !ok
        int width = 0, height = 0;
        std::filesystem::file_time_type mtime{};
        uintmax_t size = 0;
    };

    FabricTextureCache() = default;
    FabricTextureCache(const FabricTextureCache&) = delete;
    FabricTextureCache& operator=(const FabricTextureCache&) = delete;
    ~FabricTextureCache() { clear(); }

    // GL thread only. Returns the entry for `path` (loading / reloading it if needed).
    const Entry& get(const std::string& path) {
        Entry& e = entries_[path];
        std::error_code ec;
        const auto mt = std::filesystem::last_write_time(path, ec);
        const uintmax_t sz = ec ? 0 : std::filesystem::file_size(path, ec);
        const bool known = e.ok || !e.code.empty();
        if (known && !ec && e.mtime == mt && e.size == sz) return e;
        if (known && ec && !e.ok && e.code == "TEXTURE_MISSING") return e;
        release(e);
        texture::Image img;
        const texture::LoadResult r = texture::loadFile(path, img);
        e.ok = r.ok;
        e.code = r.code;
        e.message = r.message;
        e.mtime = ec ? std::filesystem::file_time_type{} : mt;
        e.size = sz;
        if (!r.ok) return e;
        e.width = img.width;
        e.height = img.height;
        // Rows bottom-up for GL so the image's top edge is at +v (pattern "up").
        std::vector<uint8_t> flipped(img.rgba.size());
        const size_t row = static_cast<size_t>(img.width) * 4;
        for (int y = 0; y < img.height; ++y)
            std::memcpy(&flipped[static_cast<size_t>(img.height - 1 - y) * row], &img.rgba[static_cast<size_t>(y) * row], row);
        glGenTextures(1, &e.id);
        glBindTexture(GL_TEXTURE_2D, e.id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.width, img.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, flipped.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glGenerateMipmap(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, 0);
        return e;
    }

    const std::map<std::string, Entry>& entries() const { return entries_; }

    void clear() {
        for (auto& [k, e] : entries_) release(e);
        entries_.clear();
    }

private:
    static void release(Entry& e) {
        if (e.id) glDeleteTextures(1, &e.id);
        e = Entry{};
    }
    std::map<std::string, Entry> entries_;
};

}   // namespace clo3d
