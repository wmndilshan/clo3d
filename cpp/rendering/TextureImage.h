#pragma once
// Dependency-free fabric texture decoding (render-only; Phase 12).
//
// Fabric textures are referenced from a garment document by path (FabricVisual::textureAsset); the image bytes are
// never embedded in the document. This header decodes the referenced file into RGBA8 for upload to the GPU:
//   * PNG: non-interlaced; colour types grey (1/2/4/8/16-bit), RGB (8/16), palette (1/2/4/8, with tRNS alpha),
//     grey+alpha (8/16), RGBA (8/16); all five scanline filters; a complete zlib/DEFLATE decoder (stored, fixed and
//     dynamic Huffman blocks) with Adler-32 and chunk CRC checks;
//   * binary PPM (P6, maxval <= 255).
// Anything else is refused with a typed error code rather than guessed at:
//   TEXTURE_MISSING      the file does not exist / cannot be opened
//   TEXTURE_UNSUPPORTED  a valid file in an unsupported variant (interlaced PNG, other formats)
//   TEXTURE_CORRUPT      malformed data (bad signature, CRC, DEFLATE stream, truncated)
//   TEXTURE_TOO_LARGE    over the size limits below
// The decoded image never influences simulation: it is a visual property only.
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace clo3d::texture {

constexpr int kMaxTextureDimension = 8192;
constexpr uint64_t kMaxTexturePixels = 16ull * 1024 * 1024;
constexpr uint64_t kMaxTextureFileBytes = 64ull * 1024 * 1024;

struct Image {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;   // width * height * 4, rows top to bottom
};

struct LoadResult {
    bool ok = false;
    std::string code;      // empty when ok
    std::string message;
    static LoadResult success() { return {true, {}, {}}; }
    static LoadResult fail(std::string c, std::string m) { return {false, std::move(c), std::move(m)}; }
};

// ---------------------------------------------------------------------------------------------------------------
// DEFLATE (RFC 1951) inside a zlib (RFC 1950) wrapper. Canonical-Huffman decoding in the style of zlib's "puff".
namespace detail {

struct BitReader {
    const uint8_t* p = nullptr;
    size_t n = 0;
    size_t pos = 0;
    uint32_t bitbuf = 0;
    int bitcnt = 0;
    bool overrun = false;
    int bits(int need) {
        uint32_t val = bitbuf;
        while (bitcnt < need) {
            if (pos >= n) { overrun = true; return 0; }
            val |= static_cast<uint32_t>(p[pos++]) << bitcnt;
            bitcnt += 8;
        }
        bitbuf = need >= 32 ? 0 : (val >> need);
        bitcnt -= need;
        return static_cast<int>(val & ((need >= 32) ? 0xFFFFFFFFu : ((1u << need) - 1u)));
    }
};

struct Huffman {
    std::array<short, 16> count{};
    std::array<short, 288> symbol{};
};

// Returns 0 for a complete code, > 0 for an incomplete one, < 0 for an over-subscribed (invalid) one.
inline int construct(Huffman& h, const short* length, int n) {
    h.count.fill(0);
    for (int s = 0; s < n; ++s) h.count[length[s]]++;
    if (h.count[0] == n) return 0;
    int left = 1;
    for (int len = 1; len < 16; ++len) {
        left <<= 1;
        left -= h.count[len];
        if (left < 0) return left;
    }
    std::array<short, 16> offs{};
    for (int len = 1; len < 15; ++len) offs[len + 1] = static_cast<short>(offs[len] + h.count[len]);
    for (int s = 0; s < n; ++s)
        if (length[s] != 0) h.symbol[offs[length[s]]++] = static_cast<short>(s);
    return left;
}

inline int decode(BitReader& s, const Huffman& h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; ++len) {
        code |= s.bits(1);
        if (s.overrun) return -1;
        const int count = h.count[len];
        if (code - count < first) return h.symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -2;   // ran out of codes
}

inline bool codes(BitReader& s, std::vector<uint8_t>& out, size_t maxOut, const Huffman& lencode, const Huffman& distcode, std::string& err) {
    static const short lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const short lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const int dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const short dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        int sym = decode(s, lencode);
        if (sym < 0) { err = "invalid literal/length code"; return false; }
        if (sym < 256) {
            if (out.size() >= maxOut) { err = "decompressed data larger than the image"; return false; }
            out.push_back(static_cast<uint8_t>(sym));
        } else if (sym == 256) {
            return true;
        } else {
            sym -= 257;
            if (sym >= 29) { err = "invalid length symbol"; return false; }
            const size_t len = static_cast<size_t>(lbase[sym] + s.bits(lext[sym]));
            const int dsym = decode(s, distcode);
            if (dsym < 0 || dsym >= 30) { err = "invalid distance symbol"; return false; }
            const size_t dist = static_cast<size_t>(dbase[dsym] + s.bits(dext[dsym]));
            if (s.overrun) { err = "truncated DEFLATE stream"; return false; }
            if (dist > out.size()) { err = "distance before the start of the output"; return false; }
            if (out.size() + len > maxOut) { err = "decompressed data larger than the image"; return false; }
            for (size_t k = 0; k < len; ++k) out.push_back(out[out.size() - dist]);
        }
    }
}

inline bool inflateRaw(BitReader& s, std::vector<uint8_t>& out, size_t maxOut, std::string& err) {
    static Huffman fixedLen, fixedDist;
    static bool fixedBuilt = false;
    if (!fixedBuilt) {
        short lengths[288];
        int i = 0;
        for (; i < 144; ++i) lengths[i] = 8;
        for (; i < 256; ++i) lengths[i] = 9;
        for (; i < 280; ++i) lengths[i] = 7;
        for (; i < 288; ++i) lengths[i] = 8;
        construct(fixedLen, lengths, 288);
        for (i = 0; i < 30; ++i) lengths[i] = 5;
        construct(fixedDist, lengths, 30);
        fixedBuilt = true;
    }
    int last = 0;
    do {
        last = s.bits(1);
        const int type = s.bits(2);
        if (s.overrun) { err = "truncated DEFLATE stream"; return false; }
        if (type == 0) {
            s.bitbuf = 0;
            s.bitcnt = 0;
            if (s.pos + 4 > s.n) { err = "truncated stored block"; return false; }
            const unsigned len = s.p[s.pos] | (s.p[s.pos + 1] << 8);
            const unsigned nlen = s.p[s.pos + 2] | (s.p[s.pos + 3] << 8);
            s.pos += 4;
            if (len != (~nlen & 0xFFFFu)) { err = "stored block length check failed"; return false; }
            if (s.pos + len > s.n) { err = "truncated stored block"; return false; }
            if (out.size() + len > maxOut) { err = "decompressed data larger than the image"; return false; }
            out.insert(out.end(), s.p + s.pos, s.p + s.pos + len);
            s.pos += len;
        } else if (type == 1) {
            if (!codes(s, out, maxOut, fixedLen, fixedDist, err)) return false;
        } else if (type == 2) {
            static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            const int nlen = s.bits(5) + 257;
            const int ndist = s.bits(5) + 1;
            const int ncode = s.bits(4) + 4;
            if (s.overrun || nlen > 286 || ndist > 30) { err = "invalid dynamic block header"; return false; }
            short lengths[320] = {};
            for (int k = 0; k < ncode; ++k) lengths[order[k]] = static_cast<short>(s.bits(3));
            Huffman lencode, distcode;
            if (construct(lencode, lengths, 19) != 0) { err = "incomplete code-length code"; return false; }
            int index = 0;
            while (index < nlen + ndist) {
                int sym = decode(s, lencode);
                if (sym < 0) { err = "invalid code-length symbol"; return false; }
                if (sym < 16) {
                    lengths[index++] = static_cast<short>(sym);
                } else {
                    short len = 0;
                    int rep = 0;
                    if (sym == 16) {
                        if (index == 0) { err = "repeat with no previous length"; return false; }
                        len = lengths[index - 1];
                        rep = 3 + s.bits(2);
                    } else if (sym == 17) {
                        rep = 3 + s.bits(3);
                    } else {
                        rep = 11 + s.bits(7);
                    }
                    if (s.overrun || index + rep > nlen + ndist) { err = "too many code lengths"; return false; }
                    while (rep--) lengths[index++] = len;
                }
            }
            if (lengths[256] == 0) { err = "no end-of-block code"; return false; }
            int e = construct(lencode, lengths, nlen);
            if (e < 0 || (e > 0 && nlen - lencode.count[0] != 1)) { err = "invalid literal/length code lengths"; return false; }
            e = construct(distcode, lengths + nlen, ndist);
            if (e < 0 || (e > 0 && ndist - distcode.count[0] != 1)) { err = "invalid distance code lengths"; return false; }
            if (!codes(s, out, maxOut, lencode, distcode, err)) return false;
        } else {
            err = "invalid block type";
            return false;
        }
    } while (!last);
    return true;
}

inline uint32_t adler32(const uint8_t* d, size_t n) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; ++i) {
        a = (a + d[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

inline uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc = 0xFFFFFFFFu) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        init = true;
    }
    for (size_t i = 0; i < n; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc;
}

inline uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]); }

}   // namespace detail

