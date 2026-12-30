#include "chacha20.h"

#include <algorithm>

namespace {
inline std::uint32_t rotl(std::uint32_t x, std::uint32_t n) { return (x << n) | (x >> (32 - n)); }

inline std::uint32_t load32(const unsigned char *p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

inline void quarter(std::uint32_t &a, std::uint32_t &b, std::uint32_t &c, std::uint32_t &d) {
    a += b; d ^= a; d = rotl(d, 16);
    c += d; b ^= c; b = rotl(b, 12);
    a += b; d ^= a; d = rotl(d, 8);
    c += d; b ^= c; b = rotl(b, 7);
}

void block(const std::uint32_t in[16], unsigned char out[64]) {
    std::uint32_t x[16];
    for (int i = 0; i < 16; i++) x[i] = in[i];
    for (int i = 0; i < 10; i++) {
        quarter(x[0], x[4], x[8], x[12]);
        quarter(x[1], x[5], x[9], x[13]);
        quarter(x[2], x[6], x[10], x[14]);
        quarter(x[3], x[7], x[11], x[15]);
        quarter(x[0], x[5], x[10], x[15]);
        quarter(x[1], x[6], x[11], x[12]);
        quarter(x[2], x[7], x[8], x[13]);
        quarter(x[3], x[4], x[9], x[14]);
    }
    for (int i = 0; i < 16; i++) {
        std::uint32_t v = x[i] + in[i];
        out[i * 4] = static_cast<unsigned char>(v & 0xff);
        out[i * 4 + 1] = static_cast<unsigned char>((v >> 8) & 0xff);
        out[i * 4 + 2] = static_cast<unsigned char>((v >> 16) & 0xff);
        out[i * 4 + 3] = static_cast<unsigned char>((v >> 24) & 0xff);
    }
}
} // namespace

std::string chacha20(const std::string &key, const std::string &nonce, std::uint32_t counter, const std::string &data) {
    if (key.size() != 32 || nonce.size() != 12) return std::string();
    const unsigned char *k = reinterpret_cast<const unsigned char *>(key.data());
    const unsigned char *n = reinterpret_cast<const unsigned char *>(nonce.data());

    std::uint32_t state[16];
    state[0] = 0x61707865; state[1] = 0x3320646e; state[2] = 0x79622d32; state[3] = 0x6b206574;
    for (int i = 0; i < 8; i++) state[4 + i] = load32(k + i * 4);
    state[12] = counter;
    for (int i = 0; i < 3; i++) state[13 + i] = load32(n + i * 4);

    std::string out = data;
    unsigned char ks[64];
    for (std::size_t off = 0; off < out.size(); off += 64) {
        block(state, ks);
        std::size_t m = std::min<std::size_t>(64, out.size() - off);
        for (std::size_t i = 0; i < m; i++)
            out[off + i] = static_cast<char>(static_cast<unsigned char>(out[off + i]) ^ ks[i]);
        state[12]++;
    }
    return out;
}
