#include "base64.h"

#include <cstdint>

static const char kAbc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string toBase64(const std::string &in) {
    std::string out;
    uint32_t acc = 0;
    int bits = 0;
    for (unsigned char c : in) {
        acc = acc << 8 | c;
        for (bits += 8; bits >= 6; bits -= 6) out += kAbc[acc >> (bits - 6) & 63];
    }
    if (bits) out += kAbc[acc << (6 - bits) & 63];
    return out;
}

bool fromBase64(const std::string &in, std::string &out) {
    out.clear();
    if (in.size() % 4 == 1) return false;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : in) {
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
              : c == '-' ? 62 : c == '_' ? 63 : -1;
        if (v < 0) return false;
        acc = acc << 6 | uint32_t(v);
        if ((bits += 6) >= 8) out += char(acc >> (bits -= 8) & 255);
    }
    return true;
}