// zlib stream -> bytes (at most maxOut). Verifies the header and the Adler-32 trailer.
inline bool zlibInflate(const uint8_t* data, size_t n, std::vector<uint8_t>& out, size_t maxOut, std::string& err) {
    out.clear();
    if (n < 6) { err = "zlib stream too short"; return false; }
    const unsigned cmf = data[0], flg = data[1];
    if ((cmf & 0x0F) != 8 || (cmf >> 4) > 7 || ((cmf << 8) | flg) % 31 != 0) { err = "invalid zlib header"; return false; }
    if (flg & 0x20) { err = "zlib preset dictionary not supported"; return false; }
    detail::BitReader s;
    s.p = data + 2;
    s.n = n - 2;
    if (!detail::inflateRaw(s, out, maxOut, err)) return false;
    if (s.pos + 4 > s.n) { err = "missing Adler-32 trailer"; return false; }
    if (detail::be32(s.p + s.pos) != detail::adler32(out.data(), out.size())) { err = "Adler-32 mismatch"; return false; }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
inline LoadResult decodePng(const std::vector<uint8_t>& bytes, Image& img) {
    using detail::be32;
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (bytes.size() < 8 || std::memcmp(bytes.data(), sig, 8) != 0) return LoadResult::fail("TEXTURE_CORRUPT", "not a PNG file (bad signature)");
    size_t pos = 8;
    uint32_t w = 0, h = 0;
    int depth = 0, ctype = -1, interlace = 0;
    bool haveHeader = false, haveEnd = false;
    std::vector<uint8_t> idat, palette, trns;
    while (pos + 12 <= bytes.size()) {
        const uint32_t len = be32(&bytes[pos]);
        if (len > bytes.size() - pos - 12) return LoadResult::fail("TEXTURE_CORRUPT", "PNG chunk runs past the end of the file");
        const uint8_t* type = &bytes[pos + 4];
        const uint8_t* data = &bytes[pos + 8];
        const uint32_t crc = be32(&bytes[pos + 8 + len]);
        if ((detail::crc32(type, 4 + static_cast<size_t>(len)) ^ 0xFFFFFFFFu) != crc)
            return LoadResult::fail("TEXTURE_CORRUPT", "PNG chunk CRC mismatch");
        const std::string t(reinterpret_cast<const char*>(type), 4);
        if (t == "IHDR") {
            if (len != 13) return LoadResult::fail("TEXTURE_CORRUPT", "bad IHDR length");
            w = be32(data);
            h = be32(data + 4);
            depth = data[8];
            ctype = data[9];
            if (data[10] != 0 || data[11] != 0) return LoadResult::fail("TEXTURE_UNSUPPORTED", "unknown PNG compression or filter method");
            interlace = data[12];
            haveHeader = true;
        } else if (t == "PLTE") {
            palette.assign(data, data + len);
        } else if (t == "tRNS") {
            trns.assign(data, data + len);
        } else if (t == "IDAT") {
            if (idat.size() + len > kMaxTextureFileBytes) return LoadResult::fail("TEXTURE_TOO_LARGE", "PNG image data too large");
            idat.insert(idat.end(), data, data + len);
        } else if (t == "IEND") {
            haveEnd = true;
            break;
        } else if (!(type[0] & 0x20)) {
            return LoadResult::fail("TEXTURE_UNSUPPORTED", "unknown critical PNG chunk '" + t + "'");
        }
        pos += 12 + static_cast<size_t>(len);
    }
    if (!haveHeader || !haveEnd || idat.empty()) return LoadResult::fail("TEXTURE_CORRUPT", "PNG is missing IHDR, IDAT or IEND");
    if (w == 0 || h == 0) return LoadResult::fail("TEXTURE_CORRUPT", "PNG has a zero dimension");
    if (w > static_cast<uint32_t>(kMaxTextureDimension) || h > static_cast<uint32_t>(kMaxTextureDimension) || uint64_t(w) * h > kMaxTexturePixels)
        return LoadResult::fail("TEXTURE_TOO_LARGE", "PNG is " + std::to_string(w) + "x" + std::to_string(h) + " (limit " +
                                std::to_string(kMaxTextureDimension) + " per side, " + std::to_string(kMaxTexturePixels) + " pixels)");
    if (interlace != 0) return LoadResult::fail("TEXTURE_UNSUPPORTED", "interlaced PNG is not supported; re-save it non-interlaced");
    int channels = 0;
    bool depthOk = false;
    switch (ctype) {
        case 0: channels = 1; depthOk = depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16; break;
        case 2: channels = 3; depthOk = depth == 8 || depth == 16; break;
        case 3: channels = 1; depthOk = depth == 1 || depth == 2 || depth == 4 || depth == 8; break;
        case 4: channels = 2; depthOk = depth == 8 || depth == 16; break;
        case 6: channels = 4; depthOk = depth == 8 || depth == 16; break;
        default: return LoadResult::fail("TEXTURE_CORRUPT", "invalid PNG colour type " + std::to_string(ctype));
    }
    if (!depthOk) return LoadResult::fail("TEXTURE_CORRUPT", "invalid PNG bit depth " + std::to_string(depth) + " for colour type " + std::to_string(ctype));
    if (ctype == 3 && (palette.empty() || palette.size() % 3 != 0)) return LoadResult::fail("TEXTURE_CORRUPT", "palette PNG without a valid PLTE chunk");

    const size_t bitsPerPixel = static_cast<size_t>(channels) * depth;
    const size_t stride = (static_cast<size_t>(w) * bitsPerPixel + 7) / 8;
    const size_t bpp = std::max<size_t>(1, bitsPerPixel / 8);
    const size_t expected = static_cast<size_t>(h) * (stride + 1);
    std::vector<uint8_t> raw;
    std::string err;
    if (!zlibInflate(idat.data(), idat.size(), raw, expected, err)) return LoadResult::fail("TEXTURE_CORRUPT", "PNG image data: " + err);
    if (raw.size() != expected) return LoadResult::fail("TEXTURE_CORRUPT", "PNG image data has the wrong size");

    // Unfilter in place.
    std::vector<uint8_t> prev(stride, 0);
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t* row = &raw[static_cast<size_t>(y) * (stride + 1)];
        const int filter = row[0];
        uint8_t* cur = row + 1;
        for (size_t x = 0; x < stride; ++x) {
            const int a = x >= bpp ? cur[x - bpp] : 0;
            const int b = prev[x];
            const int c = x >= bpp ? prev[x - bpp] : 0;
            int v = cur[x];
            switch (filter) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: {
                    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                    v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                    break;
                }
                default: return LoadResult::fail("TEXTURE_CORRUPT", "invalid PNG scanline filter " + std::to_string(filter));
            }
            cur[x] = static_cast<uint8_t>(v & 0xFF);
        }
        std::memcpy(prev.data(), cur, stride);
    }

    img.width = static_cast<int>(w);
    img.height = static_cast<int>(h);
    img.rgba.assign(static_cast<size_t>(w) * h * 4, 255);
    auto sample = [&](const uint8_t* row, size_t x, int ch) -> int {
        // Sample ch of pixel x as an 8-bit value (16-bit: high byte; < 8-bit: raw index/level, scaled by the caller).
        if (depth == 16) return row[(x * channels + ch) * 2];
        if (depth == 8) return row[x * channels + ch];
        const size_t bit = x * static_cast<size_t>(depth);
        return (row[bit / 8] >> (8 - depth - static_cast<int>(bit % 8))) & ((1 << depth) - 1);
    };
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* row = &raw[static_cast<size_t>(y) * (stride + 1) + 1];
        uint8_t* dst = &img.rgba[static_cast<size_t>(y) * w * 4];
        for (uint32_t x = 0; x < w; ++x, dst += 4) {
            switch (ctype) {
                case 0: {
                    int g = sample(row, x, 0);
                    if (depth < 8) g = g * 255 / ((1 << depth) - 1);
                    dst[0] = dst[1] = dst[2] = static_cast<uint8_t>(g);
                    break;
                }
                case 2:
                    dst[0] = static_cast<uint8_t>(sample(row, x, 0));
                    dst[1] = static_cast<uint8_t>(sample(row, x, 1));
                    dst[2] = static_cast<uint8_t>(sample(row, x, 2));
                    break;
                case 3: {
                    const size_t idx = static_cast<size_t>(sample(row, x, 0));
                    if (idx * 3 + 2 >= palette.size()) return LoadResult::fail("TEXTURE_CORRUPT", "palette index out of range");
                    dst[0] = palette[idx * 3];
                    dst[1] = palette[idx * 3 + 1];
                    dst[2] = palette[idx * 3 + 2];
                    if (idx < trns.size()) dst[3] = trns[idx];
                    break;
                }
                case 4:
                    dst[0] = dst[1] = dst[2] = static_cast<uint8_t>(sample(row, x, 0));
                    dst[3] = static_cast<uint8_t>(sample(row, x, 1));
                    break;
                case 6:
                    for (int k = 0; k < 4; ++k) dst[k] = static_cast<uint8_t>(sample(row, x, k));
                    break;
            }
        }
    }
    return LoadResult::success();
}

