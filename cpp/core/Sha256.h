#pragma once
// SHA-256 (FIPS 180-4) over raw bytes, streaming. Used for byte-level content integrity of data files: SMPL asset
// fingerprints and laboratory raw-file checksums. A matching digest shows the bytes are the ones the digest was taken
// from; it says nothing about who produced them (no authenticity, no accreditation, no provenance).
//
// Verified in test_fabric_csv_import_integrity against the FIPS 180-4 / NIST CAVS example vectors ("", "abc", the 448-bit message and one
// million 'a').
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace clo3d {

class Sha256 {
public:
    Sha256() { reset(); }

    void reset() {
        h_ = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au, 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
        bufferLen_ = 0;
        totalBytes_ = 0;
    }

    void update(const void* data, size_t len) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        totalBytes_ += len;
        while (len > 0) {
            const size_t take = std::min(len, size_t(64) - bufferLen_);
            std::memcpy(buffer_.data() + bufferLen_, p, take);
            bufferLen_ += take;
            p += take;
            len -= take;
            if (bufferLen_ == 64) { block(buffer_.data()); bufferLen_ = 0; }
        }
    }
    void update(const std::string& s) { update(s.data(), s.size()); }

    // Finishes the digest and returns it as 64 lowercase hex characters. The object must be reset() before reuse.
    std::string finalHex() {
        const uint64_t bits = totalBytes_ * 8u;
        const uint8_t one = 0x80u;
        update(&one, 1);
        const uint8_t zero = 0;
        while (bufferLen_ != 56) update(&zero, 1);
        uint8_t len[8];
        for (int i = 0; i < 8; ++i) len[i] = static_cast<uint8_t>(bits >> (56 - 8 * i));
        update(len, 8);
        static const char* hex = "0123456789abcdef";
        std::string out(64, '0');
        for (int i = 0; i < 8; ++i)
            for (int b = 0; b < 4; ++b) {
                const uint8_t byte = static_cast<uint8_t>(h_[i] >> (24 - 8 * b));
                out[i * 8 + b * 2] = hex[byte >> 4];
                out[i * 8 + b * 2 + 1] = hex[byte & 0xF];
            }
        return out;
    }

    static std::string hex(const void* data, size_t len) { Sha256 s; s.update(data, len); return s.finalHex(); }
    static std::string hex(const std::string& s) { return hex(s.data(), s.size()); }

    // Digest of a file's exact bytes, read in 64 KiB chunks (no line-ending or encoding translation). Returns false if
    // the file cannot be opened or read.
    static bool fileHex(const std::string& path, std::string& out, uint64_t* bytesRead = nullptr) {
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        Sha256 s;
        std::array<uint8_t, 65536> chunk;
        uint64_t total = 0;
        size_t n;
        while ((n = std::fread(chunk.data(), 1, chunk.size(), f)) > 0) { s.update(chunk.data(), n); total += n; }
        const bool ok = !std::ferror(f);
        std::fclose(f);
        if (!ok) return false;
        out = s.finalHex();
        if (bytesRead) *bytesRead = total;
        return true;
    }

    // Case-insensitive comparison of two hex digests that does not stop at the first differing character.
    static bool digestsEqual(const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return false;
        unsigned diff = 0;
        for (size_t i = 0; i < a.size(); ++i) {
            const auto lower = [](char c) { return static_cast<unsigned char>(c >= 'A' && c <= 'F' ? c - 'A' + 'a' : c); };
            diff |= static_cast<unsigned>(lower(a[i]) ^ lower(b[i]));
        }
        return diff == 0;
    }

    static bool isHexDigest(const std::string& v) {
        if (v.size() != 64) return false;
        for (char c : v)
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
        return true;
    }

private:
    static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

    void block(const uint8_t* p) {
        static const uint32_t K[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(p[4 * i]) << 24) | (uint32_t(p[4 * i + 1]) << 16) | (uint32_t(p[4 * i + 2]) << 8) | uint32_t(p[4 * i + 3]);
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t ch = (e & f) ^ (~e & g);
            const uint32_t t1 = h + S1 + ch + K[i] + w[i];
            const uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = S0 + mj;
            h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d; h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
    }

    std::array<uint32_t, 8> h_{};
    std::array<uint8_t, 64> buffer_{};
    size_t bufferLen_ = 0;
    uint64_t totalBytes_ = 0;
};

} // namespace clo3d