inline LoadResult decodePpm(const std::vector<uint8_t>& bytes, Image& img) {
    size_t pos = 0;
    auto skipSpace = [&]() {
        while (pos < bytes.size()) {
            if (bytes[pos] == '#') { while (pos < bytes.size() && bytes[pos] != '\n') ++pos; }
            else if (std::isspace(bytes[pos])) ++pos;
            else break;
        }
    };
    auto readInt = [&](long& v) {
        skipSpace();
        if (pos >= bytes.size() || !std::isdigit(bytes[pos])) return false;
        v = 0;
        while (pos < bytes.size() && std::isdigit(bytes[pos])) {
            v = v * 10 + (bytes[pos++] - '0');
            if (v > 1000000) return false;
        }
        return true;
    };
    if (bytes.size() < 3 || bytes[0] != 'P' || bytes[1] != '6') return LoadResult::fail("TEXTURE_UNSUPPORTED", "only binary PPM (P6) is supported");
    pos = 2;
    long w = 0, h = 0, maxval = 0;
    if (!readInt(w) || !readInt(h) || !readInt(maxval)) return LoadResult::fail("TEXTURE_CORRUPT", "malformed PPM header");
    if (pos >= bytes.size() || !std::isspace(bytes[pos])) return LoadResult::fail("TEXTURE_CORRUPT", "malformed PPM header");
    ++pos;
    if (w <= 0 || h <= 0) return LoadResult::fail("TEXTURE_CORRUPT", "PPM has a zero dimension");
    if (maxval <= 0 || maxval > 255) return LoadResult::fail("TEXTURE_UNSUPPORTED", "PPM maxval must be 1-255");
    if (w > kMaxTextureDimension || h > kMaxTextureDimension || uint64_t(w) * uint64_t(h) > kMaxTexturePixels)
        return LoadResult::fail("TEXTURE_TOO_LARGE", "PPM is " + std::to_string(w) + "x" + std::to_string(h));
    const size_t need = static_cast<size_t>(w) * h * 3;
    if (bytes.size() - pos < need) return LoadResult::fail("TEXTURE_CORRUPT", "PPM pixel data is truncated");
    img.width = static_cast<int>(w);
    img.height = static_cast<int>(h);
    img.rgba.assign(static_cast<size_t>(w) * h * 4, 255);
    for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i)
        for (int k = 0; k < 3; ++k) img.rgba[i * 4 + k] = static_cast<uint8_t>(bytes[pos + i * 3 + k] * 255 / maxval);
    return LoadResult::success();
}

inline LoadResult decodeImage(const std::vector<uint8_t>& bytes, Image& img) {
    if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G') return decodePng(bytes, img);
    if (bytes.size() >= 2 && bytes[0] == 'P' && bytes[1] == '6') return decodePpm(bytes, img);
    return LoadResult::fail("TEXTURE_UNSUPPORTED", "unsupported image format (PNG and binary PPM are supported)");
}

inline LoadResult loadFile(const std::filesystem::path& path, Image& img) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return LoadResult::fail("TEXTURE_MISSING", "texture file not found: " + path.generic_string());
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) return LoadResult::fail("TEXTURE_MISSING", "cannot read texture file: " + path.generic_string());
    if (size > kMaxTextureFileBytes) return LoadResult::fail("TEXTURE_TOO_LARGE", "texture file is larger than 64 MiB");
    std::ifstream in(path, std::ios::binary);
    if (!in) return LoadResult::fail("TEXTURE_MISSING", "cannot open texture file: " + path.generic_string());
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (size > 0) in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    if (!in) return LoadResult::fail("TEXTURE_CORRUPT", "texture file could not be read completely");
    return decodeImage(bytes, img);
}

// A texture reference is resolved against the folder of the document that holds it (absolute references are used
// as they are, for manual desktop imports outside the project folder).
inline std::filesystem::path resolveReference(const std::string& reference, const std::filesystem::path& documentDir) {
    const std::filesystem::path p(reference);
    if (p.is_absolute() || documentDir.empty()) return p;
    return documentDir / p;
}

// Mean linear colour of an image (used by tests and by the swatch preview).
inline void meanRgb(const Image& img, double out[3]) {
    out[0] = out[1] = out[2] = 0.0;
    const size_t n = static_cast<size_t>(img.width) * img.height;
    if (n == 0) return;
    for (size_t i = 0; i < n; ++i)
        for (int k = 0; k < 3; ++k) out[k] += img.rgba[i * 4 + k];
    for (int k = 0; k < 3; ++k) out[k] /= (255.0 * static_cast<double>(n));
}

}   // namespace clo3d::texture
